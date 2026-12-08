#include "isfs_detail.hpp"
#include "isfs_write_detail.hpp"

#include <picosha2.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <new>
#include <random>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <aclapi.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/acl.h>
#endif
#endif

namespace ImGuiStudio::Isfs {
namespace {
using namespace Detail;
namespace fs = std::filesystem;

#ifdef _WIN32
using NativeHandle = HANDLE;
const NativeHandle invalidHandle = INVALID_HANDLE_VALUE;
void closeHandle(NativeHandle handle) { CloseHandle(handle); }

[[noreturn]] void fileError(DWORD error, const char* message) {
  if (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS) throw Error(ErrorCode::Conflict, message);
  if (error == ERROR_DISK_FULL || error == ERROR_HANDLE_DISK_FULL) throw Error(ErrorCode::NoSpace, message);
  if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION) throw Error(ErrorCode::Busy, message);
  if (error == ERROR_ACCESS_DENIED || error == ERROR_WRITE_PROTECT) throw Error(ErrorCode::PermissionDenied, message);
  throw Error(ErrorCode::IoError, message);
}
#else
using NativeHandle = int;
constexpr NativeHandle invalidHandle = -1;
void closeHandle(NativeHandle handle) { ::close(handle); }

[[noreturn]] void fileError(int error, const char* message) {
  if (error == EEXIST) throw Error(ErrorCode::Conflict, message);
  if (error == ENOSPC || error == EDQUOT) throw Error(ErrorCode::NoSpace, message);
  if (error == EWOULDBLOCK || error == EBUSY) throw Error(ErrorCode::Busy, message);
  if (error == EACCES || error == EPERM || error == EROFS) throw Error(ErrorCode::PermissionDenied, message);
  throw Error(ErrorCode::IoError, message);
}
#endif

class Handle {
public:
  explicit Handle(NativeHandle value = invalidHandle) : value_(value) {}
  ~Handle() { reset(); }
  Handle(const Handle&) = delete;
  Handle& operator=(const Handle&) = delete;
  NativeHandle get() const { return value_; }
  explicit operator bool() const { return value_ != invalidHandle; }
  NativeHandle release() { return std::exchange(value_, invalidHandle); }
  void reset(NativeHandle value = invalidHandle) {
    if (*this) closeHandle(value_);
    value_ = value;
  }
private:
  NativeHandle value_;
};

fs::path destinationPath(const fs::path& requested) {
  auto name = requested.filename();
  require(!name.empty() && name != "." && name != ".." &&
          requested.native().find(fs::path::value_type{}) == fs::path::string_type::npos,
          ErrorCode::IoError, "Invalid ISFS destination");
#ifdef _WIN32
  require(name.native().find(L':') == fs::path::string_type::npos &&
          name.native().back() != L'.' && name.native().back() != L' ',
          ErrorCode::IoError, "Invalid ISFS destination filename");
#endif
  std::error_code ec;
  const auto parent = fs::canonical(requested.has_parent_path() ? requested.parent_path() : fs::path("."), ec);
  if (ec) fileError(ec.value(), "Cannot resolve ISFS destination directory");
  return parent / name;
}

#ifdef _WIN32
BY_HANDLE_FILE_INFORMATION fileInfo(HANDLE handle) {
  BY_HANDLE_FILE_INFORMATION info{};
  if (!GetFileInformationByHandle(handle, &info)) fileError(GetLastError(), "Cannot inspect ISFS file");
  return info;
}

bool sameFile(const BY_HANDLE_FILE_INFORMATION& first, const BY_HANDLE_FILE_INFORMATION& second) {
  return first.dwVolumeSerialNumber == second.dwVolumeSerialNumber &&
    first.nFileIndexHigh == second.nFileIndexHigh && first.nFileIndexLow == second.nFileIndexLow;
}

class Security {
public:
  explicit Security(HANDLE file) {
    const auto error = GetSecurityInfo(file, SE_FILE_OBJECT,
      OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
      &owner_, &group_, &acl_, nullptr, &descriptor_);
    if (error != ERROR_SUCCESS) fileError(error, "Cannot inspect ISFS destination permissions");
  }
  ~Security() { LocalFree(descriptor_); }
  Security(const Security&) = delete;
  Security& operator=(const Security&) = delete;

  bool operator==(const Security& other) const {
    SECURITY_DESCRIPTOR_CONTROL a = 0, b = 0;
    DWORD revision = 0;
    if (!GetSecurityDescriptorControl(descriptor_, &a, &revision) ||
        !GetSecurityDescriptorControl(other.descriptor_, &b, &revision)) return false;
    constexpr auto mask = SE_DACL_PRESENT | SE_DACL_PROTECTED | SE_DACL_AUTO_INHERITED;
    return owner_ && group_ && other.owner_ && other.group_ &&
      EqualSid(owner_, other.owner_) && EqualSid(group_, other.group_) && (a & mask) == (b & mask) &&
      ((!acl_ && !other.acl_) || (acl_ && other.acl_ && acl_->AclSize == other.acl_->AclSize &&
           std::memcmp(acl_, other.acl_, acl_->AclSize) == 0));
  }

private:
  PSID owner_ = nullptr;
  PSID group_ = nullptr;
  PACL acl_ = nullptr;
  PSECURITY_DESCRIPTOR descriptor_ = nullptr;
};

void preserveMetadata(const fs::path& path, HANDLE stage) {
  const Handle previous(CreateFileW(path.c_str(), READ_CONTROL | FILE_READ_ATTRIBUTES,
    FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
  if (!previous) fileError(GetLastError(), "Cannot inspect ISFS destination before replacement");
  const auto actual = fileInfo(previous.get());
  constexpr auto ordinary = FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_NORMAL;
  require(actual.nNumberOfLinks == 1 && !(actual.dwFileAttributes & ~ordinary) &&
          !(fileInfo(stage).dwFileAttributes & ~ordinary),
          ErrorCode::PermissionDenied, "ISFS destination has metadata that cannot be preserved");
  require(Security(previous.get()) == Security(stage), ErrorCode::PermissionDenied,
          "ISFS replacement would change file permissions");
  WIN32_FIND_STREAM_DATA stream{};
  const auto streams = FindFirstStreamW(path.c_str(), FindStreamInfoStandard, &stream, 0);
  if (streams == INVALID_HANDLE_VALUE) {
    const auto error = GetLastError();
    if (error != ERROR_HANDLE_EOF && error != ERROR_INVALID_PARAMETER && error != ERROR_NOT_SUPPORTED)
      fileError(error, "Cannot inspect ISFS destination streams");
    return;
  }
  const bool namedStream = std::wstring_view(stream.cStreamName) != L"::$DATA" ||
                           FindNextStreamW(streams, &stream);
  const auto error = namedStream ? ERROR_SUCCESS : GetLastError();
  FindClose(streams);
  require(!namedStream, ErrorCode::PermissionDenied, "ISFS replacement would discard a named file stream");
  if (error != ERROR_HANDLE_EOF) fileError(error, "Cannot inspect ISFS destination streams");
}
#else
struct stat fileInfo(int fd) {
  struct stat info {};
  if (::fstat(fd, &info) != 0) fileError(errno, "Cannot inspect ISFS file");
  return info;
}

bool sameFile(const struct stat& first, const struct stat& second) {
  return first.st_dev == second.st_dev && first.st_ino == second.st_ino;
}

void requireOrdinaryMetadata(int fd) {
#ifdef __APPLE__
  const auto count = ::flistxattr(fd, nullptr, 0, 0);
  const auto attributesError = errno;
  const auto acl = ::acl_get_fd_np(fd, ACL_TYPE_EXTENDED);
  if (acl) {
    acl_entry_t entry{};
    const auto found = ::acl_get_entry(acl, ACL_FIRST_ENTRY, &entry);
    const auto aclError = errno;
    ::acl_free(acl);
    require(found != 0, ErrorCode::PermissionDenied, "ISFS file has an extended access list");
    if (aclError != EINVAL) fileError(aclError, "Cannot inspect ISFS file access list");
  } else if (errno != ENOENT && errno != ENOTSUP) {
    fileError(errno, "Cannot inspect ISFS file access list");
  }
  require(fileInfo(fd).st_flags == 0, ErrorCode::PermissionDenied, "ISFS file has additional flags");
#else
  const auto count = ::flistxattr(fd, nullptr, 0);
  const auto attributesError = errno;
#endif
  if (count < 0 && attributesError != ENOTSUP) fileError(attributesError, "Cannot inspect extended ISFS file attributes");
  require(count <= 0, ErrorCode::PermissionDenied, "ISFS file has extended attributes");
}

void preserveMetadata(int directory, const fs::path& name, int stage) {
  const Handle old(::openat(directory, name.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK));
  if (!old) fileError(errno, "Cannot inspect ISFS destination before replacement");
  const auto actual = fileInfo(old.get());
  require(S_ISREG(actual.st_mode) && actual.st_nlink == 1 &&
          !(actual.st_mode & (S_ISUID | S_ISGID | S_ISVTX)),
          ErrorCode::PermissionDenied, "ISFS destination has metadata that cannot be preserved");
  requireOrdinaryMetadata(old.get());
  requireOrdinaryMetadata(stage);
  const auto before = fileInfo(stage);
  if ((before.st_uid != actual.st_uid || before.st_gid != actual.st_gid) &&
      ::fchown(stage, actual.st_uid, actual.st_gid) != 0)
    fileError(errno, "Cannot preserve ISFS destination ownership");
  const auto mode = actual.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO);
  if (::fchmod(stage, mode) != 0) fileError(errno, "Cannot preserve ISFS destination permissions");
}
#endif

class Transaction {
public:
  explicit Transaction(fs::path destination) : destination_(std::move(destination)) {
    // Keep the rendezvous file after closing the lease so that concurrent
    // writers never hold locks on different inodes for the same pathname.
    auto lockName = destination_.filename();
    lockName += ".lock";
#ifdef _WIN32
    const auto lockPath = destination_.parent_path() / lockName;
    lease_.reset(CreateFileW(lockPath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
      OPEN_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!lease_) fileError(GetLastError(), "Cannot acquire ISFS writer lease");
    require(!(fileInfo(lease_.get()).dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)),
            ErrorCode::IoError, "ISFS writer lease is not a regular file");
#else
    directory_.reset(::open(destination_.parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (!directory_) fileError(errno, "Cannot open ISFS destination directory");
    lease_.reset(::openat(directory_.get(), lockName.c_str(),
      O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600));
    if (!lease_) fileError(errno, "Cannot open ISFS writer lease");
    const auto lock = fileInfo(lease_.get());
    require(S_ISREG(lock.st_mode) && lock.st_nlink == 1, ErrorCode::IoError,
            "ISFS writer lease is not a regular file");
    if (::flock(lease_.get(), LOCK_EX | LOCK_NB) != 0) fileError(errno, "Cannot acquire ISFS writer lease");
#endif
  }

  ~Transaction() {
    output_.reset();
    if (!temporary_.empty()) {
#ifdef _WIN32
      DeleteFileW(temporary_.c_str());
#else
      ::unlinkat(directory_.get(), stageName_.c_str(), 0);
#endif
    }
  }

  const fs::path& temporary() const { return temporary_; }

  void begin() {
    std::random_device random;
    for (int attempt = 0; attempt < 32; ++attempt) {
      auto name = fs::path(".isfs-" + std::to_string(random()) + "-" + std::to_string(random()) + ".tmp");
      auto candidate = destination_.parent_path() / name;
#ifdef _WIN32
      output_.reset(CreateFileW(candidate.c_str(), GENERIC_WRITE | READ_CONTROL, 0, nullptr,
                               CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
      if (!output_ && GetLastError() != ERROR_FILE_EXISTS && GetLastError() != ERROR_ALREADY_EXISTS)
        fileError(GetLastError(), "Cannot create ISFS staging file");
#else
      output_.reset(::openat(directory_.get(), name.c_str(),
                            O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600));
      if (!output_ && errno != EEXIST) fileError(errno, "Cannot create ISFS staging file");
#endif
      if (output_) {
        temporary_ = std::move(candidate);
#ifndef _WIN32
        stageName_ = std::move(name);
#endif
        return;
      }
    }
    throw Error(ErrorCode::Busy, "Cannot reserve a unique ISFS staging file");
  }

  void write(std::string_view bytes) {
    while (!bytes.empty()) {
      const auto count = std::min(bytes.size(), ioBlock);
#ifdef _WIN32
      DWORD written = 0;
      if (!WriteFile(output_.get(), bytes.data(), static_cast<DWORD>(count), &written, nullptr))
        fileError(GetLastError(), "Cannot write ISFS staging file");
#else
      const auto written = ::write(output_.get(), bytes.data(), count);
      if (written < 0 && errno == EINTR) continue;
      if (written < 0) fileError(errno, "Cannot write ISFS staging file");
#endif
      require(written != 0, ErrorCode::IoError, "Short write to ISFS staging file");
      bytes.remove_prefix(static_cast<std::size_t>(written));
    }
  }

  void finish(std::string_view header, bool replace) {
#ifdef _WIN32
    LARGE_INTEGER start{};
    if (!SetFilePointerEx(output_.get(), start, nullptr, FILE_BEGIN))
      fileError(GetLastError(), "Cannot position ISFS header");
#else
    if (::lseek(output_.get(), 0, SEEK_SET) != 0) fileError(errno, "Cannot position ISFS header");
#endif
    write(header);
#ifdef _WIN32
    if (replace) preserveMetadata(destination_, output_.get());
    if (!FlushFileBuffers(output_.get())) fileError(GetLastError(), "Cannot flush ISFS staging file");
    staged_ = fileInfo(output_.get());
    if (!CloseHandle(output_.release())) fileError(GetLastError(), "Cannot close ISFS staging file");
#else
    if (replace) preserveMetadata(directory_.get(), destination_.filename(), output_.get());
    if (::fsync(output_.get()) != 0) fileError(errno, "Cannot flush ISFS staging file");
    staged_ = fileInfo(output_.get());
    if (::close(output_.release()) != 0) fileError(errno, "Cannot close ISFS staging file");
#endif
  }

  void commit(bool replace) {
#ifdef _WIN32
    {
      const Handle verify(CreateFileW(temporary_.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
      if (!verify) fileError(GetLastError(), "Cannot recheck ISFS staging file");
      const auto current = fileInfo(verify.get());
      require(sameFile(staged_, current) &&
              !(current.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
              current.nFileSizeHigh == staged_.nFileSizeHigh && current.nFileSizeLow == staged_.nFileSizeLow &&
              CompareFileTime(&current.ftLastWriteTime, &staged_.ftLastWriteTime) == 0,
              ErrorCode::Conflict, "ISFS staging revision changed");
    }
    const DWORD flags = MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0);
    if (!MoveFileExW(temporary_.c_str(), destination_.c_str(), flags)) {
      const auto error = GetLastError();
      // Existing readers that share deletion can keep reading the old inode
      // under the POSIX rename semantics offered by current NTFS.
      if (!replace || (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION))
        fileError(error, "Cannot publish ISFS project");
      replaceOpenDestination();
    }
    temporary_.clear();
#else
    struct stat parent {}, current {};
    if (::stat(destination_.parent_path().c_str(), &parent) != 0 ||
        ::fstatat(directory_.get(), stageName_.c_str(), &current, AT_SYMLINK_NOFOLLOW) != 0)
      fileError(errno, "Cannot recheck ISFS staging file");
    require(sameFile(parent, fileInfo(directory_.get())) && sameFile(staged_, current) &&
            S_ISREG(current.st_mode) && current.st_size == staged_.st_size &&
#ifdef __APPLE__
            current.st_mtimespec.tv_sec == staged_.st_mtimespec.tv_sec &&
            current.st_mtimespec.tv_nsec == staged_.st_mtimespec.tv_nsec &&
            current.st_ctimespec.tv_sec == staged_.st_ctimespec.tv_sec &&
            current.st_ctimespec.tv_nsec == staged_.st_ctimespec.tv_nsec,
#else
            current.st_mtim.tv_sec == staged_.st_mtim.tv_sec &&
            current.st_mtim.tv_nsec == staged_.st_mtim.tv_nsec &&
            current.st_ctim.tv_sec == staged_.st_ctim.tv_sec &&
            current.st_ctim.tv_nsec == staged_.st_ctim.tv_nsec,
#endif
            ErrorCode::Conflict, "ISFS staging revision changed");
    const auto target = destination_.filename();
    if (replace) {
      if (::renameat(directory_.get(), stageName_.c_str(), directory_.get(), target.c_str()) != 0)
        fileError(errno, "Cannot replace ISFS project");
    } else {
      if (::linkat(directory_.get(), stageName_.c_str(), directory_.get(), target.c_str(), 0) != 0)
        fileError(errno, "Cannot publish new ISFS project");
      if (::unlinkat(directory_.get(), stageName_.c_str(), 0) != 0)
        throw Error(ErrorCode::CommitUncertain, "ISFS project published but temporary cleanup failed");
    }
    temporary_.clear();
    if (::fsync(directory_.get()) != 0)
      throw Error(ErrorCode::CommitUncertain, "ISFS project published but the directory could not be flushed");
#endif
  }

private:
#ifdef _WIN32
  void replaceOpenDestination() {
    const Handle stage(CreateFileW(temporary_.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, OPEN_EXISTING,
                                   FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!stage) fileError(GetLastError(), "Cannot open ISFS staging file for replacement");
    require(sameFile(staged_, fileInfo(stage.get())), ErrorCode::Conflict, "ISFS staging revision changed");
    const auto& newName = destination_.native();
    const auto nameBytes = newName.size() * sizeof(wchar_t);
    const auto size = offsetof(FILE_RENAME_INFO, FileName) + nameBytes + sizeof(wchar_t);
    std::vector<std::max_align_t> storage((size + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
    auto* info = ::new (storage.data()) FILE_RENAME_INFO{};
    info->Flags = FILE_RENAME_FLAG_REPLACE_IF_EXISTS | FILE_RENAME_FLAG_POSIX_SEMANTICS;
    info->FileNameLength = static_cast<DWORD>(nameBytes);
    std::memcpy(info->FileName, newName.c_str(), nameBytes + sizeof(wchar_t));
    if (!SetFileInformationByHandle(stage.get(), FileRenameInfoEx, info, static_cast<DWORD>(size)))
      fileError(GetLastError(), "Cannot replace an open ISFS destination");
    temporary_.clear();
    if (!FlushFileBuffers(stage.get()))
      throw Error(ErrorCode::CommitUncertain, "ISFS project published but the replacement could not be flushed");
  }
  BY_HANDLE_FILE_INFORMATION staged_{};
#else
  Handle directory_;
  struct stat staged_ {};
  fs::path stageName_;
#endif
  fs::path destination_;
  fs::path temporary_;
  Handle lease_;
  Handle output_;
};

void littleEndian(std::string& header, std::size_t offset, std::uint64_t value, unsigned width) {
  for (unsigned i = 0; i < width; ++i) {
    header.at(offset + i) = static_cast<char>(value & 255);
    value >>= 8;
  }
}

void writeDigest(std::string& header, std::size_t offset, std::string_view input) {
  std::array<unsigned char, 32> bytes{};
  picosha2::hash256(input.begin(), input.end(), bytes.begin(), bytes.end());
  std::memcpy(header.data() + offset, bytes.data(), bytes.size());
}

std::string makeHeader(std::string_view id, std::uint64_t indexOffset, std::string_view index, std::size_t count) {
  std::string header(headerSize, '\0');
  std::copy(magic.begin(), magic.end(), header.begin());
  littleEndian(header, 8, 1, 2);
  littleEndian(header, 12, headerSize, 4);
  const auto digit = [](char ch) { return ch <= '9' ? ch - '0' : ch - 'a' + 10; };
  std::size_t byte = 24;
  for (std::size_t i = 0; i < id.size();) {
    if (id[i] == '-') {
      ++i;
      continue;
    }
    header[byte++] = static_cast<char>(digit(id[i]) * 16 + digit(id[i + 1]));
    i += 2;
  }
  littleEndian(header, 40, indexOffset, 8);
  littleEndian(header, 48, index.size(), 8);
  littleEndian(header, 56, count, 4);
  writeDigest(header, 64, index);
  writeDigest(header, 96, header);
  return header;
}

std::string hashBytes(std::string_view content, std::stop_token stop) {
  picosha2::hash256_one_by_one hasher;
  while (!content.empty()) {
    checkStopped(stop);
    const auto block = content.substr(0, ioBlock);
    hasher.process(block.begin(), block.end());
    content.remove_prefix(block.size());
  }
  hasher.finish();
  return picosha2::get_hash_hex_string(hasher);
}

struct PlannedSection {
  Section descriptor;
  std::optional<std::string_view> bytes;
  const Section* clean = nullptr;
};

std::vector<PlannedSection> plan(std::span<const SectionWrite> sections, const Reader* source, std::stop_token stop) {
  require(sections.size() <= maxEntries, ErrorCode::LimitExceeded, "Too many ISFS sections");
  std::vector<PlannedSection> plan;
  plan.reserve(sections.size());
  for (const auto& section : sections) {
    checkStopped(stop);
    Section entry{std::string(section.key), 0, 0, 0, 1, 0, {}, section.required};
    require(isSectionKey(entry.key) && isKnown(entry), ErrorCode::IncompatibleFeature, "Unsupported ISFS section key");
    const auto previous = source ? findSection(source->sections(), section.key) : nullptr;
    require(section.bytes || previous, ErrorCode::MissingReference, "Cannot reuse a missing ISFS section");
    const bool blob = entry.key.starts_with("core.blob/");
    entry.stored = entry.raw = section.bytes ? section.bytes->size() : previous->raw;
    require(entry.raw <= (blob ? maxBlobBytes : maxJsonBytes), ErrorCode::LimitExceeded,
            "ISFS section is too large to write");
    entry.sha256 = section.bytes ? hashBytes(*section.bytes, stop) : previous->sha256;
    plan.push_back({std::move(entry), section.bytes, previous});
  }
  std::sort(plan.begin(), plan.end(), [](const PlannedSection& a, const PlannedSection& b) {
    return a.descriptor.key < b.descriptor.key;
  });
  std::string_view previous;
  std::uint64_t offset = headerSize;
  for (auto& item : plan) {
    auto& entry = item.descriptor;
    require(previous != entry.key, ErrorCode::InvalidDirectory, "Duplicate ISFS section key");
    require(entry.stored <= maxFileBytes - offset, ErrorCode::LimitExceeded, "ISFS file size limit exceeded");
    previous = entry.key;
    entry.offset = offset;
    offset += entry.stored;
  }
  return plan;
}

bool unchanged(const std::vector<PlannedSection>& plan, const Reader& base) {
  return plan.size() == base.sections().size() &&
    std::all_of(plan.begin(), plan.end(), [](const PlannedSection& item) {
      return item.clean && item.clean->raw == item.descriptor.raw &&
        item.clean->sha256 == item.descriptor.sha256 && item.clean->required == item.descriptor.required;
    });
}

std::string serializeIndex(const std::vector<PlannedSection>& plan) {
  auto index = Json::array();
  for (const auto& item : plan) {
    const auto& e = item.descriptor;
    index.push_back(Json{{"codec", e.codec}, {"key", e.key}, {"offset", e.offset}, {"raw", e.raw},
      {"required", e.required}, {"schema", e.schema}, {"sha256", e.sha256}, {"stored", e.stored}});
  }
  return index.dump();
}

} // namespace

SaveStatus saveChecked(const fs::path& path, std::string_view projectId, std::span<const SectionWrite> sections,
                       SaveOptions options, const std::function<void(const Reader&)>& verifyStaged,
                       std::stop_token stop) {
  checkStopped(stop);
  require(isUuid(projectId), ErrorCode::InvalidModel, "Invalid ISFS project UUID");
  const bool update = options.intent == SaveIntent::Update;
  const bool replace = options.intent == SaveIntent::Replace;
  require(!update || options.source, ErrorCode::Conflict, "ISFS update requires an opened revision");
  require(!replace || options.confirmedTarget, ErrorCode::Conflict, "ISFS replacement requires confirmation");
  require(!options.source || !options.source->readOnly(), ErrorCode::IncompatibleFeature,
          "A read-only ISFS revision cannot be rewritten");
  require(!update || WriterAccess::projectId(*options.source) == projectId, ErrorCode::Conflict,
          "ISFS update cannot change project identity");

  const auto destination = destinationPath(path);
  Transaction transaction(destination);
  const auto checkDestination = [&] {
    if (update) WriterAccess::requireCurrent(*options.source, destination, stop);
    if (replace) WriterAccess::requireCurrent(*options.confirmedTarget, destination, stop);
  };
  if (options.intent == SaveIntent::Create) {
    std::error_code ec;
    const auto status = fs::symlink_status(destination, ec);
    if (status.type() != fs::file_type::not_found) {
      if (ec) fileError(ec.value(), "Cannot inspect ISFS destination");
      throw Error(ErrorCode::Conflict, "An ISFS destination already exists");
    }
  }
  checkDestination();
  if (update) (void)options.source->validateAll(stop);
  auto output = plan(sections, options.source, stop);
  if (update && unchanged(output, *options.source)) {
    checkDestination();
    return SaveStatus::Unchanged;
  }

  const auto offset = output.empty() ? headerSize : output.back().descriptor.offset + output.back().descriptor.stored;
  const auto index = serializeIndex(output);
  require(index.size() <= maxDirectoryBytes && index.size() <= maxFileBytes - offset,
          ErrorCode::LimitExceeded, "ISFS directory size limit exceeded");
  const auto header = makeHeader(projectId, offset, index, output.size());
  transaction.begin();
  transaction.write(std::string(headerSize, '\0'));
  for (const auto& item : output) {
    checkStopped(stop);
    if (item.bytes) {
      auto bytes = *item.bytes;
      while (!bytes.empty()) {
        checkStopped(stop);
        const auto block = bytes.substr(0, ioBlock);
        transaction.write(block);
        bytes.remove_prefix(block.size());
      }
    } else {
      WriterAccess::copy(*options.source, *item.clean, [&](std::string_view block) { transaction.write(block); }, stop);
    }
  }
  transaction.write(index);
  transaction.finish(header, replace || update);
  {
    const Reader staged(transaction.temporary(), stop);
    require(staged.validateAll(stop) == Coverage::Complete, ErrorCode::IncompatibleFeature,
            "Cannot validate the staged ISFS file");
    if (verifyStaged) verifyStaged(staged);
  }
  checkDestination();
  checkStopped(stop);
  transaction.commit(replace || update);
  return SaveStatus::Committed;
}

SaveStatus save(const fs::path& path, std::string_view projectId, std::span<const SectionWrite> sections,
                SaveOptions options, std::stop_token stop) {
  return saveChecked(path, projectId, sections, options, {}, stop);
}

} // namespace ImGuiStudio::Isfs

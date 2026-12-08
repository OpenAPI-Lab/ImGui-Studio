#include "isfs_detail.hpp"
#include "isfs_write_detail.hpp"

#include <picosha2.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ImGuiStudio::Isfs {
namespace {

using namespace Detail;
using Digest = std::array<unsigned char, 32>;

Digest digest(std::string_view data, std::stop_token stop) {
  Digest result{};
  picosha2::hash256_one_by_one hasher;
  while (!data.empty()) {
    checkStopped(stop);
    const auto block = data.substr(0, ioBlock);
    hasher.process(block.begin(), block.end());
    data.remove_prefix(block.size());
  }
  hasher.finish();
  hasher.get_hash_bytes(result.begin(), result.end());
  return result;
}

bool matches(std::string_view bytes, const Digest& expected) {
  return std::equal(bytes.begin(), bytes.end(), expected.begin(),
    [](char actual, unsigned char correct) { return static_cast<unsigned char>(actual) == correct; });
}

std::uint64_t littleEndian(std::string_view data) {
  std::uint64_t result = 0;
  for (auto it = data.rbegin(); it != data.rend(); ++it)
    result = (result << 8) | static_cast<unsigned char>(*it);
  return result;
}

#ifdef _WIN32
using FileHandle = HANDLE;
const FileHandle invalidFile = INVALID_HANDLE_VALUE;
void closeFile(FileHandle file) { CloseHandle(file); }

struct Snapshot {
  BY_HANDLE_FILE_INFORMATION info{};
  FILE_BASIC_INFO basic{};
  bool operator==(const Snapshot& other) const noexcept {
    return info.dwVolumeSerialNumber == other.info.dwVolumeSerialNumber &&
      info.nFileIndexHigh == other.info.nFileIndexHigh && info.nFileIndexLow == other.info.nFileIndexLow &&
      size() == other.size() && basic.LastWriteTime.QuadPart == other.basic.LastWriteTime.QuadPart &&
      basic.ChangeTime.QuadPart == other.basic.ChangeTime.QuadPart;
  }
  std::uint64_t size() const noexcept {
    return (std::uint64_t(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
  }
};

Snapshot inspect(FileHandle file) {
  Snapshot result;
  require(GetFileType(file) == FILE_TYPE_DISK &&
          GetFileInformationByHandle(file, &result.info) &&
          GetFileInformationByHandleEx(file, FileBasicInfo, &result.basic, sizeof(result.basic)), ErrorCode::IoError,
          "Cannot inspect ISFS input");
  require(!(result.info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)),
          ErrorCode::IoError, "ISFS input must be a regular file");
  return result;
}

FileHandle openFile(const std::filesystem::path& path) {
  const auto file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
    nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_RANDOM_ACCESS, nullptr);
  if (file == invalidFile)
    throw Error(GetLastError() == ERROR_ACCESS_DENIED ? ErrorCode::PermissionDenied : ErrorCode::IoError,
                "Cannot open ISFS input");
  return file;
}

std::size_t readAt(FileHandle file, std::uint64_t offset, std::span<char> output) {
  LARGE_INTEGER position{};
  position.QuadPart = static_cast<LONGLONG>(offset);
  DWORD count = 0;
  require(SetFilePointerEx(file, position, nullptr, FILE_BEGIN) &&
          ReadFile(file, output.data(), static_cast<DWORD>(output.size()), &count, nullptr),
          ErrorCode::IoError, "Cannot read ISFS input");
  return count;
}
#else
using FileHandle = int;
constexpr FileHandle invalidFile = -1;
void closeFile(FileHandle file) { ::close(file); }

struct Snapshot {
  struct stat info {};
  bool operator==(const Snapshot& other) const noexcept {
#ifdef __APPLE__
    const auto& modified = info.st_mtimespec;
    const auto& otherModified = other.info.st_mtimespec;
    const auto& changed = info.st_ctimespec;
    const auto& otherChanged = other.info.st_ctimespec;
#else
    const auto& modified = info.st_mtim;
    const auto& otherModified = other.info.st_mtim;
    const auto& changed = info.st_ctim;
    const auto& otherChanged = other.info.st_ctim;
#endif
    return info.st_dev == other.info.st_dev && info.st_ino == other.info.st_ino &&
      size() == other.size() && modified.tv_sec == otherModified.tv_sec &&
      modified.tv_nsec == otherModified.tv_nsec && changed.tv_sec == otherChanged.tv_sec &&
      changed.tv_nsec == otherChanged.tv_nsec;
  }
  std::uint64_t size() const noexcept { return static_cast<std::uint64_t>(info.st_size); }
};

Snapshot inspect(FileHandle file) {
  Snapshot result;
  require(::fstat(file, &result.info) == 0, ErrorCode::IoError, "Cannot inspect ISFS input");
  require(S_ISREG(result.info.st_mode) && result.info.st_size >= 0,
          ErrorCode::IoError, "ISFS input must be a regular file");
  return result;
}

FileHandle openFile(const std::filesystem::path& path) {
  const auto file = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
  if (file == invalidFile)
    throw Error(errno == EACCES || errno == EPERM ? ErrorCode::PermissionDenied : ErrorCode::IoError,
                "Cannot open ISFS input");
  return file;
}

std::size_t readAt(FileHandle file, std::uint64_t offset, std::span<char> output) {
  static_assert(sizeof(off_t) >= 8);
  ssize_t count;
  do {
    count = ::pread(file, output.data(), output.size(), static_cast<off_t>(offset));
  } while (count < 0 && errno == EINTR);
  require(count >= 0, ErrorCode::IoError, "Cannot read ISFS input");
  return static_cast<std::size_t>(count);
}
#endif

class Input {
public:
  explicit Input(const std::filesystem::path& path) {
    require(!path.empty() && path.native().find(std::filesystem::path::value_type{}) ==
              std::filesystem::path::string_type::npos, ErrorCode::IoError, "Invalid ISFS input path");
    file_ = openFile(path);
    try {
      revision_ = inspect(file_);
    } catch (...) {
      closeFile(file_);
      throw;
    }
  }
  ~Input() { closeFile(file_); }
  Input(const Input&) = delete;
  Input& operator=(const Input&) = delete;

  std::uint64_t size() const noexcept { return revision_.size(); }
  const Snapshot& revision() const noexcept { return revision_; }

  void requireSameRevision() const {
    require(inspect(file_) == revision_, ErrorCode::Conflict, "ISFS input changed during reading");
  }

  void read(std::uint64_t offset, std::span<char> output, std::stop_token stop) const {
    while (!output.empty()) {
      checkStopped(stop);
      const auto count = readAt(file_, offset, output.first(std::min(ioBlock, output.size())));
      if (count == 0) {
        requireSameRevision();
        throw Error(ErrorCode::IoError, "ISFS input ended unexpectedly");
      }
      output = output.subspan(count);
      offset += count;
    }
  }

  std::string bytes(std::uint64_t offset, std::size_t count, std::stop_token stop) const {
    checkStopped(stop);
    std::string result(count, '\0');
    read(offset, result, stop);
    requireSameRevision();
    return result;
  }

  std::string transfer(std::uint64_t offset, std::uint64_t size, std::span<char> buffer,
                       const std::function<void(std::string_view)>& sink, std::stop_token stop) const {
    picosha2::hash256_one_by_one hasher;
    while (size != 0) {
      const auto count = static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), size));
      const auto block = buffer.first(count);
      read(offset, block, stop);
      hasher.process(block.begin(), block.end());
      if (sink) sink(std::string_view(block.data(), block.size()));
      offset += count;
      size -= count;
    }
    requireSameRevision();
    checkStopped(stop);
    hasher.finish();
    return picosha2::get_hash_hex_string(hasher);
  }

private:
  FileHandle file_ = invalidFile;
  Snapshot revision_{};
};

bool segment(std::string_view text) {
  return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
  });
}

bool domain(std::string_view text) {
  if (text.find('.') == text.npos) return false;
  for (;;) {
    const auto boundary = text.find('.');
    const auto label = text.substr(0, boundary);
    if (!segment(label) || label.front() == '-' || label.back() == '-' || label.find('_') != label.npos)
      return false;
    if (boundary == text.npos) return true;
    text.remove_prefix(boundary + 1);
  }
}

} // namespace

namespace Detail {

bool isSectionKey(std::string_view key) {
  if (key.size() > 255) return false;
  if (key.starts_with("core.window/")) return isUuid(key.substr(12));
  if (key.starts_with("core.blob/")) return isDigest(key.substr(10));
  const auto slash = key.find('/');
  if (key.starts_with("core.")) {
    const auto type = key.substr(5, slash == key.npos ? slash : slash - 5);
    if (type == "window" || type == "blob") return false;
    return segment(type) && (slash == key.npos || segment(key.substr(slash + 1)));
  }
  if (key.starts_with("ext/")) {
    key.remove_prefix(4);
    const auto separator = key.find('/');
    if (separator == key.npos || !domain(key.substr(0, separator))) return false;
    const auto localId = key.substr(separator + 1);
    return localId.size() <= 64 && segment(localId);
  }
  return false;
}

const Section* findSection(std::span<const Section> sections, std::string_view key) {
  const auto found = std::lower_bound(sections.begin(), sections.end(), key,
    [](const Section& entry, std::string_view name) { return entry.key < name; });
  return found != sections.end() && found->key == key ? &*found : nullptr;
}

} // namespace Detail

namespace {

std::uint64_t readInteger(const Json& row, const char* name) {
  const auto it = row.find(name);
  require(it != row.end() && it->is_number_unsigned(), ErrorCode::InvalidDirectory,
          "Invalid directory integer");
  return it->get<std::uint64_t>();
}

Section readEntry(const Json& row) {
  require(row.is_object(), ErrorCode::InvalidDirectory, "Directory entry is not an object");
  const auto key = row.find("key");
  const auto hash = row.find("sha256");
  const auto required = row.find("required");
  require(key != row.end() && key->is_string() && isSectionKey(key->get_ref<const std::string&>()),
          ErrorCode::InvalidDirectory, "Invalid section key");
  require(hash != row.end() && hash->is_string() && isDigest(hash->get_ref<const std::string&>()),
          ErrorCode::InvalidDirectory, "Invalid section checksum");
  require(required != row.end() && required->is_boolean(), ErrorCode::InvalidDirectory,
          "Invalid section criticality");

  const auto schema = readInteger(row, "schema");
  const auto codec = readInteger(row, "codec");
  require(schema > 0 && schema <= UINT16_MAX && codec <= UINT16_MAX, ErrorCode::InvalidDirectory,
          "Section schema or codec is out of range");
  return {key->get<std::string>(), readInteger(row, "offset"), readInteger(row, "stored"),
          readInteger(row, "raw"), static_cast<std::uint16_t>(schema), static_cast<std::uint16_t>(codec),
          hash->get<std::string>(), required->get<bool>()};
}

std::string uuidFromBytes(std::string_view bytes) {
  constexpr char hex[] = "0123456789abcdef";
  std::string result;
  result.reserve(36);
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    if (i == 4 || i == 6 || i == 8 || i == 10) result += '-';
    auto b = static_cast<unsigned char>(bytes[i]);
    result += hex[b >> 4];
    result += hex[b & 15];
  }
  return result;
}

} // namespace

struct Reader::State {
  explicit State(const std::filesystem::path& path, std::stop_token stop) : input(path) {
    const auto prefix = input.bytes(0, static_cast<std::size_t>(std::min<std::uint64_t>(input.size(), headerSize)), stop);
    HeaderInfo header = readHeader(prefix, stop);
    readDirectory(header, stop);
  }

  struct HeaderInfo {
    std::uint64_t bytes;
    std::uint64_t directoryOffset;
    std::uint64_t directoryBytes;
    std::uint64_t count;
    std::string directoryHash;
  };

  HeaderInfo readHeader(std::string_view prefix, std::stop_token stop) {
    if (prefix.size() < magic.size() && prefix.size() >= 4 && magic.starts_with(prefix))
      throw Error(ErrorCode::InvalidHeader, "Truncated ISFS signature");
    require(prefix.starts_with(magic), ErrorCode::NotIsfs, "ISFS signature not found");
    require(prefix.size() >= 10, ErrorCode::InvalidHeader, "Truncated ISFS version");
    require(littleEndian(prefix.substr(8, 2)) == 1, ErrorCode::IncompatibleFeature, "Unsupported ISFS major version");
    require(prefix.size() == headerSize, ErrorCode::InvalidHeader, "Truncated ISFS header");
    require(input.size() <= maxFileBytes, ErrorCode::LimitExceeded, "ISFS file size limit exceeded");

    const auto length = littleEndian(prefix.substr(12, 4));
    require(length >= headerSize && length <= 4096 && length <= input.size(),
            ErrorCode::InvalidHeader, "Invalid ISFS header size");
    auto header = length == headerSize ? std::string(prefix) : input.bytes(0, static_cast<std::size_t>(length), stop);
    const std::string expected = header.substr(96, 32);
    std::fill_n(header.begin() + 96, 32, '\0');
    require(matches(expected, digest(header, stop)), ErrorCode::IntegrityFailure, "ISFS header checksum mismatch");
    headerDigest = expected;

    minor = static_cast<std::uint16_t>(littleEndian(prefix.substr(10, 2)));
    const auto required = littleEndian(prefix.substr(16, 4));
    const auto optional = littleEndian(prefix.substr(20, 4));
    if (minor == 0)
      require(length == headerSize && !required && !optional && littleEndian(prefix.substr(60, 4)) == 0,
              ErrorCode::InvalidHeader, "Invalid ISFS 1.0 header fields");
    require(!required, ErrorCode::IncompatibleFeature, "Unknown required ISFS header feature");
    readonly = minor != 0;

    projectId = uuidFromBytes(prefix.substr(24, 16));
    require(isUuid(projectId), ErrorCode::InvalidHeader, "Invalid ISFS project UUID");

    return {length, littleEndian(prefix.substr(40, 8)), littleEndian(prefix.substr(48, 8)),
            littleEndian(prefix.substr(56, 4)), std::string(prefix.substr(64, 32))};
  }

  void readDirectory(const HeaderInfo& header, std::stop_token stop) {
    require(header.directoryOffset >= header.bytes && header.directoryOffset <= input.size() &&
              header.directoryBytes == input.size() - header.directoryOffset,
            ErrorCode::InvalidDirectory, "Invalid ISFS directory range");
    require(header.directoryBytes <= maxDirectoryBytes && header.count <= maxEntries,
            ErrorCode::LimitExceeded, "ISFS directory size limit exceeded");
    const auto data = input.bytes(header.directoryOffset, static_cast<std::size_t>(header.directoryBytes), stop);
    require(matches(header.directoryHash, digest(data, stop)), ErrorCode::IntegrityFailure,
            "ISFS directory checksum mismatch");
    const auto index = readJson(data, ErrorCode::InvalidDirectory, stop, static_cast<std::size_t>(header.count));

    entries.reserve(index.size());
    auto offset = header.bytes;
    std::uint64_t totalRaw = 0;
    for (const auto& row : index) {
      checkStopped(stop);
      auto section = readEntry(row);
      const bool blob = section.key.starts_with("core.blob/");
      const bool known = isKnown(section);
      require(entries.empty() || entries.back().key < section.key, ErrorCode::InvalidDirectory,
              "ISFS section keys must be unique and ordered");
      require(section.offset == offset && section.stored <= header.directoryOffset - offset,
              ErrorCode::InvalidDirectory, "Invalid ISFS section range");
      require(section.codec != 0 || section.stored == section.raw, ErrorCode::InvalidDirectory,
              "Stored and decoded sizes differ for an uncompressed section");
      require(section.raw <= (known && !blob ? maxJsonBytes : maxBlobBytes) &&
              section.raw <= maxFileBytes - totalRaw, ErrorCode::LimitExceeded,
              "ISFS decoded section size limit exceeded");
      require(!section.required || known, ErrorCode::IncompatibleFeature, "Unknown required ISFS section feature");
      if (blob && section.codec == 0)
        require(section.sha256 == section.key.substr(10), ErrorCode::InvalidDirectory,
                "Blob key does not match its checksum");
      readonly = readonly || !known || row.size() != 8;
      offset += section.stored;
      totalRaw += section.raw;
      entries.push_back(std::move(section));
    }
    require(offset == header.directoryOffset, ErrorCode::InvalidDirectory, "ISFS index does not cover the payload");
    for (const auto name : {"core.meta", "core.design", "core.catalog"}) {
      const auto* entry = findSection(entries, name);
      require(entry && entry->required, ErrorCode::InvalidDirectory, "Missing required ISFS section");
    }
  }

  Input input;
  std::uint16_t minor = 0;
  bool readonly = false;
  std::string projectId;
  std::string headerDigest;
  std::vector<Section> entries;
};

Reader::Reader(const std::filesystem::path& path, std::stop_token stop)
    : state_(std::make_unique<State>(path, stop)) {}

Reader::~Reader() = default;
Reader::Reader(Reader&&) noexcept = default;
Reader& Reader::operator=(Reader&&) noexcept = default;

std::uint16_t Reader::minorVersion() const noexcept { return state_->minor; }
bool Reader::readOnly() const noexcept { return state_->readonly; }
std::span<const Section> Reader::sections() const noexcept { return state_->entries; }

Metadata Reader::readMetadata(std::stop_token stop) const {
  return metadata(readJson(readSection("core.meta", stop), ErrorCode::InvalidModel, stop), state_->projectId);
}

std::string Reader::readSection(std::string_view key, std::stop_token stop) const {
  const auto* entry = findSection(sections(), key);
  require(entry != nullptr, ErrorCode::MissingReference, "ISFS section was not found");
  require(isKnown(*entry), ErrorCode::IncompatibleFeature, "Unsupported ISFS section schema or codec");
  require(entry->stored <= maxJsonBytes, ErrorCode::LimitExceeded, "ISFS buffered read limit exceeded");
  auto bytes = state_->input.bytes(entry->offset, static_cast<std::size_t>(entry->stored), stop);
  require(picosha2::bytes_to_hex_string(digest(bytes, stop)) == entry->sha256, ErrorCode::IntegrityFailure,
          "ISFS section checksum mismatch");
  checkStopped(stop);
  return bytes;
}

Coverage Reader::validateAll(std::stop_token stop) const {
  // Known JSON sections are hashed while loading their models. Read all other
  // sections in bounded blocks, including opaque optional data.
  auto buffer = std::make_unique<char[]>(ioBlock);
  for (const auto& entry : sections()) {
    checkStopped(stop);
    if (isKnown(entry) && !entry.key.starts_with("core.blob/")) continue;
    require(state_->input.transfer(entry.offset, entry.stored, {buffer.get(), ioBlock}, {}, stop) ==
              entry.sha256, ErrorCode::IntegrityFailure,
            "ISFS section checksum mismatch");
  }
  validateModel(*this, state_->projectId, stop);
  state_->input.requireSameRevision();
  checkStopped(stop);
  return readOnly() ? Coverage::KnownSectionsOnly : Coverage::Complete;
}

namespace {

std::string wholeDigest(const Input& input, std::stop_token stop) {
  require(input.size() <= maxFileBytes, ErrorCode::LimitExceeded, "ISFS replacement size limit exceeded");
  auto block = std::make_unique<char[]>(ioBlock);
  return input.transfer(0, input.size(), {block.get(), ioBlock}, {}, stop);
}

void requireRegularTarget(const std::filesystem::path& path) {
  std::error_code ec;
  const auto status = std::filesystem::symlink_status(path, ec);
  if (status.type() == std::filesystem::file_type::not_found || !ec)
    require(std::filesystem::is_regular_file(status), ErrorCode::Conflict, "ISFS destination changed");
}

} // namespace

struct DestinationRevision::State {
  State(const Input& input, std::stop_token stop) : stamp(input.revision()), digest(wholeDigest(input, stop)) {}
  State(const Input& input, std::string hash) : stamp(input.revision()), digest(std::move(hash)) {}

  Snapshot stamp;
  std::string digest;
};

DestinationRevision::DestinationRevision(const std::filesystem::path& path, std::stop_token stop)
    : state_(std::make_shared<State>(Input(path), stop)) {}

DestinationRevision::DestinationRevision(std::shared_ptr<const State> state) : state_(std::move(state)) {}

std::pair<std::string, DestinationRevision> WriterAccess::readLegacyInput(const std::filesystem::path& path,
                                                                         std::stop_token stop) {
  const Input input(path);
  require(input.size() <= maxJsonBytes, ErrorCode::LimitExceeded, "Legacy project exceeds the JSON size limit");
  auto bytes = input.bytes(0, static_cast<std::size_t>(input.size()), stop);
  auto hash = picosha2::bytes_to_hex_string(digest(bytes, stop));
  auto revision = std::make_shared<DestinationRevision::State>(input, std::move(hash));
  return {std::move(bytes), DestinationRevision(std::move(revision))};
}

std::string_view WriterAccess::projectId(const Reader& reader) { return reader.state_->projectId; }

void WriterAccess::requireCurrent(const Reader& reader, const std::filesystem::path& path, std::stop_token stop) {
  requireRegularTarget(path);
  const Input current(path);
  require(current.revision() == reader.state_->input.revision() &&
          current.bytes(96, 32, stop) == reader.state_->headerDigest,
          ErrorCode::Conflict, "ISFS destination no longer matches the opened revision");
}

void WriterAccess::requireCurrent(const DestinationRevision& revision, const std::filesystem::path& path,
                                  std::stop_token stop) {
  requireRegularTarget(path);
  const Input current(path);
  require(current.revision() == revision.state_->stamp && wholeDigest(current, stop) == revision.state_->digest,
          ErrorCode::Conflict, "ISFS destination no longer matches the confirmed revision");
}

void WriterAccess::copy(const Reader& reader, const Section& entry,
                        const std::function<void(std::string_view)>& sink, std::stop_token stop) {
  auto buffer = std::make_unique<char[]>(ioBlock);
  require(reader.state_->input.transfer(entry.offset, entry.stored, {buffer.get(), ioBlock}, sink, stop) ==
            entry.sha256, ErrorCode::IntegrityFailure, "Cannot copy an ISFS section with a bad checksum");
}

} // namespace ImGuiStudio::Isfs

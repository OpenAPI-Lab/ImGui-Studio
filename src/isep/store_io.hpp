#pragma once
#include "compiler.hpp"
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
// clang-format off
#include <windows.h>
// clang-format on
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ImGuiStudio::Isep::StoreIo {
namespace fs = std::filesystem;
inline void io(bool ok, const char *message) { check(ok, Code::IoFailure, message); }
inline std::string nonce() {
  check(sodium_init() >= 0, Code::IntegrityFailure, "Cannot initialize sodium");
  std::array<unsigned char, 16> bytes;
  randombytes_buf(bytes.data(), bytes.size());
  return hex(bytes);
}
inline bool digestName(std::string_view name) {
  return name.size() == 64 && name.find_first_not_of("0123456789abcdef") == name.npos;
}
#ifdef _WIN32
using Native = HANDLE;
inline const Native invalid = INVALID_HANDLE_VALUE;
inline void close(Native fd) { CloseHandle(fd); }
#else
using Native = int;
inline constexpr Native invalid = -1;
inline void close(Native fd) { ::close(fd); }
#endif
struct Handle {
  Native fd = invalid;
  explicit Handle(Native value = invalid) : fd(value) {}
  Handle(Handle &&other) noexcept : fd(std::exchange(other.fd, invalid)) {}
  Handle(const Handle &) = delete;
  Handle &operator=(const Handle &) = delete;
  ~Handle() {
    if (fd != invalid)
      close(fd);
  }
};
inline void ordinary(const Handle &file, bool directory) {
  io(file.fd != invalid, "Cannot open store item");
#ifdef _WIN32
  BY_HANDLE_FILE_INFORMATION info{};
  io(GetFileInformationByHandle(file.fd, &info) != 0, "Cannot inspect store item");
  check(!(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
            bool(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == directory &&
            (directory || info.nNumberOfLinks == 1),
        Code::UnsafePath, "Redirected or non-ordinary store item");
#else
  struct stat info{};
  io(::fstat(file.fd, &info) == 0, "Cannot inspect store item");
  check((directory ? S_ISDIR(info.st_mode) : S_ISREG(info.st_mode) && info.st_nlink == 1) &&
            info.st_uid == ::geteuid() && !(info.st_mode & 0077),
        Code::UnsafePath, "Store item is not private");
#endif
}
enum class Open { Read, Create, Lock };
class Directory {
  fs::path path_;
  Handle handle_;
  static Handle directory(const fs::path &path) {
#ifdef _WIN32
    return Handle(CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES | READ_CONTROL, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                              nullptr));
#else
    return Handle(::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
#endif
  }
  Directory(fs::path path, Handle handle) : path_(std::move(path)), handle_(std::move(handle)) {
    ordinary(handle_, true);
  }

public:
  explicit Directory(const fs::path &path) : Directory(path, directory(path)) {}
  Native handle() const {return handle_.fd;}
  const fs::path &path() const { return path_; }
  bool exists(std::string_view name) const {
#ifdef _WIN32
    if (GetFileAttributesW((path_ / name).c_str()) != INVALID_FILE_ATTRIBUTES)
      return true;
    io(GetLastError() == ERROR_FILE_NOT_FOUND, "Cannot inspect store name");
#else
    struct stat status{};
    if (::fstatat(handle_.fd, std::string(name).c_str(), &status, AT_SYMLINK_NOFOLLOW) == 0)
      return true;
    io(errno == ENOENT, "Cannot inspect store name");
#endif
    return false;
  }
  Directory child(const std::string &name, bool create = false) const {
#ifdef _WIN32
    if (create)
      io(CreateDirectoryW((path_ / name).c_str(), nullptr) != 0,
         "Cannot create private transaction directory");
    return Directory(path_ / name);
#else
    if (create)
      io(::mkdirat(handle_.fd, name.c_str(), 0700) == 0, "Cannot create private transaction directory");
    return Directory(path_ / name, Handle(::openat(handle_.fd, name.c_str(),
                                                   O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW)));
#endif
  }
  Handle open(const std::string &name, Open mode) const {
#ifdef _WIN32
    DWORD access = mode == Open::Read ? GENERIC_READ : GENERIC_READ | GENERIC_WRITE;
    DWORD creation = mode == Open::Read ? OPEN_EXISTING : mode == Open::Create ? CREATE_NEW : OPEN_ALWAYS;
    auto handle =
        Handle(CreateFileW((path_ / name).c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           creation, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
#else
    int flags = mode == Open::Read     ? O_RDONLY
                : mode == Open::Create ? O_WRONLY | O_CREAT | O_EXCL
                                       : O_RDWR | O_CREAT;
    auto handle =
        Handle(::openat(handle_.fd, name.c_str(), flags | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600));
#endif
    ordinary(handle, false);
    return handle;
  }
  void sync() const {
#ifndef _WIN32
    io(::fsync(handle_.fd) == 0, "Cannot flush store directory");
#endif
  }
  void rename(const std::string &old, const Directory &target, const std::string &name, bool replace) const {
    if (!replace)
      check(!target.exists(name), Code::StoreConflict, "Store object already exists");
#ifdef _WIN32
    io(MoveFileExW((path_ / old).c_str(), (target.path_ / name).c_str(),
                   MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0)) != 0,
       "Cannot publish store item");
#else
    io(::renameat(handle_.fd, old.c_str(), target.handle_.fd, name.c_str()) == 0,
       "Cannot publish store item");
#endif
  }
  void unlink(const std::string &name, bool directory = false) const noexcept {
#ifdef _WIN32
    if (directory)
      RemoveDirectoryW((path_ / name).c_str());
    else
      DeleteFileW((path_ / name).c_str());
#else
    ::unlinkat(handle_.fd, name.c_str(), directory ? AT_REMOVEDIR : 0);
#endif
  }
};
inline Handle lease(const Directory &root, bool exclusive, const char *name = "lease") {
  auto lock = root.open(name, Open::Lock);
#ifdef _WIN32
  OVERLAPPED offset{};
  bool ok = LockFileEx(lock.fd, LOCKFILE_FAIL_IMMEDIATELY | (exclusive ? LOCKFILE_EXCLUSIVE_LOCK : 0), 0, 1,
                       0, &offset) != 0;
#else
  bool ok = ::flock(lock.fd, (exclusive ? LOCK_EX : LOCK_SH) | LOCK_NB) == 0;
#endif
  check(ok, Code::InUse, "ISEP profile is in use");
  return lock;
}
inline size_t read(const Handle &handle, std::span<unsigned char> target) {
#ifdef _WIN32
  DWORD size = 0;
  io(ReadFile(handle.fd, target.data(), static_cast<DWORD>(target.size()), &size, nullptr) != 0,
     "Cannot read store item");
  return size;
#else
  ssize_t size;
  do {
    size = ::read(handle.fd, target.data(), target.size());
  } while (size < 0 && errno == EINTR);
  io(size >= 0, "Cannot read store item");
  return static_cast<size_t>(size);
#endif
}
inline void write(const Handle &handle, Bytes data) {
  while (!data.empty()) {
#ifdef _WIN32
    DWORD size = 0;
    io(WriteFile(handle.fd, data.data(), static_cast<DWORD>(data.size()), &size, nullptr) != 0 && size,
       "Cannot write store item");
#else
    auto size = ::write(handle.fd, data.data(), data.size());
    if (size < 0 && errno == EINTR)
      continue;
    io(size > 0, "Cannot write store item");
#endif
    data = data.subspan(size);
  }
}
inline Bytes bytes(std::string_view s) {
  return {reinterpret_cast<const unsigned char *>(s.data()), s.size()};
}
inline void flush(const Handle &handle) {
#ifdef _WIN32
  io(FlushFileBuffers(handle.fd) != 0, "Cannot flush store file");
#else
  io(::fsync(handle.fd) == 0, "Cannot flush store file");
#endif
}
inline std::string contents(const Directory &root, const std::string &name, U64 max) {
  auto file = root.open(name, Open::Read);
  std::array<unsigned char, 32768> buffer;
  std::string result;
  while (auto n = read(file, buffer)) {
    quota("store file", result.size() + n, max);
    result.append(reinterpret_cast<const char *>(buffer.data()), n);
  }
  return result;
}
inline void writeFile(const Directory &root, const std::string &name, std::string_view data) {
  auto file = root.open(name, Open::Create);
  write(file, bytes(data));
  flush(file);
}
inline void replace(const Directory &root, const std::string &name, std::string_view data) {
  auto temp = "write-" + nonce();
  try {
    writeFile(root, temp, data);
    root.rename(temp, root, name, true);
  } catch (...) {
    root.unlink(temp);
    throw;
  }
}
} // namespace ImGuiStudio::Isep::StoreIo

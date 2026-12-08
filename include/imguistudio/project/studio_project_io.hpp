#pragma once

#include "studio_serialization.hpp"
#include "studio_utf8_path.hpp"

#include <filesystem>
#include <fstream>
#include <system_error>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace ImGuiStudio {

struct TextFileResult {
  std::string text;
  std::string error;
  explicit operator bool() const { return error.empty(); }
};

inline TextFileResult readTextFile(const std::filesystem::path& path, size_t limit) {
  try {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) return {{}, "Cannot open file"};
    std::string text;
    std::array<char, 8192> buffer{};
    while (stream) {
      stream.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
      const auto count = static_cast<size_t>(stream.gcount());
      if (text.size() + count > limit) return {{}, "File exceeds size limit"};
      text.append(buffer.data(), count);
    }
    if (stream.bad()) return {{}, "Failed reading file"};
    return {std::move(text), {}};
  } catch (const std::exception& e) { return {{}, e.what()}; }
}

inline ProjectLoadResult loadProjectFile(const std::filesystem::path& path) {
  auto input = readTextFile(path, ProjectJson::kMaxProjectBytes);
  if (!input) return {std::nullopt, {}, input.error};
  return parseProject(input.text);
}

struct ProjectSaveResult {
  bool ok = false;
  std::string error;
  explicit operator bool() const { return ok; }
};

// Only a temporary sibling is written. The destination is replaced after the
// complete file has been flushed; failure leaves the existing destination intact.
inline std::string fileWriteError(std::error_code error) {
#if defined(_WIN32)
  if (error.category() == std::system_category()) {
    switch (error.value()) {
      case ERROR_ALREADY_EXISTS: case ERROR_FILE_EXISTS: error = std::make_error_code(std::errc::file_exists); break;
      case ERROR_ACCESS_DENIED: case ERROR_WRITE_PROTECT: error = std::make_error_code(std::errc::permission_denied); break;
      case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: case ERROR_INVALID_DRIVE:
        error = std::make_error_code(std::errc::no_such_file_or_directory); break;
      case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL: error = std::make_error_code(std::errc::no_space_on_device); break;
      case ERROR_SHARING_VIOLATION: return "Another application has this file open. Close it and try again, or save a copy.";
      case ERROR_INVALID_NAME: return "The location or filename is invalid. Check the path and try again.";
    }
  }
#endif
  if (error == std::errc::file_exists)
    return "A file already exists at this location. Choose a different name or location.";
  if (error == std::errc::permission_denied)
    return "Studio cannot write here. Check the folder permissions or choose a different location.";
  if (error == std::errc::no_such_file_or_directory || error == std::errc::not_a_directory)
    return "The destination folder is unavailable. Check the path or choose another folder.";
  if (error == std::errc::no_space_on_device)
    return "The drive is full. Free some space or choose another drive.";
  return error.message();
}

inline ProjectSaveResult writeTextFileAtomically(const std::string& bytes,
    const std::filesystem::path& destination, size_t limit = ProjectJson::kMaxProjectBytes,
    bool replace = true) {
  std::filesystem::path temporary;
  bool ownsTemporary = false;
  auto cleanup = [&] {
    if (ownsTemporary) {
      std::error_code ignored;
      std::filesystem::remove(temporary, ignored);
    }
  };
  try {
    if (bytes.size() > limit) return {false, "File exceeds size limit"};
    if (destination.empty() || destination.filename().empty()) return {false, "Choose a project filename"};
    temporary = destination;
    temporary += "." + nextId("saving") + ".tmp";
#if defined(_WIN32)
    const HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr,
                                    CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
      return {false, fileWriteError({static_cast<int>(GetLastError()), std::system_category()})};
    ownsTemporary = true;
    size_t offset = 0;
    bool written = true;
    DWORD error = ERROR_SUCCESS;
    while (offset < bytes.size()) {
      DWORD count = 0;
      if (!WriteFile(file, bytes.data() + offset, static_cast<DWORD>(bytes.size() - offset), &count, nullptr) || count == 0) {
        error = GetLastError(); written = false; break;
      }
      offset += count;
    }
    if (written && !FlushFileBuffers(file)) { error = GetLastError(); written = false; }
    if (!CloseHandle(file)) { error = GetLastError(); written = false; }
    if (!written) { cleanup(); return {false, fileWriteError({static_cast<int>(error), std::system_category()})}; }
    if (!MoveFileExW(temporary.c_str(), destination.c_str(),
                    MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0))) {
      error = GetLastError(); cleanup();
      return {false, fileWriteError({static_cast<int>(error), std::system_category()})};
    }
#else
    const int file = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (file < 0) return {false, fileWriteError({errno, std::generic_category()})};
    ownsTemporary = true;
    size_t offset = 0;
    int error = 0;
    while (offset < bytes.size()) {
      const auto count = ::write(file, bytes.data() + offset, bytes.size() - offset);
      if (count < 0 && errno == EINTR) continue;
      if (count <= 0) { error = count < 0 ? errno : EIO; break; }
      offset += static_cast<size_t>(count);
    }
    if (!error && ::fsync(file) != 0) error = errno;
    if (::close(file) != 0 && !error) error = errno;
    if (error) { cleanup(); return {false, fileWriteError({error, std::generic_category()})}; }
    std::error_code renameError;
    if (replace) std::filesystem::rename(temporary, destination, renameError);
    else {
      if (::link(temporary.c_str(), destination.c_str()) != 0)
        renameError = std::error_code(errno, std::generic_category());
      cleanup();
    }
    if (renameError) { cleanup(); return {false, fileWriteError(renameError)}; }
#endif
    ownsTemporary = false;
    return {true, {}};
  } catch (const std::exception& e) {
    cleanup();
    return {false, e.what()};
  }
}

inline ProjectSaveResult saveProjectFile(const StudioProject& project,
                                         const std::filesystem::path& destination, bool replace = true) {
  try {
    const auto json = projectToJson(project);
    const auto check = projectFromJson(json);
    if (!check) return {false, "Cannot save invalid project: " + check.error};
    return writeTextFileAtomically(json.dump(2) + "\n", destination, ProjectJson::kMaxProjectBytes, replace);
  } catch (const std::exception& e) { return {false, e.what()}; }
}

} // namespace ImGuiStudio

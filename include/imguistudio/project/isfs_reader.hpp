#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>

namespace ImGuiStudio::Isfs {

enum class ErrorCode {
  NotIsfs, InvalidHeader, InvalidDirectory, IntegrityFailure, InvalidModel,
  IncompatibleFeature, LimitExceeded, MissingReference, PermissionDenied, IoError,
  Conflict, Cancelled, Busy, NoSpace, CommitUncertain
};

class Error : public std::runtime_error {
public:
  Error(ErrorCode code, const char* message) : std::runtime_error(message), code_(code) {}
  ErrorCode code() const noexcept { return code_; }

private:
  ErrorCode code_;
};

struct Section {
  std::string key;
  std::uint64_t offset = 0;
  std::uint64_t stored = 0;
  std::uint64_t raw = 0;
  std::uint16_t schema = 0;
  std::uint16_t codec = 0;
  std::string sha256;
  bool required = false;
};

struct Metadata {
  std::string id;
  std::string name;
};

enum class Coverage { Complete, KnownSectionsOnly };

// Holds one open file revision and its checked index. Use from one thread at a
// time. Opening reads the header and index only. It never resolves project paths.
class Reader {
public:
  explicit Reader(const std::filesystem::path& path, std::stop_token stop = {});
  ~Reader();
  Reader(Reader&&) noexcept;
  Reader& operator=(Reader&&) noexcept;

  std::uint16_t minorVersion() const noexcept;
  bool readOnly() const noexcept;
  std::span<const Section> sections() const noexcept;

  Metadata readMetadata(std::stop_token stop = {}) const;

  // Returns stored bytes for a supported section after verifying integrity.
  // Small reads are bounded at 32 MiB. validateAll streams larger sections.
  // Structured payloads require semantic validation before use as a model.
  std::string readSection(std::string_view key, std::stop_token stop = {}) const;

  // Checks all stored digests and the schemas and links this reader understands.
  // Relative and external file availability belongs to the application.
  Coverage validateAll(std::stop_token stop = {}) const;

private:
  friend struct WriterAccess;
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace ImGuiStudio::Isfs

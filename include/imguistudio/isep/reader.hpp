#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <set>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace ImGuiStudio::Isep {
enum class Code {
  InvalidFormat,
  UnsupportedFormat,
  InvalidManifest,
  IntegrityFailure,
  UnsafePath,
  LimitExceeded,
  Cancelled,
  IoFailure,
  Revoked,
  UnsupportedVariant,
  UntrustedPublisher,
  DependencyConflict,
  ResolutionLimit,
  MissingExternal,
  PermissionDenied,
  StoreConflict,
  InUse,
  CommitUncertain,
  InsufficientSpace
};
struct Error : std::runtime_error {
  Code code;
  Error(Code c, const std::string &why) : std::runtime_error(why), code(c) {}
};
struct Member {
  std::string path;
  std::uint64_t offset, stored, plain;
  unsigned codec;
};
struct Policy {
  std::set<std::string> hostFeatures, revokedKeys;
  std::set<std::string> readerFeatures;
  // Look up a handler by verified identity, contribution (empty for package) and exact key.
  // No authenticated identity is available for unsigned inputs.
  std::function<bool(std::string_view, std::string_view, std::string_view)> criticalExtension;
  std::function<bool(std::string_view, std::string_view)> validateFeature;
  bool allowDevelopment = false;
  std::function<bool(std::string_view)> studioRange;
  std::string lastProofHash;
  std::size_t lastSequence = 0;
};
// Expectations supplied by a trusted catalog client for one private staged file.
// Matching these fields is independent of metadata and publisher authorization.
struct CatalogArtifact {
  std::uint64_t length;
  std::string sha256, manifestSha256;
  std::string publisherId, packageId, version;
  std::uint64_t authorizedMaximum = 4ull << 30;
};
std::uint64_t checkedCatalogBytes(std::uint64_t received, std::uint64_t block, std::uint64_t expected);
void checkCatalogSize(const CatalogArtifact &);
using CatalogSink = std::function<void(std::span<const unsigned char>)>;
void verifyCatalogStream(const CatalogArtifact &, const std::function<void(const CatalogSink &)> &source,
                         const CatalogSink &writer, const std::function<bool()> &cancelled);
struct Inspection {
  std::string manifest;
  std::string signer; // Verified SHA-256 fingerprint. Trust is a separate decision.
  std::vector<std::string> missingHost, unavailableContributions, missingRequired;
  // The caller supplies the effective selection, including transitive requirements.
  void checkHost(std::span<const std::string> selected = {}) const;
};
class Reader {
public:
  explicit Reader(const std::filesystem::path &, const Policy & = {}, std::stop_token = {});
  Reader(const std::filesystem::path &, const Policy &, std::stop_token, const CatalogArtifact &);
  ~Reader();
  const Inspection &inspection() const;
  std::span<const Member> members() const;
  // Single-threaded. Selection checks exactly the requested ordinals.
  void verify(std::span<const std::size_t>, std::stop_token = {});
  void verifyAll(std::stop_token = {});
  std::vector<unsigned char> read(std::size_t, std::stop_token = {});
  // The sink must be private staging. Discard its output if this operation throws.
  void verifyTo(std::size_t, const std::function<void(std::span<const unsigned char>)> &,
                std::stop_token = {});

private:
  struct State;
  std::unique_ptr<State> state;
};
} // namespace ImGuiStudio::Isep

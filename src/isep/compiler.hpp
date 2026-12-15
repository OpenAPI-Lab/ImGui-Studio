#pragma once
#include "detail.hpp"
#include <istream>
#include <nlohmann/json.hpp>

namespace ImGuiStudio::Isep {
using Json = nlohmann::json;
inline std::filesystem::path utf8Path(const std::string &path) {
  check(path.find('\0') == path.npos, Code::UnsafePath, "Invalid filesystem path");
  return std::filesystem::path(std::u8string(path.begin(), path.end()));
}
inline bool extensionAbiSupports(const Json &host,const Json &required) {
  return host.is_object() && required.is_object() && host.contains("major") &&
         host.contains("minimumMinor") && required.contains("major") && required.contains("minimumMinor") &&
         host.at("major") == required.at("major") && host.at("minimumMinor").is_number_integer() &&
         required.at("minimumMinor").is_number_integer() && required.at("minimumMinor") >= 0 &&
         host.at("minimumMinor") >= required.at("minimumMinor") &&
         (!required.contains("bridgeFingerprint") ||
          (host.contains("bridgeFingerprint") && host.at("bridgeFingerprint") == required.at("bridgeFingerprint")));
}

std::string canonicalAuthoring(std::string_view, std::stop_token = {});
int compareVersions(std::string_view, std::string_view);
bool matchesVersion(std::string_view, std::string_view);

using PublicKey = std::array<unsigned char, 32>;
using Signature = std::array<unsigned char, 64>;
struct Signer {
  PublicKey key{};
  std::function<Signature(Bytes)> sign;
};
std::string readAuthoring(const std::filesystem::path &, U64 max = 4 * MiB);
Json canonicalInput(const std::filesystem::path &);
Json assemble(const Json &recipe, const std::filesystem::path &root, const std::filesystem::path &output,
              const Policy &, const Signer * = nullptr, std::stop_token = {}, bool publish = true);
Json resolve(const Json &request, const std::filesystem::path &root, std::stop_token = {},
             const std::filesystem::path *draft = nullptr, bool verifyCandidates = true,
             const std::map<std::string, std::filesystem::path> *installedSources = nullptr);
Json identityRecord(const Json &body, std::span<const Signer> signers);
} // namespace ImGuiStudio::Isep

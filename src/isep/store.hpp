#pragma once
#include "imguistudio/isep/reader.hpp"
#include <nlohmann/json.hpp>
#include <tuple>

namespace ImGuiStudio::Isep {
using Json = nlohmann::json;
class NativeSession;
struct CatalogSelection {
  std::string origin, channel;
  CatalogArtifact artifact;
};
using CatalogRevocations = std::set<std::tuple<std::string, std::string, std::string>>;
struct Trust {
  std::set<std::string> nativeKeys;
  std::set<std::string> publishers;
  std::set<std::string> localManifests;
  std::set<std::string> revokedKeys;
  Json identityState = Json::object();
  std::string studio, os, architecture;
  std::set<std::string> features, permissions;
  Json externals = Json::object();
  std::vector<CatalogSelection> catalogTargets;
  // Restrictions learned from authenticated catalogs, scoped to origin and digest.
  CatalogRevocations catalogRevocations;
  std::set<std::tuple<std::string, std::string, std::string>> approvedCatalogArtifacts;
};
struct InstallationPlan {
  std::filesystem::path sourceRoot;
  Json request, selection, review;
  std::string expected, confirmation;
};
enum class Progress { Prepared, BeforeSwap, AfterSwap };
using Checkpoint = std::function<void(Progress)>;
struct Selection {
  std::string generation;
  Json packages = Json::object();
  bool safeMode = false;
  std::string recovery;
};
struct FontContent {
  std::string label, bytes, notice;
  bool embeddingReviewAvailable = false;
};
struct Widget {
  Json reference;
  std::string label;
  float initial = 0, minimum = 0, maximum = 1;
  bool cppExport = false;
  bool preferred = true;
  bool native = false;
  uint32_t reloadSchema = 0;
};
// An operation uses one immutable selection. Release it when the operation ends.
// Consumers acquire each artifact they use against the same generation.
// Resource reads are single-threaded and the sink must write to private staging.
class ContributionLease {
public:
  const Json &selection() const;
  const Json &adapter() const;
  Json licenseDocuments() const;
  void verifyAuthorized() const;
  std::string readResource(std::string_view role,size_t maximumBytes,
                           std::stop_token = {}) const;
  void verifyResource(std::string_view role,
                      const std::function<void(std::span<const unsigned char>)> &,
                      std::stop_token = {}) const;

private:
  friend class Store;
  struct State;
  explicit ContributionLease(std::shared_ptr<State>);
  std::shared_ptr<State> state_;
};
struct ContributionUse {
  std::string_view generation, package, contribution, role;
  std::string_view targetOs{}, targetArch{}, target{};
};
class Store {
public:
  explicit Store(std::filesystem::path directory);
  Selection inspect() const;
  InstallationPlan plan(const Json &request,
                        const std::filesystem::path &sourceRoot, const Trust &,
                        std::stop_token = {}) const;
  void commit(const InstallationPlan &, std::string_view confirmation,
              const Trust &,
              const std::set<std::string> &protectedManifests = {},
              std::stop_token = {}, const Checkpoint & = {});
  void remove(std::string_view package, std::string_view generation,
              const std::set<std::string> &protectedManifests = {});
  void rollback(std::string_view generation, const Trust &,
                const std::set<std::string> &protectedManifests = {});
  void recover(std::string_view snapshot, const Trust &);
  Trust localTrust() const;
  // Accept only restrictions supplied by an authenticated source adapter.
  void approveCatalogArtifact(const CatalogSelection &);
  void rememberCatalogRevocations(std::string_view origin, std::string_view publisherId,
                                  const std::set<std::string> &manifestDigests);
  void approveLocalManifest(std::string_view digest,
                            std::string_view nativeKey = {});
  std::shared_ptr<NativeSession>
  prepareNative(const Json &reference, const Trust &,
                std::string_view generation) const;
  std::string invokeAction(const ContributionUse &,const Trust &) const;
  std::vector<Widget> widgets(const Trust &) const;
  ContributionLease acquireContribution(const ContributionUse &, const Trust &,
                                        std::stop_token = {}) const;
  Json preset(std::string_view package, std::string_view contribution,
              std::string_view generation, const Trust &) const;
  FontContent projectFont(std::string_view package, std::string_view contribution,
                          std::string_view generation, const Trust &) const;
  std::optional<Widget> widget(const Json &exactReference, const Trust &) const;

private:
  friend class Reload;
  std::shared_ptr<NativeSession> prepareModule(const Json &,const Trust &,
                                               std::string_view,bool action) const;
  std::filesystem::path directory_;
  // Only a private copy owned by the coordinator can see a staged selection.
  std::optional<Json> staged_;
  void publishReload(const std::string &, const Trust &, const std::string &,
                     const std::string &, std::stop_token);
};
InstallationPlan planLocalPackage(const Store &,
                                 const std::filesystem::path &package,
                                 std::string_view studio, std::string_view os,
                                 std::string_view arch, std::stop_token = {},
                                 const CatalogSelection * = nullptr);
} // namespace ImGuiStudio::Isep

#include "compiler.hpp"
#include "imguistudio/build/studio_process.hpp"
#include "imguistudio/project/isfs_studio.hpp"
#include "imguistudio/widgets/studio_image_data.hpp"
#include "services/studio_assistant_http.hpp"
#include "store_io.hpp"
#include "studio_isep_widget.hpp"
#include "studio_isep_generator.hpp"
#include "studio_ui.hpp"
#include "studio_workspace_files.hpp"
#include "widgets/studio_images.hpp"
#include <cstdlib>
#include <misc/cpp/imgui_stdlib.h>
#include <thread>

namespace ImGuiStudio {
namespace Isep {
struct MarketplaceStage {
  StoreIo::Directory root;
  StoreIo::Handle downloadLease;
  std::string name = "catalog-download";
  std::optional<StoreIo::Directory> dir;
  CatalogSelection choice;
  Json request;
  explicit MarketplaceStage(const std::filesystem::path &profile)
      : root(profile),
        downloadLease(StoreIo::lease(root, true, "catalog-download-lease")) {
    if (root.exists(name)) {
      root.child(name).unlink("package.isep");
      root.unlink(name, true);
    }
    dir.emplace(root.child(name, true));
  }
  ~MarketplaceStage() {
    dir->unlink("package.isep");
    dir.reset();
    root.unlink(name, true);
  }
};
} // namespace Isep
namespace {
using namespace Isep;
std::filesystem::path profile() {
  auto state = defaultStudioStateDirectory();
  return std::filesystem::canonical(state) / "isep";
}
std::string_view hostOs() {
#if defined(_WIN32)
  return "windows";
#elif defined(__APPLE__)
  return "macos";
#else
  return "linux";
#endif
}
std::string_view hostArch() {
#if defined(__aarch64__) || defined(_M_ARM64)
  return "arm64";
#else
  return "x86-64";
#endif
}
void captureProfilePins(const Json &profile,std::set<std::string> &pins) {
  auto add = [&](const Json &pin) {
    if (pin.is_object() && pin.contains("manifestSha256") && pin.at("manifestSha256").is_string())
      pins.insert(pin.at("manifestSha256").get<std::string>());
  };
  if (const auto generator = profile.find("isepGenerator"); generator != profile.end())
    add(*generator);
  if (const auto desktop = profile.find("isepInputs"); desktop != profile.end() && desktop->is_object())
    for (const auto &pin : *desktop) add(pin);
}

void capturePins(const StudioProject &project, std::set<std::string> &pins) {
  if (const auto it = project.source.find("buildConfig"); it != project.source.end() && it->is_object()) {
    const auto native = it->find("nativeCpp");
    if (native != it->end() && native->is_object() && native->contains("profile"))
      captureProfilePins(native->at("profile"),pins);
  }
  visitIsepReferences(project.nodes, [&](const auto &ref) {
    if (ref.is_object() && ref.contains("manifestSha256") &&
        ref.at("manifestSha256").is_string())
      pins.insert(ref.at("manifestSha256").template get<std::string>());
  });
}
Trust runtimeTrust(const Store &store) {
  auto trust = store.localTrust();
  trust.permissions = {"native.execute@project", "host.widget.draw@instance",
                       "host.widget.input@instance", "tool.execute@profile", "native.execute@profile","project.read@project"};
  trust.features = {"studio.action.v1","studio.generator.v1"};
  trust.studio = STUDIO_APP_VERSION;
  trust.os = hostOs();
  trust.architecture = hostArch();
  return trust;
}
Json loadIconMap(const ContributionLease &source) {
  Json icons = Json::object();
  for (const auto &[id, path] : source.adapter().at("resources").items()) {
    const auto rows = Json::parse(source.readResource(id,4096), nullptr, false);
    check(rows.is_array() && !rows.empty() && rows.size() <= 24 &&
              rows.front().is_string(), Isep::Code::InvalidManifest, "Invalid icon grid");
    const auto width = rows.front().get_ref<const std::string &>().size();
    check(width != 0 && width <= 24, Isep::Code::InvalidManifest, "Invalid icon grid width");
    bool visible = false;
    for (const auto &row : rows) {
      check(row.is_string(), Isep::Code::InvalidManifest, "Invalid icon grid row");
      const auto &cells = row.get_ref<const std::string &>();
      check(cells.size() == width && cells.find_first_not_of("01") == cells.npos,
            Isep::Code::InvalidManifest, "Invalid icon grid pixels");
      visible |= cells.find('1') != cells.npos;
    }
    check(visible, Isep::Code::InvalidManifest, "Empty icon");
    icons[id] = rows;
  }
  return icons;
}

void drawIconMap(const Json &icons) {
  for (const auto &[id, rows] : icons.items()) {
    const float pixel = 24.f / static_cast<float>(std::max(rows.size(), rows.front().get_ref<const std::string &>().size()));
    const auto corner = ImGui::GetCursorScreenPos();
    const auto tint = ImGui::GetColorU32(ImGuiCol_Text);
    for (size_t y = 0; y < rows.size(); ++y) {
      const auto &cells = rows.at(y).get_ref<const std::string &>();
      for (size_t x = 0; x < cells.size(); ++x)
        if (cells[x] == '1')
          ImGui::GetWindowDrawList()->AddRectFilled({corner.x+x*pixel,corner.y+y*pixel},
              {corner.x+(x+1)*pixel,corner.y+(y+1)*pixel},tint);
    }
    ImGui::Dummy({24,24});
    ImGui::SameLine();
    ImGui::TextUnformatted(id.c_str());
  }
}
std::filesystem::path catalogHelper() {
  const auto configured = std::getenv("IMGUI_STUDIO_ISEP_CATALOG_HELPER");
  const auto path = pathFromUtf8(configured ? configured : "");
  check(path.is_absolute() && std::filesystem::is_regular_file(path) &&
            std::filesystem::canonical(path) == path,
        Isep::Code::IoFailure,
        "Configure the verified ISEP catalog helper with "
        "IMGUI_STUDIO_ISEP_CATALOG_HELPER");
  return path;
}
Json catalogLookup(Json request, const std::atomic<bool> &cancel) {
  auto helper = catalogHelper();
  StoreIo::Directory root(profile());
  if (!root.exists("catalog-cache"))
    (void)root.child("catalog-cache", true);
  auto cache = root.child("catalog-cache");
  request.erase("packageProfile");
  request["cacheDir"] = pathToUtf8(cache.path());
  const auto body = request.dump();
  quota("TUF request", body.size(), 16 * 1024);
  NativeProcess process;
  check(process.start({helper, root.path(), {}}, ProcessOutput::Protocol),
        Isep::Code::IoFailure, "Cannot start the ISEP catalog helper");
  size_t sent = 0;
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(24);
  std::string output;
  while (process.running()) {
    check(!cancel.load() && std::chrono::steady_clock::now() < deadline,
          Isep::Code::Cancelled, "Catalog request cancelled or timed out");
    if (sent < body.size()) {
      sent += process.sendInput(std::string_view(body).substr(sent));
      if (sent == body.size())
        process.closeInput();
    }
    process.poll();
    output += process.takeOutput();
    quota("TUF response", output.size(), 128 * 1024);
    if (process.running())
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  check(process.exitCode() == 0, Isep::Code::UntrustedPublisher,
        "TUF verification failed. Check the source, root fingerprint, "
        "freshness and network.");
  auto reply = Json::parse(Isep::canonicalAuthoring(output));
  check(reply.at("origin") == request.at("origin") &&
            reply.at("path") == request.at("path"),
        Isep::Code::IntegrityFailure,
        "Catalog helper returned a different source or path");
  return reply;
}
std::pair<std::string, bool>
applyCatalogPolicy(Store &store, Json request,
                   const std::atomic<bool> &cancel) {
  request["path"] =
      request.at("publisherId").get<std::string>() + "/revocations.json";
  const auto receipt = catalogLookup(request, cancel);
  const auto &policy = receipt.at("restrictions");
  check(policy.at("publisherId") == request.at("publisherId") &&
            policy.at("channel") == request.at("channel"),
        Isep::Code::IntegrityFailure, "Catalog restrictions scope changed");
  std::set<std::string> digests;
  for (const auto &entry : policy.at("entries"))
    digests.insert(entry.at("digest").get<std::string>());
  const auto source = receipt.at("sourceId").get<std::string>();
  store.rememberCatalogRevocations(
      source, request.at("publisherId").get<std::string>(), digests);
  return {source, !digests.empty()};
}
void revalidateCatalog(Store &store, const MarketplaceStage &stage,
                       const std::atomic<bool> &cancel) {
  const auto &choice = stage.choice;
  const auto &target = choice.artifact;
  const auto source = applyCatalogPolicy(store, stage.request, cancel).first;
  check(source == choice.origin, Isep::Code::IntegrityFailure,
        "Catalog policy source changed");
  const auto trust = runtimeTrust(store);
  check(!trust.catalogRevocations.contains(
            {source, target.publisherId, target.manifestSha256}),
        Isep::Code::Revoked, "The catalog revoked this artifact");
  const auto current = catalogLookup(stage.request, cancel);
  check(current.at("sha256") == target.sha256 &&
            current.at("length") == target.length &&
            current.at("sourceId") == choice.origin &&
            current.at("channel") == choice.channel &&
            current.at("publisherId") == target.publisherId &&
            current.at("id") == target.packageId &&
            current.at("version") == target.version &&
            current.at("manifestSha256") == target.manifestSha256,
        Isep::Code::StoreConflict,
        "Catalog target changed. Review a fresh plan.");
}
std::set<std::string>
recentPins(const std::vector<std::filesystem::path> &recent,
           std::set<std::string> pins) {
  for (const auto &path : recent) {
    try {
      const auto opened = openStudioProjectFile(path);
      if (opened.result)
        capturePins(*opened.result.project, pins);
    } catch (const std::exception &) {
    }
  }
  return pins;
}
} // namespace

std::set<std::string> StudioApp::isepPins() const {
  std::set<std::string> pins;
  capturePins(project_, pins);
  for (const auto &document : past_)
    capturePins(document, pins);
  for (const auto &document : future_)
    capturePins(document, pins);
  if (previewProject_)
    capturePins(*previewProject_, pins);
  for (const auto &profile : buildProfiles_.document().profiles)
    captureProfilePins(profile.source,pins);
  return pins;
}

void StudioApp::resetIsepProject() {
  ++nativeProject_;
  nativeSessions_.clear();
  reloadConsent_ = false;
  nativeConsent_ = false;
}
void StudioApp::pruneIsepInstances() {
  if (nativeSessions_.empty())
    return;
  std::set<std::string> ids;
  auto visit = [&](auto &&self, const auto &nodes) -> void {
    for (auto &n : nodes) {
      if (n.source.contains("isepContribution"))
        ids.insert(n.id);
      self(self, n.children);
    }
  };
  visit(visit, project_.nodes);
  for (auto &session : nativeSessions_)
    session->releaseMissing(ids);
}
bool StudioApp::isepAvailable(const nlohmann::json &reference,
                              bool exporting) const {
  return std::ranges::any_of(isep_.widgets, [&](const auto &item) {
    return item.reference == reference && (!exporting || item.cppExport) &&
           (!item.native ||
            std::ranges::any_of(nativeSessions_, [&](auto &session) {
              return session->active(reference);
            }));
  });
}

void StudioApp::renderIsepCatalog() {
  if (!ImGui::TreeNode("TUF##IsepCatalog"))
    return;
  const bool busy =
      isepJob_.valid() || nativeJob_.valid() || catalogConfigJob_.valid();
  if (ImGui::InputTextWithHint("##IsepCatalogConfig",
                               tr(StudioText::IsepCatalogConfig),
                               &catalogConfigPath_))
    catalogConfig_ = nullptr;
  ImGui::BeginDisabled(busy || catalogConfigPath_.empty());
  if (ImGui::Button(tr(StudioText::IsepCatalogLoad))) {
    catalogConfig_ = nullptr;
    catalogConfigJob_ =
        FrameRequests::run([file = pathFromUtf8(catalogConfigPath_)] {
          auto read = readTextFile(file, 16 * 1024);
          check(bool(read), Isep::Code::IoFailure,
                "Cannot read the catalog configuration");
          const auto supplied =
              Json::parse(Isep::canonicalAuthoring(read.text));
          Json result = Json::object();
          for (auto key : {"origin", "metadataUrl", "rootSha256", "rootFile",
                           "publisherId", "channel", "path"})
            result[key] = supplied.at(key).get<std::string>();
          result["packageProfile"] =
              supplied.value("packageProfile", std::string("general"));
          const auto profile = result.at("packageProfile");
          check(profile == "light" || profile == "general" ||
                    profile == "development",
                Isep::Code::InvalidManifest, "Unknown ISEP package profile");
          return result;
        });
  }
  ImGui::EndDisabled();

  if (catalogConfig_.is_object()) {
    for (auto key : {"origin", "metadataUrl", "rootSha256", "rootFile",
                     "publisherId", "channel", "path", "packageProfile"})
      ImGui::TextWrapped(
          "%s", catalogConfig_.at(key).get_ref<const std::string &>().c_str());
    ImGui::BeginDisabled(busy);
    const bool review = ImGui::Button(tr(StudioText::IsepCatalogReview));
    const bool policy = ImGui::Button(tr(StudioText::IsepCatalogPolicy));
    ImGui::EndDisabled();
    if (review || policy) {
      isep_.plan.reset();
      isep_.catalog.reset();
      catalogCancel_ = std::make_shared<std::atomic<bool>>(false);
      isepJob_ = FrameRequests::run(
          [request = catalogConfig_, review, cancel = catalogCancel_,
           notice = std::string(tr(StudioText::IsepCatalogRevoked))]() mutable {
            Store store(profile());
            auto [source, hasRestrictions] =
                applyCatalogPolicy(store, request, *cancel);
            auto trust = runtimeTrust(store);
            LocalIsepView view{store.inspect(), {}, {}};
            view.restrictions = trust.catalogRevocations;
            if (hasRestrictions)
              view.diagnostic = notice;
            try {
              view.widgets = store.widgets(trust);
            } catch (const std::exception &error) {
              view.diagnostic = error.what();
            }
            if (review) {
              request["verifiedSource"] = source;
              view.afterPolicy = std::move(request);
            }
            return view;
          });
    }
  }
  if (catalogCancel_ && isepJob_.valid() &&
      ImGui::Button(tr(StudioText::Cancel)))
    catalogCancel_->store(true);
  ImGui::TreePop();
}

Isep::ContributionLease StudioApp::acquireIsepTemplate(const Json &reference) {
  const auto package = reference.at("package").get<std::string>();
  const auto contribution = reference.at("contribution").get<std::string>();
  const auto generation = reference.at("generation").get<std::string>();
  Store store(profile());
  auto source = store.acquireContribution({generation, package, contribution, "design"}, runtimeTrust(store));
  check(source.adapter().at("status") == "project-template", Isep::Code::UnsupportedVariant,
        "No project template at the selected generation");
  return source;
}

StudioProject StudioApp::loadIsepTemplate(const Isep::ContributionLease &source) {
  struct Staging {
    StoreIo::Directory root;
    std::string name = "project-template-" + StoreIo::nonce();
    std::optional<StoreIo::Directory> dir;
    explicit Staging(const std::filesystem::path &path) : root(path), dir(root.child(name, true)) {}
    ~Staging() {
      try {
        dir->unlink("project.isfs");
        dir.reset();
        root.unlink(name, true);
      } catch (const std::exception &) {
        // Keep the private residue if the OS cannot remove it.
      }
    }
  } stage(profile());
  {
    auto file = stage.dir->open("project.isfs", StoreIo::Open::Create);
    size_t remaining = 16 * MiB;
    source.verifyResource("project", [&](Bytes chunk) {
      check(chunk.size() <= remaining, Isep::Code::LimitExceeded, "ISEP template document exceeds 16 MiB");
      remaining -= chunk.size();
      StoreIo::write(file, chunk);
    });
  }
  auto opened = openStudioProjectFile(stage.dir->path() / "project.isfs");
  check(opened.result.project && opened.revision && opened.editable,
        Isep::Code::InvalidManifest, "Template requires an editable ISFS project");
  auto project = std::move(*opened.result.project);
  project.source = {{"studioTemplate", {
      {"manifestSha256", source.selection().at("manifestSha256")},
      {"licensesHex", source.licenseDocuments()}}}};
  project.projectFontId.clear();
  bool externalWidget = false;
  visitIsepReferences(project.nodes, [&](const auto &) { externalWidget = true; });
  check(!externalWidget, Isep::Code::UnsupportedVariant, "Template contains an external widget reference");
  auto clearOpaqueFields = [](auto &self, auto &nodes) -> void {
    for (auto &node : nodes) {
      node.source = nullptr;
      node.props.source = nullptr;
      self(self, node.children);
    }
  };
  clearOpaqueFields(clearOpaqueFields, project.nodes);

  size_t remainingImages = 4 * MiB;
  for (const auto &[role, path] : source.adapter().at("resources").items()) {
    if (!role.starts_with("image.")) continue;
    auto *node = findNodeById(project.nodes, role.substr(6));
    check(node && isImageWidget(node->type), Isep::Code::InvalidManifest, "Template image requires an image node ID");
    const auto image = source.readResource(role,std::min(remainingImages,ImageData::maxFileSize));
    auto asset = importImageBytes(role.substr(6), image);
    check(bool(asset.asset), Isep::Code::InvalidManifest, "Invalid template PNG or JPEG");
    remainingImages -= image.size();
    node->props.imageAsset = std::move(asset.asset);
  }
  return project;
}

bool StudioApp::profileHasIsepInputs(const BuildProfile &profile) const {
  const auto it = profile.source.find("isepInputs");
  return it != profile.source.end() && (!it->is_object() || !it->empty());
}

void StudioApp::requestIsepBuild(const BuildProfile &selected, bool run, bool smoke) {
  if (isepBuildJob_.valid() || nativeBuild_.busy()) return;
  try {
    bool missingWidget = false;
    visitIsepReferences(project_.nodes,[&](const auto &ref) { missingWidget |= !isepAvailable(ref,true); });
    check(!missingWidget,Isep::Code::UnsupportedVariant,tr(StudioText::IsepExportUnavailable));
    std::string ui;
    if (!run) {
      if (workspaceDirty() && !saveWorkspaceFile()) throw std::runtime_error(workspaceError_);
      if (const auto custom = customPreviewPath()) {
        const auto data = readTextFile(*custom,workspaceTextLimit);
        if (!data) throw std::runtime_error(data.error);
        ui = data.text;
      }
    }
    std::optional<ProjectFontAsset> font;
    if (const auto *active = activeProjectFont()) font = *active;
    isepBuildError_.clear();
    isepBuildCancel_ = std::make_shared<std::atomic<bool>>(false);
    isepBuildJob_ = FrameRequests::run([profileCopy=selected,project=project_,run,smoke,
                                      ui=std::move(ui),font=std::move(font),cancel=isepBuildCancel_]() mutable {
      Store store(profile());
      auto inputs = resolveDesktopInputs(store,profileCopy.source.at("isepInputs"),"build",
                                         profileCopy.settings,runtimeTrust(store),*cancel);
      PendingIsepBuild prepared{std::move(project),std::move(profileCopy),inputs.settings,{}, {},run,smoke};
      if (!run)
        prepared.bundle = desktopBundle(prepared.project,inputs,ui.empty() ? std::nullopt :
                                       std::optional<std::string_view>(ui),font ? &*font : nullptr);
      prepared.sources = std::move(inputs.sources);
      return prepared;
    });
  } catch (const std::exception &error) { isepBuildError_ = error.what(); }
}

void StudioApp::pollIsepBuild() {
  const auto now = std::chrono::steady_clock::now();
  if (!nativeBuild_.busy()) isepBuildSources_.clear();
  if (!isepBuildSources_.empty() && now >= nextIsepBuildCheck_) {
    nextIsepBuildCheck_ = now + std::chrono::milliseconds(250);
    try {
      for (const auto &source : isepBuildSources_) source.verifyAuthorized();
    } catch (const std::exception &error) {
      nativeBuild_.cancel();
      isepBuildError_ = error.what();
    }
  }
  if (!isepBuildJob_.valid() || isepBuildJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
  try {
    auto ready = isepBuildJob_.get();
    const auto &current = buildProfiles_.document().active();
    check(isepBuildCancel_ && !isepBuildCancel_->load(), Isep::Code::Cancelled, "ISEP build preparation cancelled");
    check(!nativeBuild_.busy() && projectToJson(ready.project) == projectToJson(project_) &&
              BuildProfileJson::profileJson(current) == BuildProfileJson::profileJson(ready.profile),
          Isep::Code::StoreConflict, "Project or build profile changed");
    for (const auto &source : ready.sources) source.verifyAuthorized();
    const auto workspace = pathFromUtf8(ready.profile.workspace);
    const bool started = ready.run ?
        nativeBuild_.run(project_,ready.resolvedSettings,workspace,ready.smoke) :
        nativeBuild_.build(project_,workspace,ready.resolvedSettings,std::nullopt,nullptr,std::move(ready.bundle));
    if (started) isepBuildSources_ = std::move(ready.sources);
  } catch (const std::exception &error) { isepBuildError_ = error.what(); }
  isepBuildCancel_.reset();
}

ProjectSaveResult StudioApp::exportIsepDesktop(const BuildProfile &selected,const std::filesystem::path &path,
                                               const ProjectFontAsset *font) {
  try {
    Store store(profile());
    std::atomic<bool> cancelled{false};
    auto settings = selected.settings;
    settings.cppRenderer = exportCppRenderer_;
    const auto inputs = resolveDesktopInputs(store,selected.source.at("isepInputs"),"export",settings,
                                            runtimeTrust(store),cancelled);
    std::optional<std::string> ui;
    if (const auto custom = customPreviewPath()) {
      const auto data = readTextFile(*custom,workspaceTextLimit);
      if (!data) return {false,data.error};
      ui = data.text;
    }
    auto bundle = desktopBundle(project_,inputs,ui ? std::optional<std::string_view>(*ui) : std::nullopt,font);
    if (!bundle.generated.error.empty()) return {false,bundle.generated.error};
    for (const auto &source : inputs.sources) source.verifyAuthorized();
    return writeGeneratedBundle(bundle,path);
  } catch (const std::exception &error) { return {false,error.what()}; }
}

bool StudioApp::profileHasGenerator(const BuildProfile &profile) const {
  return profile.source.contains("isepGenerator");
}

bool StudioApp::canRunGenerator(const BuildProfile &profile) const {
  if (!generatorBuild_ || !profileHasGenerator(profile) || profileHasIsepInputs(profile)) return false;
  auto exact = generatorBuild_->pin;
  exact.erase("variants");
  exact.erase("dependencies");
  try {
    return exact == profile.source.at("isepGenerator") &&
           generatorBuiltRevision_ == documentRevision_ && generatorBuiltDocument_ == nativeProject_ &&
           generatorBuild_->workspace == normalizedBuildWorkspace(pathFromUtf8(profile.workspace));
  } catch (const std::exception &) { return false; }
}

void StudioApp::requestGenerator(const BuildProfile &selected,GeneratorOperation operation) {
  if (generatorJob_.valid() || isepBuildJob_.valid() || nativeBuild_.busy()) return;
  try {
    check(profileHasGenerator(selected) && !profileHasIsepInputs(selected),
          Isep::Code::UnsupportedVariant,"Use a generator profile without native desktop inputs");
    if (operation == GeneratorOperation::Run)
      check(canRunGenerator(selected),Isep::Code::StoreConflict,"Build the current generator project first");
    check(!selected.workspace.empty(),Isep::Code::IoFailure,"Choose a generator build workspace");
    generatorStatus_.clear();
    generatorCancel_ = std::make_shared<std::atomic<bool>>(false);
    generatorJob_ = FrameRequests::run([
        selection=selected, project=project_, operation, built=generatorBuild_,cancel=generatorCancel_] {
      ExternalGeneratorResult result;
      result.profileId = selection.id;
      result.fingerprint = hashGeneratorBytes(projectToJson(project).dump());
      result.pin = selection.source.at("isepGenerator");
      const auto isolation = profile();
      Store store(isolation);
      const auto trust = runtimeTrust(store);
      const auto workspace = normalizedBuildWorkspace(pathFromUtf8(selection.workspace));
      if (operation == GeneratorOperation::Run) {
        const auto executed = runGeneratorOutput(store,result.pin,trust,isolation,*built,*cancel);
        result.status = "Exit: " + std::to_string(executed.exitCode) + "\n" + executed.output;
      } else {
        std::filesystem::create_directories(workspace);
        const bool build = operation == GeneratorOperation::Build;
        const auto destination = workspace / nextId(build ? "generator_build" : "generator_export");
        std::string log;
        auto materialized = produceGeneratorOutput(store,result.pin,trust,isolation,project,
                                                   workspace,destination,build,*cancel,log);
        result.status = pathToUtf8(destination);
        if (!log.empty()) result.status += "\n" + log;
        if (build) result.build = std::make_shared<Isep::GeneratorBuild>(std::move(materialized));
      }
      return result;
    });
  } catch (const std::exception &error) { generatorStatus_ = error.what(); }
}

void StudioApp::pollGenerator() {
  if (!generatorJob_.valid() || generatorJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  try {
    auto result = generatorJob_.get();
    const auto &current = buildProfiles_.document().active();
    generatorStatus_ = std::move(result.status);
    if (result.build && current.id == result.profileId && profileHasGenerator(current) &&
        current.source.at("isepGenerator") == result.pin &&
        hashGeneratorBytes(projectToJson(project_).dump()) == result.fingerprint) {
      generatorBuiltRevision_ = documentRevision_;
      generatorBuiltDocument_ = nativeProject_;
      generatorBuild_ = std::move(result.build);
    }
  } catch (const std::exception &error) { generatorStatus_ = error.what(); }
  generatorCancel_.reset();
}

void StudioApp::pollLocalIsep() {
  if (!persistenceEnabled_)
    return;
  pollIsepBuild();
  pollGenerator();
  if (!isepInitialized_) {
    isepInitialized_ = true;
    auto draw = [this](const ImGuiNode &n, bool design, float &v,
                       const NativePreview::NativeSlider &slider) {
      auto &ref = n.source.at("isepContribution");
      for (auto &session : nativeSessions_)
        if (session->active(ref))
          return session->draw(ref, n.id, design, v, slider);
      return false;
    };
    previewRenderer_.setNativeDraw(draw, [this] {
      for (auto &s : nativeSessions_)
        s->clear(false);
    });
    designRenderer_.setNativeDraw(draw, [this] {
      for (auto &s : nativeSessions_)
        s->clear(true);
    });
    const auto available = [this](const auto &ref) {
      return isepAvailable(ref);
    };
    previewRenderer_.setIsepAvailability(available);
    designRenderer_.setIsepAvailability(available);
    isepJob_ = FrameRequests::run([] {
      Store store(profile());
      auto selection = store.inspect();
      auto widgets = selection.safeMode ? std::vector<Widget>{}
                                        : store.widgets(runtimeTrust(store));
      return LocalIsepView{std::move(selection), std::move(widgets), {}};
    });
  }
  if (catalogConfigJob_.valid() &&
      catalogConfigJob_.wait_for(std::chrono::seconds(0)) ==
          std::future_status::ready) {
    try {
      catalogConfig_ = catalogConfigJob_.get();
      isepStatus_.clear();
    } catch (const std::exception &error) {
      isepStatus_ = error.what();
    }
  }
  if (nativeJob_.valid() && nativeJob_.wait_for(std::chrono::seconds(0)) ==
                                std::future_status::ready) {
    try {
      auto session = nativeJob_.get();
      if (nativeRequest_ == nativeProject_ && !welcomeOpen_) {
        session->activate();
        nativeSessions_.push_back(std::move(session));
        isepStatus_.clear();
      }
    } catch (const std::exception &error) {
      isepStatus_ = error.what();
    }
  }
  if (std::erase_if(nativeSessions_,
                    [&](const auto &session) {
                      if (!session->failed())
                        return false;
                      if (session->retirementPending())
                        revokedSessions_.push_back(session);
                      return true;
                    }) &&
      isepStatus_.empty())
    isepStatus_ = tr(StudioText::WidgetUnsupported);
  if (!isepJob_.valid() ||
      isepJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  try {
    isep_ = isepJob_.get();
    isepJob_ = {};
    std::erase_if(nativeSessions_, [&](const auto &session) {
      if (!session->denyRevoked(isep_.restrictions, lastIsepSubmit_))
        return false;
      revokedSessions_.push_back(session);
      return true;
    });
    isepStatus_ = std::move(isep_.diagnostic);
    if (isep_.buildPin.is_object()) {
      auto &profiles = buildProfiles_.document();
      const auto selected = std::ranges::find(profiles.profiles,isep_.buildDestination,&BuildProfile::id);
      if (selected != profiles.profiles.end()) {
        if (isep_.buildCategory == "language") {
          selected->source["isepGenerator"] = std::move(isep_.buildPin);
        } else {
          auto &pins = selected->source["isepInputs"];
          if (pins.is_null()) pins = Json::object();
          check(pins.is_object(), Isep::Code::InvalidManifest, "Invalid ISEP build profile inputs");
          pins[isep_.buildCategory] = std::move(isep_.buildPin);
          selected->settings.target = BuildTarget::Cpp;
        }
        buildProfileStatus_ = tr(StudioText::IsepBuildProfileSelected);
        showBuildPanel_ = true;
      }
    }
    if (isep_.preset.is_object()) {
      const auto &type = isep_.preset.at("type");
      const auto &options = isep_.preset.at("options");
      if (isep_.preset.at("adapterId") == "studio.custom_palette") {
        appearanceDirty_ |= appearance_.setCustom(isep_.preset.at("label"), options);
      } else if (type == "theme") {
        const auto found = std::ranges::find_if(editorPalettes, [&](const auto &palette) {
          return options.at("palette") == palette.id;
        });
        if (found != editorPalettes.end()) {
          appearance_.palette = static_cast<size_t>(found - editorPalettes.begin());
          appearance_.useCustom = false;
          appearanceDirty_ = true;
        }
      } else if (type == "workspace") {
        layout_.widgets = options.at("widgets");
        layout_.hierarchy = options.at("hierarchy");
        layout_.inspector = options.at("inspector");
        layout_.code = options.at("code");
        if (options.contains("canvasOnly")) {
          layout_.canvasOnly = options.at("canvasOnly");
          layout_.leftWidth = options.at("leftWidth");
          layout_.inspectorWidth = options.at("inspectorWidth");
          layout_.hierarchyHeight = options.at("hierarchyHeight");
          layout_.codeHeight = options.at("codeHeight");
        }
        layoutDirty_ = true;
      } else if (type == "template" && fileDialog_ == FileDialog::None &&
                 pendingAction_ == PendingAction::None && !newProject_ && !widgetEditor_) {
        pendingIsepTemplate_ = isep_.preset.value("templateRef", options);
        pendingIsepTemplateDocument_ = std::move(isep_.templateDocument);
        requestAction(PendingAction::New);
      }
    }
    if (isep_.afterPolicy.is_object() && catalogCancel_ &&
        !catalogCancel_->load()) {
      isepJob_ = FrameRequests::run([request = std::move(isep_.afterPolicy),
                                     cancel = catalogCancel_] {
        Store store(profile());
        auto config = request;
        config.erase("verifiedSource");
        const auto receipt = catalogLookup(config, *cancel);
        check(receipt.at("sourceId") == request.at("verifiedSource") &&
                  receipt.at("publisherId") == request.at("publisherId") &&
                  receipt.at("channel") == request.at("channel"),
              Isep::Code::IntegrityFailure,
              "Catalog source changed between restriction and package checks");
        auto stage = std::make_shared<MarketplaceStage>(profile());
        stage->request = std::move(config);
        stage->choice = {receipt.at("sourceId"),
                         receipt.at("channel"),
                         {receipt.at("length"), receipt.at("sha256"),
                          receipt.at("manifestSha256"),
                          receipt.at("publisherId"), receipt.at("id"),
                          receipt.at("version")}};
        const auto size = stage->choice.artifact.length;
        const auto trust = runtimeTrust(store);
        check(!trust.catalogRevocations.contains(
                  {stage->choice.origin, stage->choice.artifact.publisherId,
                   stage->choice.artifact.manifestSha256}),
              Isep::Code::Revoked, "The catalog revoked this artifact");
        const auto authorized = stage->request.at("packageProfile");
        stage->choice.artifact.authorizedMaximum =
            authorized == "light"         ? light.file
            : authorized == "development" ? development.file
                                          : general.file;
        checkCatalogSize(stage->choice.artifact);
        const auto archiveSpace =
            size * 2; // Incoming file plus the installer copy.
        check(archiveSpace + std::max<U64>(512 * MiB, archiveSpace / 10) <=
                  std::filesystem::space(stage->root.path()).available,
              Isep::Code::InsufficientSpace,
              "Insufficient space for catalog download and staging");
        {
          auto file = stage->dir->open("package.isep", StoreIo::Open::Create);
          verifyCatalogStream(
              stage->choice.artifact,
              [&](const CatalogSink &sink) {
                const auto result =
                    downloadIsepArtifact(receipt.at("downloadUrl"), size,
                                         *cancel, [&](std::string_view block) {
                                           sink(StoreIo::bytes(block));
                                         });
                check(result.error.empty(), Isep::Code::IoFailure,
                      result.error.c_str());
              },
              [&](Bytes data) { StoreIo::write(file, data); },
              [&] { return cancel->load(); });
          StoreIo::flush(file);
        }
        auto view = LocalIsepView{store.inspect(), store.widgets(trust)};
        view.restrictions = trust.catalogRevocations;
        view.plan = planLocalPackage(store, stage->dir->path() / "package.isep",
                                    STUDIO_APP_VERSION, hostOs(), hostArch(),
                                    {}, &stage->choice);
        view.catalog = std::move(stage);
        return view;
      });
    } else {
      catalogCancel_.reset();
    }
  } catch (const std::exception &failure) {
    isepJob_ = {};
    isep_.catalog.reset();
    catalogCancel_.reset();
    isep_.plan.reset();
    isepStatus_ = failure.what();
  }
  isepConsent_ = false;
  reloadConsent_ = false;
  nativeConsent_ = false;
}

Isep::ConsumerState StudioApp::consumerState() const {
  Isep::ConsumerState c;
  c.project = nativeProject_;
  c.revision = documentRevision_;
  c.marketplace = showWidgetStore_ && !welcomeOpen_;
  c.blocked = widgetEditor_ != nullptr || nativeBuild_.busy() ||
              interactiveEdit_ || nativeSessions_.size() != 1;
  return c;
}

void StudioApp::afterIsepPresent(bool presented, uint64_t submitted,
                                 uint64_t completed) {
  using namespace std::chrono_literals;
  lastIsepSubmit_ = submitted;
  std::erase_if(revokedSessions_, [&](const auto &session) {
    return session->retirementReady(completed);
  });
  if (preparation_.valid() &&
      preparation_.wait_for(0s) == std::future_status::ready) {
    try {
      reload_ = preparation_.get();
      preparation_ = {};
    } catch (const std::exception &e) {
      preparation_ = {};
      isepStatus_ = e.what();
      std::erase_if(nativeSessions_, [&](const auto &session) {
        if (!session->catalogRevoked())
          return false;
        session->retireAfter(submitted);
        revokedSessions_.push_back(session);
        return true;
      });
      isep_.catalog.reset();
      isep_.plan.reset();
      reloadConsent_ = false;
    }
  }
  if (!reload_)
    return;
  auto c = consumerState();
  c.submitted = submitted;
  c.completed = completed;
  if (publishing_.valid()) {
    if (!c.marketplace || c.blocked || c.project != reloadStart_.project ||
        c.revision != reloadStart_.revision)
      reload_->cancelPublication();
    if (publishing_.wait_for(0s) != std::future_status::ready)
      return;
    bool ok = false;
    try {
      ok = publishing_.get();
    } catch (const std::exception &e) {
      isepStatus_ = e.what();
    }
    publishing_ = {};
    reload_->finish(ok);
    if (!ok && isepStatus_.empty())
      isepStatus_ = reload_->diagnostic();
    if (ok) {
      if (c.project == reloadStart_.project &&
          c.revision == reloadStart_.revision && !c.blocked)
        nativeSessions_.front() = reload_->candidate();
      else
        nativeSessions_.clear();
      isepJob_ = FrameRequests::run([] {
        Store store(profile());
        auto selection = store.inspect();
        auto widgets = selection.safeMode ? std::vector<Widget>{}
                                          : store.widgets(runtimeTrust(store));
        return LocalIsepView{std::move(selection), std::move(widgets), {}};
      });
    }
    reload_.reset();
    isep_.catalog.reset();
    isep_.plan.reset();
    reloadConsent_ = false;
    return;
  }
  auto phase = reload_->advance(
      nativeSessions_.empty() ? nullptr : nativeSessions_.front(), c,
      presented);
  if (phase == ReloadPhase::Ready || phase == ReloadPhase::CheckingRecovery) {
    // publishing_ joins before reload_ is destroyed. A shared capture could
    // keep the profile lock alive in the completed async task.
    publishing_ = FrameRequests::run([change = reload_.get(), phase] {
      if (phase == ReloadPhase::CheckingRecovery) {
        change->checkRecovery();
        return false;
      }
      change->persist();
      return true;
    });
  } else if (phase == ReloadPhase::Reverted || phase == ReloadPhase::Deferred ||
             phase == ReloadPhase::Disabled) {
    isepStatus_ = reload_->diagnostic();
    reload_.reset();
    isep_.catalog.reset();
    isep_.plan.reset();
    reloadConsent_ = false;
  }
}
void StudioApp::renderLocalIsep() {
  if (!persistenceEnabled_)
    return;
  if (!ImGui::CollapsingHeader("ISEP###LocalIsep"))
    return;
  if (preparation_.valid() || reload_) {
    if (reload_ && reload_->phase() == ReloadPhase::Observing) {
      ImGui::TextWrapped("%s", tr(StudioText::IsepReloadTesting));
      if (ImGui::IsRectVisible({180, ImGui::GetFrameHeight()})) {
        ImGui::BeginDisabled();
        ImGui::SetNextItemWidth(180);
        reload_->probe([](float high, float low, float &value) {
          auto *list = ImGui::GetWindowDrawList();
          const int before = list->VtxBuffer.Size;
          float tested = high;
          ImGui::SliderFloat("##IsepHealth", &tested, high, low);
          if (ImGui::IsItemVisible() && list->VtxBuffer.Size > before)
            value = tested;
        });
        ImGui::EndDisabled();
      }
    } else
      ImGui::TextWrapped("%s", tr(publishing_.valid()
                                      ? StudioText::IsepReloadConfirming
                                      : StudioText::IsepReloadWaiting));
    return;
  }
  renderIsepCatalog();
  const auto busy =
      isepJob_.valid() || nativeJob_.valid() || catalogConfigJob_.valid();
  if (isepToolCancel_ && isepJob_.valid() && ImGui::Button(tr(StudioText::Cancel)))
    isepToolCancel_->store(true);
  if (!isepStatus_.empty())
    ImGui::TextWrapped("%s", isepStatus_.c_str());
  ImGui::BeginDisabled(busy);
  auto refresh = [] {
    Store store(profile());
    auto selection = store.inspect();
    auto widgets = selection.safeMode ? std::vector<Widget>{}
                                      : store.widgets(runtimeTrust(store));
    LocalIsepView view{std::move(selection), std::move(widgets)};
    view.restrictions = store.localTrust().catalogRevocations;
    return view;
  };
  if (ImGui::Button(tr(StudioText::IsepRefresh)))
    isepJob_ = FrameRequests::run(refresh);
  if (isep_.selection.safeMode) {
    ImGui::TextWrapped("%s", tr(StudioText::IsepSafeMode));
    ImGui::BeginDisabled(isep_.selection.recovery.empty() || isepJob_.valid());
    if (ImGui::Button(tr(StudioText::IsepRecover))) {
      isepJob_ =
          FrameRequests::run([snapshot = isep_.selection.recovery, refresh] {
            Store store(profile());
            store.recover(snapshot, runtimeTrust(store));
            return refresh();
          });
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    return;
  }
  if (ImGui::InputTextWithHint("##LocalIsepPath",
                               tr(StudioText::IsepPackagePath), &isepPath_))
    isep_.plan.reset();
  ImGui::BeginDisabled(isepPath_.empty() || isepJob_.valid());
  if (ImGui::Button(tr(StudioText::IsepReview))) {
    isepJob_ = FrameRequests::run([path = pathFromUtf8(isepPath_), refresh] {
      Store store(profile());
      auto view = refresh();
      view.plan = planLocalPackage(store, path, STUDIO_APP_VERSION, hostOs(),
                                  hostArch());
      return view;
    });
  }
  ImGui::EndDisabled();
  if (isep_.plan) {
    bool native = false;
    for (const auto &pkg : isep_.plan->selection.at("packages")) {
      const auto identity = pkg.at("publisherId").get<std::string>() + "/" +
                            pkg.at("id").get<std::string>();
      const auto &info = isep_.plan->review.at(identity);
      ImGui::TextWrapped(
          "%s · %s · %s",
          info.at("name").get_ref<const std::string &>().c_str(),
          info.at("publisher").get_ref<const std::string &>().c_str(),
          pkg.at("version").get_ref<const std::string &>().c_str());
      ImGui::TextWrapped(
          "%s",
          pkg.at("manifestSha256").get_ref<const std::string &>().c_str());
      if (info.contains("adapters")) {
        ImGui::TextWrapped("%s", info.at("category") == "extension" ? tr(StudioText::MarketExtensions) :
                                   info.at("category").get_ref<const std::string &>().c_str());
        for (const auto &adapter : info.at("adapters")) {
          const auto status = adapter.at("status");
          const char *description = status == "no-adapter" ? tr(StudioText::IsepAdapterMissing)
                                   : status == "not-selected" ? tr(StudioText::IsepNotSelected) : "";
          ImGui::TextWrapped("%s · %s %s", adapter.at("type").get_ref<const std::string &>().c_str(),
                             adapter.at("label").get_ref<const std::string &>().c_str(), description);
        }
      }
      if (info.contains("priorVersion"))
        ImGui::TextWrapped(
            "%s %s · %s", tr(StudioText::IsepPreviousVersion),
            info.at("priorVersion").get_ref<const std::string &>().c_str(),
            info.at("priorPin").get_ref<const std::string &>().c_str());
      ImGui::TextWrapped("%s %llu", tr(StudioText::IsepSelectedBytes),
                         static_cast<unsigned long long>(
                             info.at("selectedBytes").get<uint64_t>()));
      if (info.at("signedBy") == "")
        ImGui::TextWrapped("%s", tr(StudioText::IsepUnsigned));
      else
        ImGui::TextWrapped(
            "Ed25519 %s",
            info.at("signedBy").get_ref<const std::string &>().c_str());
      if (info.value("native", false)) {
        native = true;
        ImGui::TextWrapped("%s", identity.c_str());
        ImGui::TextWrapped("%s", info.at("variants").dump().c_str());
        ImGui::TextWrapped("%s", info.at("provenance").dump().c_str());
      }
      if (ImGui::TreeNode(tr(StudioText::IsepLicense))) {
        for (const auto &[name, hex] : info.at("documentsHex").items()) {
          ImGui::TextUnformatted(name.c_str());
          const auto content = decodeHex(hex.get<std::string>());
          ImGui::TextUnformatted(content.data(),
                                 content.data() + content.size());
        }
        ImGui::TreePop();
      }
    }
    if (ImGui::TreeNode(tr(StudioText::IsepPlanDetails))) {
      const auto details = isep_.plan->selection.at("contributions").dump(2);
      ImGui::TextUnformatted(details.c_str());
      ImGui::TreePop();
    }
    ImGui::TextWrapped("%s", tr(StudioText::IsepRetention));
    ImGui::Checkbox(tr(StudioText::IsepConsent), &isepConsent_);
    if (native) {
      ImGui::TextWrapped("%s", tr(StudioText::IsepNativeRisk));
      ImGui::Checkbox(tr(StudioText::IsepNativeTrust), &nativeConsent_);
    }
    const bool replacing = native && !nativeSessions_.empty();
    if (replacing)
      ImGui::Checkbox(tr(StudioText::IsepReloadConsent), &reloadConsent_);
    ImGui::BeginDisabled(!isepConsent_ || (native && !nativeConsent_) ||
                         (replacing && !reloadConsent_) || isepJob_.valid());
    if (ImGui::Button(tr(StudioText::IsepInstall))) {
      if (replacing) {
        reloadStart_ = consumerState();
        preparation_ = FrameRequests::run(
            [plan = *isep_.plan, pins = isepPins(), recent = recentProjects_,
             old = nativeSessions_.front()->widget(), c = reloadStart_,
             catalog = isep_.catalog] {
              Store store(profile());
              auto trust = runtimeTrust(store);
              Reload::Revalidate revalidate;
              if (catalog) {
                revalidate = [catalog](std::stop_token stop) {
                  std::atomic<bool> cancelled{false};
                  std::stop_callback notify(stop,
                                            [&] { cancelled.store(true); });
                  Store profileStore(profile());
                  revalidateCatalog(profileStore, *catalog, cancelled);
                };
                // Confirm the reviewed catalog target before any candidate is
                // loaded.
                revalidate({});
                trust = runtimeTrust(store);
                const auto &choice = catalog->choice;
                trust.catalogTargets.push_back(choice);
                trust.approvedCatalogArtifacts.emplace(
                    choice.origin, choice.artifact.publisherId,
                    choice.artifact.manifestSha256);
              }
              for (const auto &pkg : plan.selection.at("packages")) {
                auto &info =
                    plan.review.at(pkg.at("publisherId").get<std::string>() +
                                   "/" + pkg.at("id").get<std::string>());
                trust.localManifests.insert(
                    pkg.at("manifestSha256").get<std::string>());
                if (info.value("native", false))
                  trust.nativeKeys.insert(
                      info.at("signedBy").get<std::string>());
              }
              return Reload::prepare(store, plan, plan.confirmation, trust, old,
                                     recentPins(recent, pins), c, {},
                                     std::move(revalidate));
            });
      } else {
        if (isep_.catalog)
          catalogCancel_ = std::make_shared<std::atomic<bool>>(false);
        isepJob_ = FrameRequests::run([plan = *isep_.plan, pins = isepPins(),
                                       recent = recentProjects_, refresh,
                                       catalog = isep_.catalog,
                                       cancel = catalogCancel_] {
          Store store(profile());
          auto trust = runtimeTrust(store);
          try {
            if (catalog) {
              const auto &choice = catalog->choice;
              const auto &target = choice.artifact;
              const auto [source, ignored] =
                  applyCatalogPolicy(store, catalog->request, *cancel);
              check(source == choice.origin, Isep::Code::IntegrityFailure,
                    "Catalog policy source changed");
              trust = runtimeTrust(store);
              check(!trust.catalogRevocations.contains(
                        {source, target.publisherId, target.manifestSha256}),
                    Isep::Code::Revoked,
                    "The catalog revoked this artifact before installation");
              const auto current = catalogLookup(catalog->request, *cancel);
              check(current.at("sha256") == target.sha256 &&
                        current.at("length") == target.length &&
                        current.at("sourceId") == choice.origin &&
                        current.at("channel") == choice.channel &&
                        current.at("publisherId") == target.publisherId &&
                        current.at("id") == target.packageId &&
                        current.at("version") == target.version &&
                        current.at("manifestSha256") == target.manifestSha256,
                    Isep::Code::StoreConflict,
                    "Catalog target changed. Review a fresh plan.");
              trust.catalogTargets.push_back(choice);
              trust.approvedCatalogArtifacts.emplace(
                  choice.origin, target.publisherId, target.manifestSha256);
            }
            auto keyFor = [&](const Json &pkg) {
              auto &info =
                  plan.review.at(pkg.at("publisherId").get<std::string>() +
                                 "/" + pkg.at("id").get<std::string>());
              return info.value("native", false)
                         ? info.at("signedBy").get<std::string>()
                         : std::string{};
            };
            for (const auto &pkg : plan.selection.at("packages")) {
              auto digest = pkg.at("manifestSha256").get<std::string>();
              trust.localManifests.insert(digest);
              if (auto key = keyFor(pkg); !key.empty())
                trust.nativeKeys.insert(key);
            }
            store.commit(plan, plan.confirmation, trust,
                         recentPins(recent, pins));
            if (catalog)
              store.approveCatalogArtifact(catalog->choice);
            for (const auto &pkg : plan.selection.at("packages")) {
              if (pkg.at("origin") == "local" || !keyFor(pkg).empty())
                store.approveLocalManifest(
                    pkg.at("manifestSha256").get<std::string>(), keyFor(pkg));
            }
          } catch (const std::exception &error) {
            if (!catalog)
              throw;
            auto view = refresh();
            view.diagnostic = error.what();
            return view;
          }
          return refresh();
        });
      }
    }
    ImGui::EndDisabled();
  }
  auto foldSearch = [](std::string text) {
    for (auto &c : text)
      if (c >= 'A' && c <= 'Z')
        c = static_cast<char>(c + ('a' - 'A'));
    return text;
  };
  const auto query = foldSearch(storeSearch_);
  for (const auto &[id, slot] : isep_.selection.packages.items()) {
    const auto &current = slot.at("active");
    const auto &record = current.at("record");
    const auto adapters = record.value("adapters", Json::array());
    if (!query.empty() && foldSearch(id).find(query) == std::string::npos &&
        !std::ranges::any_of(adapters, [&](const auto &adapter) {
          return foldSearch(adapter.at("type").template get<std::string>()).find(query) != std::string::npos ||
                 foldSearch(adapter.at("label").template get<std::string>()).find(query) != std::string::npos;
        }) && !std::ranges::any_of(isep_.widgets, [&](const auto &w) {
          return w.reference.at("manifestSha256") == current.at("manifestSha256") &&
                 foldSearch(w.label).find(query) != std::string::npos;
        }))
      continue;
    ImGui::PushID(id.c_str());
    std::set<std::string> categories;
    for (const auto &adapter : adapters)
      categories.insert(adapter.at("type").get<std::string>());
    const auto category = categories.size() > 1 || categories.contains("extension") ? tr(StudioText::MarketExtensions)
                        : categories.empty() ? tr(StudioText::Widgets) : categories.begin()->c_str();
    ImGui::TextWrapped("%s · %s · %s", current.at("id").get_ref<const std::string &>().c_str(),
        current.at("version").get_ref<const std::string &>().c_str(), category);
    for (const auto &widget : isep_.widgets) {
      if (!widget.native || !widget.preferred ||
          widget.reference.at("manifestSha256") != current.at("manifestSha256"))
        continue;
      auto &ref = widget.reference;
      ImGui::PushID(
          ref.at("contributionId").get_ref<const std::string &>().c_str());
      ImGui::TextWrapped("%s", tr(StudioText::IsepNativeRisk));
      ImGui::TextWrapped(
          "%s · %s", widget.label.c_str(),
          current.at("manifestSha256").get_ref<const std::string &>().c_str());
      ImGui::TextWrapped(
          "Ed25519 %s",
          current.at("signer").get_ref<const std::string &>().c_str());
      if (isepAvailable(ref)) {
        if (ImGui::Button(tr(StudioText::IsepNativeDisable))) {
          std::erase_if(nativeSessions_,
                        [&](auto &s) { return s->active(ref); });
          previewProject_.reset();
          previewRenderer_.reset();
        }
      } else {
        ImGui::BeginDisabled(welcomeOpen_ || nativeJob_.valid() ||
                             isepJob_.valid());
        if (ImGui::Button(tr(StudioText::IsepNativeEnable))) {
          nativeRequest_ = nativeProject_;
          nativeJob_ =
              FrameRequests::run([ref, g = isep_.selection.generation] {
                Store store(profile());
                return store.prepareNative(ref, runtimeTrust(store), g);
              });
        }
        ImGui::EndDisabled();
      }
      ImGui::PopID();
    }
    if (record.contains("adapters"))
      for (const auto &adapter : record.at("adapters")) {
        const auto &cid = adapter.at("id").get_ref<const std::string &>();
        const auto &status = adapter.at("status");
        ImGui::PushID(cid.c_str());
        ImGui::TextWrapped("%s · %s", adapter.at("type").get_ref<const std::string &>().c_str(),
                           adapter.at("label").get_ref<const std::string &>().c_str());
        if (status == "native-action") {
          if (ImGui::Button(tr(StudioText::IsepRunSdkAction))) {
            isepJob_ = FrameRequests::run([id,cid,generation=isep_.selection.generation,refresh] {
              Store store(profile());
              const auto output = store.invokeAction({generation,id,cid,"design"},runtimeTrust(store));
              auto view = refresh();
              view.diagnostic = output;
              return view;
            });
          }
        } else if (status == "build-input" || status == "generator" || status == "command-tool") {
          const bool tool = status == "command-tool";
          if (ImGui::Button(tr(tool ? StudioText::IsepRunPackageTool : StudioText::IsepSelectBuildInput))) {
            const auto destination = buildProfiles_.document().activeId;
            isepToolCancel_ = tool ? std::make_shared<std::atomic<bool>>(false) : nullptr;
            isepJob_ = FrameRequests::run([id,cid,gen=isep_.selection.generation,refresh,tool,destination,
                                         cancel=isepToolCancel_] {
              const auto folder = profile();
              Store store(folder);
              const auto trust = runtimeTrust(store);
              const auto source = store.acquireContribution({gen,id,cid,"build",trust.os,
                                                             trust.architecture,"desktop-cpp"},trust);
              auto view = refresh();
              auto pin = pinBuildInput(source);
              if (tool) {
                const auto result = usePackagedTool(store,pin,folder,trust,*cancel);
                view.diagnostic = "Exit: " + std::to_string(result.exitCode) + "\n" + result.output;
              } else {
                view.buildPin = std::move(pin);
                view.buildDestination = destination;
                view.buildCategory = source.adapter().at("type");
              }
              return view;
            });
          }
        } else if (status == "project-font") {
          const bool copy = ImGui::Button(tr(StudioText::IsepImportProjectFont));
          const bool embedding = ImGui::Button(tr(StudioText::IsepImportEmbeddableFont));
          if (copy || embedding) {
            const auto imported = std::string(tr(StudioText::ProjectFontImported));
            isepJob_ = FrameRequests::run([id, cid, imported, embedding, generation = isep_.selection.generation, refresh] {
              Store store(profile());
              auto data = store.projectFont(id, cid, generation, runtimeTrust(store));
              const auto flags = projectFontEmbeddingFlags(data.bytes);
              Isep::check(flags.has_value(), Isep::Code::UnsupportedVariant, "Expected standalone TrueType font");
              Isep::check(!embedding || (data.embeddingReviewAvailable && *flags == 0 && usableFontNotice(data.notice)),
                          Isep::Code::PermissionDenied, "Embedding requires a reviewed OFL license and unrestricted font flags");
              ProjectFontAsset font{nextId("font"), std::move(data.label), std::move(data.bytes),
                                    std::move(data.notice), embedding, false, *flags};
              const auto saved = saveProjectFont(defaultStudioStateDirectory(), font);
              Isep::check(bool(saved), Isep::Code::IoFailure, saved.error.c_str());
              auto view = refresh();
              view.diagnostic = imported;
              return view;
            });
          }
        } else if (status == "icon-map") {
          if (ImGui::Button(tr(StudioText::IsepPreviewIcons))) {
            isepJob_ = FrameRequests::run([id,cid,generation = isep_.selection.generation,refresh] {
              Store store(profile());
              const auto source = store.acquireContribution({generation,id,cid,"design"},runtimeTrust(store));
              auto view = refresh();
              view.iconMap = loadIconMap(source);
              view.iconPackage = id;
              view.iconContribution = cid;
              return view;
            });
          }
          if (isep_.iconPackage == id && isep_.iconContribution == cid)
            drawIconMap(isep_.iconMap);
        } else if (status == "studio-preset" || status == "project-template") {
          if (ImGui::Button(tr(StudioText::IsepUsePreset))) {
            isepJob_ = FrameRequests::run([id,cid,generation = isep_.selection.generation,refresh] {
              Store store(profile());
              const auto source = store.acquireContribution({generation,id,cid,"design"},runtimeTrust(store));
              auto preset = source.adapter();
              if (preset.at("status") == "project-template") {
                preset["templateRef"] = {{"package",id}, {"contribution",cid}, {"generation",generation}};
                preset["options"] = Json::object();
              }
              auto view = refresh();
              if (preset.contains("templateRef"))
                view.templateDocument = std::make_shared<const StudioProject>(loadIsepTemplate(source));
              view.preset = std::move(preset);
              return view;
            });
          }
        } else if (status == "no-adapter" || status == "not-selected") {
          ImGui::TextWrapped("%s", tr(status == "no-adapter" ? StudioText::IsepAdapterMissing : StudioText::IsepNotSelected));
        }
        ImGui::PopID();
      }
    if (ImGui::Button(tr(StudioText::IsepRemove)))
      isepRemove_ = id;
    if (isepRemove_ == id) {
      ImGui::TextWrapped("%s", tr(StudioText::IsepRemovalWarning));
      if (ImGui::Button(tr(StudioText::IsepConfirmRemove))) {
        isepRemove_.clear();
        isepJob_ = FrameRequests::run(
            [id, generation = isep_.selection.generation, pins = isepPins(),
             recent = recentProjects_, refresh] {
              Store store(profile());
              store.remove(id, generation, recentPins(recent, pins));
              return refresh();
            });
      }
      ImGui::SameLine();
      if (ImGui::Button(tr(StudioText::Cancel)))
        isepRemove_.clear();
    }
    ImGui::PopID();
  }
  if (!isep_.selection.generation.empty() &&
      ImGui::Button(tr(StudioText::IsepRollback))) {
    isepJob_ = FrameRequests::run([generation = isep_.selection.generation,
                                   pins = isepPins(), recent = recentProjects_,
                                   refresh] {
      Store store(profile());
      store.rollback(generation, runtimeTrust(store), recentPins(recent, pins));
      return refresh();
    });
  }
  ImGui::EndDisabled();
}
} // namespace ImGuiStudio

#include "store.hpp"
#include "image.hpp"
#include "native_internal.hpp"
#include "store_io.hpp"
#include <cmath>
#include <fstream>
#ifdef _WIN32
#include <aclapi.h>
#endif

namespace ImGuiStudio::Isep {
namespace {
using namespace StoreIo;
constexpr U64 controlLimit = 8 * MiB;
std::string hash(std::string_view data) { return hex(digest(bytes(data))); }
std::string canonical(const Json &val) {
  return canonicalAuthoring(val.dump());
}
#ifdef _WIN32
void privateNativeObject(HANDLE object) {
  HANDLE raw = nullptr;
  io(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &raw),
     "Cannot verify process user");
  Handle token(raw);
  alignas(TOKEN_USER) unsigned char
      data[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]{};
  DWORD length = 0;
  io(GetTokenInformation(token.fd, TokenUser, data, sizeof(data), &length),
     "Cannot verify user SID");
  auto user = reinterpret_cast<TOKEN_USER *>(data)->User.Sid;
  PSID owner = nullptr;
  PACL acl = nullptr;
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  io(GetSecurityInfo(object, SE_FILE_OBJECT,
                     OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                     &owner, nullptr, &acl, nullptr,
                     &descriptor) == ERROR_SUCCESS,
     "Cannot read native ACL");
  struct Release {
    PSECURITY_DESCRIPTOR d;
    ~Release() { LocalFree(d); }
  } release{descriptor};
  auto trusted = [&](PSID sid) {
    return sid &&
           (EqualSid(user, sid) || IsWellKnownSid(sid, WinLocalSystemSid) ||
            IsWellKnownSid(sid, WinBuiltinAdministratorsSid));
  };
  check(acl && trusted(owner), Code::UnsafePath,
        "Untrusted native owner or missing ACL");
  for (DWORD i = 0; i < acl->AceCount; ++i) {
    void *ptr = nullptr;
    io(GetAce(acl, i, &ptr), "Invalid ACL");
    auto ace = static_cast<ACCESS_ALLOWED_ACE *>(ptr);
    if ((ace->Header.AceFlags & INHERIT_ONLY_ACE) ||
        ace->Header.AceType == ACCESS_DENIED_ACE_TYPE)
      continue;
    check(ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE &&
              (!(ace->Mask &
                 (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA |
                  FILE_APPEND_DATA | FILE_DELETE_CHILD | FILE_WRITE_ATTRIBUTES |
                  WRITE_DAC | WRITE_OWNER | DELETE)) ||
               trusted(&ace->SidStart) ||
               IsWellKnownSid(&ace->SidStart, WinCreatorOwnerRightsSid)),
          Code::UnsafePath, "Native storage is writable by another principal");
  }
}
#endif
void integrity(bool ok) {
  check(ok, Code::IntegrityFailure, "ISEP store verification failed");
}
std::string identity(const Json &package) {
  return package.at("publisherId").get<std::string>() + "/" +
         package.at("id").get<std::string>();
}
std::string memberName(size_t ordinal) {
  return "member-" + std::to_string(ordinal);
}
Json decode(std::string_view raw) {
  auto json = Json::parse(raw, nullptr, false);
  integrity(json.is_object());
  return json;
}
void init(const fs::path &path) {
  check(path.is_absolute() &&
            fs::canonical(path.parent_path()) == path.parent_path(),
        Code::UnsafePath, "ISEP profile parent must be canonical");
#ifdef _WIN32
  if (!CreateDirectoryW(path.c_str(), nullptr))
    io(GetLastError() == ERROR_ALREADY_EXISTS, "Cannot create ISEP profile");
#else
  if (::mkdir(path.c_str(), 0700) != 0)
    io(errno == EEXIST, "Cannot create ISEP profile");
#endif
}
struct Registry {
  std::string id;
  U64 sequence = 0;
  Json slots = Json::object();
  std::string predecessor;
};
Registry snapshot(const Directory &root, std::string_view id) {
  if (id.empty())
    return {};
  integrity(digestName(id));
  auto raw = contents(root, "snapshot-" + std::string(id), controlLimit);
  integrity(hash(raw) == id);
  auto data = decode(raw);
  integrity(data.at("schema") == 1 &&
            data.at("sequence").is_number_unsigned() &&
            data.at("slots").is_object());
  for (const auto &slot : data.at("slots")) {
    integrity(slot.is_object() && slot.contains("active"));
    for (auto name : {"active", "prior"})
      if (slot.contains(name)) {
        const auto &artifact = slot.at(name);
        integrity(
            artifact.is_object() &&
            digestName(artifact.at("object").get_ref<const std::string &>()));
      }
  }
  auto predecessor = data.at("predecessor").get<std::string>();
  integrity(predecessor.empty() || digestName(predecessor));
  return {std::string(id), data.at("sequence").get<U64>(),
          std::move(data.at("slots")), predecessor};
}
Registry pointer(const Directory &root, const char *name) {
  if (!root.exists(name)) {
    integrity(std::string_view(name) != "current" || !root.exists("previous"));
    return {};
  }
  auto p = decode(contents(root, name, 512));
  auto result = snapshot(root, p.at("sha256").get<std::string>());
  integrity(!result.id.empty() && result.sequence == p.at("generation"));
  return result;
}
std::string pointerText(const Registry &state) {
  return canonical({{"sha256", state.id}, {"generation", state.sequence}});
}
Registry publish(const Directory &root, const Registry &base, Json slots,
                 const Checkpoint &fault, bool recordPrevious = true) {
  auto watermark = base.sequence;
  if (root.exists("sequence"))
    watermark = std::max(
        watermark,
        decode(contents(root, "sequence", 256)).at("highest").get<U64>());
  check(watermark < 9007199254740991ULL, Code::LimitExceeded,
        "ISEP generation counter exhausted");
  Registry next{"", watermark + 1, std::move(slots), base.id};
  auto raw = canonical({{"schema", 1},
                        {"sequence", next.sequence},
                        {"predecessor", base.id},
                        {"slots", next.slots}});
  quota("registry", raw.size(), controlLimit);
  next.id = hash(raw);
  auto snapshotName = "snapshot-" + next.id;
  if (!root.exists(snapshotName)) {
    auto temp = "write-" + nonce();
    try {
      writeFile(root, temp, raw);
      root.rename(temp, root, snapshotName, false);
    } catch (...) {
      root.unlink(temp);
      throw;
    }
  } else
    integrity(contents(root, snapshotName, controlLimit) == raw);
  if (recordPrevious && !base.id.empty())
    replace(root, "previous", pointerText(base));
  replace(root, "sequence", canonical({{"highest", next.sequence}}));
  root.sync();
  if (fault)
    fault(Progress::BeforeSwap);
  replace(root, "current", pointerText(next));
  try {
    root.sync();
  } catch (...) {
    throw Error(
        Code::CommitUncertain,
        "Reopen the ISEP registry to determine the effective generation");
  }
  if (fault)
    fault(Progress::AfterSwap);
  return next;
}
void matches(const Registry &base, std::string_view expected) {
  check(base.id == expected, Code::StoreConflict,
        "ISEP selection changed. Review the installation plan again");
}
Registry previousSelection(const Directory &root, const Registry &current) {
  auto previous = snapshot(root, current.predecessor);
  integrity(previous.id.empty() || previous.sequence < current.sequence);
  return previous;
}
using Sources = std::map<std::string, fs::path>;
Sources sources(const fs::path &root, const Selection &current) {
  Sources result;
  for (const auto &slot : current.packages)
    for (auto key : {"active", "prior"}) {
      if (!slot.contains(key))
        continue;
      const auto id = slot.at(key).at("object").get<std::string>();
      integrity(digestName(id));
      result.emplace(id, root / ("object-" + id) / "package");
    }
  return result;
}
fs::path candidatePath(const fs::path &sourceRoot, const Json &item,
                       const Sources &installed) {
  if (item.contains("installedObject"))
    return installed.at(item.at("installedObject").get<std::string>());
  auto relative = utf8Path(item.at("file").get<std::string>());
  check(!relative.empty() && !relative.has_root_path(), Code::UnsafePath,
        "Expected a relative package path");
  auto path = fs::canonical(sourceRoot);
  for (const auto &part : relative) {
    check(part != "." && part != "..", Code::UnsafePath, "Unsafe package path");
    path /= part;
    check(!fs::is_symlink(fs::symlink_status(path)) &&
              fs::canonical(path) == path,
          Code::UnsafePath, "Redirected package path");
  }
  return path;
}
bool validCatalogOrigin(std::string_view origin) {
  return !origin.empty() && origin != "local" && origin.size() <= 96 &&
         origin.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") ==
             origin.npos;
}
CatalogRevocations readCatalogDecisions(const Directory &root,
                                        const char *file) {
  if (!root.exists(file))
    return {};
  auto document = decode(contents(root, file, controlLimit));
  integrity(document.at("schema") == 1);
  auto rows = document.at("entries").get<CatalogRevocations>();
  for (const auto &[origin, publisher, digest] : rows)
    integrity(validCatalogOrigin(origin) && !publisher.empty() &&
              publisher.size() <= 96 && digestName(digest));
  return rows;
}
CatalogRevocations readCatalogRevocations(const Directory &root) {
  return readCatalogDecisions(root, "catalog-revocations");
}
void checkCatalogRevocation(const CatalogRevocations &restrictions,
                            const Json &pkg) {
  check(!restrictions.contains({pkg.at("origin").get<std::string>(),
                                pkg.at("publisherId").get<std::string>(),
                                pkg.at("manifestSha256").get<std::string>()}),
        Code::Revoked, "Artifact revoked by its catalog");
}
Policy policyFor(const Trust &trust, const Json &package) {
  Policy policy;
  policy.revokedKeys = trust.revokedKeys;
  if (package.contains("record"))
    policy.allowDevelopment =
        package.at("record")
            .value("catalogTransport", Json::object())
            .value("authorizedMaximum", general.file) == development.file;
  auto id = package.at("publisherId").get<std::string>();
  if (trust.identityState.contains(id)) {
    auto &state = trust.identityState.at(id);
    policy.lastSequence = state.at("sequence").get<size_t>();
    policy.lastProofHash = state.at("proofHash").get<std::string>();
  }
  return policy;
}
const CatalogArtifact *catalogExpectation(const Trust &trust,
                                          const Json &package) {
  if (package.at("origin") == "local" || package.contains("installedObject"))
    return nullptr;
  const CatalogArtifact *result = nullptr;
  for (const auto &target : trust.catalogTargets) {
    if (package.at("origin") != target.origin ||
        package.at("channel") != target.channel ||
        package.at("manifestSha256") != target.artifact.manifestSha256)
      continue;
    check(!result, Code::StoreConflict, "Ambiguous catalog target");
    result = &target.artifact;
  }
  check(result, Code::UntrustedPublisher,
        "No authenticated catalog target for source and channel");
  return result;
}
Reader openCandidate(const fs::path &file, const Json &package,
                     const Trust &trust, std::stop_token stop,
                     const CatalogArtifact *target) {
  auto policy = policyFor(trust, package);
  if (target)
    return Reader(file, policy, stop, *target);
  return Reader(file, policy, stop);
}
Json authenticate(const Reader &reader, const Json &pkg, const Trust &trust) {
  auto &inspection = reader.inspection();
  auto actual = hash(inspection.manifest);
  checkCatalogRevocation(trust.catalogRevocations, pkg);
  auto manifest = decode(inspection.manifest);
  integrity(actual == pkg.at("manifestSha256").get<std::string>() &&
            manifest.at("id") == pkg.at("id") &&
            manifest.at("version") == pkg.at("version") &&
            manifest.at("publisher").at("id") == pkg.at("publisherId"));
  const auto publisher = pkg.at("publisherId").get<std::string>();
  bool signedPackage = !inspection.signer.empty();
  if (hasModule(manifest))
    check(signedPackage && trust.nativeKeys.contains(inspection.signer) &&
              trust.localManifests.contains(actual),
          Code::UntrustedPublisher,
          "Native package requires a trusted signing key and exact approval");
  if (pkg.contains("signer"))
    integrity(pkg.at("signer").get<std::string>() == inspection.signer);
  const auto origin = pkg.at("origin").get<std::string>();
  const bool approved = origin == "local"
                            ? trust.localManifests.contains(actual)
                            : trust.approvedCatalogArtifacts.contains(
                                  {origin, publisher, actual});
  check(signedPackage ? trust.publishers.contains(publisher) || approved
                      : origin == "local" && approved &&
                            !trust.identityState.contains(publisher),
        Code::UntrustedPublisher,
        "Publisher or exact local manifest has not been trusted");
  return manifest;
}
void validateActionDescriptor(const Json &component,const Json &descriptor) {
  const auto &options = descriptor.at("options");
  const auto &features = component.at("requirements").at("features");
  check(descriptor.at("adapterId") == "studio.sdk_action" && descriptor.at("resources").empty() &&
            options.size() == 1 && options.value("scope",Json()) == "profile" &&
            !descriptor.contains("export") && component.at("activation").at("reload") == "deferred" &&
            !component.at("activation").contains("stateSchema") &&
            std::ranges::find(features,"studio.action.v1") != features.end(),
        Code::UnsupportedVariant,"Unsupported synchronous SDK action descriptor");
}

const Json &moduleVariant(const Json &manifest, const Json &c,
                          const Json &chosen, const Json &os,
                          const Json &arch) {
  auto &ids =
      chosen.at(c.at("id").get<std::string>()).at("variants").at("design");
  const Json *result = nullptr;
  for (auto &v : manifest.at("variants")) {
    if (v.at("role") != "studio-module" ||
        std::ranges::find(ids, v.at("id")) == ids.end())
      continue;
    auto &refs = c.at("variantIds");
    check(!result && std::ranges::find(refs, v.at("id")) != refs.end() &&
              v.at("os") == os && v.at("arch") == arch &&
              v.at("scope") == "host" && v.at("abi") == (c.at("type") == "extension" ? actionAbi() : widgetAbi()) &&
              v.at("runtime") == "freestanding",
          Code::UnsupportedVariant, "Invalid SDK variant");
    result = &v;
  }
  check(result != nullptr, Code::UnsupportedVariant, "Missing SDK module");
  return *result;
}
void inspectSelection(Reader &reader, const Json &manifest, const Json &chosen,
                      const Json &os, const Json &arch, std::stop_token stop) {
  for (auto &c : manifest.at("contributions")) {
    if (c.at("activation").at("mode") != "sdk-module" ||
        !chosen.contains(c.at("id").get<std::string>()))
      continue;
    auto &v = moduleVariant(manifest, c, chosen, os, arch);
    const bool action = c.at("type") == "extension";
    check(c.at("descriptorVersion") == 1 &&
              (c.at("activation").at("reload") == "deferred" ||
               (c.at("activation").at("reload") == "generation" &&
                c.at("activation").contains("stateSchema") &&
                c.at("activation").at("stateSchema").is_number_unsigned() &&
                c.at("activation").at("stateSchema") > 0 &&
                c.at("activation").at("stateSchema") <= UINT32_MAX)),
          Code::UnsupportedVariant,
          "Expected deferred widget or generation with state schema");
    auto descriptorRoute = c.at("descriptor").get<std::string>();
    auto descriptor = std::ranges::lower_bound(
        reader.members(), descriptorRoute, {}, &Member::path);
    integrity(descriptor != reader.members().end() &&
              descriptor->path == descriptorRoute &&
              descriptor->plain <= 4 * MiB);
    auto raw = reader.read(descriptor - reader.members().begin(), stop);
    auto data = decode(std::string(raw.begin(), raw.end()));
    if (action) {
      validateActionDescriptor(c,data);
    } else {
      check(data.at("renderer").at("kind") == "sdk" &&
                data.at("renderer").at("id") == "isep.reverse_slider" &&
                data.at("propertySchemaVersion") == 1,
            Code::UnsupportedVariant, "No supported SDK widget renderer");
    }
    auto permissions = action ? std::set<std::string>{"native.execute@profile"} : widgetPermissions();
    for (auto &p : c.at("permissions"))
      if (p.at("required") == true)
        permissions.erase(p.at("id").get<std::string>() + "@" +
                          p.at("scope").get<std::string>());
    check(permissions.empty(), Code::PermissionDenied,
          "SDK module must request the required permissions");
    check(c.at("requirements").at("extensionAbi") == (action ? actionAbi() : widgetAbi()) &&
              manifest.contains("provenance") &&
              !manifest.at("provenance").empty(),
          Code::UnsupportedVariant, "Missing ABI or provenance");
    inspectVariant(manifest, v, reader, stop);
  }
}
Json selected(const Json &manifest, const Json &plan, const Json &package) {
  auto id = identity(package);
  auto chosen = Json::object();
  for (const auto &c : manifest.at("contributions")) {
    auto cid = c.at("id").get<std::string>();
    auto key = id + "#" + cid;
    if (!plan.at("contributions").contains(key))
      continue;
    check(c.at("activation").at("mode") == "data" ||
              c.at("activation").at("mode") == "host-recipe" ||
              c.at("activation").at("mode") == "build-input" ||
              c.at("activation").at("mode") == "external-tool" ||
              (c.at("activation").at("mode") == "sdk-module" &&
               (c.at("type") == "widget" || c.at("type") == "extension")),
          Code::UnsupportedVariant, "Unsupported activation mode");
    chosen[cid] = plan.at("contributions").at(key);
  }
  return chosen;
}
std::vector<size_t> ordinals(const Json &manifest, const Json &chosen,
                             size_t count, bool signedPackage) {
  std::set<std::string> groups, variants;
  for (const auto &c : manifest.at("contributions")) {
    const auto id = c.at("id").get<std::string>();
    if (!chosen.contains(id))
      continue;
    for (const auto &group : c.at("fileSetIds"))
      groups.insert(group.get<std::string>());
    for (const auto &ids : chosen.at(id).at("variants"))
      for (const auto &item : ids)
        variants.insert(item.get<std::string>());
  }
  for (const auto &v : manifest.at("variants"))
    if (variants.contains(v.at("id").get<std::string>())) {
      check(v.at("role") == "data" || signedPackage,
            Code::UnsupportedVariant, "Executable and build variants require a signed package");
      for (const auto &group : v.at("fileSetIds"))
        groups.insert(group.get<std::string>());
    }
  std::vector<size_t> indices;
  for (const auto &group : manifest.at("fileSets")) {
    if (group.at("role") != "common" &&
        !groups.contains(group.at("id").get<std::string>()))
      continue;
    check(signedPackage || (group.at("role") != "executable" && group.at("role") != "module" &&
                           group.at("role") != "library" && group.at("role") != "runtime"),
          Code::UntrustedPublisher, "Binary members require a signed package");
    for (const auto &range : group.at("ranges")) {
      auto first = range[0].get<size_t>(), n = range[1].get<size_t>();
      integrity(first <= count && n <= count - first);
      for (size_t i = first; i < first + n; ++i)
        indices.push_back(i);
    }
  }
  std::sort(indices.begin(), indices.end());
  return indices;
}
size_t memberOrdinal(const Reader &reader, const std::string &path) {
  const auto members = reader.members();
  auto member = std::ranges::lower_bound(members, path, {}, &Member::path);
  integrity(member != members.end() && member->path == path);
  return static_cast<size_t>(member - members.begin());
}
std::string memberText(Reader &reader, const std::string &path, U64 limit, std::stop_token stop = {}) {
  const auto ordinal = memberOrdinal(reader, path);
  quota("adapter resource", reader.members()[ordinal].plain, limit);
  const auto data = reader.read(ordinal, stop);
  return {data.begin(), data.end()};
}
bool widgetRecipeSupported(const Json &component, const Json &descriptor);
struct AdapterEntry {
  std::string_view type, id, mode, status;
  unsigned version;
  std::string_view offered;
  bool build = false, exportCpp = false;
};
constexpr AdapterEntry adapters[] = {
    {"backend", "studio.cpp_backend", "build-input", "build-input", 1, "desktop-renderer", true, true},
    {"sdk", "studio.cpp_static_sdk", "build-input", "build-input", 1, "desktop-static-sdk", true, true},
    {"target", "studio.desktop_target", "build-input", "build-input", 1, "desktop-target", true, true},
    {"toolchain", "studio.local_gnu_toolchain", "build-input", "build-input", 1, "desktop-toolchain", true, false},
    {"language", "studio.generator_process", "external-tool", "generator", 1, "language-generator", true, false},
    {"tool", "studio.command_tool", "external-tool", "command-tool", 1, "desktop-command", true, false},
    {"extension", "studio.sdk_action", "sdk-module", "native-action", 1, "profile-action"},
    {"widget", "imgui.slider_float", "", "widget", 1, "widget"},
    {"widget", "isep.reverse_slider", "sdk-module", "widget", 1, "widget"},
    {"font", "studio.project_font", "data", "project-font", 1, "project-font"},
    {"theme", "studio.palette", "data", "studio-preset", 1, "studio-preset"},
    {"theme", "studio.custom_palette", "data", "studio-preset", 1, "studio-preset"},
    {"icon", "studio.icon_map", "data", "icon-map", 1, "icon-map"},
    {"template", "studio.project_template", "data", "project-template", 1, "project-template"},
    {"workspace", "studio.workspace_layout", "data", "studio-preset", 1, "studio-preset"},
    {"workspace", "studio.designer_layout", "data", "studio-preset", 1, "studio-preset"},
    {"template", "studio.canvas_template", "data", "studio-preset", 1, "studio-preset"},
};

const AdapterEntry *findAdapter(const Json &component, const Json &descriptor) {
  const auto widget = component.at("type") == "widget";
  const auto &id = widget ? descriptor.at("renderer").at("id") : descriptor.at("adapterId");
  const auto match = std::ranges::find_if(adapters, [&](const auto &entry) {
    return component.at("type") == entry.type && id == entry.id &&
           component.at("descriptorVersion") == entry.version;
  });
  if (match == std::end(adapters))
    return nullptr;
  if (widget && !widgetRecipeSupported(component, descriptor))
    return nullptr;
  check(match->mode.empty() || component.at("activation").at("mode") == match->mode,
        Code::InvalidManifest, "Invalid adapter activation mode");
  return &*match;
}

bool toolPermission(const Json &component) {
  return std::ranges::any_of(component.at("permissions"), [](const auto &entry) {
    return entry.at("id") == "tool.execute" && entry.at("scope") == "profile" && entry.at("required") == true;
  });
}

static constexpr std::string_view desktopTarget = "desktop-cpp";

void validateBuildAdapter(const AdapterEntry &adapter, const Json &component,
                          const Json &descriptor, const Json &manifest,
                          const Json &selected) {
  const bool generator = adapter.status == "generator";
  const bool executable = adapter.type == "tool" || generator;
  const auto &options = descriptor.at("options");
  const auto &resources = descriptor.at("resources");
  const auto &purposes = selected.at("variants");
  const auto purpose = purposes.contains("export") ? "export" : purposes.contains("build") ? "build" : "";
  auto fields = [&](std::initializer_list<const char *> names) {
    return options.size() == names.size() && std::ranges::all_of(names, [&](const char *key) {
      return options.contains(key) && options.at(key).is_string() &&
             !options.at(key).get_ref<const std::string &>().empty() &&
             options.at(key).get_ref<const std::string &>().size() <= 240 &&
             options.at(key).get_ref<const std::string &>().find_first_of("\r\n") == std::string::npos &&
             options.at(key).get_ref<const std::string &>().find('\0') == std::string::npos;
    });
  };
  if (adapter.type == "target") {
    check(resources.empty() && fields({"kind","configuration"}) &&
              options.at("kind") == desktopTarget &&
              (options.at("configuration") == "Release" || options.at("configuration") == "Debug"),
          Code::InvalidManifest, "Invalid desktop C++ target");
    return;
  }
  if (adapter.type == "toolchain") {
    check(resources.empty() && fields({"compilerVersion","linkerVersion"}) &&
              toolPermission(component), Code::InvalidManifest, "Invalid local GNU toolchain");
    return;
  }

  const Json *variant = nullptr;
  if (*purpose) {
    const auto &ids = purposes.at(purpose);
    const auto role = executable ? "tool" : adapter.type == "sdk" ? "build-library" : "data";
    for (const auto &item : manifest.at("variants"))
      if (item.at("role") == role && std::ranges::find(ids, item.at("id")) != ids.end()) {
        check(!variant, Code::UnsupportedVariant, "Ambiguous build adapter variant");
        variant = &item;
      }
    check(variant && variant->at("scope") == (executable ? "execution" : "export") &&
              (generator ? !variant->contains("target") :
                           variant->value("target",std::string(desktopTarget)) == desktopTarget),
          Code::UnsupportedVariant, "Build adapter requires a matching selected variant");
  }

  const auto payloadKey = adapter.type == "backend" ? "source" : adapter.type == "sdk" ? "library" : "program";
  auto includesPayload = [&](std::string_view key) {
    return key == payloadKey || key.starts_with(std::string(payloadKey) + ".");
  };
  check(std::ranges::any_of(resources.items(), [&](const auto &entry) { return includesPayload(entry.key()); }),
        Code::InvalidManifest, "Build adapter payload missing");
  if (variant) {
    const auto qualified = std::string(payloadKey) + "." + variant->at("id").get<std::string>();
    const auto file = resources.contains(qualified) ? resources.at(qualified) : resources.value(payloadKey, Json());
    check(file.is_string(), Code::UnsupportedVariant, "No resource binding for the selected variant");
    if (executable)
      check(file == variant->at("entry"), Code::InvalidManifest, "Tool resource differs from variant entry");
  }
  if (adapter.type == "backend") {
    check(fields({"renderer","imgui"}) && options.at("renderer") == "opengl" &&
              options.at("imgui") == "1.91.5" && resources.size() <= 8 &&
              std::ranges::all_of(resources.items(), [&](const auto &entry) {
                return includesPayload(entry.key()) && entry.value().template get<std::string>().ends_with(".cpp");
              }),
          Code::UnsupportedVariant, "Expected an OpenGL backend source for Dear ImGui 1.91.5");
    return;
  }
  if (adapter.type == "sdk") {
    check(options.empty() && resources.size() >= 2 && resources.size() <= 16 &&
              std::ranges::any_of(resources.items(), [](const auto &entry) { return entry.key().starts_with("header."); }),
          Code::InvalidManifest, "Expected a static library and SDK headers");
    if (variant)
      check(variant->value("linkKind", std::string{}) == "static",
            Code::UnsupportedVariant, "SDK inputs require a static library variant");
    for (const auto &[key,path] : resources.items()) {
      const auto &file = path.get_ref<const std::string &>();
      if (includesPayload(key)) {
        check(file.ends_with(".a") || file.ends_with(".lib"), Code::InvalidManifest, "Invalid SDK archive");
        continue;
      }
      check(key.starts_with("header.") && key.size() > 9 && key.size() <= 87 &&
                key.substr(7).starts_with("isep_") && key.ends_with(".h") &&
                key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") == key.npos &&
                file.ends_with(".h"), Code::InvalidManifest, "Invalid SDK header binding");
    }
    return;
  }
  auto versionOnly = options;
  versionOnly.erase("arguments");
  if (generator) {
    versionOnly.erase("protocol");
    versionOnly.erase("mode");
    const auto mode = options.value("mode",Json());
    const auto &features = component.at("requirements").at("features");
    const bool projectRead = std::ranges::any_of(component.at("permissions"),[](const auto &permission) {
      return permission.at("id") == "project.read" && permission.at("scope") == "project" &&
             permission.at("required") == true;
    });
    check(options.value("protocol",Json()) == 1 && (mode == "compiled" || mode == "interpreted") &&
              !options.contains("arguments") && projectRead &&
              std::ranges::find(features,"studio.generator.v1") != features.end(),
          Code::UnsupportedVariant,"Unsupported external generator protocol or permissions");
  }
  const auto arguments = options.value("arguments", Json::array());
  const auto versionLine = versionOnly.value("versionOutput",Json());
  check(versionOnly.size() == 1 && versionLine.is_string() &&
            !versionLine.get_ref<const std::string &>().empty() &&
            versionLine.get_ref<const std::string &>().size() <= 240 &&
            std::ranges::none_of(versionLine.get_ref<const std::string &>(), [](unsigned char c) { return c < 32; }) &&
            arguments.is_array() && arguments.size() <= 16 && toolPermission(component) && resources.size() <= 8 &&
            std::ranges::all_of(resources.items(), [&](const auto &entry) { return includesPayload(entry.key()); }),
        Code::InvalidManifest, "Invalid command tool entry or permission");
  for (const auto &arg : arguments)
    check(arg.is_string() && arg.get_ref<const std::string &>().size() <= 256 &&
              arg.get_ref<const std::string &>().find('\0') == std::string::npos,
          Code::InvalidManifest, "Invalid structured tool argument");
}

Json adapterMatrix(const Json &manifest, const Json &chosen, Reader &reader, std::stop_token stop) {
  Json result = Json::array();
  for (const auto &component : manifest.at("contributions")) {
    const auto cid = component.at("id").get<std::string>();
    const auto type = component.at("type").get<std::string>();
    Json row{{"id", cid}, {"type", type}, {"label", component.at("name")}, {"status", "not-selected"}};
    if (!chosen.contains(cid)) {
      result.push_back(std::move(row));
      continue;
    }
    poll(stop);
    const auto descriptor = decode(memberText(reader, component.at("descriptor"), 4 * MiB, stop));
    row["label"] = descriptor.at("label");
    const auto *adapter = findAdapter(component, descriptor);
    row["adapterId"] = type == "widget" ? descriptor.at("renderer").at("id") : descriptor.at("adapterId");
    row["descriptorVersion"] = component.at("descriptorVersion");
    row["status"] = adapter ? adapter->status : "no-adapter";
    row["requiredFeatures"] = component.at("requirements").at("features");
    row["offered"] = adapter ? Json::array({adapter->offered}) : Json::array();
    row["roles"] = Json::array();
    if (adapter) {
      for (const auto &[purpose, ids] : chosen.at(cid).at("variants").items()) {
        const bool exportRecipe = purpose == "export" && type == "widget" &&
            std::ranges::any_of(descriptor.at("export"), [&](const auto &recipe) {
              return recipe.at("recipe") == adapter->id && recipe.at("variantIds") == ids;
            });
        if ((purpose == "design" && !adapter->build) || exportRecipe ||
            (purpose == "build" && adapter->build) || (purpose == "export" && adapter->exportCpp))
          row["roles"].push_back(purpose);
      }
    }
    if (type != "widget") {
      if (adapter && adapter->build) {
        validateBuildAdapter(*adapter, component, descriptor, manifest, chosen.at(cid));
        const auto &purposes = chosen.at(cid).at("variants");
        if (purposes.contains("build") || purposes.contains("export"))
          check(!reader.inspection().signer.empty(), Code::UntrustedPublisher, "Build consumer requires a signed package");
        row["options"] = descriptor.at("options");
      }
      if (adapter && adapter->status == "native-action") {
        validateActionDescriptor(component,descriptor);
        row["options"] = descriptor.at("options");
      }
      auto &resources = descriptor.at("resources");
      row["resources"] = resources;
      std::set<std::string> nativeGroups;
      if (adapter && adapter->build && (type == "backend" || type == "sdk" || type == "tool" || type == "language")) {
        const auto &purposes = chosen.at(cid).at("variants");
        const auto purpose = purposes.contains("export") ? "export" : purposes.contains("build") ? "build" : "";
        const std::string payload = type == "backend" ? "source" : type == "sdk" ? "library" : "program";
        const auto wantedRole = type == "backend" ? "data" : type == "sdk" ? "build-library" : "tool";
        auto &exposed = row["resources"];
        for (const auto &[key,value] : resources.items())
          if (key == payload || key.starts_with(payload + ".")) exposed.erase(key);
        if (*purpose)
          for (const auto &variant : manifest.at("variants"))
            if (variant.at("role") == wantedRole &&
                std::ranges::find(purposes.at(purpose),variant.at("id")) != purposes.at(purpose).end()) {
              const auto key = payload + "." + variant.at("id").get<std::string>();
              exposed[payload] = resources.contains(key) ? resources.at(key) : resources.at(payload);
              nativeGroups = variant.at("fileSetIds").get<std::set<std::string>>();
            }
      }
      std::set<std::string> groups = component.at("fileSetIds").get<std::set<std::string>>();
      for (const auto &list : chosen.at(cid).at("variants"))
        for (const auto &id : list)
          for (const auto &variant : manifest.at("variants"))
            if (variant.at("id") == id)
              for (const auto &group : variant.at("fileSetIds"))
                groups.insert(group.get<std::string>());
      for (const auto &[role, route] : row.at("resources").items()) {
        check(!role.empty() && route.is_string(), Code::InvalidManifest, "Expected an adapter resource path");
        const auto ordinal = memberOrdinal(reader, route.get<std::string>());
        const auto usable = std::ranges::any_of(manifest.at("fileSets"), [&](const auto &group) {
          const auto id = group.at("id").template get<std::string>();
          if (!groups.contains(id) || group.at("role") == "descriptor")
            return false;
          if (adapter && adapter->build) {
            if (role == "library" && (!nativeGroups.contains(id) || group.at("role") != "library")) return false;
            if (role == "source" && (!nativeGroups.contains(id) || group.at("role") != "source")) return false;
            if (role == "program" && (!nativeGroups.contains(id) || group.at("role") != "executable")) return false;
            if (role.starts_with("header.") && group.at("role") != "header") return false;
          }
          return std::ranges::any_of(group.at("ranges"), [&](const auto &range) {
            const auto first = range[0].template get<size_t>();
            return ordinal >= first && ordinal - first < range[1].template get<size_t>();
          });
        });
        check(usable, Code::InvalidManifest, "Adapter resource outside selected contribution");
      }
      if (adapter && adapter->status == "project-font") {
        const auto &options = descriptor.at("options");
        check(component.at("activation").at("mode") == "data" && resources.size() == 1 &&
                  resources.contains("font") && options.size() == 2 && options.contains("family") &&
                  options.contains("style") && options.at("family").is_string() && options.at("style").is_string(),
              Code::InvalidManifest, "Invalid project font descriptor");
      }
      if (adapter && adapter->status == "icon-map") {
        check(!resources.empty() && resources.size() <= 16 && descriptor.at("options").empty(),
              Code::InvalidManifest, "Invalid icon map");
        for (const auto &[id, path] : resources.items())
          check(id.size() <= 80 && id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") == id.npos,
                Code::InvalidManifest, "Invalid icon ID");
      }
      if (adapter && adapter->status == "project-template") {
        check(resources.contains("project") && resources.size() <= 9 && descriptor.at("options").empty(),
              Code::InvalidManifest, "Expected an ISFS document and up to eight image bindings");
        for (const auto &[role, path] : resources.items())
          check(role == "project" || (role.starts_with("image.") && role.size() > 6),
                Code::InvalidManifest, "Invalid project template resource role");
      }
      if (adapter && adapter->status == "studio-preset") {
        const auto &options = descriptor.at("options");
        check(resources.empty(), Code::InvalidManifest, "Expected a resource-free Studio preset");
        if (adapter->id == "studio.custom_palette") {
          check(options.size() == 9 && options.value("light", Json()).is_boolean() &&
                    !descriptor.at("label").get_ref<const std::string &>().empty() &&
                    descriptor.at("label").get_ref<const std::string &>().size() <= 100,
                Code::InvalidManifest, "Invalid custom palette");
          for (auto role : {"workspace","panel","surface","border","accent","text","secondary","focus"})
            check(options.contains(role) && options.at(role).is_number_unsigned() &&
                      options.at(role) <= 0xffffffu, Code::InvalidManifest, "Invalid custom palette color");
        } else if (type == "theme") {
          check(options.size() == 1 && options.contains("palette") && options.at("palette").is_string(),
                Code::InvalidManifest, "Invalid palette preset");
          constexpr std::string_view palettes[]{"midnight","graphite","ocean","forest","plum","porcelain","studio"};
          check(std::ranges::find(palettes, options.at("palette").get<std::string>()) != std::end(palettes),
                Code::UnsupportedVariant, "Unknown Studio palette");
        } else if (type == "workspace") {
          check(options.size() == (adapter->id == "studio.workspace_layout" ? 9 : 4),
                Code::InvalidManifest, "Invalid Designer layout");
          for (auto field : {"widgets","hierarchy","inspector","code"})
            check(options.contains(field) && options.at(field).is_boolean(),
                  Code::InvalidManifest, "Invalid Designer panel flag");
          if (adapter->id == "studio.workspace_layout") {
            check(options.contains("canvasOnly") && options.at("canvasOnly").is_boolean(),
                  Code::InvalidManifest, "Invalid Designer canvas flag");
            for (auto dimension : {"leftWidth","inspectorWidth","hierarchyHeight","codeHeight"}) {
              const bool automatic = std::string_view(dimension).ends_with("Height");
              const auto value = options.value(dimension, Json());
              check(value.is_number_unsigned() && value <= 16384 &&
                        (value >= (automatic ? 100 : 120) || (automatic && value == 0)),
                    Code::InvalidManifest, "Invalid Designer layout dimension");
            }
          }
        } else {
          check(options.size() == 3 && options.contains("addWindow") && options.at("addWindow").is_boolean(),
                Code::InvalidManifest, "Invalid canvas template");
          for (auto field : {"width","height"})
            check(options.contains(field) && options.at(field).is_number_unsigned() &&
                      options.at(field).get<U64>() >= 64 && options.at(field).get<U64>() <= 8192,
                  Code::InvalidManifest, "Invalid template canvas size");
        }
        row["options"] = options;
      }
    }
    result.push_back(std::move(row));
  }
  return result;
}
void eraseStage(const Directory &root, const std::string &name,
                const std::vector<std::string> &files) {
  {
    auto child = root.child(name);
    for (const auto &file : files)
      child.unlink(file);
  }
  root.unlink(name, true);
}
struct Stage {
  const Directory &root;
  std::string name;
  std::vector<std::string> files;
  bool promoted = false;
  explicit Stage(const Directory &parent)
      : root(parent), name("txn-" + nonce()) {
    root.child(name, true);
  }
  ~Stage() {
    if (!promoted)
      try {
        eraseStage(root, name, files);
      } catch (...) {
      }
  }
};
void copyPackage(const fs::path &source, const Directory &stage, U64 expected,
                 std::stop_token stop) {
  // The import source need not have private permissions. Verify the controlled
  // copy independently.
#ifdef _WIN32
  Handle input(CreateFileW(source.c_str(), GENERIC_READ, FILE_SHARE_READ,
                           nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT,
                           nullptr));
  ordinary(input, false);
#else
  Handle input(
      ::open(source.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK));
  io(input.fd != invalid, "Cannot open import package");
  struct stat from{};
  io(::fstat(input.fd, &from) == 0, "Cannot inspect import package");
  check(S_ISREG(from.st_mode) && from.st_nlink == 1, Code::UnsafePath,
        "Import package is not a regular file");
#endif
  auto target = stage.open("package", Open::Create);
  U64 count = 0;
  std::vector<unsigned char> buffer(256 * 1024);
  while (true) {
    poll(stop);
    auto n = read(input, buffer);
    if (!n)
      break;
    count += n;
    integrity(count <= expected);
    write(target, Bytes(buffer).first(n));
  }
  integrity(count == expected);
  flush(target);
}
Json reviewInformation(Reader &reader, const Json &manifest,
                       std::stop_token stop) {
  Json result = {{"publisher", manifest.at("publisher").at("name")},
                 {"name", manifest.at("name")},
                 {"license", manifest.at("license")},
                 {"thirdParty", manifest.at("thirdParty")}};
  Json documents = Json::object();
  std::set<std::string> routes;
  for (auto field : {"texts", "notices"}) {
    for (const auto &path : manifest.at("license").at(field))
      routes.insert(path.get<std::string>());
    for (const auto &third : manifest.at("thirdParty"))
      for (const auto &path : third.at("license").at(field))
        routes.insert(path.get<std::string>());
  }
  U64 total = 0;
  for (const auto &path : routes) {
    auto members = reader.members();
    auto it = std::ranges::lower_bound(members, path, {}, &Member::path);
    integrity(it != members.end() && it->path == path);
    total += it->plain;
    quota("license review", total, 2 * MiB);
    auto raw = reader.read(it - members.begin(), stop);
    std::string legal(raw.begin(), raw.end());
    // Preserve original bytes as hex, including notices with non-UTF-8
    // encodings.
    documents[path] = hex(Bytes(
        reinterpret_cast<const unsigned char *>(legal.data()), legal.size()));
  }
  result["documentsHex"] = std::move(documents);
  result["signedBy"] = reader.inspection().signer;
  if (hasModule(manifest)) {
    result["native"] = true;
    result["variants"] = manifest.at("variants");
    result["provenance"] = manifest.at("provenance");
  }
  return result;
}
Json objectRecord(const Directory &root, const Json &artifact,
                  const Trust &trust) {
  if (artifact.at("origin") != "local")
    checkCatalogRevocation(readCatalogRevocations(root), artifact);
  auto name = artifact.at("object").get<std::string>();
  integrity(digestName(name));
  auto dir = root.child("object-" + name);
  auto raw = contents(dir, "complete", controlLimit);
  integrity(hash(raw) == name && decode(raw) == artifact.at("record"));
  auto package = dir.open("package", Open::Read);
  Reader reader(dir.path() / "package", policyFor(trust, artifact));
  auto manifest = authenticate(reader, artifact, trust);
  return manifest;
}
void verifySlots(const Directory &root, const Json &slots, const Trust &trust) {
  for (const auto &slot : slots) {
    const auto &artifact = slot.at("active");
    objectRecord(root, artifact, trust);
    auto dir = root.child("object-" + artifact.at("object").get<std::string>());
    auto stable = dir.open("package", Open::Read);
    Reader reader(dir.path() / "package", policyFor(trust, artifact));
    authenticate(reader, artifact, trust);
    for (const auto &member : artifact.at("record").at("members")) {
      auto ordinal = member.at("ordinal").get<size_t>();
      auto file = dir.open(memberName(ordinal), Open::Read);
      std::vector<unsigned char> buffer(256 * 1024);
      reader.verifyTo(ordinal, [&](Bytes data) {
        size_t filled = 0;
        while (filled < data.size()) {
          auto n = read(
              file, std::span(buffer).subspan(filled, data.size() - filled));
          integrity(n != 0);
          filled += n;
        }
        integrity(std::ranges::equal(data, Bytes(buffer).first(filled)));
      });
      integrity(read(file, std::span(buffer).first(1)) == 0);
    }
  }
}
bool protectedObject(const Json &artifact, const std::set<std::string> &pins) {
  return pins.contains(artifact.at("manifestSha256").get<std::string>());
}
void eraseObject(const Directory &root, const Json &artifact) {
  const auto id = artifact.at("object").get<std::string>();
  integrity(digestName(id));
  auto name = "object-" + id;
  if (!root.exists(name))
    return;
  std::vector<std::string> files{"package", "complete"};
  {
    auto dir = root.child(name);
    auto raw = contents(dir, "complete", controlLimit);
    integrity(hash(raw) == id && decode(raw) == artifact.at("record"));
    for (const auto &entry : artifact.at("record").at("members"))
      files.push_back(memberName(entry.at("ordinal").get<size_t>()));
  }
  eraseStage(root, name, files);
}
void collect(const Directory &root, const Json &oldSlots, const Json &current,
             const Json &previous) {
  std::set<std::string> keep;
  for (const auto &slot : current)
    for (auto key : {"active", "prior"})
      if (slot.contains(key))
        keep.insert(slot.at(key).at("object").get<std::string>());
  for (const auto &slot : previous)
    keep.insert(slot.at("active").at("object").get<std::string>());
  for (const auto &slot : oldSlots)
    for (auto key : {"active", "prior"}) {
      if (!slot.contains(key))
        continue;
      auto &item = slot.at(key);
      if (!keep.contains(item.at("object").get<std::string>()))
        try {
          eraseObject(root, item);
        } catch (const Error &) {
        }
    }
}
void reconcile(const Directory &root, const Registry &current,
               const Registry &previous) {
  Json unreachable = Json::object();
  for (const auto &path : fs::directory_iterator(root.path())) {
    auto name = path.path().filename().string();
    if (name.starts_with("snapshot-") &&
        digestName(std::string_view(name).substr(9))) {
      const auto id = name.substr(9);
      if (id != current.id && id != previous.id) {
        snapshot(root, id);
        root.unlink(name);
      }
    } else if (name.starts_with("write-") && name.size() == 38 &&
               name.find_first_not_of("0123456789abcdef", 6) == name.npos) {
      {
        auto file = root.open(name, Open::Read);
      }
      root.unlink(name);
    } else if (name.starts_with("object-") &&
               digestName(std::string_view(name).substr(7))) {
      try {
        auto object = root.child(name);
        auto raw = contents(object, "complete", controlLimit);
        integrity(hash(raw) == name.substr(7));
        unreachable[name] = {
            {"active", {{"object", name.substr(7)}, {"record", decode(raw)}}}};
      } catch (const Error &) {
        // Preserve objects whose ownership or completion cannot be established.
      }
    } else if (name.starts_with("txn-") && name.size() == 36 &&
               name.find_first_not_of("0123456789abcdef", 4) == name.npos) {
      std::vector<std::string> owned;
      {
        auto stage = root.child(name);
        for (const auto &entry : fs::directory_iterator(stage.path())) {
          auto item = entry.path().filename().string();
          if (item == "package" || item == "complete" ||
              (item.starts_with("member-") && item.size() > 7 &&
               item.find_first_not_of("0123456789", 7) == item.npos)) {
            auto ordinary = stage.open(item, Open::Read);
            owned.push_back(item);
          }
        }
      }
      eraseStage(root, name, owned);
    }
  }
  collect(root, unreachable, current.slots, previous.slots);
}
Json artifactFor(const Json &plan, const Json &pkg, const Json &manifest,
                 const Json &chosen, Reader &reader, Stage &stage,
                 std::stop_token stop, const CatalogArtifact *target) {
  auto dir = stage.root.child(stage.name);
  auto ids = ordinals(manifest, chosen, reader.members().size(), !reader.inspection().signer.empty());
  auto members = Json::array();
  for (auto ordinal : ids) {
    poll(stop);
    auto name = memberName(ordinal);
    stage.files.push_back(name);
    auto file = dir.open(name, Open::Create);
    picosha2::hash256_one_by_one sha;
    reader.verifyTo(
        ordinal,
        [&](Bytes data) {
          sha.process(data.begin(), data.end());
          write(file, data);
        },
        stop);
    flush(file);
    const auto &member = reader.members()[ordinal];
    members.push_back({{"ordinal", ordinal},
                       {"path", member.path},
                       {"sha256", hex(finish(sha))},
                       {"bytes", member.plain}});
  }
  auto item = pkg;
  item["signer"] = reader.inspection().signer;
  item["record"] = {{"manifestSha256", pkg.at("manifestSha256")},
                    {"contributions", chosen},
                    {"members", members},
                    {"signer", item["signer"]},
                    {"origin", pkg.at("origin")},
                    {"scope", plan.value("target", std::string{})}};
  if (std::ranges::any_of(manifest.at("contributions"), [](const auto &c) { return c.at("type") != "widget"; })) {
    auto rows = adapterMatrix(manifest, chosen, reader, stop);
    for (auto &row : rows) {
      row.erase("descriptorVersion");
      row.erase("requiredFeatures");
      row.erase("offered");
      row.erase("roles");
      if (row.at("type") == "widget")
        row.erase("adapterId");
    }
    item["record"]["adapters"] = std::move(rows);
  }
  if (target) {
    item["record"]["channel"] = pkg.at("channel");
    item["record"]["catalogTransport"] = {
        {"sha256", target->sha256},
        {"length", target->length},
        {"authorizedMaximum", target->authorizedMaximum}};
  } else if (pkg.at("origin") != "local") {
    // Reusing an installed object must also preserve its verified transport.
    item["record"]["channel"] = pkg.at("channel");
    item["record"]["catalogTransport"] =
        plan.at("installedCatalogTransport")
            .at(pkg.at("manifestSha256").get<std::string>());
  }
  auto marker = canonical(item.at("record"));
  quota("installation marker", marker.size(), controlLimit);
  item["object"] = hash(marker);
  stage.files.push_back("complete");
  writeFile(dir, "complete", marker);
  dir.sync();
  return item;
}

bool widgetRecipeSupported(const Json &c, const Json &d) {
  const bool native = c.at("activation").at("mode") == "sdk-module";
  if (c.at("type") != "widget" ||
      d.at("renderer").at("kind") != (native ? "sdk" : "builtin") ||
      d.at("renderer").at("id") !=
          (native ? "isep.reverse_slider" : "imgui.slider_float"))
    return false;
  if (d.at("properties").size() != 1)
    return false;
  const auto &p = d.at("properties")[0];
  if (p.at("id") != "value" || p.at("type") != "number" ||
      !p.contains("minimum") || !p.contains("maximum"))
    return false;
  return !native || (d.at("propertySchemaVersion") == 1 &&
         p.at("minimum").get<float>() < p.at("maximum").get<float>() &&
         std::abs(p.at("minimum").get<float>()) <= std::numeric_limits<float>::max() / 2 &&
         std::abs(p.at("maximum").get<float>()) <= std::numeric_limits<float>::max() / 2);
}
std::optional<Widget> decodeWidget(const Json &artifact, const Json &c, const Json &d) {
  if (!findAdapter(c, d))
    return {};
  const bool native = c.at("activation").at("mode") == "sdk-module";
  const auto &p = d.at("properties")[0];
  auto ref = Json{{"publisherId", artifact.at("publisherId")},
                  {"id", artifact.at("id")},
                  {"version", artifact.at("version")},
                  {"manifestSha256", artifact.at("manifestSha256")},
                  {"contributionId", c.at("id")},
                  {"contributionVersion", c.at("version")},
                  {"descriptorVersion", c.at("descriptorVersion")},
                  {"propertySchemaVersion", d.at("propertySchemaVersion")}};
  if (native)
    ref["renderer"] = "isep.reverse_slider";
  bool cpp = std::ranges::any_of(d.at("export"), [native](const auto &entry) {
    return entry.at("target") == "cpp" &&
           entry.at("recipe") ==
               (native ? "isep.reverse_slider" : "imgui.slider_float") &&
           entry.at("variantIds").empty();
  });
  return Widget{ref,
                d.at("label").get<std::string>(),
                p.at("default").get<float>(),
                p.at("minimum").get<float>(),
                p.at("maximum").get<float>(),
                cpp,
                true,
                native};
}
void checkActiveObjects(const Directory &root, const Registry &selected) {
  for (const auto &slot : selected.slots) {
    const auto &a = slot.at("active");
    auto object = a.at("object").get<std::string>();
    auto dir = root.child("object-" + object);
    auto marker = contents(dir, "complete", controlLimit);
    integrity(hash(marker) == object && decode(marker) == a.at("record"));
    auto archive = dir.open("package", Open::Read);
  }
}
} // namespace

Store::Store(fs::path directory)
    : directory_(fs::absolute(std::move(directory))) {
  init(directory_);
}
Selection Store::inspect() const {
  Directory root(directory_);
  auto lock = lease(root, false);
  try {
    auto current = pointer(root, "current");
    checkActiveObjects(root, current);
    if (root.exists("reload-attempt")) {
      try {
        auto guard = lease(root, true, "reload-lease");
        if (root.exists("reload-attempt"))
          return {current.id, Json::object(), true, current.id};
      } catch (const Error &e) {
        if (e.code != Code::InUse)
          throw;
      }
    }
    return {current.id, current.slots, false, {}};
  } catch (const std::exception &) {
    Selection safe;
    safe.safeMode = true;
    try {
      safe.recovery = pointer(root, "previous").id;
    } catch (const std::exception &) {
    }
    return safe;
  }
}
InstallationPlan Store::plan(const Json &request, const fs::path &sourceRoot,
                             const Trust &trust, std::stop_token stop) const {
  auto current = inspect();
  check(!current.safeMode, Code::StoreConflict, "ISEP profile is in safe mode");
  auto checked = request;
  checked["revokedKeys"] = trust.revokedKeys;
  checked["identityState"] = trust.identityState;
  auto installed = sources(directory_, current);
  checked["installedCatalogTransport"] = Json::object();
  std::set<std::string> developmentManifests;
  for (const auto &entry : trust.catalogTargets)
    if (entry.artifact.authorizedMaximum == development.file)
      developmentManifests.insert(entry.artifact.manifestSha256);
  for (const auto &row : checked.at("packages")) {
    if (!row.contains("installedObject"))
      continue;
    bool matchesInstalled = false;
    for (const auto &slot : current.packages)
      for (const auto &entry : slot)
        if (entry.at("object") == row.at("installedObject") &&
            entry.at("manifestSha256") == row.at("manifestSha256") &&
            entry.at("origin") == row.at("origin") &&
            entry.at("channel") == row.at("channel")) {
          if (entry.at("origin") != "local")
            checked["installedCatalogTransport"]
                   [row.at("manifestSha256").get<std::string>()] =
                       entry.at("record").at("catalogTransport");
          if (entry.at("record")
                  .value("catalogTransport", Json::object())
                  .value("authorizedMaximum", general.file) == development.file)
            developmentManifests.insert(
                row.at("manifestSha256").get<std::string>());
          matchesInstalled = true;
        }
    check(matchesInstalled, Code::StoreConflict,
          "Installed package source binding changed");
  }
  checked["developmentManifests"] = developmentManifests;
  auto result = resolve(checked, sourceRoot, stop, nullptr, false, &installed);
  Json review = Json::object();
  const auto knownRevocations = readCatalogRevocations(Directory(directory_));
  for (const auto &package : result.at("packages")) {
    checkCatalogRevocation(knownRevocations, package);
    auto it =
        std::ranges::find_if(checked.at("packages"), [&](const auto &row) {
          return row.at("manifestSha256") == package.at("manifestSha256") &&
                 row.at("origin") == package.at("origin") &&
                 row.at("channel") == package.at("channel");
        });
    integrity(it != checked.at("packages").end());
    auto target = catalogExpectation(trust, *it);
    auto sourcePolicy = package;
    if (it->contains("installedObject") && it->at("origin") != "local")
      sourcePolicy["record"]["catalogTransport"] =
          checked.at("installedCatalogTransport")
              .at(it->at("manifestSha256").get<std::string>());
    auto reader = openCandidate(candidatePath(sourceRoot, *it, installed),
                                sourcePolicy, trust, stop, target);
    auto manifest = authenticate(reader, package, trust);
    auto chosen = selected(manifest, result, package);
    auto requireGrants = [&](const Json &permissions) {
      for (const auto &permission : permissions) {
        const auto key = permission.at("id").get<std::string>() + "@" +
                         permission.at("scope").get<std::string>();
        if (!trust.permissions.contains(key))
          throw Error(Code::PermissionDenied, "Selected permission lacks host authorization: " + key);
      }
    };
    requireGrants(result.at("contributions").at(identity(package) + "#").at("permissions"));
    for (const auto &contribution : chosen)
      requireGrants(contribution.at("permissions"));

    if (hasModule(manifest)) {
      inspectSelection(reader, manifest, chosen, checked.at("os"),
                       checked.at("arch"), stop);
    }
    auto ids = ordinals(manifest, chosen, reader.members().size(), !reader.inspection().signer.empty());
    auto &details = review[identity(package)] =
        reviewInformation(reader, manifest, stop);
    details["category"] = manifest.at("type");
    details["adapters"] = adapterMatrix(manifest, chosen, reader, stop);
    if (target)
      details["catalogTransport"] = {
          {"sha256", target->sha256},
          {"length", target->length},
          {"authorizedMaximum", target->authorizedMaximum}};
    auto id = identity(package);
    if (current.packages.contains(id)) {
      const auto &slot = current.packages.at(id);
      review[id]["activeVersion"] = slot.at("active").at("version");
      if (slot.contains("prior")) {
        review[id]["priorVersion"] = slot.at("prior").at("version");
        review[id]["priorPin"] = slot.at("prior").at("manifestSha256");
      }
    }
    U64 size = 0;
    for (auto ordinal : ids)
      size += reader.members()[ordinal].plain;
    review[identity(package)]["selectedBytes"] = size;
  }
  for (const auto &[id, slot] : current.packages.items())
    if (!review.contains(id))
      throw Error(Code::DependencyConflict,
                  "The installation plan must include active package " + id);
  auto approval = hash(canonical({{"expected", current.generation},
                                  {"selection", result},
                                  {"review", review},
                                  {"request", checked}}));
  return {fs::canonical(sourceRoot), std::move(checked), std::move(result),
          std::move(review),         current.generation, approval};
}
void Store::commit(const InstallationPlan &planned,
                   std::string_view confirmation, const Trust &trust,
                   const std::set<std::string> &pins, std::stop_token stop,
                   const Checkpoint &fault) {
  check(confirmation == planned.confirmation, Code::PermissionDenied,
        "Installation plan requires confirmation");
  auto currentPlan = plan(planned.request, planned.sourceRoot, trust, stop);
  matches({currentPlan.expected, 0, {}, {}}, planned.expected);
  check(currentPlan.confirmation == confirmation, Code::StoreConflict,
        "Installation plan changed");
  Directory root(directory_);
  auto preparing = lease(root, true, "preparation-lease");
  Sources installed;
  {
    auto locked = lease(root, !staged_);
    auto base = pointer(root, "current");
    matches(base, planned.expected);
    // The preparation lock excludes other writers. During reload the
    // profile lease protects the current and preceding selection.
    reconcile(root, base, previousSelection(root, base));
    installed = sources(directory_, {base.id, base.slots, false, {}});
  }
  U64 bytes = currentPlan.selection.at("transportBytes").get<U64>();
  for (const auto &package : currentPlan.review)
    bytes += package.at("selectedBytes").get<U64>();
  check(bytes + std::max<U64>(512 * MiB, bytes / 10) <=
            fs::space(root.path()).available,
        Code::InsufficientSpace,
        "ISEP preparation needs additional free space");
  std::vector<std::pair<std::unique_ptr<Stage>, Json>> prepared;
  for (const auto &pkg : currentPlan.selection.at("packages")) {
    auto input = std::ranges::find_if(
        currentPlan.request.at("packages"), [&](const auto &row) {
          return row.at("manifestSha256") == pkg.at("manifestSha256") &&
                 row.at("origin") == pkg.at("origin") &&
                 row.at("channel") == pkg.at("channel");
        });
    integrity(input != currentPlan.request.at("packages").end());
    auto stage = std::make_unique<Stage>(root);
    Json item;
    {
      auto dir = root.child(stage->name);
      stage->files.push_back("package");
      copyPackage(candidatePath(currentPlan.sourceRoot, *input, installed), dir,
                  pkg.at("bytes").get<U64>(), stop);
      auto stable = dir.open("package", Open::Read);
      auto target = catalogExpectation(trust, *input);
      auto sourcePolicy = pkg;
      if (input->contains("installedObject") && input->at("origin") != "local")
        sourcePolicy["record"]["catalogTransport"] =
            currentPlan.request.at("installedCatalogTransport")
                .at(input->at("manifestSha256").get<std::string>());
      auto reader = openCandidate(dir.path() / "package", sourcePolicy, trust,
                                  stop, target);
      auto manifest = authenticate(reader, pkg, trust);
      integrity(reader.inspection().signer ==
                currentPlan.review.at(identity(pkg))
                    .at("signedBy")
                    .get<std::string>());
      item = artifactFor(currentPlan.request, pkg, manifest,
                         selected(manifest, currentPlan.selection, pkg), reader,
                         *stage, stop, target);
    }
    prepared.emplace_back(std::move(stage), std::move(item));
  }
  if (fault)
    fault(Progress::Prepared);
  auto lock = lease(root, !staged_);
  auto restrictions = lease(root, false, "catalog-revocation-lease");
  poll(stop);
  auto base = pointer(root, "current");
  matches(base, planned.expected);
  auto formerly = previousSelection(root, base);
  auto slots = base.slots;
  const auto durableRevocations = readCatalogRevocations(root);
  for (auto &[stage, item] : prepared) {
    checkCatalogRevocation(durableRevocations, item);
    auto id = identity(item);
    auto &slot = slots[id];
    if (slot.contains("active") &&
        slot.at("active").at("object") == item.at("object"))
      continue;
    if (slot.contains("active")) {
      const auto &active = slot.at("active");
      check(active.at("version") != item.at("version") ||
                active.at("manifestSha256") == item.at("manifestSha256"),
            Code::StoreConflict,
            "Another digest is installed for the same version");
      check(active.at("signer") == "" || item.at("signer") != "",
            Code::UntrustedPublisher,
            "Unsigned content cannot replace an authenticated package");
      if (slot.contains("prior") &&
          slot.at("prior").at("object") != item.at("object"))
        check(!protectedObject(slot.at("prior"), pins), Code::InUse,
              "An older version is pinned by a project");
      slot["prior"] = active;
    }
    slot["active"] = item;
  }
  for (auto &[stage, item] : prepared) {
    auto object = "object-" + item.at("object").get<std::string>();
    if (root.exists(object)) {
      objectRecord(root, item, trust);
      continue;
    }
    root.rename(stage->name, root, object, false);
    stage->promoted = true;
  }
  if (staged_) {
    *staged_ = std::move(slots);
    return;
  }
  if (slots == base.slots)
    return;
  auto next = publish(root, base, std::move(slots), fault);
  collect(root, base.slots, next.slots, base.slots);
  collect(root, formerly.slots, next.slots, base.slots);
}

void Store::remove(std::string_view package, std::string_view generation,
                   const std::set<std::string> &pins) {
  Directory root(directory_);
  auto lock = lease(root, true);
  auto base = pointer(root, "current");
  matches(base, generation);
  auto slots = base.slots;
  check(slots.contains(package), Code::StoreConflict,
        "Package is not installed");
  const auto &removed = slots.at(package);
  for (const auto &artifact : removed)
    check(!protectedObject(artifact, pins), Code::InUse,
          "Package is pinned by a project");
  for (const auto &[other, slot] : slots.items())
    if (other != package) {
      const auto &a = slot.at("active");
      auto dir = root.child("object-" + a.at("object").get<std::string>());
      auto stable = dir.open("package", Open::Read);
      Reader reader(dir.path() / "package");
      integrity(hash(reader.inspection().manifest) ==
                a.at("manifestSha256").get<std::string>());
      auto manifest = decode(reader.inspection().manifest);
      auto dependencies = [&](const Json &deps) {
        for (const auto &dep : deps.at("packages"))
          check(identity(dep) != package, Code::DependencyConflict,
                "An installed package depends on the removal target");
      };
      dependencies(manifest.at("dependencies"));
      for (const auto &c : manifest.at("contributions"))
        if (a.at("record")
                .at("contributions")
                .contains(c.at("id").get<std::string>()))
          dependencies(c.at("dependencies"));
    }
  slots.erase(std::string(package));
  auto formerly = previousSelection(root, base);
  auto next = publish(root, base, std::move(slots), {});
  collect(root, formerly.slots, next.slots, base.slots);
}
void Store::rollback(std::string_view generation, const Trust &trust,
                     const std::set<std::string> &pins) {
  Directory root(directory_);
  auto lock = lease(root, true);
  auto restrictions = lease(root, false, "catalog-revocation-lease");
  auto base = pointer(root, "current");
  matches(base, generation);
  auto previous = previousSelection(root, base);
  check(!previous.id.empty(), Code::StoreConflict,
        "There is no previous selection");
  auto slots = previous.slots;
  for (auto &[id, slot] : slots.items()) {
    slot.erase("prior");
    if (base.slots.contains(id) &&
        base.slots.at(id).at("active") != slot.at("active"))
      slot["prior"] = base.slots.at(id).at("active");
  }
  std::set<std::string> retained;
  for (const auto &slot : slots)
    for (const auto &item : slot)
      retained.insert(item.at("manifestSha256").get<std::string>());
  for (const auto &slot : base.slots)
    for (const auto &item : slot)
      check(!protectedObject(item, pins) ||
                retained.contains(item.at("manifestSha256").get<std::string>()),
            Code::InUse, "Rollback would displace a pinned version");
  verifySlots(root, slots, trust);
  auto next = publish(root, base, std::move(slots), {});
  collect(root, previous.slots, next.slots, base.slots);
}
void Store::recover(std::string_view id, const Trust &trust) {
  Directory root(directory_);
  auto lock = lease(root, true);
  auto restrictions = lease(root, false, "catalog-revocation-lease");
  if (root.exists("reload-attempt")) {
    auto guard = lease(root, true, "reload-lease");
    auto current = pointer(root, "current");
    matches(current, id);
    auto attempt = decode(contents(root, "reload-attempt", controlLimit));
    auto &ref = attempt.at("previous");
    auto key = ref.at("publisherId").get<std::string>() + "/" +
               ref.at("id").get<std::string>();
    auto &slot = current.slots.at(key);
    bool swapped = current.id != attempt.at("base").get<std::string>();
    if (swapped) {
      integrity(current.predecessor == attempt.at("base").get<std::string>() &&
                slot.at("active").at("manifestSha256") == attempt.at("digest"));
      slot["active"] = Json(slot.at("prior"));
      slot.erase("prior");
    }
    integrity(slot.at("active").at("manifestSha256") ==
              ref.at("manifestSha256"));
    verifySlots(root, current.slots, trust);
    auto raw = canonical(ref);
    auto marker = "native-open-" + hash(raw);
    if (root.exists(marker))
      integrity(contents(root, marker, controlLimit) == raw);
    if (swapped)
      publish(root, current, current.slots, {});
    root.unlink(marker);
    root.unlink("reload-attempt");
    root.sync();
    return;
  }
  bool damaged = false;
  try {
    checkActiveObjects(root, pointer(root, "current"));
  } catch (const std::exception &) {
    damaged = true;
  }
  check(damaged, Code::StoreConflict, "No damaged current control to recover");
  auto previous = pointer(root, "previous");
  matches(previous, id);
  check(!previous.id.empty(), Code::StoreConflict,
        "No recoverable previous selection");
  auto available = previous.slots;
  for (auto &slot : available) {
    if (slot.contains("prior") &&
        !root.exists("object-" +
                     slot.at("prior").at("object").get<std::string>()))
      slot.erase("prior");
  }
  verifySlots(root, available, trust);
  publish(root, previous, std::move(available), {}, false);
}
std::vector<Widget> Store::widgets(const Trust &trust) const {
  Directory root(directory_);
  auto lock = lease(root, false);
  auto selection = pointer(root, "current");
  if (staged_)
    selection.slots = *staged_;
  std::map<std::string, Json> active;
  try {
    for (const auto &[id, slot] : selection.slots.items())
      active.emplace(id, objectRecord(root, slot.at("active"), trust));
  } catch (const Error &err) {
    if (err.code == Code::UntrustedPublisher || err.code == Code::Revoked)
      return {};
    throw;
  }
  if (staged_) {
    auto base = pointer(root, "current");
    for (auto &[key, manifest] : active) {
      auto checkEdges = [&](const Json &scope) {
        for (auto &dep : scope.at("dependencies").at("packages")) {
          auto provider = identity(dep);
          if (selection.slots.contains(provider))
            check(base.slots.contains(provider) &&
                      selection.slots.at(provider) == base.slots.at(provider),
                  Code::InUse,
                  "Changing a shared dependency requires a coordinated "
                  "activation");
        }
      };
      checkEdges(manifest);
      for (auto &c : manifest.at("contributions"))
        checkEdges(c);
    }
  }
  auto ready = [&](const Json &scope) {
    for (const auto &permission : scope.at("permissions")) {
      auto key = permission.at("id").get<std::string>() + "@" +
                 permission.at("scope").get<std::string>();
      if (permission.at("required") == true && !trust.permissions.contains(key))
        return false;
    }
    const auto &deps = scope.at("dependencies");
    for (const auto &dep : deps.at("external")) {
      auto id = dep.at("id").get<std::string>();
      if (!trust.externals.contains(id) ||
          trust.externals.at(id) != dep.at("requirement"))
        return false;
    }
    for (const auto &dep : deps.at("packages")) {
      if (dep.at("optional") == true)
        continue;
      auto id = identity(dep);
      auto found = active.find(id);
      if (found == active.end() ||
          !matchesVersion(found->second.at("version").get<std::string>(),
                          dep.at("versionRange").dump()))
        return false;
      if (dep.contains("contributionId")) {
        const auto &used = selection.slots.at(id).at("active").at("record").at(
            "contributions");
        const auto cid = dep.at("contributionId").get<std::string>();
        if (!used.contains(cid) ||
            (dep.contains("contributionRange") &&
             !matchesVersion(used.at(cid).at("version").get<std::string>(),
                             dep.at("contributionRange").dump())))
          return false;
      }
    }
    return true;
  };
  auto compatible = [&](const Json &requirement, const char *featureList) {
    if (!trust.studio.empty() &&
        !matchesVersion(trust.studio, requirement.at("studio").dump()))
      return false;
    for (const auto &feature : requirement.at(featureList))
      if (!trust.features.contains(feature.get<std::string>()))
        return false;
    return true;
  };
  std::vector<Widget> output;
  for (const auto &slot : selection.slots)
    for (auto version : {"active", "prior"}) {
      if (!slot.contains(version))
        continue;
      const auto &artifact = slot.at(version);
      Json manifest;
      try {
        manifest = objectRecord(root, artifact, trust);
      } catch (const Error &err) {
        if (err.code == Code::UntrustedPublisher || err.code == Code::Revoked)
          continue;
        throw;
      }
      auto dir =
          root.child("object-" + artifact.at("object").get<std::string>());
      auto stable = dir.open("package", Open::Read);
      Reader reader(dir.path() / "package", policyFor(trust, artifact));
      authenticate(reader, artifact, trust);
      if (!ready(manifest) ||
          !compatible(manifest.at("compatibility"), "requiredFeatures"))
        continue;
      for (const auto &contribution : manifest.at("contributions")) {
        if (contribution.at("type") != "widget" ||
            !artifact.at("record")
                 .at("contributions")
                 .contains(contribution.at("id").get<std::string>()))
          continue;
        const auto &req = contribution.at("requirements");
        auto platform = [](const Json &values, const std::string &name) {
          return name.empty() ||
                 std::ranges::any_of(values, [&](const auto &v) {
                   return v == "any" || v == name;
                 });
        };
        if (!ready(contribution) || !compatible(req, "features") ||
            !platform(req.at("platforms"), trust.os) ||
            !platform(req.at("architectures"), trust.architecture))
          continue;
        const auto route = contribution.at("descriptor").get<std::string>();
        auto index = std::ranges::lower_bound(reader.members(), route, {},
                                              &Member::path);
        integrity(index != reader.members().end() && index->path == route);
        const auto ordinal =
            static_cast<size_t>(index - reader.members().begin());
        auto raw = reader.read(ordinal);
        auto extracted = contents(dir, memberName(ordinal), 4 * MiB);
        integrity(std::ranges::equal(Bytes(raw), bytes(extracted)));
        if (auto widget =
                decodeWidget(artifact, contribution, decode(extracted))) {
          widget->preferred = std::string_view(version) == "active";
          if (widget->native &&
              contribution.at("activation").at("reload") == "generation")
            widget->reloadSchema =
                contribution.at("activation").at("stateSchema").get<uint32_t>();
          output.push_back(*widget);
        }
      }
    }
  return output;
}
std::optional<Widget> Store::widget(const Json &reference,
                                    const Trust &trust) const {
  auto active = widgets(trust);
  auto found = std::ranges::find_if(
      active, [&](const auto &item) { return item.reference == reference; });
  if (found == active.end())
    return {};
  return *found;
}
std::shared_ptr<NativeSession>
Store::prepareNative(const Json &ref, const Trust &trust,
                     std::string_view generation) const {
  return prepareModule(ref,trust,generation,false);
}
std::shared_ptr<NativeSession>
Store::prepareModule(const Json &ref,const Trust &trust,std::string_view generation,bool action) const {
  Directory root(directory_);
  auto lock = lease(root, false);
  auto selection = pointer(root, "current");
  if (staged_)
    selection.slots = *staged_;
  else
    check(!root.exists("reload-attempt"), Code::InUse,
          "Pending module transition");
  matches(selection, generation);
  check(!trust.studio.empty() && !trust.os.empty() &&
            !trust.architecture.empty(),
        Code::UnsupportedVariant, "Missing host identity");
  for (const auto &p : action ? std::set<std::string>{"native.execute@profile"} : widgetPermissions())
    check(trust.permissions.contains(p), Code::PermissionDenied,
          "Native authorization required");
#if defined(_WIN32) && (defined(__x86_64__) || defined(_M_X64))
  check(trust.os == "windows" && trust.architecture == "x86-64",
        Code::UnsupportedVariant, "Expected Windows x86-64 host");
#elif defined(__linux__) && defined(__x86_64__)
  check(trust.os == "linux" && trust.architecture == "x86-64",
        Code::UnsupportedVariant, "Expected Linux x86-64 host");
#else
  throw Error(Code::UnsupportedVariant,
              "Native widgets unavailable on this host");
#endif
  const auto slot = selection.slots.find(identity(ref));
  check(slot != selection.slots.end(), Code::UntrustedPublisher,
        "Inactive or untrusted native reference");
  const auto &artifact = slot->at("active");
  checkCatalogRevocation(readCatalogRevocations(root), artifact);
  auto w = action ? std::optional<Widget>(Widget{ref,"",0,0,1,false,true,true,0}) : widget(ref,trust);
  check(w && w->preferred && w->native, Code::UntrustedPublisher,
        "Inactive or untrusted native reference");
  auto m = objectRecord(root, artifact, trust);
  integrity(artifact.at("manifestSha256") == ref.at("manifestSha256"));
  auto dir = root.child("object-" + artifact.at("object").get<std::string>());
  Reader reader(dir.path() / "package", policyFor(trust, artifact));
  authenticate(reader, artifact, trust);
  auto &chosen = artifact.at("record").at("contributions");
  inspectSelection(reader, m, chosen, trust.os, trust.architecture, {});
  for (auto &c : m.at("contributions"))
    if (c.at("id") == ref.at("contributionId") && c.at("type") == (action ? "extension" : "widget")) {
      auto v = moduleVariant(m, c, chosen, trust.os, trust.architecture);
      auto ms = reader.members();
      auto it = std::ranges::lower_bound(ms, v.at("entry").get<std::string>(),
                                         {}, &Member::path);
      auto ordinal = it - ms.begin();
      auto name = memberName(ordinal);
      auto path = dir.path() / name;
#ifdef _WIN32
      Handle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                              nullptr, OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
      ordinary(file, false);
      check(GetDriveTypeW(path.root_path().c_str()) == DRIVE_FIXED &&
                fs::canonical(path) == path,
            Code::UnsafePath,
            "Native storage requires a local nonredirected volume");
      privateNativeObject(root.handle());
      privateNativeObject(dir.handle());
      privateNativeObject(file.fd);
      if (root.exists("local-consent"))
        privateNativeObject(root.open("local-consent", Open::Read).fd);
#else
      auto file = dir.open(name, Open::Read);
#endif
      std::array<unsigned char, 32768> buf;
      reader.verifyTo(ordinal, [&](Bytes part) {
        while (!part.empty()) {
          auto n = StoreIo::read(
              file, std::span(buf).first(std::min(buf.size(), part.size())));
          integrity(n &&
                    std::equal(buf.begin(), buf.begin() + n, part.begin()));
          part = part.subspan(n);
        }
      });
      integrity(!StoreIo::read(file, buf));
      auto state = std::make_unique<NativeState>(
          std::move(root), std::move(dir), std::move(lock), std::move(file),
          path, *w);
      state->origin = artifact.at("origin").get<std::string>();
      state->action = action;
      auto marker = "native-open-" + hash(canonical(ref));
      check(!state->root.exists(marker), Code::InUse,
            "Module in use or quarantined after an interrupted session");
      writeFile(state->root, marker, canonical(ref));
      state->marker = marker;
      state->root.sync();
      return std::shared_ptr<NativeSession>(
          new NativeSession(std::move(state)));
    }
  throw Error(Code::UnsupportedVariant, "No matching module");
}
struct ContributionLease::State {
  Directory root, object;
  Handle profile, reload, archive;
  Json artifact, manifest, row, selected;
  std::vector<Json> dependencies;
  Reader reader;

  State(Directory r, Directory o, Handle p, Handle transition, Json item,
        const Trust &trust, std::stop_token stop)
      : root(std::move(r)), object(std::move(o)), profile(std::move(p)),
        reload(std::move(transition)), archive(object.open("package", Open::Read)),
        artifact(std::move(item)), reader(object.path() / "package", policyFor(trust, artifact), stop) {
    const auto marker = contents(object, "complete", controlLimit);
    integrity(hash(marker) == artifact.at("object").get<std::string>() &&
              decode(marker) == artifact.at("record"));
    manifest = authenticate(reader, artifact, trust);
  }
};
ContributionLease::ContributionLease(std::shared_ptr<State> state)
    : state_(std::move(state)) {}
const Json &ContributionLease::selection() const { return state_->selected; }
const Json &ContributionLease::adapter() const { return state_->row; }
void ContributionLease::verifyAuthorized() const {
  const auto known = readCatalogRevocations(state_->root);
  checkCatalogRevocation(known, state_->artifact);
  for (const auto &provider : state_->dependencies) checkCatalogRevocation(known,provider);
}
Json ContributionLease::licenseDocuments() const {
  verifyAuthorized();
  return reviewInformation(state_->reader, state_->manifest, {}).at("documentsHex");
}
void ContributionLease::verifyResource(
    std::string_view role, const std::function<void(Bytes)> &sink,
    std::stop_token stop) const {
  verifyAuthorized();
  auto &state = *state_;
  const auto resources = state.row.value("resources", Json::object());
  check(resources.contains(role), Code::UnsupportedVariant, "No selected adapter resource for role");
  state.reader.verifyTo(memberOrdinal(state.reader, resources.at(role).get<std::string>()), sink, stop);
}

std::string ContributionLease::readResource(std::string_view role,size_t maximumBytes,
                                            std::stop_token stop) const {
  std::string result;
  verifyResource(role,[&](Bytes chunk) {
    check(chunk.size() <= maximumBytes - result.size(),Code::LimitExceeded,
          "ISEP resource exceeds its consumer budget");
    result.append(reinterpret_cast<const char *>(chunk.data()),chunk.size());
  },stop);
  return result;
}

ContributionLease Store::acquireContribution(const ContributionUse &use,
                                             const Trust &trust,
                                             std::stop_token stop) const {
  check(!use.generation.empty() && !trust.studio.empty() && !trust.os.empty() &&
            !trust.architecture.empty(),
        Code::UnsupportedVariant, "Missing exact generation or host identity");
  check(use.role == "design" || use.role == "export" || use.role == "build",
        Code::UnsupportedVariant, "Unknown contribution use");
  Directory root(directory_);
  auto lock = lease(root, false);
  auto reload = lease(root, false, "reload-lease");
  check(!root.exists("reload-attempt"), Code::InUse, "Pending module transition or recovery");
  const auto current = pointer(root, "current");
  matches(current, use.generation);
  const auto slot = current.slots.find(use.package);
  check(slot != current.slots.end(), Code::UnsupportedVariant, "Package is not installed");
  const auto &item = slot->at("active");
  const auto &selected = item.at("record").at("contributions");
  check(selected.contains(use.contribution) &&
            selected.at(use.contribution).at("variants").contains(use.role),
        Code::UnsupportedVariant, "Contribution was not selected for this role");
  const auto objectId = item.at("object").get<std::string>();
  integrity(digestName(objectId));
  auto dir = root.child("object-" + objectId);
  auto state = std::make_shared<ContributionLease::State>(
      std::move(root), std::move(dir), std::move(lock), std::move(reload), item, trust, stop);
  checkCatalogRevocation(readCatalogRevocations(state->root), item);
  const auto &manifest = state->manifest;
  const auto &components = manifest.at("contributions");
  const auto c = std::ranges::find_if(components, [&](const auto &entry) {
    return entry.at("id") == use.contribution;
  });
  integrity(c != components.end());
  const auto &requirements = c->at("requirements");
  auto compatible = [&](const Json &req, const char *features) {
    check(matchesVersion(trust.studio, req.at("studio").dump()),
          Code::UnsupportedVariant, "Studio version excluded");
    for (const auto &feature : req.at(features))
      check(trust.features.contains(feature.get<std::string>()),
            Code::UnsupportedVariant, "Required host feature unavailable");
  };
  compatible(manifest.at("compatibility"), "requiredFeatures");
  compatible(requirements, "features");
  const auto &detail = selected.at(use.contribution);
  const auto &variants = detail.at("variants").at(use.role);
  const auto os = use.role == "export" ? use.targetOs : std::string_view(trust.os);
  const auto arch = use.role == "export" ? use.targetArch : std::string_view(trust.architecture);
  auto admits = [](const Json &list, std::string_view value) {
    return !value.empty() && (std::ranges::find(list, Json(value)) != list.end() ||
                              std::ranges::find(list, "any") != list.end());
  };
  check(admits(requirements.at("platforms"), os) &&
            admits(requirements.at("architectures"), arch),
        Code::UnsupportedVariant, "Contribution does not support this OS or architecture");
  for (const auto &id : variants) {
    const auto &entries = manifest.at("variants");
    const auto v = std::ranges::find_if(entries, [&](const auto &entry) { return entry.at("id") == id; });
    integrity(v != entries.end());
    const bool target = v->at("scope") == "export";
    const auto variantOs = target ? use.targetOs : std::string_view(trust.os);
    const auto variantArch = target ? use.targetArch : std::string_view(trust.architecture);
    check(!variantOs.empty() && !variantArch.empty() &&
              (v->at("os") == variantOs || v->at("os") == "any") &&
              (v->at("arch") == variantArch || v->at("arch") == "any") &&
              (!v->contains("target") || v->at("target") == use.target),
          Code::UnsupportedVariant, "Selected variant does not match execution or export destination");
  }
  auto permissions = [&](const Json &declared, const Json &grants) {
    for (const auto &p : declared)
      if (p.at("required") == true)
        check(std::ranges::find(grants, p) != grants.end() &&
                  trust.permissions.contains(p.at("id").get<std::string>() + "@" +
                                             p.at("scope").get<std::string>()),
              Code::PermissionDenied, "Required adapter permission unavailable");
  };
  const auto &packagePermissions = manifest.at("permissions");
  permissions(packagePermissions, packagePermissions);
  permissions(c->at("permissions"), detail.at("permissions"));
  Json chosen{{use.contribution, detail}};
  chosen.at(use.contribution)["variants"] = {{use.role, variants}};
  for (const auto &row : adapterMatrix(manifest, chosen, state->reader, stop))
    if (row.at("id") == use.contribution) {
      check(row.at("status") != "no-adapter", Code::UnsupportedVariant,
            "No consumer registered for category, adapter and descriptor version");
      const auto &roles = row.at("roles");
      check(std::ranges::find(roles, Json(use.role)) != roles.end(), Code::UnsupportedVariant,
            "Consumer does not provide the selected role");
      state->row = row;
      break;
    }
  integrity(!state->row.is_null());
  if (state->row.at("status") == "build-input" || state->row.at("status") == "command-tool" ||
      state->row.at("status") == "native-action" || state->row.at("status") == "generator") {
    std::map<std::string,Json> manifests{{std::string(use.package),manifest}};
    std::set<std::pair<std::string,std::string>> visited;
    auto walk = [&](auto &self,const std::string &key,const Json &scope,size_t depth) -> void {
      check(depth <= 32, Code::LimitExceeded, "ISEP dependency depth exceeded");
      const auto id = scope.contains("descriptor") ? scope.at("id").get<std::string>() : std::string{};
      if (!visited.emplace(key,id).second) return;
      for (const auto &dep : scope.at("dependencies").at("packages")) {
        if (dep.at("optional") == true) continue;
        const auto role = dep.at("role").get<std::string>();
        const bool exportRole = role == "export";
        const Json actual{{"os",exportRole ? use.targetOs : std::string_view(trust.os)},
                          {"arch",exportRole ? use.targetArch : std::string_view(trust.architecture)},
                          {"target",use.target},{"scope",exportRole ? "export" : role == "build" ? "execution" : "host"}};
        const auto selector = dep.value("selector",Json::object());
        if (!std::ranges::all_of(selector.items(),[&](const auto &field) {
              return actual.at(field.key()) == field.value();
            })) continue;
        const auto provider = identity(dep);
        const auto found = current.slots.find(provider);
        check(found != current.slots.end(),Code::DependencyConflict,"Required ISEP build dependency missing");
        const auto &p = found->at("active");
        check(matchesVersion(p.at("version").get<std::string>(),dep.at("versionRange").dump()),
              Code::DependencyConflict,"Required ISEP build dependency version changed");
        auto hit = manifests.find(provider);
        if (hit == manifests.end()) {
          hit = manifests.emplace(provider,objectRecord(state->root,p,trust)).first;
          state->dependencies.push_back({{"origin",p.at("origin")},{"publisherId",p.at("publisherId")},
                                         {"id",p.at("id")},{"version",p.at("version")},{"channel",p.at("channel")},
                                         {"manifestSha256",p.at("manifestSha256")}});
        }
        const auto &providerManifest = hit->second;
        self(self,provider,providerManifest,depth+1);
        const auto &providerSelection = p.at("record").at("contributions");
        const auto requested = dep.value("contributionId",std::string{});
        bool foundContribution = requested.empty();
        for (const auto &part : providerManifest.at("contributions")) {
          const auto partId = part.at("id").get<std::string>();
          if (requested.empty() ? part.at("optional") == true : partId != requested) continue;
          check(providerSelection.contains(partId) &&
                    providerSelection.at(partId).at("variants").contains(role) &&
                    (!dep.contains("contributionRange") ||
                     matchesVersion(part.at("version").get<std::string>(),dep.at("contributionRange").dump())),
                Code::DependencyConflict,"Required ISEP build contribution changed");
          foundContribution = true;
          self(self,provider,part,depth+1);
        }
        check(foundContribution,Code::DependencyConflict,"Required ISEP build contribution missing");
      }
    };
    const auto &selectedPart = *c;
    walk(walk,std::string(use.package),manifest,0);
    walk(walk,std::string(use.package),selectedPart,0);
  }
  state->selected = {{"generation", current.id}, {"object", objectId},
                     {"publisherId", item.at("publisherId")}, {"id", item.at("id")},
                     {"version", item.at("version")}, {"manifestSha256", item.at("manifestSha256")},
                     {"origin", item.at("origin")}, {"channel", item.at("channel")},
                     {"contributionId", use.contribution}, {"contributionVersion", c->at("version")},
                     {"descriptorVersion", c->at("descriptorVersion")},
                     {"role", use.role}, {"variants", variants}, {"dependencies",state->dependencies}};
  return ContributionLease(std::move(state));
}

std::string Store::invokeAction(const ContributionUse &use,const Trust &trust) const {
  check(use.role == "design",Code::UnsupportedVariant,"SDK actions have profile scope");
  const auto acquired = acquireContribution(use,trust);
  check(acquired.adapter().at("status") == "native-action",Code::UnsupportedVariant,"Expected a profile action");
  const auto &selected = acquired.selection();
  const Json ref{{"publisherId",selected.at("publisherId")},{"id",selected.at("id")},
                 {"version",selected.at("version")},{"manifestSha256",selected.at("manifestSha256")},
                 {"contributionId",selected.at("contributionId")},
                 {"descriptorVersion",selected.at("descriptorVersion")}};
  auto session = prepareModule(ref,trust,use.generation,true);
  session->activate();
  acquired.verifyAuthorized();
  auto message = session->invokeAction();
  acquired.verifyAuthorized();
  return message;
}

Json Store::preset(std::string_view package, std::string_view contribution,
                   std::string_view generation, const Trust &trust) const {
  const auto acquired = acquireContribution({generation, package, contribution, "design"}, trust);
  check(acquired.adapter().at("status") == "studio-preset",
        Code::UnsupportedVariant, "No available Studio preset");
  return acquired.adapter();
}
FontContent Store::projectFont(std::string_view package, std::string_view contribution,
                               std::string_view generation, const Trust &trust) const {
  const auto acquired = acquireContribution({generation, package, contribution, "design"}, trust);
  check(acquired.adapter().at("status") == "project-font",
        Code::UnsupportedVariant, "No available project font adapter");
  auto &reader = acquired.state_->reader;
  auto &manifest = acquired.state_->manifest;
  FontContent result;
  result.label = acquired.adapter().at("label");
  result.bytes = memberText(reader, acquired.adapter().at("resources").at("font"), 2 * MiB);
  std::set<std::string> included;
  auto appendNotices = [&](const Json &license) {
    for (const auto &category : {"texts", "notices"})
      for (const auto &path : license.at(category)) {
        if (!included.insert(path.get<std::string>()).second)
          continue;
        quota("project font notice", result.notice.size(), 64 * 1024);
        auto text = memberText(reader, path, 64 * 1024 - result.notice.size());
        result.notice += text + "\n";
      }
  };
  const auto isOfl = [](const Json &license) {
    return license.at("expression") == "OFL-1.1";
  };
  const auto ordinal = memberOrdinal(reader, acquired.adapter().at("resources").at("font").get<std::string>());
  const auto &groups = manifest.at("fileSets");
  const auto group = std::ranges::find_if(groups, [&](const auto &entry) {
    return std::ranges::any_of(entry.at("ranges"), [&](const auto &range) {
      const auto first = range.at(0).template get<size_t>();
      return ordinal >= first && ordinal - first < range.at(1).template get<size_t>();
    });
  });
  integrity(group != groups.end());
  bool hasSpecificLicense = false;
  bool specificOfl = true;
  appendNotices(manifest.at("license"));
  for (const auto &entry : manifest.at("thirdParty")) {
    const auto &sets = entry.at("fileSetIds");
    if (std::ranges::find(sets, group->at("id")) != sets.end()) {
      hasSpecificLicense = true;
      specificOfl &= isOfl(entry.at("license"));
    }
    appendNotices(entry.at("license"));
  }
  result.embeddingReviewAvailable = hasSpecificLicense ? specificOfl : isOfl(manifest.at("license"));
  quota("project font notice", result.notice.size(), 64 * 1024);
  return result;
}
void Store::publishReload(const std::string &expected, const Trust &trust,
                          const std::string &digest, const std::string &key,
                          std::stop_token stop) {
  // Both sessions own shared leases against profile mutations. Only one
  // coordinator can hold the cross-process reload lock. Readers see immutable
  // snapshots.
  Directory root(directory_);
  auto lock = lease(root, false);
  auto restrictions = lease(root, false, "catalog-revocation-lease");
  auto base = pointer(root, "current");
  matches(base, expected);
  check(staged_.has_value(), Code::StoreConflict, "Missing staged generation");
  poll(stop);
  verifySlots(root, *staged_, trust);
  poll(stop);
  auto record = decode(contents(root, "reload-attempt", controlLimit));
  integrity(record.at("base") == expected && record.at("digest") == digest);
  record["phase"] = "publishing";
  replace(root, "reload-attempt", canonical(record));
  root.sync();
  for (const auto &slot : *staged_) {
    const auto &active = slot.at("active");
    if (active.at("manifestSha256") != digest || active.at("origin") == "local")
      continue;
    auto choice =
        std::ranges::find_if(trust.catalogTargets, [&](const auto &candidate) {
          return candidate.artifact.manifestSha256 == digest &&
                 active.at("origin") == candidate.origin &&
                 active.at("channel") == candidate.channel;
        });
    check(choice != trust.catalogTargets.end(), Code::UntrustedPublisher,
          "Missing target at reload commit");
    approveCatalogArtifact(*choice);
  }
  approveLocalManifest(digest, key);
  try {
    publish(root, base, *staged_, [stop](Progress point) {
      if (point == Progress::BeforeSwap)
        poll(stop);
    });
  } catch (const Error &e) {
    if (e.code != Code::CommitUncertain ||
        pointer(root, "current").slots != *staged_)
      throw;
  }
  collect(root, base.slots, *staged_, base.slots);
}
Trust Store::localTrust() const {
  Directory root(directory_);
  auto lock = lease(root, false);
  Trust trust;
  if (root.exists("local-consent")) {
    auto data = decode(contents(root, "local-consent", controlLimit));
    trust.nativeKeys = data.value("nativeKeys", std::set<std::string>{});
    trust.localManifests = data.at("manifests").get<std::set<std::string>>();
    for (const auto &id : trust.localManifests)
      integrity(digestName(id));
  }
  trust.catalogRevocations = readCatalogRevocations(root);
  trust.approvedCatalogArtifacts =
      readCatalogDecisions(root, "catalog-approvals");
  return trust;
}
void Store::approveCatalogArtifact(const CatalogSelection &choice) {
  const auto &artifact = choice.artifact;
  integrity(
      validCatalogOrigin(choice.origin) && !artifact.publisherId.empty() &&
      artifact.publisherId.size() <= 96 && digestName(artifact.manifestSha256));
  Directory root(directory_);
  auto lock = lease(root, !staged_);
  auto approvals = lease(root, true, "catalog-approval-lease");
  auto approved = readCatalogDecisions(root, "catalog-approvals");
  const auto decision =
      std::tuple{choice.origin, artifact.publisherId, artifact.manifestSha256};
  check(!readCatalogRevocations(root).contains(decision), Code::Revoked,
        "Cannot approve a revoked catalog artifact");
  if (approved.insert(decision).second) {
    auto raw = canonical({{"schema", 1}, {"entries", approved}});
    quota("catalog approvals", raw.size(), controlLimit);
    replace(root, "catalog-approvals", raw);
    root.sync();
  }
}
void Store::rememberCatalogRevocations(
    std::string_view origin, std::string_view publisherId,
    const std::set<std::string> &manifestDigests) {
  integrity(validCatalogOrigin(origin) && !publisherId.empty() &&
            publisherId.size() <= 96);
  Directory root(directory_);
  auto preparation = lease(root, true, "preparation-lease");
  auto lock = lease(root, true, "catalog-revocation-lease");
  auto previous = readCatalogRevocations(root);
  auto known = previous;
  for (const auto &digest : manifestDigests) {
    integrity(digestName(digest));
    known.emplace(origin, publisherId, digest);
  }
  if (known != previous) {
    auto raw = canonical({{"schema", 1}, {"entries", known}});
    quota("catalog revocations", raw.size(), controlLimit);
    replace(root, "catalog-revocations", raw);
    root.sync();
  }
}
void Store::approveLocalManifest(std::string_view id,
                                 std::string_view nativeKey) {
  integrity(digestName(id));
  Directory root(directory_);
  auto lock = lease(root, !staged_);
  std::set<std::string> allowed;
  std::set<std::string> keys;
  if (root.exists("local-consent")) {
    auto previous = decode(contents(root, "local-consent", controlLimit));
    allowed = previous.at("manifests").get<std::set<std::string>>();
    keys = previous.value("nativeKeys", keys);
  }
  if (!nativeKey.empty()) {
    integrity(digestName(nativeKey));
    keys.emplace(nativeKey);
  }
  allowed.insert(std::string(id));
  auto data = canonical({{"manifests", allowed}, {"nativeKeys", keys}});
  quota("local approvals", data.size(), controlLimit);
  replace(root, "local-consent", data);
  root.sync();
}
InstallationPlan planLocalPackage(const Store &store, const fs::path &file,
                                 std::string_view studio, std::string_view os,
                                 std::string_view arch, std::stop_token stop,
                                 const CatalogSelection *catalog) {
  auto path = fs::absolute(file);
  auto dir = fs::canonical(path.parent_path());
  auto basename = path.filename().u8string();
  auto reader = catalog ? Reader(path, {}, stop, catalog->artifact)
                        : Reader(path, {}, stop);
  auto manifest = decode(reader.inspection().manifest);
  check(!manifest.at("contributions").empty(), Code::InvalidManifest, "Expected package contributions");
  const auto digest = hash(reader.inspection().manifest);
  const auto publisher = manifest.at("publisher").at("id");
  Json packages =
      Json::array({{{"file", std::string(basename.begin(), basename.end())},
                    {"manifestSha256", digest},
                    {"allowUnsigned", catalog == nullptr},
                    {"origin", catalog ? catalog->origin : "local"},
                    {"channel", catalog ? catalog->channel : "local"}}});
  Json roots = Json::array({{{"publisherId", publisher},
                             {"id", manifest.at("id")},
                             {"versionRange", manifest.at("version")},
                             {"role", "design"}}});
  auto addBuildRoots = [&](const Json &document, Reader &archive, const Json &base,
                           const Json *alreadySelected) {
    for (const auto &c : document.at("contributions")) {
      if (c.at("type") != "backend" && c.at("type") != "target" && c.at("type") != "sdk" &&
          c.at("type") != "tool" && c.at("type") != "toolchain" && c.at("type") != "language") continue;
      if (c.at("descriptorVersion") != 1) continue;
      const auto cid = c.at("id").get<std::string>();
      if (c.at("optional") == true && (!alreadySelected || !alreadySelected->contains(cid))) continue;
      const auto d = decode(memberText(archive,c.at("descriptor"),4 * MiB,stop));
      const auto *adapter = findAdapter(c,d);
      if (!adapter || !adapter->build) continue;
      auto entry = base;
      entry["contributionId"] = cid;
      entry["role"] = "build";
      roots.push_back(entry);
      if (adapter->exportCpp) {
        entry["role"] = "export";
        roots.push_back(entry);
      }
    }
  };
  const Json first = roots.front();
  addBuildRoots(manifest,reader,first,nullptr);
  auto trust = store.localTrust();
  trust.localManifests.insert(
      digest); // Review token; execution still requires user consent.
  if (catalog) {
    trust.catalogTargets.push_back(*catalog);
    trust.approvedCatalogArtifacts.emplace(
        catalog->origin, publisher.get<std::string>(), digest);
  }
  trust.permissions = widgetPermissions();
  trust.permissions.insert("tool.execute@profile");
  trust.permissions.insert("native.execute@profile");
  trust.permissions.insert("project.read@project");
  trust.features = {"studio.action.v1","studio.generator.v1"};
  if (hasModule(manifest))
    trust.nativeKeys.insert(reader.inspection().signer);
  auto current = store.inspect();
  // Installed packages participate in the same solve. Use their sealed
  // archives.
  std::set<std::string> channels{"local"};
  if (catalog)
    channels.insert(catalog->channel);
  for (const auto &slot : current.packages) {
    const auto &active = slot.at("active");
    if (active.at("publisherId") == publisher &&
        active.at("id") == manifest.at("id"))
      continue;
    packages.push_back({{"installedObject", active.at("object")},
                        {"manifestSha256", active.at("manifestSha256")},
                        {"allowUnsigned", active.at("signer") == ""},
                        {"installed", true},
                        {"origin", active.at("origin")},
                        {"channel", active.at("channel")}});
    channels.insert(active.at("channel").get<std::string>());
    auto req = Json{{"publisherId", active.at("publisherId")},
                    {"id", active.at("id")},
                    {"versionRange", active.at("version")},
                    {"role", "design"}};
    roots.push_back(req);
    const auto &contributions = active.at("record").at("contributions");
    // A Marketplace update must preserve already selected build and export roles.
    for (const auto &[cid, entry] : contributions.items())
      for (const auto &[purpose, variants] : entry.at("variants").items()) {
        if (purpose == "design") continue;
        auto retained = req;
        retained["role"] = purpose;
        retained["contributionId"] = cid;
        roots.push_back(retained);
      }
    for (const auto &[cid, data] :
         active.at("record").at("contributions").items()) {
      req["contributionId"] = cid;
      roots.push_back(req);
    }
  }
  auto request = Json{{"studio", studio},     {"os", os},
                      {"arch", arch},         {"channels", channels},
                      {"packages", packages}, {"roots", roots}};
  request["permissions"] = trust.permissions;
  if (std::ranges::any_of(request.at("roots"), [](const auto &entry) { return entry.at("role") != "design"; }))
    { request["target"] = desktopTarget; request["linkKind"] = "static"; }
  request["runtime"] = "freestanding";
  request["extensionAbi"] = actionAbi();
  request["features"] = trust.features;
  return store.plan(request, dir, trust, stop);
}
} // namespace ImGuiStudio::Isep

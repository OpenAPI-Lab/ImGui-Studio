#include "compiler.hpp"
#include <fstream>
#include <optional>
#include <tuple>

namespace ImGuiStudio::Isep {
namespace {
namespace fs = std::filesystem;
using Key = std::pair<std::string, std::string>;
using Node = std::pair<Key, std::string>;
constexpr size_t maxPackages = 128, maxEdges = 512, maxDepth = 32, maxCandidates = 64, maxEvaluations = 2048;
struct Candidate {
  Json manifest;
  std::string hash, version, origin, channel;
  bool installed;
  U64 bytes, plain, members;
  std::set<std::string> unavailable;
};
struct State {
  std::map<Key, const Candidate *> chosen;
  std::map<Node, std::set<Node>> edges;
  std::map<Node, Json> details;
};
struct Work {
  Json dependency;
  Node parent;
  size_t depth;
};

std::string str(const Json &j, const char *key) { return j.at(key).get<std::string>(); }
std::set<std::string> stringSet(const Json &j) { return j.get<std::set<std::string>>(); }
bool admits(const Json &list, const std::string &value) {
  return std::ranges::any_of(list, [&](const auto &x) { return x == value || x == "any"; });
}
Key key(const Json &obj) { return {str(obj, "publisherId"), str(obj, "id")}; }
std::string name(const Node &node) { return node.first.first + "/" + node.first.second + "#" + node.second; }
bool preRelease(std::string_view v) { return v.substr(0, v.find('+')).find('-') != v.npos; }
void demand(bool ok, Code code, const std::string &why) {
  if (!ok)
    throw Error(code, why);
}
struct Resolution {
  const Json &request;
  std::stop_token stop;
  std::map<Key, std::vector<Candidate>> catalog;
  std::map<Key, std::string> pins;
  size_t evaluations = 0;
  std::string studio, os, arch, target, targetOs, targetArch;
  std::set<std::string> channels, features, permissions, optional;
  Json external, sdkVersions;
  explicit Resolution(const Json &j, std::stop_token token)
      : request(j), stop(token), studio(str(j, "studio")), os(str(j, "os")), arch(str(j, "arch")),
        target(j.value("target", std::string{})), targetOs(j.value("targetOs", os)),
        targetArch(j.value("targetArch", arch)),
        channels(stringSet(j.value("channels", Json::array({"stable"})))),
        features(stringSet(j.value("features", Json::array()))),
        permissions(stringSet(j.value("permissions", Json::array()))),
        optional(stringSet(j.value("includeOptional", Json::array()))),
        external(j.value("external", Json::object())), sdkVersions(j.value("projectSdks", Json::object())) {}

  void load(const fs::path &root, const fs::path *draft, bool verifyCandidates,
            const std::map<std::string, fs::path> *installedSources) {
    for (const auto &item : request.value("pins", Json::array()))
      demand(pins.emplace(key(item), str(item, "manifestSha256")).second, Code::DependencyConflict,
             "Duplicate pin");
    const auto &inputs = request.at("packages");
    demand(inputs.is_array() && inputs.size() <= maxEvaluations, Code::ResolutionLimit, "Too many inputs");
    U64 readBytes = 0, metadataBytes = 0;
    auto dir = fs::canonical(root);
    for (const auto &item : inputs) {
      poll(stop);
      auto path = dir;
      if (item.contains("installedObject")) {
        auto object = str(item, "installedObject");
        demand(installedSources && installedSources->contains(object), Code::StoreConflict,
               "Installed candidate is unavailable in the reviewed generation");
        path = installedSources->at(object);
        demand(!fs::is_symlink(fs::symlink_status(path)) && fs::canonical(path) == path, Code::UnsafePath,
               "Redirected installed candidate");
      } else if (item.value("draft", false)) {
        demand(draft != nullptr, Code::InvalidManifest, "Draft only available during assembly");
        path = *draft;
      } else {
        auto relative = utf8Path(str(item, "file"));
        demand(!relative.has_root_path() && !relative.empty(), Code::UnsafePath,
               "Expected a relative candidate path");
        for (const auto &part : relative) {
          demand(part != ".." && part != ".", Code::UnsafePath, "Unsafe candidate path");
          path /= part;
          demand(fs::canonical(path) == path && !fs::is_symlink(fs::symlink_status(path)), Code::UnsafePath,
                 "Redirected candidate path");
        }
      }
      auto channel = str(item, "channel");
      if (!channels.contains(channel))
        continue;
      auto bytes = fs::file_size(path);
      quota("offline candidates", readBytes + std::min(bytes, development.file), 24 * 1024 * MiB);
      readBytes += std::min(bytes, development.file);
      // The caller provides the authenticated or explicitly approved manifest digest and origin.
      Policy policy;
      policy.revokedKeys = stringSet(request.value("revokedKeys", Json::array()));
      policy.allowDevelopment = request.value("developmentManifests", std::set<std::string>{})
                                    .contains(str(item, "manifestSha256"));
      policy.hostFeatures = features;
      policy.studioRange = [&](auto range) { return matchesVersion(studio, range); };
      Reader reader(path, policy, stop);
      const auto &inspection = reader.inspection();
      auto hash = hex(digest(Bytes(reinterpret_cast<const unsigned char *>(inspection.manifest.data()),
                                   inspection.manifest.size()),
                             stop));
      demand(hash == str(item, "manifestSha256"), Code::IntegrityFailure,
             "Candidate differs from authorized digest");
      demand(!inspection.signer.empty() || item.value("allowUnsigned", false), Code::UntrustedPublisher,
             "Candidate has no verified identity");
      U64 plain = 0;
      for (const auto &member : reader.members())
        plain += member.plain;
      if (verifyCandidates)
        reader.verifyAll(stop);
      auto manifest = Json::parse(inspection.manifest);
      Key identity{str(manifest.at("publisher"), "id"), str(manifest, "id")};
      if (request.contains("identityState") && request.at("identityState").contains(identity.first)) {
        const auto &state = request.at("identityState").at(identity.first);
        demand(!inspection.signer.empty(), Code::UntrustedPublisher,
               "Authenticated identity requires a signature");
        policy.lastSequence = state.at("sequence").get<size_t>();
        policy.lastProofHash = str(state, "proofHash");
        Reader continuity(path, policy, stop);
        demand(continuity.inspection().manifest == inspection.manifest, Code::IntegrityFailure,
               "Candidate changed during identity validation");
      }
      auto &choices = catalog[identity];
      auto version = str(manifest, "version");
      auto origin = str(item, "origin");
      for (const auto &[otherKey, otherChoices] : catalog)
        if (otherKey.second == identity.second)
          for (const auto &previous : otherChoices)
            if (previous.version == version)
              demand(otherKey == identity && previous.hash == hash && previous.origin == origin,
                     Code::DependencyConflict,
                     "Conflicting candidates for " + identity.second + " " + version);
      auto duplicate = std::ranges::find_if(choices, [&](const auto &c) { return c.hash == hash; });
      if (duplicate != choices.end()) {
        demand(duplicate->channel == channel && duplicate->installed == item.value("installed", false),
               Code::DependencyConflict, "Conflicting metadata for one local artifact");
      } else {
        demand(choices.size() < maxCandidates, Code::ResolutionLimit, "Candidate budget exceeded");
        metadataBytes += inspection.manifest.size();
        quota("resolver manifest bytes", metadataBytes, 8 * MiB);
        choices.push_back(
            {std::move(manifest),
             hash,
             version,
             origin,
             channel,
             item.value("installed", false),
             bytes,
             plain,
             reader.members().size(),
             {inspection.unavailableContributions.begin(), inspection.unavailableContributions.end()}});
      }
    }
    for (auto &[id, choices] : catalog)
      std::sort(choices.begin(), choices.end(), [](const auto &a, const auto &b) {
        if (a.installed != b.installed)
          return a.installed;
        int order = compareVersions(a.version, b.version);
        if (order)
          return order > 0;
        return std::tie(a.version, a.hash) < std::tie(b.version, b.hash);
      });
  }

  bool applicable(const Json &dep) const {
    if (!dep.contains("selector"))
      return true;
    const auto &selector = dep.at("selector");
    const auto exportRole = dep.at("role") == "export";
    const Json actual = {{"os", exportRole ? targetOs : os},
                         {"arch", exportRole ? targetArch : arch},
                         {"target", target},
                         {"scope", exportRole                  ? "export"
                                   : dep.at("role") == "build" ? "execution"
                                                               : "host"}};
    for (const auto &[field, value] : selector.items())
      if (actual.at(field) != value)
        return false;
    return true;
  }
  void deps(const Json &dependencies, const Node &parent, size_t depth, std::vector<Work> &pending) const {
    for (const auto &dep : dependencies.at("packages")) {
      auto id = key(dep);
      const auto selection = id.first + "/" + id.second + "#" + dep.value("contributionId", std::string{});
      if (applicable(dep) && (!dep.at("optional").get<bool>() || optional.contains(selection)))
        pending.push_back({dep, parent, depth});
    }
    for (const auto &dep : dependencies.at("external")) {
      if (!applicable(dep))
        continue;
      auto id = str(dep, "id");
      demand(external.contains(id) && external.at(id) == dep.at("requirement"), Code::MissingExternal,
             "Missing external requirement " + id + " " + dep.value("documentation", std::string{}));
    }
  }
  void compatible(const Json &req, const char *field) const {
    demand(matchesVersion(studio, req.at("studio").dump()), Code::UnsupportedVariant,
           "Studio version excluded");
    for (const auto &feature : stringSet(req.at(field)))
      demand(features.contains(feature), Code::UnsupportedVariant, "Missing host feature " + feature);
  }
  Json permissionList(const Json &list) const {
    Json result = Json::array();
    for (const auto &p : list) {
      const auto id = str(p, "id"), scope = str(p, "scope");
      static const std::set<std::string_view> known{"native.execute",    "tool.execute",
                                                    "host.widget.draw",  "host.widget.input",
                                                    "host.widget.state", "project.read"};
      auto granted = known.contains(id) && permissions.contains(id + "@" + scope);
      demand(granted || p.at("required") == false, Code::PermissionDenied,
             "Missing permission " + id + "@" + scope);
      if (granted)
        result.push_back(p);
    }
    return result;
  }
  Json variants(const Json &package, const Json &component, const std::string &purpose) const {
    std::map<std::pair<std::string, std::string>, std::string> selected;
    std::set<std::pair<std::string, std::string>> required;
    auto ref = stringSet(component.at("variantIds"));
    for (const auto &v : package.at("variants")) {
      if (!ref.contains(str(v, "id")))
        continue;
      auto scope = str(v, "scope");
      auto role = str(v, "role");
      if ((purpose == "export" && scope != "export") || (purpose == "build" && scope == "host") ||
          (purpose == "design" && scope != "host"))
        continue;
      auto group = std::make_pair(scope, role);
      required.insert(group);
      if ((v.at("os") != "any" && v.at("os") != (scope == "export" ? targetOs : os)) ||
          (v.at("arch") != "any" && v.at("arch") != (scope == "export" ? targetArch : arch)) ||
          (v.contains("target") && v.at("target") != target))
        continue;
      if (v.contains("abi") &&
          (!request.contains("extensionAbi") || !extensionAbiSupports(request.at("extensionAbi"),v.at("abi"))))
        continue;
      bool supported = true;
      for (auto field : {"minimumOs", "runtime", "toolchain", "sdk", "linkKind"})
        if (v.contains(field) && (!request.contains(field) || request.at(field) != v.at(field)))
          supported = false;
      if (!supported)
        continue;
      demand(selected.emplace(group, str(v, "id")).second, Code::UnsupportedVariant, "Ambiguous variant");
    }
    demand(selected.size() == required.size(), Code::UnsupportedVariant, "Required variant unavailable");
    Json result = Json::array();
    for (const auto &[group, id] : selected)
      result.push_back(id);
    return result;
  }
  void include(State &state, std::vector<Work> &pending, const Work &work, const Candidate &candidate) const {
    const auto &p = candidate.manifest;
    auto identity = key(work.dependency);
    auto cid = work.dependency.value("contributionId", std::string{});
    bool first = state.chosen.emplace(identity, &candidate).second;
    demand(state.chosen.size() <= maxPackages, Code::ResolutionLimit, "Too many selected packages");
    const Node package{identity, {}};
    if (first) {
      compatible(p.at("compatibility"), "requiredFeatures");
      state.details[package] = {{"permissions", permissionList(p.at("permissions"))}};
      deps(p.at("dependencies"), package, work.depth + 1, pending);
    }
    auto link = [&](const Node &parent, const Node &child) {
      state.edges[parent].insert(child);
      size_t count = 0;
      for (const auto &pair : state.edges)
        count += pair.second.size();
      demand(count <= maxEdges, Code::ResolutionLimit, "Too many dependency edges");
    };
    if (!work.parent.first.first.empty() && cid.empty())
      link(work.parent, package);
    bool found = cid.empty();
    for (const auto &c : p.at("contributions")) {
      const auto name = str(c, "id");
      if (cid.empty() ? c.at("optional") == true : name != cid)
        continue;
      found = true;
      demand(!candidate.unavailable.contains(name), Code::UnsupportedVariant,
             "Contribution unavailable " + name);
      if (work.dependency.contains("contributionRange"))
        demand(matchesVersion(str(c, "version"), work.dependency.at("contributionRange").dump()),
               Code::DependencyConflict, "Contribution version unavailable for " + name);
      Node node{identity, name};
      link(node, package);
      if (!work.parent.first.first.empty())
        link(work.parent, node);
      const auto &req = c.at("requirements");
      compatible(req, "features");
      const auto purpose = work.dependency.value("role", std::string("design"));
      demand(onePurpose(purpose), Code::InvalidManifest, "Unknown dependency role");
      demand(c.at("descriptorVersion") == 1 &&
                 admits(req.at("platforms"), purpose == "export" ? targetOs : os) &&
                 admits(req.at("architectures"), purpose == "export" ? targetArch : arch),
             Code::UnsupportedVariant, "Contribution unavailable " + name);
      if (req.contains("extensionAbi"))
        demand(request.contains("extensionAbi") && extensionAbiSupports(request.at("extensionAbi"),req.at("extensionAbi")),
               Code::UnsupportedVariant, "Extension ABI unavailable for " + name);
      for (const auto &sdk : req.value("projectSdks", Json::array())) {
        auto id = str(sdk, "id");
        demand(sdkVersions.contains(id) &&
                   matchesVersion(sdkVersions.at(id).get<std::string>(), sdk.at("versionRange").dump()),
               Code::UnsupportedVariant, "Project SDK unavailable " + id);
      }
      auto [detail, inserted] =
          state.details.try_emplace(node, Json{{"version", c.at("version")},
                                               {"variants", Json::object()},
                                               {"permissions", permissionList(c.at("permissions"))}});
      detail->second["variants"][purpose] = variants(p, c, purpose);
      if (inserted)
        deps(c.at("dependencies"), node, work.depth + 1, pending);
    }
    demand(found, Code::DependencyConflict, "Missing contribution " + cid);
  }
  static bool onePurpose(std::string_view role) {
    return role == "design" || role == "build" || role == "export";
  }
  Json topology(const State &state) const {
    Json out = Json::array();
    std::set<Node> done, active;
    std::vector<std::string> path;
    auto visit = [&](auto &&self, const Node &node) -> void {
      if (done.contains(node))
        return;
      if (!active.insert(node).second) {
        std::string trace;
        for (const auto &step : path)
          trace += step + " -> ";
        throw Error(Code::DependencyConflict, "Required cycle " + trace + name(node));
      }
      path.push_back(name(node));
      demand(path.size() <= maxDepth, Code::ResolutionLimit, "Dependency depth exceeded");
      if (state.edges.contains(node))
        for (const auto &child : state.edges.at(node))
          self(self, child);
      active.erase(node);
      path.pop_back();
      done.insert(node);
      out.push_back(name(node));
    };
    for (const auto &pair : state.details)
      visit(visit, pair.first);
    return out;
  }
  State search(State state, std::vector<Work> pending) {
    poll(stop);
    while (!pending.empty()) {
      auto work = std::move(pending.back());
      pending.pop_back();
      demand(work.depth <= maxDepth && pending.size() <= maxEdges, Code::ResolutionLimit,
             "Resolution queue limit");
      auto identity = key(work.dependency);
      auto found = catalog.find(identity);
      demand(found != catalog.end(), Code::DependencyConflict, "Offline input missing " + identity.second);
      std::optional<Error> failure;
      auto eligible = [&](const Candidate &c) {
        if (pins.contains(identity) && pins.at(identity) != c.hash)
          return false;
        auto r = work.dependency.at("versionRange");
        return (!preRelease(c.version) || (r.is_string() && r == c.version) || pins.contains(identity) ||
                c.channel != "stable") &&
               matchesVersion(c.version, r.dump());
      };
      if (state.chosen.contains(identity)) {
        auto &chosen = *state.chosen.at(identity);
        demand(eligible(chosen), Code::DependencyConflict, "Conflicting range for " + identity.second);
        include(state, pending, work, chosen);
        continue;
      }
      for (const auto &c : found->second) {
        demand(++evaluations <= maxEvaluations, Code::ResolutionLimit,
               "Candidate evaluation budget exceeded");
        if (!eligible(c))
          continue;
        auto branch = state;
        auto queue = pending;
        try {
          include(branch, queue, work, c);
          return search(std::move(branch), std::move(queue));
        } catch (const Error &err) {
          if (err.code != Code::DependencyConflict && err.code != Code::PermissionDenied &&
              err.code != Code::UnsupportedVariant && err.code != Code::MissingExternal)
            throw;
          failure = err;
        }
      }
      if (failure)
        throw *failure;
      throw Error(Code::DependencyConflict, "No authorized candidate in range for " + identity.second);
    }
    topology(state);
    return state;
  }
};
} // namespace

Json resolve(const Json &request, const std::filesystem::path &root, std::stop_token stop,
             const std::filesystem::path *draft, bool verifyCandidates,
             const std::map<std::string, fs::path> *installedSources) {
  Resolution resolution(request, stop);
  resolution.load(root, draft, verifyCandidates, installedSources);
  std::vector<Work> pending;
  for (const auto &req : request.at("roots"))
    pending.push_back({req, {}, 1});
  demand(!pending.empty(), Code::InvalidManifest, "No root requirements");
  auto state = resolution.search({}, std::move(pending));
  Json packages = Json::array(), contributions = Json::object();
  U64 transport = 0, plain = 0, members = 0;
  for (const auto &[id, candidate] : state.chosen) {
    transport += candidate->bytes;
    plain += candidate->plain;
    members += candidate->members;
    packages.push_back({{"publisherId", id.first},
                        {"id", id.second},
                        {"version", candidate->version},
                        {"manifestSha256", candidate->hash},
                        {"origin", candidate->origin},
                        {"channel", candidate->channel},
                        {"bytes", candidate->bytes}});
  }
  quota("transport", transport, 24 * 1024 * MiB);
  quota("output bytes", plain, 64 * 1024 * MiB);
  quota("members", members, 196608);
  for (const auto &[node, detail] : state.details)
    contributions[name(node)] = detail;
  return {{"packages", packages},
          {"contributions", contributions},
          {"topology", resolution.topology(state)},
          {"projectSdks", resolution.sdkVersions},
          {"toolchain", request.value("toolchain", Json::object())},
          {"recipe", request.value("recipe", Json::object())},
          {"transportBytes", transport},
          {"plainBytes", plain}};
}
} // namespace ImGuiStudio::Isep

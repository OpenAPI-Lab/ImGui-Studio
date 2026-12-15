#include "detail.hpp"
#include <algorithm>
#include <cmath>
#include <double-conversion/double-conversion.h>
#include <map>
#include <nlohmann/json.hpp>

namespace ImGuiStudio::Isep {
namespace {
using Json = nlohmann::json;
static_assert(NLOHMANN_JSON_VERSION_MAJOR == 3 && NLOHMANN_JSON_VERSION_MINOR == 11 &&
              NLOHMANN_JSON_VERSION_PATCH == 3);
using Words = std::initializer_list<const char *>;
void valid(bool ok) { check(ok, Code::InvalidManifest, "Invalid ISEP manifest or descriptor"); }
void object(const Json &value, Words required, Words optional = {}) {
  valid(value.is_object());
  for (auto name : required)
    valid(value.contains(name));
  for (const auto &[key, item] : value.items())
    valid(std::find(required.begin(), required.end(), key) != required.end() ||
          std::find(optional.begin(), optional.end(), key) != optional.end());
}
const std::string &str(const Json &value) {
  valid(value.is_string() && !value.get_ref<const std::string &>().empty());
  return value.get_ref<const std::string &>();
}
const Json &list(const Json &a) {
  valid(a.is_array());
  return a;
}
std::set<std::string> strings(const Json &a) {
  std::set<std::string> result;
  for (auto &v : list(a))
    valid(result.insert(str(v)).second);
  return result;
}
bool oneOf(std::string_view value, Words options) {
  return std::find(options.begin(), options.end(), value) != options.end();
}
// On valid UTF-8, supplementary characters sort between D7FF and E000 in UTF-16.
bool lessKey(std::string_view a, std::string_view b) {
  auto rank = [](unsigned char c) { return c == 0xee || c == 0xef ? c + 16 : int(c); };
  return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(),
                                      [&](unsigned char x, unsigned char y) { return rank(x) < rank(y); });
}
void canonical(const Json &j, std::string &out) {
  valid(!j.is_null());
  if (j.is_number_float()) {
    double n = j.get<double>();
    valid(std::isfinite(n) && std::abs(n) <= 9007199254740991.);
    char buf[64];
    double_conversion::StringBuilder builder(buf, sizeof(buf));
    valid(double_conversion::DoubleToStringConverter::EcmaScriptConverter().ToShortest(n, &builder));
    out += builder.Finalize();
  } else if (j.is_object()) {
    std::vector<const std::string *> keys;
    for (auto &[key, v] : j.items())
      keys.push_back(&key);
    std::sort(keys.begin(), keys.end(), [](auto a, auto b) { return lessKey(*a, *b); });
    out += '{';
    for (auto key : keys) {
      if (out.back() != '{')
        out += ',';
      out += Json(*key).dump();
      out += ':';
      canonical(j.at(*key), out);
    }
    out += '}';
  } else if (j.is_array()) {
    out += '[';
    for (auto &item : j) {
      if (out.back() != '[')
        out += ',';
      canonical(item, out);
    }
    out += ']';
  } else {
    if (j.is_number())
      valid(std::abs(j.get<double>()) <= 9007199254740991.);
    out += j.dump();
  }
}
std::string jcs(const Json &j) {
  std::string out;
  canonical(j, out);
  return out;
}
Json parse(std::string_view bytes, std::stop_token stop, bool requireCanonical = true) {
  std::array<std::set<std::string>, 34> keys;
  size_t events = 0;
  auto root = Json::parse(
      bytes,
      [&](int depth, Json::parse_event_t event, Json &v) {
        poll(stop);
        limit(depth <= 32 && ++events <= 250000);
        if (event == Json::parse_event_t::object_start)
          keys[depth + 1].clear();
        if (event == Json::parse_event_t::key)
          valid(keys[depth].insert(v.get<std::string>()).second);
        return true;
      },
      false);
  valid(!root.is_discarded());
  auto encoded = jcs(root);
  valid(!requireCanonical || encoded == bytes);
  return root;
}
Bytes bytes(std::string_view s) { return {reinterpret_cast<const unsigned char *>(s.data()), s.size()}; }
std::string fingerprint(std::string_view s) { return hex(digest(bytes(s))); }
std::string unhex(const std::string &s, size_t size) {
  valid(s.size() == 2 * size && s.find_first_not_of("0123456789abcdef") == s.npos);
  std::string result(size, 0);
  valid(sodium_hex2bin(reinterpret_cast<unsigned char *>(result.data()), size, s.data(), s.size(), nullptr,
                       nullptr, nullptr) == 0);
  return result;
}
using View = std::string_view;
constexpr View digits = "0123456789";
constexpr View lower = "abcdefghijklmnopqrstuvwxyz0123456789";
std::vector<View> split(View text) {
  std::vector<View> out;
  while (true) {
    auto end = text.find('.');
    valid(end != 0 && !text.empty());
    out.push_back(text.substr(0, end));
    if (end == text.npos)
      return out;
    text.remove_prefix(end + 1);
  }
}
bool numeric(View part) { return part.find_first_not_of(digits) == part.npos; }
void token(View id) {
  valid(!id.empty() && id.size() <= 80 && lower.find(id.front()) != lower.npos &&
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") == id.npos);
}
void packageId(View id) {
  valid(id.size() <= 200 && id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") == id.npos);
  auto parts = split(id);
  valid(parts.size() >= 3);
  for (auto part : parts)
    valid(part.size() <= 63 && part.front() != '-' && part.back() != '-');
}
// Compare numeric components as decimal strings so long identifiers never wrap.
std::vector<View> version(const Json &value) {
  View text = str(value);
  valid(text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.+-") ==
        text.npos);
  auto build = text.find('+');
  if (build != text.npos) {
    auto metadata = text.substr(build + 1);
    valid(metadata.find('+') == metadata.npos);
    split(metadata);
    text = text.substr(0, build);
  }
  auto dash = text.find('-');
  auto parts = split(text.substr(0, dash));
  valid(parts.size() == 3);
  for (auto part : parts)
    valid(numeric(part));
  if (dash != text.npos)
    for (auto part : split(text.substr(dash + 1)))
      parts.push_back(part);
  for (auto part : parts)
    valid(!numeric(part) || part.size() == 1 || part.front() != '0');
  return parts;
}
void range(const Json &value) {
  if (value.is_string()) {
    version(value);
    return;
  }
  object(value, {}, {"min", "minInclusive", "max", "maxInclusive"});
  valid(value.contains("min") || value.contains("max"));
  for (std::string key : {"min", "max"}) {
    valid(value.contains(key) == value.contains(key + "Inclusive"));
    if (value.contains(key)) {
      valid(value.at(key + "Inclusive").is_boolean());
      version(value.at(key));
    }
  }
  if (value.size() != 4)
    return;
  auto a = version(value.at("min")), b = version(value.at("max"));
  for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
    if (a[i] == b[i])
      continue;
    if (numeric(a[i]) != numeric(b[i]))
      valid(numeric(a[i]));
    else if (numeric(a[i]) && a[i].size() != b[i].size())
      valid(a[i].size() < b[i].size());
    else
      valid(a[i] < b[i]);
    return;
  }
  if (a.size() == b.size())
    valid(value.at("minInclusive") == true && value.at("maxInclusive") == true);
  else
    valid(b.size() == 3 || (a.size() > 3 && a.size() < b.size()));
}
void developer(View id) {
  valid(id.starts_with("dev-"));
  unhex(std::string(id.substr(4)), 32);
}
void selector(const Json &dep) {
  valid(oneOf(str(dep.at("role")), {"design", "build", "export"}));
  if (!dep.contains("selector"))
    return;
  auto &s = dep.at("selector");
  object(s, {}, {"os", "arch", "target", "scope"});
  for (auto &field : s)
    str(field);
}
void identity(const Json &pub, const std::string &id, const Inspection &info, const Policy &policy) {
  object(pub, {"id", "name"}, {"signingKey", "proofs"});
  str(pub.at("name"));
  const auto &dev = str(pub.at("id"));
  valid(dev.starts_with("dev-"));
  unhex(dev.substr(4), 32);
  if (info.signer.empty()) {
    valid(!pub.contains("signingKey") && !pub.contains("proofs"));
    return;
  }
  auto requireSignature = [](bool ok) { check(ok, Code::IntegrityFailure, "Invalid publisher proof"); };
  valid(pub.contains("signingKey"));
  requireSignature(str(pub.at("signingKey")) == info.signer);
  auto root = dev.substr(4);
  std::set<std::string> delegates, revoked = policy.revokedKeys;
  std::string previous(64, '0');
  size_t seq = 0;
  if (pub.contains("proofs")) {
    limit(list(pub.at("proofs")).size() <= 64);
    for (auto &record : pub.at("proofs")) {
      object(record, {"body", "signatures"});
      auto &body = record.at("body");
      object(body, {"developerId", "sequence", "previousHash", "action", "publicKey", "packageIds"});
      valid(body.at("sequence").is_number_unsigned() && body.at("developerId") == dev &&
            body.at("sequence") == ++seq && body.at("previousHash") == previous);
      auto target = fingerprint(unhex(str(body.at("publicKey")), 32));
      auto scope = strings(body.at("packageIds"));
      for (auto &package : scope)
        packageId(package);
      valid(std::is_sorted(body.at("packageIds").begin(), body.at("packageIds").end()));
      auto action = str(body.at("action"));
      valid(oneOf(action, {"delegate", "revoke", "rotate-root"}));
      std::set<std::string> needed{root};
      if (action == "rotate-root") {
        valid(scope.empty() && root != target);
        needed.insert(target);
      }
      std::string message = "ImGuiStudio/ISEP/identity/v1";
      message.push_back(0);
      message += jcs(body);
      std::string last;
      for (auto &sig : list(record.at("signatures"))) {
        object(sig, {"key", "signature"});
        auto key = unhex(str(sig.at("key")), 32);
        valid(last < str(sig.at("key")));
        last = str(sig.at("key"));
        auto signature = unhex(str(sig.at("signature")), 64);
        requireSignature(needed.erase(fingerprint(key)) &&
                         crypto_sign_verify_detached(bytes(signature).data(), bytes(message).data(),
                                                     message.size(), bytes(key).data()) == 0);
      }
      requireSignature(needed.empty());
      if (action != "revoke")
        check(!revoked.contains(target), Code::Revoked, "Revoked key");
      if (action == "rotate-root") {
        revoked.insert(root);
        root = target;
        delegates.clear();
      } else if (action == "revoke") {
        revoked.insert(target);
        delegates.erase(target);
      } else if (scope.empty() || scope.contains(id))
        delegates.insert(target);
      previous = fingerprint(jcs(record));
      if (seq == policy.lastSequence)
        requireSignature(previous == policy.lastProofHash);
    }
  }
  requireSignature(seq >= policy.lastSequence);
  check(!revoked.contains(info.signer) && !revoked.contains(root), Code::Revoked, "Revoked key");
  requireSignature(root == info.signer || delegates.contains(info.signer));
}
void dependencies(const Json &deps) {
  object(deps, {"packages", "external"});
  for (auto &dep : list(deps.at("packages"))) {
    object(dep, {"publisherId", "id", "versionRange", "role", "optional"},
           {"contributionId", "contributionRange", "selector"});
    packageId(str(dep.at("id")));
    developer(str(dep.at("publisherId")));
    range(dep.at("versionRange"));
    if (dep.contains("contributionId"))
      token(str(dep.at("contributionId")));
    if (dep.contains("contributionRange")) {
      valid(dep.contains("contributionId"));
      range(dep.at("contributionRange"));
    }
    valid(dep.at("optional").is_boolean());
    selector(dep);
  }
  for (auto &dep : list(deps.at("external"))) {
    object(dep, {"id", "requirement", "role", "supply"}, {"selector", "documentation"});
    selector(dep);
    str(dep.at("id"));
    str(dep.at("requirement"));
    valid(oneOf(str(dep.at("supply")), {"system", "local-tool", "user-managed"}));
  }
}
bool permissions(const Json &a) {
  bool supported = true;
  std::set<std::pair<std::string, std::string>> seen;
  for (auto &p : list(a)) {
    object(p, {"id", "purpose", "scope", "required"});
    str(p.at("id"));
    str(p.at("purpose"));
    valid(p.at("required").is_boolean() &&
          oneOf(str(p.at("scope")), {"instance", "project", "profile", "build"}));
    valid(seen.emplace(str(p.at("id")), str(p.at("scope"))).second);
    if (p.at("required") == true &&
        !oneOf(str(p.at("id")), {"native.execute", "tool.execute", "host.widget.draw", "host.widget.input",
                                 "host.widget.state", "project.read"}))
      supported = false;
  }
  return supported;
}
void extras(const Json &owner, const Policy &p, const std::set<std::string> &required, View publisher,
            View scope = {}) {
  if (!owner.contains("extensions"))
    return;
  auto &map = owner.at("extensions");
  valid(map.is_object());
  for (auto &[key, value] : map.items()) {
    valid(key.find('.') != key.npos && !key.starts_with('.') && !key.ends_with('.'));
    valid(key.find("..") == key.npos);
    if (!publisher.empty() && p.criticalExtension && p.criticalExtension(publisher, scope, key))
      valid(required.contains(key));
  }
}
void profileFor(Limits &profile, std::string_view type) {
  if (oneOf(type, {"sdk", "target", "tool", "toolchain"}))
    profile = development;
  else if (!oneOf(type, {"font", "theme", "icon"}) && profile.file < general.file)
    profile = general;
}
} // namespace

std::string canonicalAuthoring(std::string_view raw, std::stop_token stop) {
  return jcs(parse(raw, stop, false));
}
int compareVersions(std::string_view lhs, std::string_view rhs) {
  Json left = lhs, right = rhs;
  auto a = version(left), b = version(right);
  for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
    if (a[i] == b[i])
      continue;
    if (numeric(a[i]) != numeric(b[i]))
      return numeric(a[i]) ? -1 : 1;
    if (numeric(a[i]) && a[i].size() != b[i].size())
      return a[i].size() < b[i].size() ? -1 : 1;
    return a[i] < b[i] ? -1 : 1;
  }
  if (a.size() == b.size())
    return 0;
  if (a.size() == 3)
    return 1;
  if (b.size() == 3)
    return -1;
  return a.size() < b.size() ? -1 : 1;
}
bool matchesVersion(std::string_view candidate, std::string_view canonicalRange) {
  auto requirement = Json::parse(canonicalRange);
  range(requirement);
  compareVersions(candidate, candidate);
  if (requirement.is_string())
    return requirement == candidate;
  if (requirement.contains("min")) {
    int cmp = compareVersions(candidate, str(requirement.at("min")));
    if (cmp < 0 || (!cmp && requirement.at("minInclusive") == false))
      return false;
  }
  if (requirement.contains("max")) {
    int cmp = compareVersions(candidate, str(requirement.at("max")));
    if (cmp > 0 || (!cmp && requirement.at("maxInclusive") == false))
      return false;
  }
  return true;
}
void descriptor(std::string_view raw, bool widget, std::stop_token stop) {
  auto d = parse(raw, stop);
  if (!widget) {
    object(d, {"label", "adapterId", "resources", "options"}, {"export"});
    str(d.at("label"));
    str(d.at("adapterId"));
    valid(d.at("resources").is_object() && d.at("options").is_object());
    return;
  }
  object(d, {"label", "propertySchemaVersion", "properties", "renderer", "export"});
  str(d.at("label"));
  valid(d.at("propertySchemaVersion").is_number_unsigned() && d.at("propertySchemaVersion") > 0);
  auto &renderer = d.at("renderer");
  object(renderer, {"kind", "id"});
  valid(oneOf(str(renderer.at("kind")), {"builtin", "sdk"}));
  str(renderer.at("id"));
  std::set<std::string> ids;
  for (auto &p : list(d.at("properties"))) {
    object(p, {"id", "type", "label", "default"}, {"minimum", "maximum", "choices"});
    valid(ids.insert(str(p.at("id"))).second);
    str(p.at("label"));
    auto &type = str(p.at("type"));
    auto &v = p.at("default");
    if (type == "integer" || type == "number") {
      valid(type == "integer" ? v.is_number_integer() : v.is_number());
      if (p.contains("minimum"))
        valid(p.at("minimum").is_number() && p.at("minimum") <= v);
      if (p.contains("maximum"))
        valid(p.at("maximum").is_number() && p.at("maximum") >= v);
    } else {
      valid(!p.contains("minimum") && !p.contains("maximum"));
      if (type == "bool")
        valid(v.is_boolean());
      else if (type == "string")
        valid(v.is_string());
      else
        valid(type == "enum" && p.contains("choices") && strings(p.at("choices")).contains(str(v)));
    }
    valid(type == "enum" || !p.contains("choices"));
  }
  for (auto &e : list(d.at("export"))) {
    object(e, {"target", "recipe", "variantIds"});
    str(e.at("target"));
    str(e.at("recipe"));
    strings(e.at("variantIds"));
  }
}

Limits validate(Inspection &info, Descriptors &descriptors, const Policy &policy, unsigned minor,
                const Hash &index, std::span<const Member> entries, std::stop_token stop,
                const CatalogArtifact *target) {
  auto j = parse(info.manifest, stop);
  object(j, {"format",        "id",           "version",       "name",          "description",
             "logo",          "authors",      "publisher",     "license",       "thirdParty",
             "type",          "capabilities", "contributions", "compatibility", "platforms",
             "architectures", "dependencies", "permissions",   "integrity",     "fileSets",
             "variants"},
         {"branding", "screenshots", "documentation", "localization", "support", "provenance", "extensions"});
  auto &format = j.at("format");
  object(format, {"name", "major", "minor", "requiredFeatures"});
  valid(format.at("name") == "isep" && format.at("major") == 1 && format.at("minor") == minor);
  object(j.at("integrity"), {"algorithm", "indexSha256"});
  valid(j.at("integrity").at("algorithm") == "sha256" && j.at("integrity").at("indexSha256") == hex(index));
  auto &id = str(j.at("id"));
  packageId(id);
  identity(j.at("publisher"), id, info, policy);
  if (target) {
    check(!info.signer.empty(), Code::UntrustedPublisher, "Catalog artifact must be signed");
    check(id == target->packageId && j.at("version") == target->version &&
              j.at("publisher").at("id") == target->publisherId &&
              hex(digest({reinterpret_cast<const unsigned char *>(info.manifest.data()),
                          info.manifest.size()}, stop)) == target->manifestSha256,
          Code::IntegrityFailure, "Catalog artifact manifest mismatch");
  }
  auto required = strings(format.at("requiredFeatures"));
  View publisher = info.signer.empty() ? View{} : View(str(j.at("publisher").at("id")));
  extras(j, policy, required, publisher);
  for (auto &f : required) {
    check(policy.readerFeatures.contains(f) && policy.validateFeature, Code::UnsupportedFormat,
          "Missing reader feature");
    valid(policy.validateFeature(f, info.manifest));
  }
  auto &compat = j.at("compatibility");
  object(compat, {"studio", "requiredFeatures"});
  for (auto &f : strings(compat.at("requiredFeatures")))
    if (!policy.hostFeatures.contains(f))
      info.missingHost.push_back(f);
  range(compat.at("studio"));
  if (!policy.studioRange || !policy.studioRange(jcs(compat.at("studio"))))
    info.missingHost.push_back("studio");
  limit(str(j.at("name")).size() <= 256 && str(j.at("description")).size() <= 16384);
  version(j.at("version"));
  strings(j.at("capabilities"));
  strings(j.at("platforms"));
  strings(j.at("architectures"));
  valid(!list(j.at("authors")).empty());
  for (auto &a : j.at("authors")) {
    object(a, {"name"}, {"developerId", "contact"});
    str(a.at("name"));
    if (a.contains("contact"))
      str(a.at("contact"));
    if (a.contains("developerId"))
      developer(str(a.at("developerId")));
  }
  dependencies(j.at("dependencies"));
  if (!permissions(j.at("permissions")))
    info.missingHost.push_back("permissions");
  std::map<std::string, std::string> roles;
  // Compute totals once per partition. Shared groups count once per reachable contribution.
  std::map<std::string, Limits> usage;
  Limits common{};
  std::vector<const std::string *> owners(entries.size());
  for (auto &g : list(j.at("fileSets"))) {
    object(g, {"id", "role", "ranges"});
    auto &role = str(g.at("role"));
    valid(oneOf(role, {"common", "descriptor", "asset", "source", "header", "module", "library", "runtime",
                       "executable"}));
    auto [it, added] = roles.emplace(str(g.at("id")), role);
    valid(added && !list(g.at("ranges")).empty());
    size_t end = 0;
    for (auto &r : g.at("ranges")) {
      valid(list(r).size() == 2 && r[0].is_number_unsigned() && r[1].is_number_unsigned());
      auto start = r[0].get<U64>(), length = r[1].get<U64>();
      valid(start <= entries.size() && length && length <= entries.size() - start && (!end || start > end));
      end = start + length;
      for (auto i = start; i < end; ++i) {
        valid(!owners[i]);
        owners[i] = &it->first;
        auto &cost = role == "common" ? common : usage[it->first];
        auto &m = entries[i];
        cost.file += m.stored;
        cost.total += m.plain;
        cost.count++;
        cost.index += 112 + m.path.size();
        cost.member = std::max(cost.member, m.plain);
        cost.depth = std::max(cost.depth, U64(std::count(m.path.begin(), m.path.end(), '/')));
        cost.path = std::max(cost.path, U64(m.path.size()));
      }
    }
  }
  valid(std::ranges::find(owners, nullptr) == owners.end());
  auto file = [&](const Json &path, std::string_view role) {
    auto &name = str(path);
    auto it = std::ranges::lower_bound(entries, name, {}, &Member::path);
    valid(it != entries.end() && it->path == name);
    auto &group = *owners[it - entries.begin()];
    valid(roles.at(group) == role);
    return group;
  };
  file(j.at("logo"), "common");
  auto license = [&](const Json &lic) {
    object(lic, {"expression", "texts", "notices"});
    str(lic.at("expression"));
    valid(!list(lic.at("texts")).empty());
    for (auto key : {"texts", "notices"})
      for (auto &name : list(lic.at(key)))
        file(name, "common");
  };
  license(j.at("license"));
  for (auto &item : list(j.at("thirdParty"))) {
    object(item, {"name", "version", "origin", "fileSetIds", "license"}, {"source"});
    str(item.at("name"));
    str(item.at("version"));
    str(item.at("origin"));
    license(item.at("license"));
    for (auto &s : strings(item.at("fileSetIds")))
      valid(roles.contains(s));
  }
  std::set<std::string> used, variants, ids, types;
  std::map<std::string, std::set<std::string>> variantGroups;
  for (auto &v : list(j.at("variants"))) {
    object(v, {"id", "role", "scope", "os", "arch", "fileSetIds"},
           {"entry", "minimumOs", "runtime", "toolchain", "sdk", "abi", "linkKind", "target"});
    token(str(v.at("id")));
    str(v.at("arch"));
    str(v.at("os"));
    valid(variants.insert(str(v.at("id"))).second);
    valid(oneOf(str(v.at("scope")), {"host", "execution", "export"}));
    valid(oneOf(str(v.at("role")), {"data", "studio-module", "build-library", "tool", "target-runtime"}));
    if (v.at("role") != "data")
      valid(str(v.at("arch")) != "any" && str(v.at("os")) != "any");
    auto &sets = variantGroups[str(v.at("id"))];
    sets = strings(v.at("fileSetIds"));
    valid(!sets.empty());
    for (auto &s : sets)
      valid(roles.contains(s));
    if (v.at("role") == "studio-module" || v.at("role") == "tool") {
      valid(v.contains("entry") &&
            sets.contains(file(v.at("entry"), v.at("role") == "tool" ? "executable" : "module")));
    }
  }
  Limits profile = light;
  valid(!list(j.at("contributions")).empty());
  for (auto &c : j.at("contributions")) {
    poll(stop);
    object(c,
           {"id", "version", "type", "name", "descriptorVersion", "descriptor", "capabilities",
            "requirements", "dependencies", "permissions", "fileSetIds", "variantIds", "activation",
            "optional"},
           {"extensions"});
    auto &cid = str(c.at("id"));
    valid(ids.insert(cid).second && c.at("optional").is_boolean());
    auto &type = str(c.at("type"));
    types.insert(type);
    token(cid);
    version(c.at("version"));
    str(c.at("name"));
    strings(c.at("capabilities"));
    valid(c.at("descriptorVersion").is_number_unsigned() && c.at("descriptorVersion") > 0);
    auto groups = strings(c.at("fileSetIds"));
    valid(groups.contains(file(c.at("descriptor"), "descriptor")));
    if (c.at("descriptorVersion") == 1) {
      size_t ordinal =
          std::ranges::lower_bound(entries, str(c.at("descriptor")), {}, &Member::path) - entries.begin();
      auto [it, added] = descriptors.emplace(ordinal, type == "widget");
      valid(added || it->second == (type == "widget"));
    }
    for (auto &s : strings(c.at("variantIds"))) {
      valid(variants.contains(s));
      groups.insert(variantGroups.at(s).begin(), variantGroups.at(s).end());
    }
    bool large = false;
    for (auto &s : groups) {
      valid(roles.contains(s));
      used.insert(s);
      large |= oneOf(roles.at(s), {"header", "library", "runtime", "executable", "source"});
    }
    Limits component = light;
    profileFor(component, type);
    if (component.file == development.file && !(large && policy.allowDevelopment))
      component = general;
    if (component.file > profile.file)
      profile = component;
    auto cost = common;
    for (auto &group : groups) {
      if (roles.at(group) == "common")
        continue;
      auto &part = usage.at(group);
      cost.file += part.file;
      cost.count += part.count;
      cost.index += part.index;
      cost.total += part.total;
      cost.member = std::max(cost.member, part.member);
      cost.depth = std::max(cost.depth, part.depth);
      cost.path = std::max(cost.path, part.path);
    }
    enforce(cost, component);
    dependencies(c.at("dependencies"));
    bool permitted = permissions(c.at("permissions"));
    auto &activation = c.at("activation");
    object(activation, {"mode", "reload"}, {"stateSchema"});
    valid(oneOf(str(activation.at("mode")),
                {"data", "host-recipe", "sdk-module", "build-input", "external-tool"}));
    valid(oneOf(str(activation.at("reload")),
                {"immediate", "generation", "deferred", "next-start", "restart"}));
    auto &req = c.at("requirements");
    object(req, {"studio", "features", "platforms", "architectures"}, {"extensionAbi", "projectSdks"});
    if (activation.at("mode") == "sdk-module")
      valid(req.contains("extensionAbi"));
    if (req.contains("extensionAbi")) {
      auto &abi = req.at("extensionAbi");
      object(abi, {"major", "minimumMinor"}, {"bridgeFingerprint"});
      valid(abi.at("major").is_number_unsigned() && abi.at("minimumMinor").is_number_unsigned());
      if (abi.contains("bridgeFingerprint"))
        str(abi.at("bridgeFingerprint"));
    }
    if (req.contains("projectSdks"))
      for (auto &sdk : list(req.at("projectSdks"))) {
        object(sdk, {"id", "versionRange"});
        str(sdk.at("id"));
        range(sdk.at("versionRange"));
      }
    range(req.at("studio"));
    strings(req.at("platforms"));
    strings(req.at("architectures"));
    auto features = strings(req.at("features"));
    extras(c, policy, features, publisher, cid);
    bool recognized = oneOf(type, {"widget", "extension", "font", "theme", "icon", "template", "workspace",
                                   "backend", "language", "target", "sdk", "tool", "toolchain"});
    if (!recognized || !permitted || c.at("descriptorVersion") != 1 ||
        std::ranges::any_of(features, [&](auto &f) { return !policy.hostFeatures.contains(f); }) ||
        (!policy.studioRange || !policy.studioRange(jcs(req.at("studio"))))) {
      info.unavailableContributions.push_back(cid);
      if (c.at("optional") == false)
        info.missingRequired.push_back(cid);
    }
  }
  for (auto &[name, role] : roles)
    valid(role == "common" || used.contains(name));
  valid(str(j.at("type")) == (types.size() == 1 ? *types.begin() : "extension"));
  return profile;
}
} // namespace ImGuiStudio::Isep

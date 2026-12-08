#include "isfs_detail.hpp"

#include "imguistudio/project/studio_serialization.hpp"

#include <charconv>
#include <chrono>
#include <initializer_list>
#include <map>
#include <set>

namespace ImGuiStudio::Isfs::Detail {

void require(bool condition, ErrorCode code, const char* message) {
  if (!condition) throw Error(code, message);
}

void checkStopped(std::stop_token stop) {
  require(!stop.stop_requested(), ErrorCode::Cancelled, "ISFS reading cancelled");
}

namespace {

bool hex(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
}

class JsonCheck : public nlohmann::json_sax<Json> {
public:
  JsonCheck(ErrorCode code, std::stop_token stop, std::optional<std::size_t> directoryCount)
      : code_(code), stop_(stop), directoryCount_(directoryCount) {}
  bool null() override { return value(); }
  bool boolean(bool) override { return value(); }
  bool number_integer(number_integer_t) override { return value(); }
  bool number_unsigned(number_unsigned_t) override { return value(); }

  bool number_float(number_float_t number, const string_t& token) override {
    require(std::isfinite(number) && token.find_first_of(".eE") != token.npos, code_,
            "ISFS JSON number is outside the supported range");
    return value();
  }

  bool string(string_t&) override { return value(); }
  bool binary(binary_t&) override { return false; }
  bool start_object(std::size_t) override { return start(); }
  bool end_object() override { return finish(); }
  bool start_array(std::size_t) override {
    if (directoryCount_ && frames_.empty()) directoryArray_ = true;
    return start();
  }
  bool end_array() override { return finish(); }

  bool key(string_t& key) override {
    checkStopped(stop_);
    require(frames_.back().insert(key).second, code_, "Duplicate ISFS JSON member");
    return true;
  }

  bool parse_error(std::size_t, const std::string&, const nlohmann::detail::exception&) override {
    return false;
  }

private:
  bool value() {
    checkStopped(stop_);
    if (directoryCount_) {
      require(directoryArray_, code_, "ISFS directory must be an array");
      if (frames_.size() == 1)
        require(++entryCount_ <= *directoryCount_, code_, "ISFS directory entry count mismatch");
    }
    require(++values_ <= 1'000'000, ErrorCode::LimitExceeded, "ISFS JSON value limit exceeded");
    return true;
  }
  bool start() {
    value();
    require(frames_.size() < 400, ErrorCode::LimitExceeded, "ISFS JSON nesting limit exceeded");
    frames_.emplace_back();
    return true;
  }
  bool finish() {
    frames_.pop_back();
    if (directoryCount_ && frames_.empty())
      require(entryCount_ == *directoryCount_, code_, "ISFS directory entry count mismatch");
    return true;
  }

  ErrorCode code_;
  std::stop_token stop_;
  std::optional<std::size_t> directoryCount_;
  bool directoryArray_ = false;
  std::size_t entryCount_ = 0;
  std::size_t values_ = 0;
  std::vector<std::set<std::string>> frames_;
};

void model(bool condition, const char* message) {
  require(condition, ErrorCode::InvalidModel, message);
}

const Json& field(const Json& object, const char* name, Json::value_t type) {
  const auto it = object.find(name);
  model(it != object.end() && it->type() == type, "Missing or invalid ISFS model field");
  return *it;
}

std::string_view stringValue(const Json& value) {
  model(value.is_string(), "Expected an ISFS string");
  return value.get_ref<const std::string&>();
}

std::string_view text(const Json& object, const char* name) {
  return stringValue(field(object, name, Json::value_t::string));
}

void optional(const Json& object, Json::value_t type, std::initializer_list<const char*> names) {
  for (auto name : names) {
    if (object.contains(name)) (void)field(object, name, type);
  }
}

void strings(const Json& array) {
  for (const auto& value : array) (void)stringValue(value);
}

bool timestamp(std::string_view date) {
  if (date.size() < 20 || date[4] != '-' || date[7] != '-' ||
      (date[10] != 'T' && date[10] != 't') || date[13] != ':' || date[16] != ':' || date.back() != 'Z')
    return false;
  const auto decimal = [](std::string_view part) {
    if (part.empty() || part.find_first_not_of("0123456789") != part.npos) return -1;
    int value = 0;
    std::from_chars(part.data(), part.data() + part.size(), value);
    return value;
  };
  const std::chrono::year_month_day day{
    std::chrono::year(decimal(date.substr(0, 4))),
    std::chrono::month(static_cast<unsigned>(decimal(date.substr(5, 2)))),
    std::chrono::day(static_cast<unsigned>(decimal(date.substr(8, 2))))};
  const auto hour = decimal(date.substr(11, 2));
  const auto minute = decimal(date.substr(14, 2));
  const auto second = decimal(date.substr(17, 2));
  return date.front() >= '0' && date.substr(0, 4).find_first_not_of("0123456789") == date.npos &&
    day.ok() && hour >= 0 && hour < 24 && minute >= 0 && minute < 60 && second >= 0 && second <= 60 &&
    (date.size() == 20 || (date.size() >= 22 && date[19] == '.' &&
     date.substr(20, date.size() - 21).find_first_not_of("0123456789") == date.npos));
}

bool portablePart(std::string_view component) {
  if (component.empty() || component.size() > 255 || component.back() == '.' ||
      component.back() == ' ' || component.find_first_of("\\:<>\"|?*") != component.npos ||
      std::any_of(component.begin(), component.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; }))
    return false;
  auto base = component.substr(0, component.find('.'));
  while (!base.empty() && base.back() == ' ') base.remove_suffix(1);
  std::string name(base);
  for (auto& c : name) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  if (name == "CON" || name == "PRN" || name == "AUX" || name == "NUL" ||
      name == "CONIN$" || name == "CONOUT$") return false;
  if (name.starts_with("COM") || name.starts_with("LPT")) {
    const auto suffix = std::string_view(name).substr(3);
    if ((suffix.size() == 1 && suffix[0] >= '1' && suffix[0] <= '9') ||
        suffix == "\xc2\xb2" || suffix == "\xc2\xb3" || suffix == "\xc2\xb9") return false;
  }
  return true;
}

bool portablePath(std::string_view path) {
  if (path.size() > 4096) return false;
  for (;;) {
    const auto separator = path.find('/');
    if (!portablePart(path.substr(0, separator))) return false;
    if (separator == path.npos) return true;
    path.remove_prefix(separator + 1);
  }
}

void requireSection(const Reader& reader, std::string_view key) {
  const auto sections = reader.sections();
  const auto entry = std::lower_bound(sections.begin(), sections.end(), key,
    [](const Section& candidate, std::string_view wanted) { return candidate.key < wanted; });
  model(entry != sections.end() && entry->key == key && entry->required,
        "ISFS model references an absent or noncritical section");
}

void blob(const Reader& reader, std::string_view hash) {
  model(isDigest(hash), "Invalid ISFS blob reference");
  requireSection(reader, "core.blob/" + std::string(hash));
}

using Catalog = std::map<std::string_view, std::string_view>;
std::string_view kindOf(const Catalog& byId, std::string_view id) {
  const auto it = byId.find(id);
  model(it != byId.end(), "Unresolved ISFS catalog ID");
  return it->second;
}

void storage(const Json& entry, const Reader& reader, const Catalog& byId) {
  const auto& spec = field(entry, "storage", Json::value_t::object);
  const auto mode = text(spec, "mode");
  if (mode == "embedded") {
    blob(reader, text(spec, "blob"));
  } else if (mode == "relative") {
    model(portablePath(text(spec, "path")), "Invalid ISFS relative path");
  } else if (mode == "external") {
    model(isUuid(text(spec, "linkId")), "Invalid ISFS external link ID");
    if (spec.contains("hint")) model(portablePart(text(spec, "hint")) &&
      text(spec, "hint").find('/') == std::string_view::npos, "Invalid ISFS link basename");
  } else if (mode == "generated") {
    model(!text(spec, "generator").empty() && portablePath(text(spec, "output")), "Invalid ISFS generator");
    if (spec.contains("blob")) blob(reader, text(spec, "blob"));
    if (spec.contains("inputs")) {
      for (const auto& id : field(spec, "inputs", Json::value_t::array))
        model(kindOf(byId, stringValue(id)) != "directory", "ISFS generator input is a directory");
    }
  } else {
    throw Error(ErrorCode::InvalidModel, "Unknown ISFS storage mode");
  }

  if (entry.contains("expectedSha256"))
    model(mode != "embedded" && isDigest(text(entry, "expectedSha256")), "Invalid ISFS external checksum");
  if (entry.contains("expectedBytes"))
    model(mode != "embedded" && entry.at("expectedBytes").is_number_unsigned(), "Invalid ISFS external size");
}

Catalog catalog(const Reader& reader, const Json& doc, std::stop_token stop) {
  const auto& entries = field(doc, "entries", Json::value_t::array);
  Catalog byId;
  Catalog byPath;
  for (const auto& entry : entries) {
    checkStopped(stop);
    const auto id = text(entry, "id");
    const auto path = text(entry, "path");
    const auto kind = text(entry, "kind");
    model(isUuid(id) && byId.emplace(id, kind).second, "Invalid or duplicate ISFS catalog ID");
    model(portablePath(path) && byPath.emplace(path, kind).second, "Invalid or duplicate ISFS catalog path");
    model(kind == "directory" || kind == "source" || kind == "asset" || kind == "config" ||
          kind == "document" || kind == "other", "Invalid ISFS catalog kind");
  }
  for (const auto& entry : entries) {
    checkStopped(stop);
    const auto path = text(entry, "path");
    for (auto slash = path.find('/'); slash != path.npos; slash = path.find('/', slash + 1)) {
      const auto parent = byPath.find(path.substr(0, slash));
      model(parent == byPath.end() || parent->second == "directory", "ISFS catalog parent is a file");
    }
    if (text(entry, "kind") == "directory")
      model(!entry.contains("storage"), "ISFS directory has file storage");
    else
      storage(entry, reader, byId);
    optional(entry, Json::value_t::string, {"mediaType", "role", "license"});
    optional(entry, Json::value_t::object, {"properties"});
    if (entry.contains("notices")) {
      for (const auto& id : field(entry, "notices", Json::value_t::array))
        model(kindOf(byId, stringValue(id)) == "document", "ISFS notice must reference a document");
    }
  }
  return byId;
}

void validateNode(const Json& node, WidgetType parent, const Catalog& byId,
                  std::set<std::string>& ids, std::size_t depth, std::stop_token stop) {
  checkStopped(stop);
  require(depth <= ProjectJson::kMaxDepth && ids.size() < ProjectJson::kMaxNodes,
          ErrorCode::LimitExceeded, "ISFS design hierarchy limit exceeded");
  const auto id = text(node, "id");
  const auto typeName = text(node, "type");
  model(!id.empty() && !typeName.empty() && ids.emplace(id).second, "Invalid or duplicate ISFS node ID");
  const auto type = widgetTypeFromId(std::string(typeName));
  if (type != WidgetType::Unknown)
    model(depth == 0 ? type == WidgetType::Window :
          parent == WidgetType::Unknown || canAcceptChild(parent, type), "Invalid ISFS node hierarchy");

  // Reuse the existing property rules without cloning an entire subtree at
  // each depth or building a second retained copy of the model.
  (void)text(node, "label");
  (void)text(node, "varName");
  const auto& props = field(node, "props", Json::value_t::object);
  for (const auto* name : {"x", "y", "width", "height", "indent", "sameLineSpacing"})
    (void)ProjectJson::read(node, name, 0.0f);
  optional(node, Json::value_t::boolean, {"sameLine", "useCursorPos", "visible"});
  optional(node, Json::value_t::string, {"imguiId"});
  (void)ProjectJson::readProps(props, type);
  if (props.contains("assetId"))
    model(kindOf(byId, text(props, "assetId")) == "asset", "ISFS widget resource must reference an asset");
  if (node.contains("children")) {
    for (const auto& child : field(node, "children", Json::value_t::array))
      validateNode(child, type, byId, ids, depth + 1, stop);
  }
}

void design(const Reader& reader, const Json& doc, const Catalog& byId, std::stop_token stop) {
  (void)ProjectJson::readStyle(field(doc, "style", Json::value_t::object));
  if (doc.contains("canvas")) (void)ProjectJson::readCanvas(field(doc, "canvas", Json::value_t::object));
  optional(doc, Json::value_t::string, {"device"});
  if (doc.contains("projectFont"))
    model(validProjectFontId(text(doc, "projectFont")), "Invalid ISFS local font ID");
  if (doc.contains("fontId"))
    model(kindOf(byId, text(doc, "fontId")) == "asset", "ISFS font must reference an asset");

  std::set<std::string> ids;
  std::set<std::string> roots;
  for (const auto& root : field(doc, "roots", Json::value_t::array)) {
    const auto uuid = stringValue(root);
    model(isUuid(uuid) && roots.emplace(uuid).second, "Invalid or duplicate ISFS window UUID");
    const auto key = "core.window/" + std::string(uuid);
    requireSection(reader, key);
    validateNode(readJson(reader.readSection(key, stop), ErrorCode::InvalidModel, stop),
                 WidgetType::Unknown, byId, ids, 0, stop);
  }
  for (const auto& section : reader.sections()) {
    if (section.key.starts_with("core.window/") && isKnown(section))
      model(roots.contains(section.key.substr(12)), "Unreferenced ISFS window");
  }
}

void dependencies(const Json& doc, std::stop_token stop) {
  std::set<std::pair<std::string_view, std::string_view>> ids;
  for (const auto& entry : field(doc, "packages", Json::value_t::array)) {
    checkStopped(stop);
    const auto kind = text(entry, "kind");
    const auto id = text(entry, "id");
    (void)text(entry, "requirement");
    model(!kind.empty() && !id.empty() && ids.emplace(kind, id).second, "Invalid or duplicate ISFS dependency");
    optional(entry, Json::value_t::string, {"resolved", "origin", "license"});
    optional(entry, Json::value_t::object, {"settings"});
    if (entry.contains("sha256")) model(isDigest(text(entry, "sha256")), "Invalid ISFS dependency checksum");
  }
}

void build(const Json& doc, std::stop_token stop) {
  optional(doc, Json::value_t::object, {"legacyBuildConfig"});
  std::set<std::string_view> ids;
  for (const auto& profile : field(doc, "profiles", Json::value_t::array)) {
    checkStopped(stop);
    const auto id = text(profile, "id");
    model(isUuid(id) && ids.insert(id).second, "Invalid or duplicate ISFS build profile ID");
    (void)text(profile, "name");
    optional(profile, Json::value_t::string, {"language", "compiler", "toolchain", "buildSystem", "configuration",
       "targetArch", "targetPlatform", "renderer", "outputDir", "executable"});
    for (auto name : {"compileFlags", "linkFlags", "includeDirs", "libraryDirs"})
      if (profile.contains(name)) strings(field(profile, name, Json::value_t::array));
    if (profile.contains("env")) {
      for (const auto& value : field(profile, "env", Json::value_t::object)) (void)stringValue(value);
    }
    if (profile.contains("targets")) {
      std::set<std::string_view> targets;
      for (const auto& target : field(profile, "targets", Json::value_t::array)) {
        model(targets.insert(text(target, "id")).second, "Duplicate ISFS build target ID");
        (void)text(target, "name");
      }
    }
    for (auto name : {"run", "debug", "packaging", "deployment"}) {
      if (!profile.contains(name)) continue;
      const auto& config = field(profile, name, Json::value_t::object);
      (void)text(config, "provider");
      (void)field(config, "settings", Json::value_t::object);
    }
  }
}

void layout(const Json& doc, std::stop_token stop) {
  optional(doc, Json::value_t::string, {"workspace"});
  std::set<std::string_view> ids;
  for (const auto& panel : field(doc, "panels", Json::value_t::array)) {
    checkStopped(stop);
    model(ids.insert(text(panel, "id")).second, "Duplicate ISFS panel ID");
    (void)field(panel, "visible", Json::value_t::boolean);
    const auto region = text(panel, "region");
    model(region == "left" || region == "right" || region == "top" || region == "bottom" ||
          region == "center" || region == "floating", "Unknown ISFS panel region");
    if (panel.contains("rect")) {
      const auto& rect = field(panel, "rect", Json::value_t::array);
      model(rect.size() == 4 && std::all_of(rect.begin(), rect.end(), [](const Json& v) { return v.is_number(); }),
            "Invalid ISFS panel rectangle");
    }
  }
}

} // namespace

bool isDigest(std::string_view text) {
  return text.size() == 64 && std::all_of(text.begin(), text.end(), hex);
}

bool isPortablePath(std::string_view path) { return portablePath(path); }

bool isUuid(std::string_view text) {
  if (text.size() != 36 || text[14] != '4' || std::string_view("89ab").find(text[19]) == text.npos) return false;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (i == 8 || i == 13 || i == 18 || i == 23) {
      if (text[i] != '-') return false;
    } else if (!hex(text[i])) {
      return false;
    }
  }
  return true;
}

bool isKnown(const Section& section) {
  if (section.schema != 1 || section.codec != 0) return false;
  const std::string_view key = section.key;
  return key.starts_with("core.window/") || key.starts_with("core.blob/") ||
    key == "core.meta" || key == "core.design" || key == "core.catalog" || key == "core.build" ||
    key == "core.dependencies" || key == "core.layout" || key == "core.legacy";
}

Json readJson(std::string_view text, ErrorCode code, std::stop_token stop,
              std::optional<std::size_t> directoryCount) {
  require(!text.starts_with("\xef\xbb\xbf"), code, "Unexpected BOM in ISFS JSON");
  JsonCheck validation(code, stop, directoryCount);
  require(Json::sax_parse(text.begin(), text.end(), &validation), code, "Invalid ISFS JSON");
  checkStopped(stop);
  return Json::parse(text.begin(), text.end());
}

Metadata metadata(const Json& doc, std::string_view projectId) {
  const auto name = text(doc, "name");
  const auto id = text(doc, "id");
  model(id == projectId && !name.empty(), "Invalid ISFS project metadata");
  optional(doc, Json::value_t::string, {"description", "projectVersion", "projectType", "license", "copyright"});
  optional(doc, Json::value_t::object, {"custom"});
  for (auto fieldName : {"authors", "contributors"}) {
    if (doc.contains(fieldName)) strings(field(doc, fieldName, Json::value_t::array));
  }
  for (auto fieldName : {"createdUtc", "modifiedUtc"}) {
    if (doc.contains(fieldName)) model(timestamp(text(doc, fieldName)), "Invalid ISFS UTC timestamp");
  }
  return {std::string(id), std::string(name)};
}

void validateModel(const Reader& reader, std::string_view projectId, std::stop_token stop) {
  const auto load = [&](std::string_view key) {
    return readJson(reader.readSection(key, stop), ErrorCode::InvalidModel, stop);
  };
  (void)metadata(load("core.meta"), projectId);
  const auto catalogDocument = load("core.catalog");
  const auto byId = catalog(reader, catalogDocument, stop);
  try {
    design(reader, load("core.design"), byId, stop);
  } catch (const Error&) {
    throw;
  } catch (const std::runtime_error&) {
    throw Error(ErrorCode::InvalidModel, "Invalid ISFS Designer properties");
  } catch (const Json::exception&) {
    throw Error(ErrorCode::InvalidModel, "Invalid ISFS Designer JSON");
  }
  for (const auto& section : reader.sections()) {
    if (!isKnown(section)) continue;
    if (section.key == "core.dependencies") dependencies(load(section.key), stop);
    if (section.key == "core.build") build(load(section.key), stop);
    if (section.key == "core.layout") layout(load(section.key), stop);
    if (section.key == "core.legacy") (void)field(load(section.key), "unmapped", Json::value_t::object);
  }
}

} // namespace ImGuiStudio::Isfs::Detail

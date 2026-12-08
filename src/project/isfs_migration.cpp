#include "imguistudio/project/isfs_migration.hpp"
#include "imguistudio/project/isfs_studio.hpp"
#include "imguistudio/project/studio_project_io.hpp"

#include "imguistudio/project/studio_serialization.hpp"
#include "imguistudio/project/studio_utf8_path.hpp"
#include "imguistudio/widgets/studio_image_data.hpp"
#include "isfs_detail.hpp"
#include "isfs_write_detail.hpp"

#include <picosha2.h>

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#elif defined(__APPLE__)
#include <Security/SecRandom.h>
#else
#include <cerrno>
#include <sys/random.h>
#endif

namespace ImGuiStudio::Isfs {
namespace {

using namespace Detail;
namespace fs = std::filesystem;

constexpr std::size_t inventoryLimit = 1024;
constexpr std::size_t visitLimit = 4096;
constexpr int scanDepthLimit = 12;

std::string uuid(std::set<std::string>& ids) {
  std::array<unsigned char, 16> bytes{};
#ifdef _WIN32
  const auto status = BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()),
                                      BCRYPT_USE_SYSTEM_PREFERRED_RNG);
  require(status == 0, ErrorCode::IoError, "Cannot generate an ISFS project identifier");
#elif defined(__APPLE__)
  require(SecRandomCopyBytes(kSecRandomDefault, bytes.size(), bytes.data()) == errSecSuccess,
          ErrorCode::IoError, "Cannot generate an ISFS project identifier");
#else
  std::size_t done = 0;
  while (done < bytes.size()) {
    const auto count = ::getrandom(bytes.data() + done, bytes.size() - done, 0);
    if (count < 0 && errno == EINTR) continue;
    require(count > 0, ErrorCode::IoError, "Cannot generate an ISFS project identifier");
    done += static_cast<std::size_t>(count);
  }
#endif
  bytes[6] = (bytes[6] & 0x0f) | 0x40;
  bytes[8] = (bytes[8] & 0x3f) | 0x80;
  const auto hex = picosha2::bytes_to_hex_string(bytes);
  auto id = hex.substr(0, 8) + "-" + hex.substr(8, 4) + "-" + hex.substr(12, 4) + "-" +
    hex.substr(16, 4) + "-" + hex.substr(20);
  require(ids.insert(id).second, ErrorCode::Conflict, "Duplicate generated ISFS identifier");
  return id;
}

fs::path locatedPath(const fs::path& path) {
  require(!path.filename().empty() && path.filename() != "." && path.filename() != ".." &&
          path.native().find(fs::path::value_type{}) == fs::path::string_type::npos,
          ErrorCode::IoError, "Invalid ISFS migration path");
  std::error_code ec;
  const auto parent = fs::canonical(path.has_parent_path() ? path.parent_path() : fs::path("."), ec);
  require(!ec, ErrorCode::IoError, "Cannot resolve the ISFS migration folder");
  return parent / path.filename();
}

std::string lowerAscii(std::string text) {
  for (auto& ch : text) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
  return text;
}

bool controlPath(const fs::path& name) {
  const auto text = lowerAscii(pathToUtf8(name));
  return text == ".git" || text.ends_with(".imguistudio") || text.ends_with(".isfs.lock") ||
    (text.starts_with(".isfs-") && text.ends_with(".tmp"));
}

bool reparsePoint(const fs::path& path, const fs::file_status& status) {
  if (fs::is_symlink(status)) return true;
#ifdef _WIN32
  const auto attributes = GetFileAttributesW(path.c_str());
  return attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT);
#else
  (void)path;
  return false;
#endif
}

bool samePath(const fs::path& a, const fs::path& b) {
  if (a == b) return true;
#ifdef _WIN32
  if (CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL) return true;
#endif
  std::error_code ec;
  return fs::equivalent(a, b, ec);
}

bool safeWorkspacePath(std::string_view name) {
  if (!isPortablePath(name)) return false;
  const auto path = pathFromUtf8(std::string(name));
  return std::none_of(path.begin(), path.end(), controlPath);
}

bool availableWorkspaceFile(const fs::path& root, const fs::path& name) {
  auto current = root;
  for (const auto& part : name) {
    current /= part;
    std::error_code ec;
    const auto status = fs::symlink_status(current, ec);
    if (ec || reparsePoint(current, status)) return false;
    if (current == root / name) return fs::is_regular_file(status);
    if (!fs::is_directory(status)) return false;
  }
  return false;
}

std::vector<std::string> discover(const fs::path& source, const std::set<std::string>& listed,
                                  bool& incomplete, std::stop_token stop) {
  std::set<std::string> found;
  const auto root = source.parent_path();
  std::error_code ec;
  fs::recursive_directory_iterator entry(root, ec), end;
  std::size_t visited = 0;
  while (!ec && entry != end) {
    checkStopped(stop);
    if (++visited > visitLimit || found.size() >= inventoryLimit) {
      incomplete = true;
      break;
    }
    const auto& path = entry->path();
    std::error_code entryError;
    const auto status = entry->symlink_status(entryError);
    if (entryError || reparsePoint(path, status) || controlPath(path.filename())) {
      incomplete = incomplete || static_cast<bool>(entryError);
      entry.disable_recursion_pending();
    } else if (fs::is_directory(status) && entry.depth() >= scanDepthLimit) {
      incomplete = true;
      entry.disable_recursion_pending();
    } else if (fs::is_regular_file(status) && !samePath(source, path)) {
      const auto name = pathToUtf8(path.lexically_relative(root), true);
      if (safeWorkspacePath(name) && !listed.contains(name)) {
        // POSIX directory names can contain bytes that are not UTF-8.
        try {
          (void)Json(name).dump();
          found.insert(name);
        } catch (const Json::type_error&) {
          incomplete = true;
        }
      }
    }
    entry.increment(ec);
  }
  incomplete = incomplete || static_cast<bool>(ec);
  return {found.begin(), found.end()};
}

Json legacyDocument(std::string_view bytes, std::stop_token stop) {
  if (bytes.starts_with("\xef\xbb\xbf")) bytes.remove_prefix(3);
  const auto start = bytes.find_first_not_of(" \t\r\n");
  require(start != bytes.npos && bytes[start] == '{', ErrorCode::InvalidModel,
          "Expected a legacy Studio project JSON object");
  return readJson(bytes, ErrorCode::InvalidModel, stop);
}

bool isLegacyImage(const Json& node) {
  return isImageWidget(widgetTypeFromId(node.at("type").get<std::string>()));
}

std::string jsonBytes(const Json& doc) { return doc.dump(2) + '\n'; }

Json readPayload(const Reader& reader, std::string_view key, std::stop_token stop) {
  return readJson(reader.readSection(key, stop), ErrorCode::InvalidModel, stop);
}

void charge(std::uint64_t bytes, std::uint64_t& remaining) {
  require(bytes <= remaining, ErrorCode::LimitExceeded, "Studio design projection exceeds its size limit");
  remaining -= bytes;
}

void restoreImages(Json& node, const Reader& reader, const std::map<std::string, Json>& images,
                   std::uint64_t& remaining, bool strict, std::stop_token stop) {
  checkStopped(stop);
  auto& props = node.at("props");
  if (isLegacyImage(node) && props.contains("assetId")) {
    const auto entry = images.find(props.at("assetId").get<std::string>());
    require(!strict || entry != images.end(), ErrorCode::InvalidModel, "Migrated legacy image is missing from the catalog");
    if (entry != images.end()) {
      auto asset = entry->second.at("properties");
      const auto& storage = entry->second.at("storage");
      const auto key = "core.blob/" + storage.at("blob").get<std::string>();
      const auto* section = findSection(reader.sections(), key);
      require(section && section->raw <= ImageData::maxFileSize, ErrorCode::LimitExceeded,
              "Migrated legacy image is too large");
      charge(((section->raw + 2) / 3) * 4 + asset.dump().size(), remaining);
      asset["data"] = ImageData::encode(reader.readSection(key, stop));
      props.erase("assetId");
      props["imageAsset"] = std::move(asset);
    }
  }
  if (auto children = node.find("children"); children != node.end())
    for (auto& child : *children) restoreImages(child, reader, images, remaining, strict, stop);
}

Json restoreLegacyDesign(const Reader& reader, const Json& catalog, bool strict, std::stop_token stop) {
  std::map<std::string, Json> images;
  for (const auto& entry : catalog.at("entries")) {
    if (entry.value("role", "") == "legacy.inline-image" && entry.contains("properties") &&
        entry.at("storage").value("mode", "") == "embedded")
      images.emplace(entry.at("id").get<std::string>(), entry);
  }
  std::uint64_t remaining = maxJsonBytes;
  const auto supported = [&](std::string_view key) {
    const auto* stored = findSection(reader.sections(), key);
    return stored && isKnown(*stored);
  };
  const auto load = [&](std::string_view key) {
    const auto* entry = findSection(reader.sections(), key);
    require(entry != nullptr, ErrorCode::MissingReference, "ISFS design section was not found");
    charge(entry->raw, remaining);
    return readPayload(reader, key, stop);
  };
  Json restored = Json::object();
  if (supported("core.legacy")) restored = load("core.legacy").at("unmapped");
  if (supported("core.build")) {
    const auto build = load("core.build");
    if (build.contains("legacyBuildConfig")) restored["buildConfig"] = build.at("legacyBuildConfig");
  }
  restored["name"] = reader.readMetadata(stop).name;
  const auto design = load("core.design");
  for (auto field : {"style", "canvas", "projectFont"})
    if (design.contains(field)) restored[field] = design.at(field);
  if (design.contains("device")) restored["studioWorkspace"]["device"] = design.at("device");
  auto& nodes = restored["nodes"] = Json::array();
  for (const auto& id : design.at("roots")) {
    auto node = load("core.window/" + id.get<std::string>());
    restoreImages(node, reader, images, remaining, strict, stop);
    nodes.push_back(std::move(node));
  }
  return restored;
}

} // namespace

namespace {

struct ProjectEncoding {
  ProjectEncoding(fs::path path, Json document, const Reader* prior, bool import, std::stop_token stop)
      : source(std::move(path)), legacy(std::move(document)) {
    const auto loaded = projectFromJson(legacy);
    if (!loaded) throw Error(ErrorCode::InvalidModel, loaded.error.c_str());
    info.name = loaded.project->name;
    require(!info.name.empty(), ErrorCode::InvalidModel, "Legacy project name is empty");
    info.warnings = loaded.warnings;
    if (prior) adoptIdentities(*prior, stop);
    else info.projectId = uuid(ids);
    info.suggestedDestination = source;
    info.suggestedDestination.replace_extension(".isfs");
    if (lowerAscii(pathToUtf8(source.extension())) == ".isfs") {
      info.suggestedDestination = source;
      info.suggestedDestination.replace_extension(".migrated.isfs");
    }
    if (legacy.contains("projectFont"))
      info.warnings.emplace_back("The font remains a local library reference and may require relinking.");
    inventory(import, stop);
    makeSections(stop);
  }

  void inventory(bool import, std::stop_token stop) {
    const auto ws = legacy.find("studioWorkspace");
    if (ws == legacy.end() || !ws->is_object()) return;
    info.usedDynamicWorkspace = ws->contains("adoptExisting") && ws->at("adoptExisting") == true;
    std::set<std::string> listed;
    if (const auto files = ws->find("files"); files != ws->end() && files->is_array()) {
      for (const auto& file : *files) {
        checkStopped(stop);
        require(file.is_string(), ErrorCode::InvalidModel, "Legacy workspace has a non-text file reference");
        const auto& name = file.get_ref<const std::string&>();
        require(safeWorkspacePath(name), ErrorCode::InvalidModel, "Legacy workspace file path is not portable");
        if (!listed.insert(name).second) continue;
        require(listed.size() < maxEntries, ErrorCode::LimitExceeded, "Legacy workspace file count exceeds ISFS limits");
        const auto path = pathFromUtf8(name);
        const bool available = availableWorkspaceFile(source.parent_path(), path);
        require(!available || !samePath(source, source.parent_path() / path),
                ErrorCode::InvalidModel, "Legacy workspace cannot list its project file as source");
        info.listedFiles.push_back({name, available});
      }
    }
    if (info.usedDynamicWorkspace && import) {
      info.discoveredFiles = discover(source, listed, info.inventoryIncomplete, stop);
      info.warnings.emplace_back("Dynamic workspace discovery becomes a list of explicitly selected files.");
      if (info.inventoryIncomplete) info.warnings.emplace_back("Workspace inventory is incomplete.");
    }

    std::set<std::string> occupied;
    const auto remember = [&](const std::string& name) {
      occupied.insert(lowerAscii(name.substr(0, name.find('/'))));
      if (!fileIds.contains(name)) fileIds.emplace(name, uuid(ids));
    };
    for (const auto& file : info.listedFiles) remember(file.path);
    for (const auto& file : info.discoveredFiles) remember(file);
    for (unsigned suffix = 1; occupied.contains(assetDirectory); ++suffix)
      assetDirectory = "_isfs_assets_" + std::to_string(suffix);
  }

  void adoptIdentities(const Reader& prior, std::stop_token stop) {
    const auto design = readPayload(prior, "core.design", stop);
    meta = readPayload(prior, "core.meta", stop);
    info.projectId = meta.at("id").get<std::string>();
    ids.insert(info.projectId);
    for (const auto& value : design.at("roots")) {
      const auto id = value.get<std::string>();
      ids.insert(id);
      const auto node = readPayload(prior, "core.window/" + id, stop);
      windowIds.emplace(node.at("id").get<std::string>(), id);
      rememberImages(node);
    }
    const auto catalog = readPayload(prior, "core.catalog", stop);
    for (const auto& entry : catalog.at("entries")) {
      const auto id = entry.at("id").get<std::string>();
      ids.insert(id);
      if (entry.value("role", "") == "legacy.inline-image") priorAssets.emplace(id, entry);
      if (entry.at("storage").value("mode", "") == "relative")
        fileIds.emplace(entry.at("path").get<std::string>(), id);
    }
  }

  void rememberImages(const Json& node) {
    const auto& props = node.at("props");
    if (isLegacyImage(node) && props.contains("assetId"))
      imageIds.emplace(node.at("id").get<std::string>(), props.at("assetId").get<std::string>());
    if (const auto children = node.find("children"); children != node.end())
      for (const auto& child : *children) rememberImages(child);
  }

  void extractImages(Json& node, std::stop_token stop) {
    checkStopped(stop);
    auto& props = node.at("props");
    require(!props.contains("assetId"), ErrorCode::InvalidModel, "Legacy property conflicts with ISFS assetId");
    if (isLegacyImage(node) && props.contains("imageAsset")) {
      auto asset = std::move(props.at("imageAsset"));
      const auto* data = ImageData::encoded(asset);
      require(data != nullptr, ErrorCode::InvalidModel, "Legacy image does not have encoded data");
      auto bytes = ImageData::decode(*data);
      const auto dimensions = ImageData::dimensions(bytes);
      require(dimensions.width > 0 && dimensions.height > 0 && dimensions.width <= 4096 &&
              dimensions.height <= 4096 && ImageData::encode(bytes) == *data,
              ErrorCode::InvalidModel, "Legacy image data is invalid or cannot be preserved exactly");
      const auto hash = picosha2::hash256_hex_string(bytes.begin(), bytes.end());
      const bool png = bytes.starts_with("\x89PNG\r\n\x1a\n");
      const auto previous = imageIds.find(node.at("id").get<std::string>());
      const auto id = previous != imageIds.end() && usedImageIds.insert(previous->second).second ?
        previous->second : uuid(ids);
      asset.erase("data");
      const auto oldAsset = priorAssets.find(id);
      const std::string path = oldAsset != priorAssets.end() && oldAsset->second.at("storage").at("blob") == hash ?
        oldAsset->second.at("path").get<std::string>() : assetDirectory + "/" + id + (png ? ".png" : ".jpg");
      assets.push_back(Json{{"id", id}, {"path", path},
        {"kind", "asset"}, {"mediaType", png ? "image/png" : "image/jpeg"}, {"role", "legacy.inline-image"},
        {"properties", std::move(asset)}, {"storage", {{"mode", "embedded"}, {"blob", hash}}}});
      const auto key = "core.blob/" + hash;
      const auto [blob, inserted] = sections.try_emplace(key, std::move(bytes));
      require(inserted || blob->second == bytes, ErrorCode::IntegrityFailure, "Conflicting legacy image digests");
      if (inserted) ++info.uniqueImageBlobs;
      ++info.embeddedImages;
      props.erase("imageAsset");
      props["assetId"] = id;
    }
    if (auto children = node.find("children"); children != node.end())
      for (auto& child : *children) extractImages(child, stop);
  }

  void makeSections(std::stop_token stop) {
    meta["id"] = info.projectId;
    meta["name"] = info.name;
    sections.emplace("core.meta", jsonBytes(meta));
    Json design = {{"style", legacy.at("style")}, {"roots", Json::array()}};
    Json unmapped = legacy;
    for (auto name : {"style", "canvas", "projectFont"}) {
      if (legacy.contains(name)) design[name] = legacy.at(name);
      unmapped.erase(name);
    }
    if (auto workspace = unmapped.find("studioWorkspace");
        workspace != unmapped.end() && workspace->is_object()) {
      if (auto device = workspace->find("device"); device != workspace->end() && device->is_string()) {
        design["device"] = *device;
        workspace->erase(device);
      }
    }
    if (auto build = unmapped.find("buildConfig"); build != unmapped.end() && build->is_object()) {
      sections.emplace("core.build", jsonBytes(Json{{"profiles", Json::array()}, {"legacyBuildConfig", *build}}));
      unmapped.erase(build);
    }
    unmapped.erase("name");
    unmapped.erase("nodes");
    if (!unmapped.empty()) sections.emplace("core.legacy", jsonBytes(Json{{"unmapped", std::move(unmapped)}}));

    for (auto window : legacy.at("nodes")) {
      const auto previous = windowIds.find(window.at("id").get<std::string>());
      const auto id = previous == windowIds.end() ? uuid(ids) : previous->second;
      extractImages(window, stop);
      design["roots"].push_back(id);
      sections.emplace("core.window/" + id, jsonBytes(window));
    }
    sections.emplace("core.design", jsonBytes(design));
  }

  void write(const fs::path& destination, std::span<const std::string_view> adoptedFiles, SaveOptions options,
             const DestinationRevision* original, std::stop_token stop) const {
    checkStopped(stop);
    const auto path = locatedPath(destination);
    require(lowerAscii(pathToUtf8(path.extension())) == ".isfs", ErrorCode::IoError,
            "ISFS migration destination requires an .isfs extension");
    require(!original || !samePath(source, path), ErrorCode::Conflict, "Migration must keep the original JSON file");
    require((info.listedFiles.empty() && adoptedFiles.empty()) ||
              samePath(source.parent_path(), path.parent_path()),
            ErrorCode::MissingReference, "Migrate beside the original to preserve relative workspace paths");
    if (original) WriterAccess::requireCurrent(*original, source, stop);

    std::set<std::string> filenames;
    for (const auto& file : info.listedFiles) filenames.insert(file.path);
    for (const auto name : adoptedFiles) {
      checkStopped(stop);
      require(std::binary_search(info.discoveredFiles.begin(), info.discoveredFiles.end(), name),
              ErrorCode::InvalidModel, "Cannot adopt a workspace file outside the reviewed inventory");
      require(availableWorkspaceFile(source.parent_path(), pathFromUtf8(std::string(name))),
              ErrorCode::Conflict, "An adopted workspace file is no longer available");
      filenames.emplace(name);
    }
    auto entries = assets;
    for (const auto& name : filenames) {
      require(!samePath(path, source.parent_path() / pathFromUtf8(name)),
              ErrorCode::Conflict, "Migration destination conflicts with a workspace file");
      entries.push_back(Json{{"id", fileIds.at(name)}, {"path", name}, {"kind", "source"},
        {"role", "legacy.workspace-source"}, {"storage", {{"mode", "relative"}, {"path", name}}}});
    }
    const Json catalog{{"entries", std::move(entries)}};
    const auto catalogBytes = jsonBytes(catalog);
    std::vector<SectionWrite> output;
    output.reserve(sections.size() + 1);
    for (const auto& [key, bytes] : sections)
      output.push_back({key, bytes, key != "core.legacy" && key != "core.build"});
    output.push_back({"core.catalog", catalogBytes});

    (void)saveChecked(path, info.projectId, output, options, [&](const Reader& staged) {
      const auto restoredCatalog = readPayload(staged, "core.catalog", stop);
      require(restoredCatalog == catalog && restoreLegacyDesign(staged, restoredCatalog, true, stop) == legacy,
              ErrorCode::IntegrityFailure, "ISFS conversion did not preserve the original design");
      if (original) WriterAccess::requireCurrent(*original, source, stop);
    }, stop);
  }

  fs::path source;
  Json legacy;
  LegacyImportReport info;
  std::set<std::string> ids;
  std::map<std::string, std::string> fileIds;
  std::map<std::string, std::string> sections;
  std::map<std::string, std::string> windowIds, imageIds;
  std::map<std::string, Json> priorAssets;
  std::set<std::string> usedImageIds;
  Json meta = Json::object();
  Json assets = Json::array();
  std::string assetDirectory = "_isfs_assets";
};

bool editableCatalog(const Json& catalog, const Reader& reader) {
  if (catalog.size() != 1) return false;
  std::set<std::string> assets, used, blobs;
  for (const auto& entry : catalog.at("entries")) {
    const auto& storage = entry.at("storage");
    if (storage.size() != 2) return false;
    if (entry.value("role", "") == "legacy.workspace-source") {
      if (entry.size() != 5 || entry.at("kind") != "source" || storage.at("mode") != "relative" ||
          storage.at("path") != entry.at("path")) return false;
    } else if (entry.value("role", "") == "legacy.inline-image") {
      if (entry.size() != 7 || entry.at("kind") != "asset" || storage.at("mode") != "embedded" ||
          !entry.contains("properties") || entry.at("properties").contains("data") ||
          !entry.contains("mediaType")) return false;
      assets.insert(entry.at("id").get<std::string>());
      blobs.insert("core.blob/" + storage.at("blob").get<std::string>());
    } else {
      return false;
    }
  }
  const auto inspectNode = [&](const auto& self, const Json& node) -> bool {
    const auto& props = node.at("props");
    if (props.contains("assetId")) {
      const auto id = props.at("assetId").get<std::string>();
      if (!isLegacyImage(node) || !assets.contains(id) || !used.insert(id).second) return false;
    }
    if (const auto children = node.find("children"); children != node.end())
      for (const auto& child : *children)
        if (!self(self, child)) return false;
    return true;
  };
  for (const auto& section : reader.sections()) {
    if (section.key.starts_with("core.window/")) {
      if (!inspectNode(inspectNode, readPayload(reader, section.key, {}))) return false;
    }
    if (section.key.starts_with("core.blob/") && !blobs.contains(section.key)) return false;
    if (section.key == "core.dependencies" || section.key == "core.layout") return false;
  }
  return used == assets;
}

bool editableDesign(const Reader& reader, const Json& catalog) {
  if (reader.readOnly()) return false;
  const auto design = readPayload(reader, "core.design", {});
  for (const auto& [key, value] : design.items()) {
    (void)value;
    if (key != "roots" && key != "style" && key != "canvas" && key != "device" && key != "projectFont")
      return false;
  }
  if (findSection(reader.sections(), "core.legacy")) {
    const auto legacy = readPayload(reader, "core.legacy", {});
    if (legacy.size() != 1) return false;
    const auto& data = legacy.at("unmapped");
    for (auto key : {"name", "nodes", "style", "canvas", "projectFont"})
      if (data.contains(key)) return false;
    if (data.contains("buildConfig") && findSection(reader.sections(), "core.build")) return false;
  }
  if (findSection(reader.sections(), "core.build")) {
    const auto build = readPayload(reader, "core.build", {});
    if (build.size() != 2 || !build.contains("legacyBuildConfig") || !build.at("profiles").empty())
      return false;
  }
  return editableCatalog(catalog, reader);
}

Json studioProjection(const Reader& reader, const Json& catalog, bool& editable) {
  auto restored = restoreLegacyDesign(reader, catalog, false, {});
  Json files = Json::array();
  for (const auto& item : catalog.at("entries")) {
    if (item.contains("storage") && item.at("storage").value("mode", "") == "relative") {
      const auto file = item.at("storage").at("path").get<std::string>();
      if (safeWorkspacePath(file)) files.push_back(file);
      else editable = false;
    }
  }
  if (!files.empty() || restored.contains("studioWorkspace")) {
    auto& workspace = restored["studioWorkspace"];
    if (workspace.is_object() || workspace.is_null()) {
      workspace["adoptExisting"] = false;
      workspace["files"] = std::move(files);
    } else {
      editable = false;
    }
  }
  return restored;
}

} // namespace

struct LegacyImport::State {
  State(const fs::path& path, std::pair<std::string, DestinationRevision> input, std::stop_token stop)
      : revision(std::move(input.second)), encoding(path, legacyDocument(input.first, stop), nullptr, true, stop) {}
  DestinationRevision revision;
  ProjectEncoding encoding;
};

LegacyImport::LegacyImport(const fs::path& source, std::stop_token stop) {
  checkStopped(stop);
  const auto path = locatedPath(source);
  state_ = std::make_shared<State>(path, WriterAccess::readLegacyInput(path, stop), stop);
}

const LegacyImportReport& LegacyImport::report() const noexcept { return state_->encoding.info; }

void LegacyImport::write(const fs::path& destination, std::span<const std::string_view> adoptedFiles,
                         std::stop_token stop) const {
  state_->encoding.write(destination, adoptedFiles, {}, &state_->revision, stop);
}

} // namespace ImGuiStudio::Isfs

namespace ImGuiStudio {

bool hasIsfsExtension(const std::filesystem::path& path) {
  return Isfs::lowerAscii(pathToUtf8(path.extension())) == ".isfs";
}

StudioProjectOpen openStudioProjectFile(const std::filesystem::path& path) {
  try {
    auto revision = std::make_unique<Isfs::Reader>(path);
    std::uint64_t remaining = Isfs::Detail::maxJsonBytes;
    for (const auto& section : revision->sections()) {
      if (Isfs::Detail::isKnown(section) && !section.key.starts_with("core.blob/"))
        Isfs::charge(section.raw, remaining);
    }
    Isfs::Detail::validateModel(*revision, Isfs::WriterAccess::projectId(*revision), {});
    const auto catalog = Isfs::readPayload(*revision, "core.catalog", {});
    bool editable = Isfs::editableDesign(*revision, catalog);
    auto restored = Isfs::studioProjection(*revision, catalog, editable);
    return {projectFromJson(restored), std::move(revision), editable};
  } catch (const Isfs::Error& error) {
    if (error.code() == Isfs::ErrorCode::NotIsfs && !hasIsfsExtension(path))
      return {loadProjectFile(path), nullptr, true};
    return {{std::nullopt, {}, error.what()}, nullptr, false};
  } catch (const std::exception& error) {
    return {{std::nullopt, {}, error.what()}, nullptr, false};
  }
}

std::unique_ptr<Isfs::Reader> saveStudioIsfsFile(const StudioProject& project,
    const std::filesystem::path& destination, Isfs::SaveOptions options,
    const std::filesystem::path& workspaceOrigin) {
  auto document = projectToJson(project);
  if (options.source) {
    if (options.intent == Isfs::SaveIntent::Update)
      Isfs::WriterAccess::requireCurrent(*options.source, destination, {});
    const auto catalog = Isfs::readPayload(*options.source, "core.catalog", {});
    bool editable = Isfs::editableDesign(*options.source, catalog);
    const auto restored = Isfs::studioProjection(*options.source, catalog, editable);
    Isfs::Detail::require(editable,
                         Isfs::ErrorCode::IncompatibleFeature, "This ISFS project can only be viewed in this version");
    if (options.intent == Isfs::SaveIntent::Update) {
      const auto base = projectFromJson(restored);
      if (base && projectToJson(*base.project) == document) {
        Isfs::WriterAccess::requireCurrent(*options.source, destination, {});
        return std::make_unique<Isfs::Reader>(destination);
      }
    }
  }
  const auto source = Isfs::locatedPath(workspaceOrigin.empty() ? destination : workspaceOrigin);
  Isfs::ProjectEncoding encoding(source, std::move(document), options.source, false, {});
  encoding.write(destination, {}, options, nullptr, {});
  return std::make_unique<Isfs::Reader>(destination);
}

} // namespace ImGuiStudio

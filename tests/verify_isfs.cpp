#include "imguistudio/project/isfs_reader.hpp"
#include "imguistudio/project/isfs_writer.hpp"
#include "imguistudio/project/isfs_migration.hpp"
#include "imguistudio/project/isfs_studio.hpp"
#include "../third_party/nlohmann/json.hpp"

#include <picosha2.h>

#include <algorithm>
#include <array>
#include <barrier>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <thread>
#include <utility>
#include <vector>

#ifdef ISFS_TEST_NATIVE_FAILURES
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
unsigned writesBeforeFailure = 0;
bool failDirectoryFlush = false;
const char* raceDestination = nullptr;
}

extern "C" ssize_t __real_write(int, const void*, std::size_t);
extern "C" int __real_fsync(int);

extern "C" ssize_t __wrap_write(int fd, const void* buffer, std::size_t bytes) {
  if (writesBeforeFailure && --writesBeforeFailure == 0) {
    errno = ENOSPC;
    return -1;
  }
  return __real_write(fd, buffer, bytes);
}

extern "C" int __wrap_fsync(int fd) {
  struct stat info {};
  if (::fstat(fd, &info) == 0) {
    if (S_ISDIR(info.st_mode) && failDirectoryFlush) {
      failDirectoryFlush = false;
      errno = EIO;
      return -1;
    }
    if (S_ISREG(info.st_mode) && raceDestination) {
      const int rival = ::open(std::exchange(raceDestination, nullptr), O_WRONLY | O_CREAT | O_EXCL, 0600);
      if (rival >= 0) {
        (void)__real_write(rival, "rival", 5);
        ::close(rival);
      }
    }
  }
  return __real_fsync(fd);
}
#endif

namespace fs = std::filesystem;
namespace Isfs = ImGuiStudio::Isfs;
using Isfs::ErrorCode;
using Json = nlohmann::json;

namespace {

void check(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

template<class Action>
void fails(const char* name, ErrorCode code, Action&& action) {
  try {
    action();
  } catch (const Isfs::Error& e) {
    if (code == e.code()) return;
    throw std::runtime_error(std::string(name) + ": unexpected error: " + e.what());
  }
  throw std::runtime_error(std::string(name) + ": expected failure");
}

std::string getFile(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  check(static_cast<bool>(file), "cannot read golden fixture");
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void writeFile(const fs::path& path, std::string_view bytes) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  file.close();
  check(static_cast<bool>(file), "cannot write temporary fixture");
}

class Temporary {
public:
  Temporary() {
    std::random_device random;
    const auto parent = fs::temp_directory_path();
    for (int attempt = 0; attempt < 32; ++attempt) {
      directory_ = parent / ("imgui-studio-isfs-test-" + std::to_string(random()));
      if (fs::create_directory(directory_)) return;
    }
    throw std::runtime_error("cannot create private test directory");
  }
  ~Temporary() {
    std::error_code ignored;
    for (auto item = additional_.rbegin(); item != additional_.rend(); ++item)
      fs::remove(*item, ignored);
    fs::remove(path(), ignored);
    auto lock = path();
    lock += ".lock";
    fs::remove(lock, ignored);
    fs::remove(directory_, ignored);
  }
  fs::path path() const { return directory_ / "case.ISFS"; }
  fs::path track(const fs::path& relative) {
    auto path = directory_ / relative;
    additional_.push_back(path);
    return path;
  }
  void write(std::string_view bytes) const { writeFile(path(), bytes); }
private:
  fs::path directory_;
  std::vector<fs::path> additional_;
};

std::string digest(std::string_view text) {
  return picosha2::hash256_hex_string(text.begin(), text.end());
}

void putLittle(std::string& bytes, std::size_t offset, std::uint64_t value, std::size_t width) {
  for (std::size_t i = 0; i < width; ++i) {
    bytes.at(offset + i) = static_cast<char>(value & 255);
    value >>= 8;
  }
}

void putHash(std::string& bytes, std::size_t offset, std::string_view input) {
  std::array<unsigned char, 32> hash{};
  picosha2::hash256(input.begin(), input.end(), hash.begin(), hash.end());
  for (std::size_t i = 0; i < hash.size(); ++i) bytes.at(offset + i) = static_cast<char>(hash[i]);
}

struct TestSection {
  std::string key;
  std::string content;
  bool required = true;
  unsigned schema = 1;
  unsigned codec = 0;
};

struct Pack {
  std::string header;
  std::vector<TestSection> sections{
    {"core.catalog", R"({"entries":[]})"},
    {"core.design", R"({"roots":[],"style":{}})"},
    {"core.meta", R"({"id":"00000000-0000-4000-8000-000000000001","name":"Demo"})"},
  };

  explicit Pack(const std::string& golden) : header(golden.substr(0, 128)) {}

  std::string file(const auto& mutateIndex) {
    std::sort(sections.begin(), sections.end(), [](const TestSection& a, const TestSection& b) {
      return a.key < b.key;
    });
    auto index = Json::array();
    std::string body;
    for (const auto& section : sections) {
      const auto size = section.content.size();
      index.push_back(Json{{"key", section.key}, {"required", section.required}, {"schema", section.schema},
        {"codec", section.codec}, {"offset", header.size() + body.size()}, {"stored", size}, {"raw", size},
        {"sha256", digest(section.content)}});
      body += section.content;
    }
    const std::string rawDirectory = mutateIndex(index);
    auto prefix = header;
    putLittle(prefix, 12, header.size(), 4);
    putLittle(prefix, 40, prefix.size() + body.size(), 8);
    putLittle(prefix, 48, rawDirectory.size(), 8);
    putLittle(prefix, 56, index.size(), 4);
    putHash(prefix, 64, rawDirectory);
    std::fill_n(prefix.begin() + 96, 32, '\0');
    putHash(prefix, 96, prefix);
    return prefix + body + rawDirectory;
  }

  std::string file() { return file([](const Json& index) { return index.dump(); }); }
};

void headerAndIndex(const Temporary& temp, const std::string& golden) {
  auto broken = [&](const char* name, ErrorCode code, const std::string& bytes) {
    temp.write(bytes);
    fails(name, code, [&] { Isfs::Reader open(temp.path()); });
  };
  broken("JSON is not ISFS", ErrorCode::NotIsfs, "{}");
  for (std::size_t size = 4; size < 128; ++size)
    broken("truncation", ErrorCode::InvalidHeader, golden.substr(0, size));
  broken("unexpected trailer", ErrorCode::InvalidDirectory, golden + " ");
  auto badHeader = golden;
  badHeader[63] ^= 1;
  broken("header checksum", ErrorCode::IntegrityFailure, badHeader);
  auto badIndex = golden;
  badIndex.back() ^= 1;
  broken("directory checksum", ErrorCode::IntegrityFailure, badIndex);

  Pack pack(golden);
  putLittle(pack.header, 8, 2, 2);
  broken("unknown major", ErrorCode::IncompatibleFeature, pack.file());
  putLittle(pack.header, 8, 1, 2);
  putLittle(pack.header, 10, 1, 2);
  putLittle(pack.header, 16, 1, 4);
  broken("unknown required flag", ErrorCode::IncompatibleFeature, pack.file());
  putLittle(pack.header, 16, 0, 4);
  pack.header.resize(131, 'a');
  temp.write(pack.file());
  {
    const Isfs::Reader open(temp.path());
    check(open.minorVersion() == 1 && open.readOnly() &&
      open.validateAll() == Isfs::Coverage::KnownSectionsOnly, "future minor or extended header");
  }

  Pack current(golden);
  auto changed = [&](const char* name, auto mutateIndex) {
    broken(name, ErrorCode::InvalidDirectory, current.file(mutateIndex));
  };
  changed("range overlap", [](Json& i) { i[1]["offset"] = 130; return i.dump(); });
  changed("offset overflow", [](Json& i) { i[0]["offset"] = UINT64_MAX; return i.dump(); });
  changed("narrowing schema", [](Json& i) { i[0]["schema"] = 65536; return i.dump(); });
  changed("size disagreement", [](Json& i) { i[0]["raw"] = 15; return i.dump(); });
  changed("required core", [](Json& i) { i[0]["required"] = false; return i.dump(); });
  changed("duplicate key", [](const Json& i) { return "[{\"codec\":0," + i.dump().substr(2); });
  changed("invalid unsigned integer", [](Json& i) { i[0]["offset"] = -0.0; return i.dump(); });
  changed("wrong entry count", [](const Json&) { return "[]"; });

  current.sections.push_back({"core.future/example", "future", true});
  broken("required future section", ErrorCode::IncompatibleFeature, current.file());
  const auto future = std::find_if(current.sections.begin(), current.sections.end(),
    [](const TestSection& section) { return section.key == "core.future/example"; });
  future->required = false;
  temp.write(current.file());
  {
    const Isfs::Reader open(temp.path());
    check(open.readOnly() && open.validateAll() == Isfs::Coverage::KnownSectionsOnly, "optional future section");
    fails("opaque section", ErrorCode::IncompatibleFeature, [&] { (void)open.readSection("core.future/example"); });
    const auto studio = ImGuiStudio::openStudioProjectFile(temp.path());
    check(studio.result && !studio.editable, "Studio must open understood data as read-only");
  }
  current.sections.erase(future);
  current.sections[0].codec = 1;
  broken("required unsupported codec", ErrorCode::IncompatibleFeature, current.file());
}

void validateModel(const Temporary& temp, const std::string& golden) {
  auto badSection = golden;
  badSection[133] ^= 1;
  temp.write(badSection);
  {
    const Isfs::Reader open(temp.path());
    check(open.readMetadata().name == "Demo", "metadata should not read a corrupt catalog");
    fails("late section checksum", ErrorCode::IntegrityFailure, [&] { (void)open.validateAll(); });
  }

  constexpr auto assetId = "00000000-0000-4000-8000-000000000002";
  constexpr auto windowId = "00000000-0000-4000-8000-000000000003";
  std::string bytes(300'000, static_cast<char>(0xe5));
  bytes.back() = '\0';
  const auto blobHash = digest(bytes);
  const auto blobKey = "core.blob/" + blobHash;
  Json asset = {{"id", assetId}, {"path", "assets/texture.bin"}, {"kind", "asset"},
                {"storage", {{"mode", "embedded"}, {"blob", blobHash}}}};
  Json window = {{"id", "old-id"}, {"type", "window"}, {"label", "Test"}, {"varName", "show_test"},
                 {"props", {{"assetId", assetId}}}};
  auto fixture = [&] {
    Pack pack(golden);
    pack.sections[0].content = Json{{"entries", Json::array({asset})}}.dump();
    pack.sections[1].content = Json{{"style", Json::object()}, {"roots", Json::array({windowId})}}.dump();
    pack.sections.push_back({blobKey, bytes});
    pack.sections.push_back({"core.window/" + std::string(windowId), window.dump()});
    return pack.file();
  };
  temp.write(fixture());
  {
    const Isfs::Reader open(temp.path());
    check(open.readSection(blobKey) == bytes && open.validateAll() == Isfs::Coverage::Complete,
          "window and multiblock binary must validate");
    std::stop_source stop;
    stop.request_stop();
    fails("cancel validation", ErrorCode::Cancelled, [&] { (void)open.validateAll(stop.get_token()); });
  }

  auto badModel = [&](const char* name, const std::string& content, ErrorCode code = ErrorCode::InvalidModel) {
    temp.write(content);
    const Isfs::Reader open(temp.path());
    fails(name, code, [&] { (void)open.validateAll(); });
  };
  asset["path"] = "../outside";
  badModel("parent traversal", fixture());
  asset["path"] = "dir/COM1.txt";
  badModel("portable path", fixture());
  asset["path"] = "resource.bin";
  asset["storage"]["blob"] = std::string(64, 'a');
  badModel("missing catalog blob", fixture());
  asset["storage"]["blob"] = blobHash;
  window["children"] = Json::array({{{"id", "old-id"}, {"type", "text"}, {"label", "Test"},
                                    {"varName", "child"}, {"props", Json::object()}}});
  badModel("duplicate node ID", fixture());

  Pack pack(golden);
  pack.sections[0].content = R"({"entries":[],"entries":[]})";
  badModel("JSON duplicate names", pack.file());
  pack.sections[0].content = R"({"entries":[],"value":18446744073709551616})";
  badModel("large integer", pack.file());
  pack.sections[0].content = "{\"entries\":[],\"data\":" + std::string(401, '[') + "0" +
    std::string(401, ']') + "}";
  badModel("deep JSON", pack.file(), ErrorCode::LimitExceeded);
}

void verifyWriter(const std::string& golden, const fs::path& fixture) {
  using namespace Isfs;
  const Temporary temp;
  constexpr std::string_view id = "00000000-0000-4000-8000-000000000001";
  const Reader input(fixture);
  const std::array sections{
    SectionWrite{"core.meta", std::nullopt},
    SectionWrite{"core.design", std::nullopt},
    SectionWrite{"core.catalog", std::nullopt},
  };
  const SaveOptions create{SaveIntent::Create, &input};
  check(save(temp.path(), id, sections, create) == SaveStatus::Committed, "exclusive ISFS creation");
  check(getFile(temp.path()) == golden, "writer must reproduce the independent golden file");
  fails("existing name", ErrorCode::Conflict, [&] { (void)save(temp.path(), id, sections, create); });

  auto changed = sections;
  changed[0].bytes = R"({"id":"00000000-0000-4000-8000-000000000001","name":"Updated"})";
  {
    const Reader baseline(temp.path());
    const SaveOptions update{SaveIntent::Update, &baseline};
    const auto stamp = fs::last_write_time(temp.path());
    check(save(temp.path(), id, sections, update) == SaveStatus::Unchanged &&
      fs::last_write_time(temp.path()) == stamp && getFile(temp.path()) == golden,
      "a no-op save must keep the original bytes and timestamp");

    auto invalid = changed;
    invalid[1].bytes = R"({"roots":["00000000-0000-4000-8000-000000000003"],"style":{}})";
    fails("validation before commit", ErrorCode::InvalidModel,
          [&] { (void)save(temp.path(), id, invalid, update); });
    check(getFile(temp.path()) == golden, "failed save must keep the original");
    std::stop_source stop;
    stop.request_stop();
    fails("cancel save", ErrorCode::Cancelled,
          [&] { (void)save(temp.path(), id, changed, update, stop.get_token()); });
    check(getFile(temp.path()) == golden, "cancelled save must keep the original");

    check(save(temp.path(), id, changed, update) == SaveStatus::Committed, "update with an open reader");
    fails("stale ISFS handle", ErrorCode::Conflict, [&] { (void)save(temp.path(), id, sections, update); });
  }
  {
    const Reader current(temp.path());
    check(current.validateAll() == Coverage::Complete && current.readMetadata().name == "Updated",
          "updated ISFS revision must reopen and validate");
  }

  temp.write("reviewed content");
  const DestinationRevision reviewed(temp.path());
  temp.write("changed after review");
  fails("stale overwrite confirmation", ErrorCode::Conflict,
        [&] { (void)save(temp.path(), id, sections, {SaveIntent::Replace, &input, &reviewed}); });
  check(getFile(temp.path()) == "changed after review", "stale overwrite must preserve the current file");
  const DestinationRevision accepted(temp.path());
  check(save(temp.path(), id, sections, {SaveIntent::Replace, &input, &accepted}) == SaveStatus::Committed,
        "explicit replacement of an ordinary file");
  check(getFile(temp.path()) == golden, "replacement contents");
  for (const auto& file : fs::directory_iterator(temp.path().parent_path()))
    check(file.path().extension() != ".tmp", "staging files must be removed");

  const Temporary competing;
  const auto catalog = input.readSection("core.catalog");
  const auto design = input.readSection("core.design");
  const auto metadata = input.readSection("core.meta");
  const std::array independent{
    SectionWrite{"core.meta", metadata}, SectionWrite{"core.catalog", catalog}, SectionWrite{"core.design", design}};
  std::barrier start(2);
  std::array<int, 2> results{};
  auto writer = [&](std::size_t i) {
    start.arrive_and_wait();
    try {
      results[i] = save(competing.path(), id, independent) == SaveStatus::Committed ? 1 : -1;
    } catch (const Error& error) {
      results[i] = error.code() == ErrorCode::Busy || error.code() == ErrorCode::Conflict ? 0 : -1;
    } catch (...) {
      results[i] = -1;
    }
  };
  std::jthread first(writer, 0);
  std::jthread second(writer, 1);
  first.join();
  second.join();
  std::sort(results.begin(), results.end());
  check(results == std::array{0, 1} && getFile(competing.path()) == golden,
        "competing writers must publish at most one new revision");

#ifdef ISFS_TEST_NATIVE_FAILURES
  const Temporary race;
  const auto racePath = race.path();
  raceDestination = racePath.c_str();
  fails("late destination collision", ErrorCode::Conflict, [&] { (void)save(racePath, id, independent); });
  check(getFile(racePath) == "rival", "no-replace publication must keep an unrelated racing file");

  const Reader current(temp.path());
  const SaveOptions update{SaveIntent::Update, &current};
  writesBeforeFailure = 2;
  fails("disk full during staging", ErrorCode::NoSpace, [&] { (void)save(temp.path(), id, changed, update); });
  check(getFile(temp.path()) == golden, "disk full must preserve original project");
  for (const auto& file : fs::directory_iterator(temp.path().parent_path()))
    check(file.path().extension() != ".tmp", "disk full must clean up owned staging files");

  failDirectoryFlush = true;
  fails("directory sync after publication", ErrorCode::CommitUncertain,
        [&] { (void)save(temp.path(), id, changed, update); });
  const Reader after(temp.path());
  check(after.validateAll() == Coverage::Complete && after.readMetadata().name == "Updated",
        "directory flush failure must leave a readable published revision");
#endif
}

void verifyMigration(const fs::path& fixtures, const fs::path& examples) {
  using namespace Isfs;
  const auto migrate = [](const fs::path& fixture) {
    Temporary temp;
    const auto json = temp.track("legacy.json");
    const auto original = getFile(fixture);
    writeFile(json, original);
    const LegacyImport prepared(json);
    const auto output = temp.track("legacy.isfs");
    (void)temp.track("legacy.isfs.lock");
    const auto& suggested = prepared.report().suggestedDestination;
    check(suggested.filename() == output.filename() && fs::equivalent(suggested.parent_path(), output.parent_path()),
          "migration should propose a sibling");
    prepared.write(output);
    const Reader reader(output);
    check(reader.validateAll() == Coverage::Complete && reader.readMetadata().id == prepared.report().projectId,
          "migration must produce a valid container");
    check(getFile(json) == original, "migration must preserve the original JSON bytes");
    return prepared.report().embeddedImages;
  };

  for (auto file : {"all_widgets.json", "blank.json", "debug_console.json", "render_settings.json",
                    "scene_inspector.json"})
    (void)migrate(fixtures / file);
  for (auto file : {"barra-de-titulo.json", "barra-y-lienzo-libre.json", "estado-y-progreso.json"})
    (void)migrate(examples / file);
  check(migrate(examples / "vulkan-imagenes.json") == 2, "embedded PNG and JPEG should migrate");

  Temporary temp;
  const auto json = temp.track("source.json");
  const auto output = temp.track("source.isfs");
  (void)temp.track("source.isfs.lock");
  const auto cpp = temp.track("listed.cpp");
  const auto selectedFile = temp.track("select.cpp");
  const auto ignoredFile = temp.track("ignore.cpp");
  writeFile(cpp, "int original;");
  writeFile(selectedFile, "int selected;");
  writeFile(ignoredFile, "int ignored;");
  auto hidden = temp.track("source.json.imguistudio");
  fs::create_directory(hidden);
  const auto history = temp.track("source.json.imguistudio/history.json");
  writeFile(history, "original history");

  auto doc = Json::parse(getFile(examples / "vulkan-imagenes.json"));
  auto& images = doc.at("nodes").at(0).at("children");
  auto& firstImage = images.at(1).at("props");
  auto& secondImage = images.at(2).at("props");
  secondImage.at("imageAsset") = firstImage.at("imageAsset");
  secondImage.at("imageAsset")["note"] = "Different metadata, same bytes";
  const auto& asset = firstImage.at("imageAsset");
  const auto oldWindowId = doc.at("nodes").at(0).at("id");
  doc["studioWorkspace"] = {{"device", "phone"}, {"adoptExisting", true}, {"files", {"listed.cpp", "missing.cpp"}},
                           {"custom", {{"future", "preserve"}}}};
  doc["customRoot"] = {{"schema", 2}};
  doc["buildConfig"] = {{"nativeCpp", {{"toolVersion", "unchanged"}}}};
  doc["projectFont"] = "local_font";
  const std::string sourceText = "\xef\xbb\xbf" + doc.dump(2) + "\r\n";
  writeFile(json, sourceText);
  const LegacyImport prepared(json);
  const auto& report = prepared.report();
  check(report.embeddedImages == 2 && report.uniqueImageBlobs == 1 && report.usedDynamicWorkspace &&
    report.listedFiles.size() == 2 && report.listedFiles[0].available && !report.listedFiles[1].available,
    "migration preview must report images and missing workspace files");
  check(report.discoveredFiles == std::vector<std::string>{"ignore.cpp", "select.cpp"} &&
    !report.inventoryIncomplete, "inventory must skip the original, listed files, and history");
  const std::array<std::string_view, 1> selected{"select.cpp"};
  const std::array<std::string_view, 1> unlisted{"unlisted.cpp"};
  fails("unreviewed inventory file", ErrorCode::InvalidModel, [&] { prepared.write(output, unlisted); });
  const Temporary anotherFolder;
  fails("implicit project relocation", ErrorCode::MissingReference,
        [&] { prepared.write(anotherFolder.path(), selected); });
  prepared.write(output, selected);
  check(getFile(json) == sourceText && getFile(history) == "original history" && getFile(cpp) == "int original;",
        "legacy project, history and referenced source must stay unchanged");

  const Reader migrated(output);
  check(migrated.validateAll() == Coverage::Complete, "migrated project with workspace");
  const auto read = [&](std::string_view key) { return Json::parse(migrated.readSection(key)); };
  const auto catalog = read("core.catalog").at("entries");
  check(catalog.size() == 5, "catalog must contain two assets, two listed files and one selected file");
  const auto assets = [&](std::size_t index) { return catalog.at(index).at("storage").at("blob"); };
  const auto blob = assets(0).get<std::string>();
  check(assets(1) == blob && read("core.design").at("device") == "phone" &&
    read("core.design").at("projectFont") == "local_font" &&
    read("core.build").at("legacyBuildConfig") == doc.at("buildConfig"),
    "shared blob, font, device and build metadata must migrate");
  check(catalog.at(1).at("properties").at("note") == "Different metadata, same bytes" &&
    !catalog.at(0).at("properties").contains("data") && !asset.at("data").get<std::string>().empty(),
    "embedded assets must keep individual metadata");
  std::vector<std::string> tracks;
  for (const auto& entry : catalog)
    if (entry.at("storage").at("mode") == "relative") tracks.push_back(entry.at("path").get<std::string>());
  check(tracks == std::vector<std::string>{"listed.cpp", "missing.cpp", "select.cpp"},
        "relative references must carry through the selected inventory");
  const auto key = "core.window/" + read("core.design").at("roots").at(0).get<std::string>();
  check(read(key).at("id") == oldWindowId && read("core.legacy").at("unmapped").at("customRoot") == doc.at("customRoot") &&
    read("core.legacy").at("unmapped").at("studioWorkspace").at("custom") == doc.at("studioWorkspace").at("custom"),
    "legacy IDs and unknown fields must survive migration");
  {
    const auto expectedRoots = read("core.design").at("roots");
    auto session = ImGuiStudio::openStudioProjectFile(output);
    check(session.result && session.revision && session.editable, "migrated ISFS must open for editing");
    const auto before = fs::last_write_time(output);
    (void)ImGuiStudio::saveStudioIsfsFile(*session.result.project, output,
      {SaveIntent::Update, session.revision.get()}, output);
    check(fs::last_write_time(output) == before, "opening and saving without edits keeps the timestamp");
    session.result.project->name = "Updated ISFS";
    const auto revision = ImGuiStudio::saveStudioIsfsFile(*session.result.project, output,
      {SaveIntent::Update, session.revision.get()}, output);
    check(revision->readMetadata().id == report.projectId && revision->readMetadata().name == "Updated ISFS",
          "editor update must keep the original project UUID");
    const auto savedDesign = Json::parse(revision->readSection("core.design"));
    const auto savedCatalog = Json::parse(revision->readSection("core.catalog"));
    check(savedDesign.at("roots") == expectedRoots &&
          savedCatalog.at("entries") == catalog, "editor update must retain window and resource identities");
  }
  fails("migration destination already exists", ErrorCode::Conflict,
        [&] { prepared.write(output, selected); });

  const auto later = temp.track("retry.isfs");
  writeFile(json, sourceText + " ");
  fails("migration preview invalidated by source change", ErrorCode::Conflict,
        [&] { prepared.write(later, selected); });
  check(!fs::exists(later), "stale preview must not create a destination");
  doc["studioWorkspace"]["files"] = {"../outside.cpp"};
  writeFile(json, doc.dump());
  fails("nonportable legacy reference", ErrorCode::InvalidModel, [&] { LegacyImport rejected(json); });
  doc["studioWorkspace"]["files"] = Json::array();
  firstImage["assetId"] = "old-meaning";
  writeFile(json, doc.dump());
  fails("legacy reserved-key collision", ErrorCode::InvalidModel, [&] { LegacyImport rejected(json); });
  firstImage.erase("assetId");
  firstImage.at("imageAsset")["data"] = "broken";
  writeFile(json, doc.dump());
  fails("legacy invalid image", ErrorCode::InvalidModel, [&] { LegacyImport rejected(json); });
  writeFile(json, R"({"name":"one","name":"two","style":{},"nodes":[]})");
  fails("duplicate JSON keys during migration", ErrorCode::InvalidModel, [&] { LegacyImport rejected(json); });
}

} // namespace

int main(int argc, char** argv) {
  try {
    if (argc == 4 && std::string_view(argv[1]) == "--migration") {
      verifyMigration(fs::path(argv[2]), fs::path(argv[3]));
      return 0;
    }
    check(argc == 2 || (argc == 3 && std::string_view(argv[2]) == "--writer"),
          "expected a golden fixture path and optional --writer");
    const auto fixture = fs::path(argv[1]);
    const auto golden = getFile(fixture);
    check(golden.size() == 731 && digest(golden) ==
      "841c9a362d5991ad2fd1903efe58e7016010219df5dcc22fd597b49d6b9149c8", "golden fixture changed");
    if (argc == 3) {
      verifyWriter(golden, fixture);
      return 0;
    }
    const Isfs::Reader open(fixture);
    const auto info = open.readMetadata();
    check(open.minorVersion() == 0 && !open.readOnly() && open.sections().size() == 3 &&
      info.id == "00000000-0000-4000-8000-000000000001" && info.name == "Demo" &&
      open.validateAll() == Isfs::Coverage::Complete, "minimal ISFS fixture");
    const Temporary temp;
    headerAndIndex(temp, golden);
    validateModel(temp, golden);
    std::stop_source stop;
    stop.request_stop();
    fails("cancel open", ErrorCode::Cancelled, [&] { Isfs::Reader reader(fixture, stop.get_token()); });
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}

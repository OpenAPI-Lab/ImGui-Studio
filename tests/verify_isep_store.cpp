#include "compiler.hpp"
#include "imguistudio/export/studio_codegen.hpp"
#include "imguistudio/project/isfs_studio.hpp"
#include "imguistudio/project/studio_document_edit.hpp"
#include "store.hpp"
#include "native.hpp"
#include "store_io.hpp"
#include "imguistudio/project/studio_project_fonts.hpp"
#include "imguistudio/export/studio_cpp_export.hpp"
#include "imguistudio/widgets/studio_image_data.hpp"
#include "studio_isep_widget.hpp"
#include "studio_isep_generator.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#ifndef _WIN32
#include <sys/wait.h>
#endif

using namespace ImGuiStudio::Isep;
namespace fs = std::filesystem;
namespace {
const char* step="initialize";
void expect(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}
template <class Function> void reject(Code code, Function use) {
  try {
    use();
  } catch (const Error &failure) {
    if (failure.code == code)
      return;
    throw;
  }
  throw std::runtime_error("Unexpected transaction success");
}
void text(const fs::path &path, std::string_view data) {
  std::ofstream file(path, std::ios::binary);
  file.write(data.data(), data.size());
  expect(bool(file), "Write test file");
}
struct Fixture {
  fs::path folder;
  bool preserve;
  explicit Fixture(fs::path location, bool keep = false) : folder(std::move(location)), preserve(keep) {
    fs::create_directory(folder);
  }
  ~Fixture() {
    if (preserve)
      return;
    try {
      if (folder.parent_path() == fs::current_path() &&
          folder.filename().string().starts_with("verify-store-") &&
          !fs::is_symlink(fs::symlink_status(folder)))
        fs::remove_all(folder);
    } catch (...) {
    }
  }
};
Json request(const Json &info, const Json &model, const fs::path &output) {
  auto publisher = model.at("publisher").at("id");
  return {{"studio", "2.0.0-alpha"},
          {"os", "linux"},
          {"arch", "x86-64"},
          {"packages", Json::array({{{"file", output.filename().string()},
                                     {"manifestSha256", info.at("manifestSha256")},
                                     {"origin", "local"},
                                     {"channel", "stable"},
                                     {"allowUnsigned", true}}})},
          {"roots", Json::array({{{"publisherId", publisher},
                                  {"id", model.at("id")},
                                  {"versionRange", model.at("version")},
                                  {"role", "design"}}})}};
}
void verifyCategories(const fs::path &fixture, const fs::path &fontPath, const fs::path &exportFixture, bool resourcesOnly = false) {
  Fixture temp(fs::current_path() / ("verify-store-" + StoreIo::nonce()));
  Reader reference(fixture);
  const auto base = Json::parse(reference.inspection().manifest);
  Json files = Json::array();
  for (size_t i = 0; i < reference.members().size(); ++i) {
    const auto data = reference.read(i);
    auto source = "input-" + std::to_string(i);
    text(temp.folder / source, std::string(data.begin(), data.end()));
    files.push_back({{"source", source}, {"path", reference.members()[i].path},
                     {"group", i == 3 ? "d" : i == 1 ? "a" : "c"}});
  }
  const auto font = readAuthoring(fontPath);
  const auto license = readAuthoring(fontPath.parent_path() / "OFL.txt");
  text(temp.folder / "font", font);
  text(temp.folder / "ofl", license);
  const auto widget = base.at("contributions").at(0);
  if (resourcesOnly || exportFixture.empty()) {
    using namespace ImGuiStudio;
    step = "functional resources";
    auto model = base;
    model["type"] = "extension";
    model["version"] = "7.2.0";
    model["capabilities"] = Json::array();
    model["contributions"] = Json::array();
    files.erase(3);
    files[1]["source"] = "font";
    files[1]["group"] = "font-data";
    model["fileSets"].push_back({{"id","font-data"},{"role","asset"},{"ranges",Json::array()}});
    model["thirdParty"].push_back({{"name","Inter"},{"version","4.1"},{"origin","Local Inter distribution"},
        {"fileSetIds",{"font-data"}},
        {"license",{{"expression","OFL-1.1"},{"texts",{"Inter-OFL.txt"}},{"notices",Json::array()}}}});
    files.push_back({{"source","ofl"},{"path","Inter-OFL.txt"},{"group","c"}});
    auto addFile = [&](std::string path, const char *group) {
      files.push_back({{"source",path},{"path",path},{"group",group}});
    };
    auto add = [&](std::string id, std::string adapter, Json resources, Json options) {
      auto contribution = widget;
      contribution["id"] = contribution["type"] = id;
      contribution["descriptor"] = id + ".json";
      contribution["activation"] = {{"mode","data"},{"reload","immediate"}};
      contribution["capabilities"] = Json::array();
      if (id == "font")
        contribution["fileSetIds"].push_back("font-data");
      model["contributions"].push_back(std::move(contribution));
      text(temp.folder / (id + ".json"), canonicalAuthoring(Json{
          {"label",id}, {"adapterId",adapter}, {"resources",resources}, {"options",options}}.dump()));
      addFile(id + ".json","d");
    };
    auto project = createDefaultProject("ISEP source");
    project.source = {{"studioWorkspace", {{"adoptExisting", true}, {"files", {"ignored.txt"}}}}};
    project.canvas.width = 970;
    auto image = createDefaultNode(WidgetType::Image);
    image.id = "sample-image";
    project.nodes.front().children.push_back(image);
    (void)saveStudioIsfsFile(project,temp.folder/"initial.isfs");
    addFile("initial.isfs","a");
    const auto png = ImageData::decode(
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR4nGP43W/8HwAHAwK9pNLNEwAAAABJRU5ErkJggg==");
    expect(ImageData::dimensions(png).width == 1, "Packaged PNG fixture");
    text(temp.folder/"image.png",png);
    addFile("image.png","a");
    text(temp.folder/"diamond.json",R"(["00100","01110","11111","01110","00100"])");
    addFile("diamond.json","a");
    add("font","studio.project_font",{{"font",files[1].at("path")}},{{"family","Inter"},{"style","Regular"}});
    add("theme","studio.custom_palette",Json::object(),
        {{"workspace",0x102541},{"panel",0x1b304d},{"surface",0x2d4568},{"border",0x49668c},
         {"accent",0xfeb75a},{"text",0xf5fafb},{"secondary",0xc0ccd9},{"focus",0xf0b869},{"light",false}});
    add("icon","studio.icon_map",{{"diamond","diamond.json"}},Json::object());
    add("template","studio.project_template",{{"project","initial.isfs"},{"image.sample-image","image.png"}},
        Json::object());
    add("workspace","studio.workspace_layout",Json::object(),
        {{"widgets",true},{"hierarchy",true},{"inspector",false},{"code",false},{"canvasOnly",false},
         {"leftWidth",350},{"inspectorWidth",310},{"hierarchyHeight",200},{"codeHeight",0}});
    const auto package = temp.folder/"resources.isep";
    assemble({{"manifest",model},{"files",files},{"redistributionReviewed",true}},temp.folder,package,{});
    Reader(package).verifyAll();
    Store resources(temp.folder/"resources-profile");
    auto installed = planLocalPackage(resources,package,"2.0.0-alpha","linux","x86-64");
    auto trust = resources.localTrust();
    trust.studio = "2.0.0-alpha";
    trust.os = "linux";
    trust.architecture = "x86-64";
    trust.localManifests.insert(installed.selection.at("packages").at(0).at("manifestSha256"));
    resources.commit(installed,installed.confirmation,trust);
    const auto selection = resources.inspect();
    const auto key = selection.packages.begin().key();
    const auto theme = resources.preset(key,"theme",selection.generation,trust);
    expect(theme.at("options").at("workspace") == 0x102541, "External palette roles");
    expect(resources.preset(key,"workspace",selection.generation,trust).at("options").at("leftWidth") == 350,
           "External workspace dimensions");
    {
      auto icons = resources.acquireContribution({selection.generation,key,"icon","design"},trust);
      std::string grid;
      icons.verifyResource("diamond",[&](Bytes part) { grid.append(part.begin(),part.end()); });
      expect(Json::parse(grid).size() == 5, "External icon resource");
      auto initial = resources.acquireContribution({selection.generation,key,"template","design"},trust);
      std::string document;
      initial.verifyResource("project",[&](Bytes part) { document.append(part.begin(),part.end()); });
      expect(document == readAuthoring(temp.folder/"initial.isfs"), "External project resource");
    }
    const auto payload = resources.projectFont(key,"font",selection.generation,trust);
    expect(payload.embeddingReviewAvailable && projectFontEmbeddingFlags(payload.bytes) == 0u,
           "Package font is eligible for embedding review");
    ProjectFontAsset fontAsset{"test_isep_font",payload.label,payload.bytes,payload.notice,false,false,0};
    project.projectFontId = fontAsset.id;
    expect(!generateCppBundle(project,CppRenderer::OpenGL,std::nullopt,&fontAsset).files.contains("studio_project_font.cpp"),
           "Font without authorization was exported");
    fontAsset.distributionConfirmed = true;
    expect(generateCppBundle(project,CppRenderer::OpenGL,std::nullopt,&fontAsset).files.at("LICENSE.project-font.txt") ==
               payload.notice, "Authorized font or license missing");
    if (resourcesOnly) {
      fs::copy_file(package,exportFixture);
      return;
    }
    // Restore the original independent fixture inputs for the category and graph suites.
    files = Json::array();
    for (size_t n = 0; n < reference.members().size(); ++n)
      files.push_back({{"source","input-" + std::to_string(n)}, {"path",reference.members()[n].path},
                       {"group",n == 3 ? "d" : n == 1 ? "a" : "c"}});
  }
  const std::vector<std::string> types{"widget", "extension", "font", "theme", "icon", "template",
      "workspace", "backend", "language", "target", "sdk", "tool", "toolchain"};
  auto generate = [&](std::vector<std::string> members, std::string version, bool invalid = false,
                      const std::function<void(Json &)> &customize = {},
                      const Signer *signer = nullptr) {
    auto m = base;
    auto input = files;
    m["type"] = members.size() == 1 ? members.front() : "extension";
    m["version"] = version;
    m["contributions"] = Json::array();
    m["capabilities"] = Json::array();
    if (std::ranges::find(members, "font") != members.end()) {
      input[0]["source"] = "ofl";
      input[1]["source"] = "font";
      m["license"]["expression"] = "OFL-1.1";
    }
    bool hasWidget = false;
    for (const auto &type : members) {
      auto component = widget;
      if (type == "widget") {
        hasWidget = true;
        m["capabilities"] = widget.at("capabilities");
      } else {
        component["id"] = type;
        component["type"] = type;
        component["activation"] = {{"mode","data"},{"reload","immediate"}};
        component["capabilities"] = Json::array();
        component["descriptor"] = type + ".json";
        component["optional"] = members.size() > 1 && type == "icon";
        if (component.at("optional") == true) {
          component["requirements"]["features"] = {"lab.optional.missing"};
          component["fileSetIds"] = {"optional-icon"};
          m["fileSets"].push_back({{"id","optional-icon"},{"role","descriptor"},{"ranges",Json::array()}});
        }
        Json resources = Json::object(), options = Json::object();
        if (type == "font") {
          resources["font"] = invalid ? "logo.png" : input[1].at("path");
          options = {{"family","Inter"},{"style","Regular"}};
        }
        std::string adapter = type == "font" ? "studio.project_font" : "lab.unavailable";
        if (type == "theme") { adapter = "studio.palette"; options = {{"palette","ocean"}}; }
        if (type == "workspace") { adapter = "studio.designer_layout"; options = {{"widgets",true},{"hierarchy",true},{"inspector",false},{"code",false}}; }
        if (type == "template") { adapter = "studio.canvas_template"; options = {{"width",960},{"height",540},{"addWindow",true}}; }
        Json descriptor{{"label",type},{"adapterId",adapter},
                        {"options",options},{"resources",resources}};
        text(temp.folder / (type + ".json"), canonicalAuthoring(descriptor.dump()));
        input.push_back({{"source", type + ".json"}, {"path", type + ".json"}, {"group", component.at("optional") == true ? "optional-icon" : "d"}});
      }
      m["contributions"].push_back(std::move(component));
    }
    if (!hasWidget) input.erase(3);
    if (customize)
      customize(m);
    auto path = temp.folder / (members.front() + "-" + version + (members.size() > 1 ? "-mixed" : "") +
                               (invalid ? "-bad" : "") + ".isep");
    assemble({{"manifest",m},{"files",input},{"redistributionReviewed",true}}, temp.folder, path, {}, signer);
    Reader(path).verifyAll();
    return path;
  };
  auto lifecycle = [&](const std::vector<std::string> &members) {
    step = members.size() == 1 ? "category lifecycle" : "composite lifecycle";
    Store profile(temp.folder / ("profile-" + members.front() + (members.size() > 1 ? "-mixed" : "")));
    auto install = [&](std::string version) {
      auto file = generate(members, version);
      auto plan = planLocalPackage(profile, file, "2.0.0-alpha", "windows", "x86-64");
      auto trust = profile.localTrust();
      const auto pkg = plan.selection.at("packages").at(0);
      const auto digest = pkg.at("manifestSha256").get<std::string>();
      profile.approveLocalManifest(digest);
      trust.localManifests.insert(digest);
      const auto &report = plan.review.begin().value();
      expect(report.at("category") == (members.size() == 1 ? members.front() : "extension"), "Category");
      expect(report.at("adapters").size() == members.size(), "All contributions described");
      for (const auto &row : report.at("adapters")) {
        const auto type = row.at("type");
        const auto expected = type == "font" ? "project-font" : type == "widget" ? "widget" :
            type == "icon" && members.size() > 1 ? "not-selected" :
            type == "template" || type == "workspace" || type == "theme" ? "studio-preset" : "no-adapter";
        expect(row.at("status") == expected, "Adapter status");
      }
      profile.commit(plan, plan.confirmation, trust);
      return profile.inspect();
    };
    const auto initial = install("1.0.0");
    const auto current = install("1.1.0");
    const auto key = current.packages.begin().key();
    expect(initial.generation != current.generation && current.packages.begin().value().contains("prior"), "Update");
    auto use = profile.localTrust();
    use.studio = "2.0.0-alpha";
    use.os = "windows";
    use.architecture = "x86-64";
    if (std::ranges::find(members, "font") != members.end()) {
      auto payload = profile.projectFont(key, "font", current.generation, use);
      auto flags = ImGuiStudio::projectFontEmbeddingFlags(payload.bytes);
      expect(flags.has_value() && payload.bytes == font && payload.notice.starts_with(license), "Font consumer");
      ImGuiStudio::ProjectFontAsset asset{members.size() > 1 ? "isep_font_mixed" : "isep_font", payload.label, payload.bytes, payload.notice, false, false, *flags};
      expect(bool(ImGuiStudio::saveProjectFont(temp.folder,asset)), "Font persisted");
      expect(ImGuiStudio::loadProjectFont(temp.folder,asset.id).has_value(), "Font consumer reopen");
    }
    for (const auto &type : members)
      if (type == "template" || type == "workspace" || type == "theme") {
        auto preset = profile.preset(key,type,current.generation,use);
        expect(preset.at("type") == type && !preset.at("options").empty(), "Verified editor preset");
      }
    if (std::ranges::find(members, "widget") != members.end())
      expect(!profile.widgets(profile.localTrust()).empty(), "Widget consumer");
    profile.rollback(current.generation, profile.localTrust());
    profile.remove(key, profile.inspect().generation);
    expect(profile.inspect().packages.empty(), "Removal");
  };
  for (const auto &type : types) lifecycle({type});
  lifecycle({"widget","font","icon","theme","template","workspace","backend","sdk"});
  if (!exportFixture.empty())
    fs::copy_file(temp.folder/"widget-1.1.0-mixed.isep",exportFixture);
  step = "composite dependency transaction";
  {
    Store graph(temp.folder / "graph");
    const auto graphProfile = temp.folder / "graph";
    const auto publisher = base.at("publisher").at("id").get<std::string>();
    const auto rootId = base.at("id").get<std::string>();
    const std::string dependencyId = "org.example.graph-support";
    const auto rootKey = publisher + "/" + rootId;
    Signer signer;
    std::array<unsigned char, crypto_sign_SECRETKEYBYTES> secret{};
    expect(crypto_sign_keypair(signer.key.data(), secret.data()) == 0, "Create graph signing key");
    signer.sign = [&](Bytes data) {
      Signature signature{};
      expect(crypto_sign_detached(signature.data(), nullptr, data.data(), data.size(), secret.data()) == 0,
             "Sign graph dependency");
      return signature;
    };
    const auto dependencyPublisher = "dev-" + hex(digest(signer.key));
    const auto dependencyKey = dependencyPublisher + "/" + dependencyId;
    const std::string origin = "graph-test";
    Trust policy;
    policy.publishers.insert(dependencyPublisher);
    policy.studio = "2.0.0-alpha";
    policy.os = "linux";
    policy.architecture = "x86-64";
    policy.permissions = {"project.read@project"};
    auto variant = [](Json &manifest, const std::string &id) {
      manifest["variants"] = Json::array({{{"id", id}, {"role", "data"}, {"scope", "host"},
                                          {"os", "linux"}, {"arch", "x86-64"}, {"fileSetIds", {"d"}}}});
      manifest["contributions"][0]["variantIds"] = {id};
    };
    auto pairRequest = [&](std::string version, std::string suffix) {
      const auto support = generate({"theme"}, version, false, [&](Json &m) {
        m["id"] = dependencyId;
        m["publisher"]["id"] = dependencyPublisher;
        variant(m, "support-" + suffix);
      }, &signer);
      const auto composite = generate({"widget","font","icon"}, version, false, [&](Json &m) {
        variant(m, "root-" + suffix);
        m["dependencies"]["packages"].push_back(
            {{"publisherId", dependencyPublisher}, {"id", dependencyId},
             {"versionRange", version}, {"role", "design"}, {"optional", false}});
        m["contributions"][0]["permissions"].push_back(
            {{"id", "project.read"}, {"purpose", "Test explicit permission"},
             {"scope", "project"}, {"required", true}});
      });
      Reader rootReader(composite), supportReader(support);
      const auto rootDigest = hex(digest(StoreIo::bytes(rootReader.inspection().manifest)));
      const auto depDigest = hex(digest(StoreIo::bytes(supportReader.inspection().manifest)));
      auto input = request({{"manifestSha256", rootDigest}},
                           Json::parse(rootReader.inspection().manifest), composite);
      input["packages"].push_back(
          request({{"manifestSha256", depDigest}},
                  Json::parse(supportReader.inspection().manifest), support).at("packages").at(0));
      policy.localManifests.insert(rootDigest);
      auto &candidate = input["packages"].at(1);
      candidate["origin"] = origin;
      candidate["allowUnsigned"] = false;
      const auto transport = readAuthoring(support);
      policy.catalogTargets.push_back({origin, "stable",
          {transport.size(), hex(digest(StoreIo::bytes(transport))), depDigest,
           dependencyPublisher, dependencyId, version}});
      input["permissions"] = policy.permissions;
      return input;
    };
    const auto first = pairRequest("3.0.0", "a");
    const auto next = pairRequest("3.1.0", "b");
    sodium_memzero(secret.data(), secret.size());
    auto checkGraph = [&](const Selection &snapshot, const Json &source, std::string_view version,
                          std::string_view rootVariant, std::string_view supportVariant) {
      expect(!snapshot.safeMode && snapshot.packages.size() == 2, "Partial registry");
      auto checkPackage = [&](const std::string &key, const std::string &id, size_t input,
                              std::string_view cid, std::string_view expectedVariant) {
        const auto &active = snapshot.packages.at(key).at("active");
        const auto &expectedPublisher = input == 0 ? publisher : dependencyPublisher;
        expect(active.at("publisherId") == expectedPublisher && active.at("id") == id &&
                   active.at("version") == version &&
                   active.at("manifestSha256") == source.at("packages").at(input).at("manifestSha256") &&
                   active.at("record").at("contributions").at(cid).at("variants").at("design") ==
                       Json::array({expectedVariant}),
               "Selected graph identity, version, digest or variant");
      };
      checkPackage(rootKey, rootId, 0, widget.at("id").get<std::string>(), rootVariant);
      checkPackage(dependencyKey, dependencyId, 1, "theme", supportVariant);
      const auto &contributions = snapshot.packages.at(rootKey).at("active").at("record").at("contributions");
      expect(contributions.contains("font") && !contributions.contains("icon"), "Unsafe optional selection");
      const auto &members = snapshot.packages.at(rootKey).at("active").at("record").at("members");
      expect(std::ranges::none_of(members, [](const auto &entry) { return entry.at("path") == "icon.json"; }),
             "Omitted optional descriptor was extracted");
    };
    auto missing = first;
    missing["packages"].erase(1);
    reject(Code::DependencyConflict, [&] { graph.plan(missing, temp.folder, policy); });
    auto incompatible = missing;
    incompatible["packages"].push_back(next.at("packages").at(1));
    reject(Code::DependencyConflict, [&] { graph.plan(incompatible, temp.folder, policy); });
    auto denied = first;
    denied["permissions"] = Json::array();
    reject(Code::PermissionDenied, [&] { graph.plan(denied, temp.folder, policy); });
    auto deniedPolicy = policy;
    deniedPolicy.permissions.clear();
    reject(Code::PermissionDenied, [&] { graph.plan(first, temp.folder, deniedPolicy); });
    const auto initial = graph.plan(first, temp.folder, policy);
    graph.commit(initial, initial.confirmation, policy);
    const auto before = graph.inspect();
    checkGraph(before, first, "3.0.0", "root-a", "support-a");
    const auto change = graph.plan(next, temp.folder, policy);
    const auto widgetId = widget.at("id").get<std::string>();
    {
      const auto active = graph.acquireContribution({before.generation, rootKey, widgetId, "design"}, policy);
      expect(active.selection().at("variants") == Json::array({"root-a"}) &&
                 active.adapter().at("offered") == Json::array({"widget"}), "Exact widget lease");
      auto deniedUse = policy;
      deniedUse.permissions.clear();
      reject(Code::PermissionDenied, [&] {
        graph.acquireContribution({before.generation, rootKey, widgetId, "design"}, deniedUse);
      });
      auto otherOs = policy;
      otherOs.os = "windows";
      reject(Code::UnsupportedVariant, [&] {
        graph.acquireContribution({before.generation, rootKey, widgetId, "design"}, otherOs);
      });
      reject(Code::UnsupportedVariant, [&] {
        graph.acquireContribution({before.generation, rootKey, widgetId, "build"}, policy);
      });
      reject(Code::InUse, [&] { graph.commit(change, change.confirmation, policy); });
      reject(Code::InUse, [&] { graph.remove(rootKey, before.generation); });
      reject(Code::InUse, [&] { graph.rollback(before.generation, policy); });
    }
    const auto materialized = temp.folder / "graph-user-font.ttf";
    {
      const auto active = graph.acquireContribution({before.generation, rootKey, "font", "design"}, policy);
      std::string stream;
      active.verifyResource("font", [&](Bytes data) {
        stream.append(data.begin(), data.end());
      });
      expect(stream == font, "Selected resource stream");
      reject(Code::UnsupportedVariant, [&] { active.verifyResource("logo", [](Bytes) {}); });
      text(materialized, stream);
    }
    auto objectCount = [&] {
      size_t count = 0;
      for (const auto &entry : fs::directory_iterator(graphProfile))
        count += entry.path().filename().string().starts_with("object-");
      return count;
    };
    auto interrupt = [&](Progress checkpoint, Code reported) {
#ifdef _WIN32
      reject(reported, [&] {
        graph.commit(change, change.confirmation, policy, {}, {}, [&](Progress point) {
          if (point == checkpoint)
            throw Error(reported, "Interrupted composite publication");
        });
      });
#else
      (void)reported;
      const auto child = ::fork();
      expect(child >= 0, "Cannot start composite transaction child");
      if (child == 0) {
        try {
          graph.commit(change, change.confirmation, policy, {}, {}, [&](Progress point) {
            if (point == checkpoint)
              ::_exit(75);
          });
        } catch (...) {
          ::_exit(1);
        }
        ::_exit(2);
      }
      int status = 0;
      expect(::waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 75,
             "Composite child failed before the interruption checkpoint");
#endif
    };
    interrupt(Progress::BeforeSwap, Code::Cancelled);
    const auto interrupted = Store(graphProfile).inspect();
    expect(interrupted.generation == before.generation && objectCount() == 4,
           "Pre-swap interruption did not leave the expected residual objects");
    checkGraph(interrupted, first, "3.0.0", "root-a", "support-a");
    reject(Code::Cancelled, [&] {
      graph.commit(change, change.confirmation, policy, {}, {}, [&](Progress point) {
        if (point == Progress::Prepared) {
          expect(objectCount() == 2, "Abandoned objects were not reconciled");
          throw Error(Code::Cancelled, "After reconciliation");
        }
      });
    });
    interrupt(Progress::AfterSwap, Code::CommitUncertain);
    Store reopened(graphProfile);
    const auto published = reopened.inspect();
    checkGraph(published, next, "3.1.0", "root-b", "support-b");
    reject(Code::StoreConflict, [&] {
      reopened.acquireContribution({before.generation, rootKey, widgetId, "design"}, policy);
    });
    reopened.rollback(published.generation, policy);
    const auto rolledBack = reopened.inspect();
    expect(rolledBack.generation != before.generation && rolledBack.generation != published.generation,
           "Rollback must publish a new generation");
    checkGraph(rolledBack, first, "3.0.0", "root-a", "support-a");
    expect(readAuthoring(materialized) == font, "Rollback changed materialized user resource");
    reopened.rememberCatalogRevocations(origin, dependencyPublisher,
        {next.at("packages").at(1).at("manifestSha256").get<std::string>()});
    reject(Code::Revoked, [&] { reopened.rollback(rolledBack.generation, policy); });
    reject(Code::Revoked, [&] { reopened.plan(next, temp.folder, policy); });
    checkGraph(reopened.inspect(), first, "3.0.0", "root-a", "support-a");
  }
  step = "signed build variant isolation";
  {
    auto manifest = base;
    auto sourceFiles = files;
    sourceFiles.erase(3);
    manifest["type"] = "sdk";
    manifest["capabilities"] = Json::array();
    Signer signer;
    std::array<unsigned char, crypto_sign_SECRETKEYBYTES> secret{};
    crypto_sign_keypair(signer.key.data(), secret.data());
    signer.sign = [&](Bytes bytes) {
      Signature signature{};
      crypto_sign_detached(signature.data(), nullptr, bytes.data(), bytes.size(), secret.data());
      return signature;
    };
    manifest["publisher"]["id"] = "dev-" + hex(digest(signer.key));
    auto sdk = widget;
    sdk["id"] = sdk["type"] = "sdk";
    sdk["activation"] = {{"mode","build-input"},{"reload","deferred"}};
    sdk["descriptor"] = "sdk.json";
    sdk["capabilities"] = Json::array();
    sdk["variantIds"] = {"lib-arm","lib-x64"};
    manifest["contributions"] = Json::array({sdk});
    text(temp.folder/"sdk.json", canonicalAuthoring(Json{
      {"label","SDK"},{"adapterId","lab.sdk"},{"resources",Json::object()},{"options",Json::object()}
    }.dump()));
    sourceFiles.push_back({{"source","sdk.json"},{"path","sdk.json"},{"group","d"}});
    for (auto [id, arch] : {std::pair{"lib-arm","arm64"},std::pair{"lib-x64","x86-64"}}) {
      manifest["fileSets"].push_back({{"id",id},{"role","library"},{"ranges",Json::array()}});
      manifest["variants"].push_back({{"id",id},{"role","build-library"},{"scope","export"},
                                       {"os","linux"},{"arch",arch},{"fileSetIds",{id}}});
      const auto name=std::string(id)+".a";
      text(temp.folder/name, "!<arch>\n");
      sourceFiles.push_back({{"source",name},{"path",name},{"group",id}});
    }
    const auto path=temp.folder/"sdk-build.isep";
    const auto recipe=Json{{"manifest",manifest},{"files",sourceFiles},{"redistributionReviewed",true}};
    reject(Code::UnsupportedVariant,[&]{assemble(recipe,temp.folder,path,{});});
    auto receipt=assemble(recipe,temp.folder,path,{},&signer);
    sodium_memzero(secret.data(),secret.size());
    Reader(path).verifyAll();
    Store deployment(temp.folder/"sdk-build");
    auto plan=request(receipt,manifest,path);
    plan["roots"][0]["role"]="export";
    plan["targetOs"]="linux";
    plan["targetArch"]="x86";
    Trust policy;
    policy.publishers.insert(manifest.at("publisher").at("id").get<std::string>());
    reject(Code::UnsupportedVariant,[&]{deployment.plan(plan,temp.folder,policy);});
    plan["targetArch"]="arm64";
    auto reviewed=deployment.plan(plan,temp.folder,policy);
    deployment.commit(reviewed,reviewed.confirmation,policy);
    const auto installed = deployment.inspect();
    auto members=installed.packages.begin().value().at("active").at("record").at("members");
    expect(std::ranges::any_of(members,[](const auto &row){return row.at("path")=="lib-arm.a";}) &&
             std::ranges::none_of(members,[](const auto &row){return row.at("path")=="lib-x64.a";}),
           "Only the resolved export architecture was extracted");
  }
  step = "out-of-scope adapter resource";
  Store invalid(temp.folder / "invalid");
  const auto bad = generate({"font"}, "1.2.0", true);
  reject(Code::InvalidManifest, [&] { planLocalPackage(invalid,bad,"2.0.0-alpha","windows","x86-64"); });
  std::cout << "13 category lifecycles, composite, adapters and resource boundary verified\n";
}
void verifyDesktop(const fs::path &golden,const fs::path &inputs,std::string os,
                   const fs::path &compiler,const fs::path &published) {
  using namespace ImGuiStudio;
  step = "prepare desktop contributions";
  Fixture temp(fs::current_path()/("verify-store-" + StoreIo::nonce()));
  Reader fixture(golden);
  auto manifest = Json::parse(fixture.inspection().manifest);
  const auto base = manifest.at("contributions").at(0);
  Signer signer;
  std::array<unsigned char,crypto_sign_SECRETKEYBYTES> secret{};
  expect(crypto_sign_keypair(signer.key.data(),secret.data()) == 0,"Fixture signing key");
  signer.sign = [&](Bytes bytes) {
    Signature result{};
    expect(crypto_sign_detached(result.data(),nullptr,bytes.data(),bytes.size(),secret.data()) == 0,"Fixture signature");
    return result;
  };
  const auto publisher = "dev-" + hex(digest(signer.key));
  manifest["id"] = "org.example.desktop";
  manifest["version"] = "7.3.0";
  manifest["publisher"]["id"] = publisher;
  manifest["type"] = "extension";
  manifest["capabilities"] = Json::array();
  manifest["contributions"] = Json::array();
  manifest["variants"] = Json::array();
  manifest["fileSets"] = Json::array();
  auto files = Json::array();
  auto group = [&](const char *id,const char *role) {
    manifest["fileSets"].push_back({{"id",id},{"role",role},{"ranges",Json::array()}});
  };
  group("common","common");
  group("desc","descriptor");
  group("backend","source");
  group("headers","header");
  group("static","library");
  group("tools","executable");
  auto write = [&](const std::string &name,const std::string &bytes,const char *group) {
    text(temp.folder/name,bytes);
    files.push_back({{"path",name},{"source",name},{"group",group}});
  };
  for (const auto &role : {std::string("logo")}) {
    const auto path = manifest.at(role).get<std::string>();
    const auto member = std::ranges::find(fixture.members(),path,&Member::path);
    expect(member != fixture.members().end(),"Fixture logo");
    const auto data = fixture.read(member - fixture.members().begin());
    write(path,std::string(data.begin(),data.end()),"common");
  }
  manifest["license"]["texts"] = {"LICENSE.txt"};
  manifest["license"]["notices"] = Json::array();
  write("LICENSE.txt",readAuthoring(inputs/"LICENSE.txt"),"common");
  manifest["thirdParty"] = Json::array();
  const auto program = os == "windows" ? "probe.exe" : "probe";
  write("backend.cpp",readAuthoring(inputs/"backend.cpp"),"backend");
  write("sdk.h",readAuthoring(inputs/"sdk.h"),"headers");
  write("sdk.a",readAuthoring(inputs/"sdk.a"),"static");
  write(program,readAuthoring(inputs/program),"tools");
  manifest["variants"].push_back({{"id","backend-host"},{"role","data"},{"scope","export"},
      {"os","any"},{"arch","any"},{"fileSetIds",{"backend"}}});
  manifest["variants"].push_back({{"id","sdk-host"},{"role","build-library"},{"scope","export"},
      {"os",os},{"arch","x86-64"},{"fileSetIds",{"static"}},{"linkKind","static"},{"target","desktop-cpp"}});
  // This foreign variant deliberately points to a separately inventoried group.
  group("static-other","library");
  write("sdk-foreign.a","!<arch>\n","static-other");
  manifest["variants"].push_back({{"id","sdk-other"},{"role","build-library"},{"scope","export"},
      {"os",os},{"arch","arm64"},{"fileSetIds",{"static-other"}},{"linkKind","static"},{"target","desktop-cpp"}});
  manifest["variants"].push_back({{"id","tool-host"},{"role","tool"},{"scope","execution"},
      {"os",os},{"arch","x86-64"},{"fileSetIds",{"tools"}},{"entry",program}});
  auto add = [&](std::string id,std::string type,std::string adapter,Json resources,Json options,
                 Json groups,Json variants) {
    auto value = base;
    value["id"] = id;
    value["type"] = type;
    value["descriptor"] = id + ".json";
    value["activation"] = {{"mode",type == "tool" ? "external-tool" : "build-input"},{"reload","deferred"}};
    value["capabilities"] = Json::array();
    value["fileSetIds"] = groups;
    value["fileSetIds"].push_back("desc");
    value["variantIds"] = variants;
    if (type == "tool" || type == "toolchain")
      value["permissions"].push_back({{"id","tool.execute"},{"scope","profile"},
          {"required",true},{"purpose","Invoke the explicitly selected package tool"}});
    if (type == "target") value["dependencies"]["packages"].push_back({{"publisherId",publisher},
          {"id","org.example.desktop"},{"contributionId","sdk"},{"versionRange","7.3.0"},
          {"role","build"},{"optional",false}});
    manifest["contributions"].push_back(std::move(value));
    write(id + ".json",canonicalAuthoring(Json{{"label",id},{"adapterId",adapter},
          {"resources",resources},{"options",options}}.dump()),"desc");
  };
  const Json empty = Json::array();
  add("backend","backend","studio.cpp_backend",{{"source.backend-host","backend.cpp"}},
      {{"renderer","opengl"},{"imgui","1.91.5"}},empty,{"backend-host"});
  add("sdk","sdk","studio.cpp_static_sdk",
      {{"header.isep_math.h","sdk.h"},{"library.sdk-host","sdk.a"},{"library.sdk-other","sdk-foreign.a"}},
      Json::object(),{"headers"},{"sdk-host","sdk-other"});
  add("target","target","studio.desktop_target",Json::object(),
      {{"kind","desktop-cpp"},{"configuration","Release"}},empty,empty);
  const auto compilerVersion = readAuthoring(inputs/"compiler-version.txt");
  const auto linkerVersion = readAuthoring(inputs/"linker-version.txt");
  add("toolchain","toolchain","studio.local_gnu_toolchain",Json::object(),
      {{"compilerVersion",compilerVersion},{"linkerVersion",linkerVersion}},empty,empty);
  for (const auto action : {"ok","error","wait","wrong-version"})
    add(action,"tool","studio.command_tool",{{"program.tool-host",program}},
        {{"versionOutput",std::string_view(action) == "wrong-version" ? "unexpected" : "ISEP probe 1"},
         {"arguments",{action}}},empty,{"tool-host"});
  const auto file = temp.folder/"desktop.isep";
  assemble({{"manifest",manifest},{"files",files},{"redistributionReviewed",true}},temp.folder,file,{},&signer);
  sodium_memzero(secret.data(),secret.size());
  Reader(file).verifyAll();

  step = "install and acquire desktop inputs";
  Store store(temp.folder/"profile");
  const auto plan = planLocalPackage(store,file,"2.0.0-alpha",os,"x86-64");
  const auto packageKey = plan.review.begin().key();
  auto trust = store.localTrust();
  trust.studio = "2.0.0-alpha";
  trust.os = os;
  trust.architecture = "x86-64";
  trust.localManifests.insert(plan.selection.at("packages").at(0).at("manifestSha256"));
  reject(Code::PermissionDenied,[&] { store.commit(plan,plan.confirmation,trust); });
  trust.permissions.insert("tool.execute@profile");
  store.commit(plan,plan.confirmation,trust);
  const auto initial = store.inspect();
  const auto &artifact = initial.packages.at(packageKey).at("active");
  expect(std::ranges::none_of(artifact.at("record").at("members"),
              [](const auto &member) { return member.at("path") == "sdk-foreign.a"; }),
         "Unselected SDK library was extracted");
  auto pin = [&](std::string_view id) {
    return pinBuildInput(store.acquireContribution({initial.generation,packageKey,id,"build",os,"x86-64","desktop-cpp"},trust));
  };
  Json refs = Json::object();
  for (const auto name : {"backend","sdk","target","toolchain"}) refs[name] = pin(name);
  BuildSettings settings;
  settings.compiler = pathToUtf8(compiler);
  settings.imguiSource = pathToUtf8(inputs);
  std::atomic<bool> cancel{false};
  {
    auto prepared = resolveDesktopInputs(store,refs,"build",settings,trust,cancel);
    expect(prepared.settings.configuration == "Release" && !prepared.settings.linker.empty() &&
               prepared.identities.at("target").at("dependencies").empty(),
           "Desktop profile or compiler/linker version");
    const auto project = createDefaultProject("ISEP desktop");
    const auto bundle = desktopBundle(project,prepared,std::nullopt,nullptr);
    expect(bundle.files.contains("isep-backend.cpp") && bundle.files.contains("isep_math.h") &&
               bundle.files.at("isep-sdk.a") == readAuthoring(inputs/"sdk.a") &&
               bundle.files.contains("ISEP-sdk-license-1.txt"),
           "Desktop adapter did not supply files and licensing");
    reject(Code::InUse,[&] { store.remove(packageKey,initial.generation); });
    auto stale = refs;
    stale["sdk"]["manifestSha256"] = std::string(64,'0');
    reject(Code::StoreConflict,[&] { resolveDesktopInputs(store,stale,"export",settings,trust,cancel); });
    auto incorrect = trust;
    incorrect.architecture = "arm64";
    reject(Code::UnsupportedVariant,[&] {
      acquireBuildInput(store,refs.at("sdk"),initial.generation,"export",incorrect);
    });
  }

  step = "run packaged tool and exercise failure, version and cancellation";
  const auto toolRoot = temp.folder/"profile";
  auto run = [&](std::string_view id) { return usePackagedTool(store,pin(id),toolRoot,trust,cancel); };
  const auto success = run("ok");
  expect(success.exitCode == 0 && success.output.find("argument: ok") != std::string::npos,"Explicit tool output");
  expect(run("error").exitCode == 7,"Tool error exit code");
  reject(Code::UnsupportedVariant,[&] { run("wrong-version"); });
  const auto waitPin = pin("wait");
  {
    std::jthread stop([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(450));
      cancel.store(true);
    });
    reject(Code::Cancelled,[&] { usePackagedTool(store,waitPin,toolRoot,trust,cancel); });
  }
  expect(std::ranges::none_of(fs::directory_iterator(toolRoot),[](const auto &entry) {
    return entry.path().filename().string().starts_with("tool-run-");
  }),"Tool process staging was left behind");
  step = "revocation blocks a held build input";
  Store catalog(temp.folder/"catalog-build");
  const auto packageBytes = readAuthoring(file);
  const auto manifestDigest = plan.selection.at("packages").at(0).at("manifestSha256").get<std::string>();
  const CatalogSelection receipt{"desktop-test","stable",{packageBytes.size(),
      hex(digest(StoreIo::bytes(packageBytes))),manifestDigest,publisher,"org.example.desktop","7.3.0"}};
  auto authenticated = trust;
  authenticated.catalogTargets.push_back(receipt);
  authenticated.approvedCatalogArtifacts.emplace(receipt.origin,publisher,manifestDigest);
  const auto fromCatalog = planLocalPackage(catalog,file,"2.0.0-alpha",os,"x86-64",{},&receipt);
  catalog.commit(fromCatalog,fromCatalog.confirmation,authenticated);
  const auto installed = catalog.inspect();
  const auto leased = catalog.acquireContribution({installed.generation,packageKey,"sdk","build",os,"x86-64","desktop-cpp"},
                                                   authenticated);
  catalog.rememberCatalogRevocations(receipt.origin,publisher,{manifestDigest});
  reject(Code::Revoked,[&] { leased.verifyAuthorized(); });
  reject(Code::Revoked,[&] { leased.readResource("library",4 * MiB); });
  if (!published.empty()) fs::copy_file(file,published);
  std::cout << "Desktop Build and export selection, SDK variants, GNU requirements, tool output and cancellation verified\n";
}

void verifyExtensionDrafts(const fs::path &first,const fs::path &second,std::string os,bool longPaths) {
  using namespace ImGuiStudio;
  step = "private action and generator regression";
  Fixture temp(fs::current_path()/("verify-store-" + StoreIo::nonce()),longPaths);
  auto workspace = temp.folder;
  if (longPaths) {
    while (workspace.native().size() < 310)
      workspace /= std::string(48,'g');
    fs::create_directories(workspace);
  }
  const auto root = workspace/"profile";
  Store store(root);
  Trust trust;
  trust.studio = "2.0.0-alpha";
  trust.os = os;
  trust.architecture = "x86-64";
  trust.features = {"studio.action.v1","studio.generator.v1"};
  trust.permissions = {"native.execute@profile","tool.execute@profile","project.read@project"};
  std::string key;
  auto install = [&](const fs::path &artifact) {
    step = "install signed action and generator fixture";
    auto plan = planLocalPackage(store,artifact,trust.studio,os,trust.architecture);
    const auto id = plan.selection.at("packages").at(0).at("manifestSha256").get<std::string>();
    trust.localManifests.insert(id);
    const auto signer = plan.review.begin().value().at("signedBy").get<std::string>();
    trust.nativeKeys.insert(signer);
    auto missing = trust;
    missing.permissions.erase("project.read@project");
    reject(Code::PermissionDenied,[&] { store.commit(plan,plan.confirmation,missing); });
    store.commit(plan,plan.confirmation,trust);
    key = plan.review.begin().key();
    return store.inspect().generation;
  };
  const auto initial = install(first);
  const auto invoke = [&](std::string_view generation) {
    return store.invokeAction({generation,key,"status","design"},trust);
  };
  if (!longPaths) {
    expect(invoke(initial) == "Action revision 1","Signed SDK action execution");
    expect(invoke(initial) == "Action revision 1","Action can be activated again after retiring");
    const auto updated = install(second);
    expect(invoke(updated) == "Action revision 2","Action updated in the same process");
    reject(Code::StoreConflict,[&] { invoke(initial); });
    store.rollback(updated,trust);
  }
  const auto current = store.inspect().generation;
  if (!longPaths)
    expect(invoke(current) == "Action revision 1","Action rollback restored previous implementation");

  auto project = createDefaultProject("Third-party generator proof");
  project.source["studioPrivate"] = "never sent";
  std::atomic<bool> cancelled{false};
  for (const auto mode : {"interpreted","compiled"}) {
    step = "acquire generator";
    auto lease = store.acquireContribution({current,key,mode,"build",os,"x86-64","desktop-cpp"},trust);
    const auto pin = pinBuildInput(lease);
    const auto source = workspace/mode;
    std::string output;
    step = "generate and build";
    auto built = produceGeneratorOutput(store,pin,trust,root,project,workspace,source,true,cancelled,output);
    expect(readAuthoring(source/"asset.bin") == std::string("\x01\x02\x7f",3),"Binary resource round trip");
    expect((std::string_view(mode) == "compiled") == fs::is_regular_file(source/"main.bc"),"Generator driver compile phase");
    step = "run generated program";
    const auto run = runGeneratorOutput(store,pin,trust,root,built,cancelled);
    expect(run.exitCode == 0 && run.output.find("Generated project: Third-party generator proof") != std::string::npos,
           "External language execution from generated project data");
    const auto exported = workspace/(std::string(mode)+"-export");
    auto written = produceGeneratorOutput(store,pin,trust,root,project,workspace,exported,false,cancelled,output);
    expect(fs::is_regular_file(exported/written.entry) && fs::is_regular_file(exported/"isep-generator-license-1.txt") &&
               !fs::exists(exported/"main.bc"),"Portable multi-file export and notices");
    text(source/built.entry,"different bytes");
    reject(Code::IntegrityFailure,[&] { runGeneratorOutput(store,pin,trust,root,built,cancelled); });
  }
  if (longPaths) {
    std::cout << "Windows interpreted and compiled generators, Build, Run, export and tamper rejection verified "
              << "with a workspace of " << workspace.native().size() << " characters\n";
    return;
  }
  reject(Code::UnsafePath,[] { parseGeneratorOutput(
      R"({"entry":"../private","files":[{"name":"../private","text":"x"}],"protocol":1})",false); });
  reject(Code::InvalidManifest,[] { parseGeneratorOutput(
      R"({"entry":"a","files":[{"name":"a","text":"x"},{"name":"a","hex":"00"}],"protocol":1})",false); });
  reject(Code::InvalidManifest,[] { parseGeneratorOutput(
      R"({"entry":"a","files":[{"name":"a","text":"x"}],"protocol":2})",false); });
  auto denied = trust;
  denied.permissions.erase("project.read@project");
  reject(Code::PermissionDenied,[&] {
    store.acquireContribution({current,key,"interpreted","build",os,"x86-64","desktop-cpp"},denied);
  });

  step = "revoked action and generator";
  Store catalog(temp.folder/"catalog");
  auto data = readAuthoring(first);
  Reader reader(first);
  const auto manifest = Json::parse(reader.inspection().manifest);
  const auto publisher = manifest.at("publisher").at("id").get<std::string>();
  const auto digestOfManifest = hex(digest(StoreIo::bytes(reader.inspection().manifest)));
  const CatalogSelection receipt{"action-test","stable",{data.size(),hex(digest(StoreIo::bytes(data))),
      digestOfManifest,publisher,"org.example.action-generator","1.0.0"}};
  auto authorized = trust;
  authorized.catalogTargets.push_back(receipt);
  authorized.approvedCatalogArtifacts.emplace(receipt.origin,publisher,digestOfManifest);
  auto catalogPlan = planLocalPackage(catalog,first,trust.studio,os,trust.architecture,{},&receipt);
  catalog.commit(catalogPlan,catalogPlan.confirmation,authorized);
  auto remote = catalog.inspect();
  expect(catalog.invokeAction({remote.generation,key,"status","design"},authorized) == "Action revision 1",
         "Authenticated action works from catalog");
  catalog.rememberCatalogRevocations(receipt.origin,publisher,{digestOfManifest});
  reject(Code::Revoked,[&] { catalog.invokeAction({remote.generation,key,"status","design"},authorized); });
  reject(Code::Revoked,[&] {
    catalog.acquireContribution({remote.generation,key,"compiled","build",os,"x86-64","desktop-cpp"},authorized);
  });
  std::cout << "SDK action activate, retire, update and rollback; external generation, compile, run, export and revocation verified\n";
}

void verifyAcceptance(const std::vector<fs::path> &packages, bool longPaths) {
  using namespace ImGuiStudio;
  // Retain the manually requested long-path profile as acceptance evidence.
  Fixture temp(fs::current_path()/("verify-store-" + StoreIo::nonce()),longPaths);
  auto root = temp.folder;
  auto inputs = packages;
  if (longPaths) {
    step = "prepare long paths";
    while (root.native().size() < 310)
      root /= std::string(48, 'p');
    fs::create_directories(root);
    for (size_t index = 0; index < inputs.size(); ++index) {
      auto copy = root / (std::to_string(index) + "-" + inputs[index].filename().string());
      fs::copy_file(inputs[index],copy);
      inputs[index] = std::move(copy);
    }
  }
  step = "initialize integrated profile";
  const auto profile = root/"profile";
  Store store(profile);
  Trust trust;
  trust.studio = "2.0.0-alpha";
  trust.os = "windows";
  trust.architecture = "x86-64";
  trust.features = {"studio.action.v1","studio.generator.v1"};
  trust.permissions = {"native.execute@profile","native.execute@project","host.widget.draw@instance",
                       "host.widget.input@instance","tool.execute@profile","project.read@project"};
  using Clock = std::chrono::steady_clock;
  const auto sample = [longPaths](std::string_view label, Clock::time_point start) {
    if (longPaths)
      std::cout << label << ' ' << std::chrono::duration<double,std::milli>(Clock::now()-start).count()
                << " ms" << std::endl;
  };
  auto install = [&](const fs::path &package) {
    step = "integrated Marketplace install";
    auto start = Clock::now();
    const auto plan = planLocalPackage(store,package,trust.studio,trust.os,trust.architecture);
    sample("plan",start);
    Reader source(package);
    const auto manifest = Json::parse(source.inspection().manifest);
    const auto id = manifest.at("publisher").at("id").get<std::string>() + "/" +
                    manifest.at("id").get<std::string>();
    const auto digestValue = hex(digest(StoreIo::bytes(source.inspection().manifest)));
    trust.localManifests.insert(digestValue);
    if (!source.inspection().signer.empty()) trust.nativeKeys.insert(source.inspection().signer);
    start = Clock::now();
    store.commit(plan,plan.confirmation,trust);
    sample("commit",start);
    store.approveLocalManifest(digestValue,source.inspection().signer);
    return id;
  };
  const auto legacy = install(inputs.at(0));
  const auto native = install(inputs.at(1));
  const auto desktop = install(inputs.at(2));
  const auto extensions = install(inputs.at(3));
  const auto widgets = store.widgets(trust);
  const auto declarative = std::ranges::find_if(widgets,[](const auto &w) { return !w.native && w.cppExport; });
  const auto module = std::ranges::find_if(widgets,[](const auto &w) { return w.native && w.cppExport; });
  expect(declarative != widgets.end() && module != widgets.end(),"Both widgets remain visible with all consumers installed");
  const auto snapshot = store.inspect();
  {
    const auto start = Clock::now();
    const auto lease = store.prepareNative(module->reference,trust,snapshot.generation);
    lease->activate();
    sample("prepare and activate",start);
    expect(lease->active(module->reference),"Published widget ABI still activates");
    reject(Code::InUse,[&] { store.remove(native,snapshot.generation); });
  }
  step = "integrated independent consumers";
  expect(store.invokeAction({snapshot.generation,extensions,"status","design"},trust) == "Action revision 1",
         "ABI 1.2 action coexists with ABI 1.0 widget");
  auto input = [&](const std::string &package,std::string_view cid,std::string_view role,std::string_view target) {
    return store.acquireContribution({snapshot.generation,package,cid,role,trust.os,trust.architecture,target},trust);
  };
  {
    const auto sdk = input(desktop,"sdk","export","desktop-cpp");
    const auto driver = input(extensions,"interpreted","build","");
    expect(sdk.readResource("library",4 * MiB).starts_with("!<arch>\n") &&
               driver.adapter().at("status") == "generator","Build and export roles survive other installs");
  }
  auto project = createDefaultProject("Independent user project");
  const auto design = root/"independent.isfs";
  (void)saveStudioIsfsFile(project,design);
  const auto saved = readAuthoring(design);
  expect(install(inputs.at(4)) == legacy,"Resource update preserves package identity");
  const auto upgraded = store.inspect();
  expect(upgraded.packages.size() == 4 &&
         store.preset(legacy,"theme",upgraded.generation,trust).at("adapterId") == "studio.custom_palette",
         "Visual resource compound works with desktop, native and language packages present");
  expect(store.widget(declarative->reference,trust).has_value(),"Retained widget reference still resolves");
  step = "reopen and roll back integrated profile";
  Store reopened(profile);
  expect(reopened.inspect().generation == upgraded.generation,"Update persists across profile reopen");
  auto start = Clock::now();
  reopened.rollback(upgraded.generation,trust);
  sample("rollback",start);
  const auto restored = reopened.inspect();
  expect(restored.packages.size() == 4 && reopened.widget(declarative->reference,trust).has_value() &&
         readAuthoring(design) == saved,"Rollback leaves the complete profile and user ISFS intact");
  step = "remove inactive native package";
  start = Clock::now();
  reopened.remove(native,restored.generation);
  sample("remove",start);
  expect(!reopened.inspect().packages.contains(native) && !reopened.widget(module->reference,trust) &&
         readAuthoring(design) == saved,"Removal after retiring the module preserves the user ISFS");
  std::cout << "Integrated profile, five saved packages, ABI coexistence, rollback and removal verified";
  if (longPaths)
    std::cout << " with a profile path of " << profile.native().size() << " characters\n"
              << "Evidence directory: " << pathToUtf8(temp.folder);
  std::cout << std::endl;
}

} // namespace

int main(int argc, char **argv) try {
  if (argc == 7 && (std::string_view(argv[1]) == "--acceptance" ||
                   std::string_view(argv[1]) == "--acceptance-long-paths")) {
    std::vector<fs::path> packages;
    for (int i=2; i<argc; ++i) packages.push_back(utf8Path(argv[i]));
    verifyAcceptance(packages,std::string_view(argv[1]) == "--acceptance-long-paths");
    return 0;
  }
  if (argc == 5 && (std::string_view(argv[1]) == "--extensions" ||
                   std::string_view(argv[1]) == "--extensions-long-paths")) {
    verifyExtensionDrafts(utf8Path(argv[2]),utf8Path(argv[3]),argv[4],
                          std::string_view(argv[1]) == "--extensions-long-paths");
    return 0;
  }
  if ((argc == 6 || argc == 7) && std::string_view(argv[1]) == "--desktop") {
    verifyDesktop(utf8Path(argv[2]),utf8Path(argv[3]),argv[4],utf8Path(argv[5]),
                  argc == 7 ? utf8Path(argv[6]) : fs::path{});
    return 0;
  }
  if (argc == 5 && std::string_view(argv[1]) == "--resources") {
    verifyCategories(utf8Path(argv[2]),utf8Path(argv[3]),utf8Path(argv[4]),true);
    return 0;
  }
  if ((argc == 4 || argc == 5) && std::string_view(argv[1]) == "--categories") {
    verifyCategories(utf8Path(argv[2]),utf8Path(argv[3]), argc == 5 ? utf8Path(argv[4]) : fs::path{});
    return 0;
  }
  if (argc == 4 || argc == 5) {
    // Test-only bridge. The parent holds the receipt directly from the trusted helper.
    auto artifact = fs::absolute(utf8Path(argv[2]));
    auto receipt = canonicalInput(utf8Path(argv[3]));
    CatalogArtifact expected{receipt.at("length"), receipt.at("sha256"),
      receipt.at("manifestSha256"), receipt.at("publisherId"), receipt.at("id"), receipt.at("version")};
    const auto origin = receipt.at("sourceId").get<std::string>();
    const auto channel = receipt.at("channel").get<std::string>();
    Fixture temp(fs::current_path() / ("verify-store-" + StoreIo::nonce()));
    Store store(temp.folder / "bridge");
    Reader reader(artifact, {}, {}, expected);
    auto req = request(receipt, Json::parse(reader.inspection().manifest), artifact);
    req["channels"] = {channel};
    auto &row = req.at("packages")[0];
    row["origin"] = origin;
    row["channel"] = channel;
    row["allowUnsigned"] = false;
    CatalogSelection choice{origin, channel, expected};
    store.approveCatalogArtifact(choice);
    auto trust = store.localTrust();
    trust.catalogTargets.push_back(choice);
    const auto plan = store.plan(req,artifact.parent_path(),trust);
    store.commit(plan,plan.confirmation,trust);
    Store offlineStore(temp.folder / "bridge");
    trust = offlineStore.localTrust();
    expect(offlineStore.widgets(trust).size() == 1, "Catalog package unavailable offline");
    std::cout << "Catalog package installed and available offline\n";
    if (argc == 5) {
      auto policy = canonicalInput(utf8Path(argv[4]));
      expect(policy.at("sourceId") == origin &&
                 policy.at("restrictions").at("publisherId") == expected.publisherId &&
                 policy.at("restrictions").at("channel") == channel, "Restrictions source mismatch");
      std::set<std::string> digests;
      for (const auto &item : policy.at("restrictions").at("entries"))
        digests.insert(item.at("digest").get<std::string>());
      const auto installed = offlineStore.inspect();
      const auto key = installed.packages.begin().key();
      auto runtime = trust;
      runtime.studio = "2.0.0-alpha";
      runtime.os = "linux";
      runtime.architecture = "x86-64";
      const auto cid = offlineStore.widgets(trust).at(0).reference.at("contributionId").get<std::string>();
      {
        const auto held = offlineStore.acquireContribution({installed.generation,key,cid,"design"},runtime);
        expect(held.selection().at("manifestSha256") == expected.manifestSha256, "Exact catalog contribution");
      }
      step = "persist catalog restriction";
      store.rememberCatalogRevocations(origin, expected.publisherId, digests);
      Store reopened(temp.folder / "bridge");
      step = "read persisted catalog restriction";
      auto offline = reopened.localTrust();
      step = "apply persisted catalog restriction";
      expect(reopened.widgets(offline).empty(), "Durable catalog restriction ignored");
      expect(reopened.widgets(trust).empty(), "Stale trust bypassed saved revocation");
      expect(!reopened.inspect().packages.empty(), "Revocation removed the package");
      reject(Code::Revoked, [&] {
        reopened.acquireContribution({installed.generation,key,cid,"design"},runtime);
      });
      reject(Code::Revoked, [&] { reopened.approveCatalogArtifact(choice); });
      std::cout << "Authenticated restriction persisted and blocked offline activation\n";
    }
    return 0;
  }
  if (argc != 2)
    return 2;
  Fixture temp(fs::current_path() / ("verify-store-" + StoreIo::nonce()));
  auto profile = temp.folder / "profile";
  Store store(profile);
  Reader golden(utf8Path(argv[1]));
  auto model = Json::parse(golden.inspection().manifest);
  auto files = Json::array();
  for (size_t i = 0; i < golden.members().size(); ++i) {
    auto &member = golden.members()[i];
    auto data = golden.read(i);
    std::string_view raw(data.empty() ? "" : reinterpret_cast<const char *>(data.data()), data.size());
    auto file = "input-" + std::to_string(i);
    text(temp.folder / file, raw);
    files.push_back({{"path", member.path}, {"source", file}, {"group", i == 3 ? "d" : i == 1 ? "a" : "c"}});
  }
  auto descriptor = canonicalInput(temp.folder / "input-3");
  descriptor["export"].push_back(
      {{"target", "cpp"}, {"recipe", "imgui.slider_float"}, {"variantIds", Json::array()}});
  text(temp.folder / "input-3", canonicalAuthoring(descriptor.dump()));
  auto build = [&](std::string version) {
    model["version"] = version;
    auto output = temp.folder / (version + ".isep");
    auto report = assemble({{"manifest", model}, {"files", files}, {"redistributionReviewed", true}},
                           temp.folder, output, {});
    auto req = request(report, model, output);
    return std::make_pair(report.at("manifestSha256").get<std::string>(), req);
  };
  const auto [one, first] = build("1.0.0");
  const auto [two, second] = build("1.1.0");
  const auto [three, third] = build("1.2.0");
  step="multi-package installation";
  {
    Store multi(temp.folder / "multi");
    auto firstPath = temp.folder / "1.0.0.isep";
    auto firstLocal = planLocalPackage(multi, firstPath, "2.0.0-alpha", "linux", "x86-64");
    Trust local;
    local.localManifests = {one};
    multi.commit(firstLocal, firstLocal.confirmation, local);
    multi.approveLocalManifest(one);
    const auto original = model;
    model["id"] = "org.example.dependent";
    auto dependency=first.at("roots")[0];
    dependency["optional"]=false;
    model["dependencies"]["packages"].push_back(dependency);
    auto [dependentHash, unused] = build("2.0.0");
    auto combined = planLocalPackage(multi, temp.folder / "2.0.0.isep", "2.0.0-alpha", "linux", "x86-64");
    local.localManifests.insert(dependentHash);
    multi.commit(combined, combined.confirmation, local);
    auto installed = multi.inspect();
    expect(installed.packages.size() == 2, "Multi-package plan lost dependency");
    auto key =
        original.at("publisher").at("id").get<std::string>() + "/" + original.at("id").get<std::string>();
    reject(Code::DependencyConflict, [&] { multi.remove(key, installed.generation); });
    model = original;
  }
  {
    Store signedProfile(temp.folder / "signed");
    step="signed package and revocation";
    auto source = fs::absolute(utf8Path(argv[1])).parent_path() / "G1.isep";
    auto approved = planLocalPackage(signedProfile, source, "2.0.0-alpha", "linux", "x86-64");
    Reader signedPackage(source);
    Trust signedTrust;
    auto selected = approved.selection.at("packages")[0];
    signedTrust.publishers.insert(selected.at("publisherId").get<std::string>());
    signedProfile.commit(approved, approved.confirmation, signedTrust);
    expect(signedProfile.widgets(signedTrust).size() == 1, "Authenticated package activation");
    signedTrust.revokedKeys.insert(signedPackage.inspection().signer);
    expect(signedProfile.widgets(signedTrust).empty(), "Revoked key activated");
  }
  {
    step="catalog source binding and offline authorization";
    Store catalog(temp.folder / "catalog");
    auto source = fs::absolute(utf8Path(argv[1])).parent_path() / "G1.isep";
    Reader package(source);
    auto catalogModel = Json::parse(package.inspection().manifest);
    auto publisher = catalogModel.at("publisher").at("id").get<std::string>();
    auto manifestDigest = picosha2::hash256_hex_string(package.inspection().manifest);
    const CatalogArtifact transport{4178, "a65c124a40dbf2a47391197c21ec718967298a8a774060c0040cf73ea2a4e0a1",
      manifestDigest, publisher, catalogModel.at("id"), catalogModel.at("version")};
    auto input = request({{"manifestSha256",manifestDigest}}, catalogModel, source);
    auto &row = input.at("packages")[0];
    row["origin"] = "official-test";
    row["allowUnsigned"] = false;
    Trust catalogTrust;
    catalogTrust.publishers.insert(publisher);
    catalogTrust.catalogTargets.push_back({"external-test","stable",transport});
    reject(Code::UntrustedPublisher, [&] { catalog.plan(input, source.parent_path(), catalogTrust); });
    catalogTrust.catalogTargets.front().origin = "official-test";
    catalogTrust.catalogTargets.front().artifact.sha256[0] = '0';
    reject(Code::IntegrityFailure, [&] { catalog.plan(input, source.parent_path(), catalogTrust); });
    catalogTrust.catalogTargets.front().artifact = transport;
    auto approved = catalog.plan(input,source.parent_path(),catalogTrust);
    catalog.commit(approved,approved.confirmation,catalogTrust);
    catalogTrust.catalogTargets.clear();
    expect(catalog.widgets(catalogTrust).size() == 1,"Previously authorized artifact offline");
    catalogTrust.catalogRevocations.emplace("external-test",publisher,manifestDigest);
    expect(catalog.widgets(catalogTrust).size() == 1,"External revocation crossed origins");
    catalogTrust.catalogRevocations.emplace("official-test",publisher,manifestDigest);
    expect(catalog.widgets(catalogTrust).empty(),"Known catalog revocation ignored offline");
  }
  step="first installation";
  reject(Code::UntrustedPublisher, [&] { store.plan(first, temp.folder, {}); });
  Trust trust;
  trust.localManifests = {one, two, three};
  auto p1 = store.plan(first, temp.folder, trust);
  reject(Code::PermissionDenied, [&] { store.commit(p1, "wrong", trust); });
  auto interrupt = [](Progress point) {
    if (point == Progress::Prepared)
      throw Error(Code::Cancelled, "Simulated interruption");
  };
  reject(Code::Cancelled, [&] { store.commit(p1, p1.confirmation, trust, {}, {}, interrupt); });
  expect(store.inspect().generation.empty(), "Interrupted preparation changed registry");
  store.commit(p1, p1.confirmation, trust);
  auto state1 = store.inspect();
  const auto key = state1.packages.begin().key();
  auto widgets = store.widgets(trust);
  step="widget activation";
  expect(widgets.size() == 1 && widgets[0].cppExport && widgets[0].initial == 0.5f, "Widget activation");
  expect(store.widgets({}).empty(), "Trust revoked at acquisition");
  expect(store.widget(widgets[0].reference, trust).has_value(), "Resolve saved reference");
  auto incompatible = trust;
  incompatible.studio = "99.0.0";
  expect(store.widgets(incompatible).empty(), "Studio compatibility must be revalidated at activation");
  step="tampered package";
  auto copy = readAuthoring(temp.folder / "1.1.0.isep");
  auto damaged = copy;
  damaged.back() ^= 1;
  auto p2Altered = store.plan(second, temp.folder, trust);
  text(temp.folder / "1.1.0.isep", damaged);
  try {
    store.commit(p2Altered, p2Altered.confirmation, trust);
    throw std::runtime_error("Damaged selected content installed");
  } catch (const Error &err) {
    expect(err.code == Code::InvalidFormat || err.code == Code::IntegrityFailure,
           "Wrong corruption diagnostic");
  }
  text(temp.folder / "1.1.0.isep", copy);
  expect(store.inspect().generation == state1.generation, "Corruption changed the active generation");
  step="ISFS and export";
  auto document = ImGuiStudio::createDefaultProject("IsepStore");
  auto slider = ImGuiStudio::makeIsepWidget(widgets[0]);
  slider.props.floatValue = 0.75f;
  document.nodes.front().children.push_back(slider);
  auto savePath = temp.folder / "widget.isfs";
  ImGuiStudio::saveStudioIsfsFile(document, savePath);
  auto reopened = ImGuiStudio::openStudioProjectFile(savePath);
  expect(bool(reopened.result), "ISFS reopen failed");
  auto *saved = ImGuiStudio::findNodeById(reopened.result.project->nodes, slider.id);
  expect(saved && saved->props.floatValue == 0.75f &&
             saved->source.at("isepContribution") == widgets[0].reference,
         "ISFS lost reference or user property");
  expect(ImGuiStudio::projectToJson(*reopened.result.project).at("isepResolutions")[0] ==
             widgets[0].reference,
         "Project resolution missing after ISFS reopen");
  auto generated = ImGuiStudio::generateCppCode(*reopened.result.project);
  expect(generated.find("ImGui::SliderFloat") != generated.npos, "C++ widget export");
  step="transaction interruptions";
  auto p2 = store.plan(second, temp.folder, trust);
  auto before = [](Progress point) {
    if (point == Progress::BeforeSwap)
      throw Error(Code::Cancelled, "Before publication");
  };
  reject(Code::Cancelled, [&] { store.commit(p2, p2.confirmation, trust, {}, {}, before); });
  expect(store.inspect().generation == state1.generation, "Interrupted publication changed registry");
#ifndef _WIN32
  auto interruptProcess = [&](Progress point) {
    pid_t child = ::fork();
    expect(child >= 0, "fork failed");
    if (child == 0) {
      try {
        store.commit(p2, p2.confirmation, trust, {}, {}, [&](Progress step) {
          if (step == point)
            ::_exit(75);
        });
      } catch (...) {
        ::_exit(1);
      }
      ::_exit(2);
    }
    int status = 0;
    expect(::waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 75,
           "Child did not reach the expected interruption point");
  };
  interruptProcess(Progress::Prepared);
  expect(store.inspect().generation == state1.generation, "Sudden exit before commit changed registry");
  interruptProcess(Progress::BeforeSwap);
  expect(store.inspect().generation == state1.generation, "Sudden exit before swap changed registry");
#endif
  auto after = [](Progress point) {
    if (point == Progress::AfterSwap)
      throw Error(Code::CommitUncertain, "After publication");
  };
  reject(Code::CommitUncertain, [&] { store.commit(p2, p2.confirmation, trust, {}, {}, after); });
  auto state2 = store.inspect();
  expect(state2.generation != state1.generation &&
             state2.packages.at(key).at("active").at("version") == "1.1.0",
         "Published generation not recovered");
  reject(Code::StoreConflict, [&] { store.commit(p1, p1.confirmation, trust); });
  step="updates, rollback and removal";
  auto p3 = store.plan(third, temp.folder, trust);
  reject(Code::InUse, [&] { store.commit(p3, p3.confirmation, trust, {one}); });
  store.commit(p3, p3.confirmation, trust);
  expect(!store.widget(widgets[0].reference, trust), "Obsolete reference unexpectedly active");
  auto state3 = store.inspect();
  {
    StoreIo::Directory dir(profile);
    auto lease = StoreIo::lease(dir, false);
    reject(Code::InUse, [&] { store.remove(key, state3.generation); });
  }
  store.rollback(state3.generation, trust);
  auto rolled = store.inspect();
  expect(rolled.packages.at(key).at("active").at("version") == "1.1.0", "Rollback selection");
  reject(Code::InUse, [&] { store.remove(key, rolled.generation, {two}); });
  store.remove(key, rolled.generation);
  expect(store.inspect().packages.empty(), "Uninstall left active selection");
  text(profile / "current", "damaged");
  auto safe = store.inspect();
  expect(safe.safeMode && !safe.recovery.empty(), "Corrupt control did not enter safe mode");
  store.recover(safe.recovery, trust);
  expect(store.inspect().packages.at(key).at("active").at("version") == "1.1.0", "Recovery failed");
#ifndef _WIN32
  auto state = store.inspect();
  auto item = state.packages.at(key).at("active").at("object").get<std::string>();
  auto dir = profile / ("object-" + item);
  fs::rename(dir / "member-3", dir / "backup");
  fs::create_symlink(dir / "backup", dir / "member-3");
  reject(Code::IoFailure, [&] { store.widgets(trust); });
  fs::remove(dir / "member-3");
  fs::create_hard_link(dir / "backup", dir / "member-3");
  reject(Code::UnsafePath, [&] { store.widgets(trust); });
#endif
  std::cout << "ISEP store test complete\n";
  return 0;
} catch (const std::exception &failure) {
  std::cerr << step << ": " << failure.what() << '\n';
  return 1;
}

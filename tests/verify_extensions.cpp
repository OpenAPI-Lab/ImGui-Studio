#include "services/studio_extensions.hpp"
#include "services/studio_marketplace.hpp"
#include "imguistudio/export/studio_cpp_export.hpp"
#include "imguistudio/export/studio_c_export.hpp"
#include "imguistudio/export/studio_csharp_export.hpp"
#include "imguistudio/export/studio_java_export.hpp"
#include "imguistudio/export/studio_python_export.hpp"
#include "imguistudio/export/studio_rust_export.hpp"

#include <cassert>
#include <iostream>
#include <thread>

static int verifyProjectFonts(const std::filesystem::path& fontFile,
                              const std::filesystem::path& noticeFile,
                              const std::filesystem::path& output,
                              ImGuiStudio::CppRenderer outputRenderer) {
  using namespace ImGuiStudio;
  const auto state = std::filesystem::temp_directory_path() / nextId("studio_fonts_test");
  const auto bytes = readTextFile(fontFile,projectFontByteLimit);
  const auto notice = readTextFile(noticeFile,projectFontNoticeLimit);
  assert(bytes && notice && projectFontEmbeddingFlags(bytes.text) == 0u);
  auto project = createDefaultProject("Project font fixture");
  assert(!projectToJson(project).contains("projectFont"));
  auto invalid = projectToJson(project);
  invalid["projectFont"] = "../untrusted.ttf";
  assert(!projectFromJson(invalid));
  assert(!loadProjectFont(state,"../untrusted.ttf"));

  ProjectFontAsset local{"font_local","Local font",bytes.text,notice.text};
  assert(saveProjectFont(state,local) && !saveProjectFont(state,local));
  assert(listProjectFontIds(state) == std::vector<std::string>{local.id});
  const auto privateFont = loadProjectFont(state,local.id);
  assert(privateFont && privateFont->bytes == bytes.text && !privateFont->canDistribute());

  auto allowed = local;
  allowed.id = "font_distributable";
  allowed.distributionConfirmed = true;
  auto invalidNotice = allowed;
  invalidNotice.notice = "  ";
  assert(!saveProjectFont(state,invalidNotice));
  auto restricted = allowed;
  restricted.id = "font_restricted";
  restricted.commercialRestricted = true;
  assert(!saveProjectFont(state,restricted));
  restricted.distributionConfirmed = false;
  assert(saveProjectFont(state,restricted));
  assert(!loadProjectFont(state,restricted.id)->canDistribute());

  auto embeddingRestricted = allowed;
  const auto os2 = embeddingRestricted.bytes.find("OS/2");
  assert(os2 != std::string::npos && os2+16 < embeddingRestricted.bytes.size());
  size_t offset = 0;
  for (size_t i=8;i<12;++i) offset = offset*256 + static_cast<unsigned char>(embeddingRestricted.bytes[os2+i]);
  assert(offset+9 < embeddingRestricted.bytes.size());
  embeddingRestricted.bytes[offset+9] = 2;
  embeddingRestricted.id = "font_embedding_restricted";
  assert(projectFontEmbeddingFlags(embeddingRestricted.bytes) == 2u);
  assert(!saveProjectFont(state,embeddingRestricted));
  embeddingRestricted.distributionConfirmed = false;
  assert(saveProjectFont(state,embeddingRestricted));
  assert(!loadProjectFont(state,embeddingRestricted.id)->canDistribute());

  assert(saveProjectFont(state,allowed));
  const auto font = loadProjectFont(state,allowed.id);
  assert(font && font->canDistribute() && font->notice == notice.text);
  project.projectFontId = local.id;
  auto omitted = generateCppBundle(project,CppRenderer::OpenGL,std::nullopt,&*privateFont);
  assert(!omitted.files.contains("studio_project_font.cpp") &&
         !omitted.files.contains("LICENSE.project-font.txt") &&
         omitted.files.at("codegen_report.txt").find("Project font omitted") != std::string::npos);
  project.projectFontId = allowed.id;
  const auto json = projectToJson(project);
  const auto reopened = projectFromJson(json);
  assert(json.at("projectFont") == allowed.id && reopened && projectToJson(*reopened.project) == json);
  assert(!generateCppBundle(project).files.contains("studio_project_font.cpp"));
  for (const auto renderer : {CppRenderer::OpenGL,CppRenderer::Vulkan}) {
    const auto bundle = generateCppBundle(project,renderer,std::nullopt,&*font);
    assert(bundle.generated.error.empty());
    assert(bundle.files.at("LICENSE.project-font.txt") == notice.text);
    assert(bundle.files.at("main.cpp").find("if (!LoadStudioProjectFont())") != std::string::npos);
    assert(bundle.files.at("CMakeLists.txt").find("copy_if_different") != std::string::npos);
    if (!output.empty() && renderer == outputRenderer)
      assert(writeGeneratedBundle(bundle,output));
  }
  for (const auto& bundle : {generateCBundle(project),generateCSharpBundle(project),generateJavaBundle(project),
                             generatePythonBundle(project),generateRustBundle(project)}) {
    assert(!bundle.files.contains("LICENSE.project-font.txt"));
    assert(bundle.files.at("codegen_report.txt").find("Project font omitted") != std::string::npos);
  }
  assert(std::filesystem::weakly_canonical(state).parent_path() ==
    std::filesystem::weakly_canonical(std::filesystem::temp_directory_path()));
  std::filesystem::remove_all(state);
  std::cout << "[OK] Local font records, restrictive flags, deserialization and export notices.\n";
  return 0;
}

static void verifyMarketplaceRepositories(bool online) {
  using namespace ImGuiStudio;
  using Connection = StudioMarketplace::Connection;
  using Result = StudioMarketplace::SourceResult;
  constexpr auto url = "https://github.com/epezent/ImPlot";
  constexpr auto slug = "epezent/implot";
  assert(StudioMarketplace::repositorySlug(url) == slug);
  for (auto invalid : {"http://github.com/a/b", "https://github.com.evil.test/a/b",
                       "https://github.com/a/../b", "https://github.com/a/b?x=y",
                       "https://github.com/a/%2F", "https://github.com/a/b#readme",
                       "https://github.com/a/..", "https://github.com/a/b;other"}) {
    assert(!StudioMarketplace::repositorySlug(invalid));
  }
  assert(StudioMarketplace::assessRepository(200,true,R"({"full_name":"epezent/implot","private":false})",slug) ==
         Connection::Reachable);
  assert(StudioMarketplace::assessRepository(200,true,R"({"full_name":"someone/implot","private":false})",slug) ==
         Connection::InvalidListing);
  assert(StudioMarketplace::assessRepository(200,true,R"({"full_name":"epezent/implot","private":true})",slug) ==
         Connection::InvalidListing);
  assert(StudioMarketplace::assessRepository(404,false,{},slug) == Connection::InvalidListing);
  assert(StudioMarketplace::assessRepository(0,false,{},slug) == Connection::Unreachable);

  const auto state = std::filesystem::temp_directory_path() / nextId("studio_market_sources_test");
  StudioMarketplace first;
  assert(first.addRepository(url) == Result::StorageError && first.repositories().empty());
  first.load(state);
  assert(first.addRepository("https://github.com/ocornut/ImGui") == Result::Duplicate);
  assert(first.addRepository(url) == Result::Saved);
  assert(first.addRepository("https://github.com/EPEZENT/implot.git/") == Result::Duplicate);
  first.setIncluded(MarketplaceSource::Community,false);

  StudioMarketplace reopened;
  reopened.load(state);
  assert(reopened.repositories().size() == 1 && reopened.repositories()[0].slug == slug);
  assert(reopened.repositories()[0].connection == Connection::Unknown);
  assert(!reopened.includes(MarketplaceSource::Community));
  if (online) {
    reopened.checkRepository(slug);
    assert(reopened.repositories()[0].connection == Connection::Checking);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    while (reopened.checkingRepository() && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      reopened.poll();
    }
    assert(reopened.repositories()[0].connection == Connection::Reachable);
    std::cout << "[OK] GitHub confirmed the requested public repository.\n";
  }
  assert(reopened.removeRepository(slug));
  StudioMarketplace cleared;
  cleared.load(state);
  assert(cleared.repositories().empty());
  assert(!cleared.includes(MarketplaceSource::Community));
  std::filesystem::remove_all(state);
}

int main(int argc, char** argv) {
  const bool sourcesOnly = argc == 2 && std::string_view(argv[1]) == "--sources-online";
  verifyMarketplaceRepositories(sourcesOnly);
  if (sourcesOnly) return 0;
  using namespace ImGuiStudio;
  using Connection = StudioMarketplace::Connection;
  constexpr std::string_view directory = "Dear ImGui\n## Index\n"
    "- [Nodes](#node-editors)\n- [Charts](#plotting-graph)\n";
  assert(StudioMarketplace::assessCommunityListing(200,true,directory) == Connection::Reachable);
  assert(StudioMarketplace::assessCommunityListing(200,true,"<html>Unexpected response</html>") == Connection::InvalidListing);
  assert(StudioMarketplace::assessCommunityListing(200,false,directory) == Connection::InvalidListing);
  assert(StudioMarketplace::assessCommunityListing(404,false,{}) == Connection::InvalidListing);
  assert(StudioMarketplace::assessCommunityListing(0,false,{}) == Connection::Unreachable);
  if (argc >= 4 && std::string_view(argv[1]) == "--fonts")
    return verifyProjectFonts(pathFromUtf8(argv[2]),pathFromUtf8(argv[3]),
      argc >= 5 ? pathFromUtf8(argv[4]) : std::filesystem::path{},
      argc == 6 && std::string_view(argv[5]) == "--vulkan" ? CppRenderer::Vulkan : CppRenderer::OpenGL);
  const auto state = std::filesystem::temp_directory_path() / nextId("studio_extensions_test");
  const bool online = argc >= 2 && std::string_view(argv[1]) == "--online";
  auto files = KnobsPackage{};
  for (size_t i = 0; i < files.size(); ++i) files[i] = KnobsSource::files[i].contents;
  auto corrupt = files;
  corrupt[0][0] = 'X';
  assert(!hasInstalledKnobs(state) && !installKnobsPackage(state, corrupt));
  assert(!hasInstalledKnobs(state));

  StudioExtensionCatalog catalog;
  catalog.load(state);
  if (online) {
    assert(catalog.canInstall());
    catalog.install();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(50);
    while (catalog.busy() && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      catalog.poll();
    }
    if (!catalog.installed() || !catalog.error().empty()) {
      std::cerr << "GitHub installation failed: " << catalog.error() << '\n';
      return 1;
    }
  } else {
    assert(installKnobsPackage(state, files));
  }
  assert(!installKnobsPackage(state, corrupt) && hasInstalledKnobs(state));
  StudioExtensionCatalog reopened;
  reopened.load(state);
  assert(reopened.installed());
  reopened.remove();
  assert(reopened.error().empty() && !reopened.installed() && !hasInstalledKnobs(state));
  assert(!std::filesystem::exists(state / "extensions" / "imgui-knobs.json"));
  assert(installKnobsPackage(state, files) && hasInstalledKnobs(state));

  auto project = createDefaultProject("Muestra de perilla");
  auto knob = createDefaultNode(WidgetType::Knob);
  knob.label = "Volumen";
  knob.props.minFloat = knob.props.maxFloat = 100;
  knob.props.floatValue = 500;
  project.nodes.front().children = {knob};
  const auto original = projectToJson(project);
  const auto reloaded = projectFromJson(original);
  assert(reloaded && projectToJson(*reloaded.project) == original);
  const auto cpp = generateCppBundle(project);
  assert(cpp.generated.error.empty() && cpp.generated.diagnostics.empty() && cpp.generated.hasKnobs);
  assert(cpp.generated.code.find("ImGuiKnobs::Knob(") != std::string::npos);
  assert(cpp.files.at("LICENSE.imgui-knobs.txt") == KnobsSource::files.front().contents);
  assert(cpp.files.at("imgui-knobs.cpp") == KnobsSource::files.back().contents);
  for (const auto& result : {generateCCode(project), generatePythonCode(project), generateCSharpCode(project),
                              generateJavaCode(project), generateRustCode(project)}) {
    assert(result.error.empty() && !result.diagnostics.empty());
    assert(std::any_of(result.diagnostics.begin(), result.diagnostics.end(),
             [&](const auto& diagnostic) { return diagnostic.nodeId == knob.id; }));
    assert(result.code.find("ImGuiKnobs::") == std::string::npos);
  }
  if (argc == 3 && (online || std::string_view(argv[1]) == "--export")) {
    const auto exported = writeGeneratedBundle(cpp, pathFromUtf8(argv[2]));
    if (!exported) { std::cerr << exported.error << '\n'; return 1; }
  }
  assert(std::filesystem::weakly_canonical(state).parent_path() ==
    std::filesystem::weakly_canonical(std::filesystem::temp_directory_path()));
  std::filesystem::remove_all(state);
  std::cout << "[OK] Catalog " << (online ? "GitHub download, " : "")
    << "integrity, persistence, removal and C++ export.\n";
}

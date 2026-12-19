#include "services/studio_updates.hpp"
#include "services/studio_news.hpp"

#include <iostream>
#include <thread>

using namespace ImGuiStudio;

namespace {
AssistantHttpResult simulatedNews(const char*, const std::atomic<bool>&,size_t,std::string_view etag) {
  if (etag!="\"fixture\"") return {{}, "ETag lost"};
  return {"FORMAT_VERSION=1\nREVISION=2\n\n[ANNOUNCEMENT]\nID=bad\n", {}, 200};
}

bool verifyNews() {
  constexpr char first[]="00000000000000000000000000000001";
  std::string listing="FORMAT_VERSION=1\nREVISION=1\n";
  for (int i=1;i<=6;++i)
    listing+="\n[ANNOUNCEMENT]\nID="+std::string(31,'0')+std::to_string(i)+
      "\nPUBLISHED=2024-01-01T00:00:00Z\nCATEGORY=GENERAL\nPRIORITY=NORMAL\n"
      "TITLE.en=News\nCONTENT.en=Line one\\nLine two\nTITLE.es=Noticias\nCONTENT.es=Contenido\n";
  auto parsed=parseNewsCatalog(listing);
  if (!parsed || !parsed->complete || parsed->entries.size()!=6 ||
      parsed->entries.front().text("es-BO").title!="Noticias" ||
      parsed->entries.front().text("ko").content!="Line one\nLine two" ||
      parseNewsTime("2026-02-29T00:00:00Z") || !parseNewsTime("2024-02-29T00:00:00Z")) return false;
  auto item=parsed->entries.front();
  item.expires=parseNewsTime("2024-02-01T00:00:00Z");
  if (!item.active(*parseNewsTime("2024-01-02T00:00:00Z"),"2.0.1") || item.active(*item.expires,"2.0.1")) return false;
  item.expires.reset();
  item.category="UPDATE"; item.maximum="2.0.1";
  if (!item.active(*parseNewsTime("2024-01-02T00:00:00Z"),"2.0.0") ||
      item.active(*parseNewsTime("2024-01-02T00:00:00Z"),"2.0.1")) return false;
  const auto bad=parseNewsCatalog(listing+"\n[ANNOUNCEMENT]\nID=bad\n");
  if (!bad || bad->complete || bad->entries.size()!=6 || acceptsNewsCatalog(&*parsed,*bad)) return false;
  const auto dir=std::filesystem::temp_directory_path()/nextId("studio-news-test");
  if (!std::filesystem::create_directory(dir)) return false;
  struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove_all(path,ec); } } scope{dir};
  const auto cache=dir/"announcements.cache";
  if (!writeTextFileAtomically("\"fixture\"\n"+listing,cache,studioNewsLimit+512)) return false;
  auto key=std::string("ANNOUNCEMENT=")+first;
  const std::array read{key,std::string("UPDATE=2.0.2")};
  {
    StudioNews news;
    news.load(dir);
    if (news.active().size()!=6 || news.read(key) || !news.markRead(read)) return false;
  }
  std::filesystem::last_write_time(cache,std::filesystem::file_time_type::clock::now()-std::chrono::days(1));
  StudioNews reopened(simulatedNews);
  reopened.load(dir);
  if (!reopened.read(key) || !reopened.read(read[1]) || reopened.active().size()!=6) return false;
  reopened.poll();
  for (int attempt=0;attempt<200 && !reopened.nextDelay();++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    reopened.poll();
  }
  return reopened.nextDelay() && reopened.read(key) && reopened.active().size()==6;
}
}

int main() {
  if (!verifyNews()) { std::cerr<<"Announcement parser, cache or read-state check failed\n"; return 1; }
  Json upstream{{"tag_name", "v1.91.5"}, {"draft", false}, {"prerelease", false}};
  if (latestDearImGuiTag(upstream) != "v1.91.5") return 1;
  upstream["tag_name"] = "v1.92";
  if (latestDearImGuiTag(upstream) != "v1.92") return 1;
  for (const auto* bad : {"v1.92.0-docking", "v1.92/other", "v1.00", "1.92"}) {
    upstream["tag_name"] = bad;
    if (latestDearImGuiTag(upstream)) return 1;
  }
  upstream["tag_name"] = "v1.92";
  upstream["prerelease"] = true;
  if (latestDearImGuiTag(upstream) || latestDearImGuiTag(Json::array())) return 1;

  const std::string name = "ImGuiStudio-1.2.10-Windows-AMD64.exe";
  const std::string url = std::string(studioReleasesPage) + "/download/v1.2.10/" + name;
  const std::string digest(64, 'a');
  const Json installer{{"name", name}, {"state", "uploaded"}, {"digest", "sha256:" + digest},
                       {"size", 8192u}, {"browser_download_url", url}};
  Json releases = Json::array({
    {{"tag_name", "v1.2.9"}, {"draft", false}, {"prerelease", false}},
    {{"tag_name", "v1.2.10"}, {"draft", false}, {"prerelease", true}, {"body", "Notes"},
     {"assets", Json::array({installer})}},
    {{"tag_name", "v9.0.0"}, {"draft", true}, {"prerelease", false}},
    {{"tag_name", "v999.0.0/fake"}, {"draft", false}, {"prerelease", false}},
    {{"tag_name", "v999.000.0"}, {"draft", false}, {"prerelease", false}},
    {{"tag_name", "preview"}, {"draft", false}, {"prerelease", true}}
  });
  const auto stable = selectStudioUpdate(releases, "1.1.0", false, "AMD64");
  const auto preview = selectStudioUpdate(releases, "1.2.9", true, "AMD64");
  const auto arm = selectStudioUpdate(releases, "1.2.9", true, "ARM64");
  const auto linux = selectStudioUpdate(releases, "1.2.9", true, "");
  if (!stable || stable->version != "1.2.9" || stable->preview ||
      !preview || preview->version != "1.2.10" || !preview->preview || preview->notes != "Notes" ||
      preview->assetName != name || preview->assetUrl != url || preview->sha256 != digest ||
      preview->assetSize != 8192 || !arm || !arm->assetUrl.empty() || !linux || !linux->assetUrl.empty() ||
      selectStudioUpdate(releases, "1.2.10", true, "AMD64") ||
      selectStudioUpdate(releases, "1.2.9", false, "AMD64") ||
      selectStudioUpdate(Json::object(), "1.0.0", true, "AMD64")) {
    std::cerr << "Unexpected channel, version ordering or asset selection\n";
    return 1;
  }
  auto& asset = releases[1]["assets"][0];
  for (const auto& [field, value] : std::vector<std::pair<std::string, Json>>{
      {"browser_download_url", "https://example.org/test.exe"}, {"digest", nullptr},
      {"digest", "sha256:not-a-hash"}, {"size", 1000000000u}, {"state", "new"}}) {
    asset = installer;
    asset[field] = value;
    const auto invalid = selectStudioUpdate(releases, "1.2.9", true, "AMD64");
    if (!invalid || !invalid->assetUrl.empty()) {
      std::cerr << "Accepted invalid installer field " << field << '\n';
      return 1;
    }
  }
  const std::string alphaName = "ImGuiStudio-2.0.0-alpha-Windows-AMD64.exe";
  const std::string alphaUrl = std::string(studioReleasesPage) + "/download/v2.0.0-alpha/" + alphaName;
  const Json alpha{{"tag_name", "v2.0.0-alpha"}, {"draft", false}, {"prerelease", true},
    {"assets", Json::array({{{"name", alphaName}, {"state", "uploaded"},
      {"digest", "sha256:" + digest}, {"size", 8192u}, {"browser_download_url", alphaUrl}}})}};
  const auto migration = selectStudioUpdate(Json::array({alpha}), "1.0.3", true, "AMD64");
  if (!migration || migration->version != "2.0.0-alpha" || migration->assetUrl != alphaUrl ||
      migration->sha256 != digest || selectStudioUpdate(Json::array({alpha}), "1.0.3", false, "AMD64") ||
      selectStudioUpdate(Json::array({alpha}), "2.0.0", true, "AMD64") ||
      selectStudioUpdate(Json::array({alpha}), "2.0.0-alpha", true, "AMD64")) {
    std::cerr << "Unexpected Alpha migration or channel selection\n";
    return 1;
  }
  const Json later{
    {{"tag_name", "v2.0.0-alpha.2"}, {"draft", false}, {"prerelease", true}},
    {{"tag_name", "v2.0.0-alpha.10"}, {"draft", false}, {"prerelease", true}},
    {{"tag_name", "v2.0.0-alpha.010"}, {"draft", false}, {"prerelease", true}},
    {{"tag_name", "v9.0.0-alpha/unsafe"}, {"draft", false}, {"prerelease", true}}
  };
  const auto nextAlpha = selectStudioUpdate(later, "2.0.0-alpha", true, "AMD64");
  const auto finalRelease = selectStudioUpdate(Json::array({
    alpha, {{"tag_name", "v2.0.0"}, {"draft", false}, {"prerelease", false}}
  }), "2.0.0-alpha", false, "AMD64");
  if (!nextAlpha || nextAlpha->version != "2.0.0-alpha.10" || !finalRelease || finalRelease->version != "2.0.0") {
    std::cerr << "Unexpected precedence for Alpha releases\n";
    return 1;
  }
  return 0;
}

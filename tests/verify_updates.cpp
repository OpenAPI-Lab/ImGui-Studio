#include "services/studio_updates.hpp"

#include <iostream>

using namespace ImGuiStudio;

int main() {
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
  return 0;
}

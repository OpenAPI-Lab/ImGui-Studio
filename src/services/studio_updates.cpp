#include "studio_updates.hpp"
#include "studio_news.hpp"

#include <algorithm>
#include <charconv>
#include <type_traits>

#if defined(_WIN32)
#include <bcrypt.h>
#include <shellapi.h>
#endif

namespace ImGuiStudio {
namespace {
constexpr size_t metadataLimit = 2 * 1024 * 1024;
constexpr size_t installerLimit = 64 * 1024 * 1024;
constexpr char endpoint[] = "https://api.github.com/repos/OpenAPI-Lab/ImGui-Studio/releases?per_page=30";

constexpr char dearImGuiEndpoint[] = "https://api.github.com/repos/ocornut/imgui/releases/latest";

template<typename Value>
std::optional<Value> jsonField(const Json& object, const char* name) {
  const auto value = object.find(name);
  if (value == object.end()) return std::nullopt;
  if constexpr (std::is_same_v<Value, bool>) {
    if (!value->is_boolean()) return std::nullopt;
  } else if (!value->is_string()) {
    return std::nullopt;
  }
  return value->get<Value>();
}

std::optional<std::array<unsigned, 3>> versionParts(std::string_view version) {
  std::array<unsigned, 3> parts{};
  if (!version.empty() && version.front() == 'v') version.remove_prefix(1);
  for (size_t i = 0; i < parts.size(); ++i) {
    const auto dot = version.find('.');
    if ((i + 1 == parts.size()) != (dot == std::string_view::npos)) return std::nullopt;
    const auto part = version.substr(0, dot);
    if (part.empty() || (part.size() > 1 && part.front() == '0')) return std::nullopt;
    const auto end = part.data() + part.size();
    const auto result = std::from_chars(part.data(), end, parts[i]);
    if (result.ec != std::errc{} || result.ptr != end) return std::nullopt;
    if (dot != std::string_view::npos) version.remove_prefix(dot + 1);
  }
  return parts;
}

struct StudioVersion {
  std::array<unsigned, 3> core;
  std::vector<std::string> prerelease;
};

bool allDigits(std::string_view value) {
  return value.find_first_not_of("0123456789") == std::string_view::npos;
}

std::optional<StudioVersion> parseStudioVersion(std::string_view version) {
  if (version.size() > 96) return std::nullopt;
  const auto dash = version.find('-');
  const auto core = versionParts(version.substr(0, dash));
  if (!core) return std::nullopt;
  StudioVersion result{*core, {}};
  if (dash == std::string_view::npos) return result;
  version.remove_prefix(dash + 1);
  while (true) {
    const auto dot = version.find('.');
    const auto id = version.substr(0, dot);
    if (id.empty() || id.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-") !=
                        std::string_view::npos ||
        (id.size() > 1 && id.front() == '0' && allDigits(id))) return std::nullopt;
    result.prerelease.emplace_back(id);
    if (dot == std::string_view::npos) return result;
    version.remove_prefix(dot + 1);
  }
}

bool isNewer(const StudioVersion& candidate, const StudioVersion& current) {
  if (candidate.core != current.core) return candidate.core > current.core;
  if (candidate.prerelease.empty() || current.prerelease.empty())
    return candidate.prerelease.empty() && !current.prerelease.empty();
  return std::lexicographical_compare(current.prerelease.begin(), current.prerelease.end(),
    candidate.prerelease.begin(), candidate.prerelease.end(), [](const auto& lhs, const auto& rhs) {
      const bool leftNumeric = allDigits(lhs);
      const bool rightNumeric = allDigits(rhs);
      if (leftNumeric != rightNumeric) return leftNumeric;
      if (leftNumeric && lhs.size() != rhs.size()) return lhs.size() < rhs.size();
      return lhs < rhs;
    });
}

bool hasValidDigest(const std::string& digest) {
  return digest.size() == 71 && digest.compare(0, 7, "sha256:") == 0 &&
    digest.find_first_not_of("0123456789abcdef", 7) == std::string::npos;
}

#if defined(_WIN32)
std::string installerHash(std::string& bytes) {
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return {};
  std::array<unsigned char, 32> digest{};
  const auto status = BCryptHash(algorithm, nullptr, 0, reinterpret_cast<PUCHAR>(bytes.data()),
    static_cast<ULONG>(bytes.size()), digest.data(), static_cast<ULONG>(digest.size()));
  BCryptCloseAlgorithmProvider(algorithm, 0);
  if (status != 0) return {};
  constexpr char hex[] = "0123456789abcdef";
  std::string hash;
  for (const auto byte : digest) {
    hash += hex[byte >> 4];
    hash += hex[byte & 15];
  }
  return hash;
}

ProjectSaveResult saveInstaller(const std::string& bytes, const std::filesystem::path& path) {
  auto staged = path;
  staged += ".download";
  const auto saved = writeTextFileAtomically(bytes, staged, installerLimit);
  if (!saved) return saved;

  // Preserve Windows' normal Internet-zone handling when the user opens the EXE.
  auto zonePath = staged;
  zonePath += L":Zone.Identifier";
  std::ofstream zone(zonePath, std::ios::binary);
  zone << "[ZoneTransfer]\r\nZoneId=3\r\n";
  zone.close();
  if (zone && MoveFileExW(staged.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)) return {true, {}};
  std::error_code ignored;
  std::filesystem::remove(staged, ignored);
  return {false, "Could not publish the installer with its Internet zone marker"};
}
#endif

std::string_view installerArchitecture() {
#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
  return "AMD64";
#elif defined(_WIN32) && (defined(_M_ARM64) || defined(__aarch64__))
  return "ARM64";
#else
  return {};
#endif
}
} // namespace

std::optional<int> compareStudioVersions(std::string_view lhs, std::string_view rhs) {
  const auto a=parseStudioVersion(lhs), b=parseStudioVersion(rhs);
  if (!a || !b) return {};
  return isNewer(*a,*b) ? 1 : isNewer(*b,*a) ? -1 : 0;
}

static std::vector<StudioRelease> recentStudioReleases(const Json& releases,bool previews) {
  std::vector<StudioRelease> news;
  for (const auto& row : releases) {
    const auto date=jsonField<std::string>(row,"published_at");
    const auto published=date ? parseNewsTime(*date) : std::nullopt;
    const auto now=std::chrono::system_clock::now();
    if (!published || *published>now || now-*published>=std::chrono::days(30)) continue;
    auto candidate=selectStudioUpdate(Json::array({row}),"0.0.0",previews,{});
    if (!candidate || candidate->notes.empty()) continue;
    if (candidate->notes.size()>4096) {
      size_t end=4096;
      while ((static_cast<unsigned char>(candidate->notes[end])&0xc0)==0x80) --end;
      candidate->notes.resize(end);
    }
    news.push_back(std::move(*candidate));
    if (news.size()==5) break;
  }
  return news;
}

std::optional<StudioRelease> selectStudioUpdate(const Json& releases, std::string_view currentVersion,
                                               bool includePreviews, std::string_view windowsArchitecture) {
  auto best = parseStudioVersion(currentVersion);
  if (!best || !releases.is_array()) return std::nullopt;
  std::optional<StudioRelease> selected;
  for (const auto& release : releases) {
    if (!release.is_object() || jsonField<bool>(release, "draft").value_or(true)) continue;
    const auto preview = jsonField<bool>(release, "prerelease");
    if (!preview) continue;
    const auto tag = jsonField<std::string>(release, "tag_name");
    if (!tag || tag->empty() || tag->front() != 'v') continue;
    auto version = parseStudioVersion(*tag);
    if (!version || !isNewer(*version, *best)) continue;
    const bool prerelease = *preview || !version->prerelease.empty();
    if (prerelease && !includePreviews) continue;
    best = std::move(version);
    selected.emplace();
    selected->version = tag->substr(1);
    selected->preview = prerelease;
    selected->notes = jsonField<std::string>(release, "body").value_or("");
    selected->page = std::string(studioReleasesPage) + "/tag/" + *tag;

    if (windowsArchitecture.empty()) continue;
    const std::string name = "ImGuiStudio-" + selected->version + "-Windows-" +
      std::string(windowsArchitecture) + ".exe";
    const std::string url = std::string(studioReleasesPage) + "/download/" + *tag + "/" + name;
    const auto assets = release.find("assets");
    if (assets == release.end() || !assets->is_array()) continue;
    for (const auto& asset : *assets) {
      if (!asset.is_object() || jsonField<std::string>(asset, "name") != name ||
          jsonField<std::string>(asset, "state") != "uploaded" ||
          jsonField<std::string>(asset, "browser_download_url") != url) continue;
      const auto digest = jsonField<std::string>(asset, "digest");
      const auto size = asset.find("size");
      if (!digest || !hasValidDigest(*digest) || size == asset.end() || !size->is_number_unsigned()) continue;
      const auto bytes = size->get<uint64_t>();
      if (!bytes || bytes > installerLimit) continue;
      selected->assetName = name;
      selected->assetUrl = url;
      selected->sha256 = digest->substr(7);
      selected->assetSize = static_cast<size_t>(bytes);
      break;
    }
  }
  return selected;
}

std::optional<std::string> latestDearImGuiTag(const Json& release) {
  if (!release.is_object() || jsonField<bool>(release,"draft") != false ||
      jsonField<bool>(release,"prerelease") != false) return std::nullopt;
  const auto tag = jsonField<std::string>(release,"tag_name");
  if (!tag || tag->size() > 24 || !tag->starts_with('v')) return std::nullopt;
  // Upstream uses both v1.92 and v1.92.1 for stable releases.
  const bool twoParts = std::count(tag->begin(),tag->end(),'.') == 1;
  return versionParts(twoParts ? *tag + ".0" : *tag) ? tag : std::nullopt;
}

StudioUpdates::~StudioUpdates() {
  cancel();
  cancelDearImGui_ = true;
  if (job_.valid()) job_.wait();
  if (dearImGuiJob_.valid()) dearImGuiJob_.wait();
}

void StudioUpdates::load(const std::filesystem::path& state) {
  state_ = state;
  if (const auto cached=readTextFile(state/"github-releases.cache",metadataLimit); cached) {
    const auto releases=Json::parse(cached.text,nullptr,false);
    if (releases.is_array()) recent_=recentStudioReleases(releases,false);
  }
  const auto input = readTextFile(state / "updates.json", 4096);
  if (!input) return;
  const auto json = Json::parse(input.text, nullptr, false);
  preferences_.checkOnStartup = jsonField<bool>(json, "checkOnStartup").value_or(false);
  preferences_.includePreviews = jsonField<bool>(json, "includePreviews").value_or(false);
  if (preferences_.includePreviews) {
    if (const auto cached=readTextFile(state/"github-releases.cache",metadataLimit); cached) {
      const auto releases=Json::parse(cached.text,nullptr,false);
      if (releases.is_array()) recent_=recentStudioReleases(releases,true);
    }
  }
  if (preferences_.checkOnStartup) check(true);
}

bool StudioUpdates::savePreferences(StudioUpdatePreferences preferences) {
  if (busy() || state_.empty()) return false;
  std::error_code error;
  std::filesystem::create_directories(state_, error);
  if (error) return false;
  const Json json{{"checkOnStartup", preferences.checkOnStartup}, {"includePreviews", preferences.includePreviews}};
  if (!writeTextFileAtomically(json.dump(2) + "\n", state_ / "updates.json", 4096)) return false;
  if (preferences_.includePreviews != preferences.includePreviews) {
    release_.reset();
    installer_.clear();
    status_ = Status::Idle;
    if (const auto cached=readTextFile(state_/"github-releases.cache",metadataLimit); cached) {
      const auto releases=Json::parse(cached.text,nullptr,false);
      if (releases.is_array()) recent_=recentStudioReleases(releases,preferences.includePreviews);
    }
    if (!preferences.includePreviews)
      std::erase_if(recent_,[](const auto& item){ return item.preview; });
  }
  preferences_ = preferences;
  return true;
}

void StudioUpdates::check(bool startup) {
  if (busy() || !updateHttpAvailable()) return;
  startup_ = startup;
  cancelled_.store(false);
  installer_.clear();
  release_.reset();
  try {
    job_ = FrameRequests::run([this, previews = preferences_.includePreviews]() -> Result {
      const auto response = fetchUpdateResource(endpoint, cancelled_, metadataLimit, false);
      if (!response.error.empty()) return {Status::CheckFailed, {}, {}};
      const auto releases = Json::parse(response.body, nullptr, false);
      if (!releases.is_array()) return {Status::CheckFailed, {}, {}};
      auto release = selectStudioUpdate(releases, STUDIO_APP_VERSION, previews, installerArchitecture());
      if (!state_.empty() && !cancelled_.load()) {
        std::error_code ec;
        std::filesystem::create_directories(state_,ec);
        if (!ec) (void)writeTextFileAtomically(response.body,state_/"github-releases.cache",metadataLimit);
      }
      return {release ? Status::Available : Status::Current, std::move(release), {},
              recentStudioReleases(releases,previews)};
    });
    status_ = Status::Checking;
  } catch (const std::exception&) { status_ = Status::CheckFailed; }
}

void StudioUpdates::checkDearImGui() {
  if (checkingDearImGui() || !updateHttpAvailable()) return;
  dearImGuiChecked_ = true;
  dearImGuiTag_.reset();
  try {
    dearImGuiJob_ = FrameRequests::run([this]() -> std::optional<std::string> {
      const auto response = fetchUpdateResource(dearImGuiEndpoint,cancelDearImGui_,metadataLimit,false);
      if (!response.error.empty()) return std::nullopt;
      return latestDearImGuiTag(Json::parse(response.body,nullptr,false));
    });
  } catch (const std::exception&) { /* No confirmed version is available. */ }
}

void StudioUpdates::download() {
#if defined(_WIN32)
  if (busy() || state_.empty() || !release_ || release_->assetUrl.empty()) return;
  startup_ = false;
  cancelled_.store(false);
  progress_.received.store(0);
  installer_.clear();
  try {
    job_ = FrameRequests::run([this, release = *release_, state = state_]() -> Result {
      auto response = fetchUpdateResource(release.assetUrl, cancelled_, release.assetSize, true, &progress_);
      if (!response.error.empty()) return {Status::DownloadFailed, {}, {}};
      if (response.body.size() != release.assetSize || installerHash(response.body) != release.sha256)
        return {Status::ChecksumMismatch, {}, {}};
      if (cancelled_.load()) return {Status::Available, {}, {}};

      const auto root = state / "updates";
      std::error_code error;
      std::filesystem::create_directories(root, error);
      if (error) return {Status::SaveFailed, {}, {}};
      const auto folder = root / nextId("download");
      if (!std::filesystem::create_directory(folder, error)) return {Status::SaveFailed, {}, {}};
      const auto path = folder / release.assetName;
      if (const auto saved = saveInstaller(response.body, path); !saved) {
        std::filesystem::remove(folder, error);
        return {Status::SaveFailed, {}, {}};
      }
      return {Status::Downloaded, {}, path};
    });
    status_ = Status::Downloading;
  } catch (const std::exception&) { status_ = Status::DownloadFailed; }
#endif
}

void StudioUpdates::poll() {
  if (dearImGuiJob_.valid() && dearImGuiJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    try { dearImGuiTag_ = dearImGuiJob_.get(); }
    catch (const std::exception&) { dearImGuiTag_.reset(); }
  }
  if (!job_.valid() || job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
  const bool wasChecking = status_ == Status::Checking;
  try {
    auto result = job_.get();
    // If the download already committed, present the verified file.
    if (cancelled_.load() && result.installer.empty()) {
      status_ = wasChecking ? Status::Idle : Status::Available;
      return;
    }
    status_ = result.status;
    if (wasChecking && (status_==Status::Available || status_==Status::Current))
      recent_=std::move(result.recent);
    if (result.release) release_ = std::move(result.release);
    installer_ = std::move(result.installer);
    notice_ = startup_ && status_ == Status::Available;
  } catch (const std::exception&) {
    status_ = wasChecking ? Status::CheckFailed : Status::DownloadFailed;
  }
}

bool StudioUpdates::showDownloadFolder() const {
#if defined(_WIN32)
  return !installer_.empty() &&
    reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", installer_.parent_path().c_str(),
                                          nullptr, nullptr, SW_SHOWNORMAL)) > 32;
#else
  return false;
#endif
}

} // namespace ImGuiStudio

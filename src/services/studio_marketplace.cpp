#include "studio_marketplace.hpp"
#include "studio_assistant_http.hpp"
#include "imguistudio/project/studio_session_store.hpp"

#include <picosha2.h>

namespace ImGuiStudio {
namespace {

#define INTER_ASSET(path) "https://raw.githubusercontent.com/rsms/inter/e3a3d4c57d5ecc01453a575621882a384c1995a3/" path
#define PLEX_ASSET(path) "https://raw.githubusercontent.com/IBM/plex/ba3013d72a8419a22c758cc51c44e04ac7ea565b/packages/plex-sans/" path
#define PLEX_NOTICE PLEX_ASSET("LICENSE.txt"), "7e6b2818edbd8f6a01ae80641cc8f16a51080d08fb4e532be3a0b6f74adb07da"
constexpr MarketplaceTypeface typefaces[]{
  {"market_inter_regular","Inter","Regular","4.1", INTER_ASSET("docs/font-files/InterVariable.ttf"),
    "4989b125924991b90d05b2d16e0e388c48f7d5bb8b30539bbf9c755278d0ccaf", INTER_ASSET("LICENSE.txt"),
    "262481e844521b326f5ecd053e59b98c8b2da78c8ee1bdbb6e8174305e54935a"},
  {"market_plex_regular","IBM Plex Sans","Regular","2.0.0", PLEX_ASSET("fonts/complete/ttf/IBMPlexSans-Regular.ttf"),
    "b47ebd72b5ce53b60f909033ff84d6fc12358cc147e2981f8c321ad3f36246b6", PLEX_NOTICE},
  {"market_plex_bold","IBM Plex Sans","Bold","2.0.0", PLEX_ASSET("fonts/complete/ttf/IBMPlexSans-Bold.ttf"),
    "22f59d358e8b9b9fb38ac6ee26a7ea7263ffa1c89a9056c101acff5add91f5d6", PLEX_NOTICE},
  {"market_plex_italic","IBM Plex Sans","Italic","2.0.0", PLEX_ASSET("fonts/complete/ttf/IBMPlexSans-Italic.ttf"),
    "fbcfd6c96fb6188d3d65498e6f8e9719c2a3c0c2932e09255b01bd6d7c78ca12", PLEX_NOTICE},
};
#undef PLEX_NOTICE
#undef PLEX_ASSET
#undef INTER_ASSET

constexpr size_t repositoryLimit = 32;
constexpr size_t repositoryFileLimit = 16 * 1024;
constexpr std::string_view githubPrefix = "https://github.com/";
constexpr std::string_view communitySlug = "ocornut/imgui";

bool ready(const auto& job) {
  return job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

std::string versionAt(const char* url, const char* key, const std::atomic<bool>& cancel) {
  auto response = downloadCatalogFile(url,cancel);
  if (!response.error.empty()) return {};
  const auto value = Json::parse(response.body,nullptr,false);
  if (!value.is_object()) return {};
  const auto found = value.find(key);
  if (found == value.end() || !found->is_string()) return {};
  auto version = found->get<std::string>();
  return version.size() <= 64 && std::ranges::all_of(version,[](unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-';
  }) ? version : std::string{};
}

} // namespace

std::span<const MarketplaceTypeface> marketplaceTypefaces() { return typefaces; }

StudioMarketplace::~StudioMarketplace() {
  cancelQueries_.store(true);
  cancelFont_.store(true);
  if (repositoryJob_.valid()) repositoryJob_.wait();
  if (communityJob_.valid()) communityJob_.wait();
  if (updateJob_.valid()) updateJob_.wait();
  if (fontJob_.valid()) fontJob_.wait();
}

void StudioMarketplace::load(std::filesystem::path state) {
  state_ = std::move(state);
  if (state_.empty()) return;
  if (const auto prefs = readTextFile(state_/"marketplace.json",512)) {
    const auto data = Json::parse(prefs.text,nullptr,false);
    if (data.is_object()) {
      if (data.contains("studio") && data["studio"].is_boolean()) enabled_[0] = data["studio"].get<bool>();
      if (data.contains("community") && data["community"].is_boolean()) enabled_[1] = data["community"].get<bool>();
    }
  }
  repositories_.clear();
  if (const auto saved = readTextFile(state_/"marketplace-repositories.json", repositoryFileLimit)) {
    const auto data = Json::parse(saved.text, nullptr, false);
    if (data.is_array()) {
      for (const auto& value : data) {
        if (repositories_.size() == repositoryLimit) break;
        if (!value.is_string()) continue;
        auto slug = repositorySlug(value.get_ref<const std::string&>());
        if (slug && *slug != communitySlug && std::ranges::find(repositories_, *slug, &Repository::slug) == repositories_.end())
          repositories_.push_back({std::move(*slug)});
      }
    }
  }
  installed_.clear();
  for (const auto& face : typefaces)
    if (auto font = loadProjectFont(state_,face.id); font && !font->catalogVersion.empty())
      installed_.emplace(face.id,font->catalogVersion);
}

void StudioMarketplace::setIncluded(MarketplaceSource source, bool included) {
  enabled_[static_cast<size_t>(source)] = included;
  if (state_.empty()) return;
  try {
    std::filesystem::create_directories(state_);
    const auto result = writeTextFileAtomically(Json{{"studio",enabled_[0]},{"community",enabled_[1]}}.dump(),
      state_/"marketplace.json",512);
    error_ = result.error;
  } catch (const std::exception& error) { error_ = error.what(); }
}

StudioMarketplace::Connection StudioMarketplace::assessCommunityListing(
    long status, bool complete, std::string_view body) {
  if (status == 0) return Connection::Unreachable;
  if (!complete || status < 200 || status >= 300) return Connection::InvalidListing;
  // A recognizable wiki index is useful as a directory. Studio's curated
  // rows are still local, and the wiki is never treated as a package manifest.
  const auto index = body.find("\n## Index");
  const bool knownListing = index != body.npos && index < 8192 &&
    body.find("](#node-editors)",index) != body.npos &&
    body.find("](#plotting-graph)",index) != body.npos;
  return knownListing ? Connection::Reachable : Connection::InvalidListing;
}

void StudioMarketplace::checkCommunity() {
  if (!catalogHttpAvailable() || communityJob_.valid()) return;
  try {
    communityJob_ = FrameRequests::run([this] {
      const auto response = fetchCatalogListing("https://raw.githubusercontent.com/wiki/ocornut/imgui/Useful-Extensions.md",
        cancelQueries_);
      return assessCommunityListing(response.status,response.error.empty(),response.body);
    });
    community_ = Connection::Checking;
  } catch (const std::exception& error) { error_ = error.what(); }
}

std::optional<std::string> StudioMarketplace::repositorySlug(std::string_view url) {
  if (!url.starts_with(githubPrefix)) return {};
  url.remove_prefix(githubPrefix.size());
  if (url.ends_with('/')) url.remove_suffix(1);
  if (url.ends_with(".git")) url.remove_suffix(4);
  const auto slash = url.find('/');
  if (slash == url.npos || slash == 0 || slash > 39 || url.size() <= slash+1 || url.size()-slash-1 > 100)
    return {};
  const auto letterOrDigit = [](unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
  };
  const auto owner = url.substr(0,slash);
  const auto name = url.substr(slash+1);
  if (!std::ranges::all_of(owner,[&](unsigned char c) { return letterOrDigit(c) || c == '-'; }) ||
      !letterOrDigit(owner.front()) || !letterOrDigit(owner.back()) || name == "." || name == ".." ||
      !std::ranges::all_of(name,[&](unsigned char c) { return letterOrDigit(c) || c == '-' || c == '_' || c == '.'; }))
    return {};
  std::string slug(url);
  for (auto& c : slug) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a'-'A'));
  return slug;
}

StudioMarketplace::Connection StudioMarketplace::assessRepository(
    long status, bool complete, std::string_view body, std::string_view slug) {
  if (status == 0) return Connection::Unreachable;
  if (!complete || status != 200) return Connection::InvalidListing;
  const auto data = Json::parse(body, nullptr, false);
  if (!data.is_object()) return Connection::InvalidListing;
  const auto name = data.find("full_name");
  const auto privacy = data.find("private");
  if (name == data.end() || !name->is_string() || privacy == data.end() || *privacy != false)
    return Connection::InvalidListing;
  const auto actual = repositorySlug(std::string(githubPrefix)+name->get_ref<const std::string&>());
  return actual && *actual == slug ? Connection::Reachable : Connection::InvalidListing;
}

bool StudioMarketplace::saveRepositories(const std::vector<Repository>& proposed) {
  if (state_.empty()) return false;
  try {
    auto urls = Json::array();
    for (const auto& repository : proposed) urls.push_back(std::string(githubPrefix)+repository.slug);
    std::filesystem::create_directories(state_);
    return static_cast<bool>(writeTextFileAtomically(urls.dump(), state_/"marketplace-repositories.json",
                                                     repositoryFileLimit));
  } catch (const std::exception&) { return false; }
}

StudioMarketplace::SourceResult StudioMarketplace::addRepository(std::string_view url) {
  const auto slug = repositorySlug(url);
  if (!slug) return SourceResult::InvalidUrl;
  if (*slug == communitySlug || std::ranges::find(repositories_, *slug, &Repository::slug) != repositories_.end())
    return SourceResult::Duplicate;
  if (repositories_.size() == repositoryLimit) return SourceResult::Full;
  auto proposed = repositories_;
  proposed.push_back({*slug});
  if (!saveRepositories(proposed)) return SourceResult::StorageError;
  repositories_ = std::move(proposed);
  return SourceResult::Saved;
}

bool StudioMarketplace::removeRepository(std::string_view slug) {
  auto proposed = repositories_;
  if (std::erase_if(proposed,[&](const Repository& repo) { return repo.slug == slug; }) == 0 ||
      !saveRepositories(proposed)) return false;
  repositories_ = std::move(proposed);
  return true;
}

void StudioMarketplace::checkRepository(std::string_view slug) {
  if (!catalogHttpAvailable() || checkingRepository()) return;
  const auto repo = std::ranges::find(repositories_, slug, &Repository::slug);
  if (repo == repositories_.end()) return;
  try {
    checkingSlug_ = slug;
    repositoryJob_ = FrameRequests::run([this,requested=checkingSlug_] {
      const auto url = "https://api.github.com/repos/"+requested;
      const auto reply = fetchCatalogListing(url.c_str(),cancelQueries_);
      return assessRepository(reply.status, reply.error.empty(), reply.body, requested);
    });
    repo->connection = Connection::Checking;
  } catch (const std::exception&) {
    repo->connection = Connection::Unreachable;
  }
}

void StudioMarketplace::checkUpdates(bool knobsInstalled) {
  if (!catalogHttpAvailable() || updateJob_.valid()) return;
  const bool inter = installed("market_inter_regular");
  const bool plex = installed("market_plex_regular") || installed("market_plex_bold") || installed("market_plex_italic");
  if (!knobsInstalled && !inter && !plex) return;
  try {
    updateJob_ = FrameRequests::run([this,knobsInstalled,inter,plex] {
      return std::array{
        knobsInstalled ? versionAt("https://api.github.com/repos/altschuler/imgui-knobs/commits/HEAD","sha",cancelQueries_) : std::string{},
        inter ? versionAt("https://api.github.com/repos/rsms/inter/releases/latest","tag_name",cancelQueries_) : std::string{},
        plex ? versionAt("https://raw.githubusercontent.com/IBM/plex/master/packages/plex-sans/package.json","version",cancelQueries_) : std::string{}
      };
    });
  } catch (const std::exception& error) { error_ = error.what(); }
}

const std::string& StudioMarketplace::installedVersion(const MarketplaceTypeface& face) const {
  static const std::string missing;
  const auto entry = installed_.find(face.id);
  return entry == installed_.end() ? missing : entry->second;
}

bool StudioMarketplace::updateAvailable(const MarketplaceTypeface& face) const {
  const auto entry = installed_.find(face.id);
  return entry != installed_.end() && entry->second != face.release;
}

bool StudioMarketplace::canDownload() const { return catalogHttpAvailable() && !state_.empty() && !busy(); }

void StudioMarketplace::download(const MarketplaceTypeface& face, bool install) {
  if (busy()) return;
  error_.clear();
  if (!install && installed(face.id)) {
    if (auto font = loadProjectFont(state_,face.id); font && font->canDistribute()) {
      sample_ = std::move(font);
      return;
    }
  }
  if (!canDownload()) return;
  downloadId_ = face.id;
  cancelFont_.store(false);
  try {
    auto cached = sample_ && sample_->id == face.id && sample_->catalogVersion == face.release
      ? sample_ : std::nullopt;
    fontJob_ = FrameRequests::run([this,face,install,state=state_,cached=std::move(cached)]() mutable -> DownloadResult {
      if (!cached || picosha2::hash256_hex_string(cached->bytes) != face.fontHash ||
          picosha2::hash256_hex_string(cached->notice) != face.noticeHash) {
        auto data = downloadCatalogFile(face.fontUrl,cancelFont_);
        if (!data.error.empty()) return {{},false,data.error};
        if (picosha2::hash256_hex_string(data.body) != face.fontHash)
          return {{},false,"Font SHA-256 mismatch."};
        auto notice = downloadCatalogFile(face.noticeUrl,cancelFont_);
        if (!notice.error.empty()) return {{},false,notice.error};
        if (picosha2::hash256_hex_string(notice.body) != face.noticeHash)
          return {{},false,"License SHA-256 mismatch."};
        const auto flags = projectFontEmbeddingFlags(data.body);
        if (!flags || *flags != 0 || !usableFontNotice(notice.body))
          return {{},false,"The font or license is invalid."};
        cached = ProjectFontAsset{face.id,std::string(face.family)+" · "+face.style,
          std::move(data.body),std::move(notice.body),true,false,*flags,face.release};
      }
      auto& asset = *cached;
      if (cancelFont_.load()) return {{},false,"Download cancelled."};
      if (install) {
        const auto folder = projectFontDirectory(state);
        std::filesystem::create_directories(folder);
        SessionFileLease lease(sessionLockPath(folder/(asset.id+".cbor")));
        if (!lease) return {{},false,"Font installation is in progress in another Studio session."};
        if (cancelFont_.load()) return {{},false,"Download cancelled."};
        const auto previous = loadProjectFont(state,asset.id);
        const bool replace = previous && !previous->catalogVersion.empty();
        const auto result = saveProjectFont(state,asset,replace);
        if (!result) return {{},false,result.error};
      }
      return {std::move(asset),install,{}};
    });
  } catch (const std::exception& error) { error_ = error.what(); }
}

void StudioMarketplace::remove(const MarketplaceTypeface& face) {
  if (!installed(face.id) || busy()) return;
  error_.clear();
  try {
    const auto path = projectFontDirectory(state_)/(std::string(face.id)+".cbor");
    SessionFileLease lease(sessionLockPath(path));
    if (!lease) { error_ = "The font is in use by another Studio session."; return; }
    if (auto existing = loadProjectFont(state_,face.id); existing && !existing->catalogVersion.empty())
      std::filesystem::remove(path);
    else if (std::filesystem::exists(path)) {
      error_ = "The font record does not belong to this catalog.";
      return;
    }
    installed_.erase(face.id);
    if (sample_ && sample_->id == face.id) sample_.reset();
    fontChanged_ = true;
  } catch (const std::exception& error) { error_ = error.what(); }
}

void StudioMarketplace::poll() {
  if (ready(repositoryJob_)) {
    auto status = Connection::Unreachable;
    try { status = repositoryJob_.get(); } catch (...) {}
    const auto repo = std::ranges::find(repositories_, checkingSlug_, &Repository::slug);
    if (repo != repositories_.end() && repo->connection == Connection::Checking) repo->connection = status;
    checkingSlug_.clear();
  }
  if (ready(communityJob_)) {
    try { community_ = communityJob_.get(); }
    catch (...) { community_ = Connection::Unreachable; }
  }
  if (ready(updateJob_)) {
    try { upstreamVersions_ = updateJob_.get(); }
    catch (...) { upstreamVersions_ = {}; }
    checkedUpdates_ = true;
  }
  if (ready(fontJob_)) {
    try {
      auto result = fontJob_.get();
      error_ = std::move(result.error);
      if (result.font) {
        if (result.installed) {
          installed_[result.font->id] = result.font->catalogVersion;
          fontChanged_ = true;
        }
        sample_ = std::move(result.font);
        // The Vulkan atlas is prepared before this frame's service updates.
        FrameRequests::redraw();
      }
    } catch (const std::exception& error) { error_ = error.what(); }
    downloadId_.clear();
  }
}

} // namespace ImGuiStudio

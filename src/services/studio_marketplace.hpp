#pragma once

#include "imguistudio/project/studio_project_fonts.hpp"

#include <atomic>
#include "studio_frame_requests.hpp"
#include <map>
#include <span>

namespace ImGuiStudio {

enum class MarketplaceSource { Studio, Community };

struct MarketplaceTypeface {
  const char* id;
  const char* family;
  const char* style;
  const char* release;
  const char* fontUrl;
  const char* fontHash;
  const char* noticeUrl;
  const char* noticeHash;
};

std::span<const MarketplaceTypeface> marketplaceTypefaces();

class StudioMarketplace {
 public:
  enum class Connection { Unknown, Checking, Reachable, InvalidListing, Unreachable };
  static Connection assessCommunityListing(long status, bool complete, std::string_view body);

  void load(std::filesystem::path state);
  void poll();
  bool includes(MarketplaceSource source) const { return enabled_[static_cast<size_t>(source)]; }
  void setIncluded(MarketplaceSource source, bool included);
  void checkCommunity();
  Connection communityConnection() const { return community_; }
  enum class SourceResult { Saved, InvalidUrl, Duplicate, Full, StorageError };
  struct Repository {
    std::string slug;
    Connection connection = Connection::Unknown;
  };
  static std::optional<std::string> repositorySlug(std::string_view url);
  static Connection assessRepository(long status, bool complete, std::string_view body, std::string_view slug);
  std::span<const Repository> repositories() const { return repositories_; }
  SourceResult addRepository(std::string_view url);
  bool removeRepository(std::string_view slug);
  bool checkingRepository() const { return repositoryJob_.valid(); }
  void checkRepository(std::string_view slug);
  void checkUpdates(bool knobsInstalled);
  bool checkingUpdates() const { return updateJob_.valid(); }
  bool checkedUpdates() const { return checkedUpdates_; }
  const std::array<std::string,3>& upstreamVersions() const { return upstreamVersions_; }

  const ProjectFontAsset* sample() const { return sample_ ? &*sample_ : nullptr; }
  bool installed(std::string_view id) const { return installed_.contains(id); }
  bool updateAvailable(const MarketplaceTypeface& face) const;
  const std::string& installedVersion(const MarketplaceTypeface& face) const;
  void download(const MarketplaceTypeface& face, bool install);
  void remove(const MarketplaceTypeface& face);
  void cancelDownload() { cancelFont_.store(true); }
  bool busy() const { return fontJob_.valid(); }
  bool canDownload() const;
  std::string_view downloadId() const { return downloadId_; }
  void clearSample() { sample_.reset(); }
  bool takeFontChange() { return std::exchange(fontChanged_,false); }
  const std::string& error() const { return error_; }
  ~StudioMarketplace();

 private:
  struct DownloadResult {
    std::optional<ProjectFontAsset> font;
    bool installed = false;
    std::string error;
  };
  std::filesystem::path state_;
  std::array<bool,2> enabled_{true,true};
  Connection community_ = Connection::Unknown;
  std::atomic<bool> cancelQueries_{false}, cancelFont_{false};
  bool saveRepositories(const std::vector<Repository>& proposed);
  std::vector<Repository> repositories_;
  std::string checkingSlug_;
  FrameRequests::Job<Connection> repositoryJob_;
  FrameRequests::Job<Connection> communityJob_;
  FrameRequests::Job<std::array<std::string,3>> updateJob_;
  FrameRequests::Job<DownloadResult> fontJob_;
  std::array<std::string,3> upstreamVersions_{};
  std::map<std::string,std::string,std::less<>> installed_;
  std::optional<ProjectFontAsset> sample_;
  std::string downloadId_, error_;
  bool fontChanged_ = false, checkedUpdates_ = false;
};

} // namespace ImGuiStudio

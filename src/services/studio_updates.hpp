#pragma once

#include "imguistudio/project/studio_project_io.hpp"
#include "studio_assistant_http.hpp"

#include "studio_frame_requests.hpp"
#include <string_view>
#include <utility>

namespace ImGuiStudio {

inline constexpr char studioReleasesPage[] = "https://github.com/OpenAPI-Lab/ImGui-Studio/releases";

struct StudioRelease {
  std::string version, notes, page, assetName, assetUrl, sha256;
  size_t assetSize = 0;
  bool preview = false;
};

std::optional<StudioRelease> selectStudioUpdate(const Json& releases, std::string_view currentVersion,
                                               bool includePreviews, std::string_view windowsArchitecture);

std::optional<std::string> latestDearImGuiTag(const Json& release);
std::optional<int> compareStudioVersions(std::string_view lhs, std::string_view rhs);

struct StudioUpdatePreferences {
  bool checkOnStartup = false;
  bool includePreviews = false;
};

class StudioUpdates {
 public:
  enum class Status { Idle, Checking, Current, Available, Downloading, Downloaded, CheckFailed,
                      DownloadFailed, ChecksumMismatch, SaveFailed };

  ~StudioUpdates();
  void load(const std::filesystem::path& state);
  bool savePreferences(StudioUpdatePreferences preferences);
  void check(bool startup = false);
  void download();
  void checkDearImGui();
  bool checkingDearImGui() const { return dearImGuiJob_.valid(); }
  bool checkedDearImGui() const { return dearImGuiChecked_; }
  const std::optional<std::string>& dearImGuiTag() const { return dearImGuiTag_; }
  void poll();
  void cancel() { cancelled_.store(true); }
  bool busy() const { return job_.valid(); }
  bool takeNotice() { return std::exchange(notice_, false); }
  const StudioUpdatePreferences& preferences() const { return preferences_; }
  const std::optional<StudioRelease>& release() const { return release_; }
  const std::vector<StudioRelease>& recentReleases() const { return recent_; }
  Status status() const { return status_; }
  size_t downloadedBytes() const { return progress_.received.load(); }
  const std::filesystem::path& installer() const { return installer_; }
  bool showDownloadFolder() const;

 private:
  struct Result {
    Status status;
    std::optional<StudioRelease> release;
    std::filesystem::path installer;
    std::vector<StudioRelease> recent{};
  };
  StudioUpdatePreferences preferences_;
  std::filesystem::path state_, installer_;
  std::optional<StudioRelease> release_;
  std::vector<StudioRelease> recent_;
  Status status_ = Status::Idle;
  bool startup_ = false;
  bool notice_ = false;
  std::atomic<bool> cancelled_{false};
  HttpDownloadProgress progress_;
  FrameRequests::Job<Result> job_;
  std::atomic<bool> cancelDearImGui_{false};
  bool dearImGuiChecked_ = false;
  std::optional<std::string> dearImGuiTag_;
  FrameRequests::Job<std::optional<std::string>> dearImGuiJob_;
};

} // namespace ImGuiStudio

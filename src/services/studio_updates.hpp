#pragma once

#include "imguistudio/project/studio_project_io.hpp"
#include "studio_assistant_http.hpp"

#include <future>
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
  void poll();
  void cancel() { cancelled_.store(true); }
  bool busy() const { return job_.valid(); }
  bool takeNotice() { return std::exchange(notice_, false); }
  const StudioUpdatePreferences& preferences() const { return preferences_; }
  const std::optional<StudioRelease>& release() const { return release_; }
  Status status() const { return status_; }
  const std::filesystem::path& installer() const { return installer_; }
  bool showDownloadFolder() const;

 private:
  struct Result {
    Status status;
    std::optional<StudioRelease> release;
    std::filesystem::path installer;
  };
  StudioUpdatePreferences preferences_;
  std::filesystem::path state_, installer_;
  std::optional<StudioRelease> release_;
  Status status_ = Status::Idle;
  bool startup_ = false;
  bool notice_ = false;
  std::atomic<bool> cancelled_{false};
  std::future<Result> job_;
};

} // namespace ImGuiStudio

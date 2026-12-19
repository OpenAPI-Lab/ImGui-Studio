#pragma once

#include "studio_updates.hpp"
#include <chrono>
#include <map>
#include <set>
#include <span>

namespace ImGuiStudio {

inline constexpr char studioNewsEndpoint[] =
  "https://raw.githubusercontent.com/OpenAPI-Lab/ImGui-Studio/main/announcements/catalog.txt";
inline constexpr size_t studioNewsLimit = 1024 * 1024;
using NewsTime = std::chrono::sys_seconds;

struct NewsText { std::string title, content, link; };

struct StudioAnnouncement {
  std::string id, category, priority, minimum, maximum, state, replaces;
  NewsTime published{};
  std::optional<NewsTime> expires;
  std::map<std::string, NewsText, std::less<>> translations;

  const NewsText& text(std::string_view language) const;
  bool active(NewsTime now, std::string_view version) const;
};

struct NewsCatalog {
  uint64_t revision{};
  bool complete = true;
  std::vector<StudioAnnouncement> entries;
};

std::optional<NewsTime> parseNewsTime(std::string_view text);
std::optional<NewsCatalog> parseNewsCatalog(std::string_view bytes);
bool acceptsNewsCatalog(const NewsCatalog* current, const NewsCatalog& incoming);

class StudioNews {
 public:
  using Fetcher = decltype(&fetchAnnouncementCatalog);
  explicit StudioNews(Fetcher fetcher = fetchAnnouncementCatalog) : fetcher_(fetcher) {}
  ~StudioNews();
  void load(const std::filesystem::path& state);
  void poll();
  std::optional<double> nextDelay() const;
  std::vector<const StudioAnnouncement*> active() const;
  bool read(std::string_view key) const { return read_.contains(key); }
  bool markRead(std::span<const std::string> keys);
  bool saveFailed() const { return saveFailed_; }
  static std::string updateKey(const StudioRelease& release) { return "UPDATE=" + release.version; }

 private:
  bool saveRead(const std::set<std::string, std::less<>>& entries);
  void prune();
  struct Fetch { AssistantHttpResult response; std::optional<NewsCatalog> catalog; };
  std::filesystem::path state_;
  std::optional<NewsCatalog> catalog_;
  std::string etag_;
  std::set<std::string, std::less<>> read_;
  bool saveFailed_ = false;
  std::chrono::steady_clock::time_point next_{};
  std::atomic<bool> cancel_{false};
  Fetcher fetcher_;
  FrameRequests::Job<Fetch> job_;
};
} // namespace ImGuiStudio

#pragma once

#include "imguistudio/services/studio_assistant_api.hpp"
#include <atomic>
#include <cstdint>
#include <functional>
#include <string_view>

namespace ImGuiStudio {

struct AssistantHttpResult {
  std::string body, error;
  long status = 0;
  std::string etag{};
};

struct HttpDownloadProgress {
  std::atomic_size_t received{0};
};

bool assistantHttpAvailable();
AssistantHttpResult sendAssistantHttp(const AssistantRequest& request, const std::atomic<bool>& cancel);
bool catalogHttpAvailable();
AssistantHttpResult downloadCatalogFile(const std::string& url, const std::atomic<bool>& cancel);
AssistantHttpResult downloadIsepArtifact(const std::string& url, uint64_t length,
    const std::atomic<bool>& cancel, const std::function<void(std::string_view)>& sink);
AssistantHttpResult fetchCatalogListing(const char* url, const std::atomic<bool>& cancel);
bool updateHttpAvailable();
AssistantHttpResult fetchAnnouncementCatalog(const char* url, const std::atomic<bool>& cancel,
                                            size_t limit, std::string_view etag);
AssistantHttpResult fetchUpdateResource(const std::string& url, const std::atomic<bool>& cancel,
                                       size_t limit, bool followRedirects, HttpDownloadProgress* progress = nullptr);

} // namespace ImGuiStudio

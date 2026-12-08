#pragma once

#include "imguistudio/services/studio_assistant_api.hpp"
#include <atomic>

namespace ImGuiStudio {

struct AssistantHttpResult {
  std::string body, error;
  long status = 0;
};

struct HttpDownloadProgress {
  std::atomic_size_t received{0};
};

bool assistantHttpAvailable();
AssistantHttpResult sendAssistantHttp(const AssistantRequest& request, const std::atomic<bool>& cancel);
bool catalogHttpAvailable();
AssistantHttpResult downloadCatalogFile(const std::string& url, const std::atomic<bool>& cancel);
AssistantHttpResult fetchCatalogListing(const char* url, const std::atomic<bool>& cancel);
bool updateHttpAvailable();
AssistantHttpResult fetchUpdateResource(const std::string& url, const std::atomic<bool>& cancel,
                                       size_t limit, bool followRedirects, HttpDownloadProgress* progress = nullptr);

} // namespace ImGuiStudio

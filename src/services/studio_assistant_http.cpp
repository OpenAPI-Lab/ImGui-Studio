#include "studio_assistant_http.hpp"
#include "studio_frame_requests.hpp"

#if defined(STUDIO_HTTP_CURL)
#include <curl/curl.h>
#include <memory>
#include <chrono>
#endif

namespace ImGuiStudio {

#if defined(STUDIO_HTTP_CURL)
namespace {
struct CurlRuntime {
  CURLcode status = curl_global_init(CURL_GLOBAL_DEFAULT);
  ~CurlRuntime() { if (status == CURLE_OK) curl_global_cleanup(); }
};

struct ResponseBuffer {
  uint64_t limit;
  std::string text;
  const std::function<void(std::string_view)>* sink;
  uint64_t received = 0;
  bool tooLarge = false;
  std::exception_ptr failure;
};
size_t appendResponse(char* data, size_t size, size_t count, void* target) {
  auto& buffer = *static_cast<ResponseBuffer*>(target);
  if (size && count > (buffer.limit - buffer.received) / size) {
    buffer.tooLarge = true;
    return 0;
  }
  const auto bytes = size * count;
  try {
    if (buffer.sink) (*buffer.sink)({data, bytes});
    else buffer.text.append(data, bytes);
    buffer.received += bytes;
  } catch (...) { buffer.failure = std::current_exception(); return 0; }
  return bytes;
}
struct TransferState {
  const std::atomic<bool>& cancel;
  HttpDownloadProgress* progress;
  std::chrono::steady_clock::time_point lastUpdate{};
};

int reportProgress(void* state, curl_off_t, curl_off_t downloaded, curl_off_t, curl_off_t) {
  auto& transfer=*static_cast<TransferState*>(state);
  if (transfer.cancel.load()) return 1;
  if (transfer.progress && downloaded > 0) {
    const auto bytes=static_cast<size_t>(downloaded);
    const auto now=std::chrono::steady_clock::now();
    if (bytes!=transfer.progress->received.load() &&
        now-transfer.lastUpdate >= std::chrono::milliseconds(100)) {
      transfer.progress->received.store(bytes);
      transfer.lastUpdate=now;
      FrameRequests::redraw();
    }
  }
  return 0;
}
AssistantHttpResult performStudioHttp(const AssistantRequest& request, const std::atomic<bool>& cancel,
                                      const char* protocols, uint64_t limit = 2 * 1024 * 1024,
                                      bool followRedirects = false, long timeout = 120000L,
                                      HttpDownloadProgress* progress = nullptr,
                                      const std::function<void(std::string_view)>* sink = nullptr,
                                      bool conditional = false) {
  static const CurlRuntime runtime;
  if (cancel.load()) return {{}, "Consulta cancelada."};
  if (runtime.status != CURLE_OK) return {{}, "No se pudo inicializar libcurl."};
  std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), &curl_easy_cleanup);
  if (!curl) return {{}, "No se pudo preparar la consulta."};
  std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(nullptr, &curl_slist_free_all);
  for (const auto& header : request.headers) {
    auto* next = curl_slist_append(headers.get(), header.c_str());
    if (!next) return {{}, "No se pudieron preparar los encabezados de la consulta."};
    headers.release();
    headers.reset(next);
  }
  auto set = [&](CURLoption option, auto value) {
    return curl_easy_setopt(curl.get(), option, value) == CURLE_OK;
  };
  ResponseBuffer response{limit, {}, sink, 0, false, {}};
  TransferState transfer{cancel,progress};
  if (!set(CURLOPT_URL, request.url.c_str()) || !set(CURLOPT_HTTPHEADER, headers.get()) ||
      !set(CURLOPT_PROTOCOLS_STR, protocols) || !set(CURLOPT_FOLLOWLOCATION, followRedirects ? 1L : 0L) ||
      !set(CURLOPT_REDIR_PROTOCOLS_STR, "HTTPS") || !set(CURLOPT_MAXREDIRS, 5L) ||
      !set(CURLOPT_SSL_VERIFYPEER, 1L) || !set(CURLOPT_SSL_VERIFYHOST, 2L) ||
      !set(CURLOPT_NOPROXY, "localhost,127.0.0.1,::1") || !set(CURLOPT_NOSIGNAL, 1L) ||
      !set(CURLOPT_CONNECTTIMEOUT_MS, 5000L) || !set(CURLOPT_TIMEOUT_MS, timeout) ||
      (sink && (!set(CURLOPT_LOW_SPEED_LIMIT, 1L) || !set(CURLOPT_LOW_SPEED_TIME, 30L))) ||
      !set(CURLOPT_NOPROGRESS, 0L) || !set(CURLOPT_XFERINFOFUNCTION, &reportProgress) ||
      !set(CURLOPT_XFERINFODATA, &transfer) ||
      !set(CURLOPT_WRITEFUNCTION, &appendResponse) || !set(CURLOPT_WRITEDATA, &response))
    return {{}, "No se pudo configurar la consulta HTTP."};
  if (!request.body.empty() &&
      (!set(CURLOPT_POSTFIELDS, request.body.c_str()) ||
       !set(CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(request.body.size()))))
    return {{}, "No se pudo configurar el mensaje de la consulta."};
#if defined(_WIN32)
  if (!set(CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_NATIVE_CA)))
    return {{}, "No se pudo configurar el almacen de certificados de Windows."};
#endif
  const auto result = curl_easy_perform(curl.get());
  long status = 0;
  curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
  if (cancel.load()) return {{}, "Consulta cancelada."};
  if (response.failure && sink) std::rethrow_exception(response.failure);
  if (response.tooLarge) return {{}, "La respuesta del proveedor supera el limite de tamano.", status};
  if (result != CURLE_OK) return {{}, std::string("Error HTTP: ") + curl_easy_strerror(result), status};
  if (conditional && status == 304) return {{}, {}, status};
  if (status < 200 || status >= 300)
    return {{}, "El proveedor respondio HTTP " + std::to_string(status) + ".", status};
  struct curl_header* tag = nullptr;
  if (conditional && curl_easy_header(curl.get(),"ETag",0,CURLH_HEADER,-1,&tag)==CURLHE_OK &&
      tag->amount==1 && std::string_view(tag->value).size()<=256)
    return {std::move(response.text), {}, status, tag->value};
  return {std::move(response.text), {}, status};
}
}
#endif

#if defined(STUDIO_ASSISTANT_CURL)
bool assistantHttpAvailable() { return true; }
AssistantHttpResult sendAssistantHttp(const AssistantRequest& request, const std::atomic<bool>& cancel) {
  return performStudioHttp(request, cancel, "HTTP,HTTPS");
}
#else
bool assistantHttpAvailable() { return false; }
AssistantHttpResult sendAssistantHttp(const AssistantRequest&, const std::atomic<bool>&) {
  return {{}, "Este editor se compilo sin libcurl."};
}
#endif

#if defined(STUDIO_CATALOG_CURL)
bool catalogHttpAvailable() { return true; }
AssistantHttpResult downloadCatalogFile(const std::string& url, const std::atomic<bool>& cancel) {
  return performStudioHttp(AssistantRequest{url, {}, {"User-Agent: ImGui-Studio-Marketplace"}},
    cancel, "HTTPS", 2 * 1024 * 1024, false, 15000L);
}
AssistantHttpResult downloadIsepArtifact(const std::string& url, uint64_t length,
    const std::atomic<bool>& cancel, const std::function<void(std::string_view)>& sink) {
  const bool loopback = url.starts_with("http://127.0.0.1:") || url.starts_with("http://[::1]:");
  return performStudioHttp(AssistantRequest{url, {}, {"User-Agent: ImGui-Studio-ISEP"}},
    cancel, loopback ? "HTTP,HTTPS" : "HTTPS", length, false, 0L, nullptr, &sink);
}
AssistantHttpResult fetchCatalogListing(const char* url, const std::atomic<bool>& cancel) {
  return performStudioHttp(AssistantRequest{url, {}, {"User-Agent: ImGui-Studio-Marketplace"}},
    cancel, "HTTPS", 128 * 1024, false, 8000L);
}
#else
bool catalogHttpAvailable() { return false; }
AssistantHttpResult downloadCatalogFile(const std::string&, const std::atomic<bool>&) {
  return {{}, "Catalog downloads require libcurl."};
}
AssistantHttpResult downloadIsepArtifact(const std::string&, uint64_t, const std::atomic<bool>&,
    const std::function<void(std::string_view)>&) {
  return {{}, "Catalog downloads require libcurl."};
}
AssistantHttpResult fetchCatalogListing(const char*, const std::atomic<bool>&) {
  return {{}, "Catalog downloads require libcurl."};
}
#endif

#if defined(STUDIO_UPDATE_CURL)
bool updateHttpAvailable() { return true; }
AssistantHttpResult fetchAnnouncementCatalog(const char* url, const std::atomic<bool>& cancel,
                                            size_t limit, std::string_view etag) {
  AssistantRequest request{url, {}, {"User-Agent: ImGui-Studio-Announcements"}};
  if (!etag.empty()) request.headers.push_back("If-None-Match: "+std::string(etag));
  return performStudioHttp(request,cancel,"HTTPS",limit,false,10000L,nullptr,nullptr,true);
}
AssistantHttpResult fetchUpdateResource(const std::string& url, const std::atomic<bool>& cancel,
                                       size_t limit, bool followRedirects, HttpDownloadProgress* progress) {
  return performStudioHttp(
    AssistantRequest{url, {}, {"User-Agent: ImGui-Studio-Updater", "Accept: application/vnd.github+json"}},
    cancel, "HTTPS", limit, followRedirects, 120000L, progress);
}
#else
bool updateHttpAvailable() { return false; }
AssistantHttpResult fetchAnnouncementCatalog(const char*, const std::atomic<bool>&, size_t, std::string_view) {
  return {{}, "libcurl unavailable"};
}
AssistantHttpResult fetchUpdateResource(const std::string&, const std::atomic<bool>&, size_t, bool, HttpDownloadProgress*) {
  return {{}, "libcurl unavailable"};
}
#endif

} // namespace ImGuiStudio

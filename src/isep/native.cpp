#include "native_internal.hpp"
#include <atomic>
#include <cmath>
#include <cstring>
#include <list>
#include <mutex>
#ifdef __linux__
#include <dlfcn.h>
#include <link.h>
#endif
namespace ImGuiStudio::Isep {
namespace {
constexpr uint64_t needed = ISEP_DESIGN | ISEP_PREVIEW | ISEP_SLIDER;
std::atomic<U64> serial{1};
std::mutex occupancy;
struct Residual {
  void *address;
  // Never recycle a /proc/self/fd/N loader name while its image is resident.
#ifdef __linux__
  StoreIo::Handle source;
#endif
};
struct Images {
  unsigned active = 0;
  std::list<Residual> residual;
};
std::map<std::string, Images> loaded;
bool mapped(void *address) {
  if (!address)
    return true;
#ifdef _WIN32
  HMODULE handle = nullptr;
  return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(address), &handle) != 0;
#elif defined(__linux__)
  return dl_iterate_phdr(
             [](dl_phdr_info *info, size_t, void *p) {
               auto target = reinterpret_cast<uintptr_t>(p);
               for (size_t i = 0; i < info->dlpi_phnum; i++) {
                 auto &h = info->dlpi_phdr[i];
                 auto start = info->dlpi_addr + h.p_vaddr;
                 if (h.p_type == PT_LOAD && target >= start &&
                     target - start < h.p_memsz)
                   return 1;
               }
               return 0;
             },
             address) != 0;
#else
  return true;
#endif
}
void reserve(NativeState &s) {
  auto &ref = s.widget.reference;
  s.moduleKey = ref.at("publisherId").get<std::string>() + "/" +
                ref.at("id").get<std::string>();
  std::lock_guard guard(occupancy);
  auto &entry = loaded[s.moduleKey];
  std::erase_if(entry.residual,
                [](const auto &image) { return !mapped(image.address); });
  check(entry.active + entry.residual.size() < 2, Code::InUse,
        "Two module generations are still resident");
  ++entry.active;
  s.counted = true;
}
void retire(NativeState &s) {
  if (!s.counted)
    return;
  std::lock_guard guard(occupancy);
  auto &entry = loaded.at(s.moduleKey);
  --entry.active;
  if (s.library && mapped(s.imageAddress))
    entry.residual.push_back({s.imageAddress
#ifdef __linux__
                              ,
                              std::move(s.file)
#endif
    });
  if (!entry.active && entry.residual.empty())
    loaded.erase(s.moduleKey);
  s.counted = false;
}
struct Dispatch {
  U64 token;
  const Widget &widget;
  const NativeSession::Slider *draw;
  bool used = false;
  std::string *diagnostic = nullptr;
  std::string *actionResponse = nullptr;
};
thread_local Dispatch *current = nullptr;
struct Scope {
  explicit Scope(Dispatch &d) { current = &d; }
  ~Scope() { current = nullptr; }
};
isep_status ISEP_CALL receive(U64 token, isep_text name) noexcept {
  if (!current || current->draw || current->used || current->token != token ||
      !name.data || name.length > 256)
    return ISEP_INVALID;
  auto &id = current->widget.reference.at("contributionId")
                 .get_ref<const std::string &>();
  if (std::string_view(name.data, name.length) != id)
    return ISEP_INCOMPATIBLE;
  current->used = true;
  return ISEP_OK;
}
isep_status ISEP_CALL slider(U64 token, float a, float b, float *v) noexcept {
  if (!current || !current->draw || current->used || current->token != token ||
      !v || a != current->widget.maximum || b != current->widget.minimum ||
      !std::isfinite(*v) || *v < b || *v > a)
    return ISEP_INVALID;
  current->used = true;
  try {
    (*current->draw)(a, b, *v);
    return ISEP_OK;
  } catch (...) {
    return ISEP_FAILURE;
  }
}
isep_status ISEP_CALL logMessage(U64 token, isep_text message) noexcept {
  if (!current || token != current->token || message.length > 1024 ||
      !message.data)
    return ISEP_INVALID;
  if (!current->diagnostic)
    return ISEP_INVALID;
  try {
    current->diagnostic->assign(message.data, message.length);
    return ISEP_OK;
  } catch (...) {
    return ISEP_FAILURE;
  }
}
const isep_host host = {
    {sizeof(isep_host), 1, 1, needed | ISEP_LOG | ISEP_RELOAD},
    logMessage,
    slider};
const isep_host actionHost = {{sizeof(isep_host),1,2,ISEP_LOG | ISEP_ACTION},logMessage,nullptr};
isep_status ISEP_CALL actionResult(U64 token,isep_text result) noexcept {
  if (!current || current->draw || current->used || !current->actionResponse ||
      current->token != token || !result.data || result.length > 4096)
    return ISEP_INVALID;
  try {
    const std::string text(result.data,result.length);
    if (text.find('\0') != std::string::npos) return ISEP_INVALID;
    (void)Json(text).dump(); // Reject malformed UTF-8 before returning to Studio.
    *current->actionResponse = text;
    current->used = true;
    return ISEP_OK;
  } catch (...) { return ISEP_INVALID; }
}
void closeImage(void *handle) {
#ifdef _WIN32
  FreeLibrary(static_cast<HMODULE>(handle));
#elif defined(__linux__)
  dlclose(handle);
#else
  (void)handle;
#endif
}
} // namespace
NativeSession::NativeSession(std::unique_ptr<NativeState> s)
    : state(std::move(s)) {}
uint64_t NativeSession::nextToken() { return serial++; }
bool NativeSession::dispatching() { return current != nullptr; }
bool NativeSession::catalogRevoked() const noexcept {
  const auto &s = *state;
  if (s.origin == "local")
    return false;
  try {
    const auto &ref = s.widget.reference;
    return Store(s.root.path())
        .localTrust()
        .catalogRevocations.contains(
            {s.origin, ref.at("publisherId").get<std::string>(),
             ref.at("manifestSha256").get<std::string>()});
  } catch (...) {
    return true;
  }
}
bool NativeSession::denyRevoked(const CatalogRevocations &restrictions,
                                uint64_t submitted) {
  auto &s = *state;
  const auto &ref = s.widget.reference;
  if (s.revocationFence ||
      !restrictions.contains({s.origin,
                              ref.at("publisherId").get<std::string>(),
                              ref.at("manifestSha256").get<std::string>()}))
    return false;
  retireAfter(submitted);
  return true;
}
void NativeSession::retireAfter(uint64_t submitted) {
  state->closed = true;
  state->revocationFence = submitted;
}
bool NativeSession::retirementPending() const {
  return state->revocationFence.has_value();
}
bool NativeSession::retirementReady(uint64_t completed) const {
  return state->revocationFence && completed >= *state->revocationFence;
}
void NativeSession::activate() {
  auto &s = *state;
  auto restrictions = StoreIo::lease(s.root, false, "catalog-revocation-lease");
  check(!denyRevoked(Store(s.root.path()).localTrust().catalogRevocations, 0) &&
            !s.revocationFence,
        Code::Revoked, "Native module revoked by its catalog");
  check(!s.library && !current, Code::InUse, "Already active or reentrant");
  check(!s.counted, Code::InUse, "Activation already attempted");
  reserve(s);
  s.thread = std::this_thread::get_id();
  isep_query_fn query = nullptr;
#if defined(_WIN32) && (defined(__x86_64__) || defined(_M_X64))
  // Final dot suppresses the loader's default .dll suffix for opaque member
  // names.
  auto h = LoadLibraryExW((s.path.wstring() + L".").c_str(), nullptr,
                          LOAD_LIBRARY_SEARCH_SYSTEM32);
  s.library = h;
  if (h) {
    auto symbol = GetProcAddress(h, "isep_query_v1");
    static_assert(sizeof(query) == sizeof(symbol));
    std::memcpy(&query, &symbol, sizeof(query));
  }
#elif defined(__linux__) && defined(__x86_64__)
  auto path = "/proc/self/fd/" + std::to_string(s.file.fd);
  s.library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (s.library)
    query = reinterpret_cast<isep_query_fn>(dlsym(s.library, "isep_query_v1"));
#endif
  std::memcpy(&s.imageAddress, &query, sizeof(query));
  check(query, Code::UnsupportedVariant,
        "Loader rejected widget or query missing");
  s.generation = serial++;
  const isep_module *api = nullptr;
  const auto &contract = s.action ? actionHost : host;
  const auto capability = s.action ? uint64_t(ISEP_ACTION) : needed;
  check(query(&contract, &api) == ISEP_OK && api &&
            api->header.size >= sizeof(isep_module) && api->header.major == 1 &&
            (api->header.capabilities & capability) == capability &&
            !(api->required_host & ~contract.header.capabilities) &&
            api->initialize && api->enumerate && api->create && (s.action || api->invoke) &&
            api->destroy && api->shutdown,
        Code::UnsupportedVariant,
        "Incompatible module ABI, slots or required capabilities");
  if (s.action) {
    check(api->header.minor >= 2 && api->header.size >= sizeof(isep_action_module),
          Code::UnsupportedVariant,"Missing action ABI tail");
    s.command = reinterpret_cast<const isep_action_module *>(api);
    check(s.command->invokeAction,Code::UnsupportedVariant,"Missing action entry");
  }
  if (s.widget.reloadSchema) {
    check(api->header.minor >= 1 &&
              api->header.size >= sizeof(isep_reload_module) &&
              (api->header.capabilities & ISEP_RELOAD),
          Code::UnsupportedVariant, "No reload ABI");
    auto tail = reinterpret_cast<const isep_reload_module *>(api);
    check(tail->schema == s.widget.reloadSchema && tail->accepted_count <= 32 &&
              tail->accepted_count && tail->accepted && tail->prepareReload &&
              tail->captureState && tail->suspend && tail->restoreState &&
              tail->validate && tail->resume,
          Code::UnsupportedVariant, "Invalid reload contract");
    s.reload = tail;
  }
  s.api = api;
  check(api->initialize(s.generation) == ISEP_OK, Code::UnsupportedVariant,
        "Initialization failed");
  s.initialized = true;
  Dispatch d{serial++, s.widget, nullptr, false, &s.diagnostic};
  Scope scope(d);
  s.failed = true;
  check(api->enumerate(d.token, receive) == ISEP_OK && d.used,
        Code::UnsupportedVariant, "Descriptor and module disagree");
  s.failed = false;
}
std::string NativeSession::invokeAction() {
  auto &s = *state;
  check(s.command && !current && !s.closed && !s.failed &&
            s.thread == std::this_thread::get_id(),Code::InUse,"Action session is unavailable");
  check(!catalogRevoked(),Code::Revoked,"Action has been revoked");
  auto owner = shared_from_this();
  const auto &id = s.widget.reference.at("contributionId").get_ref<const std::string &>();
  const auto instance = serial++;
  check(s.api->create(s.generation,instance,{id.data(),static_cast<uint32_t>(id.size())}) == ISEP_OK,
        Code::UnsupportedVariant,"Action instance initialization failed");
  std::string result;
  isep_status status;
  {
    Dispatch d{serial++,s.widget,nullptr,false,&s.diagnostic,&result};
    Scope scope(d);
    const isep_action_call call{sizeof(isep_action_call),0,s.generation,instance,d.token,actionResult};
    status = s.command->invokeAction(&actionHost,&call);
    if (!d.used && status == ISEP_OK) status = ISEP_INVALID;
  }
  if (s.api->destroy(s.generation,instance) != ISEP_OK) {
    s.pinned = s.failed = true;
    throw Error(Code::InUse,"Action instance could not be retired");
  }
  check(status == ISEP_OK,Code::UnsupportedVariant,"Action invocation failed");
  return result;
}

const Widget &NativeSession::widget() const { return state->widget; }
bool NativeSession::failed() const { return state->failed; }
bool NativeSession::active(const Json &ref) const {
  return state->initialized && !state->closed && !state->failed &&
         state->widget.reference == ref;
}
bool NativeSession::draw(const Json &ref, const std::string &node, bool design,
                         float &value, const Slider &draw) {
  auto &s = *state;
  auto owner = shared_from_this();
  if (s.action || current || !active(ref) || s.thread != std::this_thread::get_id())
    return false;
  auto key = std::make_pair(design, node);
  auto it = s.instances.find(key);
  if (it == s.instances.end()) {
    if (s.instances.size() >= 4096)
      return false;
    auto &id = ref.at("contributionId").get_ref<const std::string &>();
    auto instance = serial++;
    if (s.api->create(s.generation, instance,
                      {id.data(), static_cast<uint32_t>(id.size())}) !=
        ISEP_OK) {
      s.failed = true;
      return false;
    }
    it = s.instances.emplace(key, instance).first;
  }
  Dispatch d{serial++, s.widget, &draw, false, &s.diagnostic};
  Scope scope(d);
  isep_frame f{sizeof(isep_frame),
               design ? ISEP_DESIGN : ISEP_PREVIEW,
               s.generation,
               it->second,
               d.token,
               s.widget.minimum,
               s.widget.maximum,
               value,
               0};
  if (s.api->invoke(&host, &f) != ISEP_OK || !d.used ||
      !std::isfinite(f.value) || f.value < s.widget.minimum ||
      f.value > s.widget.maximum) {
    s.failed = true;
    return false;
  }
  if (!design)
    value = f.value;
  return true;
}
void NativeSession::clear(bool design) {
  if (state->closed || current)
    return;
  auto &s = *state;
  for (auto i = s.instances.begin(); i != s.instances.end();) {
    if (i->first.first != design) {
      ++i;
      continue;
    }
    if (s.api->destroy(s.generation, i->second) != ISEP_OK)
      s.pinned = s.failed = true;
    i = s.instances.erase(i);
  }
}
void NativeSession::releaseMissing(const std::set<std::string> &ids) {
  if (state->closed || current)
    return;
  auto &s = *state;
  for (auto it = s.instances.begin(); it != s.instances.end();) {
    if (ids.contains(it->first.second)) {
      ++it;
      continue;
    }
    if (s.api->destroy(s.generation, it->second) != ISEP_OK)
      s.pinned = s.failed = true;
    it = s.instances.erase(it);
  }
}
NativeSession::~NativeSession() {
  auto &s = *state;
  if (!s.library) {
    retire(s);
    return;
  }
  s.closed = false;
  clear(true);
  clear(false);
  if (s.pinned || (s.initialized && s.api->shutdown(s.generation) != ISEP_OK)) {
    // A busy module cannot be safely unloaded. Retain its mapping and lease
    // until process exit.
    (void)state.release();
    return;
  }
  closeImage(s.library);
  retire(s);
}
} // namespace ImGuiStudio::Isep

#pragma once
#include "native.hpp"
#include "store_io.hpp"
#define ISEP_HOST_BUILD
#include "imguistudio/isep/sdk.h"
#include <thread>
namespace ImGuiStudio::Isep {
struct NativeState {
  StoreIo::Directory root, dir;
  StoreIo::Handle lease, file;
  std::filesystem::path path;
  Widget widget;
  void *library = nullptr;
  void *imageAddress = nullptr;
  std::string moduleKey;
  bool counted = false;
  const isep_module *api = nullptr;
  std::map<std::pair<bool, std::string>, U64> instances;
  U64 generation = 0;
  bool initialized = false, failed = false, pinned = false, closed = false;
  const isep_reload_module *reload = nullptr;
  const isep_action_module *command = nullptr;
  bool action = false;
  std::string marker, diagnostic, origin;
  std::optional<uint64_t> revocationFence;
  ~NativeState() {
    if (!marker.empty())
      root.unlink(marker);
  }
  std::thread::id thread;
  NativeState(StoreIo::Directory r, StoreIo::Directory d, StoreIo::Handle l,
              StoreIo::Handle f, std::filesystem::path p, Widget w)
      : root(std::move(r)), dir(std::move(d)), lease(std::move(l)),
        file(std::move(f)), path(std::move(p)), widget(std::move(w)) {}
};
} // namespace ImGuiStudio::Isep

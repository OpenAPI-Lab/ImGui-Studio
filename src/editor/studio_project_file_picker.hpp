#pragma once

#include "imguistudio/project/studio_utf8_path.hpp"

#include <cstdlib>
#include <filesystem>

namespace ImGuiStudio {

inline std::filesystem::path projectFileHome() {
#ifdef _WIN32
  if (const auto* home = _wgetenv(L"USERPROFILE"); home && *home) return home;
#else
  if (const auto* home = std::getenv("HOME"); home && *home) return home;
#endif
  std::error_code error;
  return std::filesystem::current_path(error);
}

} // namespace ImGuiStudio

#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace ImGuiStudio {

inline std::filesystem::path pathFromUtf8(std::string_view text) {
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

inline std::filesystem::path pathFromUtf8(std::u8string_view text) {
  return std::filesystem::path(text);
}

inline std::string pathToUtf8(const std::filesystem::path& path, bool generic = false) {
  const auto utf8 = generic ? path.generic_u8string() : path.u8string();
  return {reinterpret_cast<const char*>(utf8.data()), utf8.size()};
}

} // namespace ImGuiStudio

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace ImGuiStudio {

enum class FilePickMode { Open, Save, Directory };
struct FilePickRequest {
  FilePickMode mode;
  std::string title;
  std::filesystem::path folder;
  std::string filename;
  std::vector<std::string> extensions;
};
struct FilePickResult {
  std::filesystem::path path;
  bool unavailable = false;
};

// An empty path with unavailable == false represents cancellation.
FilePickResult pickNativeFile(const FilePickRequest& request);

} // namespace ImGuiStudio

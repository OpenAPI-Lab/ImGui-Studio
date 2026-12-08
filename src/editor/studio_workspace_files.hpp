#pragma once

#include "imguistudio/project/studio_project_io.hpp"
#include <map>

namespace ImGuiStudio {

inline constexpr size_t workspaceTextLimit = 512 * 1024;

inline bool workspaceInternalPath(const std::filesystem::path& name) {
  auto text = pathToUtf8(name);
  for (auto& ch : text) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
  return text == ".git" || text.ends_with(".imguistudio") || text.ends_with(".isfs.lock") ||
    (text.starts_with(".isfs-") && text.ends_with(".tmp"));
}

inline std::optional<std::filesystem::path> workspaceFile(const std::filesystem::path& root,
    const std::string& name, bool missingAllowed = false) {
  if (root.empty() || name.empty() || name.find_first_of("\\:") != std::string::npos ||
      name.find('\0') != std::string::npos) return {};
  const auto relative = pathFromUtf8(name);
  if (relative.has_root_path()) return {};
  auto path = root;
  for (const auto& part : relative) {
    if (part.empty() || part == "." || part == ".." || workspaceInternalPath(part)) return {};
    path /= part;
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (status.type() == std::filesystem::file_type::not_found && missingAllowed && path == root / relative)
      return path;
    if (error || std::filesystem::is_symlink(status)) return {};
    const auto canonical = std::filesystem::canonical(path, error);
    const auto toRoot = canonical.lexically_relative(root);
    if (error || toRoot.empty() || *toRoot.begin() == "..") return {};
  }
  std::error_code error;
  if (!std::filesystem::is_regular_file(path, error)) return {};
  return path;
}

inline std::map<std::string, std::filesystem::path> workspaceFiles(
    const std::filesystem::path& projectPath, const Json& workspace) {
  std::map<std::string, std::filesystem::path> files;
  if (projectPath.empty() || !workspace.is_object()) return files;
  std::error_code error;
  const auto root = std::filesystem::canonical(projectPath.parent_path(), error);
  if (error) return files;
  const auto add = [&](const std::string& name) {
    if (auto path = workspaceFile(root, name); path && !std::filesystem::equivalent(*path, projectPath, error))
      files.emplace(name, std::move(*path));
  };
  if (const auto tracked = workspace.find("files"); tracked != workspace.end() && tracked->is_array()) {
    for (const auto& name : *tracked) {
      if (files.size() >= 1024) break;
      if (name.is_string()) add(name.get<std::string>());
    }
  }
  if (const auto adopt = workspace.find("adoptExisting"); adopt != workspace.end() && *adopt == true) {
    std::filesystem::recursive_directory_iterator item(root, std::filesystem::directory_options::skip_permission_denied, error), end;
    for (size_t visited = 0; !error && item != end && visited < 4096 && files.size() < 1024;
         ++visited, item.increment(error)) {
      std::error_code typeError;
      if (item.depth() >= 12 || item->is_symlink(typeError) || workspaceInternalPath(item->path().filename()))
        item.disable_recursion_pending();
      if (item->is_regular_file(typeError)) add(pathToUtf8(item->path().lexically_relative(root), true));
    }
  }
  return files;
}

inline const Json& workspaceMetadata(const StudioProject& project) {
  static const Json empty = Json::object();
  const auto value = project.source.find("studioWorkspace");
  return value != project.source.end() && value->is_object() ? *value : empty;
}

inline bool workspaceIncludes(const Json& workspace, std::string_view name) {
  const auto adopt = workspace.find("adoptExisting");
  if (adopt != workspace.end() && *adopt == true) return true;
  const auto files = workspace.find("files");
  return files != workspace.end() && files->is_array() &&
    std::any_of(files->begin(), files->end(), [&](const auto& file) { return file == name; });
}

} // namespace ImGuiStudio

#pragma once

#include "imguistudio/project/studio_project_io.hpp"

namespace ImGuiStudio {

struct EditorLayout {
  float leftWidth = 260, inspectorWidth = 300;
  float hierarchyHeight = 0, codeHeight = 0; // Zero uses the automatic height.
  bool widgets = true, hierarchy = true, inspector = true, code = true, canvasOnly = false;
};

inline EditorLayout loadEditorLayout(const std::filesystem::path& state) {
  EditorLayout layout;
  const auto file = readTextFile(state / "layout.json", 4096);
  if (!file) return layout;
  const auto data = Json::parse(file.text, nullptr, false);
  if (!data.is_object()) return layout;
  const auto dimension = [&](const char* key, float& target, float minimum, bool automatic = false) {
    const auto value = data.find(key);
    if (value == data.end() || !value->is_number()) return;
    const auto number = value->get<double>();
    if ((automatic && number == 0) || (number >= minimum && number <= 16384)) target = static_cast<float>(number);
  };
  const auto visibility = [&](const char* key, bool& target) {
    const auto value = data.find(key);
    if (value != data.end() && value->is_boolean()) target = value->get<bool>();
  };
  dimension("leftWidth", layout.leftWidth, 120);
  dimension("inspectorWidth", layout.inspectorWidth, 120);
  dimension("hierarchyHeight", layout.hierarchyHeight, 100, true);
  dimension("codeHeight", layout.codeHeight, 100, true);
  visibility("widgets", layout.widgets);
  visibility("hierarchy", layout.hierarchy);
  visibility("inspector", layout.inspector);
  visibility("code", layout.code);
  visibility("canvasOnly", layout.canvasOnly);
  return layout;
}

inline ProjectSaveResult saveEditorLayout(const std::filesystem::path& state, const EditorLayout& layout) {
  const Json data{{"leftWidth", layout.leftWidth}, {"inspectorWidth", layout.inspectorWidth},
    {"hierarchyHeight", layout.hierarchyHeight}, {"codeHeight", layout.codeHeight},
    {"widgets", layout.widgets}, {"hierarchy", layout.hierarchy}, {"inspector", layout.inspector},
    {"code", layout.code}, {"canvasOnly", layout.canvasOnly}};
  return writeTextFileAtomically(data.dump(2) + "\n", state / "layout.json", 4096);
}

} // namespace ImGuiStudio

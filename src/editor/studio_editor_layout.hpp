#pragma once

#include "imguistudio/project/studio_project_io.hpp"

#include <array>

namespace ImGuiStudio {

enum class EditorPanel { Widgets, Hierarchy, Inspector, Code };
inline constexpr std::array editorPanelKeys{"widgets", "hierarchy", "inspector", "code"};

struct PanelPlacement {
  bool floating = false;
  bool folded = false;
  float x = 0, y = 0, width = 260, height = 220;
};

struct EditorLayout {
  float leftWidth = 260, inspectorWidth = 300;
  float hierarchyHeight = 0, codeHeight = 0; // Zero uses the automatic height.
  bool widgets = true, hierarchy = true, inspector = true, code = false, canvasOnly = false;
  std::array<PanelPlacement, editorPanelKeys.size()> placements{};
  PanelPlacement& panel(EditorPanel id) { return placements[static_cast<size_t>(id)]; }
  const PanelPlacement& panel(EditorPanel id) const { return placements[static_cast<size_t>(id)]; }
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
  if (const auto panels = data.find("placements"); panels != data.end() && panels->is_object()) {
    for (size_t i = 0; i < editorPanelKeys.size(); ++i) {
      const auto entry = panels->find(editorPanelKeys[i]);
      if (entry == panels->end() || !entry->is_object()) continue;
      const auto flag = [&](const char* key) {
        const auto value = entry->find(key);
        return value != entry->end() && *value == true;
      };
      const auto box = entry->find("bounds");
      auto& panel = layout.placements[i];
      panel.folded = flag("folded");
      if (!flag("floating") || box == entry->end() || !box->is_array() || box->size() != 4) continue;
      if (!std::all_of(box->begin(), box->end(), [](const auto& value) {
        return value.is_number() && value >= 0 && value <= 16384;
      }) || (*box)[2] < 1 || (*box)[3] < 1) continue;
      panel.floating = true;
      panel.x = (*box)[0].get<float>(); panel.y = (*box)[1].get<float>();
      panel.width = (*box)[2].get<float>(); panel.height = (*box)[3].get<float>();
    }
  }
  return layout;
}

inline ProjectSaveResult saveEditorLayout(const std::filesystem::path& state, const EditorLayout& layout) {
  Json data{{"leftWidth", layout.leftWidth}, {"inspectorWidth", layout.inspectorWidth},
    {"hierarchyHeight", layout.hierarchyHeight}, {"codeHeight", layout.codeHeight},
    {"widgets", layout.widgets}, {"hierarchy", layout.hierarchy}, {"inspector", layout.inspector},
    {"code", layout.code}, {"canvasOnly", layout.canvasOnly}};
  for (size_t i = 0; i < editorPanelKeys.size(); ++i) {
    const auto& panel = layout.placements[i];
    data["placements"][editorPanelKeys[i]] = {{"floating", panel.floating}, {"folded", panel.folded},
      {"bounds", {panel.x, panel.y, panel.width, panel.height}}};
  }
  return writeTextFileAtomically(data.dump(2) + "\n", state / "layout.json", 4096);
}

} // namespace ImGuiStudio

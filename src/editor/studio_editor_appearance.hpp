#pragma once

#include "studio_design.hpp"
#include "imguistudio/project/studio_project_io.hpp"

#include <array>

namespace ImGuiStudio {

struct EditorPalette {
  const char* id;
  const char* name;
  unsigned workspace, panel, surface, border, accent;
  bool light = false;
  unsigned text = 0, secondary = 0, focus = 0;
};

inline constexpr std::array<EditorPalette, 7> editorPalettes{{
  {"midnight", "Midnight", 0x0b1422, 0x111c2c, 0x1a2a41, 0x324962, 0x419dff},
  {"graphite", "Graphite", 0x16181c, 0x202329, 0x30353f, 0x444b58, 0xe6ad68},
  {"ocean", "Ocean", 0x101d27, 0x172a37, 0x243e4f, 0x38586b, 0x66d8e9},
  {"forest", "Forest", 0x131d18, 0x1c2a22, 0x2c4033, 0x415a48, 0x91d7a3},
  {"plum", "Plum", 0x1c1625, 0x281f35, 0x392c4a, 0x564167, 0xcda4f5},
  {"porcelain", "Porcelain", 0xe5eaf1, 0xf7f9fc, 0xe3e9f1, 0xb5c3d7, 0x265fab, true},
  {"studio", "Studio", 0x0a101a, 0x101822, 0x202b39, 0x415066, 0x1478ef},
}};

struct EditorAppearance {
  size_t palette = editorPalettes.size() - 1;
  struct CustomPalette {
    std::string name;
    Json colors;
    EditorPalette paint{};
  };
  CustomPalette custom, previousCustom;
  bool useCustom = false;

  EditorPalette activePalette() const {
    if (!useCustom) return editorPalettes[palette];
    auto paint = custom.paint;
    paint.name = custom.name.c_str();
    return paint;
  }
  static std::optional<CustomPalette> parseCustom(std::string name, const Json& colors) {
    if (name.empty() || name.size() > 100 || !colors.is_object() || colors.size() != 9 ||
        !colors.value("light", Json()).is_boolean()) return {};
    for (auto role : {"workspace","panel","surface","border","accent","text","secondary","focus"})
      if (!colors.contains(role) || !colors.at(role).is_number_unsigned() || colors.at(role) > 0xffffffu)
        return {};
    return CustomPalette{std::move(name), colors,
      {"isep", nullptr, colors.at("workspace"), colors.at("panel"), colors.at("surface"),
        colors.at("border"), colors.at("accent"), colors.at("light"), colors.at("text"),
        colors.at("secondary"), colors.at("focus")}};
  }
  bool setCustom(std::string name, const Json& colors) {
    auto next = parseCustom(std::move(name), colors);
    if (!next) return false;
    if (custom.name != next->name || custom.colors != next->colors)
      previousCustom = std::move(custom);
    custom = std::move(*next);
    useCustom = true;
    return true;
  }
  void restoreCustom() {
    if (!previousCustom.name.empty()) {
      std::swap(custom, previousCustom);
      useCustom = true;
    }
  }
};

inline EditorAppearance loadEditorAppearance(const std::filesystem::path& state) {
  EditorAppearance appearance;
  const auto file = readTextFile(state / "appearance.json", 4096);
  if (!file) return appearance;
  const auto parsed = Json::parse(file.text, nullptr, false);
  if (!parsed.is_object()) return appearance;
  if (const auto name = parsed.find("palette"); name != parsed.end() && name->is_string()) {
    for (size_t i = 0; i < editorPalettes.size(); ++i)
      if (*name == editorPalettes[i].id) appearance.palette = i;
  }
  if (const auto custom = parsed.find("isepPalette"); custom != parsed.end() && custom->is_object() &&
      custom->value("name", Json()).is_string() &&
      appearance.setCustom(custom->at("name"), custom->value("colors", Json())))
    appearance.useCustom = custom->value("active", Json()) == true;
  if (const auto previous = parsed.find("previousIsepPalette"); previous != parsed.end() &&
      previous->is_object() && previous->value("name", Json()).is_string())
    if (auto palette = EditorAppearance::parseCustom(previous->at("name"), previous->value("colors", Json())))
      appearance.previousCustom = std::move(*palette);
  return appearance;
}

inline ProjectSaveResult saveEditorAppearance(const std::filesystem::path& state, const EditorAppearance& appearance) {
  Json contents{{"palette", editorPalettes[appearance.palette].id}};
  if (!appearance.custom.name.empty())
    contents["isepPalette"] = {{"name", appearance.custom.name}, {"colors", appearance.custom.colors},
                              {"active", appearance.useCustom}};
  if (!appearance.previousCustom.name.empty())
    contents["previousIsepPalette"] = {{"name", appearance.previousCustom.name},
                                      {"colors", appearance.previousCustom.colors}};
  return writeTextFileAtomically(contents.dump(2) + "\n", state / "appearance.json", 4096);
}

inline ImVec4 editorColor(unsigned rgb) {
  return ImVec4(((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f,
                (rgb & 255) / 255.0f, 1.0f);
}

struct ShellColors {
  ImVec4 title, menu, actions, rail, footer, selected, rule, field, text, secondary;
};

inline ImVec4 shellMix(ImVec4 a, ImVec4 b, float t) {
  return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,1};
}

inline ShellColors shellColors(const EditorAppearance& appearance) {
  const auto& p = appearance.activePalette();
  if (std::string_view(p.id) == "studio")
    return {editorColor(0x0d141c),editorColor(0x121a25),editorColor(0x151d28),
      editorColor(0x0e151d),editorColor(0x141c27),editorColor(0x006bfb),editorColor(0x293545),
      editorColor(0x192635),editorColor(0xeef2f8),editorColor(0xb5c1cf)};
  const auto panel = editorColor(p.panel), workspace = editorColor(p.workspace), surface = editorColor(p.surface);
  return {shellMix(workspace,panel,.35f),panel,shellMix(panel,surface,.28f),
    shellMix(workspace,panel,.45f),shellMix(panel,surface,.20f),editorColor(p.accent),
    shellMix(panel,editorColor(p.border),.65f),surface,editorColor(appearance.useCustom ? p.text : (p.light ? 0x182334 : 0xedf2fa)),
    editorColor(appearance.useCustom ? p.secondary : (p.light ? 0x495568 : 0x9daec1))};
}

struct StudioStatusColors {
  ImVec4 success, error, busy, neutral;
};

inline StudioStatusColors studioStatusColors(const EditorAppearance& appearance) {
  const auto shell = shellColors(appearance);
  const auto light = appearance.activePalette().light;
  return {editorColor(light ? 0x13764c : 0x23c58b),editorColor(light ? 0xa52637 : 0xef6268),
    shell.selected,shell.secondary};
}

struct WorkspacePanelColors {
  ImVec4 bodyTop, bodyBottom, headerTop, headerBottom, outline, rim;
  ImVec4 category, categoryHover, subsection, row, input, well, shadow;
};

inline WorkspacePanelColors workspacePanelColors(const EditorAppearance& appearance, bool sideColumn = false) {
  const auto& palette = appearance.activePalette();
  const auto header = [sideColumn](ImVec4 color, ImVec4 background) {
    return sideColumn ? studioTint(color,background,.48f) : color;
  };
  if (std::string_view(palette.id) == "studio")
    return {editorColor(0x151f2a),{12.f/255,18.f/255,26.f/255,.96f},header(editorColor(0x202a38),editorColor(0x101620)),editorColor(0x141c27),
      editorColor(0x2e394a),editorColor(0x3d4b5b),editorColor(0x19232f),editorColor(0x29394d),
      editorColor(0x16202d),editorColor(0x1a2532),editorColor(0x1c2632),editorColor(0x0e1620),{0,0,0,.24f}};
  const auto workspace = editorColor(palette.workspace);
  const auto base = editorColor(palette.panel);
  const auto surface = editorColor(palette.surface);
  const auto edge = editorColor(palette.border);
  const auto accent = editorColor(palette.accent);
  const auto light = ImVec4(1,1,1,1);
  auto distant = shellMix(base,workspace,.48f);
  distant.w = .97f;
  return {shellMix(base,surface,.32f),distant,
    header(shellMix(surface,light,palette.light ? .48f : .085f),base),shellMix(surface,base,.53f),
    shellMix(base,edge,.73f),shellMix(surface,edge,.75f),
    shellMix(base,surface,.61f),shellMix(surface,accent,.19f),
    shellMix(base,surface,.74f),shellMix(base,surface,.82f),surface,
    shellMix(base,workspace,.25f),{.015f,.024f,.045f,palette.light ? .14f : .24f}};
}

// Preserve the coverage of antialiased rounded corners while grading their tint.
inline void gradePanelVertices(ImDrawList& draw, int first, ImU32 solid, float y, float height,
                               ImVec4 top, ImVec4 bottom) {
  constexpr auto rgb = static_cast<ImU32>(~IM_COL32_A_MASK);
  const auto match = solid & rgb;
  for (int i=first; i<draw.VtxBuffer.Size; ++i) {
    auto& vert = draw.VtxBuffer[i];
    if ((vert.col & rgb) != match) continue;
    const auto shade = shellMix(top,bottom,std::clamp((vert.pos.y-y)/std::max(1.f,height),0.f,1.f));
    vert.col = (vert.col & IM_COL32_A_MASK) | (ImGui::ColorConvertFloat4ToU32(shade) & rgb);
  }
}

inline void drawWorkspacePanelChrome(ImDrawList& draw, ImVec2 lo, ImVec2 hi, ImVec2 clipMin,
                                     ImVec2 clipMax, float headerHeight, float rounding, float rightScrollbar,
                                     const WorkspacePanelColors& colors) {
  gradePanelVertices(draw,0,ImGui::GetColorU32(colors.bodyBottom),lo.y,hi.y-lo.y,
    colors.bodyTop,colors.bodyBottom);
  for (int layer=3; layer>0; --layer) {
    const float d = StudioDesign::panelShadowDepth * static_cast<float>(layer)/3.f;
    auto shade = colors.shadow;
    shade.w *= (4-layer)/3.f;
    draw.AddRect({lo.x-d,lo.y-d*.45f},{hi.x+d,hi.y+d},ImGui::GetColorU32(shade),rounding+d);
  }

  draw.PushClipRect(clipMin,clipMax,false);
  const auto top = ImVec2(lo.x+1,lo.y+1);
  const auto end = ImVec2(hi.x-rightScrollbar-1,std::min(hi.y-1,lo.y+headerHeight));
  if (end.x>top.x && end.y>top.y) {
    drawStudioGradient(draw,top,end,rounding,colors.headerTop,colors.headerBottom,ImDrawFlags_RoundCornersTop);
    const float inset = std::min(rounding,(end.x-top.x)*.5f);
    draw.AddLine({top.x+inset,top.y+.5f},{end.x-inset,top.y+.5f},ImGui::GetColorU32(colors.rim));
    auto divider = colors.outline;
    divider.w *= .52f;
    draw.AddLine({top.x,end.y-.5f},{end.x,end.y-.5f},ImGui::GetColorU32(divider));
  }
  draw.AddRect({lo.x+.5f,lo.y+.5f},{hi.x-.5f,hi.y-.5f},ImGui::GetColorU32(colors.outline),rounding);
  draw.PopClipRect();
}

struct ScrollbarColors { ImVec4 track, thumb, hovered, active; };

inline ScrollbarColors studioScrollbarColors(const EditorAppearance& appearance) {
  const auto& palette = appearance.activePalette();
  if (std::string_view(palette.id) == "studio")
    return {editorColor(0x172130),editorColor(0x4a576d),editorColor(0x5a6c86),editorColor(0x7189aa)};
  const auto surface = editorColor(palette.surface);
  const auto base = editorColor(palette.panel);
  const auto accent = editorColor(palette.accent);
  const auto edge = editorColor(palette.border);
  const auto ink = editorColor(palette.light ? 0x3b4f6b : 0xcbd9ea);
  return {shellMix(base,surface,.42f),shellMix(edge,ink,palette.light ? .43f : .25f),
    shellMix(edge,ink,palette.light ? .62f : .46f),shellMix(accent,ink,palette.light ? .33f : .48f)};
}

inline void drawStudioScrollbarRelief(ImDrawList& draw, ImVec2 trackLo, ImVec2 trackHi,
                                     ImVec2 thumbLo, ImVec2 thumbHi, bool vertical, ImVec4 thumb) {
  const ImVec4 shade(0,0,0,.14f*thumb.w);
  if (vertical)
    draw.AddLine({trackLo.x+1.5f,trackLo.y+2},{trackLo.x+1.5f,trackHi.y-2},ImGui::GetColorU32(shade));
  else
    draw.AddLine({trackLo.x+2,trackLo.y+1.5f},{trackHi.x-2,trackLo.y+1.5f},ImGui::GetColorU32(shade));

  const ImVec2 lo(thumbLo.x+.65f,thumbLo.y+.65f), hi(thumbHi.x-.65f,thumbHi.y-.65f);
  if (hi.x<=lo.x || hi.y<=lo.y) return;
  const auto top = studioTint(thumb,{1,1,1,1},.13f);
  const auto bottom = studioTint(thumb,{0,0,0,1},.12f);
  drawStudioGradient(draw,lo,hi,StudioDesign::scrollbarRadius,top,bottom,0,vertical);
}

inline void applyEditorAppearance(const EditorAppearance& appearance) {
  const auto& palette = appearance.activePalette();
  auto& style = ImGui::GetStyle();
  if (palette.light) ImGui::StyleColorsLight(&style);
  else ImGui::StyleColorsDark(&style);

  using namespace StudioDesign;
  style.WindowRounding = style.PopupRounding = style.ChildRounding = panelRadius;
  style.FrameRounding = style.TabRounding = style.GrabRounding = controlRadius;
  style.ScrollbarRounding = scrollbarRadius;
  style.WindowBorderSize = style.ChildBorderSize = style.PopupBorderSize = border;
  style.WindowPadding = {2 * unit, 2 * unit};
  style.ItemSpacing = {2 * unit, unit};
  style.FramePadding = {unit, 0.75f * unit};
  style.ScrollbarSize = scrollbarWidth;
  style.DisabledAlpha = 0.60f;

  const auto panel = editorColor(palette.panel);
  const auto surface = editorColor(palette.surface);
  const auto accent = editorColor(palette.accent);
  const auto mix = [&](float amount) {
    return ImVec4(surface.x + (accent.x - surface.x) * amount,
      surface.y + (accent.y - surface.y) * amount, surface.z + (accent.z - surface.z) * amount, 1.0f);
  };
  auto* colors = style.Colors;
  colors[ImGuiCol_Text] = editorColor(appearance.useCustom ? palette.text : (palette.light ? 0x182334 : 0xedf2fa));
  colors[ImGuiCol_TextDisabled] = editorColor(appearance.useCustom ? palette.secondary : (palette.light ? 0x495568 : 0x9daec1));
  colors[ImGuiCol_NavCursor] = appearance.useCustom ? editorColor(palette.focus) : accent;
  colors[ImGuiCol_ResizeGrip] = colors[ImGuiCol_ResizeGripHovered] =
    colors[ImGuiCol_ResizeGripActive] = ImVec4(0,0,0,0);
  const auto selection = mix(std::string_view(palette.id) == "studio" ? 0.80f : 0.32f);
  colors[ImGuiCol_TextSelectedBg] = selection;
  colors[ImGuiCol_WindowBg] = colors[ImGuiCol_PopupBg] = panel;
  colors[ImGuiCol_MenuBarBg] = surface;
  colors[ImGuiCol_Border] = editorColor(palette.border);
  colors[ImGuiCol_TitleBg] = colors[ImGuiCol_TitleBgCollapsed] = surface;
  colors[ImGuiCol_TitleBgActive] = mix(0.18f);
  colors[ImGuiCol_FrameBg] = colors[ImGuiCol_Button] = colors[ImGuiCol_Header] = surface;
  colors[ImGuiCol_FrameBgHovered] = colors[ImGuiCol_ButtonHovered] = colors[ImGuiCol_HeaderHovered] = mix(0.24f);
  colors[ImGuiCol_FrameBgActive] = colors[ImGuiCol_ButtonActive] = colors[ImGuiCol_HeaderActive] = selection;
  colors[ImGuiCol_Tab] = colors[ImGuiCol_TabDimmed] = surface;
  colors[ImGuiCol_TabHovered] = mix(0.24f);
  colors[ImGuiCol_TabSelected] = colors[ImGuiCol_TabDimmedSelected] = selection;
  colors[ImGuiCol_TabSelectedOverline] = colors[ImGuiCol_CheckMark] = colors[ImGuiCol_SliderGrab] = accent;
  const auto scroll = studioScrollbarColors(appearance);
  colors[ImGuiCol_ScrollbarBg] = scroll.track;
  colors[ImGuiCol_ScrollbarGrab] = scroll.thumb;
  colors[ImGuiCol_ScrollbarGrabHovered] = scroll.hovered;
  colors[ImGuiCol_ScrollbarGrabActive] = scroll.active;
}

} // namespace ImGuiStudio

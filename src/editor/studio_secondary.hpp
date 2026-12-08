#pragma once

#include "studio_editor_appearance.hpp"

namespace ImGuiStudio {

void finishStudioScrollbars(const EditorAppearance& appearance);
void paintSecondaryAurora(ImDrawList& draw, ImVec2 start, ImVec2 end, const EditorAppearance& appearance);

class SecondaryDialogStyle {
 public:
  explicit SecondaryDialogStyle(const EditorAppearance& appearance) {
    const auto colors=workspacePanelColors(appearance);
    ImGui::PushStyleColor(ImGuiCol_PopupBg,colors.headerBottom);
    ImGui::PushStyleColor(ImGuiCol_Border,colors.rim);
    ImGui::PushStyleColor(ImGuiCol_TitleBg,colors.headerBottom);
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive,colors.headerTop);
    auto backdrop = shellColors(appearance).rail;
    backdrop.w = .62f;
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg,backdrop);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{18,14});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{10,8});
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,StudioDesign::workspacePanelRadius);
  }
  ~SecondaryDialogStyle() {
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(5);
  }
  SecondaryDialogStyle(const SecondaryDialogStyle&) = delete;
  SecondaryDialogStyle& operator=(const SecondaryDialogStyle&) = delete;
};

inline void sizeSecondaryModal(float preferredWidth) {
  const auto* viewport = ImGui::GetMainViewport();
  const float width = std::max(1.f,std::min(preferredWidth,viewport->WorkSize.x-24.f));
  ImGui::SetNextWindowPos(viewport->GetCenter(),ImGuiCond_Appearing,{.5f,.5f});
  ImGui::SetNextWindowSizeConstraints({width,0.f},{width,std::max(1.f,viewport->WorkSize.y-24.f)});
}

class SecondaryWindow {
 public:
  SecondaryWindow(const char* title, bool& open, ImVec2 size, const EditorAppearance& appearance,
                  ImGuiCond sizing=ImGuiCond_FirstUseEver) {
    const auto* viewport = ImGui::GetMainViewport();
    const auto work = viewport->WorkSize;
    ImGui::SetNextWindowSize({std::min(size.x, work.x), std::min(size.y, work.y)}, sizing);
    const auto colors = workspacePanelColors(appearance);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, editorColor(editorPalettes[appearance.palette].panel));
    ImGui::PushStyleColor(ImGuiCol_TitleBg, colors.headerBottom);
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, colors.headerTop);
    ImGui::PushStyleColor(ImGuiCol_Border, colors.rim);
    ImGui::PushStyleColor(ImGuiCol_ResizeGrip, ImVec4(0,0,0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, StudioDesign::workspacePanelRadius);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {18, 16});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {10, 9});
    visible_ = ImGui::Begin(title, &open, ImGuiWindowFlags_NoCollapse);
  }
  ~SecondaryWindow() {
    ImGui::End();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(5);
  }
  SecondaryWindow(const SecondaryWindow&) = delete;
  SecondaryWindow& operator=(const SecondaryWindow&) = delete;
  explicit operator bool() const { return visible_; }

 private:
  bool visible_ = false;
};

template<bool Branded = false>
void secondaryHeading(const char* title, StudioGlyph glyph, const EditorAppearance& appearance,
                      bool compact = false) {
  const float height = compact ? 44.f : 61.f;
  const float icon = compact ? 24.f : 32.f;
  const float iconInset = compact ? 11.f : 14.f;
  const float titleInset = compact ? 45.f : 59.f;
  const auto start = ImGui::GetCursorScreenPos();
  const ImVec2 end{start.x+ImGui::GetContentRegionAvail().x,start.y+height};
  const auto colors = workspacePanelColors(appearance);
  auto& draw = *ImGui::GetWindowDrawList();
  drawStudioGradient(draw,start,end,StudioDesign::workspacePanelRadius,colors.headerTop,colors.headerBottom);
  if constexpr (Branded) paintSecondaryAurora(draw,start,end,appearance);
  studioGlyph(glyph,{start.x+iconInset,start.y+(compact ? (height-icon)*.5f : 14.f)},icon,
    ImGui::GetColorU32(shellColors(appearance).selected));
  ImGui::Dummy({titleInset-6.f,height});
  ImGui::SameLine(0,4);
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::brandFont));
  ImGui::SetCursorScreenPos({start.x+titleInset,start.y+(compact ? (height-ImGui::GetFontSize())*.5f : 15.f)});
  ImGui::TextUnformatted(ellipsizeUtf8(title,ImGui::GetContentRegionAvail().x-10).c_str());
  ImGui::PopFont();
  ImGui::SetCursorScreenPos({start.x,start.y+height+(compact ? 6.f : 9.f)});
}

inline bool secondaryAction(const char* caption, StudioGlyph glyph, ImVec2 size = {0,36}) {
  constexpr float icon = 19.f;
  if (!studioIconFont(*ImGui::GetIO().Fonts)) return ImGui::Button(caption,size);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{31,6});
  ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign,{0,.5f});
  const bool clicked = ImGui::Button(caption,size);
  ImGui::PopStyleVar(2);
  if (ImGui::IsItemVisible()) {
    const auto top = ImGui::GetItemRectMin();
    studioGlyph(glyph,{top.x+7,top.y+(ImGui::GetItemRectSize().y-icon)*.5f},icon,
      ImGui::GetColorU32(ImGuiCol_Text));
  }
  return clicked;
}

inline bool secondaryIconButton(const char* id,StudioGlyph glyph,const char* caption) {
  const float size = StudioDesign::iconSize+12.f;
  const bool clicked = ImGui::Button(id,{size,size});
  const auto point = ImGui::GetItemRectMin();
  studioGlyph(glyph,{point.x+6,point.y+6},StudioDesign::iconSize,ImGui::GetColorU32(ImGuiCol_Text));
  ImGui::SetItemTooltip("%s",caption);
  return clicked;
}

enum class StudioDialogAction { Neutral, Primary, Destructive };

inline bool dialogAction(const char* caption, StudioGlyph glyph, const EditorAppearance& appearance,
                         StudioDialogAction role = StudioDialogAction::Neutral) {
  const auto colors = shellColors(appearance);
  const auto panel = workspacePanelColors(appearance);
  const auto base = role == StudioDialogAction::Primary ? colors.selected :
    role == StudioDialogAction::Destructive ? shellMix(panel.headerBottom, {0.76f,0.13f,0.19f,1},.25f) :
    panel.headerTop;
  ImGui::PushStyleColor(ImGuiCol_Button, base);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, shellMix(base, colors.text,.13f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, shellMix(base, colors.text,.22f));
  ImGui::PushStyleColor(ImGuiCol_Border, role == StudioDialogAction::Destructive ?
    ImVec4{0.83f,0.37f,0.37f,1} : panel.rim);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
  const bool triggered = secondaryAction(caption, glyph);
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(4);
  return triggered;
}

inline void dialogActionRow(float width) {
  ImGui::Separator();
  ImGui::Spacing();
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, ImGui::GetContentRegionAvail().x - width));
}

inline float dialogActionWidth(const char* caption) {
  return ImGui::CalcTextSize(caption, nullptr, true).x + 62.f;
}

inline void secondarySectionTitle(const char* caption, StudioGlyph glyph) {
  const auto pos=ImGui::GetCursorScreenPos();
  studioGlyph(glyph,{pos.x,pos.y+2},20,ImGui::GetColorU32(ImGuiCol_CheckMark));
  ImGui::Indent(28);
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
  ImGui::TextUnformatted(caption);
  ImGui::PopFont();
  ImGui::Unindent(28);
}

inline bool secondaryCard(const char* id, const char* caption, const char* detail, StudioGlyph glyph,
                          const EditorAppearance& appearance, float height=56.f, bool primary=false) {
  const auto colors=workspacePanelColors(appearance);
  const auto shell=shellColors(appearance);
  const auto width=std::max(1.f,ImGui::GetContentRegionAvail().x);
  ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0,0,0,0));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(0,0,0,0));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(0,0,0,0));
  const bool clicked=ImGui::Button(id,{width,height});
  ImGui::PopStyleColor(3);
  const auto lo=ImGui::GetItemRectMin(), hi=ImGui::GetItemRectMax();
  const bool active=ImGui::IsItemHovered() || ImGui::IsItemFocused();
  auto& draw=*ImGui::GetWindowDrawList();
  const auto base=primary ? shellMix(colors.headerTop,shell.selected,.40f) : colors.headerTop;
  const auto edge=active || primary ? shell.selected : colors.rim;
  drawStudioGradient(draw,lo,hi,8,active ? shellMix(base,shell.selected,.16f) : base,colors.headerBottom);
  draw.AddRect(lo,hi,ImGui::GetColorU32(edge),8);
  draw.PushClipRect({lo.x+6,lo.y+3},{hi.x-6,hi.y-3},true);
  studioGlyph(glyph,{lo.x+13,lo.y+(height-24)*.5f},24,ImGui::GetColorU32(shell.text));
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
  const auto title=ellipsizeUtf8(caption,std::max(1.f,width-56.f));
  draw.AddText({lo.x+47,lo.y+(detail ? 9.f : (height-ImGui::GetFontSize())*.5f)},
    ImGui::GetColorU32(shell.text),title.c_str());
  ImGui::PopFont();
  if (detail) {
    const auto description=ellipsizeUtf8(detail,std::max(1.f,width-56.f));
    draw.AddText({lo.x+47,lo.y+height-23},ImGui::GetColorU32(shell.secondary),description.c_str());
    if (description!=detail && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
      ImGui::SetTooltip("%s",detail);
  }
  draw.PopClipRect();
  return clicked;
}

inline bool beginSecondaryCardGroup(const char* id, float height, const EditorAppearance& appearance) {
  const auto colors=workspacePanelColors(appearance);
  ImGui::PushStyleColor(ImGuiCol_ChildBg,colors.subsection);
  ImGui::PushStyleColor(ImGuiCol_Border,colors.rim);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,10);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{15,12});
  const bool visible=ImGui::BeginChild(id,{0,height},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(2);
  return visible;
}

} // namespace ImGuiStudio


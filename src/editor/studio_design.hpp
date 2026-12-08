#pragma once

#include "../services/studio_frame_requests.hpp"
#include "studio_code.hpp"
#include <array>

#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>

namespace ImGuiStudio {

// Logical units. The host and font atlas handle the device scale.
namespace StudioDesign {
inline constexpr float unit = 4.0f;
inline constexpr float border = 1.0f;
inline constexpr float panelRadius = 8.0f;
inline constexpr float controlRadius = 5.0f;
inline constexpr float scrollbarWidth = 16.f;
inline constexpr float scrollbarRadius = 5.f;
inline constexpr float checkboxEdge = 20.f;
inline constexpr float checkboxRadius = 4.f;
inline constexpr float workspacePanelRadius = 10.f;
inline constexpr float previewInset = 8.f;
inline constexpr float marketplaceSidebar = 286.f;
inline constexpr float marketplaceSidebarMinWidth = 1050.f;
inline constexpr float marketplaceColumnsMinWidth = 870.f;
inline constexpr float marketplaceBannerHeight = 100.f;
inline constexpr float marketplaceCardGap = 12.f;
inline constexpr float marketplaceCardPadding = 12.f;
inline constexpr float ideExplorerWidth = 332.f;
inline constexpr float idePaneGap = 8.f;
inline constexpr float ideHeaderHeight = 40.f;
inline constexpr float ideRowHeight = 29.f;
inline constexpr float ideGutter = 48.f;
inline constexpr float ideCompactWidth = 700.f;
inline constexpr float treeIndent = 12.f;
inline constexpr float panelShadowDepth = 6.f;
inline constexpr float iconStroke = 1.75f;
inline constexpr float iconSize = 24.0f;
inline constexpr float zoomIconSize = 21.0f;
inline constexpr float zoomSelectorHeight = 30.0f;
inline constexpr float diagnosticIconSize = 18.0f;
inline constexpr float bodyPixels = 16.0f;
inline constexpr float codePixels = 15.f;
inline constexpr float brandPixels = 26.f;
inline constexpr float menuPixels = 18.f;
inline constexpr float commandPixels = 19.f;
inline constexpr float statusPixels = 19.f;
inline constexpr float designRowHeight = 28.f;
inline constexpr float propertySpacing = 6.f;
inline constexpr float designIconSize = 17.f;
inline constexpr ImU32 canvasSelection = IM_COL32(48, 169, 252, 255);
inline constexpr float canvasGrip = 7.f;
inline constexpr float canvasGripHit = 11.f;
inline constexpr float titleScale = 1.85f;
inline constexpr float compactTitleScale = 1.45f;
inline constexpr float brandScale = 1.75f;
inline constexpr float sectionScale = 1.55f;
inline constexpr float titleHeight = 38.0f;
inline constexpr float menuHeight = 36.0f;
inline constexpr float toolbarHeight = 46.0f;
inline constexpr float systemButtonWidth = 52.0f;
inline constexpr float railButtonSize = 40.0f;
inline constexpr float railIconSize = 24.0f;
inline constexpr float railGap = 18.0f;
inline constexpr float railWidth = 54.0f;
inline constexpr float statusHeight = 44.0f;
inline constexpr float welcomeHeaderHeight = 88.0f;
inline constexpr float welcomeGap = 20.0f;
inline constexpr float welcomeCardRadius = 12.0f;

struct ShellGeometry {
  float menu, actions, rail, footer, railButton;
};

inline ShellGeometry shellGeometry(bool ide, bool store) {
  if (store) return {36,46,58,50,40};
  if (ide) return {38,50,60,54,42};
  return {36,46,54,44,40};
}

inline constexpr char bodyFont[] = "Studio project body";
inline constexpr char projectContentFont[] = "Project content";
inline constexpr char importedProjectFont[] = "Imported project font";
inline constexpr char marketplaceFont[] = "Marketplace sample";
inline constexpr char codeFont[] = "Studio Code";
inline constexpr char brandFont[] = "Studio project brand";
inline constexpr char menuFont[] = "Studio project menus";
inline constexpr char commandFont[] = "Studio project commands";
inline constexpr char statusFont[] = "Studio project status";
inline constexpr char welcomeTitleFont[] = "Studio project welcome";
inline constexpr float welcomeTitlePixels = 52.f;
inline constexpr float welcomeTitleCompactPixels = 31.f;

inline ImFont* shellFont(const char* role) {
  for (ImFont* font : ImGui::GetIO().Fonts->Fonts)
    if (std::strcmp(font->GetDebugName(),role) == 0) return font;
  return ImGui::GetIO().FontDefault ? ImGui::GetIO().FontDefault : ImGui::GetFont();
}

enum class WelcomeFace { Regular, Semibold, Display };
inline constexpr char welcomeRegularFont[] = "Welcome Inter regular";
inline constexpr char welcomeSemiboldFont[] = "Welcome Inter semibold";
inline constexpr char welcomeCompactDisplayFont[] = "Welcome Inter display";
// ImGui 1.91 truncates the atlas font size. For fractional layout sizes,
// rasterize at the next full pixel so the glyph is never enlarged.
inline constexpr float welcomeRegularSizes[]{17.f, 18.f, 21.f, 24.f, 27.f};
inline constexpr float welcomeSemiboldSizes[]{20.f, 21.f, 22.f, 23.f, 25.f, 27.f, 28.f, 37.f};

inline ImFont* welcomeFont(WelcomeFace face, float pixels) {
  const char* role = face == WelcomeFace::Regular ? welcomeRegularFont
    : face == WelcomeFace::Semibold ? welcomeSemiboldFont : welcomeCompactDisplayFont;
  for (auto* font : ImGui::GetIO().Fonts->Fonts) {
    if (font->LegacySize == std::ceil(pixels) && std::strcmp(font->GetDebugName(),role) == 0) return font;
  }
  return shellFont(face == WelcomeFace::Regular ? commandFont
    : face == WelcomeFace::Semibold ? menuFont : welcomeTitleFont);
}

inline std::array<ImU32,static_cast<size_t>(Code::Role::Count)> syntaxColors() {
  constexpr uint32_t dark[] = {
    0xD9E2EF,0xD4A8F3,0x92CEDF,0xBAAAFD,0x79D2DF,0x8EE0C6,0xEAD189,
    0xC3D5F0,0xACCBF6,0xEDAACD,0x9ED3AB,0xE9B58F,0x9CAEC2,0xB9C6D8
  };
  constexpr uint32_t light[] = {
    0x263549,0x713B88,0x0A6476,0x5B48A4,0x00656F,0x166950,0x785317,
    0x365C91,0x354F99,0x92365F,0x286441,0x824525,0x536578,0x4A5C72
  };
  const auto& rgb = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg).x > .5f ? light : dark;
  std::array<ImU32,static_cast<size_t>(Code::Role::Count)> palette{};
  for (size_t i=0;i<palette.size();++i)
    palette[i]=ImGui::GetColorU32(ImVec4((rgb[i]>>16)/255.f,((rgb[i]>>8)&255)/255.f,(rgb[i]&255)/255.f,1));
  return palette;
}

inline ImVec2 fitLogo(int width, int height, float box) {
  if (width <= 0 || height <= 0) return {};
  const float scale = box / static_cast<float>(width > height ? width : height);
  return {width * scale, height * scale};
}
} // namespace StudioDesign

enum class StudioWindowCommand { None, Minimize, ToggleMaximize, Close };

inline std::string ellipsizeUtf8(const std::string& text, float width) {
  if (ImGui::CalcTextSize(text.c_str()).x <= width) return text;
  const char* end = text.c_str();
  const float available = std::max(1.0f,width - ImGui::CalcTextSize("...").x);
  ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(),available,0,text.c_str(),nullptr,&end);
  return std::string(text.c_str(),end) + "...";
}

inline void drawStudioComboChevron(ImDrawList& draw, ImVec2 center, ImU32 color);

// Keep Dear ImGui's combo ID, keyboard navigation, popup and full-frame hit box.
inline bool beginStudioSelector(const char* id, const char* preview,
                                ImGuiComboFlags flags = ImGuiComboFlags_None) {
  auto* draw = ImGui::GetWindowDrawList();
  const auto start = ImGui::GetCursorScreenPos();
  const auto width = ImGui::CalcItemWidth();
  const auto height = ImGui::GetFrameHeight();
  const auto center = ImVec2(start.x + width - 12, start.y + height * .5f);
  const auto color = ImGui::GetColorU32(ImGuiCol_Text);
  const auto visible = ellipsizeUtf8(preview, width - 24 - ImGui::GetStyle().FramePadding.x);
  const bool open = ImGui::BeginCombo(id, visible.c_str(), flags | ImGuiComboFlags_NoArrowButton);
  if (start.y < draw->GetClipRectMax().y && start.y + height > draw->GetClipRectMin().y)
    drawStudioComboChevron(*draw,center,color);
  return open;
}

// Keep array selectors on the same popup and keyboard path as the other Studio controls.
template <std::size_t N>
bool studioCombo(const char* label, int& current, const char* const (&options)[N]) {
  const auto count = static_cast<int>(N);
  const char* preview = current >= 0 && current < count ? options[current] : "";
  if (!beginStudioSelector(label,preview)) return false;
  const int previous = current;
  for (int i = 0; i < count; ++i) {
    ImGui::PushID(i);
    const bool selected = i == previous;
    if (ImGui::Selectable(options[i],selected)) current = i;
    if (selected) ImGui::SetItemDefaultFocus();
    ImGui::PopID();
  }
  ImGui::EndCombo();
  return current != previous;
}

struct StudioWindowChrome {
  bool available = false;
  bool maximized = false;
  bool systemButtons = false;
  float leadingInset = 0;
  float captionStart = 0;
  float captionEnd = 0;
  float captionHeight = 0;
  ImVec2 maximizeMin{}, maximizeMax{};
  bool maximizeHovered = false;
  bool maximizePressed = false;
  StudioWindowCommand command = StudioWindowCommand::None;
};

enum class StudioGlyph {
#define STUDIO_GLYPH(role, name, codepoint) role,
#include "studio_glyphs.inc"
#undef STUDIO_GLYPH
};

inline constexpr char studioIconFontName[] = "Tabler Icons Outline";
inline constexpr float studioIconFontPixels = 64.f;
inline constexpr ImWchar studioIconCodepoints[] = {
#define STUDIO_GLYPH(role, name, codepoint) codepoint,
#include "studio_glyphs.inc"
#undef STUDIO_GLYPH
};
inline constexpr ImWchar studioIconRanges[] = {
#define STUDIO_GLYPH(role, name, codepoint) codepoint, codepoint,
#include "studio_glyphs.inc"
#undef STUDIO_GLYPH
  0
};

inline ImFont* studioIconFont(const ImFontAtlas& atlas) {
  for (auto* font : atlas.Fonts)
    if (std::strcmp(font->GetDebugName(),studioIconFontName) == 0)
      return font;
  return nullptr;
}

inline void studioGlyph(StudioGlyph icon, ImVec2 origin, float size, ImU32 color,
                        ImDrawList* drawList = nullptr) {
  auto* font = studioIconFont(*ImGui::GetIO().Fonts);
  if (!font) return;
  const auto* glyph = font->GetFontBaked(font->LegacySize)->FindGlyphNoFallback(studioIconCodepoints[static_cast<std::size_t>(icon)]);
  if (!glyph || !glyph->Visible) return;

  const bool windowControl = icon == StudioGlyph::Minimize || icon == StudioGlyph::Maximize ||
    icon == StudioGlyph::Restore || icon == StudioGlyph::Close;
  const float scale = size * (windowControl ? .75f : 1.f) / font->LegacySize;
  const ImVec2 ink{(glyph->X1-glyph->X0)*scale,(glyph->Y1-glyph->Y0)*scale};
  const ImVec2 start{origin.x+(size-ink.x)*.5f,origin.y+(size-ink.y)*.5f};
  auto* draw = drawList ? drawList : ImGui::GetWindowDrawList();
  draw->AddImage(font->OwnerAtlas->TexRef,start,{start.x+ink.x,start.y+ink.y},
    {glyph->U0,glyph->V0},{glyph->U1,glyph->V1},color);
}

inline void studioBusyGlyph(ImVec2 origin, float size, ImU32 color) {
  if (ImGui::IsRectVisible(origin, {origin.x + size, origin.y + size})) FrameRequests::animate();
  auto* draw = ImGui::GetWindowDrawList();
  const auto first = draw->VtxBuffer.Size;
  studioGlyph(StudioGlyph::ClockStatus,origin,size,color,draw);
  const float phase = static_cast<float>(std::fmod(ImGui::GetTime(),1.25) / 1.25 * 6.283185307179586);
  const float x = origin.x+size*.5f, y = origin.y+size*.5f;
  const float c = std::cos(phase), s = std::sin(phase);
  for (int i = first; i < draw->VtxBuffer.Size; ++i) {
    auto& p = draw->VtxBuffer[i].pos;
    const float dx = p.x-x, dy = p.y-y;
    p = {x+c*dx-s*dy,y+s*dx+c*dy};
  }
}

inline void drawStudioComboChevron(ImDrawList& draw, ImVec2 center, ImU32 color) {
  constexpr float size = 16.f;
  studioGlyph(StudioGlyph::ChevronDown,{center.x-size*.5f,center.y-size*.5f},size,color,&draw);
}

inline bool studioGlyphButton(const char* id, StudioGlyph glyph, const char* tooltip, ImVec2 size,
                              float iconSize = StudioDesign::designIconSize) {
  const bool pressed = ImGui::Button(id,size);
  const auto rect = ImGui::GetItemRectSize();
  const auto pos = ImGui::GetItemRectMin();
  if (ImGui::IsItemVisible())
    studioGlyph(glyph,{pos.x+(rect.x-iconSize)*.5f,pos.y+(rect.y-iconSize)*.5f},
      iconSize,ImGui::GetColorU32(ImGuiCol_Text));
  if (tooltip) ImGui::SetItemTooltip("%s",tooltip);
  return pressed;
}

inline std::string studioPropertyField(std::string id, bool align = true) {
  const float available = ImGui::GetContentRegionAvail().x;
  if (!align || available < 172.f) return id;
  const auto separator = id.find("###");
  const auto caption = id.substr(0,separator);
  const float left = std::floor(available*.42f);
  const float cursor = ImGui::GetCursorPosX();
  ImGui::AlignTextToFramePadding();
  const auto shown = ellipsizeUtf8(caption,left-8);
  ImGui::TextUnformatted(shown.c_str());
  if (shown != caption) ImGui::SetItemTooltip("%s",caption.c_str());
  ImGui::SameLine(cursor+left);
  ImGui::SetNextItemWidth(-FLT_MIN);
  return separator == id.npos ? "###"+id : id.substr(separator);
}

class StudioIndent {
 public:
  explicit StudioIndent(float width = StudioDesign::treeIndent) : width_(width) {
    if (width_ > 0) ImGui::Indent(width_);
  }
  ~StudioIndent() { if (width_ > 0) ImGui::Unindent(width_); }
  StudioIndent(const StudioIndent&) = delete;
  StudioIndent& operator=(const StudioIndent&) = delete;
 private:
  float width_;
};

inline bool studioSectionHeader(const char* label, ImGuiTreeNodeFlags flags = 0,
                                bool folder = false) {
  if (!studioIconFont(*ImGui::GetIO().Fonts)) return ImGui::CollapsingHeader(label,flags);
  const ImU32 text = ImGui::GetColorU32(ImGuiCol_Text);
  ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(0,0,0,0));
  const bool open = ImGui::CollapsingHeader(label,flags);
  ImGui::PopStyleColor();
  if (!ImGui::IsItemVisible()) return open;
  const auto origin = ImGui::GetItemRectMin();
  const auto size = ImGui::GetItemRectSize();
  const float icon = StudioDesign::designIconSize;
  const float indent = icon+13.f+(folder ? icon+5.f : 0.f);
  auto* draw = ImGui::GetWindowDrawList();
  studioGlyph(open ? StudioGlyph::ChevronDown : StudioGlyph::ChevronRight,
    {origin.x+5,origin.y+(size.y-icon)*.5f},icon,text,draw);
  if (folder) studioGlyph(open ? StudioGlyph::Open : StudioGlyph::Folder,
    {origin.x+icon+9.f,origin.y+(size.y-icon)*.5f},icon,text,draw);
  const auto caption = ellipsizeUtf8(std::string(label).substr(0,std::string_view(label).find("##")),
    std::max(1.f,size.x-indent-6.f));
  draw->AddText({origin.x+indent,origin.y+(size.y-ImGui::GetFontSize())*.5f},text,caption.c_str());
  return open;
}

inline ImVec4 studioTint(ImVec4 color, ImVec4 to, float factor) {
  return {color.x+(to.x-color.x)*factor,color.y+(to.y-color.y)*factor,
          color.z+(to.z-color.z)*factor,color.w};
}

template <typename Sample>
void drawStudioMesh(ImDrawList& draw, int segments, int bands, Sample sample) {
  const int stride = bands+1;
  draw.PrimReserve(segments*bands*6,(segments+1)*stride);
  const auto first = draw._VtxCurrentIdx;
  for (int i = 0; i < segments; ++i) {
    for (int j = 0; j < bands; ++j) {
      const auto a = first+i*stride+j;
      const auto b = a+stride;
      for (auto index : {a,b,a+1,a+1,b,b+1})
        draw.PrimWriteIdx(static_cast<ImDrawIdx>(index));
    }
  }
  const auto uv = ImGui::GetFontTexUvWhitePixel();
  for (int i = 0; i <= segments; ++i) {
    for (int j = 0; j <= bands; ++j) {
      const auto [position,color] = sample(static_cast<float>(i)/segments,static_cast<float>(j)/bands);
      draw.PrimWriteVtx(position,uv,ImGui::GetColorU32(color));
    }
  }
}

inline void drawStudioGradient(ImDrawList& draw, ImVec2 lo, ImVec2 hi, float radius, ImVec4 start,
                               ImVec4 end, ImDrawFlags corners = 0, bool acrossX = false) {
  if (hi.x <= lo.x || hi.y <= lo.y) return;
  const int first = draw.VtxBuffer.Size;
  // Shade a single rounded mesh. Baked corner quads can otherwise sample
  // the gradient at different positions from the adjoining geometry.
  draw.PathRect(lo,hi,radius,corners);
  draw.PathFillConvex(ImGui::GetColorU32(start));
  constexpr ImU32 rgbMask = ~static_cast<ImU32>(IM_COL32_A_MASK);
  const float offset = acrossX ? lo.x : lo.y;
  const float span = (acrossX ? hi.x : hi.y)-offset;
  for (int index=first; index<draw.VtxBuffer.Size; ++index) {
    auto& vertex = draw.VtxBuffer[index];
    const float where = (acrossX ? vertex.pos.x : vertex.pos.y)-offset;
    const auto tint = studioTint(start,end,std::clamp(where/span,0.f,1.f));
    vertex.col = (vertex.col & IM_COL32_A_MASK) | (ImGui::ColorConvertFloat4ToU32(tint)&rgbMask);
  }
}

struct StudioCheckboxColors { ImVec4 top, bottom, outline, mark; };

inline StudioCheckboxColors studioCheckboxColors(const ImGuiStyle& style, bool checked,
                                                bool hovered, bool held) {
  constexpr ImVec4 light(1,1,1,1), shadow(0,0,0,1);
  const auto accent = style.Colors[ImGuiCol_CheckMark];
  const auto field = style.Colors[ImGuiCol_FrameBg];
  auto base = checked ? accent : studioTint(field,style.Colors[ImGuiCol_WindowBg],.36f);
  if (held) base = studioTint(base,shadow,.13f);
  else if (hovered) base = studioTint(base,light,checked ? .10f : .052f);
  const float luminance = .2126f*base.x+.7152f*base.y+.0722f*base.z;
  const auto mark = luminance >= .66f ? ImVec4(.05f,.09f,.14f,1.f) : light;
  const auto border = checked ? studioTint(base,light,held ? .12f : .28f) :
    studioTint(style.Colors[ImGuiCol_Border],hovered ? accent : light,hovered ? .35f : .15f);
  return {studioTint(base,light,checked ? .09f : .035f),
          studioTint(base,shadow,checked ? .11f : .17f),border,mark};
}

inline bool studioCheckbox(const char* label, bool* selected) {
  if (!studioIconFont(*ImGui::GetIO().Fonts)) return ImGui::Checkbox(label,selected);
  const auto nativeFrame = ImGui::GetFrameHeight();
  const ImVec4 clear(0,0,0,0);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0.f);
  ImGui::PushStyleColor(ImGuiCol_FrameBg,clear);
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,clear);
  ImGui::PushStyleColor(ImGuiCol_FrameBgActive,clear);
  ImGui::PushStyleColor(ImGuiCol_CheckMark,clear);
  const bool changed = ImGui::Checkbox(label,selected);
  ImGui::PopStyleColor(4);
  ImGui::PopStyleVar();
  if (!ImGui::IsItemVisible()) return changed;
  const auto colors = studioCheckboxColors(ImGui::GetStyle(),*selected,
    ImGui::IsItemHovered(),ImGui::IsItemActive());
  const float extent = std::min(nativeFrame,StudioDesign::checkboxEdge);
  const float margin = std::floor((nativeFrame-extent)*.5f);
  const auto pos = ImGui::GetItemRectMin();
  const ImVec2 lo(pos.x+margin,pos.y+margin), hi(lo.x+extent,lo.y+extent);
  auto* draw = ImGui::GetWindowDrawList();
  const float radius = StudioDesign::checkboxRadius;
  draw->AddRectFilled({lo.x,lo.y+1},{hi.x,hi.y+1},ImGui::GetColorU32(ImVec4(0,0,0,.20f)),radius);
  drawStudioGradient(*draw,lo,hi,radius,colors.top,colors.bottom);
  draw->AddRect({lo.x+.5f,lo.y+.5f},{hi.x-.5f,hi.y-.5f},ImGui::GetColorU32(colors.outline),radius);
  if (*selected) {
    const float glyph = extent*.80f;
    const float edge = (extent-glyph)*.5f;
    studioGlyph(StudioGlyph::Check,{lo.x+edge,lo.y+edge},glyph,ImGui::GetColorU32(colors.mark),draw);
  }
  return changed;
}

} // namespace ImGuiStudio

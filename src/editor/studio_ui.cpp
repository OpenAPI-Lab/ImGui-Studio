#include "../app/studio_native_file.hpp"
#include "studio_secondary.hpp"
#include "../services/studio_frame_requests.hpp"
#include "studio_ui.hpp"
#ifdef STUDIO_ISEP_LOCAL
#include "studio_isep_widget.hpp"
#endif
#include "studio_file_kind.hpp"
#include "studio_workspace_files.hpp"
#include "imguistudio/export/studio_python_export.hpp"
#include "imguistudio/export/studio_csharp_export.hpp"
#include "imguistudio/export/studio_java_export.hpp"
#include "imguistudio/export/studio_c_export.hpp"
#include "imguistudio/export/studio_android_export.hpp"
#include "imguistudio/export/studio_apple_export.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

namespace ImGuiStudio {

namespace {

constexpr size_t kRecentProjectLimit = 10;
constexpr size_t kRecentFileLimit = 256 * 1024;
constexpr char dearImGuiReleasesPage[] = "https://github.com/ocornut/imgui/releases/latest";

bool libraryAction(const std::string& label, StudioGlyph icon, bool primary = false);

constexpr std::array editorPanelWindows{"##WidgetPalette", "##Hierarchy", "##RightInspector", "##CodeDrawer"};
struct CanvasDevicePreset {
  const char* id;
  StudioText text;
  StudioGlyph glyph;
  int width;
  int height;
};

constexpr CanvasDevicePreset canvasDevices[] = {
  {"desktop", StudioText::TargetDesktop, StudioGlyph::Screen, 1280, 720},
  {"phone", StudioText::TargetPhone, StudioGlyph::Phone, 390, 844},
  {"vehicle", StudioText::TargetVehicle, StudioGlyph::Vehicle, 1920, 720},
  {"custom", StudioText::TargetCustom, StudioGlyph::CustomTemplate, 0, 0},
};

const CanvasDevicePreset& canvasDevice(const StudioProject& project) {
  const auto workspace = project.source.find("studioWorkspace");
  if (workspace != project.source.end() && workspace->is_object()) {
    const auto stored = workspace->find("device");
    for (const auto& preset : canvasDevices)
      if (stored != workspace->end() && *stored == preset.id) return preset;
  }
  for (const auto& preset : canvasDevices)
    if (project.canvas.width == preset.width && project.canvas.height == preset.height) return preset;
  return canvasDevices[3];
}

StudioProject withCanvasDevice(const StudioProject& project, const CanvasDevicePreset& preset, int width, int height) {
  auto next = project;
  next.canvas.width = width;
  next.canvas.height = height;
  next.canvas.landscape = width >= height;
  next.canvas.orientation = next.canvas.landscape ? "landscape" : "portrait";
  auto& workspace = next.source["studioWorkspace"];
  if (!workspace.is_object()) workspace = Json::object();
  workspace["device"] = preset.id;
  return next;
}

struct AlignAction {
  CanvasAlignment alignment;
  StudioText text;
  StudioGlyph glyph;
};
constexpr AlignAction alignActions[]{
  {CanvasAlignment::Left, StudioText::AlignLeft, StudioGlyph::AlignLeft},
  {CanvasAlignment::Center, StudioText::AlignCenter, StudioGlyph::AlignCenter},
  {CanvasAlignment::Right, StudioText::AlignRight, StudioGlyph::AlignRight},
  {CanvasAlignment::Top, StudioText::AlignTop, StudioGlyph::AlignTop},
  {CanvasAlignment::Middle, StudioText::AlignMiddle, StudioGlyph::AlignMiddle},
  {CanvasAlignment::Bottom, StudioText::AlignBottom, StudioGlyph::AlignBottom},
};

constexpr auto editorPanelFlags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
  ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings;

ImVec2 welcomeBend(const std::array<ImVec2,4>& curve, float t) {
  const float u = 1-t;
  return {
    curve[0].x*u*u*u + 3*curve[1].x*u*u*t + 3*curve[2].x*u*t*t + curve[3].x*t*t*t,
    curve[0].y*u*u*u + 3*curve[1].y*u*u*t + 3*curve[2].y*u*t*t + curve[3].y*t*t*t
  };
}

void paintWelcomeAurora(ImDrawList& draw, ImVec2 origin, ImVec2 size, ImVec4 base, const ShellColors& colors,
                        bool studio, bool light) {
  const auto ink = [&](ImVec4 tint, float strength) {
    auto result = studio ? tint : shellMix(colors.selected,tint,.34f);
    result.w = light ? strength*.33f : strength;
    return result;
  };
  const auto upperLeft = shellMix(base,studio ? editorColor(0x142037) : colors.rail,.42f);
  const auto upperRight = shellMix(base,colors.title,.52f);
  const auto lowerLeft = shellMix(base,studio ? editorColor(0x130e27) : colors.rail,.58f);
  const auto lowerRight = shellMix(base,studio ? editorColor(0x080f1b) : colors.title,.66f);
  draw.AddRectFilledMultiColor(origin,{origin.x+size.x,origin.y+size.y},
    ImGui::GetColorU32(upperLeft),ImGui::GetColorU32(upperRight),
    ImGui::GetColorU32(lowerRight),ImGui::GetColorU32(lowerLeft));

  const auto ribbon = [&](const std::array<ImVec2,4>& edge, const std::array<ImVec2,4>& lip,
                          ImVec4 early, ImVec4 late, float opacity, float bendLight) {
    drawStudioMesh(draw,48,10,[&](float t, float band) {
      const auto a = welcomeBend(edge,t);
      const auto b = welcomeBend(lip,t);
      const float depth = std::sin(band*3.14159265f);
      const float endFade = std::min(1.f, std::min(t,1-t)*5.f);
      const float ridge = std::exp(-std::pow((band-.72f)*7.f,2.f));
      auto tint = shellMix(early,late,t);
      tint = shellMix(tint,editorColor(0x9278e3),ridge*bendLight);
      return std::pair{ImVec2(origin.x+std::lerp(a.x,b.x,band)*size.x,
                              origin.y+std::lerp(a.y,b.y,band)*size.y),
        ink(tint,opacity*endFade*depth*(.68f+.32f*ridge))};
    });
  };
  const auto violet = editorColor(0x4e19b5);
  const auto purple = editorColor(0x7045d2);
  const auto blue = editorColor(0x155cb0);
  const auto teal = editorColor(0x24a5b9);
  ribbon({{{.06f,.125f},{.21f,.105f},{.39f,.255f},{.62f,-.07f}}},
         {{{.06f,.132f},{.25f,.15f},{.44f,.26f},{.62f,.041f}}},teal,violet,.54f,.24f);
  ribbon({{{.11f,.098f},{.29f,.204f},{.39f,.243f},{.56f,-.04f}}},
         {{{.11f,.123f},{.30f,.227f},{.42f,.254f},{.56f,.034f}}},blue,purple,.50f,.18f);
  ribbon({{{-.11f,.79f},{.037f,.925f},{.079f,.968f},{.325f,1.044f}}},
         {{{-.11f,.88f},{.041f,1.011f},{.143f,1.002f},{.325f,1.077f}}},violet,blue,.89f,.32f);
  ribbon({{{-.12f,.873f},{.037f,.925f},{.112f,.925f},{.333f,1.022f}}},
         {{{-.12f,.939f},{.046f,.992f},{.141f,.977f},{.333f,1.049f}}},purple,violet,.66f,.20f);
  ribbon({{{.59f,1.056f},{.735f,.86f},{.881f,1.030f},{1.13f,.78f}}},
         {{{.59f,1.087f},{.766f,.937f},{.955f,1.068f},{1.13f,.851f}}},teal,violet,.68f,.30f);
  ribbon({{{.77f,1.051f},{.890f,.99f},{.966f,.98f},{1.12f,.838f}}},
         {{{.77f,1.07f},{.898f,1.030f},{1.035f,1.020f},{1.12f,.887f}}},blue,purple,.75f,.25f);
}

void paintWelcomeRule(ImDrawList& draw, ImVec2 origin, float width, float height, const ShellColors& colors,
                      bool studio, bool compact) {
  struct Stop { float x; ImVec4 ink; };
  const auto tone = [&](int rgb) {
    return studio ? editorColor(rgb) : shellMix(colors.selected,editorColor(rgb),.28f);
  };
  const auto dark = studio ? editorColor(0x1b293a) : shellMix(colors.title,colors.rule,.74f);
  const Stop stops[]{
    {0,tone(0x405e99)},{.10f,tone(0x5f8cd6)},{.22f,tone(0x58c3ed)},
    {.30f,tone(0x6392e4)},{.33f,tone(0x7476db)},{.35f,tone(0x6579dc)},
    {.49f,tone(0x465594)},
    {.71f,dark},{1,dark}
  };
  drawStudioMesh(draw,160,4,[&](float t, float band) {
    std::size_t index = 1;
    while (index+1 < IM_ARRAYSIZE(stops) && t > stops[index].x) ++index;
    const auto& a = stops[index-1];
    const auto& b = stops[index];
    auto color = shellMix(a.ink,b.ink,(t-a.x)/(b.x-a.x));
    const float bend = std::clamp((t-.306f)/.043f,0.f,1.f);
    const float lift = compact ? 0 : 24.f*bend*bend*(3-2*bend);
    const float taper = std::clamp((t-.30f)/.40f,0.f,1.f);
    const float thickness = std::lerp(2.5f,1.15f,taper);
    color.w = std::min(1.f,4.f*std::min(band,1-band));
    return std::pair{ImVec2(origin.x+t*width,origin.y+height-lift+(band-.5f)*thickness),color};
  });
}

struct WelcomeSurfaces {
  ImVec4 templates, recents, tile, edge;
};

WelcomeSurfaces welcomeSurfaces(const ShellColors& colors) {
  return {shellMix(colors.rail,colors.field,.32f),shellMix(colors.rail,colors.field,.54f),
    shellMix(colors.field,colors.text,.045f),shellMix(colors.rule,colors.secondary,.14f)};
}

void paintWelcomeSurface(ImDrawList& draw, ImVec2 pos, ImVec2 end, ImVec4 top, ImVec4 bottom, ImVec4 edge) {
  const int first = draw.VtxBuffer.Size;
  draw.AddRectFilled(pos,end,ImGui::GetColorU32(top),StudioDesign::welcomeCardRadius);
  ImGui::ShadeVertsLinearColorGradientKeepAlpha(&draw,first,draw.VtxBuffer.Size,pos,{pos.x,end.y},
    ImGui::GetColorU32(top),ImGui::GetColorU32(bottom));
  draw.AddRect(pos,end,ImGui::GetColorU32(edge),StudioDesign::welcomeCardRadius);
}

using StudioDesign::WelcomeFace;
using StudioDesign::welcomeFont;

ImFont* welcomeCardFont(WelcomeFace face, float pixels, const char* text) {
  auto* font = welcomeFont(face,pixels);
  // Recent projects can use characters outside the welcome translations.
  while (*text) {
    unsigned codepoint;
    text += ImTextCharFromUtf8(&codepoint,text,nullptr);
    if (codepoint > IM_UNICODE_CODEPOINT_MAX || !font->GetFontBaked(pixels)->FindGlyphNoFallback(static_cast<ImWchar>(codepoint)))
      return StudioDesign::shellFont(face == WelcomeFace::Regular ? StudioDesign::commandFont : StudioDesign::menuFont);
  }
  return font;
}

void pushWelcomeFont(WelcomeFace face, float pixels) {
  auto* font = welcomeFont(face,pixels);
  ImGui::PushFont(font,pixels);
}

void popWelcomeFont() {
  ImGui::PopFont();
}

bool welcomeCard(const ShellColors& colors, const char* id, const char* title, StudioGlyph icon,
                 ImVec2 size, const char* description = nullptr, bool primary = false) {
  const auto fill = primary ? shellMix(colors.field,colors.selected,.34f) : colors.field;
  ImGui::PushStyleColor(ImGuiCol_Button,fill);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered,shellMix(fill,colors.selected,.24f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive,shellMix(fill,colors.selected,.38f));
  ImGui::PushStyleColor(ImGuiCol_Border,primary ? shellMix(colors.selected,colors.text,.25f) : colors.rule);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,StudioDesign::border);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,StudioDesign::welcomeCardRadius);
  const bool clicked = ImGui::Button(id,size);
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(4);
  if (!ImGui::IsItemVisible()) return clicked;

  const auto pos = ImGui::GetItemRectMin();
  auto* draw = ImGui::GetWindowDrawList();
  auto* body = StudioDesign::shellFont(StudioDesign::commandFont);
  const ImU32 titleInk = ImGui::GetColorU32(shellMix(colors.text,ImGui::GetStyleColorVec4(ImGuiCol_Text),.25f));
  const ImU32 secondaryInk = ImGui::GetColorU32(shellMix(colors.secondary,colors.text,.19f));
  const ImU32 glyphInk = ImGui::GetColorU32(shellMix(colors.selected,colors.text,.62f));
  draw->PushClipRect({pos.x+4,pos.y+3},{pos.x+size.x-4,pos.y+size.y-3},true);
  if (description) {
    const bool primaryAction = size.y >= 96;
    const float iconSize = primaryAction ? 52.f : 32.f;
    const float inset = size.y >= 120 ? 28.f : primaryAction ? 18.f : 14.f;
    const float titleX = pos.x + 2 * inset + iconSize;
    const float available = std::max(1.f,pos.x + size.x - titleX - (primaryAction ? 34.f : 16.f));
    const float titleY = pos.y + (primaryAction ? 22.f : 9.f);
    studioGlyph(icon,{pos.x+inset,pos.y+(size.y-iconSize)*.5f},iconSize,glyphInk);
    if (primaryAction && size.x >= 285) {
      const float x = pos.x+size.x-26;
      const float y = pos.y+size.y*.5f;
      studioGlyph(StudioGlyph::ChevronRight,{x-11,y-11},22,glyphInk,draw);
    }
    const float titlePixels = primaryAction ? 27.f : 22.f;
    const float descriptionPixels = primaryAction ? (size.y >= 120 ? 21.f : 17.f) : 18.f;
    draw->AddText(welcomeCardFont(WelcomeFace::Semibold,titlePixels,title),titlePixels,{titleX,titleY},titleInk,title,nullptr,
      primaryAction ? available : 0);
    draw->AddText(welcomeCardFont(WelcomeFace::Regular,descriptionPixels,description),descriptionPixels,
      {titleX,titleY+(primaryAction ? 34.f : 25.f)},
      secondaryInk,description,nullptr,primaryAction ? available : 0);
  } else {
    const float iconSize = size.y >= 100 ? 37.f : 34.f;
    studioGlyph(icon,{pos.x+(size.x-iconSize)*.5f,pos.y+12},iconSize,glyphInk);
    const float textSize = 19.f;
    const float available = std::max(1.f,size.x - 12.f);
    const float textWidth = body->CalcTextSizeA(textSize,FLT_MAX,available,title).x;
    draw->AddText(body,textSize,{pos.x+(size.x-std::min(available,textWidth))*.5f,pos.y+iconSize+23},
      titleInk,title,nullptr,available);
  }
  draw->PopClipRect();
  if (description) ImGui::SetItemTooltip("%s",description);
  else ImGui::SetItemTooltip("%s",title);
  return clicked;
}

void welcomeSectionTitle(const ShellColors& colors, StudioGlyph icon, const char* title, float iconSize = 24.f,
                         float textScale = 1.23f) {
  const auto pos = ImGui::GetCursorScreenPos();
  const auto glyph = shellMix(colors.selected,colors.text,.68f);
  studioGlyph(icon,{pos.x,pos.y},iconSize,ImGui::GetColorU32(glyph));
  ImGui::Dummy({iconSize+4,iconSize});
  ImGui::SameLine(0,8);
  pushWelcomeFont(WelcomeFace::Semibold,StudioDesign::menuPixels*textScale);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(title);
  popWelcomeFont();
}

float foldedEditorPanelHeight() {
  return ImGui::GetFrameHeight() + 2 * ImGui::GetStyle().WindowPadding.y + 2.0f;
}

bool beginEditorPanel(const char* id, ImGuiWindowFlags flags, float rounding = 0) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, rounding);
  const auto padding = ImGui::GetStyle().WindowPadding;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(std::min(padding.x, 6.0f), padding.y));
  const bool visible = ImGui::Begin(id, nullptr, flags);
  ImGui::PopStyleVar(3);
  return visible;
}

void studioAccentRule(float width) {
  auto* draw = ImGui::GetWindowDrawList();
  const auto p = ImGui::GetCursorScreenPos();
  const auto accent = ImGui::GetColorU32(ImGuiCol_CheckMark);
  const auto purple = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg).x > .5f ?
    IM_COL32(104,51,160,255) : IM_COL32(193,152,249,255);
  const auto faded = ImGui::GetColorU32(ImGuiCol_Border, 0.55f);
  const float middle = p.x + width * 0.42f;
  draw->AddRectFilledMultiColor(p, {middle, p.y + 2}, accent, purple, purple, accent);
  draw->AddRectFilledMultiColor({middle, p.y}, {p.x + width, p.y + 2}, purple, faded, faded, purple);
  ImGui::Dummy({width, 2});
}

ImVec4 selectionInk(ImVec4 selected) {
  const auto linear = [](float channel) {
    return channel <= .04045f ? channel/12.92f : std::pow((channel+.055f)/1.055f,2.4f);
  };
  const float luminance = .2126f*linear(selected.x)+.7152f*linear(selected.y)+.0722f*linear(selected.z);
  const auto navy = editorColor(0x101822);
  const float darkL = .2126f*linear(navy.x)+.7152f*linear(navy.y)+.0722f*linear(navy.z);
  const float whiteContrast = 1.05f/(luminance+.05f);
  const float navyContrast = (luminance+.05f)/(darkL+.05f);
  if (whiteContrast >= navyContrast && whiteContrast >= 4.5f) return {1,1,1,1};
  return navyContrast >= 4.5f ? navy : ImVec4(0,0,0,1);
}

void pushShellSelection(bool active, ImVec4 resting, ImVec2 size) {
  const auto selected = ImGui::GetStyleColorVec4(ImGuiCol_TabSelected);
  ImGui::PushStyleColor(ImGuiCol_Button,active ? selected : resting);
  if (active) {
    const auto hovered = shellMix(selected,{1,1,1,1},.08f);
    const auto p = ImGui::GetCursorScreenPos();
    const bool highlight = ImGui::IsWindowHovered() && !ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
      ImGui::IsMouseHoveringRect(p,{p.x+size.x,p.y+size.y});
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,hovered);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,selected);
    ImGui::PushStyleColor(ImGuiCol_Text,selectionInk(highlight ? hovered : selected));
  }
}

bool studioIconButton(const char* id, StudioGlyph icon, const char* caption, bool active = false,
                      ImVec2 size = {32, 32}, bool nativeHover = false) {
  pushShellSelection(active,nativeHover ? ImGui::GetStyleColorVec4(ImGuiCol_WindowBg) : ImVec4(0,0,0,0),size);
  const bool clicked = ImGui::Button(id, size);
  const auto box = ImGui::GetItemRectMin();
  const float extent = icon == StudioGlyph::ZoomIn || icon == StudioGlyph::ZoomOut
    ? StudioDesign::zoomIconSize : StudioDesign::iconSize;
  studioGlyph(icon, {box.x + (size.x - extent) * .5f, box.y + (size.y - extent) * .5f},
              extent, ImGui::GetColorU32(ImGuiCol_Text));
  ImGui::PopStyleColor(active ? 4 : 1);
  ImGui::SetItemTooltip("%s",caption);
  return clicked;
}

constexpr auto chromeBandFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoFocusOnAppearing;

void paintShellBand(ImVec4 color, ImVec4 edge, bool vertical = false) {
  auto* draw = ImGui::GetWindowDrawList();
  const auto p = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
  const ImVec2 end{p.x+size.x,p.y+size.y};
  const auto shade = [color](float delta) {
    return ImGui::GetColorU32({color.x+delta,color.y+delta,color.z+delta,1});
  };
  draw->PushClipRect(p,end,false);
  const auto top = shade(2.f/255), bottom = shade(-2.f/255);
  draw->AddRectFilledMultiColor(p,end,top,top,bottom,bottom);
  if (vertical) draw->AddLine({end.x-1,p.y},{end.x-1,end.y},ImGui::GetColorU32(edge));
  else draw->AddLine({p.x,end.y-1},{end.x,end.y-1},ImGui::GetColorU32(edge));
  draw->PopClipRect();
}

void chromeRule(ImVec2 first, ImVec2 last) {
  ImGui::GetWindowDrawList()->AddLine(first,last,ImGui::GetColorU32(ImGuiCol_Border,.65f));
}

void studioFileIcon(std::string_view name, ImVec2 pos, ImU32 ink) {
  const auto type = studioFileKind(name);
  if (type.badge.empty()) {
    studioGlyph(type.glyph,{pos.x+4,pos.y},17,ink);
    return;
  }
  auto* draw = ImGui::GetWindowDrawList();
  auto* font = StudioDesign::shellFont(StudioDesign::menuFont);
  const float size = 10.f;
  const auto width = font->CalcTextSizeA(size,FLT_MAX,0,type.badge.data(),type.badge.data()+type.badge.size()).x;
  draw->AddRectFilled({pos.x+1,pos.y+1},{pos.x+25,pos.y+16},ImGui::GetColorU32(ImGuiCol_FrameBg),3.f);
  draw->AddRect({pos.x+1,pos.y+1},{pos.x+25,pos.y+16},ImGui::GetColorU32(ImGuiCol_Border),3.f);
  draw->AddText(font,size,{pos.x+(26-width)*.5f,pos.y+3},ink,type.badge.data(),type.badge.data()+type.badge.size());
}

Code::Language generatedLanguage(TargetLanguage language) {
  switch (language) {
    case TargetLanguage::C: return Code::Language::C;
    case TargetLanguage::Cpp: return Code::Language::Cpp;
    case TargetLanguage::CSharp: return Code::Language::CSharp;
    case TargetLanguage::Rust: return Code::Language::Rust;
    case TargetLanguage::Java: return Code::Language::Java;
    case TargetLanguage::Python: return Code::Language::Python;
  }
  return Code::Language::Text;
}

void paintIdeHeader(const WorkspacePanelColors& colors) {
  auto* draw = ImGui::GetWindowDrawList();
  const auto* window = ImGui::GetCurrentWindow();
  const auto lo = ImVec2(window->Pos.x+1,window->Pos.y+1);
  const auto hi = ImVec2(window->Pos.x+window->Size.x-1,window->Pos.y+StudioDesign::ideHeaderHeight);
  draw->PushClipRect(window->OuterRectClipped.Min,window->OuterRectClipped.Max,false);
  drawStudioGradient(*draw,lo,hi,StudioDesign::panelRadius,colors.headerTop,colors.headerBottom,ImDrawFlags_RoundCornersTop);
  draw->AddLine({lo.x,hi.y-.5f},{hi.x,hi.y-.5f},ImGui::GetColorU32(colors.outline));
  draw->PopClipRect();
}

void idePaneBody() {
  const auto* window = ImGui::GetCurrentWindow();
  ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(),StudioDesign::ideHeaderHeight+5.f+window->Scroll.y));
}

bool studioDocumentTab(std::string_view name, const char* origin, float width, bool dirty, const char* closeText) {
  constexpr float height = 31.f;
  constexpr float closeSize = 27.f;
  const std::string text = std::string(name)+(dirty ? " *" : "");
  const float captionWidth = std::max(16.f,width-closeSize-43.f);
  const auto visible = ellipsizeUtf8(text,captionWidth);
  const auto start = ImGui::GetCursorScreenPos();
  const float titleWidth = ImGui::CalcTextSize(visible.c_str()).x+41.f;
  auto* draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(start,{start.x+titleWidth+closeSize,start.y+height},
    ImGui::GetColorU32(ImGuiCol_Tab),StudioDesign::controlRadius,ImDrawFlags_RoundCornersTop);
  draw->AddLine({start.x+2,start.y+height},{start.x+titleWidth+closeSize-2,start.y+height},
    ImGui::GetColorU32(ImGuiCol_CheckMark),2);
  studioFileIcon(name,{start.x+6,start.y+(height-17.f)*.5f},ImGui::GetColorU32(ImGuiCol_CheckMark));
  draw->AddText({start.x+37,start.y+(height-ImGui::GetFontSize())*.5f},ImGui::GetColorU32(ImGuiCol_Text),visible.c_str());
  ImGui::Dummy({titleWidth,height});
  ImGui::SetItemTooltip("%s",origin);
  ImGui::SameLine(0,0);
  ImGui::BeginDisabled(dirty);
  ImGui::PushStyleColor(ImGuiCol_Button,{0,0,0,0});
  const bool close = studioGlyphButton("###IdeCloseDocument",StudioGlyph::Close,dirty ? nullptr : closeText,
                                      {closeSize,height},16);
  ImGui::PopStyleColor();
  ImGui::EndDisabled();
  if (dirty && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip|ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("%s",surfaceText(StudioText::IdeSaveBeforeClose));
  return close;
}

bool ideTreeFolder(const char* id, std::string_view name, ImGuiTreeNodeFlags flags = 0) {
  const auto text = ImGui::GetColorU32(ImGuiCol_Text);
  const auto icon = ImGui::GetColorU32(ImGuiCol_CheckMark);
  const bool tabler = studioIconFont(*ImGui::GetIO().Fonts) != nullptr;
  if (tabler) ImGui::PushStyleColor(ImGuiCol_Text,{0,0,0,0});
  const auto pos = ImGui::GetCursorScreenPos();
  const bool open = ImGui::TreeNodeEx(id,flags|ImGuiTreeNodeFlags_SpanAvailWidth|ImGuiTreeNodeFlags_FramePadding,
                                     "%.*s",static_cast<int>(name.size()),name.data());
  if (tabler) {
    ImGui::PopStyleColor();
    if (ImGui::IsItemVisible()) {
      const auto hi = ImGui::GetItemRectMax();
      const float top = pos.y+(ImGui::GetItemRectSize().y-16.f)*.5f;
      studioGlyph(open ? StudioGlyph::ChevronDown : StudioGlyph::ChevronRight,{pos.x,top},16,text);
      studioGlyph(open ? StudioGlyph::Open : StudioGlyph::Folder,{pos.x+20,top},17,icon);
      const auto caption = ellipsizeUtf8(std::string(name),std::max(1.f,hi.x-pos.x-44));
      ImGui::GetWindowDrawList()->AddText({pos.x+44,pos.y+(ImGui::GetItemRectSize().y-ImGui::GetFontSize())*.5f},
        text,caption.c_str());
    }
  }
  return open;
}

bool ideFileRow(const char* id, std::string_view name, bool selected, const char* context,
                const ShellColors& colors) {
  const auto pos = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const auto text = selected ? selectionInk(colors.selected) : colors.text;
  ImGui::PushStyleColor(ImGuiCol_Header,colors.selected);
  ImGui::PushStyleColor(ImGuiCol_HeaderHovered,selected ? colors.selected : shellMix(colors.field,colors.selected,.22f));
  ImGui::PushStyleColor(ImGuiCol_HeaderActive,colors.selected);
  const bool result = ImGui::Selectable(id,selected,0,{width,StudioDesign::ideRowHeight});
  ImGui::PopStyleColor(3);
  if (ImGui::IsItemVisible()) {
    const auto caption = ellipsizeUtf8(std::string(name),std::max(1.f,width-36));
    studioFileIcon(name,{pos.x+2,pos.y+(StudioDesign::ideRowHeight-17)*.5f},ImGui::GetColorU32(text));
    ImGui::GetWindowDrawList()->AddText({pos.x+33,pos.y+(StudioDesign::ideRowHeight-ImGui::GetFontSize())*.5f},
      ImGui::GetColorU32(text),caption.c_str());
  }
  ImGui::SetItemTooltip("%s",context);
  return result;
}

// Recolor the glyphs already laid out by the pinned InputText widget. Its own
// selection, caret, hit testing and IME continue to use that same layout.
void tintEditableGlyphs(ImGuiWindow& input, const Code::Source& source, const std::vector<Code::Span>& spans,
                        ImU32 marker, ImVec2 padding, float scrollX) {
  auto& vertices = input.DrawList->VtxBuffer;
  if (vertices.empty()) return;
  const auto palette = StudioDesign::syntaxColors();
  const auto clip = input.InnerClipRect;
  const float size = ImGui::GetFontSize();
  auto* baked = ImGui::GetFontBaked();
  const float scale = size/baked->Size;
  const float left = std::trunc(input.DC.CursorStartPos.x+padding.x-scrollX);
  const float top = std::trunc(input.InnerRect.Min.y+input.WindowPadding.y+padding.y-input.Scroll.y);
  int vertex = 0;
  size_t first = static_cast<size_t>(std::max(0.f,std::ceil((clip.Min.y-top)/size-1.f)));
  const Code::Span* span = spans.data();
  const auto* last=spans.empty() ? span : span+spans.size();
  for (size_t row=first; row<source.lines.size(); ++row) {
    const float y=top+static_cast<float>(row)*size;
    if (y>clip.Max.y) break;
    float x=left;
    const auto line=source.line(row);
    for (auto* ch=line.data(); ch<line.data()+line.size();) {
      if (x>clip.Max.x+size) break;
      const auto offset=source.lines[row]+static_cast<uint32_t>(ch-line.data());
      unsigned int cp=0;
      const auto advance=ImTextCharFromUtf8(&cp,ch,line.data()+line.size());
      if (advance<1) break;
      ch+=advance;
      // ImFont::RenderText skips carriage returns without consuming any width.
      if (cp=='\r') continue;
      const auto* glyph=baked->FindGlyph(static_cast<ImWchar>(cp));
      if (!glyph) continue;
      const float gx=x+glyph->X0*scale, gy=y+glyph->Y0*scale;
      x+=glyph->AdvanceX*scale;
      if (!glyph->Visible || glyph->Colored || gx>clip.Max.x || x-glyph->AdvanceX*scale+glyph->X1*scale<clip.Min.x) continue;
      while (vertex<vertices.Size && vertices[vertex].col!=marker) ++vertex;
      if (vertex+3>=vertices.Size) break;
      // The UV and position guard fails closed if the native glyph layout changes.
      const auto& v=vertices[vertex];
      if (v.uv.x!=glyph->U0 || v.uv.y!=glyph->V0 || std::abs(v.pos.x-gx)>.05f || std::abs(v.pos.y-gy)>.05f)
        continue;
      while (span!=last && span->end<=offset) ++span;
      const auto role=span!=last && span->start<=offset ? span->role : Code::Role::Text;
      const auto ink=palette[static_cast<size_t>(role)];
      for (int i=0;i<4;++i) vertices[vertex+i].col=ink;
      vertex+=4;
    }
  }
  // This also restores the native cursor and all text if there is no accepted match.
  for (auto& vertexData:vertices) if (vertexData.col==marker) vertexData.col=palette[0];
}

void studioEditableCode(std::string& text, Code::Highlight& syntax, Code::Semantic& semantic,
                        Code::Language language, std::string_view location, const std::filesystem::path& root) {
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::codeFont));
  const auto lo = ImGui::GetCursorScreenPos();
  const auto height = ImGui::GetContentRegionAvail().y;
  constexpr float gutter = StudioDesign::ideGutter;
  constexpr ImVec2 padding{10.f,8.f};
  const auto id = ImGui::GetID("##WorkspaceEdit");
  const auto* pane = ImGui::GetCurrentWindow();
  ImGui::SetCursorScreenPos({lo.x+gutter,lo.y});
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,padding);
  constexpr ImVec4 mark(1.f/255,2.f/255,3.f/255,1.f);
  const auto marker = ImGui::GetColorU32(mark);
  const bool colored = language!=Code::Language::Text;
  if (colored) ImGui::PushStyleColor(ImGuiCol_Text,mark);
  ImGui::InputTextMultiline("##WorkspaceEdit",&text,{-FLT_MIN,-FLT_MIN},ImGuiInputTextFlags_AllowTabInput);
  if (colored) ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  const auto child = std::find_if(pane->DC.ChildWindows.begin(),pane->DC.ChildWindows.end(),
    [id](const ImGuiWindow* window) { return window->ChildId == id; });
  const auto& source=syntax.observe(text,language,location);
  semantic.observe(source,root);
  if (child != pane->DC.ChildWindows.end()) {
    auto* input = *child;
    auto* draw = ImGui::GetWindowDrawList();
    const auto high = ImVec2(lo.x+gutter,lo.y+height);
    draw->PushClipRect(lo,{high.x,std::min(high.y,input->InnerRect.Max.y)},true);
    draw->AddRectFilled(lo,high,ImGui::GetColorU32(ImGuiCol_FrameBg,.44f));
    draw->AddLine({high.x-1,lo.y},{high.x-1,high.y},ImGui::GetColorU32(ImGuiCol_Border,.60f));
    const float lineHeight = ImGui::GetTextLineHeight();
    const auto lines = static_cast<int>(source->lines.size());
    const int first = std::max(0,static_cast<int>((input->Scroll.y-padding.y)/lineHeight));
    const float top = lo.y+padding.y-input->Scroll.y;
    const auto end=static_cast<uint32_t>(std::min(lines,first+static_cast<int>(height/lineHeight)+3));
    syntax.request(static_cast<uint32_t>(first),end);
    if (colored) {
      const auto tokens=syntax.withSemantic(semantic.result(*source));
      const auto* state=ImGui::GetInputTextState(id);
      const float scrollX=state && (ImGui::GetActiveID()==id || ImGui::GetActiveID()==ImGui::GetWindowScrollbarID(input,ImGuiAxis_Y)) ? state->Scroll.x : 0;
      const std::vector<Code::Span> empty;
      tintEditableGlyphs(*input,*source,tokens ? tokens->spans : empty,marker,padding,scrollX);
    }
    for (int row=first; row<lines && top+row*lineHeight<high.y; ++row) {
      const auto counter = std::to_string(row+1);
      draw->AddText({high.x-10-ImGui::CalcTextSize(counter.c_str()).x,top+row*lineHeight},
        ImGui::GetColorU32(ImGuiCol_TextDisabled),counter.c_str());
    }
    draw->PopClipRect();
  }
  ImGui::PopFont();
}

std::string studioSearchText(std::string_view text) {
  std::string result(text);
  for (auto& ch : result) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
  return result;
}

void renderStudioCode(Code::Highlight& highlight, std::string_view bytes, Code::Language language, bool designer = false) {
  const auto& source=highlight.observe(bytes,language);
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::codeFont));
  if (designer) ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{6,4});
  const float height = ImGui::GetTextLineHeightWithSpacing();
  const auto start = ImGui::GetCursorScreenPos();
  const auto count=static_cast<int>(source->lines.size());
  const float gutter = std::max(designer ? 36.f : StudioDesign::ideGutter,
    ImGui::CalcTextSize(std::to_string(count).c_str()).x+20);
  const float fixedGutter = start.x+ImGui::GetScrollX();
  std::vector<std::pair<int,float>> visibleLineNumbers;
  const auto lineNumber = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  const auto palette = StudioDesign::syntaxColors();
  const auto result=highlight.result();
  const auto widest=gutter+ImGui::CalcTextSize("M").x*source->longestLine;
  auto* draw = ImGui::GetWindowDrawList();
  if (designer) {
    const auto low = draw->GetClipRectMin();
    const auto high = draw->GetClipRectMax();
    const float end = start.x + gutter - 6;
    if (end > low.x) {
      draw->AddRectFilled({low.x,low.y},{end,high.y},ImGui::GetColorU32(ImGuiCol_FrameBg,.55f));
      draw->AddLine({end,low.y},{end,high.y},ImGui::GetColorU32(ImGuiCol_Border));
    }
  }
  ImGuiListClipper clipper;
  clipper.Begin(count,height);
  while (clipper.Step()) {
    highlight.request(static_cast<uint32_t>(clipper.DisplayStart),static_cast<uint32_t>(clipper.DisplayEnd));
    for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
      const auto y = ImGui::GetCursorScreenPos().y;
      const auto counter = std::to_string(row+1);
      if (designer) draw->AddText({start.x+gutter-12-ImGui::CalcTextSize(counter.c_str()).x,y},lineNumber,counter.c_str());
      else visibleLineNumbers.emplace_back(row+1,y);
      const auto line=source->line(static_cast<size_t>(row));
      const auto lineStart=source->lines[static_cast<size_t>(row)];
      const auto lineEnd=lineStart+static_cast<uint32_t>(line.size());
      float x=start.x+gutter;
      const auto paint=[&](uint32_t low,uint32_t high,Code::Role role) {
        if (high<=low) return;
        const auto* first=source->text.data()+low;
        const auto* last=source->text.data()+high;
        draw->AddText({x,y},palette[static_cast<size_t>(role)],first,last);
        x+=ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(),FLT_MAX,0,first,last).x;
      };
      auto at=lineStart;
      if (result) {
        auto item=std::lower_bound(result->spans.begin(),result->spans.end(),at,
          [](const auto& span,uint32_t offset) { return span.end<=offset; });
        while (item!=result->spans.end() && item->start<lineEnd) {
          paint(at,item->start,Code::Role::Text);
          paint(std::max(at,item->start),std::min(lineEnd,item->end),item->role);
          at=std::min(lineEnd,item->end);
          ++item;
        }
      }
      paint(at,lineEnd,Code::Role::Text);
      ImGui::Dummy({std::max(x-start.x,widest),ImGui::GetTextLineHeight()});
    }
  }

  if (designer) ImGui::PopStyleVar();
  else {
    const auto low = draw->GetClipRectMin();
    const auto high = draw->GetClipRectMax();
    const float edge = fixedGutter+gutter-7;
    const auto background = shellMix(ImGui::GetStyleColorVec4(ImGuiCol_ChildBg),
      ImGui::GetStyleColorVec4(ImGuiCol_FrameBg),.20f);
    draw->AddRectFilled(low,{edge,high.y},ImGui::GetColorU32(background));
    draw->AddLine({edge,low.y},{edge,high.y},ImGui::GetColorU32(ImGuiCol_Border,.60f));
    for (const auto& [row,y] : visibleLineNumbers) {
      const auto counter = std::to_string(row);
      draw->AddText({edge-7-ImGui::CalcTextSize(counter.c_str()).x,y},lineNumber,counter.c_str());
    }
  }
  ImGui::PopFont();
}

void selectCppRenderer(const std::string& label, CppRenderer& renderer) {
  if (beginStudioSelector(label.c_str(),cppRendererLabel(renderer))) {
    for (const auto choice : {CppRenderer::OpenGL,CppRenderer::Vulkan})
      if (ImGui::Selectable(cppRendererLabel(choice), choice == renderer)) renderer = choice;
    ImGui::EndCombo();
  }
}

StudioText buildStatusText(BuildPhase phase) {
  switch (phase) {
    case BuildPhase::Idle: return StudioText::BuildIdle;
    case BuildPhase::Configuring: return StudioText::BuildConfiguring;
    case BuildPhase::Restoring: return StudioText::BuildRestoring;
    case BuildPhase::Building: return StudioText::BuildBuilding;
    case BuildPhase::Checking: return StudioText::BuildChecking;
    case BuildPhase::CheckingJava: return StudioText::BuildCheckingJava;
    case BuildPhase::CheckingRust: return StudioText::BuildCheckingRust;
    case BuildPhase::Ready: return StudioText::BuildReady;
    case BuildPhase::Running: return StudioText::BuildRunning;
    case BuildPhase::Stopping: return StudioText::BuildStopping;
    case BuildPhase::Cancelled: return StudioText::BuildCancelled;
    case BuildPhase::Failed: return StudioText::BuildFailed;
  }
  return StudioText::BuildFailed;
}

bool canvasWindowHovered() {
  const auto* hovered = ImGui::GetCurrentContext()->HoveredWindow;
  return hovered && (hovered->RootWindow == ImGui::GetCurrentWindow() ||
    std::strstr(hovered->RootWindow->Name, "###canvas_") != nullptr);
}

void sameLineIfFits(const char* nextLabel, float minimumWidth = 0.0f) {
  const auto& style = ImGui::GetStyle();
  const float needed = std::max(minimumWidth, ImGui::CalcTextSize(nextLabel, nullptr, true).x + 2 * style.FramePadding.x);
  const float rightEdge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
  if (ImGui::GetItemRectMax().x + style.ItemSpacing.x + needed <= rightEdge) ImGui::SameLine();
}

void clipCanvasWindow(ImVec2 minimum, ImVec2 maximum) {
  auto* window = ImGui::GetCurrentWindow();
  const ImRect viewport(minimum, maximum);
  window->OuterRectClipped.ClipWithFull(viewport);
  if (window->OuterRectClipped.GetWidth() <= 0 || window->OuterRectClipped.GetHeight() <= 0)
    window->Flags |= ImGuiWindowFlags_NoMouseInputs;

  // Begin already drew the window decorations. Clip those commands as well as
  // widgets and nested child windows, which inherit the current ImGui clip.
  for (auto& command : window->DrawList->CmdBuffer) {
    if (command.ElemCount == 0) continue;
    ImRect clipped(command.ClipRect);
    clipped.ClipWithFull(viewport);
    command.ClipRect = clipped.ToVec4();
  }
  ImGui::PushClipRect(minimum, maximum, true);
}

std::filesystem::path absolutePickerPath(std::string_view text) {
  if (text.empty() || text.find('\0') != std::string_view::npos) return {};
  try {
    auto path = pathFromUtf8(text);
    return path.is_absolute() ? path.lexically_normal() : std::filesystem::path{};
  } catch (const std::exception&) { return {}; }
}

std::filesystem::path selectedProjectDestination(std::string_view location,const std::string& name) {
  const auto folder = absolutePickerPath(location);
  if (folder.empty() || name.empty() || name.back() == '.' || name.back() == ' ' ||
      name.find_first_of("/\\:<>\"|?*") != std::string::npos ||
      std::any_of(name.begin(),name.end(),[](unsigned char c) { return c < 32; })) return {};
  try { return folder / pathFromUtf8(name+".isfs"); }
  catch (const std::exception&) { return {}; }
}

FilePickResult pickStudioFile(const FilePickRequest& request) {
  if (!ImGui::GetIO().BackendPlatformUserData) return {{},true};
  return pickNativeFile(request);
}

void nativePathField(const char* id,const char* caption,const char* browse,const char* unavailable,
                     std::string& value,FilePickMode mode,std::string& status,
                     std::vector<std::string> extensions = {},const char* hint = "",const std::filesystem::path& child = {}) {
  if (*caption) ImGui::TextWrapped("%s",caption);
  ImGui::SetNextItemWidth(std::max(40.f,ImGui::GetContentRegionAvail().x-dialogActionWidth(browse)));
  ImGui::InputTextWithHint(id,hint,&value);
  ImGui::SameLine();
  ImGui::PushID(id);
  if (secondaryAction(browse,StudioGlyph::Open,{0,ImGui::GetFrameHeight()})) {
    const auto current = absolutePickerPath(value);
    const auto folder = current.empty() ? projectFileHome() :
      mode == FilePickMode::Directory && child.empty() ? current : current.parent_path();
    const auto result = pickStudioFile({mode,*caption ? caption : browse,folder,
      mode == FilePickMode::Save ? pathToUtf8(current.filename()) : std::string{},std::move(extensions)});
    if (!result.path.empty()) { value = pathToUtf8(child.empty() ? result.path : result.path / child); status.clear(); }
    else if (result.unavailable) status = unavailable;
  }
  ImGui::PopID();
}

struct PaletteEntry {
  WidgetType type;
  StudioText label;
  StudioText category;
  const char* preset = nullptr;
};

constexpr PaletteEntry kPalette[] = {
    {WidgetType::Window, StudioText::PaletteWindow, StudioText::PaletteContainers},
    {WidgetType::ChildWindow, StudioText::PaletteChild, StudioText::PaletteContainers},
    {WidgetType::Loader, StudioText::PaletteLoader, StudioText::PaletteContainers},
    {WidgetType::Component, StudioText::PaletteComponent, StudioText::PaletteContainers},
    {WidgetType::Repeater, StudioText::PaletteRepeater, StudioText::PaletteContainers},
    {WidgetType::Animation, StudioText::PaletteAnimation, StudioText::PaletteContainers},
    {WidgetType::MenuBar, StudioText::PaletteMenuBar, StudioText::PaletteContainers},
    {WidgetType::TabBar, StudioText::PaletteTabs, StudioText::PaletteContainers},
    {WidgetType::CollapsingHeader, StudioText::PaletteCollapsible, StudioText::PaletteContainers},
    {WidgetType::Table, StudioText::PaletteTable, StudioText::PaletteContainers},
    {WidgetType::Group, StudioText::PaletteGroup, StudioText::PaletteContainers},
    {WidgetType::TreeNode, StudioText::PaletteTree, StudioText::PaletteContainers},
    {WidgetType::RowLayout, StudioText::PaletteRow, StudioText::PalettePositioners},
    {WidgetType::PositionerFlow, StudioText::PaletteFlow, StudioText::PalettePositioners},
    {WidgetType::ColumnLayout, StudioText::PaletteColumn, StudioText::PalettePositioners},
    {WidgetType::GridLayout, StudioText::PaletteGrid, StudioText::PalettePositioners},
    {WidgetType::ListView, StudioText::PaletteListView, StudioText::PaletteViews},
    {WidgetType::GridView, StudioText::PaletteGridView, StudioText::PaletteViews},
    {WidgetType::PathView, StudioText::PalettePathView, StudioText::PaletteViews},
    {WidgetType::Text, StudioText::PaletteText, StudioText::PaletteControls},
    {WidgetType::TextColored, StudioText::PaletteColoredText, StudioText::PaletteControls},
    {WidgetType::Button, StudioText::PaletteButton, StudioText::PaletteControls},
    {WidgetType::TitleBarButton, StudioText::PaletteTitleButton, StudioText::PaletteControls},
    {WidgetType::Image, StudioText::Image, StudioText::PaletteControls},
    {WidgetType::ImageButton, StudioText::PaletteImageButton, StudioText::PaletteControls},
    {WidgetType::SmallButton, StudioText::PaletteSmallButton, StudioText::PaletteControls},
    {WidgetType::ArrowButton, StudioText::PaletteArrowButton, StudioText::PaletteControls},
    {WidgetType::ColorButton, StudioText::PaletteColorButton, StudioText::PaletteControls},
    {WidgetType::Selectable, StudioText::PaletteSelectable, StudioText::PaletteControls},
    {WidgetType::TextWrapped, StudioText::PaletteWrappedText, StudioText::PaletteControls},
    {WidgetType::BulletText, StudioText::PaletteBulletText, StudioText::PaletteControls},
    {WidgetType::HelpMarker, StudioText::PaletteHelpMarker, StudioText::PaletteControls},
    {WidgetType::Checkbox, StudioText::PaletteCheckbox, StudioText::PaletteControls},
    {WidgetType::RadioButton, StudioText::PaletteRadio, StudioText::PaletteControls},
    {WidgetType::SliderFloat, StudioText::PaletteFloatSlider, StudioText::PaletteControls},
    {WidgetType::SliderInt, StudioText::PaletteIntSlider, StudioText::PaletteControls},
    {WidgetType::InputText, StudioText::PaletteTextInput, StudioText::PaletteControls},
    {WidgetType::InputMultiline, StudioText::PaletteMultiline, StudioText::PaletteControls},
    {WidgetType::InputFloat, StudioText::PaletteFloatInput, StudioText::PaletteControls},
    {WidgetType::InputInt, StudioText::PaletteIntInput, StudioText::PaletteControls},
    {WidgetType::SliderFloat2, StudioText::PaletteSlider2, StudioText::PaletteControls},
    {WidgetType::SliderFloat3, StudioText::PaletteSlider3, StudioText::PaletteControls},
    {WidgetType::SliderAngle, StudioText::PaletteAngleSlider, StudioText::PaletteControls},
    {WidgetType::DragFloat, StudioText::PaletteDragFloat, StudioText::PaletteControls},
    {WidgetType::DragFloat3, StudioText::PaletteDragFloat3, StudioText::PaletteControls},
    {WidgetType::DragInt, StudioText::PaletteDragInt, StudioText::PaletteControls},
    {WidgetType::ColorEdit3, StudioText::PaletteRgb, StudioText::PaletteControls},
    {WidgetType::Listbox, StudioText::PaletteListBox, StudioText::PaletteControls},
    {WidgetType::Combo, StudioText::PaletteCombo, StudioText::PaletteControls},
    {WidgetType::ColorEdit4, StudioText::PaletteRgba, StudioText::PaletteControls},
    {WidgetType::ProgressBar, StudioText::PaletteProgress, StudioText::PaletteControls},
    {WidgetType::Toggle, StudioText::PaletteToggle, StudioText::PaletteIndicatorGroup},
    {WidgetType::Spinner, StudioText::PaletteSpinner, StudioText::PaletteIndicatorGroup},
    {WidgetType::CircularProgress, StudioText::PaletteCircularProgress, StudioText::PaletteIndicatorGroup},
    {WidgetType::Chart2d, StudioText::PaletteLine2d, StudioText::PaletteCharts2d, "line"},
    {WidgetType::Chart2d, StudioText::PaletteArea2d, StudioText::PaletteCharts2d, "area"},
    {WidgetType::Chart2d, StudioText::PaletteBar2d, StudioText::PaletteCharts2d, "bar"},
    {WidgetType::Chart2d, StudioText::PaletteDonut, StudioText::PaletteCharts2d, "pie"},
    {WidgetType::Chart2d, StudioText::PaletteScatter2d, StudioText::PaletteCharts2d, "scatter"},
    {WidgetType::Chart2d, StudioText::PaletteSpline, StudioText::PaletteCharts2d, "spline"},
    {WidgetType::Chart3d, StudioText::PaletteBar3d, StudioText::PaletteCharts3d, "bars"},
    {WidgetType::Chart3d, StudioText::PaletteScatter3d, StudioText::PaletteCharts3d, "scatter"},
    {WidgetType::Chart3d, StudioText::PaletteSurface3d, StudioText::PaletteCharts3d, "surface"},
    {WidgetType::PlotLines, StudioText::PaletteCompactLine, StudioText::PaletteCompactCharts},
    {WidgetType::PlotHistogram, StudioText::PaletteCompactHist, StudioText::PaletteCompactCharts},
    {WidgetType::Separator, StudioText::PaletteSeparator, StudioText::PaletteUtilities},
    {WidgetType::Spacing, StudioText::PaletteSpacing, StudioText::PaletteUtilities},
    {WidgetType::SeparatorText, StudioText::PaletteTextSeparator, StudioText::PaletteUtilities},
    {WidgetType::Dummy, StudioText::PaletteDummy, StudioText::PaletteUtilities},
    {WidgetType::SameLine, StudioText::PaletteSameLine, StudioText::PaletteUtilities},
    {WidgetType::Knob, StudioText::CatalogKnob, StudioText::ExtensionsInstalled},
};

}  // namespace

StudioApp::StudioApp(bool persistenceEnabled, std::optional<StudioProject> initialProject, NativeImageCache* images,
                     Code::Highlight::ReadyCallback generatedCodeReady)
  : previewRenderer_(images), designRenderer_(images), welcomeOpen_(persistenceEnabled && !initialProject),
    images_(images), persistenceEnabled_(persistenceEnabled), generatedHighlight_(generatedCodeReady), workspaceHighlight_(generatedCodeReady) {
  if (persistenceEnabled_) {
    try {
      const auto state = defaultStudioStateDirectory();
      locale_.load(state);
      appearance_ = loadEditorAppearance(state);
      layout_ = loadEditorLayout(state);
      std::error_code layoutError;
      useInitialDesignerLayout_ = !std::filesystem::exists(state / "layout.json",layoutError) && !layoutError;
      updates_.load(state);
      news_.load(state);
      const auto favorites = readTextFile(state / "widget-favorites.json", 64 * 1024);
      if (favorites) {
        const auto entries = nlohmann::json::parse(favorites.text, nullptr, false);
        if (entries.is_array())
          for (const auto& entry : entries)
            if (entry.is_string()) widgetFavorites_.insert(entry.get<std::string>());
      }
    }
    catch (const std::filesystem::filesystem_error&) { /* The default language is still usable. */ }
    catch (const std::runtime_error&) { /* The state directory may be unavailable. */ }
  }
  project_ = initialProject ? std::move(*initialProject) : createDefaultProject("ImGuiStudioCpp");
  const auto validInitial = projectFromJson(projectToJson(project_));
  if (!validInitial) throw std::runtime_error("Invalid initial project: " + validInitial.error);
  if (!project_.nodes.empty()) {
    selectNode(project_.nodes.front().id);
  }
  snapshots_.saveSnapshot(project_, tr(StudioText::ProjectCreated), SnapshotKind::Milestone, true);
  savedState_ = projectToJson(project_).dump();
  if (persistenceEnabled_) {
    try {
      const auto result = widgetLibrary_.load(defaultStudioStateDirectory());
      if (!result) libraryStatus_ = result.error;
      extensions_->load(defaultStudioStateDirectory());
      marketplace_.load(defaultStudioStateDirectory());
    } catch (const std::exception& e) { libraryStatus_ = e.what(); }
    try {
      if (!buildProfiles_.load(defaultStudioStateDirectory() / "build_profiles.json",
          pathToUtf8(std::filesystem::current_path() / "build" / "studio-projects")))
        buildProfileStatus_ = "Perfiles en modo de sesion: " + buildProfiles_.error();
      const auto initialized = recoverySession_.initialize(defaultStudioStateDirectory());
      if (!initialized) fileStatus_ = std::string(tr(StudioText::RecoveryUnavailable)) + initialized.error;
      else {
        std::vector<std::string> errors;
        recoveryCandidates_ = recoverySession_.scan(errors);
        openRecoveryPopup_ = !recoveryCandidates_.empty();
        for (const auto& error : errors) fileStatus_ += "\n" + error;
      }
    } catch (const std::exception& e) { fileStatus_ = e.what(); }
    try {
      const auto recent = readTextFile(defaultStudioStateDirectory() / "recent_projects.json", kRecentFileLimit);
      if (recent) {
        const auto list = Json::parse(recent.text, nullptr, false);
        if (list.is_array()) for (const auto& item : list) {
          if (recentProjects_.size() == kRecentProjectLimit) break;
          if (!item.is_string()) continue;
          const auto& name = item.get_ref<const std::string&>();
          if (!name.empty() && name.find('\0') == std::string::npos)
            recentProjects_.push_back(pathFromUtf8(name));
        }
      }
    } catch (const std::exception&) {
      fileStatus_ += std::string("\n") + tr(StudioText::ReadRecentsError);
    }
  }
}

void StudioApp::commitChange(const StudioProject& next, bool recordUndo) {
  if (!projectEditable_) { fileStatus_ = tr(StudioText::IsfsReadOnly); return; }
  if (projectToJson(next) == projectToJson(project_)) return;
  if (recordUndo) {
    interactiveEdit_ = false;
    past_.push_back(project_);
    if (past_.size() > 40) past_.erase(past_.begin());
  }
  future_.clear();
  project_ = next;
  codePreview_.reset();
  ideBundle_.reset();
  canvasNeedsSync_ = true;
  previewProject_.reset(); previewRenderer_.reset();
#ifdef STUDIO_ISEP_LOCAL
  ++documentRevision_;
  pruneIsepInstances();
#endif
  lastEditMs_ = nowUnixMs();
  pendingAutoSave_ = true;
  recoveryDirty_ = true;
}

void StudioApp::undo() {
  if (past_.empty()) return;
  future_.insert(future_.begin(), project_);
  project_ = past_.back();
  codePreview_.reset();
  ideBundle_.reset();
  past_.pop_back();
  canvasNeedsSync_ = true;
  previewProject_.reset(); previewRenderer_.reset();
#ifdef STUDIO_ISEP_LOCAL
  ++documentRevision_;
  pruneIsepInstances();
#endif
  pendingAutoSave_ = true;
  recoveryDirty_ = true;
  lastEditMs_ = nowUnixMs();
}

void StudioApp::redo() {
  if (future_.empty()) return;
  past_.push_back(project_);
  project_ = future_.front();
  codePreview_.reset();
  ideBundle_.reset();
  future_.erase(future_.begin());
  canvasNeedsSync_ = true;
  previewProject_.reset(); previewRenderer_.reset();
#ifdef STUDIO_ISEP_LOCAL
  ++documentRevision_;
  pruneIsepInstances();
#endif
  pendingAutoSave_ = true;
  recoveryDirty_ = true;
  lastEditMs_ = nowUnixMs();
}

void StudioApp::selectNode(const std::string& id) {
  selectedIds_ = id.empty() ? std::vector<std::string>{} : std::vector<std::string>{id};
}

bool StudioApp::isEditableWidget(const std::string& id) const {
  return !id.empty() && (!widgetDraft_ || (id != widgetDraft_->canvasId && id != widgetDraft_->wrapperId));
}

bool StudioApp::deleteWidgets(const std::vector<std::string>& ids) {
  StudioProject next = project_;
  bool changed = false;
  for (const auto& id : ids)
    if (isEditableWidget(id)) changed |= removeNodeById(next.nodes, id);
  if (!changed) return false;
  selectNode(next.nodes.empty() ? "" : next.nodes.front().id);
  canvasController_.cancel();
  commitChange(next);
  return true;
}

bool StudioApp::duplicateWidget(StudioProject next, const std::string& id) {
  const auto duplicate = duplicateNodeById(next.nodes, id);
  if (!duplicate) return false;
  selectNode(*duplicate);
  commitChange(next);
  return true;
}

void StudioApp::renderWidgetContextMenu(const std::vector<PreviewItem>& items) {
  constexpr char popup[] = "##WidgetContext";
  if (ImGui::IsMouseReleased(ImGuiMouseButton_Right) && !ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
      !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
    const auto* target = NativeCanvas::hitTest(items, ImGui::GetMousePos());
    if (target && !target->paletteType && !target->canvasBackground &&
        isEditableWidget(target->nodeId) && findNodeById(project_.nodes, target->nodeId)) {
      selectNode(target->nodeId);
      ImGui::OpenPopup(popup);
    }
  }
  if (ImGui::BeginPopup(popup)) {
    if (ImGui::MenuItem(label(StudioText::WidgetProperties).c_str())) {
      if (!layout_.inspector || layout_.canvasOnly) {
        layout_.inspector = true;
        layout_.canvasOnly = false;
        layoutDirty_ = true;
      }
      focusWidgetInspector_ = true;
    }
    if (ImGui::MenuItem(label(StudioText::Duplicate).c_str())) duplicateWidget(project_, selectedNodeId());
    if (ImGui::MenuItem(label(StudioText::Delete).c_str(), tr(StudioText::DeleteKey))) deleteWidgets({selectedNodeId()});
    ImGui::EndPopup();
  }
}

void StudioApp::addWidgetToSelection(WidgetType type, const char* preset) {
  insertWidgetIntoSelection(createPaletteNode(type, preset));
}

void StudioApp::insertWidgetIntoSelection(ImGuiNode node) {
  const auto id = node.id;
  DocumentEditResult inserted;
  if (node.type == WidgetType::Window) {
    node.x = node.y = 48.0f + static_cast<float>(project_.nodes.size() % 5) * 32.0f;
    inserted = insertDocumentNode(project_, std::move(node), {}, project_.nodes.size());
  } else if (project_.nodes.empty()) {
    auto window = createDefaultNode(WidgetType::Window);
    window.children.push_back(std::move(node));
    inserted = insertDocumentNode(project_, std::move(window), {}, 0);
  } else {
    const auto* target = findNodeById(project_.nodes, selectedNodeId());
    if (!target || !canAcceptChild(target->type, node.type)) target = &project_.nodes.front();
    inserted = insertDocumentNode(project_, std::move(node), target->id, target->children.size());
  }
  if (inserted) {
    selectNode(id);
    commitChange(*inserted.project);
  } else if (!inserted.error.empty()) {
    fileStatus_ = inserted.error;
  }
}

void StudioApp::commitInteractiveChange(const StudioProject& next) {
  commitChange(next, !interactiveEdit_);
  interactiveEdit_ = true;
}

void StudioApp::captureSnapshot(const std::string& label, SnapshotKind kind, bool skipSame) {
  if (!snapshots_.saveSnapshot(project_, label, kind, skipSame)) return;
  historyDirty_ = true;
  recoveryDirty_ = true;
  if (kind != SnapshotKind::Auto) persistSession();
}

void StudioApp::bindHistory(const std::filesystem::path& path, bool loadExisting) {
  historyFile_.emplace();
  SnapshotManager existing;
  const auto result = historyFile_->open(path, existing);
  if (!result) {
    fileStatus_ += "\nHistorial conservado sin sobrescribir: " + result.error;
    historyDirty_ = true;
    return;
  }
  if (loadExisting) snapshots_ = std::move(existing);
  else if (!existing.snapshots().empty()) {
    // Save As may replace a project after confirmation, but must not silently
    // replace/prune another project's existing history.
    historyFile_->protectExisting();
    fileStatus_ += "\nEl destino ya tiene historial y se conserva. El historial actual queda en recuperacion; guarde otra copia para trasladarlo.";
  }
  historyDirty_ = true;
}

void StudioApp::persistSession() {
  if (!persistenceEnabled_ || (!recoveryDirty_ && !historyDirty_)) return;
  lastPersistAttemptMs_ = nowUnixMs();
  auto report = [&](const std::string& message) {
    if (fileStatus_.find(message) == std::string::npos) fileStatus_ += "\n" + message;
  };
  if (historyDirty_) {
    if (!historyFile_) historyDirty_ = false; // Untitled histories live in recovery.
    else {
      const auto saved = historyFile_->save(snapshots_);
      if (saved) historyDirty_ = false;
      else report("No se pudo guardar el historial: " + saved.error);
    }
  }
  if (!hasUnsavedChanges()) {
    const auto cleared = recoverySession_.clear();
    if (cleared) recoveryDirty_ = false;
    else report(std::string(tr(StudioText::RecoveryClearError)) + cleared.error);
    return;
  }
  RecoveryDocument document;
  document.project = project_; document.snapshots = snapshots_;
  document.past = past_; document.future = future_;
  document.originalPath = projectPath_.empty() ? recoveryOriginPath_ : pathToUtf8(projectPath_);
  document.savedAtMs = nowUnixMs();
  const auto saved = recoverySession_.checkpoint(document);
  if (saved) recoveryDirty_ = false;
  else report(std::string(tr(StudioText::RecoverySaveError)) + saved.error);
}

void StudioApp::finishSession(bool discard) {
  persistSession();
  if (persistenceEnabled_ && (discard || !hasUnsavedChanges())) {
    const auto cleared = recoverySession_.clear();
    if (!cleared) fileStatus_ += "\n" + cleared.error;
  }
}

void StudioApp::resetRecoverySession() {
  if (!persistenceEnabled_) return;
  try {
    recoverySession_ = RecoverySession{};
    const auto result = recoverySession_.initialize(defaultStudioStateDirectory());
    if (!result) fileStatus_ += std::string("\n") + tr(StudioText::RecoveryUnavailable) + result.error;
  } catch (const std::exception& e) { fileStatus_ += "\n" + std::string(e.what()); }
}

void StudioApp::renderRecoveryDialog() {
  const SecondaryDialogStyle style(appearance_);
  const SecondaryDialogStyle dialogStyle(appearance_);
  if (openRecoveryPopup_) {
    ImGui::OpenPopup(label(StudioText::RecoveryTitle).c_str());
    openRecoveryPopup_ = false;
  }
  if (ImGui::IsPopupOpen(label(StudioText::RecoveryTitle).c_str())) sizeSecondaryModal(560.f);
  if (ImGui::BeginPopupModal(label(StudioText::RecoveryTitle).c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    const float width = ImGui::GetContentRegionAvail().x;
    secondaryHeading(tr(StudioText::RecoveryTitle),StudioGlyph::Restore,appearance_);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    ImGui::TextUnformatted(tr(StudioText::RecoveryIntro));
    ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextUnformatted(tr(StudioText::RecoveryCopyHint));
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
    ImGui::BeginChild("RecoveryList", {width,std::min(260.f,ImGui::GetMainViewport()->WorkSize.y*.42f)},
      ImGuiChildFlags_Borders);
    for (size_t i = 0; i < recoveryCandidates_.size(); ++i) {
      const auto& candidate = recoveryCandidates_[i];
      ImGui::PushID(static_cast<int>(i));
      ImGui::TextUnformatted(candidate.name.c_str());
      ImGui::TextWrapped("%s", candidate.originalPath.empty() ? tr(StudioText::UntitledProject) : candidate.originalPath.c_str());
      ImGui::TextDisabled("%s: %lld", tr(StudioText::CheckpointTime), static_cast<long long>(candidate.savedAtMs));
      if (dialogAction(label(StudioText::RecoverCopy,width-36.f).c_str(),StudioGlyph::Restore,appearance_,StudioDialogAction::Primary)) {
        RecoveryDocument recovered;
        const auto result = recoverySession_.recover(candidate, recovered);
        if (result) {
          designRenderer_.reset(); canvasController_.cancel();
          assistant_.resetConversation();
          resetCanvasView();
#ifdef STUDIO_ISEP_LOCAL
          resetIsepProject();
#endif
          project_ = std::move(recovered.project);
          welcomeOpen_ = false;
          codePreview_.reset();
          ideBundle_.reset();
          snapshots_ = std::move(recovered.snapshots);
          past_ = std::move(recovered.past); future_ = std::move(recovered.future);
          resetWorkspaceEditor();
          projectPath_.clear(); isfsRevision_.reset(); projectEditable_ = true;
          savedState_.clear(); historyFile_.reset();
          recoveryOriginPath_ = recovered.originalPath;
          historyDirty_ = false; recoveryDirty_ = true;
          selectNode(project_.nodes.empty() ? "" : project_.nodes.front().id);
          previewProject_.reset(); previewRenderer_.reset(); previewMode_ = false; ideOpen_ = false;
          interactiveEdit_ = false; canvasNeedsSync_ = true;
          pendingAutoSave_ = true; lastEditMs_ = nowUnixMs();
          fileStatus_ = tr(StudioText::RecoverySuccess);
          if (!result.error.empty()) fileStatus_ += "\n" + result.error;
          persistSession();
          recoveryCandidates_.erase(recoveryCandidates_.begin() + static_cast<std::ptrdiff_t>(i));
          // EndPopup must apply to the modal, not to the scrolling child.
          ImGui::PopID(); ImGui::EndChild();
          ImGui::CloseCurrentPopup(); ImGui::EndPopup();
          return;
        }
        fileStatus_ = std::string(tr(StudioText::RecoveryError)) + result.error;
      }
      const auto discardLabel = label(StudioText::DiscardRecovery, width - 36.0f);
      sameLineIfFits(discardLabel.c_str());
      if (ImGui::SmallButton(discardLabel.c_str())) discardRecoveryIndex_ = i;
      ImGui::Separator();
      ImGui::PopID();
    }
    ImGui::EndChild();
    if (discardRecoveryIndex_ && *discardRecoveryIndex_ < recoveryCandidates_.size()) {
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
      ImGui::TextUnformatted(tr(StudioText::DiscardQuestion));
      ImGui::PopTextWrapPos();
      if (ImGui::Button(label(StudioText::DiscardConfirm, width - 12.0f).c_str())) {
        const auto index = *discardRecoveryIndex_;
        const auto result = recoverySession_.discard(recoveryCandidates_[index]);
        if (result) recoveryCandidates_.erase(recoveryCandidates_.begin() + static_cast<std::ptrdiff_t>(index));
        else fileStatus_ = std::string(tr(StudioText::DiscardError)) + result.error;
        discardRecoveryIndex_.reset();
      }
      const auto keepLabel = label(StudioText::KeepCopy, width - 12.0f);
      sameLineIfFits(keepLabel.c_str());
      if (ImGui::Button(keepLabel.c_str())) discardRecoveryIndex_.reset();
    }
    if (recoveryCandidates_.empty() || ImGui::Button(label(StudioText::Later, width - 12.0f).c_str())) {
      discardRecoveryIndex_.reset();
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
}

bool StudioApp::hasUnsavedChanges() const {
  return workspaceDirty() || projectToJson(project_).dump() != savedState_ ||
    (projectPath_.empty() && snapshots_.snapshots().size() > 1);
}

bool StudioApp::requestClose() {
  if (widgetEditor_) {
    closeAfterWidgetDraft_ = true;
    widgetEditor_->widgetDraft_->confirmDiscard = true;
    return false;
  }
  if (quitRequested_ || !hasUnsavedChanges()) {
#ifdef STUDIO_ISEP_LOCAL
    if (isepBuildCancel_) isepBuildCancel_->store(true);
    if (isepToolCancel_) isepToolCancel_->store(true);
    if (generatorCancel_) generatorCancel_->store(true);
#endif
    finishSession();
    return true;
  }
  requestAction(PendingAction::Exit);
  return false;
}

void StudioApp::requestAction(PendingAction action) {
  if (fileDialog_ != FileDialog::None || pendingAction_ != PendingAction::None || newProject_) return;
  pendingAction_ = action;
  if (hasUnsavedChanges()) openUnsavedPopup_ = true;
  else continuePendingAction();
}

bool StudioApp::requestOpenDocument(const std::filesystem::path& path) {
  if (path.empty() || fileDialog_ != FileDialog::None || pendingAction_ != PendingAction::None ||
      newProject_ || widgetEditor_) return false;
  pendingDocument_ = path;
  requestAction(PendingAction::Open);
  return true;
}

void StudioApp::continuePendingAction() {
  const auto action = pendingAction_;
  pendingAction_ = PendingAction::None;
  if (action == PendingAction::Open) {
    if (pendingDocument_.empty()) requestProjectPicker(FileDialog::Open);
    else {
      const auto path = std::exchange(pendingDocument_, {});
      if (!openProject(path)) fileStatus_ = fileError_;
    }
  } else if (action == PendingAction::New) {
    newProject_.emplace();
    const auto initial = projectPath_.empty() ? projectFileHome() : projectPath_.parent_path();
    newProject_->location = pathToUtf8(initial);
#ifdef STUDIO_ISEP_LOCAL
    if (const auto preset = std::exchange(pendingIsepTemplate_, {}); preset.is_object()) {
      if (pendingIsepTemplateDocument_) {
        newProject_->isepTemplate = preset;
        newProject_->templateDocument = std::exchange(pendingIsepTemplateDocument_, {});
      } else {
        newProject_->width = preset.at("width");
        newProject_->height = preset.at("height");
        newProject_->addWindow = preset.at("addWindow");
        newProject_->device = 3;
      }
    }
#endif
    openNewProject_ = true;
  } else if (action == PendingAction::Exit) {
#ifdef STUDIO_ISEP_LOCAL
    if (isepBuildCancel_) isepBuildCancel_->store(true);
    if (isepToolCancel_) isepToolCancel_->store(true);
    if (generatorCancel_) generatorCancel_->store(true);
#endif
    finishSession(true);
    quitRequested_ = true;
  }
}

void StudioApp::rememberProject(const std::filesystem::path& path) {
  if (!persistenceEnabled_) return;
  try {
    std::error_code error;
    auto normalized = std::filesystem::weakly_canonical(path, error);
    if (error || !normalized.is_absolute()) normalized = std::filesystem::absolute(path);
    const auto position = std::find(recentProjects_.begin(), recentProjects_.end(), normalized);
    if (position == recentProjects_.begin() && position != recentProjects_.end()) return;
    if (position != recentProjects_.end()) recentProjects_.erase(position);
    recentProjects_.insert(recentProjects_.begin(), std::move(normalized));
    if (recentProjects_.size() > kRecentProjectLimit) recentProjects_.pop_back();
    auto list = Json::array();
    for (const auto& recent : recentProjects_) list.push_back(pathToUtf8(recent));
    const auto saved = writeTextFileAtomically(list.dump(), defaultStudioStateDirectory() / "recent_projects.json", kRecentFileLimit);
    if (!saved) fileStatus_ += std::string("\n") + tr(StudioText::SaveRecentsError) + saved.error;
  } catch (const std::exception&) {
    fileStatus_ += std::string("\n") + tr(StudioText::UpdateRecentsError);
  }
}

bool StudioApp::openProject(const std::filesystem::path& path, bool loadHistory) {
  auto opened = openStudioProjectFile(path);
  auto& result = opened.result;
  if (!result) {
    fileError_ = std::string(tr(StudioText::OpenError)) + result.error;
    return false;
  }
  if (!projectEditable_ && fileStatus_ == tr(StudioText::IsfsReadOnly)) fileStatus_.clear();
  finishSession(true);
  resetRecoverySession();
  designRenderer_.reset(); canvasController_.cancel();
  assistant_.resetConversation();
  resetCanvasView();
#ifdef STUDIO_ISEP_LOCAL
  resetIsepProject();
#endif
  project_ = std::move(*result.project);
  welcomeOpen_ = false;
  codePreview_.reset();
  ideBundle_.reset();
  resetWorkspaceEditor();
  projectPath_ = path;
  isfsRevision_ = std::move(opened.revision);
  projectEditable_ = opened.editable;
  savedState_ = projectToJson(project_).dump();
  past_.clear(); future_.clear();
  snapshots_ = SnapshotManager{};
  historyDirty_ = false; recoveryDirty_ = false; recoveryOriginPath_.clear();
  if (projectEditable_) {
    bindHistory(path, loadHistory);
    captureSnapshot(tr(StudioText::ProjectOpened), SnapshotKind::Milestone, true);
  } else {
    historyFile_.reset();
    fileStatus_ = tr(StudioText::IsfsReadOnly);
  }
  selectNode(project_.nodes.empty() ? "" : project_.nodes.front().id);
  previewProject_.reset(); previewRenderer_.reset(); previewMode_ = false; ideOpen_ = false;
  pendingAutoSave_ = false; interactiveEdit_ = false; canvasNeedsSync_ = true;
  fileError_.clear();
  for (const auto& warning : result.warnings) fileStatus_ += "\n" + warning;
  rememberProject(path);
  return true;
}

std::string StudioApp::label(StudioText key, float maxWidth) const {
  auto translated = locale_.label(key);
  const auto* start = tr(key);
  if (maxWidth > 0 && ImGui::CalcTextSize(start).x > maxWidth) {
    const char* end = start;
    const float space = std::max(1.0f, maxWidth - ImGui::CalcTextSize("...").x);
    ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), space, 0.0f, start, nullptr, &end);
    translated.replace(0, std::strlen(start), std::string(start, end) + "...");
  }
  return translated;
}

void StudioApp::renderWelcome() {
  const auto* viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport->WorkPos);
  ImGui::SetNextWindowSize(viewport->WorkSize);
  const auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
  const auto colors = shellColors(appearance_);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, workspaceColor());
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
  if (ImGui::Begin("##StudioWelcome", nullptr, flags | ImGuiWindowFlags_NoScrollbar)) {
    const auto origin = ImGui::GetWindowPos();
    const auto size = ImGui::GetWindowSize();
    const bool wide = size.x >= 920;
    const float footer = wide ? StudioDesign::statusHeight : 32.f;
    const float left = wide ? std::max(32.f,size.x*.048f) : 16.f;
    const float right = wide ? std::max(24.f,size.x*.03f) : 16.f;
    const float width = std::max(1.f,size.x-left-right);
    auto* draw = ImGui::GetWindowDrawList();
    const auto at = [&](float x, float y) { return ImVec2(origin.x+x,origin.y+y); };
    const auto& palette = appearance_.activePalette();
    const bool studio = std::string_view(palette.id) == "studio";
    if (wide)
      paintWelcomeAurora(*draw,origin,{size.x,size.y-footer},workspaceColor(),colors,studio,palette.light);
    paintWelcomeRule(*draw,origin,size.x,StudioDesign::welcomeHeaderHeight-1,colors,studio,!wide);
    // Scroll the welcome content together above the fixed status bar.
    ImGui::SetCursorPos({left,0});
    ImGui::PushStyleColor(ImGuiCol_ChildBg,{0,0,0,0});
    if (ImGui::BeginChild("##WelcomeContent", ImVec2(width,std::max(1.f,size.y-footer)))) {
      renderWelcomeToolbar(width);
      ImGui::Dummy({0,wide ? 26.f : 12.f});
      const float available = std::max(1.f,ImGui::GetContentRegionAvail().x-2);
      const float gap = StudioDesign::welcomeGap;
      const bool compact = available < 844;
      const float projectWidth = compact ? available : std::floor((available-gap)*.567f);
      renderWelcomeProjects(projectWidth);
      if (compact) ImGui::Spacing();
      else ImGui::SameLine(0,gap);
      renderWelcomeFeature(compact ? available : available-projectWidth-gap,compact);
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    const float y = size.y-footer;
    draw->AddRectFilled(at(0,y),at(size.x,size.y),ImGui::GetColorU32(colors.footer));
    draw->AddLine(at(0,y),at(size.x,y),ImGui::GetColorU32(colors.rule));
    const auto light = at(38,y+footer*.5f);
    draw->AddCircleFilled(light,9,IM_COL32(32,154,86,255));
    studioGlyph(StudioGlyph::Check,{light.x-8,light.y-8},16,IM_COL32_WHITE,draw);
    auto* font = StudioDesign::shellFont(StudioDesign::statusFont);
    const float textSize = 17.f;
    const char* ready = tr(StudioText::StudioReady);
    draw->AddText(font,textSize,at(58,y+(footer-textSize)*.5f),ImGui::GetColorU32(colors.text),ready);
    const auto versions = std::string("Dear ImGui ") + ImGui::GetVersion() + "   |   ImGui Studio " STUDIO_APP_VERSION;
    const float versionPixels = wide ? textSize : 15.f;
    const float measured = font->CalcTextSizeA(versionPixels,FLT_MAX,0,versions.c_str()).x;
    const float versionX = size.x-24-measured;
    if (versionX > 74+font->CalcTextSizeA(textSize,FLT_MAX,0,ready).x)
      draw->AddText(font,versionPixels,at(versionX,y+(footer-versionPixels)*.5f),
        ImGui::GetColorU32(colors.secondary),versions.c_str());
  }
  ImGui::End();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}

void StudioApp::renderWelcomeToolbar(float width) {
  width = std::max(1.f,std::min(width,ImGui::GetContentRegionAvail().x-2));
  const auto colors = shellColors(appearance_);
  const float top = ImGui::GetCursorPosY();
  const float header = StudioDesign::welcomeHeaderHeight;
  const bool compact = width < 730.f;
  auto* draw = ImGui::GetWindowDrawList();
  const auto faded = ImGui::GetColorU32(colors.rule);

  ImGui::SetCursorPosY(top + (compact ? 5.f : 18.f));
  ImGui::BeginGroup();
  if (images_) {
    const auto icon = images_->internalLogoTexture();
    if (icon.id) {
      ImGui::Image(icon.id, StudioDesign::fitLogo(icon.width, icon.height, compact ? 48.f : 52.f));
      ImGui::SameLine(0,compact ? 14.f : 22.f);
    }
  }
  pushWelcomeFont(WelcomeFace::Semibold,StudioDesign::brandPixels*(compact ? 1.05f : 1.40f));
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("ImGui Studio");
  popWelcomeFont();
  if (!compact) {
    ImGui::SameLine(0,12);
    const auto pos = ImGui::GetCursorScreenPos();
    const char* version = "v" STUDIO_APP_VERSION;
    constexpr float versionSize = 18.f;
    auto* versionFont = welcomeFont(WelcomeFace::Regular,versionSize);
    const float badge = versionFont->CalcTextSizeA(versionSize,FLT_MAX,0,version).x+28;
    draw->AddRectFilled({pos.x,pos.y+5},{pos.x+badge,pos.y+41},ImGui::GetColorU32(colors.field),18);
    draw->AddRect({pos.x,pos.y+5},{pos.x+badge,pos.y+41},faded,18);
    draw->AddText(versionFont,versionSize,{pos.x+14,pos.y+14},ImGui::GetColorU32(colors.text),version);
    ImGui::Dummy({badge,42});
  }
  ImGui::EndGroup();

  pushWelcomeFont(WelcomeFace::Semibold,StudioDesign::menuPixels*(compact ? 1.06f : 1.16f));
  const ImVec2 bellSize{compact ? 39.f : 56.f,compact ? 32.f : 48.f};
  const float gap = compact ? 8.f : 14.f;
  const float textInset = compact ? 32.f : 47.f;
  const float padding = textInset+17.f;
  // On the second row the actions can use the width freed by the wordmark.
  const float markWidth = compact ? 0.f : 342.f;
  const float actionLabelWidth = std::max(1.f,(width-markWidth-bellSize.x-2*(gap+padding))*.5f);
  const auto settings = label(StudioText::WelcomeSettings, actionLabelWidth);
  const auto updates = label(StudioText::StudioUpdatesTitle, actionLabelWidth);
  const float settingsWidth = ImGui::CalcTextSize(settings.c_str(),nullptr,true).x+padding;
  const float updatesWidth = ImGui::CalcTextSize(updates.c_str(),nullptr,true).x+padding;
  const float actionsWidth = bellSize.x+settingsWidth+updatesWidth+2*gap;
  if (!compact) ImGui::SameLine(std::max(0.f,width-actionsWidth));
  ImGui::PushStyleColor(ImGuiCol_Button,colors.field);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered,shellMix(colors.field,colors.selected,.24f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive,shellMix(colors.field,colors.selected,.38f));
  ImGui::PushStyleColor(ImGuiCol_Border,shellMix(colors.rule,colors.secondary,.14f));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,1);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,StudioDesign::welcomeCardRadius);
  const bool showNews = ImGui::Button("##WelcomeAnnouncements",bellSize);
  const auto bell = ImGui::GetItemRectMin();
  const float bellIcon = compact ? 23.f : 30.f;
  studioGlyph(StudioGlyph::Bell,{bell.x+(bellSize.x-bellIcon)*.5f,bell.y+(bellSize.y-bellIcon)*.5f},
    bellIcon,ImGui::GetColorU32(colors.text));
  ImGui::SetItemTooltip("%s",tr(StudioText::StudioNotifications));
  if (showNews) { showNotifications_=true; pendingSecondaryFocus_=StudioText::StudioNotifications; }
  if (hasUnreadNotifications())
    draw->AddCircleFilled({bell.x+bellSize.x-11,bell.y+9},4,ImGui::GetColorU32(colors.selected));
  ImGui::SameLine(0,gap);
  const auto toolbarAction = [&](const std::string& caption, StudioGlyph icon, float w) {
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign,{0,.5f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{textInset,4.f});
    const bool clicked = ImGui::Button(caption.c_str(),{w,bellSize.y});
    ImGui::PopStyleVar(2);
    const auto pos = ImGui::GetItemRectMin();
    const float size = compact ? 21.f : 28.f;
    studioGlyph(icon,{pos.x+(compact ? 6.f : 12.f),pos.y+(bellSize.y-size)*.5f},size,ImGui::GetColorU32(colors.text));
    return clicked;
  };
  if (toolbarAction(settings,StudioGlyph::Settings,settingsWidth)) openNativeSettings();
  ImGui::SameLine(0,gap);
  if (toolbarAction(updates,StudioGlyph::Download,updatesWidth)) openUpdates();
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(4);
  popWelcomeFont();

  ImGui::SetCursorPosY(top+header);
  ImGui::Dummy({0,0});
}

void StudioApp::renderWelcomeProjects(float width) {
  const auto colors = shellColors(appearance_);
  const auto surfaces = welcomeSurfaces(colors);
  auto tiles = colors;
  tiles.field = surfaces.tile;
  tiles.rule = surfaces.edge;
  constexpr auto flags = ImGuiChildFlags_AutoResizeY;
  std::optional<std::filesystem::path> chosen;
  if (ImGui::BeginChild("##WelcomeProjects", {width,0}, flags)) {
    const float available = std::max(1.f,ImGui::GetContentRegionAvail().x-2);
    const bool stack = available < 570.f;
    const float gap = 16.f;
    const float actionWidth = stack ? available : std::floor((available-gap)*.5f);
    const auto* title = tr(StudioText::StudioWelcomeHeadline);
    const std::string_view headline(title);
    constexpr std::string_view studioName = "ImGui Studio";
    ImGui::SetCursorPosX(12);
    const float titlePixels = stack ? StudioDesign::welcomeTitleCompactPixels : StudioDesign::welcomeTitlePixels;
    pushWelcomeFont(WelcomeFace::Display,titlePixels);
    if (headline.ends_with(studioName) && ImGui::CalcTextSize(title).x < available-24) {
      ImGui::TextUnformatted(title,title+headline.size()-studioName.size());
      ImGui::SameLine(0,0);
      auto* draw = ImGui::GetWindowDrawList();
      const auto start = ImGui::GetCursorScreenPos();
      const int first = draw->VtxBuffer.Size;
      const auto& palette = appearance_.activePalette();
      const bool studio = std::string_view(palette.id) == "studio";
      const auto blue = studio ? editorColor(0x52a5ee) : shellMix(colors.selected,colors.text,.32f);
      const auto violet = studio ? editorColor(0xa874dc) : blue;
      ImGui::TextColored(blue,"%s",studioName.data());
      const auto end = ImGui::GetItemRectMax();
      ImGui::ShadeVertsLinearColorGradientKeepAlpha(draw,first,draw->VtxBuffer.Size,start,{end.x,start.y},
        ImGui::GetColorU32(blue),ImGui::GetColorU32(violet));
    } else {
      ImGui::TextWrapped("%s",title);
    }
    popWelcomeFont();
    ImGui::SetCursorPosX(12);
    pushWelcomeFont(WelcomeFace::Regular,StudioDesign::commandPixels*(stack ? 1.f : 1.39f));
    if (!stack) ImGui::SetCursorPosY(ImGui::GetCursorPosY()+2);
    ImGui::PushStyleColor(ImGuiCol_Text,colors.text);
    ImGui::TextWrapped("%s",tr(StudioText::StudioWelcomePitch));
    ImGui::PopStyleColor();
    popWelcomeFont();
    ImGui::Dummy({0,stack ? 13.f : 24.f});
    const ImVec2 actionSize{actionWidth,stack ? 100.f : 122.f};
    if (welcomeCard(colors,"###WelcomeNew",tr(StudioText::WelcomeNew),StudioGlyph::New,
        actionSize,tr(StudioText::WelcomeNewHint),true)) requestAction(PendingAction::New);
    if (!stack) ImGui::SameLine(0,gap);
    if (welcomeCard(colors,"###WelcomeOpen",tr(StudioText::WelcomeOpen),StudioGlyph::Open,
        actionSize,tr(StudioText::WelcomeOpenHint))) requestAction(PendingAction::Open);

    ImGui::Dummy({0,16});
    struct Template {
      StudioText label;
      StudioGlyph icon;
      int device;
      int width;
      int height;
    };
    constexpr Template templates[] = {
      {StudioText::WelcomeTemplateDesktop,StudioGlyph::Screen,0,1280,720},
      {StudioText::WelcomeTemplateMobile,StudioGlyph::Phone,1,390,844},
      {StudioText::WelcomeTemplatePlugin,StudioGlyph::Store,-1,0,0},
      {StudioText::TargetVehicle,StudioGlyph::Vehicle,2,1920,720},
      {StudioText::TargetCustom,StudioGlyph::CustomTemplate,3,1280,720},
    };
    const int columns = available >= 690.f ? 5 : available >= 550.f ? 3 : 2;
    const int rows = (IM_ARRAYSIZE(templates)+columns-1)/columns;
    const float inset = 14.f;
    const float templateGap = 13.f;
    const float tile = std::floor((available-2*inset-(columns-1)*templateGap)/columns);
    const auto* style = &ImGui::GetStyle();
    const float tileHeight = 96.f;
    const float templateHeight = 58.f + rows*tileHeight + (rows-1)*style->ItemSpacing.y + 14.f;
    const auto section = ImGui::GetCursorScreenPos();
    auto* draw = ImGui::GetWindowDrawList();
    const ImVec2 templateEnd{section.x+available,section.y+templateHeight};
    paintWelcomeSurface(*draw,section,templateEnd,surfaces.templates,shellMix(surfaces.templates,colors.rail,.32f),
      surfaces.edge);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY()+12);
    ImGui::SetCursorPosX(inset);
    welcomeSectionTitle(colors,StudioGlyph::Layers,tr(StudioText::StudioTemplates));
    ImGui::Dummy({0,8});
    for (int index = 0; index < IM_ARRAYSIZE(templates); ++index) {
      if (index % columns) ImGui::SameLine(0,templateGap);
      else ImGui::SetCursorPosX(inset);
      const auto& item = templates[index];
      const auto id = label(item.label);
      const bool availableTemplate = item.device >= 0;
      ImGui::BeginDisabled(!availableTemplate);
      const bool clicked = welcomeCard(tiles,id.c_str()+id.find("###"),tr(item.label),item.icon,
        {tile,tileHeight},nullptr,item.device == 0);
      ImGui::EndDisabled();
      if (!availableTemplate && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s",tr(StudioText::WelcomeTemplateUnavailable));
      if (clicked && availableTemplate) {
        requestAction(PendingAction::New);
        if (newProject_) {
          newProject_->device = item.device;
          newProject_->width = item.width;
          newProject_->height = item.height;
        }
      }
    }
    ImGui::SetCursorScreenPos({section.x,std::max(templateEnd.y,ImGui::GetCursorScreenPos().y)});
    ImGui::Dummy({0,0});

    ImGui::Dummy({0,9});
    const size_t shown = std::min(recentProjects_.size(),welcomeAllRecent_ ? recentProjects_.size() : size_t{3});
    const auto recentStart = ImGui::GetCursorScreenPos();
    const float recentHeight = 58.f + (shown ? (62.f+style->ItemSpacing.y)*shown : 40.f);
    const ImVec2 recentEnd{recentStart.x+available,recentStart.y+recentHeight};
    paintWelcomeSurface(*draw,recentStart,recentEnd,surfaces.recents,
      shellMix(surfaces.recents,surfaces.templates,.28f),surfaces.edge);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY()+12);
    ImGui::SetCursorPosX(inset);
    welcomeSectionTitle(colors,StudioGlyph::Clock,tr(StudioText::Recents));
    if (recentProjects_.size() > 3) {
      const auto more = label(welcomeAllRecent_ ? StudioText::WelcomeFewerRecent : StudioText::WelcomeAllRecent);
      const float action = ImGui::CalcTextSize(more.c_str(),nullptr,true).x+2*style->FramePadding.x;
      const float right = available-inset-action;
      if (right > ImGui::GetCursorPosX()+12) ImGui::SameLine(right);
      else ImGui::SameLine(0,12);
      if (ImGui::SmallButton(more.c_str())) welcomeAllRecent_ = !welcomeAllRecent_;
    }
    ImGui::Dummy({0,3});
    for (size_t index = 0; index < shown; ++index) {
      const auto& recent = recentProjects_[index];
      const auto filename = pathToUtf8(recent.filename());
      const auto path = pathToUtf8(recent);
      ImGui::SetCursorPosX(inset);
      ImGui::PushID(static_cast<int>(index));
      if (welcomeCard(tiles,"###recent",filename.c_str(),StudioGlyph::Open,
          {available-2*inset,62},path.c_str())) chosen = recent;
      ImGui::PopID();
      if (chosen) break;
    }
    if (!shown) {
      ImGui::SetCursorPosX(inset);
      ImGui::TextWrapped("%s",tr(StudioText::RecentsEmpty));
    }
    ImGui::SetCursorScreenPos({recentStart.x,std::max(recentEnd.y,ImGui::GetCursorScreenPos().y)});
    ImGui::Dummy({0,0});
    if (fileDialog_ == FileDialog::None && !fileError_.empty()) ImGui::TextWrapped("%s",fileError_.c_str());
  }
  ImGui::EndChild();
  if (chosen) openProject(*chosen);
}

void StudioApp::renderWelcomeFeature(float width, bool compact) {
  const auto colors = shellColors(appearance_);
  ImGui::BeginGroup();
  const auto artwork = [&] {
    if (!images_) return;
    const auto image = images_->welcomeTexture();
    if (!image.id) return;
    const auto pos = ImGui::GetCursorScreenPos();
    const float height = compact ? std::min(184.f,width*.44f) : width*.594f;
    const float aspect = static_cast<float>(image.width)/image.height;
    const float cropY = std::min(1.f,(height/width)*aspect);
    const float cropX = std::min(1.f,(width/height)/aspect);
    auto* draw = ImGui::GetWindowDrawList();
    const ImVec2 end{pos.x+width,pos.y+height};
    draw->AddImageRounded(image.id,pos,end,{(1-cropX)*.5f,(1-cropY)*.5f},{(1+cropX)*.5f,(1+cropY)*.5f},
      IM_COL32_WHITE,StudioDesign::welcomeCardRadius);
    draw->AddRect(pos,end,ImGui::GetColorU32(colors.rule),StudioDesign::welcomeCardRadius);
    ImGui::Dummy({width,height});
  };
  if (!compact) artwork();
  const float inset = compact ? 0.f : 18.f;
  const float cardWidth = width-inset;
  if (inset) ImGui::Indent(inset);
  ImGui::Dummy({0,10});
  constexpr auto flags = ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY;
  const auto surfaces = welcomeSurfaces(colors);
  ImGui::PushStyleColor(ImGuiCol_ChildBg,{0,0,0,0});
  ImGui::PushStyleColor(ImGuiCol_Border,surfaces.edge);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,StudioDesign::welcomeCardRadius);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{20,14});
  if (ImGui::BeginChild("##WelcomeNews",{cardWidth,0},flags)) {
    const auto* window = ImGui::GetCurrentWindow();
    auto* draw = window->DrawList;
    const auto pos = window->Pos;
    const ImVec2 end{pos.x+window->Size.x,pos.y+window->Size.y};
    draw->PushClipRect(window->OuterRectClipped.Min,window->OuterRectClipped.Max);
    paintWelcomeSurface(*draw,pos,end,shellMix(surfaces.recents,surfaces.tile,.55f),surfaces.templates,surfaces.edge);
    draw->PopClipRect();

    const bool network = updateHttpAvailable();
    if (network && updates_.preferences().checkOnStartup && !updates_.checkedDearImGui())
      updates_.checkDearImGui();
    const auto& latest = updates_.dearImGuiTag();
    const bool checking = updates_.checkingDearImGui();
    const bool missing = !network || updates_.checkedDearImGui();
    std::string badge = latest ? "Dear ImGui " + latest->substr(1)
      : tr(checking ? StudioText::UpdateChecking
        : missing ? StudioText::WelcomeDearImGuiUnavailable : StudioText::WelcomeCheckDearImGui);

    welcomeSectionTitle(colors,StudioGlyph::News,tr(StudioText::WelcomeNewsTitle),32.f,1.36f);
    ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
    const float right = ImGui::GetWindowContentRegionMax().x;
    const float width = ImGui::CalcTextSize(badge.c_str()).x+22.f;
    const float x = std::max(ImGui::GetStyle().WindowPadding.x,right-width);
    if (x > ImGui::GetItemRectMax().x-ImGui::GetWindowPos().x+12.f)
      ImGui::SameLine(x);
    else
      ImGui::SetCursorPosX(x);
    const bool light = appearance_.activePalette().light;
    const auto badgeFill = latest ? shellMix(surfaces.recents,editorColor(0x187247),light ? .30f : .63f) : surfaces.tile;
    ImGui::PushStyleColor(ImGuiCol_Button,badgeFill);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,shellMix(badgeFill,colors.text,.15f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,shellMix(badgeFill,colors.text,.23f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,14.f);
    ImGui::BeginDisabled(checking);
    badge += "###WelcomeDearImGui";
    const bool clicked = ImGui::Button(badge.c_str(),{std::min(width,right-ImGui::GetStyle().WindowPadding.x),29.f});
    ImGui::EndDisabled();
    if (clicked) {
      if (network) updates_.checkDearImGui();
      else if (const auto open = ImGui::GetPlatformIO().Platform_OpenInShellFn)
        open(ImGui::GetCurrentContext(),dearImGuiReleasesPage);
    }
    ImGui::SetItemTooltip("%s",tr(network ? StudioText::WelcomeLatestDearImGui : StudioText::WelcomeDearImGuiOffline));
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    ImGui::PopFont();

    ImGui::Spacing();
    pushWelcomeFont(WelcomeFace::Regular,StudioDesign::commandPixels*(compact ? 1.10f : 1.25f));
    ImGui::PushStyleColor(ImGuiCol_Text,shellMix(colors.text,colors.secondary,.12f));
    const auto announcements=news_.active();
    const auto& releases=updates_.recentReleases();
    const size_t count=announcements.size()+releases.size();
    const auto now=std::chrono::steady_clock::now();
    constexpr auto dwell=std::chrono::seconds(12);
    if (count==0) ImGui::TextWrapped("%s",tr(StudioText::WelcomeNewsEmpty));
    else {
      newsIndex_%=count;
      const bool reading=ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) ||
        ImGui::IsAnyItemActive() || (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) &&
                                    ImGui::GetIO().NavVisible);
      if (reading || newsAdvanceAt_==std::chrono::steady_clock::time_point{}) newsAdvanceAt_=now+dwell;
      if (count>1 && !reading && now>=newsAdvanceAt_) {
        newsIndex_=(newsIndex_+1)%count;
        newsAdvanceAt_=now+dwell;
      }
      newsCarouselVisible_=count>1 && !reading;
      const auto* item=newsIndex_<announcements.size() ? announcements[newsIndex_] : nullptr;
      const auto* release=item ? nullptr : &releases[newsIndex_-announcements.size()];
      const auto* translated=item ? &item->text(locale_.id(locale_.selected())) : nullptr;
      ImGui::TextWrapped("%s",translated ? translated->title.c_str() : release->version.c_str());
      ImGui::PushID(item ? item->id.c_str() : release->version.c_str());
      if (ImGui::BeginChild("##NewsArticle",{0,82})) {
        ImGui::TextWrapped("%s",translated ? translated->content.c_str() : release->notes.c_str());
      }
      ImGui::EndChild();
      ImGui::PopID();
      if (count>1) {
        if (ImGui::SmallButton("<##NewsPrevious")) {
          newsIndex_=(newsIndex_+count-1)%count; newsAdvanceAt_=now+dwell;
        }
        ImGui::SetItemTooltip("%s",tr(StudioText::WelcomeNewsPrevious));
        ImGui::SameLine();
        ImGui::Text("%zu / %zu",newsIndex_+1,count);
        ImGui::SameLine();
        if (ImGui::SmallButton(">##NewsNext")) {
          newsIndex_=(newsIndex_+1)%count; newsAdvanceAt_=now+dwell;
        }
        ImGui::SetItemTooltip("%s",tr(StudioText::WelcomeNewsNext));
      }
      const auto& link=translated ? translated->link : release->page;
      if (!link.empty())
        ImGui::TextLinkOpenURL(label(translated ? StudioText::WelcomeNewsDetails : StudioText::UpdateReleaseNotes).c_str(),
                               link.c_str());
    }
    ImGui::PopStyleColor();
    popWelcomeFont();
    ImGui::Spacing();
    pushWelcomeFont(WelcomeFace::Semibold,StudioDesign::menuPixels*1.13f);
    ImGui::TextLinkOpenURL(label(StudioText::WelcomeGitHub).c_str(),"https://github.com/OpenAPI-Lab/ImGui-Studio");
    const auto notes = label(StudioText::UpdateReleaseNotes);
    ImGui::PushStyleColor(ImGuiCol_Button,surfaces.tile);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{14,7});
    sameLineIfFits(notes.c_str());
    if (ImGui::Button(notes.c_str()))
      if (const auto open = ImGui::GetPlatformIO().Platform_OpenInShellFn)
        open(ImGui::GetCurrentContext(),studioReleasesPage);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    popWelcomeFont();
    ImGui::Dummy({0,std::max(0.f,150.f-ImGui::GetCursorPosY())});
  }
  ImGui::EndChild();
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(2);
  if (compact) artwork();
  ImGui::Dummy({0,20});
  const int columns = cardWidth >= 540 ? 4 : 2;
  const float gap = 14;
  const float actionWidth = std::floor((cardWidth-(columns-1)*gap-2)/columns);
  constexpr StudioText keys[]{StudioText::WidgetStore, StudioText::StudioDocumentation,
                              StudioText::WelcomeCommunity, StudioText::StudioAbout};
  constexpr StudioGlyph icons[]{StudioGlyph::Store, StudioGlyph::Book, StudioGlyph::People, StudioGlyph::DiagnosticInfo};
  const auto openLink = ImGui::GetPlatformIO().Platform_OpenInShellFn;
  for (int index = 0; index < 4; ++index) {
    if (index % columns) ImGui::SameLine(0,gap);
    const auto id = label(keys[index]);
    if (!welcomeCard(colors,id.c_str()+id.find("###"),tr(keys[index]),icons[index],{actionWidth,108}))
      continue;
    switch (keys[index]) {
      case StudioText::WidgetStore: showWidgetStore_ = true; break;
      case StudioText::StudioAbout: showAboutStudio_=true; pendingSecondaryFocus_=StudioText::StudioAbout; break;
      case StudioText::StudioDocumentation:
        if (openLink) openLink(ImGui::GetCurrentContext(),"https://github.com/OpenAPI-Lab/ImGui-Studio#documentation");
        break;
      case StudioText::WelcomeCommunity: showCommunity_=true; pendingSecondaryFocus_=StudioText::WelcomeCommunity; break;
      default: break;
    }
  }
  if (inset) ImGui::Unindent(inset);
  ImGui::EndGroup();
}

bool StudioApp::saveProject(bool saveAs) {
  if (!projectEditable_) { fileStatus_ = tr(StudioText::IsfsReadOnly); return false; }
  if (workspaceDirty() && !saveWorkspaceFile()) {
    fileError_ = workspaceError_;
    return false;
  }
  if (saveAs || projectPath_.empty() || (isfsRevision_ && !hasIsfsExtension(projectPath_))) {
    if (fileDialog_ == FileDialog::None) requestProjectPicker(FileDialog::SaveAs);
    return false;
  }
  return saveProjectTo(projectPath_, true);
}

bool StudioApp::saveProjectTo(const std::filesystem::path& path, bool allowReplace) {
  if (!projectEditable_) { fileError_ = tr(StudioText::IsfsReadOnly); return false; }
  std::error_code pathError;
  const bool same = !projectPath_.empty() && (path == projectPath_ ||
    std::filesystem::equivalent(path, projectPath_, pathError));
  const auto& destination = same ? projectPath_ : path;
  pathError.clear();
  const bool exists = std::filesystem::exists(destination, pathError);
  const bool native = isfsRevision_ || hasIsfsExtension(destination);
  // A Save As in another folder carries the design, but has no permission to
  // adopt the unrelated files in the new folder.
  std::optional<StudioProject> copy;
  if (native && !isfsRevision_ && workspaceMetadata(project_).value("adoptExisting", false)) {
    copy = project_;
    auto& workspace = copy->source["studioWorkspace"];
    auto files = workspace.value("files", Json::array());
    if (!files.is_array()) files = Json::array();
    for (const auto& [name, location] : workspaceFiles(projectPath_,workspace)) {
      (void)location;
      if (std::find(files.begin(),files.end(),name) == files.end()) files.push_back(name);
    }
    workspace["adoptExisting"] = false;
    workspace["files"] = std::move(files);
  } else if (!native && !same && !projectPath_.empty() && !workspaceMetadata(project_).empty()) {
    std::error_code folderError;
    if (!std::filesystem::equivalent(projectPath_.parent_path(), destination.parent_path(), folderError)) {
      copy = project_;
      auto& metadata = copy->source["studioWorkspace"];
      metadata["adoptExisting"] = false;
      metadata["files"] = Json::array();
    }
  }
  ProjectSaveResult result;
  std::unique_ptr<Isfs::Reader> savedRevision;
  const auto& snapshot = copy ? *copy : project_;
  if (pathError) result.error = pathError.message();
  else if (exists && !same && !allowReplace) result.error = tr(StudioText::FileExists);
  else if (native) {
    try {
      const auto intent = same && isfsRevision_ ? Isfs::SaveIntent::Update :
        (exists || overwriteRevision_) ? Isfs::SaveIntent::Replace : Isfs::SaveIntent::Create;
      const auto origin = projectPath_.empty() && !recoveryOriginPath_.empty() &&
        !workspaceMetadata(snapshot).empty() ? pathFromUtf8(recoveryOriginPath_) : projectPath_;
      savedRevision = saveStudioIsfsFile(snapshot, destination,
        {intent, isfsRevision_.get(), overwriteRevision_ ? &*overwriteRevision_ : nullptr}, origin);
      result.ok = true;
    } catch (const std::exception& error) { result.error = error.what(); }
  } else {
    result = saveProjectIfUnchanged(snapshot, destination,
      same ? std::optional<std::string>(savedState_) : std::nullopt, same || allowReplace);
  }
  if (!result) {
    fileStatus_ = std::string(tr(StudioText::SaveError)) + result.error;
    fileError_ = result.error;
    return false;
  }
  fileError_.clear();
  isfsRevision_ = std::move(savedRevision);
  if (!same) { resetWorkspaceEditor(); projectPath_ = destination; }
  if (copy) {
    project_ = std::move(*copy);
    const auto metadata = workspaceMetadata(project_);
    for (auto* stack : {&past_, &future_})
      for (auto& version : *stack) version.source["studioWorkspace"] = metadata;
    ideBundle_.reset();
  }
  savedState_ = projectToJson(project_).dump();
  fileStatus_ = std::string(tr(StudioText::SavedStatus)) + pathToUtf8(projectPath_);
  rememberProject(projectPath_);
  if (!same || !historyFile_) bindHistory(projectPath_, false);
  recoveryOriginPath_.clear();
  captureSnapshot(tr(StudioText::ProjectSaved), SnapshotKind::Manual, true);
  recoveryDirty_ = true;
  persistSession();
  return true;
}

void StudioApp::requestProjectPicker(FileDialog mode) {
  fileDialog_ = mode;
  overwritePath_.clear();
  overwriteRevision_.reset();
  fileError_.clear();
  auto previous = projectPath_;
  if (previous.empty() && mode == FileDialog::Open && !recentProjects_.empty()) previous = recentProjects_.front();
  if (previous.empty() && mode == FileDialog::SaveAs) previous = pathFromUtf8(recoveryOriginPath_);
  std::error_code error;
  auto folder = previous.empty() ? projectFileHome() : std::filesystem::absolute(previous,error).parent_path();
  if (error || folder.empty()) folder = projectFileHome();
  auto filename = previous.empty() ? std::filesystem::path("project.isfs") : previous.filename();
  if (mode == FileDialog::SaveAs) filename.replace_extension(".isfs");
  pickerPath_ = pathToUtf8(mode == FileDialog::Open ? folder : folder / filename);
  openProjectPicker_ = true;
}

void StudioApp::renderProjectFilePicker() {
  const bool opening = fileDialog_ == FileDialog::Open;
  if (!opening && fileDialog_ != FileDialog::SaveAs) return;
  const auto kind = opening ? StudioText::OpenJson : StudioText::SaveAs;
  const auto title = label(kind);
  const auto cancel = [&] {
    fileDialog_ = FileDialog::None;
    pendingAction_ = PendingAction::None;
    pendingDocument_.clear();
#ifdef STUDIO_ISEP_LOCAL
    pendingIsepTemplate_ = nullptr;
    pendingIsepTemplateDocument_.reset();
#endif
    fileError_.clear();
    overwriteRevision_.reset();
  };
  const auto complete = [&](std::filesystem::path path, bool replace) {
    if (path.empty() || path.filename().empty()) {
      fileError_ = tr(StudioText::WorkspacePathInvalid);
      return false;
    }
    if (!opening && path.extension().empty()) path += ".isfs";
    if (!opening && !hasIsfsExtension(path)) {
      path.replace_extension(".isfs");
      pickerPath_ = pathToUtf8(path);
    }
    if (!opening && !replace) {
      std::error_code error;
      const bool exists = std::filesystem::exists(path,error);
      if (error) { fileError_ = fileWriteError(error); return false; }
      if (exists && (projectPath_.empty() || !std::filesystem::equivalent(path,projectPath_,error))) {
        try {
          overwriteRevision_.emplace(path);
          overwritePath_ = std::move(path);
        } catch (const std::exception& exception) { fileError_ = exception.what(); }
        return false;
      }
    }
    const bool saved = opening ? openProject(path) : saveProjectTo(path,replace);
    overwriteRevision_.reset();
    if (!saved) return false;
    fileDialog_ = FileDialog::None;
    continuePendingAction();
    return true;
  };
  if (std::exchange(openProjectPicker_,false)) {
    const auto current = absolutePickerPath(pickerPath_);
    const auto result = pickStudioFile({opening ? FilePickMode::Open : FilePickMode::Save,tr(kind),
      opening ? current : current.parent_path(),opening ? std::string{} : pathToUtf8(current.filename()),
      opening ? std::vector<std::string>{".isfs",".json"} : std::vector<std::string>{".isfs"}});
    if (result.unavailable) fileError_ = tr(StudioText::PickerUnavailable);
    else if (result.path.empty()) { cancel(); return; }
    else {
      pickerPath_ = pathToUtf8(result.path);
      if (complete(result.path,false)) return;
    }
    ImGui::OpenPopup(title.c_str());
  }
  sizeSecondaryModal(610.f);
  bool open = true;
  if (!ImGui::BeginPopupModal(title.c_str(),&open,ImGuiWindowFlags_AlwaysAutoResize)) {
    if (!open) cancel();
    return;
  }
  const bool confirming = !overwritePath_.empty();
  secondaryHeading(tr(confirming ? StudioText::ConfirmOverwrite : kind),
    confirming ? StudioGlyph::DiagnosticAlert : opening ? StudioGlyph::Open : StudioGlyph::Save,appearance_);
  if (confirming) ImGui::TextWrapped("%s",pathToUtf8(overwritePath_).c_str());
  else {
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##PickerPath",tr(StudioText::Path),&pickerPath_);
  }
  if (!fileError_.empty()) ImGui::TextWrapped("%s",fileError_.c_str());
  const auto accept = label(confirming ? StudioText::ConfirmOverwrite : opening ? StudioText::Open : StudioText::Save);
  const auto dismiss = label(StudioText::Cancel);
  dialogActionRow(dialogActionWidth(accept.c_str())+dialogActionWidth(dismiss.c_str()));
  if (dialogAction(dismiss.c_str(),StudioGlyph::Close,appearance_) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
    cancel();
    ImGui::CloseCurrentPopup();
  } else {
    ImGui::SameLine();
    if (dialogAction(accept.c_str(),StudioGlyph::Check,appearance_,
        confirming ? StudioDialogAction::Destructive : StudioDialogAction::Primary)) {
      const auto destination = confirming ? std::exchange(overwritePath_,{}) : absolutePickerPath(pickerPath_);
      if (complete(destination,confirming)) ImGui::CloseCurrentPopup();
    }
  }
  ImGui::EndPopup();
}

bool StudioApp::createProjectFromSetup(bool adopt, bool replace) {
  auto& setup = *newProject_;
#ifdef STUDIO_ISEP_LOCAL
  const bool fromTemplate = bool(setup.templateDocument);
#else
  constexpr bool fromTemplate = false;
#endif
  const auto destination = selectedProjectDestination(setup.location,setup.name);
  if (destination.empty() || setup.width < 64 || setup.width > 8192 || setup.height < 64 || setup.height > 8192) {
    setup.error = tr(StudioText::ProjectSetupInvalid);
    return false;
  }
  std::error_code error;
  const auto target = std::filesystem::symlink_status(destination,error);
  if (error && error != std::errc::no_such_file_or_directory) {
    setup.error = fileWriteError(error);
    return false;
  }
  if (std::filesystem::exists(target) && !std::filesystem::is_regular_file(target)) {
    setup.error = tr(StudioText::ProjectNameConflict);
    return false;
  }
  if (fromTemplate && (adopt || replace || std::filesystem::exists(target))) {
    setup.error = tr(StudioText::ProjectNameConflict);
    return false;
  }
#ifdef STUDIO_ISEP_LOCAL
  std::optional<Isep::ContributionLease> templateLease;
  if (fromTemplate) {
    try {
      templateLease.emplace(acquireIsepTemplate(setup.isepTemplate));
    } catch (const std::exception &failure) {
      setup.error = failure.what();
      return false;
    }
  }
#endif
  if (!replace && std::filesystem::is_regular_file(target)) {
    try {
      setup.replaceRevision.emplace(destination);
      setup.replaceAdopt = adopt;
    } catch (const std::exception& error) { setup.error = error.what(); }
    return false;
  }
  error.clear();
  std::filesystem::create_directories(destination.parent_path(),error);
  if (error) { setup.error = fileWriteError(error); return false; }

  auto next = createDefaultProject(setup.name);
#ifdef STUDIO_ISEP_LOCAL
  if (fromTemplate) {
    next = *setup.templateDocument;
    next.name = setup.name;
  }
#endif
  if (!fromTemplate) {
    next.canvas.width = setup.width;
    next.canvas.height = setup.height;
    next.canvas.landscape = setup.width >= setup.height;
    next.canvas.orientation = next.canvas.landscape ? "landscape" : "portrait";
    next.canvas.freePlacement = true;
    next.source = Json{{"studioWorkspace", {
      {"adoptExisting", false}, {"files", Json::array()},
      {"device", std::array{"desktop", "phone", "vehicle", "custom"}[setup.device]}
    }}};
    if (adopt) {
      auto& files = next.source["studioWorkspace"]["files"];
      for (const auto& [name, location] : workspaceFiles(destination,Json{{"adoptExisting",true}})) {
        (void)location;
        files.push_back(name);
      }
    }
    if (setup.addWindow) {
      auto& window = next.nodes.front();
      window.label = setup.name;
      window.x = window.y = 0;
      window.width = static_cast<float>(setup.width);
      window.height = static_cast<float>(setup.height);
      window.props.noTitleBar = !setup.title;
      window.props.closable = setup.title && setup.close;
    } else next.nodes.clear();
  }

  try {
    (void)saveStudioIsfsFile(next,destination,
      {replace ? Isfs::SaveIntent::Replace : Isfs::SaveIntent::Create, nullptr,
       setup.replaceRevision ? &*setup.replaceRevision : nullptr});
  } catch (const Isfs::Error& failure) {
    if (!fromTemplate && !replace && failure.code() == Isfs::ErrorCode::Conflict &&
        std::filesystem::is_regular_file(std::filesystem::symlink_status(destination,error))) {
      try {
        setup.replaceRevision.emplace(destination);
        setup.replaceAdopt = adopt;
      } catch (const std::exception& snapshotError) { setup.error = snapshotError.what(); }
    } else setup.error = failure.what();
    return false;
  } catch (const std::exception& error) {
    setup.error = error.what();
    return false;
  }
  if (!openProject(destination,!replace)) {
    setup.error = fileError_;
    return false;
  }
  return true;
}

void StudioApp::renderNewProject() {
  if (!newProject_) return;
  const auto title = label(StudioText::ProjectSetup);
  if (std::exchange(openNewProject_,false)) ImGui::OpenPopup(title.c_str());
  const auto* viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport->GetCenter(),ImGuiCond_Appearing,{.5f,.5f});
  ImGui::SetNextWindowSize({std::min(690.f,viewport->WorkSize.x-24.f),
    std::min(655.f,viewport->WorkSize.y-24.f)},ImGuiCond_Appearing);
  bool open = true;
  if (!ImGui::BeginPopupModal(title.c_str(),&open)) {
    if (!open) newProject_.reset();
    return;
  }
  auto& setup = *newProject_;
#ifdef STUDIO_ISEP_LOCAL
  const bool fromTemplate = bool(setup.templateDocument);
#else
  constexpr bool fromTemplate = false;
#endif
  bool done = false;
  secondaryHeading(tr(StudioText::ProjectSetup),StudioGlyph::New,appearance_);
  ImGui::TextWrapped("%s",tr(StudioText::ProjectSetupIntro));
  const auto changed = [&] {
    setup.confirmExisting = false;
    setup.replaceAdopt.reset();
    setup.replaceRevision.reset();
    setup.error.clear();
  };
  const auto row = [&](StudioText key) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextWrapped("%s",tr(key));
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);
  };
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{8,5});
  const float footerSpace = ImGui::GetContentRegionAvail().x >= 580 ? 68.f : 130.f;
  if (beginSecondaryCardGroup("##NewProjectContent",-footerSpace,appearance_)) {
    secondarySectionTitle(tr(StudioText::ProjectSetupIdentity),StudioGlyph::FileText);
    if (ImGui::BeginTable("##ProjectDetailsTable",2)) {
      ImGui::TableSetupColumn("##Label",ImGuiTableColumnFlags_WidthStretch,.36f);
      ImGui::TableSetupColumn("##Value",ImGuiTableColumnFlags_WidthStretch,.64f);
      row(StudioText::ProjectSetupName);
      if (ImGui::InputText("##ProjectName",&setup.name)) changed();
      if (!fromTemplate) {
        row(StudioText::ProjectDevice);
        if (beginStudioSelector("##TargetDevice",tr(canvasDevices[setup.device].text))) {
          for (int i = 0; i < IM_ARRAYSIZE(canvasDevices); ++i) {
            const auto& device = canvasDevices[i];
            if (!ImGui::Selectable(label(device.text).c_str(),i == setup.device)) continue;
            setup.device = i;
            if (device.width) { setup.width = device.width; setup.height = device.height; }
          }
          ImGui::EndCombo();
        }
        row(StudioText::Width);
        if (ImGui::DragInt("##InitialWidth",&setup.width,1.f,64,8192,"%d px",ImGuiSliderFlags_AlwaysClamp)) setup.device = 3;
        row(StudioText::Height);
        if (ImGui::DragInt("##InitialHeight",&setup.height,1.f,64,8192,"%d px",ImGuiSliderFlags_AlwaysClamp)) setup.device = 3;
      }
      ImGui::EndTable();
    }
    ImGui::Separator();
    if (!fromTemplate) {
      secondarySectionTitle(tr(StudioText::ProjectInitialSettings),StudioGlyph::Panel);
      studioCheckbox(label(StudioText::ProjectInitialWindow).c_str(),&setup.addWindow);
      ImGui::Indent(22);
      ImGui::BeginDisabled(!setup.addWindow);
      studioCheckbox(label(StudioText::ShowTitle).c_str(),&setup.title);
      ImGui::BeginDisabled(!setup.title);
      studioCheckbox(label(StudioText::CloseButton).c_str(),&setup.close);
      ImGui::EndDisabled();
      ImGui::EndDisabled();
      ImGui::Unindent(22);
    }
    ImGui::Separator();
    secondarySectionTitle(tr(StudioText::ProjectFolder),StudioGlyph::Folder);
    const auto browse = label(StudioText::Browse);
    ImGui::SetNextItemWidth(std::max(40.f,ImGui::GetContentRegionAvail().x-dialogActionWidth(browse.c_str())));
    if (ImGui::InputText("##ProjectLocation",&setup.location)) changed();
    ImGui::SameLine();
    if (secondaryAction(browse.c_str(),StudioGlyph::Open,{0,ImGui::GetFrameHeight()})) {
      const auto result = pickStudioFile({FilePickMode::Directory,tr(StudioText::ChooseProjectFolder),
        absolutePickerPath(setup.location),{},{}});
      if (!result.path.empty()) { setup.location = pathToUtf8(result.path); changed(); }
      else if (result.unavailable) setup.error = tr(StudioText::PickerUnavailable);
    }
    const auto destination = selectedProjectDestination(setup.location,setup.name);
    ImGui::TextDisabled("%s",tr(StudioText::ProjectDestination));
    if (!destination.empty()) ImGui::TextWrapped("%s",pathToUtf8(destination).c_str());
    if (!setup.error.empty()) ImGui::TextWrapped("%s",setup.error.c_str());
    if (setup.confirmExisting) ImGui::TextWrapped("%s",tr(StudioText::ExistingWorkspacePrompt));
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();

  const auto cancel = label(StudioText::Cancel);
  const auto create = label(setup.confirmExisting ? StudioText::IgnoreExistingFiles : StudioText::CreateProject);
  const auto adopt = label(StudioText::UseExistingFiles);
  const float actionWidth = dialogActionWidth(cancel.c_str())+dialogActionWidth(create.c_str())+
    (setup.confirmExisting ? dialogActionWidth(adopt.c_str()) : 0.f);
  const bool fitActions = actionWidth <= ImGui::GetContentRegionAvail().x;
  dialogActionRow(fitActions ? actionWidth : 0.f);
  if (dialogAction(cancel.c_str(),StudioGlyph::Close,appearance_) ||
      (!setup.replaceAdopt && ImGui::IsKeyPressed(ImGuiKey_Escape))) done = true;
  if (!done) {
    if (fitActions) ImGui::SameLine();
    const bool adopting = setup.confirmExisting;
    if (adopting) {
      if (dialogAction(adopt.c_str(),StudioGlyph::Folder,appearance_)) done = createProjectFromSetup(true);
      if (fitActions) ImGui::SameLine();
    }
    if (!done && dialogAction(create.c_str(),StudioGlyph::Check,appearance_,StudioDialogAction::Primary)) {
      std::error_code error;
      setup.error.clear();
      const auto destination = selectedProjectDestination(setup.location,setup.name);
      if (absolutePickerPath(setup.location).empty()) setup.error = tr(StudioText::ProjectFolderInvalid);
      else if (destination.empty()) setup.error = tr(StudioText::ProjectSetupInvalid);
      else if (fromTemplate || adopting) done = createProjectFromSetup(false);
      else {
        error.clear();
        const auto folder = destination.parent_path();
        const auto status = std::filesystem::status(folder,error);
        if (status.type() == std::filesystem::file_type::not_found) done = createProjectFromSetup(false);
        else if (error) setup.error = fileWriteError(error);
        else if (std::filesystem::is_empty(folder,error)) done = createProjectFromSetup(false);
        else if (error) setup.error = fileWriteError(error);
        else setup.confirmExisting = true;
      }
    }
  }
  if (setup.replaceAdopt) {
    const auto confirm = label(StudioText::ReplaceProjectTitle);
    if (!ImGui::IsPopupOpen(confirm.c_str())) ImGui::OpenPopup(confirm.c_str());
    sizeSecondaryModal(530.f);
    bool replacing = true;
    if (ImGui::BeginPopupModal(confirm.c_str(),&replacing,ImGuiWindowFlags_AlwaysAutoResize)) {
      secondaryHeading(tr(StudioText::ReplaceProjectTitle),StudioGlyph::DiagnosticAlert,appearance_);
      ImGui::TextWrapped("%s",tr(StudioText::ReplaceProjectBody));
      ImGui::TextWrapped("%s",pathToUtf8(selectedProjectDestination(setup.location,setup.name)).c_str());
      const auto replaceLabel = label(StudioText::ReplaceProjectConfirm);
      const float width = dialogActionWidth(cancel.c_str())+dialogActionWidth(replaceLabel.c_str());
      const bool inlineActions = width <= ImGui::GetContentRegionAvail().x;
      dialogActionRow(inlineActions ? width : 0.f);
      if (dialogAction(cancel.c_str(),StudioGlyph::Close,appearance_) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        setup.replaceAdopt.reset();
        setup.replaceRevision.reset();
        ImGui::CloseCurrentPopup();
      } else {
        if (inlineActions) ImGui::SameLine();
        if (dialogAction(replaceLabel.c_str(),StudioGlyph::DiagnosticAlert,appearance_,StudioDialogAction::Destructive)) {
          const bool adopt = *std::exchange(setup.replaceAdopt,std::nullopt);
          done = createProjectFromSetup(adopt,true);
          ImGui::CloseCurrentPopup();
        }
      }
      ImGui::EndPopup();
    } else if (!replacing) setup.replaceAdopt.reset();
  }
  if (done) ImGui::CloseCurrentPopup();
  ImGui::EndPopup();
  if (done) newProject_.reset();
}

void StudioApp::renderProjectDialogs() {
  const SecondaryDialogStyle dialogStyle(appearance_);
  renderNewProject();
  if (!fileStatus_.empty()) {
    bool visible = true;
    const SecondaryWindow status(label(StudioText::ProjectStatus).c_str(),visible,{600,190},appearance_);
    if (status) {
      secondaryHeading(tr(StudioText::ProjectStatus),StudioGlyph::DiagnosticInfo,appearance_);
      ImGui::TextWrapped("%s", fileStatus_.c_str());
      if (dialogAction(label(StudioText::CloseMessage).c_str(),StudioGlyph::Close,appearance_)) fileStatus_.clear();
    }
    if (!visible) fileStatus_.clear();
  }
  if (openUnsavedPopup_) {
    ImGui::OpenPopup(label(StudioText::UnsavedTitle).c_str());
    openUnsavedPopup_ = false;
  }
  const auto unsavedTitle = label(StudioText::UnsavedTitle);
  if (ImGui::IsPopupOpen(unsavedTitle.c_str()))
    sizeSecondaryModal(538.f);
  bool unsavedOpen = true;
  if (ImGui::BeginPopupModal(unsavedTitle.c_str(),&unsavedOpen,ImGuiWindowFlags_AlwaysAutoResize)) {
    secondaryHeading(tr(StudioText::UnsavedTitle),StudioGlyph::DiagnosticAlert,appearance_,true);
    ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
    ImGui::TextWrapped("%s",project_.name.c_str());
    ImGui::PopFont();
    ImGui::TextWrapped("%s",tr(StudioText::UnsavedConsequence));
    if (!fileError_.empty()) ImGui::TextWrapped("%s",fileError_.c_str());
    const auto cancel = label(StudioText::Cancel);
    const auto discard = label(StudioText::DiscardChanges);
    const auto save = label(StudioText::SaveContinue);
    const float actions = dialogActionWidth(cancel.c_str())+dialogActionWidth(discard.c_str())+
      dialogActionWidth(save.c_str())+2.f*ImGui::GetStyle().ItemSpacing.x;
    const bool fits = actions <= ImGui::GetContentRegionAvail().x;
    dialogActionRow(fits ? actions : 0.f);
    if (dialogAction(cancel.c_str(),StudioGlyph::Close,appearance_) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
      pendingAction_ = PendingAction::None;
    pendingDocument_.clear();
#ifdef STUDIO_ISEP_LOCAL
      pendingIsepTemplate_ = nullptr;
      pendingIsepTemplateDocument_.reset();
#endif
      fileError_.clear();
      ImGui::CloseCurrentPopup();
    } else {
      if (fits) ImGui::SameLine();
      if (dialogAction(discard.c_str(),StudioGlyph::Trash,appearance_,StudioDialogAction::Destructive)) {
        ImGui::CloseCurrentPopup();
        continuePendingAction();
      } else {
        if (fits) ImGui::SameLine();
        if (dialogAction(save.c_str(),StudioGlyph::Save,appearance_,StudioDialogAction::Primary)) {
          if (saveProject()) {
            ImGui::CloseCurrentPopup();
            continuePendingAction();
          } else if (fileDialog_ == FileDialog::SaveAs) {
            ImGui::CloseCurrentPopup();
          }
        }
      }
    }
    ImGui::EndPopup();
  } else if (!unsavedOpen) {
    pendingAction_ = PendingAction::None;
    pendingDocument_.clear();
#ifdef STUDIO_ISEP_LOCAL
    pendingIsepTemplate_ = nullptr;
    pendingIsepTemplateDocument_.reset();
#endif
    fileError_.clear();
  }
  renderProjectFilePicker();
  if (openFilePopup_) {
    ImGui::OpenPopup(label(StudioText::JsonDialog).c_str());
    openFilePopup_ = false;
  }
  if (ImGui::IsPopupOpen(label(StudioText::JsonDialog).c_str())) sizeSecondaryModal(665.f);
  if (ImGui::BeginPopupModal(label(StudioText::JsonDialog).c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    const float width = ImGui::GetContentRegionAvail().x;
    const bool python = fileDialog_ == FileDialog::ExportPython;
    const bool csharp = fileDialog_ == FileDialog::ExportCSharp;
    const bool java = fileDialog_ == FileDialog::ExportJava;
    const bool c = fileDialog_ == FileDialog::ExportC;
    const bool rust = fileDialog_ == FileDialog::ExportRust;
    const bool android = fileDialog_ == FileDialog::ExportAndroid;
    const bool macos = fileDialog_ == FileDialog::ExportMacOS;
    const bool ios = fileDialog_ == FileDialog::ExportIOS;
    const bool usesPack = android || macos || ios;
    auto& packPath = cppPackPaths_[macos ? 1 : ios ? 2 : 0];
    secondaryHeading(tr(StudioText::Export),StudioGlyph::ExportCmake,appearance_);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    ImGui::TextWrapped("%s (%s)", tr(StudioText::ExportProjectHint),
      python ? "Python" : csharp ? "C#" : java ? "Java" : c ? "C" : rust ? "Rust" :
      android ? "Android C++" : macos ? "macOS C++" : ios ? "iOS C++" : "C++");
    ImGui::PopTextWrapPos();
    ImGui::TextWrapped("%s", tr(StudioText::Path));
    ImGui::SetNextItemWidth(width);
    nativePathField("##ProjectPath","",tr(StudioText::Browse),tr(StudioText::PickerUnavailable),
      exportPath_,FilePickMode::Directory,fileError_,{},tr(StudioText::Path),"imgui-studio-export");
    if (fileDialog_ == FileDialog::ExportCpp) {
      ImGui::SetNextItemWidth(std::min(180.0f,width * 0.5f));
      selectCppRenderer(surfaceLabel(StudioText::CppRenderer),exportCppRenderer_);
    }
    if (usesPack) {
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
      ImGui::TextUnformatted(tr(android ? StudioText::AndroidPackFolder : StudioText::ApplePackFolder));
      ImGui::PopTextWrapPos();
      ImGui::SetNextItemWidth(width);
      nativePathField("##CppTemplateFolder","",tr(StudioText::Browse),tr(StudioText::PickerUnavailable),
        packPath,FilePickMode::Directory,fileError_);
    }
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    ImGui::TextDisabled("%s", tr(StudioText::ExportPathHint));
    ImGui::PopTextWrapPos();
    const auto* font = activeProjectFont();
    if (!project_.projectFontId.empty()) {
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+width);
      ImGui::TextWrapped("%s · %s",tr(StudioText::ProjectFontsCurrent),
        font ? font->name.c_str() : tr(StudioText::ProjectFontMissing));
      const auto policy = fileDialog_ != FileDialog::ExportCpp ? StudioText::ProjectFontExportUnsupported :
        font && font->canDistribute() ? StudioText::ProjectFontExportIncluded : StudioText::ProjectFontExportOmitted;
      ImGui::TextWrapped("%s",tr(policy));
      ImGui::PopTextWrapPos();
    }
    if (!fileError_.empty()) ImGui::TextWrapped("%s", fileError_.c_str());
    if (dialogAction(label(StudioText::Export,width-12.f).c_str(),StudioGlyph::ExportCmake,appearance_,StudioDialogAction::Primary)) {
      const auto path = pathFromUtf8(exportPath_);
      bool blockedIsep=false;
#ifdef STUDIO_ISEP_LOCAL
      visitIsepReferences(project_.nodes,[&](const auto& ref) {
        blockedIsep |= fileDialog_!=FileDialog::ExportCpp || !isepAvailable(ref,true);
      });
#else
      const auto checkIsep=[&](auto&& self,const std::vector<ImGuiNode>& nodes)->void {
        for(const auto& node:nodes) {
          blockedIsep |= node.source.contains("isepContribution");
          self(self,node.children);
        }
      };
      checkIsep(checkIsep,project_.nodes);
#endif
      const auto result = blockedIsep ? ProjectSaveResult{false,tr(StudioText::IsepExportUnavailable)} :
        android ? exportAndroidCppBundle(project_,pathFromUtf8(packPath),path) :
        macos || ios ? exportAppleCppBundle(project_,pathFromUtf8(packPath),path,
                                            ios ? AppleCppTarget::IOS : AppleCppTarget::MacOS) :
        python ? exportPythonBundle(project_,path) : csharp ? exportCSharpBundle(project_,path) :
        java ? exportJavaBundle(project_,path) : c ? exportCBundle(project_,path) :
        rust ? exportRustBundle(project_,path) : [&] {
          if (workspaceDirty() && !saveWorkspaceFile()) return ProjectSaveResult{false, workspaceError_};
#ifdef STUDIO_ISEP_LOCAL
          const auto &selected = buildProfiles_.document().active();
          if (profileHasIsepInputs(selected)) return exportIsepDesktop(selected,path,font);
#endif
          if (const auto custom = customPreviewPath()) {
            const auto code = readTextFile(*custom, workspaceTextLimit);
            if (!code) return ProjectSaveResult{false, code.error};
            return exportCppBundle(project_, path, exportCppRenderer_, code.text,font);
          }
          return exportCppBundle(project_,path,exportCppRenderer_,std::nullopt,font);
        }();
      if (result) {
        fileStatus_ = std::string(tr(StudioText::Exported)) + pathToUtf8(path) + "\n" + tr(StudioText::CheckExportReport);
        fileDialog_ = FileDialog::None;
        ImGui::CloseCurrentPopup();
      } else fileError_ = std::string(tr(StudioText::ExportError)) + result.error;
    }
    const auto cancelLabel = label(StudioText::Cancel, width - 12.0f);
    sameLineIfFits(cancelLabel.c_str());
    if (ImGui::Button(cancelLabel.c_str())) {
      fileDialog_ = FileDialog::None;
      pendingAction_ = PendingAction::None;
#ifdef STUDIO_ISEP_LOCAL
      pendingIsepTemplate_ = nullptr;
      pendingIsepTemplateDocument_.reset();
#endif
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
}

std::optional<double> StudioApp::nextIdleWorkDelay() const {
  // Native child pipes must be drained until the process exits.
  std::optional<double> delay = nativeBuild_.busy() ? std::optional(0.05) : std::nullopt;
  if (const auto newsDelay=news_.nextDelay()) delay=std::min(delay.value_or(*newsDelay),*newsDelay);
  if (welcomeOpen_ && newsCarouselVisible_) {
    const auto remaining=std::chrono::duration<double>(newsAdvanceAt_-std::chrono::steady_clock::now()).count();
    const auto rotation=std::max(.001,remaining);
    delay=std::min(delay.value_or(rotation),rotation);
  }
  if (widgetEditor_) {
    if (const auto nested = widgetEditor_->nextIdleWorkDelay())
      delay = std::min(delay.value_or(*nested), *nested);
  }
#ifdef STUDIO_ISEP_LOCAL
  if (reload_ || !revokedSessions_.empty()) delay = std::min(delay.value_or(0.5), 0.5);
  if (isepAuthor_.process.running()) delay = std::min(delay.value_or(0.05), 0.05);
#endif
  if (welcomeOpen_) return delay;
  std::optional<int64_t> deadline;
  if (pendingAutoSave_ && !widgetEditor_) deadline = lastEditMs_ + 15000;
  if (persistenceEnabled_ && (recoveryDirty_ || historyDirty_)) {
    const auto persistence = lastPersistAttemptMs_ + 2000;
    deadline = std::min(deadline.value_or(persistence), persistence);
  }
  if (!deadline) return delay;
  const auto persistenceDelay = std::max<int64_t>(0, *deadline - nowUnixMs()) / 1000.0;
  return std::min(delay.value_or(persistenceDelay), persistenceDelay);
}

void StudioApp::renderFrame() {
  const ScopedStudioLocale language(locale_);
#ifdef STUDIO_ISEP_LOCAL
  pollLocalIsep();
#endif
  if (std::exchange(appearanceDirty_, false)) applyEditorAppearance(appearance_);
  nativeBuild_.poll();
  if (launchCombinedPreview_ && !nativeBuild_.busy()) {
    launchCombinedPreview_ = false;
    if (nativeBuild_.phase() == BuildPhase::Ready) nativeBuild_.run(project_);
  }
  assistant_.poll();
  extensions_->poll();
  marketplace_.poll();
  if (marketplace_.takeFontChange()) {
    cachedProjectFontId_.clear();
    FrameRequests::redraw(); // The new atlas is prepared at the start of the next frame.
  }
  updates_.poll();
  news_.poll();
  newsCarouselVisible_=false;
  observeUpdateNotifications();
#ifdef STUDIO_ISEP_LOCAL
  pollIsepAuthoring();
#endif
  previewRenderer_.setKnobsInstalled(extensions_->installed());
  designRenderer_.setKnobsInstalled(extensions_->installed());
  if (widgetEditor_) {
    if ((recoveryDirty_ || historyDirty_) && nowUnixMs() - lastPersistAttemptMs_ >= 2000) persistSession();
    widgetEditor_->appearance_ = appearance_;
    widgetEditor_->appearanceDirty_ = false;
    widgetEditor_->settingsHost_ = this;
    widgetEditor_->renderFrame();
    handleWidgetDraftAction();
    return;
  }
  ImGuiIO& io = ImGui::GetIO();
  io.ConfigWindowsMoveFromTitleBarOnly = true;
  const bool shortcut = (io.KeyCtrl || io.KeySuper) &&
    !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
  if (welcomeOpen_) {
    if (shortcut && ImGui::IsKeyPressed(ImGuiKey_O)) requestAction(PendingAction::Open);
    if (!showWidgetStore_) renderWelcome();
    if (showWidgetStore_) renderWidgetStore();
    if (projectFontPanel_.open) renderProjectFonts();
    renderSecondaryWindows();
    renderProjectDialogs();
    renderRecoveryDialog();
    if (!welcomeOpen_) {
      showNotifications_=false;
      showCommunity_=false;
      showAboutStudio_=false;
    }
    finishStudioScrollbars(appearance_);
    return;
  }
  if (shortcut && ImGui::IsKeyPressed(ImGuiKey_S)) {
    if (widgetDraft_) widgetDraft_->action = WidgetDraft::Action::Save;
    else saveProject(io.KeyShift);
  }
  if (shortcut && !widgetDraft_ && ImGui::IsKeyPressed(ImGuiKey_O)) requestAction(PendingAction::Open);
  if (shortcut && !io.WantTextInput && fileDialog_ == FileDialog::None) {
    if (ImGui::IsKeyPressed(ImGuiKey_Z)) {
      interactiveEdit_ = false;
      if (io.KeyShift) redo(); else undo();
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Y)) { interactiveEdit_ = false; redo(); }
  }

  // Debounced 15s auto-snapshot
  if (pendingAutoSave_ && (nowUnixMs() - lastEditMs_) >= 15000) {
    captureSnapshot(tr(StudioText::AutoSnapshot), SnapshotKind::Auto, true);
    pendingAutoSave_ = false;
  }

  if (std::exchange(refreshIdeBundle_, false)) ideBundle_.reset();
  const auto shell = shellColors(appearance_);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0);
  ImGui::PushStyleColor(ImGuiCol_Text,shell.text);
  ImGui::PushStyleColor(ImGuiCol_TabSelected,shell.selected);
  ImGui::PushStyleColor(ImGuiCol_FrameBg,shell.field);
  ImGui::PushStyleColor(ImGuiCol_Button,shell.field);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered,shellMix(shell.actions,shell.selected,.16f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive,shellMix(shell.actions,shell.selected,.30f));
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
  if (!widgetDraft_) renderWorkspaceTitle();
  renderTopMenuBar();
  ImGui::PopFont();
  if (!widgetDraft_) renderWorkspaceChrome();
  ImGui::PopStyleColor(6);
  ImGui::PopStyleVar();
  if (previewMode_ != lastPreviewMode_) {
    if (previewMode_) canvasController_.cancel();
    canvasNeedsSync_ = true;
    canvasPan_.reset();
    lastPreviewMode_ = previewMode_;
    if (!previewMode_) { previewProject_.reset(); previewRenderer_.reset(); }
  }
  if (previewMode_ && !showWidgetStore_ && !previewProject_) resetPreview();
  const auto* viewport = ImGui::GetMainViewport();
  widgetShortcutFocus_ = false;
  assistantDock_.reset();
  if (!ideOpen_ || showWidgetStore_ || !workspaceText_) semanticHighlight_.clear();
  if (ideOpen_ && !showWidgetStore_ && ideBundle_) {
    renderCodeDrawer(viewport->WorkPos.x, viewport->WorkPos.y, viewport->WorkSize.x, viewport->WorkSize.y, true);
    if (auto next = std::exchange(pendingWorkspaceMetadata_, std::nullopt)) {
      commitChange(*next);
      if (!saveProject()) workspaceError_ = fileError_;
    }
    if (showWidgetLibrary_) renderWidgetLibrary();
  } else if (!ideOpen_ && !showWidgetStore_) {
    if (previewMode_ && !widgetDraft_) renderPreviewWorkspace();
    else renderDesigner();
  }

  if (showWidgetStore_) renderWidgetStore();
  if (projectFontPanel_.open) renderProjectFonts();
  renderSecondaryWindows();
  if (showHistoryPanel_) {
    renderVersionHistoryWindow();
  }
  if (showBuildPanel_) renderBuildWindow();
  if (showAssistant_ && !showWidgetStore_) {
    auto edit = assistant_.render(project_,selectedNodeId(),codeLanguage_,showAssistant_,
      persistenceEnabled_,&appearance_,assistantDock_,[this](const ImGuiNode& window, ImVec2 bounds) {
        drawAssistantProposalPreview(window,project_.style,bounds);
      });
    if (edit.project) {
      selectNode(edit.project->nodes[project_.nodes.size()].id);
      commitChange(*edit.project);
    }
  }
  if (showDiagnosticSource_) renderDiagnosticSource();
  renderProjectDialogs();
  renderRecoveryDialog();
  if (widgetDraft_) {
    if (!widgetDraft_->error.empty()) {
      ImGui::SetNextWindowSize(ImVec2(std::min(viewport->WorkSize.x - 36.0f, 480.0f), 0), ImGuiCond_Appearing);
      if (ImGui::Begin(label(StudioText::LibraryDesigner).c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("%s", widgetDraft_->error.c_str());
        if (ImGui::Button(label(StudioText::CloseMessage).c_str())) widgetDraft_->error.clear();
      }
      ImGui::End();
    }
    const SecondaryDialogStyle style(appearance_);
    const auto popup = label(StudioText::LibraryDiscardTitle);
    if (widgetDraft_->confirmDiscard) {
      ImGui::OpenPopup(popup.c_str());
      widgetDraft_->confirmDiscard = false;
    }
    if (ImGui::IsPopupOpen(popup.c_str())) sizeSecondaryModal(490.f);
    if (ImGui::BeginPopupModal(popup.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      secondaryHeading(tr(StudioText::LibraryDiscardTitle),StudioGlyph::DiagnosticAlert,appearance_);
      ImGui::TextWrapped("%s",tr(StudioText::LibraryDiscardBody));
      ImGui::Separator();
      if (dialogAction(label(StudioText::DiscardChanges).c_str(),StudioGlyph::Trash,appearance_,StudioDialogAction::Destructive)) {
        widgetDraft_->action = WidgetDraft::Action::Discard;
        ImGui::CloseCurrentPopup();
      }
      ImGui::SameLine();
      if (dialogAction(label(StudioText::Cancel).c_str(),StudioGlyph::Close,appearance_) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        widgetDraft_->action = WidgetDraft::Action::KeepEditing;
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndPopup();
    }
  }
  if (!previewMode_ && widgetShortcutFocus_ && !selectedIds_.empty() &&
      !io.WantTextInput && !ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
      !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) && io.KeyMods == ImGuiMod_None &&
      ImGui::IsKeyPressed(ImGuiKey_Delete, false))
    deleteWidgets(selectedIds_);
  if ((recoveryDirty_ || historyDirty_) && nowUnixMs() - lastPersistAttemptMs_ >= 2000)
    persistSession();
  if (!ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) interactiveEdit_ = false;
  finishStudioScrollbars(appearance_);
}

void StudioApp::resetPreview() {
  previewProject_ = project_;
  previewRenderer_.reset();
  previewScrollReset_ = true;
  canvasNeedsSync_ = true;
}

void StudioApp::renderPreviewWorkspace() {
  previewRenderer_.beginFrame();
  const auto* viewport = ImGui::GetMainViewport();
  const ImVec2 min = viewport->WorkPos;
  const ImVec2 max{min.x + viewport->WorkSize.x,min.y + viewport->WorkSize.y};
  ImGui::GetBackgroundDrawList()->AddRectFilled(min,max,ImGui::GetColorU32(workspaceColor()));
  const float inset = StudioDesign::previewInset;
  renderCenterCanvas(min.x+inset,min.y+inset,
    std::max(1.f,viewport->WorkSize.x-2*inset),std::max(1.f,viewport->WorkSize.y-2*inset));
}

void StudioApp::renderDesigner() {
  previewRenderer_.beginFrame();
  hierarchyItems_.clear();
  selectedIds_.erase(std::remove_if(selectedIds_.begin(), selectedIds_.end(), [&](const std::string& id) {
    return !findNodeById(project_.nodes, id);
  }), selectedIds_.end());

  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float availW = vp->WorkSize.x;
  const float availH = vp->WorkSize.y;
  constexpr float gap = 4;
  if (layoutDirty_) useInitialDesignerLayout_ = false;
  if (useInitialDesignerLayout_ && !previewMode_ && vp->Size.x >= 1520 && availH >= 600 &&
      availW < vp->Size.x && availH < vp->Size.y) {
    useInitialDesignerLayout_ = false;
    layout_.leftWidth = 280;
    layout_.inspectorWidth = 350;
    layout_.code = true;
    const float panelWidth = std::clamp(std::floor(availW*.246f),350.f,460.f);
    const float panelX = availW-layout_.inspectorWidth-panelWidth-16;
    constexpr float top = 46, spacing = 14, bottom = 20;
    const float stackHeight = availH-top-spacing-bottom;
    const float codeHeight = std::floor(stackHeight*.61f);
    layout_.panel(EditorPanel::Code) = {true,false,panelX,top,panelWidth,codeHeight};
    layout_.panel(EditorPanel::Hierarchy) = {true,false,panelX,top+codeHeight+spacing,panelWidth,stackHeight-codeHeight};
    layoutDirty_ = true;
  }
  const bool showWidgets = layout_.widgets && !layout_.canvasOnly;
  const bool showHierarchy = layout_.hierarchy && !layout_.canvasOnly;
  const bool showInspector = layout_.inspector && !layout_.canvasOnly;
  const bool showCode = layout_.code && !layout_.canvasOnly;
  const bool widgets = showWidgets && !layout_.panel(EditorPanel::Widgets).floating;
  const bool hierarchy = showHierarchy && !layout_.panel(EditorPanel::Hierarchy).floating;
  const bool inspector = showInspector && !layout_.panel(EditorPanel::Inspector).floating;
  const bool code = showCode && !layout_.panel(EditorPanel::Code).floating;
  const bool widgetsFolded = layout_.panel(EditorPanel::Widgets).folded;
  const bool hierarchyFolded = layout_.panel(EditorPanel::Hierarchy).folded;
  const bool inspectorFolded = layout_.panel(EditorPanel::Inspector).folded;
  const bool codeFolded = layout_.panel(EditorPanel::Code).folded;
  const float leftGap = widgets || hierarchy ? gap : 0;
  const float rightGap = inspector ? gap : 0;
  const float leftWanted = leftGap ? layout_.leftWidth : 0;
  const float rightWanted = inspector ? layout_.inspectorWidth : 0;
  const float sideBudget = std::max(0.0f, availW - std::min(280.0f, availW * 0.45f) - leftGap - rightGap);
  constexpr float minSide = 120;
  const float leftMin = leftGap ? minSide : 0;
  const float rightMin = inspector ? minSide : 0;
  const float sideScale = std::clamp((sideBudget - leftMin - rightMin) /
    std::max(1.0f, leftWanted + rightWanted - leftMin - rightMin), 0.0f, 1.0f);
  const float leftW = std::floor(leftMin + (leftWanted - leftMin) * sideScale);
  const float rightW = std::floor(rightMin + (rightWanted - rightMin) * sideScale);
  const float centerW = availW - leftW - rightW - leftGap - rightGap;
  const float bottomMax = std::max(100.0f, availH - std::min(145.0f, availH * 0.45f) - gap);
  const auto bottomSize = [&](float preferred) {
    return std::floor(std::min(bottomMax, preferred > 0 ? preferred : std::min(availH * 0.36f, 224.0f)));
  };
  const float folded = std::min(foldedEditorPanelHeight(), std::max(1.0f, (availH - gap) * 0.5f));
  const float hierarchyH = !hierarchy ? 0 : hierarchyFolded ? folded :
    !widgets ? availH : widgetsFolded ? availH - folded - gap : bottomSize(layout_.hierarchyHeight);
  const float widgetH = !widgets ? 0 : widgetsFolded ? folded : availH - hierarchyH - (hierarchy ? gap : 0);
  const float codeH = !code ? 0 : codeFolded ? folded : bottomSize(layout_.codeHeight);
  const float canvasH = availH - codeH - (code ? gap : 0);
  const float centerX = vp->WorkPos.x + leftW + leftGap;
  const float rightX = centerX + centerW + rightGap;
  const float bottomY = vp->WorkPos.y + availH;
  const float hierarchyY = widgets && widgetsFolded && hierarchyFolded ?
    vp->WorkPos.y + widgetH + gap : bottomY - hierarchyH;

  ImGui::GetBackgroundDrawList()->AddRectFilled(vp->WorkPos,
    {vp->WorkPos.x + availW, bottomY}, ImGui::GetColorU32(workspaceColor()));
  if (widgets) renderWidgetPalette(vp->WorkPos.x, vp->WorkPos.y, leftW, widgetH);
  if (hierarchy) renderHierarchy(vp->WorkPos.x, hierarchyY, leftW, hierarchyH);
  float assistantInset = 0.f;
  if (showAssistant_ && !layout_.canvasOnly) {
    const float dockWidth = std::min(570.f,std::floor(centerW*.54f));
    if (dockWidth >= 330.f && centerW-dockWidth-gap >= 280.f && availH >= 380.f) {
      assistantDock_ = ImVec4(centerX,vp->WorkPos.y,dockWidth,availH);
      if (!assistant_.floating()) assistantInset = dockWidth+gap;
    }
  }
  renderCenterCanvas(centerX+assistantInset, vp->WorkPos.y, centerW-assistantInset, canvasH);
  if (code) renderCodeDrawer(centerX+assistantInset, bottomY - codeH, centerW-assistantInset, codeH);
  if (showWidgets && !widgets) renderWidgetPalette(0, 0, 0, 0);
  if (showHierarchy && !hierarchy) renderHierarchy(0, 0, 0, 0);
  if (showCode && !code) renderCodeDrawer(0, 0, 0, 0);
  if (!previewMode_) {
    auto items = designRenderer_.report().items;
    items.insert(items.end(), hierarchyItems_.begin(), hierarchyItems_.end());
    auto update = canvasController_.process(project_, items, selectedIds_, canvasOrigin_, snapEnabled(), canvasScale());
    if (update.selection) selectedIds_ = std::move(*update.selection);
    if (update.edit.project) commitChange(*update.edit.project);
    else if (!update.edit.error.empty()) fileStatus_ = update.edit.error;
    renderWidgetContextMenu(items);
  } else canvasController_.cancel();
  if (showInspector) renderRightInspector(rightX, vp->WorkPos.y, rightW, inspectorFolded ? folded : availH);

  // Keep the canvas and designed windows underneath floating editor panels without changing focus.
  ImGuiWindow* firstFloating = nullptr;
  int firstPanelIndex = ImGui::GetCurrentContext()->Windows.Size;
  for (size_t i = 0; i < editorPanelWindows.size(); ++i) {
    if (!layout_.placements[i].floating) continue;
    auto* panel = ImGui::FindWindowByName(editorPanelWindows[i]);
    if (!panel || !panel->Active) continue;
    const int index = ImGui::FindWindowDisplayIndex(panel);
    if (index < firstPanelIndex) { firstPanelIndex = index; firstFloating = panel; }
  }
  if (firstFloating) {
    std::vector<ImGuiWindow*> canvasWindows;
    for (int i = firstPanelIndex + 1; i < ImGui::GetCurrentContext()->Windows.Size; ++i) {
      auto* window = ImGui::GetCurrentContext()->Windows[i];
      if (!window->Active || window->RootWindow != window) continue;
      const std::string_view name(window->Name);
      if (name == "##CenterCanvas" || name.find("###canvas_") != std::string_view::npos ||
          name.find("###canvas-preview_") != std::string_view::npos) canvasWindows.push_back(window);
    }
    for (auto* canvas : canvasWindows) ImGui::BringWindowToDisplayBehind(canvas, firstFloating);
  }
  if (showWidgetLibrary_ && !widgetDraft_) renderWidgetLibrary();
  renderCanvasDimensions();

  bool resizing = false;
  const float previousLeft = layout_.leftWidth;
  const float previousRight = layout_.inspectorWidth;
  if (leftGap) resizing |= renderPanelSplitter("##LeftSplitter", {centerX - gap, vp->WorkPos.y},
    {gap, availH}, true, leftW, sideBudget - rightMin, layout_.leftWidth);
  if (inspector) resizing |= renderPanelSplitter("##InspectorSplitter", {rightX - gap, vp->WorkPos.y},
    {gap, availH}, true, rightW, sideBudget - leftMin, layout_.inspectorWidth, true);
  if (leftGap && inspector) {
    if (layout_.leftWidth != previousLeft)
      layout_.inspectorWidth = std::min(layout_.inspectorWidth, sideBudget - layout_.leftWidth);
    if (layout_.inspectorWidth != previousRight && layout_.leftWidth == previousLeft)
      layout_.leftWidth = std::min(layout_.leftWidth, sideBudget - layout_.inspectorWidth);
  }
  if (widgets && hierarchy && !widgetsFolded && !hierarchyFolded) resizing |= renderPanelSplitter("##HierarchySplitter",
    {vp->WorkPos.x, bottomY - hierarchyH - gap}, {leftW, gap}, false,
    hierarchyH, bottomMax, layout_.hierarchyHeight, true);
  if (code && !codeFolded) resizing |= renderPanelSplitter("##CodeSplitter", {centerX, bottomY - codeH - gap},
    {centerW, gap}, false, codeH, bottomMax, layout_.codeHeight, true);
  if (!resizing && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && std::exchange(layoutDirty_, false) && persistenceEnabled_) {
    try {
      const auto result = saveEditorLayout(defaultStudioStateDirectory(), layout_);
      if (!result) fileStatus_ = std::string(tr(StudioText::LayoutSaveError)) + " " + result.error;
    } catch (const std::exception& error) {
      fileStatus_ = std::string(tr(StudioText::LayoutSaveError)) + " " + error.what();
    }
  }
}

void StudioApp::openWidgetDraft(std::string name, const ImGuiNode* base, const LibraryWidget* original) {
  WidgetDraft draft;
  draft.name = std::move(name);
  draft.initialName = draft.name;
  draft.blank = !base;
  if (original) draft.original = *original;

  StudioProject design;
  design.name = draft.name;
  design.style = project_.style;
  design.canvas = project_.canvas;
  if (base && base->type == WidgetType::Window) {
    design.nodes.push_back(*base);
    design.nodes.front().x = design.nodes.front().y = 32;
  } else {
    auto canvas = createDefaultNode(WidgetType::Window, 24, 24);
    canvas.label = tr(StudioText::LibraryDraftContainer);
    canvas.width = 560;
    canvas.height = 440;
    canvas.props.noMove = true;
    canvas.props.noResize = true;
    draft.canvasId = draft.wrapperId = canvas.id;
    if (base && base->type == WidgetType::TabItem) {
      auto tabs = createDefaultNode(WidgetType::TabBar);
      draft.wrapperId = tabs.id;
      tabs.children.push_back(*base);
      canvas.children.push_back(std::move(tabs));
    } else if (base) {
      canvas.children.push_back(*base);
    }
    design.nodes.push_back(std::move(canvas));
  }
  widgetEditor_ = std::make_unique<StudioApp>(false, std::move(design), images_, FrameRequests::redraw);
  widgetEditor_->locale_ = locale_;
  widgetEditor_->extensions_ = extensions_;
  widgetEditor_->layout_.code = false;
  widgetEditor_->selectNode(base ? base->id : draft.canvasId);
  widgetEditor_->widgetDraft_ = std::move(draft);
}

void StudioApp::renderWidgetDraftToolbar() {
  auto& draft = *widgetDraft_;
  const float width = ImGui::GetWindowWidth();
  if (ImGui::Button(label(StudioText::LibraryBack, width * 0.18f).c_str())) {
    if (hasUnsavedChanges() || draft.name != draft.initialName) draft.confirmDiscard = true;
    else draft.action = WidgetDraft::Action::Discard;
  }
  ImGui::SameLine();
  if (ImGui::Button(label(previewMode_ ? StudioText::Ide : StudioText::Preview, width * 0.12f).c_str()))
    previewMode_ = !previewMode_;
  ImGui::SameLine();
  if (ImGui::Button(label(StudioText::LibrarySave, width * 0.22f).c_str())) draft.action = WidgetDraft::Action::Save;
  if (draft.original) {
    ImGui::SameLine();
    if (ImGui::Button(label(StudioText::LibrarySaveCopy, width * 0.19f).c_str())) draft.action = WidgetDraft::Action::SaveCopy;
  }
  ImGui::SameLine();
  ImGui::SetNextItemWidth(std::clamp(width * 0.18f, 110.0f, 240.0f));
  ImGui::InputTextWithHint("##WidgetDraftName", tr(StudioText::LibraryName), &draft.name);
  if (ImGui::IsItemHovered()) ImGui::SetItemTooltip("%s", tr(StudioText::LibraryName));
}

void StudioApp::handleWidgetDraftAction() {
  auto& editor = *widgetEditor_;
  auto& draft = *editor.widgetDraft_;
  const auto action = std::exchange(draft.action, WidgetDraft::Action::None);
  if (action == WidgetDraft::Action::None) return;
  if (action == WidgetDraft::Action::KeepEditing) {
    closeAfterWidgetDraft_ = false;
    return;
  }
  if (action == WidgetDraft::Action::Save || action == WidgetDraft::Action::SaveCopy) {
    const auto& roots = editor.project_.nodes;
    const ImGuiNode* node = nullptr;
    std::optional<ImGuiNode> group;
    if (roots.size() == 1) {
      const auto& root = roots.front();
      if (draft.wrapperId.empty()) {
        node = &root;
      } else if (root.id == draft.canvasId) {
        const auto* wrapper = findNodeById(roots, draft.wrapperId);
        if (wrapper && wrapper->children.size() == 1) node = &wrapper->children.front();
        else if (wrapper && draft.blank) {
          group = createDefaultNode(WidgetType::Group);
          group->label = draft.name;
          group->children = wrapper->children;
          node = &*group;
        }
      }
    }
    if (!node) {
      draft.error = tr(StudioText::LibraryOneRoot);
      return;
    }
    const auto* expected = action == WidgetDraft::Action::Save && draft.original ? &*draft.original : nullptr;
    const auto saved = widgetLibrary_.save(draft.name, *node, expected);
    if (!saved) {
      draft.error = saved.error;
      return;
    }
    librarySelection_ = saved.id;
    libraryStatus_ = tr(StudioText::LibrarySaved);
    libraryName_.clear();
  }
  widgetEditor_.reset();
  canvasNeedsSync_ = true;
  canvasController_.cancel();
  if (std::exchange(closeAfterWidgetDraft_, false) && requestClose()) quitRequested_ = true;
}

void StudioApp::renderWidgetLibrary() {
  ImGui::SetNextWindowSize(ImVec2(610,450),ImGuiCond_FirstUseEver);
  const auto colors = workspacePanelColors(appearance_);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{16,12});
  ImGui::PushStyleColor(ImGuiCol_ResizeGrip,{0,0,0,0});
  ImGui::PushStyleColor(ImGuiCol_WindowBg,colors.bodyBottom);
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::bodyFont));
  if (ImGui::Begin(label(StudioText::Library).c_str(),&showWidgetLibrary_,ImGuiWindowFlags_NoCollapse))
    renderWidgetLibraryContent();
  ImGui::End();
  ImGui::PopFont();
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar();
}

void StudioApp::renderWidgetLibraryContent() {
  const auto colors = workspacePanelColors(appearance_);
  if (!libraryStatus_.empty()) ImGui::TextWrapped("%s", libraryStatus_.c_str());
  if (ImGui::BeginTabBar("##WidgetLibraryTabs")) {
    if (ImGui::BeginTabItem(label(StudioText::LibraryCustom).c_str())) {
      ImGui::PushStyleColor(ImGuiCol_ChildBg,colors.well);
      ImGui::PushStyleColor(ImGuiCol_Border,colors.outline);
      if (ImGui::BeginChild("##LibraryList", ImVec2(0, 150), ImGuiChildFlags_Borders)) {
        if (widgetLibrary_.entries().empty()) ImGui::TextWrapped("%s", tr(StudioText::LibraryEmpty));
        for (const auto& entry : widgetLibrary_.entries()) {
          const auto caption = entry.name + "###item_" + entry.id;
          if (ImGui::Selectable(caption.c_str(), entry.id == librarySelection_)) {
            librarySelection_ = entry.id;
            exportLibraryWidget_ = false;
            libraryStatus_.clear();
          }
        }
      }
      ImGui::EndChild();
      ImGui::PopStyleColor(2);
      if (const auto* selected = widgetLibrary_.find(librarySelection_)) {
        ImGui::BeginDisabled(welcomeOpen_);
        if (libraryAction(label(StudioText::LibraryInsert),StudioGlyph::Plus,true)) {
          showWidgetStore_ = false;
          insertWidgetIntoSelection(instantiateLibraryWidget(*selected->node));
        }
        if (welcomeOpen_ && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
          ImGui::SetTooltip("%s",tr(StudioText::MarketOpenProjectFirst));
        ImGui::EndDisabled();
        const auto editLabel = label(StudioText::LibraryEdit);
        sameLineIfFits(editLabel.c_str(),ImGui::CalcTextSize(editLabel.c_str(),nullptr,true).x+44.f);
        if (libraryAction(editLabel,StudioGlyph::Settings)) openWidgetDraft(selected->name, selected->node.get(), selected);
        const auto exportLabel = label(StudioText::LibraryExport);
        sameLineIfFits(exportLabel.c_str(),ImGui::CalcTextSize(exportLabel.c_str(),nullptr,true).x+44.f);
        if (libraryAction(exportLabel,StudioGlyph::Download)) exportLibraryWidget_ = !exportLibraryWidget_;
        if (exportLibraryWidget_) {
          ImGui::TextWrapped("%s", tr(StudioText::LibraryFileNew));
          ImGui::SetNextItemWidth(-1.0f);
          nativePathField("##LibraryExportPath","",tr(StudioText::Browse),tr(StudioText::PickerUnavailable),
            libraryExportPath_,FilePickMode::Save,libraryStatus_,{".json"},tr(StudioText::Path));
          ImGui::BeginDisabled(libraryExportPath_.empty());
          if (libraryAction(label(StudioText::Export),StudioGlyph::Download,true)) {
            const auto result = widgetLibrary_.exportFile(*selected, pathFromUtf8(libraryExportPath_));
            libraryStatus_ = result ? std::string(tr(StudioText::Exported)) + libraryExportPath_ : result.error;
            if (result) exportLibraryWidget_ = false;
          }
          ImGui::EndDisabled();
        }
      }
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(label(StudioText::LibraryCreate).c_str())) {
      ImGui::TextUnformatted(tr(StudioText::LibraryName));
      ImGui::SetNextItemWidth(-1.0f);
      ImGui::InputText("##LibraryName", &libraryName_);
      const auto* selected = findNodeById(project_.nodes, selectedNodeId());
      if (selected && (selected->type == WidgetType::Unknown || selected->type == WidgetType::SameLine)) selected = nullptr;
      const char* base = widgetBaseIndex_ == 0 ? tr(StudioText::LibraryBlank) : widgetBaseIndex_ == 1
        ? tr(StudioText::LibraryFromSelection) : tr(kPalette[widgetBaseIndex_ - 2].label);
      ImGui::TextUnformatted(tr(StudioText::LibraryBaseControl));
      ImGui::SetNextItemWidth(-1.0f);
      if (beginStudioSelector("##LibraryBaseControl", base, ImGuiComboFlags_HeightLarge)) {
        if (ImGui::Selectable(label(StudioText::LibraryBlank).c_str(), widgetBaseIndex_ == 0)) widgetBaseIndex_ = 0;
        if (ImGui::Selectable(label(StudioText::LibraryFromSelection).c_str(), widgetBaseIndex_ == 1,
                              selected ? ImGuiSelectableFlags_None : ImGuiSelectableFlags_Disabled)) widgetBaseIndex_ = 1;
        for (size_t i = 0; i < std::size(kPalette); ++i) {
          if (kPalette[i].type == WidgetType::SameLine ||
              (kPalette[i].type == WidgetType::Knob && !extensions_->installed())) continue;
          if (ImGui::Selectable(label(kPalette[i].label).c_str(), widgetBaseIndex_ == i + 2)) widgetBaseIndex_ = i + 2;
        }
        ImGui::EndCombo();
      }
      if (libraryAction(label(StudioText::LibraryCreateDesign),StudioGlyph::New,true)) {
        if (libraryName_.find_first_not_of(" \t") == std::string::npos) libraryStatus_ = tr(StudioText::LibraryNameRequired);
        else if (widgetBaseIndex_ == 0) openWidgetDraft(libraryName_, nullptr);
        else if (widgetBaseIndex_ == 1 && selected) openWidgetDraft(libraryName_, selected);
        else if (widgetBaseIndex_ >= 2) {
          const auto& entry = kPalette[widgetBaseIndex_ - 2];
          if (entry.type != WidgetType::Knob || extensions_->installed()) {
            const auto widget = createPaletteNode(entry.type, entry.preset);
            openWidgetDraft(libraryName_, &widget);
          }
        }
      }
      ImGui::EndTabItem();
    }
    const auto importFlags = std::exchange(storeImportWidget_,false) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
    if (ImGui::BeginTabItem(label(StudioText::LibraryImport).c_str(),nullptr,importFlags)) {
      ImGui::TextWrapped("%s", tr(StudioText::LibraryFileHint));
      nativePathField("##LibraryImportPath","",tr(StudioText::Browse),tr(StudioText::PickerUnavailable),
        libraryImportPath_,FilePickMode::Open,libraryStatus_,{".json"},tr(StudioText::Path));
      ImGui::BeginDisabled(libraryImportPath_.empty());
      if (libraryAction(label(StudioText::LibraryImport),StudioGlyph::Download,true)) {
        const auto result = widgetLibrary_.importFile(pathFromUtf8(libraryImportPath_));
        libraryStatus_ = result ? tr(StudioText::LibrarySaved) : result.error;
        if (result) {
          librarySelection_ = result.id;
          libraryImportPath_.clear();
          exportLibraryWidget_ = false;
        }
      }
      ImGui::EndDisabled();
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
}

void StudioApp::renderWorkspaceTitle() {
  auto* viewport = ImGui::GetMainViewport();
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{16,0});
  if (ImGui::BeginViewportSideBar("##StudioTitle",viewport,ImGuiDir_Up,StudioDesign::titleHeight,chromeBandFlags)) {
    const auto origin = ImGui::GetWindowPos();
    const auto size = ImGui::GetWindowSize();
    const auto colors = shellColors(appearance_);
    paintShellBand(colors.title,colors.rule);
    auto* draw = ImGui::GetWindowDrawList();
    const float height = size.y - 1;
    const float inset = windowChrome_ ? windowChrome_->leadingInset : 0;
    const float brandOrigin = origin.x+inset;
    const ImVec2 a{brandOrigin+193,origin.y+height}, b{brandOrigin+204,origin.y+height},
                 c{brandOrigin+203,origin.y+1}, d{brandOrigin+216,origin.y};
    draw->PushClipRect(origin,{origin.x+size.x,origin.y+size.y},false);
    ImVec2 last = a;
    for (int i = 1; i <= 20; ++i) {
      const ImVec2 next = ImBezierCubicCalc(a,b,c,d,i/20.f);
      draw->AddQuadFilled({origin.x,next.y},next,last,{origin.x,last.y},ImGui::GetColorU32(colors.rail));
      last = next;
    }
    draw->AddBezierCubic(a,b,c,d,ImGui::GetColorU32(colors.rule),1);
    draw->PopClipRect();
    float brandX = inset+20;
    if (images_) {
      const auto logo = images_->internalLogoTexture();
      if (logo.id) {
        const auto logoSize = StudioDesign::fitLogo(logo.width,logo.height,28);
        ImGui::SetCursorPos({brandX,(size.y-logoSize.y)*.5f});
        ImGui::Image(logo.id,logoSize);
        brandX += logoSize.x + 8;
      }
    }
    ImGui::PushFont(StudioDesign::shellFont(StudioDesign::brandFont));
    ImGui::SetCursorPos({brandX,(size.y-ImGui::GetTextLineHeight())*.5f-2});
    ImGui::TextUnformatted("ImGui Studio");
    ImGui::PopFont();
    const bool integrated = windowChrome_ && windowChrome_->available;
    const bool nativeButtons = integrated && !windowChrome_->systemButtons;
    const float controlsX = size.x - (nativeButtons ? 3 * StudioDesign::systemButtonWidth : 0);
    const float pickerX = inset+226;
    ImGui::SetCursorPos({pickerX,(size.y-ImGui::GetFrameHeight())*.5f});
    const auto name = project_.name + (hasUnsavedChanges() ? " *" : "");
    const auto projectLabel = std::string(tr(StudioText::StudioProjectCaption)) + ": " + name;
    const float available = std::max(44.0f,controlsX-pickerX-32);
    const float picker = std::min(ImGui::CalcTextSize(projectLabel.c_str()).x + 32,
                                  std::min(300.0f,available));
    ImGui::SetNextItemWidth(picker);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0,0,0,0));
    if (beginStudioSelector("##WorkspaceProject",projectLabel.c_str())) {
      ImGui::TextUnformatted(name.c_str());
      ImGui::Separator();
      if (ImGui::Selectable(label(StudioText::WelcomeNew).c_str())) requestAction(PendingAction::New);
      if (ImGui::Selectable(label(StudioText::WelcomeOpen).c_str())) requestAction(PendingAction::Open);
      if (ImGui::Selectable(label(StudioText::SaveProject).c_str())) saveProject();
      ImGui::EndCombo();
    }
    ImGui::PopStyleColor();
    ImGui::SetItemTooltip("%s",projectLabel.c_str());
    if (windowChrome_) {
      windowChrome_->captionStart = ImGui::GetItemRectMax().x - origin.x + 4;
      windowChrome_->captionEnd = controlsX;
      windowChrome_->captionHeight = height;
    }
    if (nativeButtons) {
      ImGui::SetCursorPos({controlsX,0});
      const ImVec2 controlSize{StudioDesign::systemButtonWidth,height};
      if (studioIconButton("##WindowMinimize",StudioGlyph::Minimize,tr(StudioText::StudioMinimizeWindow),false,controlSize))
        windowChrome_->command = StudioWindowCommand::Minimize;
      ImGui::SetCursorPos({controlsX + StudioDesign::systemButtonWidth,0});
      const bool maximized = windowChrome_->maximized;
      if (windowChrome_->maximizeHovered)
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(
          windowChrome_->maximizePressed ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered));
      if (studioIconButton("##WindowMaximize",maximized ? StudioGlyph::Restore : StudioGlyph::Maximize,
          tr(maximized ? StudioText::StudioRestoreWindow : StudioText::StudioMaximizeWindow),false,controlSize,windowChrome_->maximizeHovered))
        windowChrome_->command = StudioWindowCommand::ToggleMaximize;
      if (windowChrome_->maximizeHovered) ImGui::PopStyleColor();
      const auto min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
      windowChrome_->maximizeMin = {min.x - origin.x,min.y - origin.y};
      windowChrome_->maximizeMax = {max.x - origin.x,max.y - origin.y};
      ImGui::SetCursorPos({controlsX + 2 * StudioDesign::systemButtonWidth,0});
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered,IM_COL32(191,43,53,255));
      if (studioIconButton("##WindowClose",StudioGlyph::Close,tr(StudioText::StudioCloseWindow),false,controlSize))
        windowChrome_->command = StudioWindowCommand::Close;
      ImGui::PopStyleColor();
    }

  }
  ImGui::End();
  ImGui::PopStyleVar();
}

void StudioApp::renderDesignerDevices(bool toolbar) {
  const auto& active = canvasDevice(project_);
  for (const auto& preset : canvasDevices) {
    if (toolbar && &preset != canvasDevices) ImGui::SameLine(0,4);
    const auto labelId = label(preset.text);
    const bool selected = &preset == &active;
    const bool clicked = toolbar
      ? studioIconButton(labelId.c_str()+labelId.find("###"), preset.glyph, tr(preset.text), selected)
      : ImGui::MenuItem(labelId.c_str(), nullptr, selected);
    if (!clicked) continue;
    if (preset.width) commitChange(withCanvasDevice(project_,preset,preset.width,preset.height));
    else {
      canvasDimensions_ = std::array{project_.canvas.width,project_.canvas.height};
      openCanvasDimensions_ = true;
      if (toolbar && ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) ImGui::CloseCurrentPopup();
    }
  }
}

void StudioApp::renderDesignerAlignment(bool toolbar) {
  const auto selection = resolveCanvasAlignment(project_, designRenderer_.report().items, selectedIds_);
  const char* reason = nullptr;
  switch (selection.issue) {
    case AlignmentIssue::TooFew: reason = tr(StudioText::AlignNeedsSelection); break;
    case AlignmentIssue::DifferentParents: reason = tr(StudioText::AlignNeedsSiblings); break;
    case AlignmentIssue::Incompatible: reason = tr(StudioText::AlignNeedsPositionable); break;
    case AlignmentIssue::None: break;
  }
  if (reason && !toolbar) ImGui::TextDisabled("%s", reason);
  for (const auto& action : alignActions) {
    if (toolbar && &action != alignActions) ImGui::SameLine(0,4);
    const auto id = label(action.text);
    ImGui::BeginDisabled(reason != nullptr);
    const bool clicked = toolbar
      ? studioIconButton(id.c_str()+id.find("###"), action.glyph, tr(action.text))
      : ImGui::MenuItem(id.c_str());
    ImGui::EndDisabled();
    if (toolbar && reason && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
      ImGui::SetTooltip("%s", reason);
    if (!clicked) continue;
    const auto edit = alignCanvasSelection(project_, selection, action.alignment, canvasScale());
    if (edit) commitChange(*edit.project);
    else if (!edit.error.empty()) fileStatus_ = edit.error;
    break;
  }
}

void StudioApp::renderCanvasDimensions() {
  if (!canvasDimensions_) return;
  const SecondaryDialogStyle style(appearance_);
  const auto title = label(StudioText::CanvasDimensions);
  if (std::exchange(openCanvasDimensions_,false)) ImGui::OpenPopup(title.c_str());
  sizeSecondaryModal(430.f);
  if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
  secondaryHeading(tr(StudioText::CanvasDimensions),StudioGlyph::Screen,appearance_);
  auto& [width,height] = *canvasDimensions_;
  ImGui::SetNextItemWidth(130);
  ImGui::InputInt(label(StudioText::Width).c_str(),&width);
  ImGui::SetNextItemWidth(130);
  ImGui::InputInt(label(StudioText::Height).c_str(),&height);
  const bool valid = width >= 64 && width <= 8192 && height >= 64 && height <= 8192;
  if (!valid) ImGui::TextWrapped("%s",tr(StudioText::CanvasDimensionRange));
  ImGui::BeginDisabled(!valid);
  const bool apply = dialogAction(label(StudioText::ApplyValues).c_str(),StudioGlyph::Check,appearance_,StudioDialogAction::Primary);
  ImGui::EndDisabled();
  ImGui::SameLine();
  const bool cancel = ImGui::Button(label(StudioText::Cancel).c_str()) || ImGui::IsKeyPressed(ImGuiKey_Escape);
  if (apply || cancel) {
    if (apply) commitChange(withCanvasDevice(project_,canvasDevices[3],width,height));
    canvasDimensions_.reset();
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
}

void StudioApp::renderPreviewCommands() {
  const bool hasCustomCode = customPreviewPath().has_value();
  const float resetWidth = ImGui::CalcTextSize(tr(StudioText::PreviewReset)).x + 43.f;
  const float customWidth = hasCustomCode ? ImGui::CalcTextSize(tr(StudioText::PreviewWithCode)).x + 51.f : 0.f;
  const bool labeled = resetWidth + customWidth <= ImGui::GetContentRegionAvail().x;
  const auto command = [this,labeled](StudioText text, StudioGlyph icon) {
    if (!labeled) {
      const auto id = label(text);
      return studioIconButton(id.c_str(),icon,tr(text));
    }
    const auto caption = label(text);
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign,{0,.5f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{32,4});
    const bool clicked = ImGui::Button(caption.c_str(),{ImGui::CalcTextSize(tr(text)).x+43,32});
    ImGui::PopStyleVar(2);
    const auto min = ImGui::GetItemRectMin();
    studioGlyph(icon,{min.x+8,min.y+6},20,ImGui::GetColorU32(ImGuiCol_Text));
    ImGui::SetItemTooltip("%s",tr(text));
    return clicked;
  };
  if (command(StudioText::PreviewReset,StudioGlyph::Refresh)) resetPreview();
  if (hasCustomCode) {
    ImGui::SameLine(0,8);
    ImGui::BeginDisabled(nativeBuild_.busy());
    if (command(StudioText::PreviewWithCode,StudioGlyph::Run)) startCombinedPreview();
    ImGui::EndDisabled();
  }
}

void StudioApp::renderWorkspaceChrome() {
  auto* viewport = ImGui::GetMainViewport();
  const bool full = viewport->Size.x >= 920 && viewport->Size.y >= 540;
  const bool wide = viewport->Size.x >= 1280;
  const bool designerContext = !ideOpen_ && !previewMode_;
  const bool designer = designerContext && !showWidgetStore_;
  const auto colors = shellColors(appearance_);
  const auto geometry = StudioDesign::shellGeometry(ideOpen_,false);
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::commandFont));
  if (showWidgetStore_) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{18,7});
    if (ImGui::BeginViewportSideBar("##StudioMarketActions",viewport,ImGuiDir_Up,geometry.actions,chromeBandFlags)) {
      paintShellBand(colors.actions,colors.rule);
      if (studioIconButton("##MarketFocusSearch",StudioGlyph::Search,tr(StudioText::StudioSearchExtensions)))
        storeFocusSearch_ = true;
      ImGui::SameLine(0,8);
      if (studioIconButton("##MarketVersions",StudioGlyph::Refresh,tr(StudioText::StudioUpdatesTitle),
          storePage_ == StorePage::Updates)) storePage_ = StorePage::Updates;
    }
    ImGui::End();
    ImGui::PopStyleVar();
  } else if (ideOpen_) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{wide ? 70.f : 8.f,8});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{wide ? 11.f : 4.f,4});
    if (ImGui::BeginViewportSideBar("##StudioIdeActions",viewport,ImGuiDir_Up,geometry.actions,chromeBandFlags)) {
      paintShellBand(colors.actions,colors.rule);
      renderCodeActions(true);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
  } else {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{wide ? 22.0f : 16.0f,7});
    if (ImGui::BeginViewportSideBar("##StudioActions",viewport,ImGuiDir_Up,geometry.actions,chromeBandFlags)) {
      paintShellBand(colors.actions,colors.rule);
      const float groupGap = wide ? 16.0f : 8.0f;
      const auto separator = [groupGap] {
        ImGui::SameLine(0,groupGap);
        const auto point = ImGui::GetCursorScreenPos();
        chromeRule({point.x,point.y+2},{point.x,point.y+28});
        ImGui::Dummy({1,30});
        ImGui::SameLine(0,groupGap);
      };
      if (studioIconButton("##QuickNew",StudioGlyph::New,tr(StudioText::WelcomeNew))) requestAction(PendingAction::New);
      ImGui::SameLine(0,groupGap);
      if (studioIconButton("##QuickOpen",StudioGlyph::Open,tr(StudioText::WelcomeOpen))) requestAction(PendingAction::Open);
      ImGui::SameLine(0,groupGap);
      if (wide) ImGui::SetCursorPosX(119);
      if (studioIconButton("##QuickSave",StudioGlyph::Save,tr(StudioText::SaveProject))) saveProject();
      separator();
      ImGui::BeginDisabled(past_.empty());
      if (wide) ImGui::SetCursorPosX(184);
      if (studioIconButton("##QuickUndo",StudioGlyph::Undo,tr(StudioText::Undo))) undo();
      ImGui::EndDisabled();
      ImGui::SameLine(0,groupGap);
      ImGui::BeginDisabled(future_.empty());
      if (wide) ImGui::SetCursorPosX(224);
      if (studioIconButton("##QuickRedo",StudioGlyph::Redo,tr(StudioText::Redo))) redo();
      ImGui::EndDisabled();
      separator();
      if (wide) ImGui::SetCursorPosX(293);
      if (studioIconButton("##QuickRun",StudioGlyph::Run,tr(StudioText::RunBuildOpen))) showBuildPanel_ = true;
      if (full) {
        if (wide) ImGui::SameLine(366);
        else separator();
        const auto target = buildTargetLabel(buildProfiles_.document().active().settings.target);
        const auto caption = std::string(tr(StudioText::BuildTarget)) + ": " + target;
        const auto visible = (ImGui::CalcTextSize(caption.c_str()).x <= 158 ? caption : std::string(target)) + "###ToolbarBuild";
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,1);
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign,{0,.5f});
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{30,4});
        if (ImGui::Button(visible.c_str(),{198,32})) showBuildPanel_ = true;
        ImGui::PopStyleVar(3);
        const auto pos = ImGui::GetItemRectMin();
        studioGlyph(StudioGlyph::Build,{pos.x+7,pos.y+6},20,ImGui::GetColorU32(ImGuiCol_Text));
        ImGui::SetItemTooltip("%s — %s",caption.c_str(),tr(StudioText::RunBuildOpen));
      }
      const bool canvasTools = designer && viewport->Size.x >= 1520;
      if (canvasTools) {
        separator();
        renderDesignerDevices(true);
      }
      if (designer && full) {
        separator();
        if (studioIconButton("##ToolbarPlacement",StudioGlyph::Placement,tr(StudioText::FreePosition),project_.canvas.freePlacement)) {
          auto next = project_;
          next.canvas.freePlacement = !next.canvas.freePlacement;
          commitChange(next);
        }
        ImGui::SameLine(0,8);
        bool& snap = project_.canvas.freePlacement ? snapFreeToGrid_ : snapToGrid_;
        if (studioIconButton("##ToolbarSnap",StudioGlyph::Snap,tr(StudioText::GridSnap),snap)) snap = !snap;
        ImGui::SameLine(0,8);
        if (studioIconButton("##ToolbarReset",StudioGlyph::Center,tr(StudioText::CanvasReset))) resetCanvasView();
      }
      if (canvasTools) {
        separator();
        renderDesignerAlignment(true);
      } else if (designer && !full) {
        ImGui::SameLine(0,6);
        if (studioIconButton("##DesignerLayoutActions",StudioGlyph::Screen,tr(StudioText::DesignerLayoutActions)))
          ImGui::OpenPopup("##DesignerLayoutActionsMenu");
        if (ImGui::BeginPopup("##DesignerLayoutActionsMenu")) {
          ImGui::SeparatorText(tr(StudioText::ProjectDevice));
          renderDesignerDevices(false);
          ImGui::SeparatorText(tr(StudioText::CanvasAlignment));
          renderDesignerAlignment(false);
          ImGui::EndPopup();
        }
      }
      if (previewMode_ && !showWidgetStore_) {
        separator();
        renderPreviewCommands();
      }
      if (!previewMode_) {
        const float rightSpace = full && viewport->Size.x >= 1150 ? 370.0f : designer && !full ? 183.f : 202.f;
        ImGui::SameLine(ImGui::GetWindowWidth() - rightSpace);
        ImGui::SetCursorPosY((geometry.actions - StudioDesign::zoomSelectorHeight) * .5f - 1);
        ImGui::SetNextItemWidth(full ? 102 : 94);
        const auto current = std::to_string(canvasZoomPercent_) + "%";
        const auto& style = ImGui::GetStyle();
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
          {style.FramePadding.x,(StudioDesign::zoomSelectorHeight - ImGui::GetFontSize()) * .5f});
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,StudioDesign::border);
        ImGui::PushStyleColor(ImGuiCol_Border,shellMix(colors.rule,colors.secondary,.10f));
        const bool zoomOpen = beginStudioSelector("##WorkspaceZoom",current.c_str());
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        if (zoomOpen) {
          for (int zoom=50; zoom<=150; zoom+=10) {
            const auto value = std::to_string(zoom) + "%";
            if (ImGui::Selectable(value.c_str(),canvasZoomPercent_ == zoom)) setCanvasZoom(zoom,{});
          }
          ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(canvasZoomPercent_ <= 50);
        if (wide) ImGui::SetCursorPos({ImGui::GetWindowWidth()-240,5});
        if (studioIconButton("##WorkspaceZoomOut",StudioGlyph::ZoomOut,tr(StudioText::ZoomOut))) setCanvasZoom(canvasZoomPercent_-10,{});
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(canvasZoomPercent_ >= 150);
        if (wide) ImGui::SetCursorPos({ImGui::GetWindowWidth()-201,5});
        if (studioIconButton("##WorkspaceZoomIn",StudioGlyph::ZoomIn,tr(StudioText::ZoomIn))) setCanvasZoom(canvasZoomPercent_+10,{});
        ImGui::EndDisabled();
      }
    }
    ImGui::End();
    ImGui::PopStyleVar();
  }
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{16,0});
  if (ImGui::BeginViewportSideBar("##StudioStatus",viewport,ImGuiDir_Down,
      full ? geometry.footer : 28.0f,chromeBandFlags)) {
    paintShellBand(colors.footer,colors.rule);
    const auto origin = ImGui::GetWindowPos();
    const auto size = ImGui::GetWindowSize();
    chromeRule(origin,{origin.x + size.x,origin.y});
    ImGui::PushFont(StudioDesign::shellFont(StudioDesign::statusFont));
    const bool ideStatus = ideOpen_ && !showWidgetStore_;
    ImGui::SetCursorPos({ideStatus ? 50.f : 44.f,(size.y-ImGui::GetTextLineHeight())*.5f-1});
    const bool error = !fileError_.empty() || nativeBuild_.phase() == BuildPhase::Failed;
    const bool busy = nativeBuild_.busy();
    const auto phase = nativeBuild_.phase();
    const char* status = !fileError_.empty() ? fileError_.c_str() :
      phase == BuildPhase::Idle ? tr(StudioText::StudioReady) : tr(buildStatusText(phase));
    const ImU32 color = error ? IM_COL32(239,98,104,255) : busy ? ImGui::GetColorU32(ImGuiCol_CheckMark) :
      IM_COL32(35,213,158,255);
    const ImVec2 mid{origin.x + (ideStatus ? 29.f : 24.f),origin.y + size.y * .5f};
    const bool checked = ideStatus && !error && !busy;
    ImGui::GetWindowDrawList()->AddCircleFilled(mid,checked ? 9.5f : 7.f,color);
    if (checked)
      studioGlyph(StudioGlyph::Check,{mid.x-8,mid.y-8},16,ImGui::GetColorU32(colors.title));
    const auto context = tr(ideOpen_ ? StudioText::Ide : previewMode_ ? StudioText::Preview : StudioText::Designer);
    const auto mode = showWidgetStore_ ? std::string(context)+" · "+tr(StudioText::WidgetStore) : std::string(context);
    const auto count = [&](DiagnosticSeverity severity) {
      const auto& diagnostics = nativeBuild_.diagnostics();
      return std::count_if(diagnostics.begin(),diagnostics.end(),[severity](const BuildDiagnostic& item) {
        return item.origin != DiagnosticOrigin::Generator && item.severity == severity;
      });
    };
    const auto metric = [&](StudioText key, DiagnosticSeverity severity) {
      const auto number = phase == BuildPhase::Idle ? std::string("—") : std::to_string(count(severity));
      return number + " " + tr(key);
    };
    std::vector<std::string> fields{std::string(tr(StudioText::ShellMode)) + ": " + mode};
    if (!showWidgetStore_)
      fields.push_back(std::string(tr(StudioText::BuildTarget)) + ": " +
        buildTargetLabel(buildProfiles_.document().active().settings.target));
    fields.push_back(std::string("ImGui: ") + ImGui::GetVersion());
    if (!showWidgetStore_) {
      fields.push_back(metric(StudioText::ShellWarnings,DiagnosticSeverity::Warning));
      fields.push_back(metric(StudioText::ShellErrors,DiagnosticSeverity::Error));
    }
    constexpr float diagnosticLead = StudioDesign::diagnosticIconSize + 6.f;
    float detailsWidth = 32.f * (fields.size()-1) + (ideStatus ? 2 * diagnosticLead : 0.f);
    for (const auto& field : fields) detailsWidth += ImGui::CalcTextSize(field.c_str()).x;
    const float start = size.x - 16 - detailsWidth;
    const bool overflow = start < 170;
    const auto shown = ellipsizeUtf8(status,overflow ? size.x-110 : start-56);
    ImGui::TextUnformatted(shown.c_str());
    ImGui::SetItemTooltip("%s",status);
    if (overflow) {
      ImGui::SameLine(size.x-58);
      if (studioGlyphButton("###StatusDetails",StudioGlyph::More,status,{40,0})) ImGui::OpenPopup("##BuildStatusDetails");
      if (ImGui::BeginPopup("##BuildStatusDetails")) {
        for (const auto& field : fields) ImGui::TextUnformatted(field.c_str());
        ImGui::TextUnformatted(tr(buildStatusText(phase)));
        ImGui::TextUnformatted("ImGui Studio " STUDIO_APP_VERSION);
        ImGui::EndPopup();
      }
    } else {
      float x = start;
      for (std::size_t i = 0; i < fields.size(); ++i) {
        if (ideStatus && i >= fields.size() - 2) {
          studioGlyph(i == fields.size() - 2 ? StudioGlyph::DiagnosticInfo : StudioGlyph::DiagnosticAlert,
            {origin.x+x,mid.y-StudioDesign::diagnosticIconSize*.5f},StudioDesign::diagnosticIconSize,
            ImGui::GetColorU32(colors.text));
          x += diagnosticLead;
        }
        ImGui::SameLine(x);
        ImGui::TextUnformatted(fields[i].c_str());
        ImGui::SetItemTooltip("%s · ImGui Studio %s",tr(buildStatusText(phase)),STUDIO_APP_VERSION);
        x += ImGui::GetItemRectSize().x+32;
        if (i + 1 < fields.size())
          chromeRule({origin.x+x-16,origin.y+size.y*.5f-10},{origin.x+x-16,origin.y+size.y*.5f+10});
      }
    }
    ImGui::PopFont();
  }
  ImGui::End();
  ImGui::PopStyleVar();

  if (full) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{(geometry.rail-geometry.railButton)*.5f,ideOpen_ ? 13.f : 14.f});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{8,StudioDesign::railGap});
    if (ImGui::BeginViewportSideBar("##StudioNavigation",viewport,ImGuiDir_Left,geometry.rail,chromeBandFlags)) {
      paintShellBand(colors.rail,colors.rule,true);
      const ImVec2 button{geometry.railButton,geometry.railButton};
      // Draw one selection from the view at the start of this frame.
      const bool marketplaceActive = showWidgetStore_;
      const auto activeTool = marketplaceActive ? DesignerRailTool::None : designerRailTool_;
      const auto panelToggle = [&](DesignerRailTool tool, const char* id, StudioGlyph glyph, StudioText text, bool& enabled) {
        const bool visible = enabled && !layout_.canvasOnly;
        if (studioIconButton(id,glyph,tr(text),activeTool == tool && visible,button)) {
          showWidgetStore_ = false;
          layout_.canvasOnly = false;
          enabled = activeTool != tool || !visible;
          designerRailTool_ = enabled ? tool : DesignerRailTool::None;
          layoutDirty_ = true;
        }
      };
      if (designerContext) {
        panelToggle(DesignerRailTool::Widgets,"##NavigateDesigner",StudioGlyph::Design,StudioText::Widgets,layout_.widgets);
        panelToggle(DesignerRailTool::Hierarchy,"##NavigateHierarchy",StudioGlyph::Layers,StudioText::Hierarchy,layout_.hierarchy);
        panelToggle(DesignerRailTool::Code,"##NavigateCode",StudioGlyph::Code,StudioText::GeneratedCode,layout_.code);
        const bool assistantActive = activeTool == DesignerRailTool::Assistant && showAssistant_;
        if (studioIconButton("##NavigateAssistant",StudioGlyph::News,tr(StudioText::Assistant),assistantActive,button)) {
          showAssistant_ = !assistantActive;
          designerRailTool_ = showAssistant_ ? DesignerRailTool::Assistant : DesignerRailTool::None;
          showWidgetStore_ = false;
        }
      } else if (studioIconButton("##NavigateIde",StudioGlyph::Design,
          tr(ideOpen_ ? StudioText::ProjectFiles : StudioText::Designer),ideOpen_ && !marketplaceActive,button)) {
        showWidgetStore_ = false;
        if (ideOpen_) ImGui::SetWindowFocus("##IdeWorkspace");
        else previewMode_ = false;
      }
      if (studioIconButton("##NavigateStore",StudioGlyph::Store,tr(StudioText::WidgetStore),marketplaceActive,button))
        showWidgetStore_ = !marketplaceActive;
      ImGui::SetCursorPosY(ImGui::GetWindowHeight()-button.y-12);
      if (studioIconButton("##NavigateSettings",StudioGlyph::Settings,tr(StudioText::WelcomeSettings),false,button))
        openNativeSettings();
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
  }
  ImGui::PopFont();
}

namespace {

enum class MarketKind { Widget, Extension, Font };

struct MarketEntry {
  const char* name;
  const char* author;
  const char* version;
  const char* url;
  const char* licenseUrl;
  StudioText description;
  StudioGlyph icon;
  MarketKind kind;
  bool integrated = false;
};

constexpr char marketCommunityUrl[] = "https://github.com/ocornut/imgui/wiki/Useful-Extensions";

// External entries link to the upstream source. Only a native adapter can enable installation.
constexpr MarketEntry marketEntries[]{
  {"imgui-knobs", "altschuler", KnobsSource::revision,
    "https://github.com/altschuler/imgui-knobs/tree/6b4b5923129c1e8fa4cd30f8c59439643d44f22f",
    "https://github.com/altschuler/imgui-knobs/blob/6b4b5923129c1e8fa4cd30f8c59439643d44f22f/LICENSE",
    StudioText::CatalogKnobDescription,StudioGlyph::Center,MarketKind::Widget,true},
  {"ImPlot", "Evan Pezent", "v0.17",
    "https://github.com/epezent/implot/tree/v0.17", "https://github.com/epezent/implot/blob/v0.17/LICENSE",
    StudioText::MarketPlotDescription,StudioGlyph::Chart,MarketKind::Extension},
  {"imnodes", "Johann Muszynski", "2d0c280",
    "https://github.com/Nelarius/imnodes/tree/2d0c280b07b2f62b120034811cc6e41251673961",
    "https://github.com/Nelarius/imnodes/blob/2d0c280b07b2f62b120034811cc6e41251673961/LICENSE.md",
    StudioText::MarketNodesDescription,StudioGlyph::Placement,MarketKind::Extension},
  {"ImGuiFileDialog", "Aiekick", "badc2be",
    "https://github.com/aiekick/ImGuiFileDialog/tree/badc2befb4083cdc3db335d7c9f2408dc25aeb03",
    "https://github.com/aiekick/ImGuiFileDialog/blob/badc2befb4083cdc3db335d7c9f2408dc25aeb03/LICENSE",
    StudioText::MarketFileDialogDescription,StudioGlyph::Folder,MarketKind::Extension},
  {"ImGuizmo", "Cedric Guillemet", "5b473bc",
    "https://github.com/CedricGuillemet/ImGuizmo/tree/5b473bc30438dc128520b90b688745bca85c4a91",
    "https://github.com/CedricGuillemet/ImGuizmo/blob/5b473bc30438dc128520b90b688745bca85c4a91/LICENSE",
    StudioText::MarketGizmoDescription,StudioGlyph::LibraryFile,MarketKind::Extension},
  {"imspinner", "Dalerank", "8a4e324",
    "https://github.com/dalerank/imspinner/tree/8a4e32433f4bfde358db761aec345823c342121c",
    "https://github.com/dalerank/imspinner/blob/8a4e32433f4bfde358db761aec345823c342121c/LICENSE.txt",
    StudioText::MarketSpinnerDescription,StudioGlyph::ClockStatus,MarketKind::Widget},
};

struct MarketFont {
  MarketEntry entry;
  const char* license;
  bool freeOfCharge, commercial, redistribute, embed;
  constexpr bool admitted() const {
    return freeOfCharge && commercial && redistribute && embed && license[0] && entry.licenseUrl[0];
  }
};

// Editorial admission requires reviewing the actual font release and its license.
constexpr MarketFont marketFonts[]{{
  {"Inter", "The Inter Project Authors", "4.1",
    "https://github.com/rsms/inter/releases/tag/v4.1", "https://github.com/rsms/inter/blob/v4.1/LICENSE.txt",
    StudioText::MarketInterDescription,StudioGlyph::LetterT,MarketKind::Font},
  "SIL Open Font License 1.1",true,true,true,true
},{
  {"IBM Plex Sans","IBM Corp.","2.0.0",
    "https://github.com/IBM/plex/tree/ba3013d72a8419a22c758cc51c44e04ac7ea565b/packages/plex-sans",
    "https://github.com/IBM/plex/blob/ba3013d72a8419a22c758cc51c44e04ac7ea565b/packages/plex-sans/LICENSE.txt",
    StudioText::MarketPlexDescription,StudioGlyph::LetterT,MarketKind::Font},
  "SIL Open Font License 1.1",true,true,true,true
}};

bool marketButton(const char* id, const char* caption, StudioGlyph icon, float width, float height, bool selected = false) {
  const auto& style = ImGui::GetStyle();
  const float iconSize = std::min(19.f,height-8.f);
  const float leading = iconSize + 17.f;
  const auto text = ellipsizeUtf8(caption,std::max(1.f,width-leading-8));
  const auto label = text + id;
  ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign,{0,.5f});
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{leading,style.FramePadding.y});
  if (selected) {
    ImGui::PushStyleColor(ImGuiCol_Button,style.Colors[ImGuiCol_HeaderActive]);
    ImGui::PushStyleColor(ImGuiCol_Text,studioCheckboxColors(style,true,false,false).mark);
  }
  const bool pressed = ImGui::Button(label.c_str(),{width,height});
  const auto p = ImGui::GetItemRectMin();
  if (ImGui::IsItemVisible())
    studioGlyph(icon,{p.x+8,p.y+(height-iconSize)*.5f},iconSize,ImGui::GetColorU32(ImGuiCol_Text));
  if (text != caption) ImGui::SetItemTooltip("%s",caption);
  if (selected) ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(2);
  return pressed;
}

bool libraryAction(const std::string& label, StudioGlyph icon, bool primary) {
  // Keep the translated label's stable ImGui ID for keyboard navigation and tests.
  const auto separator = label.rfind("###");
  const auto caption = label.substr(0,separator);
  const auto id = separator == std::string::npos ? std::string("###")+label : label.substr(separator);
  const float width = std::min(ImGui::GetContentRegionAvail().x,ImGui::CalcTextSize(caption.c_str()).x+44.f);
  return marketButton(id.c_str(),caption.c_str(),icon,std::max(width,1.f),32.f,primary);
}

void openMarketUrl(const char* url) {
  if (const auto open = ImGui::GetPlatformIO().Platform_OpenInShellFn)
    open(ImGui::GetCurrentContext(),url);
}

} // namespace

void StudioApp::openStoreLibrary(bool importWidget) {
  storeImportWidget_ = importWidget;
  storePage_ = StorePage::Library;
}

const ProjectFontAsset* StudioApp::activeProjectFont() {
  if (cachedProjectFontId_ != project_.projectFontId) {
    cachedProjectFontId_ = project_.projectFontId;
    cachedProjectFont_.reset();
    if (!cachedProjectFontId_.empty()) {
      try { cachedProjectFont_ = loadProjectFont(defaultStudioStateDirectory(),cachedProjectFontId_); }
      catch (const std::runtime_error&) { /* Use the default font if user storage is unavailable. */ }
    }
  }
  return cachedProjectFont_ ? &*cachedProjectFont_ : nullptr;
}

void StudioApp::openStoreFonts() {
  openProjectFonts();
  projectFontPanel_.open = false;
  projectFontPanel_.focus = false;
  storePage_ = StorePage::ImportedFonts;
}

void StudioApp::openProjectFonts() {
  auto& panel = projectFontPanel_;
  panel.open = true;
  panel.status.clear();
  panel.entries.clear();
  panel.focus = true;
  try {
    const auto state = defaultStudioStateDirectory();
    // Read each record once when opening the library. Keep only labels for the list.
    for (const auto& id : listProjectFontIds(state))
      if (const auto font = loadProjectFont(state,id))
        panel.entries.push_back({id,font->name,font->commercialRestricted,font->embeddingFlags,!font->catalogVersion.empty()});
  } catch (const std::exception& error) { panel.status = error.what(); }
  panel.selection = project_.projectFontId;
}

void StudioApp::renderProjectFonts() {
  auto& panel = projectFontPanel_;
  const auto title = label(StudioText::ProjectFonts);
  if (std::exchange(panel.focus,false)) ImGui::SetNextWindowFocus();
  const auto work = ImGui::GetMainViewport()->WorkSize;
  ImGui::SetNextWindowSize({std::max(320.f,std::min(660.f,work.x-16.f)),std::max(265.f,std::min(660.f,work.y-16.f))},
    ImGuiCond_FirstUseEver);
  const auto colors = workspacePanelColors(appearance_);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{16,12});
  ImGui::PushStyleColor(ImGuiCol_ResizeGrip,{0,0,0,0});
  ImGui::PushStyleColor(ImGuiCol_WindowBg,colors.bodyBottom);
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::bodyFont));
  if (ImGui::Begin(title.c_str(),&panel.open,ImGuiWindowFlags_NoCollapse))
    renderProjectFontContent();
  ImGui::End();
  ImGui::PopFont();
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar();
}

void StudioApp::renderProjectFontContent() {
  auto& panel = projectFontPanel_;
  const auto colors = workspacePanelColors(appearance_);
  ImGui::TextWrapped("%s",tr(StudioText::ProjectFontsLocalHint));
  const auto* active = activeProjectFont();
  ImGui::TextWrapped("%s · %s",tr(StudioText::ProjectFontsCurrent),
    active ? active->name.c_str() : tr(project_.projectFontId.empty() ? StudioText::ProjectFontDefault : StudioText::ProjectFontMissing));
  ImGui::PushStyleColor(ImGuiCol_ChildBg,colors.well);
  ImGui::PushStyleColor(ImGuiCol_Border,colors.outline);
  if (ImGui::BeginChild("##ImportedFontList",{0,101},ImGuiChildFlags_Borders)) {
    const auto section = [&](bool official, StudioText title) {
      if (!std::ranges::any_of(panel.entries,[&](const auto& entry) { return entry.official == official; })) return;
      ImGui::SeparatorText(tr(title));
      for (const auto& entry : panel.entries) {
        if (entry.official != official) continue;
        const auto item = entry.name + "###" + entry.id;
        if (ImGui::Selectable(item.c_str(),entry.id == panel.selection)) panel.selection = entry.id;
      }
    };
    if (panel.entries.empty()) ImGui::TextDisabled("%s",tr(StudioText::ProjectFontEmpty));
    section(true,StudioText::MarketSourceStudio);
    section(false,StudioText::ProjectFonts);
  }
  ImGui::EndChild();
  ImGui::PopStyleColor(2);
  const auto selectedEntry = std::find_if(panel.entries.begin(),panel.entries.end(),
    [&](const auto& entry) { return entry.id == panel.selection; });
  if (selectedEntry != panel.entries.end() && !selectedEntry->official) {
    ImGui::TextWrapped("%s",tr(selectedEntry->commercialRestricted ? StudioText::ProjectFontRestrictedWarning :
      selectedEntry->embeddingFlags ? StudioText::ProjectFontEmbeddingWarning : StudioText::ProjectFontUnverified));
  }
  ImGui::BeginDisabled(welcomeOpen_ || selectedEntry == panel.entries.end() || project_.projectFontId == panel.selection);
  if (libraryAction(label(StudioText::ProjectFontApply),StudioGlyph::Check,true)) {
    auto next = project_;
    next.projectFontId = panel.selection;
    commitChange(next);
  }
  if (welcomeOpen_ && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("%s",tr(StudioText::MarketOpenProjectFirst));
  ImGui::EndDisabled();
  const auto defaultLabel = label(StudioText::ProjectFontDefault);
  sameLineIfFits(defaultLabel.c_str(),ImGui::CalcTextSize(defaultLabel.c_str(),nullptr,true).x+44.f);
  ImGui::BeginDisabled(welcomeOpen_ || project_.projectFontId.empty());
  if (libraryAction(defaultLabel,StudioGlyph::Refresh)) {
    auto next = project_;
    next.projectFontId.clear();
    commitChange(next);
  }
  ImGui::EndDisabled();

  ImGui::SeparatorText(tr(StudioText::ProjectFontImport));
  const auto chooseFontFile = [&](StudioText caption,std::filesystem::path& path,std::vector<std::string> types) {
    auto value = pathToUtf8(path);
    nativePathField(label(caption).c_str(),tr(caption),tr(StudioText::Browse),tr(StudioText::PickerUnavailable),
      value,FilePickMode::Open,panel.status,std::move(types));
    if (value != pathToUtf8(path)) {
      path = pathFromUtf8(value);
      panel.confirmed = panel.distribute = panel.restricted = false;
    }
  };
  chooseFontFile(StudioText::ProjectFontChoose,panel.fontFile,{".ttf"});
  chooseFontFile(StudioText::ProjectFontChooseNotice,panel.noticeFile,{".txt",".md"});
  if (!panel.fontFile.empty()) ImGui::TextWrapped("%s",tr(StudioText::ProjectFontUnverified));
  studioCheckbox(label(StudioText::ProjectFontConsent).c_str(),&panel.confirmed);
  studioCheckbox(label(StudioText::ProjectFontRestricted).c_str(),&panel.restricted);
  if (panel.restricted) ImGui::TextWrapped("%s",tr(StudioText::ProjectFontRestrictedWarning));
  ImGui::BeginDisabled(panel.restricted || panel.noticeFile.empty());
  if (panel.restricted || panel.noticeFile.empty()) panel.distribute = false;
  studioCheckbox(label(StudioText::ProjectFontDistribution).c_str(),&panel.distribute);
  ImGui::EndDisabled();
  ImGui::BeginDisabled(panel.fontFile.empty() || !panel.confirmed);
  if (libraryAction(label(StudioText::ProjectFontImport),StudioGlyph::Download,true)) {
    try {
      const auto state = defaultStudioStateDirectory();
      auto bytes = readTextFile(panel.fontFile,projectFontByteLimit);
      auto notice = panel.noticeFile.empty() ? TextFileResult{} : readTextFile(panel.noticeFile,projectFontNoticeLimit);
      const auto flags = projectFontEmbeddingFlags(bytes.text);
      if (!bytes) panel.status = bytes.error;
      else if (!notice) panel.status = notice.error;
      else if (!flags) panel.status = tr(StudioText::ProjectFontFormatError);
      else if (panel.distribute && *flags != 0) {
        panel.distribute = false;
        panel.status = tr(StudioText::ProjectFontEmbeddingWarning);
      } else {
        const auto name = pathToUtf8(panel.fontFile.filename());
        ProjectFontAsset font{nextId("font"),name,std::move(bytes.text),std::move(notice.text),
          panel.distribute,panel.restricted,*flags};
        const auto saved = saveProjectFont(state,font);
        panel.status = saved ? tr(StudioText::ProjectFontImported) : saved.error;
        if (saved) {
          panel.entries.push_back({font.id,font.name,font.commercialRestricted,font.embeddingFlags});
          panel.selection = font.id;
          panel.fontFile.clear();
          panel.noticeFile.clear();
          panel.confirmed = panel.distribute = panel.restricted = false;
        }
      }
    } catch (const std::exception& error) { panel.status = error.what(); }
  }
  ImGui::EndDisabled();
  if (!panel.status.empty()) ImGui::TextWrapped("%s",panel.status.c_str());
}

void StudioApp::renderStoreBanner() {
  const auto colors = workspacePanelColors(appearance_);
  const auto accent = shellColors(appearance_).selected;
  const auto p = ImGui::GetCursorScreenPos();
  const auto width = ImGui::GetContentRegionAvail().x;
  const bool showArtwork = width >= 880.f;
  const bool wide = width >= 620.f;
  const bool splitTitle = width >= 1040.f;
  const auto height = wide ? StudioDesign::marketplaceBannerHeight : 86.f;
  const ImVec2 end{p.x+width,p.y+height};
  auto* draw = ImGui::GetWindowDrawList();
  const auto field = studioTint(colors.well,accent,.23f);
  drawStudioGradient(*draw,p,end,StudioDesign::panelRadius,colors.well,field,0,true);
  draw->AddRect(p,end,ImGui::GetColorU32(colors.outline),StudioDesign::panelRadius);
  const auto logo = images_ ? images_->internalLogoTexture() : NativeImageCache::Texture{};
  const float box = wide ? 61.f : 42.f;
  const auto size = StudioDesign::fitLogo(logo.width,logo.height,box);
  if (logo.id) {
    const ImVec2 lo{p.x+18+(box-size.x)*.5f,p.y+(height-size.y)*.5f};
    draw->AddImage(logo.id,lo,{lo.x+size.x,lo.y+size.y});
  }
  const float x = p.x + (logo.id ? 30.f+box : 18.f);
  draw->PushClipRect({p.x+2,p.y+2},{end.x-2,end.y-2},true);
  const auto textColor = ImGui::GetColorU32(ImGuiCol_Text);
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::brandFont));
  const auto headline = ellipsizeUtf8(tr(StudioText::MarketTitle),std::max(1.f,end.x-x-12));
  if (splitTitle) draw->AddText({x,p.y+16},textColor,"ImGui Studio");
  draw->AddText({x,p.y+(splitTitle ? 45.f : 18.f)},textColor,headline.c_str());
  ImGui::PopFont();
  const float artWidth = showArtwork ? 350.f : 0.f;
  const float copyX = splitTitle ? x+237.f : x;
  const auto subtitle = ellipsizeUtf8(tr(StudioText::MarketCatalogSummary),std::max(1.f,end.x-copyX-artWidth-12));
  if (splitTitle) {
    draw->AddLine({copyX-20,p.y+22},{copyX-20,end.y-22},ImGui::GetColorU32(studioTint(colors.rim,accent,.62f)));
    ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
    draw->AddText({copyX,p.y+28},textColor,subtitle.c_str());
    ImGui::PopFont();
    const auto help = ellipsizeUtf8(tr(StudioText::MarketBannerHint),std::max(1.f,end.x-copyX-artWidth-12));
    draw->AddText({copyX,p.y+54},ImGui::GetColorU32(ImGuiCol_TextDisabled),help.c_str());
  } else draw->AddText({copyX,p.y+51},ImGui::GetColorU32(ImGuiCol_TextDisabled),subtitle.c_str());
  if (showArtwork) {
    const float left = end.x-artWidth;
    for (int i=0;i<4;++i) {
      const ImVec2 a{left-110+i*14.f,end.y-5+i*6.f};
      const ImVec2 b{end.x-30,p.y+3+i*15.f};
      auto glint = accent;
      glint.w = .16f+static_cast<float>(i)*.05f;
      draw->AddBezierCubic(a,{left+58,end.y-19+i*6.f},{end.x-160,end.y-8+i*4.f},b,ImGui::GetColorU32(glint),2.f);
    }
    constexpr StudioGlyph artwork[]{StudioGlyph::Code,StudioGlyph::LibraryFile,StudioGlyph::LetterT,StudioGlyph::Store};
    for (int i=0;i<4;++i) {
      const float x0 = left + i*74.f;
      const float y = p.y + (i%2 == 0 ? 24.f : 30.f);
      const ImVec2 a{x0+10,y}, b{x0+68,y-6}, c{x0+58,y+51}, d{x0,y+56};
      const auto paint = studioTint(colors.headerTop,accent,.32f+.12f*static_cast<float>(i));
      draw->AddQuadFilled(a,b,c,d,ImGui::GetColorU32(paint));
      draw->AddQuad(a,b,c,d,ImGui::GetColorU32(studioTint(colors.rim,accent,.62f)),1.2f);
      studioGlyph(artwork[i],{x0+17,y+8},33.f,textColor,draw);
    }
  }
  draw->PopClipRect();
  ImGui::Dummy({width,height});
}

void StudioApp::renderWidgetStore() {
  const auto* viewport = ImGui::GetMainViewport();
  if (!std::exchange(storeCheckedCommunity_,true)) marketplace_.checkCommunity();
  ImGui::SetNextWindowPos(viewport->WorkPos);
  ImGui::SetNextWindowSize(viewport->WorkSize);
  const auto colors = workspacePanelColors(appearance_);
  const auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse;
  ImGui::PushStyleColor(ImGuiCol_WindowBg,workspaceColor());
  ImGui::PushStyleColor(ImGuiCol_ChildBg,colors.well);
  ImGui::PushStyleColor(ImGuiCol_Border,colors.outline);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,StudioDesign::panelRadius);
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::bodyFont));
  if (ImGui::Begin(label(StudioText::WidgetStore).c_str(),nullptr,flags)) {
    const bool sidebar = ImGui::GetContentRegionAvail().x >= StudioDesign::marketplaceSidebarMinWidth;
    const auto search = [&] {
      ImGui::SetNextItemWidth(std::min(325.f,ImGui::GetContentRegionAvail().x));
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{29.f,6.f});
      if (std::exchange(storeFocusSearch_,false)) ImGui::SetKeyboardFocusHere();
      ImGui::InputTextWithHint("##StoreSearch",tr(StudioText::StudioSearchExtensions),&storeSearch_);
      ImGui::PopStyleVar();
      const auto pos = ImGui::GetItemRectMin();
      if (ImGui::IsItemVisible())
        studioGlyph(StudioGlyph::Search,{pos.x+7,pos.y+(ImGui::GetItemRectSize().y-16.f)*.5f},
          16.f,ImGui::GetColorU32(ImGuiCol_TextDisabled));
    };
    const auto anySearch = !storeSearch_.empty();
    if (sidebar) {
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{14,12});
      if (ImGui::BeginChild("##MarketSidebar",{StudioDesign::marketplaceSidebar,0},ImGuiChildFlags_Borders)) {
        ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
        ImGui::TextUnformatted(tr(StudioText::MarketExtensions));
        ImGui::PopFont();
        ImGui::Spacing();
        search();
        ImGui::Spacing();
        const auto width = ImGui::GetContentRegionAvail().x;
        if (marketButton("###MarketHome",tr(StudioText::MarketTitle),StudioGlyph::Store,width,40,
            storePage_ == StorePage::All || storePage_ == StorePage::Widgets ||
            storePage_ == StorePage::Extensions || storePage_ == StorePage::Fonts)) storePage_ = StorePage::All;
        if (marketButton("###MarketInstalledSide",tr(StudioText::ExtensionsInstalled),StudioGlyph::Check,width,35,
            storePage_ == StorePage::Installed)) storePage_ = StorePage::Installed;
        if (marketButton("###MarketLibrary",tr(StudioText::Library),StudioGlyph::Folder,width,35,
            storePage_ == StorePage::Library)) openStoreLibrary(false);
        ImGui::Spacing();
        if (studioSectionHeader(label(StudioText::MarketCategories).c_str(),ImGuiTreeNodeFlags_DefaultOpen)) {
        StudioIndent indent;
        const auto count = [&](const char* id, StorePage page, StudioText key, StudioGlyph icon, int total) {
          const auto caption = std::string(tr(key))+"  "+std::to_string(total);
          if (marketButton(id,caption.c_str(),icon,ImGui::GetContentRegionAvail().x,33.f,storePage_ == page))
            storePage_ = page;
        };
        const auto countKind = [&](MarketKind kind) {
          return static_cast<int>(std::ranges::count_if(marketEntries,[&](const MarketEntry& entry) {
            return entry.kind == kind && marketplace_.includes(entry.integrated
              ? MarketplaceSource::Studio : MarketplaceSource::Community);
          }));
        };
        const auto fonts = marketplace_.includes(MarketplaceSource::Studio) ?
          static_cast<int>(std::ranges::count_if(marketFonts,[](const MarketFont& font) { return font.admitted(); })) : 0;
        count("###CategoryWidgets",StorePage::Widgets,StudioText::Widgets,StudioGlyph::LibraryFile,countKind(MarketKind::Widget));
        count("###CategoryExtensions",StorePage::Extensions,StudioText::MarketExtensions,StudioGlyph::Store,countKind(MarketKind::Extension));
        count("###CategoryFonts",StorePage::Fonts,StudioText::MarketFonts,StudioGlyph::LetterT,fonts);
        }
        ImGui::Spacing();
        if (studioSectionHeader(label(StudioText::MarketSources).c_str(),ImGuiTreeNodeFlags_DefaultOpen))
          renderMarketSources();
      }
      ImGui::EndChild();
      ImGui::PopStyleVar();
      ImGui::SameLine(0,0);
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{20,8});
    if (ImGui::BeginChild("##MarketContent",{0,0},ImGuiChildFlags_Borders)) {
      ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
      {
        const auto accent = shellColors(appearance_).selected;
        const auto text = studioCheckboxColors(ImGui::GetStyle(),true,false,false).mark;
        const float headerWidth = ImGui::GetContentRegionAvail().x;
        const float closeEdge = 30.f;
        if (ImGui::BeginChild("##MarketWorkspaceTab",{std::max(1.f,headerWidth-closeEdge-8.f),32.f},
              ImGuiChildFlags_None,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::PushStyleColor(ImGuiCol_TabSelected,accent);
        ImGui::PushStyleColor(ImGuiCol_TabHovered,studioTint(accent,colors.rim,.22f));
        ImGui::PushStyleColor(ImGuiCol_Text,text);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{11,5});
        if (ImGui::BeginTabBar("##MarketWorkspaceTabs",ImGuiTabBarFlags_AutoSelectNewTabs)) {
          if (ImGui::BeginTabItem(label(StudioText::WidgetStore).c_str())) ImGui::EndTabItem();
          ImGui::EndTabBar();
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        }
        ImGui::EndChild();
        ImGui::SameLine(0,8);
        if (studioGlyphButton("###CloseMarketplace",StudioGlyph::Close,tr(StudioText::StudioCloseWindow),{closeEdge,30.f}))
          showWidgetStore_ = false;
      }
      ImGui::PopFont();
      renderStoreBanner();

      const float lineWidth = ImGui::GetContentRegionAvail().x;
      const auto rowStart = ImGui::GetCursorScreenPos().x;
      const auto place = [&rowStart](float width) {
        if (ImGui::GetItemRectMin().x >= rowStart &&
            ImGui::GetItemRectMax().x+ImGui::GetStyle().ItemSpacing.x+width <= ImGui::GetWindowPos().x+ImGui::GetWindowContentRegionMax().x)
          ImGui::SameLine();
      };
      const auto tab = [&](StorePage page, StudioText key, StudioGlyph icon, const char* id, bool first) {
        const auto text = tr(key);
        const float width = std::min(lineWidth,ImGui::CalcTextSize(text).x+48.f);
        if (!first) place(width);
        if (marketButton(id,text,icon,width,37,storePage_ == page)) storePage_ = page;
      };
      tab(StorePage::All,StudioText::MarketAll,StudioGlyph::Design,"###MarketAll",true);
      tab(StorePage::Widgets,StudioText::Widgets,StudioGlyph::LibraryFile,"###MarketWidgets",false);
      tab(StorePage::Extensions,StudioText::MarketExtensions,StudioGlyph::Store,"###MarketExtensions",false);
      tab(StorePage::Fonts,StudioText::MarketFonts,StudioGlyph::LetterT,"###MarketFonts",false);
      if (!sidebar) {
        tab(StorePage::Installed,StudioText::ExtensionsInstalled,StudioGlyph::Check,"###MarketInstalled",false);
        tab(StorePage::Library,StudioText::Library,StudioGlyph::Folder,"###MarketLibrary",false);
      }
      tab(StorePage::Updates,StudioText::StudioUpdatesTitle,StudioGlyph::Refresh,"###MarketUpdates",false);
      const float addWidth = std::min(lineWidth,ImGui::CalcTextSize(tr(StudioText::MarketAddContent)).x+48.f);
      place(addWidth);
      if (marketButton("###MarketAdd",tr(StudioText::MarketAddContent),StudioGlyph::Plus,addWidth,37))
        ImGui::OpenPopup("##MarketActions");
      if (ImGui::BeginPopup("##MarketActions")) {
        if (ImGui::MenuItem(label(StudioText::MarketImportWidget).c_str())) openStoreLibrary(true);
        if (ImGui::MenuItem(label(StudioText::ProjectFonts).c_str())) openStoreFonts();
        if (ImGui::MenuItem(label(StudioText::MarketManageSources).c_str())) storePage_ = StorePage::Sources;
        if (ImGui::MenuItem(label(StudioText::MarketCommunity).c_str())) openMarketUrl(marketCommunityUrl);
        ImGui::EndPopup();
      }

      if (!sidebar) {
        search();
        if (studioSectionHeader(label(StudioText::MarketSources).c_str())) renderMarketSources();
      }
      if (storePage_ == StorePage::Fonts) {
        const auto imported = label(StudioText::ProjectFonts);
        if (marketButton("###ProjectFonts",tr(StudioText::ProjectFonts),StudioGlyph::Folder,
            std::min(lineWidth,ImGui::CalcTextSize(imported.c_str(),nullptr,true).x+48.f),34.f)) openStoreFonts();
      } else if (storePage_ == StorePage::All || storePage_ == StorePage::Widgets || storePage_ == StorePage::Extensions) {
        const auto text = tr(StudioText::MarketNativeOnly);
        studioCheckbox(label(StudioText::MarketNativeOnly).c_str(),&storeNativeOnly_);
        if (ImGui::CalcTextSize(text).x+260.f < lineWidth) ImGui::SameLine(0,16);
        ImGui::SetNextItemWidth(std::min(198.f,lineWidth));
        if (beginStudioSelector("##MarketOrder",tr(storeSortByName_ ? StudioText::MarketNameOrder : StudioText::MarketRecommended))) {
          if (ImGui::Selectable(label(StudioText::MarketRecommended).c_str(),!storeSortByName_)) storeSortByName_ = false;
          if (ImGui::Selectable(label(StudioText::MarketNameOrder).c_str(),storeSortByName_)) storeSortByName_ = true;
          ImGui::EndCombo();
        }
      }
      if (anySearch) {
        place(ImGui::CalcTextSize(tr(StudioText::MarketClearSearch)).x+36);
        if (studioGlyphButton("###MarketClear",StudioGlyph::Close,tr(StudioText::MarketClearSearch),{30,ImGui::GetFrameHeight()}))
          storeSearch_.clear();
      }
      ImGui::Dummy({0,10});
      if (!marketplace_.error().empty()) ImGui::TextWrapped("%s",marketplace_.error().c_str());
#ifdef STUDIO_ISEP_LOCAL
      renderLocalIsep();
      if (ImGui::Button(label(StudioText::IsepAuthoring).c_str())) showIsepAuthoring_=true;
#endif
      if (storePage_ == StorePage::Library) renderWidgetLibraryContent();
      else if (storePage_ == StorePage::ImportedFonts) renderProjectFontContent();
      else if (storePage_ == StorePage::Updates) renderMarketUpdates();
      else if (storePage_ == StorePage::Sources) renderRepositoryManager();
      else renderExtensionCatalog();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
  }
  ImGui::End();
  ImGui::PopFont();
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(3);
}


void StudioApp::renderMarketSources() {
  using Connection = StudioMarketplace::Connection;
  const auto row = [&](MarketplaceSource source, StudioGlyph glyph, StudioText title,
                       const char* location, StudioGlyph statusGlyph, StudioText status, ImVec4 tint, bool busy = false) {
    ImGui::PushID(static_cast<int>(source));
    bool enabled = marketplace_.includes(source);
    if (studioCheckbox("##IncludeSource",&enabled)) marketplace_.setIncluded(source,enabled);
    ImGui::SetItemTooltip("%s",tr(title));
    ImGui::SameLine(0,9);
    const auto position = ImGui::GetCursorScreenPos();
    studioGlyph(glyph,{position.x,position.y+3},StudioDesign::designIconSize,ImGui::GetColorU32(ImGuiCol_Text));
    ImGui::Dummy({StudioDesign::designIconSize,StudioDesign::designIconSize});
    ImGui::SameLine(0,8);
    const auto line = ImGui::GetCursorScreenPos();
    const auto room = ImGui::GetContentRegionAvail().x;
    const auto name = ellipsizeUtf8(tr(title),std::max(1.f,room-27.f));
    ImGui::TextUnformatted(name.c_str());
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",tr(title));
    const ImVec2 statusPosition{line.x+room-18.f,line.y+2.f};
    const auto ink = ImGui::GetColorU32(tint);
    if (busy) studioBusyGlyph(statusPosition,16.f,ink);
    else studioGlyph(statusGlyph,statusPosition,16.f,ink);
    if (ImGui::IsMouseHoveringRect({line.x+room-24.f,line.y},{line.x+room,line.y+22.f}))
      ImGui::SetTooltip("%s",tr(status));
    ImGui::SetCursorPosX(line.x-ImGui::GetWindowPos().x+ImGui::GetScrollX());
    const auto caption = ellipsizeUtf8(location,std::max(1.f,room));
    ImGui::TextDisabled("%s",caption.c_str());
    ImGui::SetItemTooltip("%s",location);
    ImGui::Spacing();
    ImGui::PopID();
  };

  const auto colors = studioStatusColors(appearance_);
  row(MarketplaceSource::Studio,StudioGlyph::Store,StudioText::MarketSourceStudio,
    tr(StudioText::MarketSourceLocal),StudioGlyph::LibraryFile,StudioText::MarketLocalAvailable,colors.neutral);

  const auto status = marketplace_.communityConnection();
  const bool failed = status == Connection::InvalidListing || status == Connection::Unreachable;
  const bool busy = status == Connection::Checking;
  const auto glyph = status == Connection::Reachable ? StudioGlyph::Check :
    failed ? StudioGlyph::DiagnosticAlert : StudioGlyph::DiagnosticInfo;
  const auto message = !catalogHttpAvailable() ? StudioText::MarketNetworkDisabled :
    status == Connection::Reachable ? StudioText::MarketListingVerified :
    status == Connection::InvalidListing ? StudioText::MarketListingInvalid :
    status == Connection::Unreachable ? StudioText::MarketConnectionFailed :
    busy ? StudioText::MarketConnectionChecking : StudioText::MarketConnectionUnknown;
  const auto tint = status == Connection::Reachable ? colors.success :
    failed ? colors.error : busy ? colors.busy : colors.neutral;
  row(MarketplaceSource::Community,StudioGlyph::People,StudioText::MarketSourceCommunity,
    "github.com/ocornut/imgui",glyph,message,tint,busy);
  ImGui::BeginDisabled(!catalogHttpAvailable() || status == Connection::Checking);
  const auto check = tr(StudioText::MarketCheckSources);
  if (marketButton("###MarketCheckSources",check,StudioGlyph::Refresh,
      std::min(ImGui::GetContentRegionAvail().x,ImGui::CalcTextSize(check).x+44.f),33.f))
    marketplace_.checkCommunity();
  ImGui::EndDisabled();
  if (libraryAction(label(StudioText::MarketManageSources),StudioGlyph::Folder))
    storePage_ = StorePage::Sources;
}

void StudioApp::renderRepositoryManager() {
  using Result = StudioMarketplace::SourceResult;
  using Connection = StudioMarketplace::Connection;
  ImGui::SeparatorText(tr(StudioText::MarketManageSources));
  ImGui::TextWrapped("%s",tr(StudioText::MarketRepositoryHint));
  ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x,480.f));
  ImGui::InputTextWithHint("##RepositoryUrl","https://github.com/owner/repository",&repositoryUrl_);
  const auto add = label(StudioText::MarketAddRepository);
  sameLineIfFits(add.c_str(),ImGui::CalcTextSize(add.c_str(),nullptr,true).x+44.f);
  ImGui::BeginDisabled(repositoryUrl_.empty());
  if (libraryAction(add,StudioGlyph::Plus,true)) {
    switch (marketplace_.addRepository(repositoryUrl_)) {
      case Result::Saved:
        repositoryUrl_.clear();
        repositoryNotice_.reset();
        break;
      case Result::InvalidUrl: repositoryNotice_ = StudioText::MarketRepositoryInvalid; break;
      case Result::Duplicate: repositoryNotice_ = StudioText::MarketRepositoryDuplicate; break;
      case Result::Full: repositoryNotice_ = StudioText::MarketRepositoryLimit; break;
      case Result::StorageError: repositoryNotice_ = StudioText::MarketRepositorySaveFailed; break;
    }
  }
  ImGui::EndDisabled();
  if (repositoryNotice_) ImGui::TextWrapped("%s",tr(*repositoryNotice_));
  if (marketplace_.repositories().empty()) ImGui::TextDisabled("%s",tr(StudioText::MarketRepositoryEmpty));
  if (!catalogHttpAvailable()) ImGui::TextWrapped("%s",tr(StudioText::MarketNetworkDisabled));
  std::string removed;
  for (const auto& repo : marketplace_.repositories()) {
    ImGui::PushID(repo.slug.c_str());
    const auto connection = repo.connection;
    const auto colors = studioStatusColors(appearance_);
    const auto title = ellipsizeUtf8(repo.slug,ImGui::GetContentRegionAvail().x);
    ImGui::SeparatorText(title.c_str());
    ImGui::SetItemTooltip("%s",repo.slug.c_str());
    const auto message = connection == Connection::Reachable ? StudioText::MarketConnectionOk :
      connection == Connection::Checking ? StudioText::MarketConnectionChecking :
      connection == Connection::InvalidListing ? StudioText::MarketRepositoryUnavailable :
      connection == Connection::Unreachable ? StudioText::MarketConnectionFailed : StudioText::MarketConnectionUnknown;
    const auto tint = connection == Connection::Reachable ? colors.success :
      connection == Connection::Checking ? colors.busy :
      connection == Connection::Unknown ? colors.neutral : colors.error;
    ImGui::PushStyleColor(ImGuiCol_Text,tint);
    ImGui::TextWrapped("%s",tr(message));
    ImGui::PopStyleColor();
    if (libraryAction(label(StudioText::Open),StudioGlyph::Folder))
      openMarketUrl(("https://github.com/"+repo.slug).c_str());
    const auto check = label(StudioText::MarketCheckSources);
    sameLineIfFits(check.c_str(),ImGui::CalcTextSize(check.c_str(),nullptr,true).x+44.f);
    ImGui::BeginDisabled(!catalogHttpAvailable() || marketplace_.checkingRepository());
    if (libraryAction(check,StudioGlyph::Refresh)) marketplace_.checkRepository(repo.slug);
    ImGui::EndDisabled();
    const auto remove = label(StudioText::MarketRemoveRepository);
    sameLineIfFits(remove.c_str(),ImGui::CalcTextSize(remove.c_str(),nullptr,true).x+44.f);
    if (libraryAction(remove,StudioGlyph::Trash)) removed = repo.slug;
    ImGui::PopID();
  }
  if (!removed.empty())
    repositoryNotice_ = marketplace_.removeRepository(removed)
      ? std::nullopt : std::optional{StudioText::MarketRepositorySaveFailed};
}

void StudioApp::renderMarketUpdates() {
  ImGui::TextWrapped("%s",tr(StudioText::MarketVersionsHint));
  ImGui::BeginDisabled(!catalogHttpAvailable() || marketplace_.checkingUpdates());
  if (marketButton("###CheckContentVersions",tr(StudioText::MarketCheckContent),StudioGlyph::Refresh,
      std::min(ImGui::GetContentRegionAvail().x,254.f),37.f))
    marketplace_.checkUpdates(extensions_->installed());
  ImGui::EndDisabled();
  if (marketplace_.checkingUpdates()) ImGui::TextDisabled("%s",tr(StudioText::MarketConnectionChecking));
  if (!catalogHttpAvailable()) ImGui::TextWrapped("%s",tr(StudioText::CatalogOffline));

  const auto& versions = marketplace_.upstreamVersions();
  bool any = false;
  const auto entry = [&](const char* name, std::string_view current, const std::string& upstream,
                         const char* approved) {
    any = true;
    ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
    ImGui::TextUnformatted(name);
    ImGui::PopFont();
    ImGui::TextWrapped("%s · %.*s",tr(StudioText::MarketInstalledRelease),static_cast<int>(current.size()),current.data());
    ImGui::TextWrapped("%s · %s",tr(StudioText::MarketApprovedRelease),approved);
    if (!marketplace_.checkedUpdates()) return;
    if (upstream.empty()) {
      ImGui::TextWrapped("%s",tr(StudioText::MarketConnectionFailed));
      return;
    }
    ImGui::TextWrapped("%s · %s",tr(StudioText::MarketUpstreamRelease),upstream.c_str());
    std::string_view upstreamTag = upstream;
    if (upstreamTag.starts_with('v')) upstreamTag.remove_prefix(1);
    if (upstreamTag != approved) ImGui::TextWrapped("%s",tr(StudioText::MarketUpstreamPending));
  };
  if (extensions_->installed())
    entry("imgui-knobs",KnobsSource::revision,versions[0],KnobsSource::revision);
  for (const auto& face : marketplaceTypefaces())
    if (marketplace_.installed(face.id)) {
      ImGui::Spacing();
      entry((std::string(face.family)+" · "+face.style).c_str(),marketplace_.installedVersion(face),
        versions[std::string_view(face.family) == "Inter" ? 1 : 2],face.release);
      if (marketplace_.updateAvailable(face) &&
          ImGui::Button(label(StudioText::ExtensionsInstalled).c_str())) storePage_ = StorePage::Installed;
    }
  if (!any) ImGui::TextDisabled("%s",tr(StudioText::StudioNoExtensions));
}

void StudioApp::renderMarketTypeface(const char* family, bool installedOnly) {
  auto& chosen = marketFontChoices_[family];
  std::vector<const MarketplaceTypeface*> faces;
  for (const auto& face : marketplaceTypefaces())
    if (std::string_view(face.family) == family && (!installedOnly || marketplace_.installed(face.id)))
      faces.push_back(&face);
  if (faces.empty()) return;
  const auto selected = std::ranges::find_if(faces,[&](const auto* face) { return chosen == face->id; });
  const auto* current = selected == faces.end() ? faces.front() : *selected;
  const auto style = [&](const MarketplaceTypeface& face) {
    std::string_view value = face.style;
    return tr(value == "Bold" ? StudioText::MarketFontBold :
      value == "Italic" ? StudioText::MarketFontItalic : StudioText::MarketFontRegular);
  };
  ImGui::TextUnformatted(tr(StudioText::MarketFontStyle));
  ImGui::SetNextItemWidth(std::min(175.f,ImGui::GetContentRegionAvail().x));
  if (beginStudioSelector("##MarketFontVariant",style(*current))) {
    for (const auto* face : faces)
      if (ImGui::Selectable(style(*face),face == current)) chosen = face->id;
    ImGui::EndCombo();
  }
  ImGui::PushID(current->id);
  const bool installed = marketplace_.installed(current->id);
  const bool available = marketplace_.updateAvailable(*current);
  if (installed)
    ImGui::TextWrapped("%s · %s",tr(StudioText::MarketInstalledRelease),marketplace_.installedVersion(*current).c_str());

  const auto* sample = marketplace_.sample();
  constexpr char sampleText[] = "Aa Bb Cc · 0123456789";
  if (sample && sample->id == current->id) {
    auto* face = StudioDesign::shellFont(StudioDesign::marketplaceFont);
    if (std::string_view(face->GetDebugName()) == StudioDesign::marketplaceFont) {
      ImGui::PushFont(face);
      ImGui::TextWrapped("%s",sampleText);
      ImGui::PopFont();
    }
  }
  const auto action = [&](const char* key, StudioText message, StudioGlyph icon, bool primary = false) {
    const auto text = tr(message);
    return marketButton(key,text,icon,std::min(ImGui::GetContentRegionAvail().x,
      ImGui::CalcTextSize(text).x+48.f),34.f,primary);
  };

  if (marketplace_.busy() && marketplace_.downloadId() == current->id) {
    ImGui::TextWrapped("%s",tr(StudioText::CatalogDownloading));
    if (action("###FontDownloadCancel",StudioText::Cancel,StudioGlyph::Close)) marketplace_.cancelDownload();
  } else {
    ImGui::BeginDisabled(marketplace_.busy() || (!installed && !marketplace_.canDownload()));
    if (action("###MarketPreviewFont",StudioText::MarketFontPreview,StudioGlyph::LetterT))
      marketplace_.download(*current,false);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!marketplace_.canDownload());
    if (!installed) {
      if (action("###MarketInstallFont",StudioText::MarketInstallFont,StudioGlyph::Download,true))
        marketplace_.download(*current,true);
    } else if (available && action("###MarketUpdateFont",StudioText::MarketUpdateFont,StudioGlyph::Refresh,true)) {
      ImGui::OpenPopup("##ConfirmFontChange");
    }
    ImGui::EndDisabled();
    if (installed) {
      if (action("###MarketRemoveFont",StudioText::MarketRemoveFont,StudioGlyph::Trash))
        ImGui::OpenPopup("##ConfirmFontRemove");
      const auto confirm = [&](const char* popup, StudioText text, bool remove) {
        const SecondaryDialogStyle dialog(appearance_);
        if (ImGui::BeginPopup(popup)) {
          secondaryHeading(tr(text),remove ? StudioGlyph::DiagnosticAlert : StudioGlyph::Refresh,appearance_);
          ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+std::min(310.f,ImGui::GetMainViewport()->Size.x-40.f));
          ImGui::TextWrapped("%s",tr(StudioText::MarketFontChanged));
          ImGui::PopTextWrapPos();
          if (dialogAction(label(StudioText::Cancel).c_str(),StudioGlyph::Close,appearance_))
            ImGui::CloseCurrentPopup();
          ImGui::SameLine();
          if (dialogAction(label(text).c_str(),remove ? StudioGlyph::Trash : StudioGlyph::Refresh,appearance_,
              remove ? StudioDialogAction::Destructive : StudioDialogAction::Primary)) {
            if (remove) marketplace_.remove(*current);
            else marketplace_.download(*current,true);
            ImGui::CloseCurrentPopup();
          }
          ImGui::EndPopup();
        }
      };
      confirm("##ConfirmFontRemove",StudioText::MarketRemoveFont,true);
      confirm("##ConfirmFontChange",StudioText::MarketUpdateFont,false);
    }
  }
  ImGui::PopID();
}

void StudioApp::renderExtensionCatalog() {
  const auto colors = workspacePanelColors(appearance_);
  const auto search = studioSearchText(storeSearch_);
  const auto matches = [&](const MarketEntry& entry) {
    return search.empty() || studioSearchText(entry.name).find(search) != std::string::npos ||
      studioSearchText(entry.author).find(search) != std::string::npos ||
      studioSearchText(tr(entry.description)).find(search) != std::string::npos;
  };
  struct Card { const MarketEntry* entry; const MarketFont* font = nullptr; };
  std::vector<Card> visible;
  if (storePage_ != StorePage::Fonts) {
    for (const auto& entry : marketEntries) {
      if (!matches(entry) || (storeNativeOnly_ && !entry.integrated)) continue;
      if (storePage_ == StorePage::Installed) {
        if (!entry.integrated || !extensions_->installed()) continue;
      } else if (!marketplace_.includes(entry.integrated ? MarketplaceSource::Studio : MarketplaceSource::Community)) continue;
      if (storePage_ == StorePage::Widgets && entry.kind != MarketKind::Widget) continue;
      if (storePage_ == StorePage::Extensions && entry.kind != MarketKind::Extension) continue;
      visible.push_back({&entry});
    }
  }
  const bool installedOnly = storePage_ == StorePage::Installed;
  if (installedOnly || (marketplace_.includes(MarketplaceSource::Studio) &&
      (storePage_ == StorePage::Fonts || storePage_ == StorePage::All))) {
    for (const auto& font : marketFonts) {
      if (!font.admitted() || !matches(font.entry)) continue;
      if (installedOnly && !std::ranges::any_of(marketplaceTypefaces(),[&](const auto& face) {
          return std::string_view(face.family) == font.entry.name && marketplace_.installed(face.id);
        })) continue;
      visible.push_back({&font.entry,&font});
    }
  }
  if (storeSortByName_)
    std::stable_sort(visible.begin(),visible.end(),[](const Card& a,const Card& b) {
      return studioSearchText(a.entry->name) < studioSearchText(b.entry->name);
    });
  if (visible.empty()) {
    ImGui::TextDisabled("%s",tr(StudioText::StudioNoExtensions));
    return;
  }

  const float available = ImGui::GetContentRegionAvail().x;
  const float gap = StudioDesign::marketplaceCardGap;
  const bool twoColumns = available >= StudioDesign::marketplaceColumnsMinWidth;
  const float cardWidth = twoColumns ? (available-gap)*.5f : available;
  const auto metadata = [&](StudioText key, const char* value) {
    ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s · %s",tr(key),value);
    ImGui::PopStyleColor();
  };
  for (size_t i=0;i<visible.size();++i) {
    if (twoColumns && i%2 == 1) ImGui::SameLine(0,gap);
    const auto& entry = *visible[i].entry;
    const auto* font = visible[i].font;
    ImGui::PushID(entry.name);
    auto* draw = ImGui::GetWindowDrawList();
    ImDrawListSplitter split;
    split.Split(draw,2);
    split.SetCurrentChannel(draw,1);
    const auto pos = ImGui::GetCursorScreenPos();
    const float pad = StudioDesign::marketplaceCardPadding;
    const float tile = cardWidth >= 520.f ? 120.f : cardWidth >= 350.f ? 79.f : 0.f;
    ImGui::BeginGroup();
    ImGui::Dummy({cardWidth,1});
    ImGui::Indent(pad);
    ImGui::Dummy({0,1});
    if (tile > 0) {
      const auto start = ImGui::GetCursorScreenPos();
      const ImVec2 end{start.x+tile,start.y+104};
      drawStudioGradient(*draw,start,end,StudioDesign::panelRadius,colors.headerTop,colors.well);
      draw->AddRect(start,end,ImGui::GetColorU32(colors.rim),StudioDesign::panelRadius);
      studioGlyph(entry.icon,{start.x+(tile-42)*.5f,start.y+31},42,
        ImGui::GetColorU32(studioTint(ImGui::GetStyleColorVec4(ImGuiCol_Text),shellColors(appearance_).selected,.36f)),draw);
      ImGui::Dummy({tile,104});
      ImGui::SameLine(0,pad);
    }
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(pos.x-ImGui::GetWindowPos().x+ImGui::GetScrollX()+cardWidth-pad);
    ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
    ImGui::TextUnformatted(entry.name);
    ImGui::PopFont();
    ImGui::SameLine(0,10);
    ImGui::TextDisabled("%.7s",entry.version);
    ImGui::SetItemTooltip("%s",entry.version);
    const auto category = entry.kind == MarketKind::Font ? StudioText::MarketFonts :
      entry.kind == MarketKind::Widget ? StudioText::Widgets : StudioText::MarketExtensions;
    ImGui::TextDisabled("%s · %s",tr(category),
      tr(font || entry.integrated ? StudioText::MarketSourceStudio : StudioText::MarketSourceCommunity));
    ImGui::TextWrapped("%s",tr(entry.description));
    metadata(StudioText::MarketAuthor,entry.author);
    if (font) {
      ImGui::TextWrapped("%s",font->license);
      ImGui::TextWrapped("%s",tr(StudioText::MarketFontRights));
      ImGui::TextWrapped("%s",tr(StudioText::MarketFontTerms));
      ImGui::TextDisabled("%s",tr(StudioText::MarketFontUsage));
    } else {
      metadata(StudioText::CatalogLicense,"MIT");
      const auto detail = entry.integrated ? (extensions_->installed() ? StudioText::CatalogInstalled : StudioText::CatalogExportTargets)
                                          : StudioText::MarketExternalCode;
      ImGui::TextWrapped("%s",tr(detail));
    }
    ImGui::TextLinkOpenURL(label(StudioText::MarketLicenseText).c_str(),entry.licenseUrl);
    if (cardWidth >= 435.f) ImGui::SameLine(0,14);
    ImGui::TextLinkOpenURL(label(font ? StudioText::MarketFontSource : StudioText::CatalogSource).c_str(),entry.url);
    if (!font && !entry.integrated) {
      const std::string source(entry.url);
      const auto tree = source.find("/tree/");
      if (tree != std::string::npos) {
        const auto archive = source.substr(0,tree) + "/archive/" + source.substr(tree+6) + ".zip";
        const float width = ImGui::CalcTextSize(tr(StudioText::MarketDownloadSource)).x+45.f;
        const auto alignment = pos.x-ImGui::GetWindowPos().x+ImGui::GetScrollX()+cardWidth-pad-width;
        if (alignment > ImGui::GetCursorPosX()) ImGui::SetCursorPosX(alignment);
        if (marketButton("###MarketDownloadSource",tr(StudioText::MarketDownloadSource),StudioGlyph::Download,
            std::min(width,cardWidth-pad*2.f-tile),31,true)) openMarketUrl(archive.c_str());
      }
    }
    if (font) renderMarketTypeface(entry.name,installedOnly);
    if (entry.integrated) {
      auto* state = ImGui::GetStateStorage();
      const auto detailId = ImGui::GetID("##MarketCompatibility");
      auto open = state->GetBool(detailId);
      const auto detailWidth = std::min(cardWidth-pad*2.f-(tile > 0 ? tile+pad : 0.f),220.f);
      if (marketButton("###MarketDetails",tr(StudioText::MarketDetails),
          open ? StudioGlyph::ChevronDown : StudioGlyph::ChevronRight,detailWidth,30.f))
        state->SetBool(detailId,open = !open);
      if (open) {
        StudioIndent indent;
        ImGui::TextWrapped("%s",tr(StudioText::CatalogPreviewTargets));
        ImGui::TextWrapped("%s",tr(StudioText::CatalogExportTargets));
        ImGui::TextWrapped("%s",tr(StudioText::CatalogOtherTargets));
        if (extensions_->installed()) ImGui::TextWrapped("%s",tr(StudioText::CatalogRemoveHint));
      }
      if (extensions_->busy()) {
        ImGui::TextWrapped("%s",tr(StudioText::CatalogDownloading));
        if (ImGui::Button(label(StudioText::Cancel).c_str())) extensions_->cancel();
      } else if (extensions_->installed()) {
        const auto remove = tr(StudioText::CatalogRemove);
        if (marketButton("###CatalogRemove",remove,StudioGlyph::Trash,
            std::min(ImGui::GetContentRegionAvail().x,ImGui::CalcTextSize(remove).x+46.f),34.f))
          ImGui::OpenPopup("##ConfirmKnobsRemoval");
        const SecondaryDialogStyle dialog(appearance_);
        if (ImGui::BeginPopup("##ConfirmKnobsRemoval")) {
          secondaryHeading(tr(StudioText::CatalogRemove),StudioGlyph::DiagnosticAlert,appearance_);
          ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+std::min(310.f,ImGui::GetMainViewport()->Size.x-40.f));
          ImGui::TextWrapped("%s",tr(StudioText::CatalogRemoveHint));
          ImGui::PopTextWrapPos();
          if (dialogAction(label(StudioText::Cancel).c_str(),StudioGlyph::Close,appearance_))
            ImGui::CloseCurrentPopup();
          ImGui::SameLine();
          if (dialogAction(label(StudioText::CatalogRemove).c_str(),StudioGlyph::Trash,appearance_,
              StudioDialogAction::Destructive)) {
            extensions_->remove();
            ImGui::CloseCurrentPopup();
          }
          ImGui::EndPopup();
        }
      } else {
        ImGui::BeginDisabled(!extensions_->canInstall());
        const auto action = tr(StudioText::CatalogInstall);
        const float width = std::min(ImGui::CalcTextSize(action).x+45.f,cardWidth-pad*2.f-tile);
        const auto alignment = pos.x-ImGui::GetWindowPos().x+ImGui::GetScrollX()+cardWidth-pad-width;
        if (alignment > ImGui::GetCursorPosX()) ImGui::SetCursorPosX(alignment);
        if (marketButton("###CatalogInstall",action,StudioGlyph::Download,width,31,true)) extensions_->install();
        ImGui::EndDisabled();
        if (!catalogHttpAvailable()) ImGui::TextWrapped("%s",tr(StudioText::CatalogOffline));
      }
      if (!extensions_->error().empty()) ImGui::TextWrapped("%s",extensions_->error().c_str());
    }
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    ImGui::Unindent(pad);
    ImGui::Dummy({0,2});
    ImGui::EndGroup();
    const ImVec2 end{pos.x+cardWidth,ImGui::GetItemRectMax().y};
    split.SetCurrentChannel(draw,0);
    drawStudioGradient(*draw,pos,end,StudioDesign::workspacePanelRadius,colors.bodyTop,colors.bodyBottom);
    draw->AddRect(pos,end,ImGui::GetColorU32(colors.outline),StudioDesign::workspacePanelRadius);
    split.Merge(draw);
    ImGui::PopID();
  }
}

void StudioApp::renderTopMenuBar() {
  const float height = widgetDraft_ ? ImGui::GetFrameHeight() : StudioDesign::shellGeometry(ideOpen_,false).menu;
  const float spacing = ImGui::GetMainViewport()->Size.x >= 920 ? 8.0f : 3.0f;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{spacing, std::max(0.0f,(height-ImGui::GetFontSize())/2)});
  const bool compact = ImGui::GetMainViewport()->Size.x < 620;
  const bool wide = ImGui::GetMainViewport()->Size.x >= 1280 && !widgetDraft_;
  const auto renderModes = [&](float menuWidth) {
    const auto modeButton = [&](StudioText text, bool current, bool preview, bool ide) {
      const auto caption = label(text,menuWidth);
      const float width = text == StudioText::Designer ? 96.0f : text == StudioText::Preview ? 108.0f : ideOpen_ ? 82.0f : 60.0f;
      const float tabHeight = ideOpen_ && !showWidgetStore_ ? 36.f : 32.f;
      if (wide) ImGui::SetCursorPosY((height-tabHeight)*.5f);
      ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,6);
      const float textWidth = ImGui::CalcTextSize(caption.c_str(),nullptr,true).x;
      const ImVec2 tabSize{wide ? std::max(width,textWidth+22) : textWidth+2*ImGui::GetStyle().FramePadding.x,
                           wide ? tabHeight : ImGui::GetFrameHeight()};
      pushShellSelection(current,{0,0,0,0},tabSize);
      if (ImGui::Button(caption.c_str(),tabSize)) {
        if (ide && !ideOpen_) canvasController_.cancel();
        previewMode_ = preview;
        ideOpen_ = ide;
        showWidgetStore_ = false;
      }
      ImGui::PopStyleVar();
      ImGui::PopStyleColor(current ? 4 : 1);
    };
    modeButton(StudioText::Designer, !previewMode_ && !ideOpen_, false, false);
    ImGui::SameLine(0,wide ? (ideOpen_ ? 14.0f : 4.0f) : -1.0f);
    modeButton(StudioText::Preview, previewMode_, true, false);
    ImGui::SameLine(0,wide ? (ideOpen_ ? 14.0f : 4.0f) : -1.0f);
    modeButton(StudioText::Ide, ideOpen_, false, true);
    ImGui::SetItemTooltip("%s", tr(StudioText::IdeHint));
    if (!ideOpen_ && !previewMode_ && !showWidgetStore_) {
      ImGui::SameLine();
      if (showCanvasGuides_)
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered));
      const bool toggle = ImGui::Button(label(StudioText::CanvasGuides, menuWidth).c_str());
      if (showCanvasGuides_) ImGui::PopStyleColor();
      if (toggle) showCanvasGuides_ = !showCanvasGuides_;
    }

  };
  ImGui::PushStyleColor(ImGuiCol_MenuBarBg,ImGui::GetStyleColorVec4(ImGuiCol_WindowBg));
  if (ImGui::BeginMainMenuBar()) {
    const auto colors = shellColors(appearance_);
    paintShellBand(colors.menu,colors.rule);
    if (widgetDraft_) {
      renderWidgetDraftToolbar();
      ImGui::EndMainMenuBar();
      ImGui::PopStyleColor();
      ImGui::PopStyleVar();
      return;
    }
    const float menuWidth = wide ? 200.0f : ImGui::GetWindowWidth() * 0.12f;
    const bool ideMenus = ideOpen_ && !showWidgetStore_;
    const float menuTextScale = ideMenus ? 1.10f : showWidgetStore_ ? 1.05f : 1.f;
    const float menuTop = showWidgetStore_ ? -5.f : -3.f;
    if (wide) ImGui::SetWindowFontScale(menuTextScale);
    const auto alignMenu = [wide,menuTop](float x) {
      if (wide)
        ImGui::SetCursorPos({std::max(x,ImGui::GetCursorPosX()),menuTop});
    };
    alignMenu(ideMenus ? 28.f : showWidgetStore_ ? 27.f : 26.f);
    if (ImGui::BeginMenu(label(StudioText::File, menuWidth).c_str())) {
      if (ImGui::MenuItem(label(StudioText::NewEmpty).c_str())) requestAction(PendingAction::New);
      if (ImGui::MenuItem(label(StudioText::OpenJson).c_str(), "Ctrl+O")) requestAction(PendingAction::Open);
      if (ImGui::MenuItem(label(StudioText::SaveProject).c_str(), "Ctrl+S")) saveProject();
      if (ImGui::MenuItem(label(StudioText::SaveAs).c_str(), "Ctrl+Shift+S")) saveProject(true);
      if (ImGui::MenuItem(label(StudioText::Export).c_str())) {
        canvasController_.cancel();
        previewMode_ = false;
        ideOpen_ = true;
        showWidgetStore_ = false;
      }
      ImGui::Separator();
      if (ImGui::MenuItem(label(StudioText::SaveSnapshot).c_str())) {
        captureSnapshot(tr(StudioText::ManualSnapshot), SnapshotKind::Manual);
      }
      if (ImGui::MenuItem(label(StudioText::RecoverEarlier).c_str(), nullptr, false,
                           persistenceEnabled_ && !hasUnsavedChanges())) {
        std::vector<std::string> errors;
        recoveryCandidates_ = recoverySession_.scan(errors);
        openRecoveryPopup_ = !recoveryCandidates_.empty();
        if (recoveryCandidates_.empty()) fileStatus_ = tr(StudioText::NoRecovery);
        for (const auto& error : errors) fileStatus_ += "\n" + error;
      }
      ImGui::EndMenu();
    }
    alignMenu(ideMenus ? 108.f : 106.f);
    if (ImGui::BeginMenu(label(StudioText::Edit, menuWidth).c_str())) {
      if (ImGui::MenuItem(label(StudioText::Undo).c_str(), "Ctrl+Z", false, !past_.empty())) undo();
      if (ImGui::MenuItem(label(StudioText::Redo).c_str(), "Ctrl+Y", false, !future_.empty())) redo();
      ImGui::Separator();
      if (ImGui::MenuItem(label(StudioText::NewWindow).c_str())) addWidgetToSelection(WidgetType::Window);
      ImGui::EndMenu();
    }
    alignMenu(ideMenus || showWidgetStore_ ? 176.f : 174.f);
    if (ImGui::BeginMenu(label(StudioText::View, menuWidth).c_str())) {
      if (ImGui::MenuItem(label(StudioText::EditorAppearance).c_str())) openNativeSettings(1);
      if (!widgetDraft_ && ImGui::MenuItem(label(StudioText::ProjectFonts).c_str())) openProjectFonts();
      if (ImGui::MenuItem(label(StudioText::StudioUpdatesTitle).c_str(),nullptr,false,persistenceEnabled_)) openUpdates();
      if (ImGui::MenuItem(label(StudioText::PreviewMode).c_str(), nullptr, previewMode_)) {
        previewMode_ = !previewMode_ || showWidgetStore_;
        ideOpen_ = false;
        showWidgetStore_ = false;
      }
      if (ImGui::MenuItem(label(StudioText::FreePosition).c_str(), nullptr, project_.canvas.freePlacement)) {
        auto next = project_;
        next.canvas.freePlacement = !next.canvas.freePlacement;
        commitChange(next);
      }
      ImGui::MenuItem(label(StudioText::CanvasGuides).c_str(), nullptr, &showCanvasGuides_);
      ImGui::MenuItem(label(StudioText::GridSnap).c_str(), nullptr,
        project_.canvas.freePlacement ? &snapFreeToGrid_ : &snapToGrid_);
      const auto zoom = std::string(tr(StudioText::CanvasZoom)) + " (" +
        std::to_string(canvasZoomPercent_) + "%)###CanvasZoomMenu";
      if (ImGui::BeginMenu(zoom.c_str(), !previewMode_)) {
        if (ImGui::MenuItem(label(StudioText::ZoomIn).c_str(), nullptr, false, canvasZoomPercent_ < 150))
          setCanvasZoom(canvasZoomPercent_ + 10, {});
        if (ImGui::MenuItem(label(StudioText::ZoomOut).c_str(), nullptr, false, canvasZoomPercent_ > 50))
          setCanvasZoom(canvasZoomPercent_ - 10, {});
        if (ImGui::MenuItem(label(StudioText::ZoomReset).c_str(), nullptr, false, canvasZoomPercent_ != 100))
          setCanvasZoom(100, {});
        ImGui::TextDisabled("%s", tr(StudioText::ZoomHint));
        ImGui::EndMenu();
      }
      if (ImGui::MenuItem(label(StudioText::CanvasReset).c_str(), tr(StudioText::HomeKey), false, !previewMode_))
        resetCanvasView();
      if (!widgetDraft_ && !ideOpen_ && !previewMode_ && !showWidgetStore_) {
        if (ImGui::BeginMenu(label(StudioText::ProjectDevice).c_str())) {
          renderDesignerDevices(false);
          ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label(StudioText::CanvasAlignment).c_str())) {
          renderDesignerAlignment(false);
          ImGui::EndMenu();
        }
      }
      if (ImGui::BeginMenu(label(StudioText::EditorPanels).c_str())) {
        layoutDirty_ |= ImGui::MenuItem(label(StudioText::CanvasOnly).c_str(), nullptr, &layout_.canvasOnly);
        ImGui::Separator();
        ImGui::BeginDisabled(layout_.canvasOnly);
        layoutDirty_ |= ImGui::MenuItem(label(StudioText::Widgets).c_str(), nullptr, &layout_.widgets);
        layoutDirty_ |= ImGui::MenuItem(label(StudioText::Hierarchy).c_str(), nullptr, &layout_.hierarchy);
        layoutDirty_ |= ImGui::MenuItem(label(StudioText::Inspector).c_str(), nullptr, &layout_.inspector);
        layoutDirty_ |= ImGui::MenuItem(label(StudioText::CodePanel).c_str(), nullptr, &layout_.code);
        ImGui::EndDisabled();
        if (ImGui::MenuItem(label(StudioText::ResetEditorLayout).c_str())) {
          layout_ = {};
          layoutDirty_ = true;
        }
        ImGui::EndMenu();
      }
      ImGui::MenuItem(label(StudioText::VersionHistory).c_str(), nullptr, &showHistoryPanel_);
      ImGui::MenuItem(label(StudioText::RunBuild).c_str(), nullptr, &showBuildPanel_);
      ImGui::MenuItem(label(StudioText::Assistant).c_str(), nullptr, &showAssistant_);
      if (ImGui::MenuItem(label(StudioText::Language).c_str())) openNativeSettings();
      ImGui::EndMenu();
    }

    const auto buildMenuItems = [&] {
      if (ImGui::MenuItem(label(StudioText::RunBuildOpen).c_str())) showBuildPanel_ = true;
      ImGui::TextDisabled("%s", tr(buildStatusText(nativeBuild_.phase())));
    };
    const bool groupBuildTools = wide && showWidgetStore_;
    alignMenu(showWidgetStore_ ? 239.f : 236.f);
    if (!groupBuildTools) {
      if (ImGui::BeginMenu(label(StudioText::NativeProject, menuWidth).c_str())) {
        buildMenuItems();
        ImGui::EndMenu();
      }
      alignMenu(ideMenus ? 368.f : 364.f);
    }
    if (ImGui::BeginMenu(label(StudioText::ShellTools, menuWidth).c_str())) {
      if (groupBuildTools) {
        buildMenuItems();
        ImGui::Separator();
      }
      if (ImGui::MenuItem(label(StudioText::WelcomeSettings).c_str())) openNativeSettings();
      if (ImGui::MenuItem(label(StudioText::WidgetStore).c_str())) showWidgetStore_=true;
      ImGui::EndMenu();
    }

    if (wide) ImGui::SetWindowFontScale(1.f);
    alignMenu(ideMenus ? 495 : showWidgetStore_ ? 367 : 476);
    if (!compact) {
      renderModes(menuWidth);
      const auto width = ImGui::CalcTextSize(project_.name.c_str()).x;
      if (wide && ImGui::GetItemRectMax().x + width + 40 < ImGui::GetWindowPos().x + ImGui::GetWindowWidth()) {
        ImGui::SameLine(0,32);
        ImGui::TextUnformatted(project_.name.c_str());
      }
    }
    ImGui::EndMainMenuBar();
  }
  if (compact && !widgetDraft_) {
    if (ImGui::BeginViewportSideBar("##StudioCompactModes", ImGui::GetMainViewport(),
        ImGuiDir_Up, height, chromeBandFlags | ImGuiWindowFlags_MenuBar)) {
      if (ImGui::BeginMenuBar()) {
        renderModes((ImGui::GetWindowWidth() - 68.0f) / 5.0f);
        ImGui::EndMenuBar();
      }
    }
    ImGui::End();
  }
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
}

bool StudioApp::beginWorkspacePanel(const char* id, EditorPanel panel, ImVec2 position, ImVec2 size) {
  auto& placement = layout_.panel(panel);
  auto flags = editorPanelFlags;
  const auto* viewport = ImGui::GetMainViewport();
  if (placement.floating) {
    const auto available = viewport->WorkSize;
    const ImVec2 minimum(std::min(140.0f, available.x), std::min(90.0f, available.y));
    size.x = std::clamp(placement.width, minimum.x, available.x);
    size.y = placement.folded ? std::min(foldedEditorPanelHeight(), available.y) :
      std::clamp(placement.height, minimum.y, available.y);
    position.x = viewport->WorkPos.x + std::clamp(placement.x, 0.0f, std::max(0.0f, available.x - size.x));
    position.y = viewport->WorkPos.y + std::clamp(placement.y, 0.0f, std::max(0.0f, available.y - size.y));
    if (!placement.folded) ImGui::SetNextWindowSizeConstraints(minimum, available);
  }
  if (!placement.floating || placement.folded) flags |= ImGuiWindowFlags_NoResize;
  if (placement.folded) flags |= ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
  ImGui::SetNextWindowPos(position, ImGuiCond_Always);
  ImGui::SetNextWindowSize(size, ImGuiCond_Always);
  const bool round = placement.floating || panel == EditorPanel::Hierarchy || panel == EditorPanel::Code;
  const bool chrome = !previewMode_ && !widgetDraft_;
  const bool sideColumn = panel == EditorPanel::Widgets || panel == EditorPanel::Inspector;
  const auto colors = workspacePanelColors(appearance_,sideColumn);
  const float rounding = chrome ? StudioDesign::workspacePanelRadius : (round ? StudioDesign::panelRadius : 0.f);
  ImGui::PushStyleColor(ImGuiCol_ResizeGrip, ImVec4(0,0,0,0));
  if (chrome) ImGui::PushStyleColor(ImGuiCol_WindowBg,colors.bodyBottom);
  const bool visible = beginEditorPanel(id,flags,rounding);
  ImGui::PopStyleColor(chrome ? 2 : 1);
  if (visible && chrome) {
    auto* window = ImGui::GetCurrentWindow();
    auto* draw = window->DrawList;
    const auto& clip = window->OuterRectClipped;
    draw->PushClipRect(viewport->WorkPos,
      {viewport->WorkPos.x+viewport->WorkSize.x,viewport->WorkPos.y+viewport->WorkSize.y},false);
    drawWorkspacePanelChrome(*draw,window->Pos,{window->Pos.x+window->Size.x,window->Pos.y+window->Size.y},
      clip.Min,clip.Max,foldedEditorPanelHeight(),rounding,window->ScrollbarSizes.x,colors);
    draw->PopClipRect();
  }
  if (placement.floating && !placement.folded) {
    const auto active = ImGui::GetActiveID();
    auto* window = ImGui::GetCurrentWindow();
    bool resizing = false;
    for (int edge = 0; active && edge < 4; ++edge)
      resizing |= active == ImGui::GetWindowResizeCornerID(window, edge) ||
        active == ImGui::GetWindowResizeBorderID(window, static_cast<ImGuiDir>(edge));
    if (resizing) {
      placement.x = std::max(0.0f, window->Pos.x - viewport->WorkPos.x);
      placement.y = std::max(0.0f, window->Pos.y - viewport->WorkPos.y);
      placement.width = window->SizeFull.x;
      placement.height = window->SizeFull.y;
      layoutDirty_ = true;
    }
  }
  return visible;
}

bool StudioApp::renderPanelHeading(StudioText title, EditorPanel panel, bool& visible) {
  if (widgetDraft_) {
    ImGui::SeparatorText(tr(title));
    return true;
  }
  auto& placement = layout_.panel(panel);
  constexpr float actionGap = StudioDesign::unit;
  const float button = ImGui::GetFrameHeight();
  const float available = ImGui::GetContentRegionAvail().x;
  const bool showPin = available >= 228.0f;
  const float titleWidth = std::max(1.0f, available - (showPin ? 4 : 3) * (button + actionGap));
  const auto position = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("##MovePanel", {titleWidth, button});
  const auto icon = panel == EditorPanel::Widgets ? StudioGlyph::Design :
    panel == EditorPanel::Hierarchy ? StudioGlyph::Layers :
    panel == EditorPanel::Code ? StudioGlyph::Code : StudioGlyph::Settings;
  studioGlyph(icon,{position.x,position.y+(button-14)*.5f},14,ImGui::GetColorU32(ImGuiCol_Text));
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
  const auto heading = label(title, std::max(1.0f,titleWidth - 21));
  ImGui::GetWindowDrawList()->AddText({position.x+21, position.y + (button-ImGui::GetFontSize())*.5f},
    ImGui::GetColorU32(ImGuiCol_Text), heading.data(), heading.data() + heading.find("###"));
  ImGui::PopFont();
  if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    ImGui::SetItemTooltip("%s", tr(StudioText::MoveEditorPanel));
  }
  if (placement.floating && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
    placement.floating = false;
    layoutDirty_ = true;
  } else if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
    const auto* viewport = ImGui::GetMainViewport();
    const auto current = ImGui::GetWindowPos();
    const auto delta = placement.floating ? ImGui::GetIO().MouseDelta : ImGui::GetMouseDragDelta();
    if (!placement.floating) {
      const auto size = ImGui::GetWindowSize();
      placement.width = std::min(size.x, viewport->WorkSize.x * 0.82f);
      placement.height = placement.folded ? std::min(220.0f, viewport->WorkSize.y) :
        std::min(size.y, viewport->WorkSize.y * 0.74f);
      placement.floating = true;
      ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    }
    const float height = placement.folded ? foldedEditorPanelHeight() : placement.height;
    placement.x = std::clamp(current.x - viewport->WorkPos.x + delta.x, 0.0f,
      std::max(0.0f, viewport->WorkSize.x - placement.width));
    placement.y = std::clamp(current.y - viewport->WorkPos.y + delta.y, 0.0f,
      std::max(0.0f, viewport->WorkSize.y - height));
    layoutDirty_ = true;
  }

  const auto toggleAnchor = [&] {
    if (!placement.floating) {
      const auto* viewport = ImGui::GetMainViewport();
      const auto current = ImGui::GetWindowPos();
      const auto size = ImGui::GetWindowSize();
      placement.width = std::min(size.x, viewport->WorkSize.x * .82f);
      placement.height = placement.folded ? std::min(220.f, viewport->WorkSize.y) :
        std::min(size.y, viewport->WorkSize.y * .74f);
      placement.x = std::clamp(current.x-viewport->WorkPos.x,0.f,
        std::max(0.f,viewport->WorkSize.x-placement.width));
      placement.y = std::clamp(current.y-viewport->WorkPos.y,0.f,
        std::max(0.f,viewport->WorkSize.y-(placement.folded ? foldedEditorPanelHeight() : placement.height)));
      ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    }
    placement.floating = !placement.floating;
    layoutDirty_ = true;
  };
  const auto anchor = placement.floating ? StudioText::PanelDock : StudioText::PanelFloat;
  if (showPin) {
    ImGui::SameLine(0,actionGap);
    if (studioGlyphButton("###PinPanel",placement.floating ? StudioGlyph::Unpin : StudioGlyph::Pin,
                          tr(anchor),{button,button})) toggleAnchor();
  }
  ImGui::SameLine(0,actionGap);
  if (studioGlyphButton("###PanelOptions",StudioGlyph::More,tr(StudioText::PanelOptions),{button,button}))
    ImGui::OpenPopup("##PanelCommands");
  if (ImGui::BeginPopup("##PanelCommands")) {
    if (ImGui::MenuItem(label(anchor).c_str())) toggleAnchor();
    if (ImGui::MenuItem(label(StudioText::CloseEditorPanel).c_str())) {
      visible = false;
      layoutDirty_ = true;
    }
    ImGui::EndPopup();
  }
  ImGui::SameLine(0,actionGap);
  if (studioGlyphButton("###MinimizePanel",placement.folded ? StudioGlyph::ChevronRight : StudioGlyph::ChevronDown,
      tr(placement.folded ? StudioText::ExpandEditorPanel : StudioText::MinimizeEditorPanel),{button,button})) {
    placement.folded = !placement.folded;
    layoutDirty_ = true;
  }
  ImGui::SameLine(0,actionGap);
  if (studioGlyphButton("###ClosePanel",StudioGlyph::Close,tr(StudioText::CloseEditorPanel),{button,button})) {
    visible = false;
    layoutDirty_ = true;
  }
  if (placement.folded) return false;
  if (!previewMode_) {
    const auto colors = shellColors(appearance_);
    ImGui::PushStyleColor(ImGuiCol_Separator,shellMix(colors.rule,colors.rail,.30f));
    ImGui::Separator();
    ImGui::PopStyleColor();
  } else ImGui::Separator();
  return true;
}

bool StudioApp::renderPanelSplitter(const char* id, ImVec2 pos, ImVec2 size, bool vertical,
    float current, float maximum, float& preferred, bool reverse) {
  if (size.x <= 0 || size.y <= 0) return false;
  constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
  ImGui::SetNextWindowPos(pos);
  ImGui::SetNextWindowSize(size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  bool active = false;
  if (ImGui::Begin(id, nullptr, flags)) {
    ImGui::InvisibleButton("##Resize", size);
    active = ImGui::IsItemActive();
    const bool hovered = ImGui::IsItemHovered();
    if (hovered || active)
      ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
    if (active && !ImGui::IsItemActivated()) {
      const auto delta = ImGui::GetIO().MouseDelta;
      const float movement = (vertical ? delta.x : delta.y) * (reverse ? -1.0f : 1.0f);
      const float minimum = vertical ? 120.0f : 100.0f;
      const float next = std::clamp(current + movement, minimum, std::clamp(maximum, minimum, 16384.0f));
      if (movement != 0 && next != current) {
        preferred = next;
        layoutDirty_ = true;
      }
    }
    auto* draw = ImGui::GetWindowDrawList();
    const auto panel = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
    const auto light = ImGui::GetStyleColorVec4(ImGuiCol_Text);
    const auto accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
    const auto shadow = ImGui::GetColorU32(ImLerp(panel, {0, 0, 0, 1}, 0.28f));
    const auto raised = ImGui::GetColorU32(ImLerp(panel, light, 0.12f));
    const ImU32 leading = reverse ? shadow : raised;
    const ImU32 trailing = reverse ? raised : shadow;
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    draw->PushClipRect(pos, end, false);
    if (vertical) draw->AddRectFilledMultiColor(pos, end, leading, trailing, trailing, leading);
    if (hovered || active)
      draw->AddRectFilled(pos, end, ImGui::GetColorU32(ImLerp(panel, accent, active ? 0.82f : 0.50f)));
    const auto seam = ImGui::GetColorU32(ImLerp(panel, hovered || active ? accent : light,
      hovered || active ? 0.95f : 0.30f));
    const ImVec2 center(pos.x + std::floor(size.x * 0.5f), pos.y + std::floor(size.y * 0.5f));
    if (vertical) draw->AddRectFilled({center.x, pos.y}, {center.x + 1, end.y}, seam);
    else if (hovered || active) draw->AddRectFilled({pos.x, center.y}, {end.x, center.y + 1}, seam);
    draw->PopClipRect();
  }
  ImGui::End();
  ImGui::PopStyleVar(4);
  return active;
}

static StudioGlyph designerWidgetGlyph(WidgetType type) {
  switch (type) {
    case WidgetType::Window: case WidgetType::ChildWindow: return StudioGlyph::Panel;
    case WidgetType::MenuBar: return StudioGlyph::Menu;
    case WidgetType::Table: case WidgetType::GridLayout: case WidgetType::GridView: return StudioGlyph::Table;
    case WidgetType::Checkbox: case WidgetType::Toggle: case WidgetType::RadioButton: return StudioGlyph::Toggle;
    case WidgetType::Text: case WidgetType::TextColored: case WidgetType::TextWrapped:
    case WidgetType::BulletText: case WidgetType::SeparatorText: return StudioGlyph::LetterT;
    case WidgetType::Image: case WidgetType::ImageButton: return StudioGlyph::Image;
    case WidgetType::InputFloat: case WidgetType::InputInt: case WidgetType::InputText:
    case WidgetType::InputMultiline: return StudioGlyph::Input;
    case WidgetType::Combo: case WidgetType::ListView: case WidgetType::Listbox: return StudioGlyph::List;
    case WidgetType::PlotLines: case WidgetType::PlotHistogram:
    case WidgetType::Chart2d: case WidgetType::Chart3d: return StudioGlyph::Chart;
    case WidgetType::RowLayout: case WidgetType::ColumnLayout: case WidgetType::PositionerFlow:
    case WidgetType::SameLine: case WidgetType::Spacing: case WidgetType::Dummy: return StudioGlyph::Placement;
    case WidgetType::ProgressBar: case WidgetType::CircularProgress: case WidgetType::Spinner: return StudioGlyph::ClockStatus;
    case WidgetType::Knob: return StudioGlyph::Settings;
    default: return isContainerType(type) ? StudioGlyph::Layers : StudioGlyph::Design;
  }
}

void StudioApp::renderWidgetPalette(float x, float y, float width, float height) {
  if (beginWorkspacePanel(editorPanelWindows[static_cast<size_t>(EditorPanel::Widgets)], EditorPanel::Widgets,
        {x, y}, {width, height}) &&
      renderPanelHeading(StudioText::Widgets, EditorPanel::Widgets, layout_.widgets)) {
    const auto colors = shellColors(appearance_);
    const auto panelColors = workspacePanelColors(appearance_);
    ImGui::SetNextItemWidth(-1);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{27,5});
    ImGui::InputTextWithHint("##WidgetSearch",tr(StudioText::StudioSearchWidgets),&widgetSearch_);
    ImGui::PopStyleVar();
    const auto searchPos = ImGui::GetItemRectMin();
    studioGlyph(StudioGlyph::Search,{searchPos.x+5,searchPos.y+3},17,ImGui::GetColorU32(colors.secondary));
    const auto query = studioSearchText(widgetSearch_);
    const auto drawLabeledButton = [&](const std::string& caption, StudioGlyph glyph, ImVec2 size,
                                       bool active, ImVec4 fill) {
      pushShellSelection(active,fill,size);
      ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign,{0,.5f});
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{28,5});
      const bool clicked = ImGui::Button(caption.c_str(), size);
      ImGui::PopStyleVar(2);
      if (ImGui::IsItemVisible()) {
        const auto pos = ImGui::GetItemRectMin();
        const float iconSize = StudioDesign::designIconSize;
        studioGlyph(glyph,{pos.x+6,pos.y+(ImGui::GetItemRectSize().y-iconSize)*.5f},
          iconSize,ImGui::GetColorU32(active ? ImGuiCol_Text : ImGuiCol_TextDisabled));
      }
      ImGui::PopStyleColor(active ? 4 : 1);
      return clicked;
    };
    if (!widgetDraft_) {
      const float available = ImGui::GetContentRegionAvail().x;
      const float tabWidth = (available-ImGui::GetStyle().ItemSpacing.x)*.5f;
      const bool sideBySide = tabWidth > 88.f;
      const float size = sideBySide ? tabWidth : available;
      if (drawLabeledButton(label(StudioText::Library,size-32),StudioGlyph::Store,{size,30},!showWidgetFavorites_,panelColors.category)) {
        if (showWidgetFavorites_) showWidgetFavorites_ = false;
        else showWidgetLibrary_ = true;
      }
      if (sideBySide) ImGui::SameLine();
      if (drawLabeledButton(label(StudioText::WidgetFavorites,size-32),StudioGlyph::Star,{size,30},showWidgetFavorites_,panelColors.category))
        showWidgetFavorites_ = !showWidgetFavorites_;
    }
    if (ImGui::BeginChild("##PaletteItems")) {
      const auto drawRow = [&](const ImGuiNode& item, const std::string& caption, const char* name,
                              const char* preset, const std::shared_ptr<const ImGuiNode>& templateNode) {
        const float starWidth = StudioDesign::designRowHeight;
        const float width = ImGui::GetContentRegionAvail().x -
          (widgetDraft_ ? 0 : starWidth+ImGui::GetStyle().ItemSpacing.x);
        const auto shown = ellipsizeUtf8(caption.substr(0,caption.find("###")),std::max(1.f,width-32)) +
          caption.substr(caption.find("###"));
        const bool clicked = drawLabeledButton(shown,designerWidgetGlyph(item.type),
          {std::max(1.f,width),StudioDesign::designRowHeight},false,panelColors.row);
        auto observation = observeNativeItem(item, {}, {}, 0);
        observation.paletteType = item.type;
        observation.palettePreset = preset;
        observation.paletteTemplate = templateNode;
        hierarchyItems_.push_back(std::move(observation));
        ImGui::SetItemTooltip("%s",name);
        if (!widgetDraft_) {
          ImGui::SameLine();
          ImGui::PushID(item.id.c_str());
          const bool saved = widgetFavorites_.contains(item.id);
          pushShellSelection(saved,panelColors.category,{starWidth,starWidth});
          const bool toggle = studioGlyphButton("###FavoriteWidget",StudioGlyph::Star,
            tr(saved ? StudioText::RemoveWidgetFavorite : StudioText::AddWidgetFavorite),{starWidth,starWidth});
          ImGui::PopStyleColor(saved ? 4 : 1);
          ImGui::PopID();
          if (toggle) {
            if (saved) widgetFavorites_.erase(item.id);
            else widgetFavorites_.insert(item.id);
            if (persistenceEnabled_) {
              try {
                if (!writeTextFileAtomically(nlohmann::json(widgetFavorites_).dump(),
                      defaultStudioStateDirectory() / "widget-favorites.json", 64 * 1024))
                  fileStatus_ = tr(StudioText::WidgetFavoriteSaveError);
              } catch (const std::exception&) {
                fileStatus_ = tr(StudioText::WidgetFavoriteSaveError);
              }
            }
          }
        }
        return clicked && !canvasController_.dragging();
      };
      const auto folder = [&](StudioText title, bool expanded, bool nested) {
        if (!query.empty()) {
          ImGui::SeparatorText(tr(title));
          return true;
        }
        ImGui::PushStyleColor(ImGuiCol_Header,nested ? panelColors.subsection : panelColors.category);
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered,panelColors.categoryHover);
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,panelColors.categoryHover);
        const bool open = studioSectionHeader(label(title).c_str(),
          expanded ? ImGuiTreeNodeFlags_DefaultOpen : 0,true);
        ImGui::PopStyleColor(3);
        return open;
      };
      if (showWidgetFavorites_ && widgetFavorites_.empty())
        ImGui::TextWrapped("%s",tr(StudioText::NoWidgetFavorites));
      const bool groupIncluded = !widgetDraft_ && !showWidgetFavorites_;
#ifdef STUDIO_ISEP_LOCAL
      if (groupIncluded) for (const auto& widget : isep_.widgets) {
        if (!widget.preferred || (widget.native && !isepAvailable(widget.reference)) || (!query.empty() && studioSearchText(widget.label).find(query)==std::string::npos))
          continue;
        auto node=std::make_shared<ImGuiNode>(makeIsepWidget(widget));
        if (drawRow(*node,widget.label+"###"+node->id,widget.label.c_str(),nullptr,node))
          insertWidgetIntoSelection(instantiateLibraryWidget(*node));
      }
#endif
      if (!groupIncluded || folder(StudioText::LibraryBase,true,false)) {
        const StudioIndent groups(groupIncluded ? StudioDesign::treeIndent : 0);
        std::optional<StudioText> lastCat;
        bool categoryOpen = true;
        for (const auto& entry : kPalette) {
          if (!query.empty() && studioSearchText(tr(entry.label)).find(query) == std::string::npos) continue;
          if (widgetDraft_ && entry.type == WidgetType::Window) continue;
          if (entry.type == WidgetType::Knob && !extensions_->installed()) continue;
          ImGuiNode item;
          item.id = std::string("palette/") + widgetTypeId(entry.type);
          if (entry.preset) item.id += std::string("/") + entry.preset;
          item.type = entry.type;
          if (showWidgetFavorites_ && !widgetFavorites_.contains(item.id)) continue;
          if (!showWidgetFavorites_ && lastCat != entry.category) {
            lastCat = entry.category;
            const bool expanded = entry.category != StudioText::PalettePositioners &&
                                  entry.category != StudioText::PaletteViews;
            categoryOpen = folder(entry.category,expanded,groupIncluded);
          }
          if (!categoryOpen) continue;
          const StudioIndent leaves(showWidgetFavorites_ ? 0 : StudioDesign::treeIndent);
          if (drawRow(item,label(entry.label),tr(entry.label),entry.preset,{}))
            addWidgetToSelection(entry.type,entry.preset);
        }
      }
      if (!widgetDraft_ && !widgetLibrary_.entries().empty() &&
          (showWidgetFavorites_ || folder(StudioText::LibraryCustom,true,false))) {
        const StudioIndent leaves(showWidgetFavorites_ ? 0 : StudioDesign::treeIndent);
        for (const auto& entry : widgetLibrary_.entries()) {
          if (!query.empty() && studioSearchText(entry.name).find(query) == std::string::npos) continue;
          ImGuiNode item;
          item.id = "library/" + entry.id;
          item.type = entry.node->type;
          if (showWidgetFavorites_ && !widgetFavorites_.contains(item.id)) continue;
          if (drawRow(item,entry.name+"###"+entry.id,entry.name.c_str(),nullptr,entry.node))
            insertWidgetIntoSelection(instantiateLibraryWidget(*entry.node));
        }
      }
    }
    ImGui::EndChild();
  }
  ImGui::End();
}

void StudioApp::renderHierarchy(float x, float y, float width, float height) {
  if (beginWorkspacePanel(editorPanelWindows[static_cast<size_t>(EditorPanel::Hierarchy)], EditorPanel::Hierarchy,
        {x, y}, {width, height}) &&
      renderPanelHeading(StudioText::Hierarchy, EditorPanel::Hierarchy, layout_.hierarchy)) {
    widgetShortcutFocus_ |= ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
    const auto location = locateNode(project_.nodes, selectedNodeId());
    const auto* parent = location ? findNodeById(project_.nodes, location->parentId) : nullptr;
    const size_t count = parent ? parent->children.size() : project_.nodes.size();
    const auto reorder = [&](bool down) {
      const auto result = moveDocumentNode(project_, selectedNodeId(), location->parentId,
                                           down ? location->index + 2 : location->index - 1);
      if (result) commitChange(*result.project);
      else if (!result.error.empty()) fileStatus_ = result.error;
    };
    const ImVec2 button{28,26};
    if (studioGlyphButton("###DesignerAddWidget",StudioGlyph::Plus,tr(StudioText::DesignerAddWidget),button))
      ImGui::OpenPopup("##AddTreeWidget");
    if (ImGui::BeginPopup("##AddTreeWidget")) {
      if (!widgetDraft_ && ImGui::MenuItem(label(StudioText::NewWindow).c_str()))
        addWidgetToSelection(WidgetType::Window);
      if (ImGui::MenuItem(label(StudioText::PaletteChild).c_str())) addWidgetToSelection(WidgetType::ChildWindow);
      if (ImGui::MenuItem(label(StudioText::PaletteText).c_str())) addWidgetToSelection(WidgetType::Text);
      if (ImGui::MenuItem(label(StudioText::PaletteButton).c_str())) addWidgetToSelection(WidgetType::Button);
      ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(std::none_of(selectedIds_.begin(),selectedIds_.end(),
      [&](const auto& id) { return isEditableWidget(id); }));
    if (studioGlyphButton("###DeleteTreeWidgets",StudioGlyph::Trash,tr(StudioText::Delete),button)) {
      const auto selection = selectedIds_;
      deleteWidgets(selection);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!location || location->index == 0);
    if (studioGlyphButton("###Up",StudioGlyph::ArrowUp,tr(StudioText::Up),button)) reorder(false);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!location || location->index + 1 >= count);
    if (studioGlyphButton("###Down",StudioGlyph::ArrowDown,tr(StudioText::Down),button)) reorder(true);
    ImGui::EndDisabled();
    if (ImGui::BeginChild("##HierarchyRows")) {
      if (!previewMode_) canvasController_.scrollHierarchy();
      renderNodeTree(project_.nodes);
    }
    ImGui::EndChild();
  }
  ImGui::End();
}

void StudioApp::renderNodeTree(const std::vector<ImGuiNode>& nodes, const std::string& parent, int depth) {
  for (const auto& node : nodes) {
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (depth == 0) flags |= ImGuiTreeNodeFlags_DefaultOpen;
    if (node.children.empty()) flags |= ImGuiTreeNodeFlags_Leaf;
    if (std::find(selectedIds_.begin(), selectedIds_.end(), node.id) != selectedIds_.end())
      flags |= ImGuiTreeNodeFlags_Selected;

    const bool design = !previewMode_ && !widgetDraft_;
    std::string label = (design ? std::string("     ") : std::string{}) +
      node.label + " [" + widgetTypeName(node.type) + "]###" + node.id;
    if (!previewMode_ && canvasController_.shouldExpandHierarchy(node.id))
      ImGui::SetNextItemOpen(true);
    const auto iconPos = ImGui::GetCursorScreenPos();
    const auto colors = shellColors(appearance_);
    const bool selected = design && (flags & ImGuiTreeNodeFlags_Selected) != 0;
    const auto selectedHover = shellMix(colors.selected,{1,1,1,1},.08f);
    const bool tabler = design && studioIconFont(*ImGui::GetIO().Fonts);
    if (design) {
      flags |= ImGuiTreeNodeFlags_FramePadding;
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{5,4});
      ImGui::PushStyleColor(ImGuiCol_Header,colors.selected);
    }
    if (selected) {
      ImGui::PushStyleColor(ImGuiCol_HeaderHovered,selectedHover);
      ImGui::PushStyleColor(ImGuiCol_HeaderActive,colors.selected);
    }
    if (tabler) ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(0,0,0,0));
    const bool open = ImGui::TreeNodeEx(label.c_str(), flags);
    if (tabler) ImGui::PopStyleColor();
    if (selected) ImGui::PopStyleColor(2);
    if (design) {
      ImGui::PopStyleColor();
      ImGui::PopStyleVar();
    }
    if (tabler && ImGui::IsItemVisible()) {
      const ImU32 text = selected ? ImGui::GetColorU32(selectionInk(ImGui::IsItemHovered() ?
        selectedHover : colors.selected)) : ImGui::GetColorU32(ImGuiCol_Text);
      const auto lo = ImGui::GetItemRectMin();
      const auto hi = ImGui::GetItemRectMax();
      const float top = lo.y+(hi.y-lo.y-StudioDesign::designIconSize)*.5f;
      if (!node.children.empty())
        studioGlyph(open ? StudioGlyph::ChevronDown : StudioGlyph::ChevronRight,{iconPos.x,top},StudioDesign::designIconSize,text);
      studioGlyph(designerWidgetGlyph(node.type),{iconPos.x+20,top},StudioDesign::designIconSize,text);
      const float x = iconPos.x+42;
      const auto caption = ellipsizeUtf8(node.label+" ["+widgetTypeName(node.type)+"]",std::max(1.f,hi.x-x-4));
      ImGui::GetWindowDrawList()->AddText({x,lo.y+(hi.y-lo.y-ImGui::GetFontSize())*.5f},text,caption.c_str());
    }
    auto observation = observeNativeItem(node, parent, {}, depth);
    observation.hierarchy = true;
    observation.hierarchyCollapsed = !open && !node.children.empty();
    hierarchyItems_.push_back(std::move(observation));
    if (previewMode_ && ImGui::IsItemClicked()) {
      selectNode(node.id);
    }
    if (open) {
      if (!node.children.empty()) {
        renderNodeTree(node.children, node.id, depth + 1);
      }
      ImGui::TreePop();
    }
  }
}

void StudioApp::resetCanvasView() {
  canvasPan_.reset();
  if (canvasZoomPercent_ != 100 || canvasOffset_.x != 0 || canvasOffset_.y != 0) {
    canvasZoomPercent_ = 100;
    canvasOffset_ = {};
    canvasNeedsSync_ = true;
  }
}

void StudioApp::setCanvasZoom(int percent, ImVec2 anchor) {
  percent = std::clamp(percent, 50, 150);
  if (percent == canvasZoomPercent_) return;
  const float ratio = static_cast<float>(percent) / static_cast<float>(canvasZoomPercent_);
  canvasOffset_ = ImVec2(anchor.x + (canvasOffset_.x - anchor.x) * ratio,
                        anchor.y + (canvasOffset_.y - anchor.y) * ratio);
  canvasZoomPercent_ = percent;
  canvasNeedsSync_ = true;
}

void StudioApp::updateCanvasView(ImVec2 minimum, ImVec2 maximum) {
  if (previewMode_) return;
  const auto& io = ImGui::GetIO();
  const bool blocked = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || io.WantTextInput;
  const bool mouseValid = ImGui::IsMousePosValid();
  const bool canStart = !blocked && mouseValid && !canvasController_.dragging() &&
    !ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
    ImRect(minimum, maximum).Contains(io.MousePos) && canvasWindowHovered();
  if (canStart && ImGui::IsKeyPressed(ImGuiKey_Home)) {
    resetCanvasView();
    return;
  }
  if (canStart && !canvasPan_ && io.KeyCtrl && io.MouseWheel != 0.0f) {
    const int change = static_cast<int>(std::round(std::clamp(io.MouseWheel, -10.0f, 10.0f) * 10.0f));
    setCanvasZoom(canvasZoomPercent_ + change, ImVec2(io.MousePos.x - minimum.x, io.MousePos.y - minimum.y));
    return;
  }
  if (canStart && ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
    canvasPan_ = CanvasPan{io.MousePos, canvasOffset_};
  if (!canvasPan_) return;
  if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
    canvasPan_.reset();
    return;
  }

  ImVec2 next = canvasOffset_;
  if (!mouseValid || blocked || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
    next = canvasPan_->offset;
    canvasPan_.reset();
  } else if (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || ImGui::IsMouseReleased(ImGuiMouseButton_Middle)) {
    next = ImVec2(canvasPan_->offset.x + io.MousePos.x - canvasPan_->pointer.x,
                  canvasPan_->offset.y + io.MousePos.y - canvasPan_->pointer.y);
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle)) canvasPan_.reset();
  } else canvasPan_.reset();

  if (next.x != canvasOffset_.x || next.y != canvasOffset_.y) {
    canvasOffset_ = next;
    canvasNeedsSync_ = true;
  }
}

void StudioApp::renderDesignTabs() {
  const auto selectedRoot = std::find_if(project_.nodes.begin(), project_.nodes.end(), [&](const auto& node) {
    return node.type == WidgetType::Window && containsNode(node,selectedNodeId());
  });
  const auto openRoot = selectedRoot == project_.nodes.end() ? designTabRoot_ : selectedRoot->id;
  const bool selectTab = openRoot != designTabRoot_;
  designTabRoot_ = openRoot;
  const auto colors = shellColors(appearance_);
  ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
  ImGui::PushStyleColor(ImGuiCol_Tab,colors.actions);
  ImGui::PushStyleColor(ImGuiCol_TabSelected,shellMix(colors.actions,colors.selected,.27f));
  const bool addWindow = [&] {
    bool add = false;
    if (ImGui::BeginTabBar("##DesignTabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
      for (const auto& node : project_.nodes) {
        if (node.type != WidgetType::Window) continue;
        const auto caption = std::string(tr(StudioText::DesignTab)) + " · " + node.label + "###" + node.id;
        const auto flags = selectTab && designTabRoot_ == node.id ? ImGuiTabItemFlags_SetSelected : 0;
        const bool active = ImGui::BeginTabItem(caption.c_str(),nullptr,flags);
        if ((selectedRoot == project_.nodes.end() || selectedRoot->id != node.id) && ImGui::IsItemClicked())
          selectNode(node.id);
        if (active) ImGui::EndTabItem();
      }
      ImGui::PushStyleColor(ImGuiCol_Text,{0,0,0,0});
      add = ImGui::TabItemButton("   ###NewDesignWindow", ImGuiTabItemFlags_Trailing);
      ImGui::PopStyleColor();
      if (ImGui::IsItemVisible()) {
        const auto p = ImGui::GetItemRectMin(), size = ImGui::GetItemRectSize();
        studioGlyph(StudioGlyph::Plus,{p.x+(size.x-14)*.5f,p.y+(size.y-14)*.5f},14,
          ImGui::GetColorU32(colors.text));
      }
      ImGui::SetItemTooltip("%s",tr(StudioText::NewWindow));
      ImGui::EndTabBar();
    }
    return add;
  }();
  ImGui::PopStyleColor(2);
  ImGui::PopFont();
  if (addWindow) addWidgetToSelection(WidgetType::Window);
}

void StudioApp::renderCenterCanvas(float x, float y, float w, float h) {
  ImGui::SetNextWindowPos(ImVec2(x, y), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
  ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                           ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                           ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground;

  const bool previewWorkspace = previewMode_ && !widgetDraft_ && !showWidgetStore_;
  const bool resetScroll = previewWorkspace && std::exchange(previewScrollReset_,false);
  const ImVec2 projectSize{static_cast<float>(project_.canvas.width),static_cast<float>(project_.canvas.height)};
  if (previewWorkspace) {
    flags |= ImGuiWindowFlags_HorizontalScrollbar;
    ImGui::SetNextWindowContentSize(projectSize);
    if (resetScroll) ImGui::SetNextWindowScroll({0,0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
  }
  const bool visible = beginEditorPanel(previewWorkspace ? "##PreviewCanvas" : "##CenterCanvas",flags);
  if (previewWorkspace) ImGui::PopStyleVar();
  if (visible) {
    widgetShortcutFocus_ |= ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
    if (!previewMode_) renderDesignTabs();
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float width = previewMode_ ? std::min(avail.x,projectSize.x) : avail.x;
    const float height = previewMode_ ? std::min(avail.y,projectSize.y) : avail.y;
    ImVec2 visibleEnd(p0.x+std::max(1.f,width),p0.y+std::max(1.f,height));
    ImVec2 projectOrigin = p0;
    if (previewWorkspace) {
      const auto* window = ImGui::GetCurrentWindow();
      const ImRect viewport = window->InnerRect;
      const ImVec2 view = viewport.GetSize();
      projectOrigin = {
        std::floor(viewport.Min.x+std::max(0.f,(view.x-projectSize.x)*.5f)-window->Scroll.x),
        std::floor(viewport.Min.y+std::max(0.f,(view.y-projectSize.y)*.5f)-window->Scroll.y)
      };
      const ImVec2 projectEnd{projectOrigin.x+projectSize.x,projectOrigin.y+projectSize.y};
      p0 = {std::max(viewport.Min.x,projectOrigin.x),std::max(viewport.Min.y,projectOrigin.y)};
      visibleEnd = {std::min(viewport.Max.x,projectEnd.x),std::min(viewport.Max.y,projectEnd.y)};
      const auto colors = workspacePanelColors(appearance_);
      auto* draw = ImGui::GetWindowDrawList();
      draw->PushClipRect(viewport.Min,viewport.Max,true);
      draw->AddRectFilled(projectOrigin,projectEnd,ImGui::GetColorU32(colors.well));
      draw->AddRect(projectOrigin,projectEnd,ImGui::GetColorU32(colors.outline));
      draw->PopClipRect();
    }
    updateCanvasView(p0, visibleEnd);
    const float scale = previewMode_ ? 1.0f : canvasScale();
    designRenderer_.beginFrame(true, scale, previewMode_ ? std::nullopt : canvasController_.orbitPreview());
    if (!previewMode_ && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) && canvasWindowHovered()) {
      const auto shift = canvasController_.edgePan(p0, visibleEnd);
      canvasOffset_.x += shift.x;
      canvasOffset_.y += shift.y;
    }
    const ImVec2 offset = previewMode_ ? ImVec2() : ImVec2(std::round(canvasOffset_.x), std::round(canvasOffset_.y));
    const ImVec2 origin(projectOrigin.x + offset.x, projectOrigin.y + offset.y);
    if (origin.x != canvasOrigin_.x || origin.y != canvasOrigin_.y) canvasNeedsSync_ = true;
    canvasOrigin_ = origin;

    if (!previewMode_ && showCanvasGuides_) {
      // Extend the project grid behind the gaps and the floating panels.
      auto* dl = ImGui::GetBackgroundDrawList();
      const auto* viewport = ImGui::GetMainViewport();
      const ImRect bounds(viewport->WorkPos,
        {viewport->WorkPos.x + viewport->WorkSize.x, viewport->WorkPos.y + viewport->WorkSize.y});
      dl->PushClipRect(bounds.Min, bounds.Max, false);
      const auto grid = [&](float step, float opacity) {
        const auto start = [step](float value) {
          const float remainder = std::fmod(value,step);
          return remainder < 0 ? remainder + step : remainder;
        };
        const auto color = ImGui::GetColorU32(ImGuiCol_Border,opacity);
        for (float gx = bounds.Min.x + start(origin.x - bounds.Min.x); gx < bounds.Max.x; gx += step)
          dl->AddLine({std::floor(gx),bounds.Min.y},{std::floor(gx),bounds.Max.y},color);
        for (float gy = bounds.Min.y + start(origin.y - bounds.Min.y); gy < bounds.Max.y; gy += step)
          dl->AddLine({bounds.Min.x,std::floor(gy)},{bounds.Max.x,std::floor(gy)},color);
      };
      grid((scale < .8f ? 24.f : 12.f) * scale,.09f);
      grid(48.f * scale,.15f);
      dl->AddRect(origin, {origin.x + project_.canvas.width * scale, origin.y + project_.canvas.height * scale},
        ImGui::GetColorU32(ImGuiCol_Text, 0.25f));
      dl->PopClipRect();
    }

    if (!previewWorkspace) {
      ImGui::InvisibleButton("##CanvasDropZone", ImVec2(std::max(1.0f, avail.x), std::max(1.0f, avail.y)));
      ImGuiNode background;
      background.id = "__studio_canvas__";
      auto backgroundItem = observeNativeItem(background, {}, {}, -1);
      backgroundItem.canvasBackground = true;
      hierarchyItems_.push_back(std::move(backgroundItem));
    }

    // Preview values belong to a disposable copy, never to the design document.
    StudioProject editedCanvas = previewMode_ ? *previewProject_ : project_;
    bool geometryChanged = false;
    bool hasPreviewWindow = false;
    const bool synchronize = canvasNeedsSync_;
    canvasNeedsSync_ = false;
    const ImGuiStyle editorStyle = ImGui::GetStyle();
    // Retain the saved-project canvas geometry as editor scrollbar tokens evolve.
    ImGui::GetStyle().ScrollbarSize = 12.f;
    ImGui::GetStyle().ScrollbarRounding = 5.f;
    applyPreviewStyle(editedCanvas.style);
    auto& io = ImGui::GetIO();
    const float editorFontScale = io.FontGlobalScale;
    if (scale != 1.0f) {
      ImGui::GetStyle().ScaleAllSizes(scale);
      io.FontGlobalScale *= scale;
    }
    const bool importedFontReady = !preparedProjectFont_.empty() && preparedProjectFont_ == project_.projectFontId;
    ImGui::PushFont(StudioDesign::shellFont(importedFontReady ?
      StudioDesign::importedProjectFont : StudioDesign::projectContentFont));
    for (auto& win : editedCanvas.nodes) {
      if (!win.visible || win.type != WidgetType::Window) continue;
      auto* windowState = previewMode_ ? &previewRenderer_.windowState(win.id) : nullptr;
      if (windowState && windowState->closed) continue;
      hasPreviewWindow = true;
      const bool fixedPosition = windowState && (windowState->minimized || windowState->maximized);
      const bool restoreGeometry = windowState && std::exchange(windowState->updateGeometry, false);
      const bool minimized = windowState && windowState->minimized;
      const ScopedPreviewWindowStyle windowStyle(win, scale, minimized);
      ImVec2 winScreenPos(canvasOrigin_.x + win.x * scale, canvasOrigin_.y + win.y * scale);
      ImVec2 winScreenSize(win.width * scale, win.height * scale);
      if (windowState && windowState->maximized) {
        winScreenPos = p0;
        winScreenSize = ImVec2(visibleEnd.x - p0.x, visibleEnd.y - p0.y);
        if (restoreGeometry) ImGui::SetNextWindowCollapsed(false, ImGuiCond_Always);
      }
      if (minimized) winScreenSize.y = ImGui::GetFrameHeight();
      if (previewMode_ && (previewWorkspace ? resetScroll : synchronize))
        ImGui::SetNextWindowCollapsed(false, ImGuiCond_Always);
      const ImGuiCond geometry = synchronize || fixedPosition || restoreGeometry ? ImGuiCond_Always : ImGuiCond_Appearing;
      ImGui::SetNextWindowPos(winScreenPos, geometry);
      ImGui::SetNextWindowSize(winScreenSize, geometry);

      ImGuiWindowFlags wflags = ImGuiWindowFlags_NoSavedSettings;
      if (win.props.noTitleBar) wflags |= ImGuiWindowFlags_NoTitleBar;
      if (win.props.noBackground) wflags |= ImGuiWindowFlags_NoBackground;
      if (win.props.noCollapse || !win.props.showCollapseArrow) wflags |= ImGuiWindowFlags_NoCollapse;
      if (win.props.noResize || fixedPosition) wflags |= ImGuiWindowFlags_NoResize;
      if (win.props.noMove || fixedPosition || (!previewMode_ && win.props.noTitleBar)) wflags |= ImGuiWindowFlags_NoMove;
      for (const auto& child : win.children)
        if (!minimized && child.visible && child.type == WidgetType::MenuBar && child.props.menuBarEdge == MenuBarEdge::Top)
          wflags |= ImGuiWindowFlags_MenuBar;

      const bool customTitle = NativePreview::usesCustomTitle(win);
      const std::string windowName = (customTitle ? std::string{} : win.label) +
        (previewMode_ ? "###canvas-preview_" : "###canvas_") + win.id;
      if (!previewMode_ && !win.props.noResize && selectedIds_.size() == 1 && selectedNodeId() == win.id) {
        const auto previous = canvasGeometry_.find(win.id);
        const auto* hovered = GImGui->HoveredWindow;
        const bool resizeInProgress = canvasController_.controlsWindowResize(win.id);
        if (resizeInProgress) wflags |= ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
        else if (!io.KeyCtrl && previous != canvasGeometry_.end() && hovered &&
                 hovered->RootWindow->ID == ImHashStr(windowName.c_str()) &&
                 ImRect(p0,visibleEnd).Contains(io.MousePos) &&
                 (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Left))) {
          const auto& bounds = previous->second;
          const auto grip = canvasWindowResizeDirection({bounds[0],bounds[1]},
            {bounds[0]+bounds[2],bounds[1]+bounds[3]},io.MousePos);
          if ((grip.x != 0 || grip.y != 0) && !hovered->RootWindow->Collapsed)
            wflags |= ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
        }
      }
      const bool open = ImGui::Begin(windowName.c_str(), nullptr, wflags);
      widgetShortcutFocus_ |= ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
      windowStyle.afterBegin();
      clipCanvasWindow(p0, visibleEnd);
      auto& renderer = previewMode_ ? previewRenderer_ : designRenderer_;
      renderer.drawWindowShadow(win, p0, visibleEnd, !previewMode_);
      if (!previewMode_) renderer.recordTitleBar(win);
      const auto titleHit = customTitle ? renderer.renderTitleBar(win, windowState) : TitleBarHit::None;
      const bool titleClicked = !win.props.noTitleBar && ImGui::GetCurrentWindow()->TitleBarRect().Contains(io.MousePos);
      if (!previewMode_ && titleHit != TitleBarHit::Widget && titleClicked && !io.KeyCtrl &&
          ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
          ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        selectNode(win.id);
      }
      if (open && !minimized) {
        ImVec2 curPos = ImGui::GetWindowPos();
        ImVec2 curSize = ImGui::GetWindowSize();
        const std::array<float, 4> observed{curPos.x, curPos.y, curSize.x, curSize.y};
        const auto previous = canvasGeometry_.find(win.id);
        const bool userGeometryChange = !synchronize && !fixedPosition && !restoreGeometry && previous != canvasGeometry_.end() &&
          previous->second != observed && ImGui::IsMouseDown(ImGuiMouseButton_Left) && ImGui::IsWindowFocused();
        // ImGui rounds positions and enforces minimum sizes. Merely displaying an
        // imported document must not rewrite its original coordinates/dimensions.
        if (userGeometryChange) {
          const auto position = [&](float coord, float origin) {
            const float logical = (coord - origin) / scale;
            return !previewMode_ && snapEnabled() ? std::round(logical / 8.0f) * 8.0f : logical;
          };
          const auto before = std::array<float, 4>{win.x, win.y, win.width, win.height};
          if (observed[0] != previous->second[0]) win.x = position(curPos.x, canvasOrigin_.x);
          if (observed[1] != previous->second[1]) win.y = position(curPos.y, canvasOrigin_.y);
          if (observed[2] != previous->second[2]) win.width = curSize.x / scale;
          if (observed[3] != previous->second[3]) win.height = curSize.y / scale;
          geometryChanged |= before != std::array<float, 4>{win.x, win.y, win.width, win.height};
        }
        canvasGeometry_[win.id] = observed;

        if (!previewMode_) designRenderer_.recordWindow(win,p0,visibleEnd);
        renderer.renderWindowBody(win);
        if (!previewMode_ && win.children.empty()) ImGui::TextDisabled("%s", surfaceText(StudioText::CanvasEmptyWindow));
      }
      ImGui::PopClipRect();
      ImGui::End();
    }
    io.FontGlobalScale = editorFontScale;
    ImGui::PopFont();
    ImGui::GetStyle() = editorStyle;
    if (previewWorkspace && !hasPreviewWindow) {
      const auto caption = ellipsizeUtf8(tr(StudioText::PreviewEmpty),std::max(1.f,visibleEnd.x-p0.x-16));
      const auto size = ImGui::CalcTextSize(caption.c_str());
      ImGui::GetWindowDrawList()->AddText({p0.x+std::max(0.f,(visibleEnd.x-p0.x-size.x)*.5f),
        p0.y+std::max(0.f,(visibleEnd.y-p0.y-size.y)*.5f)},ImGui::GetColorU32(ImGuiCol_TextDisabled),caption.c_str());
    }
    if (previewMode_) previewProject_ = std::move(editedCanvas);
    else if (geometryChanged) {
      commitInteractiveChange(editedCanvas);
      canvasNeedsSync_ = false; // Preserve an in-progress ImGui window drag.
    }
  } else designRenderer_.beginFrame(true, canvasScale());
  ImGui::End();
}

bool StudioApp::renderImageProperties(ImGuiNode& node, const StudioProject& edited) {
  auto& asset = node.props.imageAsset;
  ImGui::SeparatorText(surfaceText(StudioText::Image));
  if (asset) {
    const auto name = asset->find("name");
    if (name != asset->end() && name->is_string()) ImGui::TextWrapped("%s", name->get_ref<const std::string&>().c_str());
    if (ImGui::Button(surfaceLabel(StudioText::RemoveImage).c_str())) {
      asset.reset();
      imageError_.clear();
      return true;
    }
  }
  ImGui::SetNextItemWidth(-FLT_MIN);
  nativePathField("##ImagePath","",tr(StudioText::Browse),tr(StudioText::PickerUnavailable),
    imagePath_,FilePickMode::Open,imageError_,{".png",".jpg",".jpeg"},tr(StudioText::Path));
  ImGui::BeginDisabled(imagePath_.empty());
  const bool load = ImGui::Button(surfaceLabel(StudioText::ImportImage).c_str());
  ImGui::EndDisabled();
  if (load) {
    auto imported = importImage(pathFromUtf8(imagePath_));
    imageError_ = std::move(imported.error);
    if (imported.asset) {
      const auto previous = asset;
      asset = std::move(imported.asset);
      if (projectToJson(edited).dump(2).size() < ProjectJson::kMaxProjectBytes) {
        imagePath_.clear();
        return true;
      }
      asset = previous;
      imageError_ = "La imagen supera el espacio disponible en el JSON del proyecto.";
    }
  }
  if (!imageError_.empty()) ImGui::TextWrapped("%s", imageError_.c_str());
  return false;
}

void StudioApp::renderRightInspector(float x, float y, float w, float h) {
  if (std::exchange(focusWidgetInspector_, false)) {
    ImGui::SetNextWindowFocus();
    ImGui::SetNextWindowScroll(ImVec2(-1, 0));
  }
  if (beginWorkspacePanel(editorPanelWindows[static_cast<size_t>(EditorPanel::Inspector)], EditorPanel::Inspector,
        {x, y}, {w, h}) &&
      renderPanelHeading(StudioText::Inspector, EditorPanel::Inspector, layout_.inspector)) {
    widgetShortcutFocus_ |= ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);

    StudioProject edited = project_;
    bool discreteChange = false;
    ImGuiNode* sel = !selectedNodeId().empty() ? findNodeById(edited.nodes, selectedNodeId()) : nullptr;
    if (imageEditNode_ != selectedNodeId()) {
      imageEditNode_ = selectedNodeId();
      imagePath_.clear();
      imageError_.clear();
    }
    const bool designer = !previewMode_ && !widgetDraft_;
    if (designer) {
      const auto colors = workspacePanelColors(appearance_);
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{7,5});
      ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{8,StudioDesign::propertySpacing});
      ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,StudioDesign::border);
      ImGui::PushStyleColor(ImGuiCol_Header,colors.category);
      ImGui::PushStyleColor(ImGuiCol_HeaderHovered,colors.categoryHover);
      ImGui::PushStyleColor(ImGuiCol_HeaderActive,colors.categoryHover);
      ImGui::PushStyleColor(ImGuiCol_FrameBg,colors.input);
      ImGui::PushStyleColor(ImGuiCol_Border,colors.outline);
    }
    const float inset = designer ? StudioDesign::treeIndent : 0.f;
    if (sel && isEditableWidget(sel->id)) {
      const auto fieldLabel = [designer](std::string id) {
        return studioPropertyField(std::move(id),designer);
      };
      ImGui::InputText(fieldLabel(surfaceLabel(StudioText::WidgetLabel)).c_str(), &sel->label);
      ImGui::InputText(fieldLabel(surfaceLabel(StudioText::Variable)).c_str(), &sel->varName);
      ImGui::InputText(fieldLabel(surfaceLabel(StudioText::ImGuiId)).c_str(), &sel->imguiId);
      studioCheckbox(surfaceLabel(StudioText::Visible).c_str(), &sel->visible);
      const auto geometryField = [&](std::string id, float& value, float minimum, float maximum) {
        ImGui::DragFloat(fieldLabel(std::move(id)).c_str(),&value,1,minimum,maximum,
          designer ? "%.1f px" : "%.3f");
      };
      if (!designer || studioSectionHeader(label(StudioText::DesignerGeometry).c_str(),ImGuiTreeNodeFlags_DefaultOpen)) {
        const StudioIndent fields(inset);
        const bool roundStatus = isRoundStatusWidget(sel->type);
        geometryField(surfaceLabel(roundStatus ? StudioText::RoundWidgetDiameter : StudioText::Width),
          sel->width,roundStatus ? 16.f : -1.f,16000);
        if (!roundStatus) {
          geometryField(surfaceLabel(StudioText::Height),sel->height,0,16000);
          if (!isStatusWidget(sel->type)) ImGui::SetItemTooltip("%s",surfaceText(StudioText::WidthHint));
        }
        geometryField("X",sel->x,-16000,16000);
        geometryField("Y",sel->y,-16000,16000);
        studioCheckbox(surfaceLabel(StudioText::FreePosition).c_str(), &sel->useCursorPos);
        if (isFreeLayoutUtility(sel->type) && sel->type != WidgetType::Dummy && !sel->useCursorPos)
          studioCheckbox(surfaceLabel(StudioText::CustomSize).c_str(), &sel->props.utilityCustomSize);
      }
      const bool window = sel->type == WidgetType::Window;
      if (!designer || studioSectionHeader(label(window ? StudioText::TitleBar : StudioText::WidgetProperties).c_str(),
                                           ImGuiTreeNodeFlags_DefaultOpen)) {
        const StudioIndent fields(inset);
        if (designer) {
          const auto colors = workspacePanelColors(appearance_);
          ImGui::PushStyleColor(ImGuiCol_Header,colors.subsection);
        }
        discreteChange = renderWidgetProperties(*sel,plotEditor_,designer);
        if (designer) ImGui::PopStyleColor();
      }
      if (!designer || studioSectionHeader(label(StudioText::DesignerBehavior).c_str())) {
        const StudioIndent fields(inset);
        if (selectedIds_.size() > 1)
          ImGui::TextDisabled("%zu · %s", selectedIds_.size(), sel->label.c_str());
        ImGui::TextWrapped("%s", tr(isFreeLayoutUtility(sel->type) ? StudioText::FreeDragHint : StudioText::GeneralDragHint));
        studioCheckbox(surfaceLabel(StudioText::PaletteSameLine).c_str(), &sel->sameLine);
        geometryField(surfaceLabel(StudioText::SameLineSpacing),sel->sameLineSpacing,0,1000);
        geometryField(surfaceLabel(StudioText::Indent),sel->indent,0,1000);
        if (window) {
          studioCheckbox(surfaceLabel(StudioText::HideTitle).c_str(), &sel->props.noTitleBar);
          studioCheckbox(surfaceLabel(StudioText::PreventResize).c_str(), &sel->props.noResize);
          studioCheckbox(surfaceLabel(StudioText::PreventMove).c_str(), &sel->props.noMove);
        }
      }
      if (NativePreview::canRenderInTitleBar(sel->type)) {
        const auto location = locateNode(edited.nodes, sel->id);
        if (location && location->depth == 1) {
          studioCheckbox(surfaceLabel(StudioText::InTitle).c_str(), &sel->props.inTitleBar);
          if (sel->props.inTitleBar) renderTitlePosition(sel->props);
        }
      }
      if (isImageWidget(sel->type)) discreteChange |= renderImageProperties(*sel, edited);

      if (sel->type == WidgetType::MenuBar) {
        int edgeIdx = static_cast<int>(sel->props.menuBarEdge);
        const char* edges[] = {tr(StudioText::Top), tr(StudioText::Bottom), tr(StudioText::Left),
          tr(StudioText::Right), tr(StudioText::TitleBar), tr(StudioText::Free)};
        if (studioCombo(surfaceLabel(StudioText::MenuPlacement).c_str(),edgeIdx,edges)) {
          sel->props.menuBarEdge = static_cast<MenuBarEdge>(edgeIdx);
        }
        if (sel->props.menuBarEdge == MenuBarEdge::TitleBar) renderTitlePosition(sel->props);
      }

      ImGui::Spacing();
      if (ImGui::Button(surfaceLabel(StudioText::Duplicate).c_str()) && duplicateWidget(edited, sel->id))
        edited = project_;
      ImGui::SameLine();
      if (ImGui::Button(surfaceLabel(StudioText::Delete).c_str()) && deleteWidgets({selectedNodeId()}))
        edited = project_;
    } else {
      plotEditor_.reset();
      ImGui::TextWrapped("%s", tr(widgetDraft_ && sel ? StudioText::CanvasEmptyWindow : StudioText::SelectWidgetHint));
    }

    if (designer) {
      ImGui::PopStyleColor(5);
      ImGui::PopStyleVar(3);
    }
    if (!widgetDraft_) {
      ImGui::Spacing();
      ImGui::SeparatorText(surfaceText(StudioText::GlobalStyle));
      ImGui::SliderFloat(surfaceLabel(StudioText::WindowCorners).c_str(), &edited.style.windowRounding, 0.0f, 16.0f);
      ImGui::SliderFloat(surfaceLabel(StudioText::FrameCorners).c_str(), &edited.style.frameRounding, 0.0f, 16.0f);
      ImGui::ColorEdit4(surfaceLabel(StudioText::WindowBackground).c_str(), &edited.style.windowBg.r);
      ImGui::ColorEdit4(surfaceLabel(StudioText::ButtonBackground).c_str(), &edited.style.buttonColor.r);
    }
    if (discreteChange) commitChange(edited);
    else if (projectToJson(edited) != projectToJson(project_)) commitInteractiveChange(edited);
    const auto& report = previewMode_ ? previewRenderer_.report() : designRenderer_.report();
    if (!report.limitations.empty()) {
      ImGui::SeparatorText(surfaceText(StudioText::PreviewLimits));
      for (const auto& limitation : report.limitations) ImGui::TextWrapped("%s", limitation.c_str());
    }
  }
  ImGui::End();
}

void StudioApp::renderCodeActions(bool fileExplorer) {
  const bool compact = ImGui::GetContentRegionAvail().x < 450.0f;
  if (fileExplorer) ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{10,8});
  ImGui::SetNextItemWidth(compact ? 95.0f : fileExplorer ? 161.0f : 135.0f);
  const std::pair<TargetLanguage,const char*> languages[] = {
    {TargetLanguage::Cpp,"C++"},{TargetLanguage::Python,"Python"},
    {TargetLanguage::CSharp,"C#"},{TargetLanguage::Java,"Java"},{TargetLanguage::C,"C"},{TargetLanguage::Rust,"Rust"}
  };
  const char* selected = "C++";
  for (const auto& language : languages) if (codeLanguage_ == language.first) selected = language.second;
  if (beginStudioSelector("##Lenguaje",selected)) {
    for (const auto& language : languages)
      if (ImGui::Selectable(language.second,codeLanguage_ == language.first) && codeLanguage_ != language.first) {
        codeLanguage_ = language.first;
        codePreview_.reset();
        ideBundle_.reset();
      }
    ImGui::EndCombo();
  }
  const bool python = codeLanguage_ == TargetLanguage::Python;
  const bool csharp = codeLanguage_ == TargetLanguage::CSharp;
  const bool java = codeLanguage_ == TargetLanguage::Java;
  const bool c = codeLanguage_ == TargetLanguage::C;
  const bool rust = codeLanguage_ == TargetLanguage::Rust;
  if (fileExplorer && codeLanguage_ == TargetLanguage::Cpp) {
    ImGui::SameLine();
    ImGui::SetNextItemWidth(compact ? 95.0f : 183.0f);
    const auto renderer = ideCppRenderer_;
    selectCppRenderer("##IdeRenderer", ideCppRenderer_);
    if (ideCppRenderer_ != renderer) ideBundle_.reset();
  }
  if (!fileExplorer && codeLanguage_ == TargetLanguage::Cpp) {
    ImGui::SameLine();
    const char* modes[] = {".hpp", "Render()", tr(StudioText::FullSource)};
    int mode = static_cast<int>(cppMode_);
    ImGui::SetNextItemWidth(compact ? 115.0f : 135.0f);
    if (studioCombo("##Modo",mode,modes)) {
      cppMode_ = static_cast<CppEmitMode>(mode);
      codePreview_.reset();
    }
  }
  if (!compact) ImGui::SameLine();

  if (fileExplorer && !ideBundle_) {
    ideBundle_ = python ? generatePythonBundle(project_) : csharp ? generateCSharpBundle(project_) :
      java ? generateJavaBundle(project_) : c ? generateCBundle(project_) :
      rust ? generateRustBundle(project_) : [&] {
        if (const auto custom = customPreviewPath()) {
          const auto code = readTextFile(*custom, workspaceTextLimit);
          if (!code) { CppBundle failed; failed.generated.error = code.error; return failed; }
          return generateCppBundle(project_, ideCppRenderer_, code.text,activeProjectFont());
        }
        return generateCppBundle(project_,ideCppRenderer_,std::nullopt,activeProjectFont());
      }();
  }
  if (!fileExplorer && !codePreview_) {
    codePreview_ = python ? generatePythonCode(project_) : csharp ? generateCSharpCode(project_) :
      java ? generateJavaCode(project_) : c ? generateCCode(project_) :
      rust ? generateRustCode(project_) : generateCppDetailed(project_,cppMode_);
  }
  const auto& generated = fileExplorer ? ideBundle_->generated : *codePreview_;
  const bool wideExports = fileExplorer && ImGui::GetMainViewport()->Size.x >= 1280;
  const auto designerWidth = [](const std::string& caption) {
    return ImGui::CalcTextSize(caption.c_str(),nullptr,true).x + 36;
  };
  const auto exportButton = [wideExports,fileExplorer,&designerWidth](const std::string& caption, StudioGlyph icon, float width) {
    if (fileExplorer && !wideExports) return ImGui::Button(caption.c_str());
    if (!fileExplorer) {
      const float space = ImGui::GetContentRegionAvail().x;
      width = std::min(designerWidth(caption),space);
      const auto name = ellipsizeUtf8(caption.substr(0,caption.find("###")),std::max(1.f,width-34)) +
        caption.substr(caption.find("###"));
      ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign,{0,.5f});
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{28,5});
      const bool pressed = ImGui::Button(name.c_str(),{width,28});
      ImGui::PopStyleVar(2);
      const auto pos = ImGui::GetItemRectMin();
      studioGlyph(icon,{pos.x+6,pos.y+5.5f},17,ImGui::GetColorU32(ImGuiCol_Text));
      ImGui::SetItemTooltip("%s",caption.substr(0,caption.find("###")).c_str());
      return pressed;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign,{0,.5f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{40,8});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,7);
    const bool pressed = ImGui::Button(caption.c_str(),{width,36});
    ImGui::PopStyleVar(3);
    const auto start = ImGui::GetItemRectMin();
    const auto rect = ImGui::GetItemRectSize();
    studioGlyph(icon,{start.x+12,start.y+(rect.y-StudioDesign::iconSize)*.5f},StudioDesign::iconSize,
                ImGui::GetColorU32(ImGuiCol_Text));
    return pressed;
  };
  const bool overflow = fileExplorer && ImGui::GetMainViewport()->Size.x < 1280;
  if (overflow) {
    ImGui::SameLine();
    if (ImGui::Button(label(StudioText::Export).c_str())) ImGui::OpenPopup("##ExportCommands");
    if (!ImGui::BeginPopup("##ExportCommands")) { ImGui::PopStyleVar(); return; }
  }
  ImGui::BeginDisabled(!generated.error.empty());
  if (!fileExplorer && exportButton(surfaceLabel(StudioText::CopyCode),StudioGlyph::Copy,0))
    ImGui::SetClipboardText(generated.code.c_str());
  const auto exportCaption = std::string(tr(StudioText::Export)) + " " +
    (python ? "Python" : csharp ? ".NET" : java ? "Java" : c ? "C" : rust ? "Rust" : "CMake") + "…###ExportBundle";
  if (!overflow) sameLineIfFits(exportCaption.c_str(),wideExports ? 184.f : fileExplorer ? 0.f : designerWidth(exportCaption));
  if (exportButton(exportCaption,StudioGlyph::ExportCmake,184) && fileDialog_ == FileDialog::None) {
    fileDialog_ = python ? FileDialog::ExportPython : csharp ? FileDialog::ExportCSharp :
      java ? FileDialog::ExportJava : c ? FileDialog::ExportC : rust ? FileDialog::ExportRust : FileDialog::ExportCpp;
    if (fileDialog_ == FileDialog::ExportCpp)
      exportCppRenderer_ = fileExplorer ? ideCppRenderer_ : buildProfiles_.document().active().settings.cppRenderer;
    exportPath_.clear(); fileError_.clear(); openFilePopup_ = true;
  }
  if (!python && !csharp && !java && !c && !rust) {
    constexpr struct {
      StudioText text;
      FileDialog dialog;
      StudioGlyph icon;
      float width;
    } destinations[] = {
      {StudioText::ExportAndroid, FileDialog::ExportAndroid, StudioGlyph::Android, 195},
      {StudioText::ExportMacOS, FileDialog::ExportMacOS, StudioGlyph::DesktopExport, 192},
      {StudioText::ExportIOS, FileDialog::ExportIOS, StudioGlyph::IosExport, 164}
    };
    for (const auto& [text, dialog, icon, width] : destinations) {
      const auto caption = surfaceLabel(text);
      if (!overflow) sameLineIfFits(caption.c_str(),wideExports ? width : fileExplorer ? 0.f : designerWidth(caption));
      if (exportButton(caption,icon,width) && fileDialog_ == FileDialog::None) {
        fileDialog_ = dialog;
        exportPath_.clear(); fileError_.clear(); openFilePopup_ = true;
      }
    }
  }
  ImGui::EndDisabled();
  if (overflow) ImGui::EndPopup();
  if (fileExplorer) ImGui::PopStyleVar();
}

void StudioApp::renderCodeDrawer(float x, float y, float w, float h, bool fileExplorer) {
  bool open;
  if (fileExplorer) {
    ImGui::SetNextWindowPos({x, y});
    ImGui::SetNextWindowSize({w, h});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{9,1});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0);
    open = ImGui::Begin("##IdeWorkspace",nullptr,editorPanelFlags|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar(2);
  } else {
    open = beginWorkspacePanel(editorPanelWindows[static_cast<size_t>(EditorPanel::Code)], EditorPanel::Code, {x, y}, {w, h}) &&
      renderPanelHeading(StudioText::GeneratedCode, EditorPanel::Code, layout_.code);
  }
  if (open) {
    if (!fileExplorer) renderCodeActions(false);
    const auto& generated = fileExplorer ? ideBundle_->generated : *codePreview_;
    if (!generated.error.empty()) ImGui::TextWrapped("%s: %s", tr(StudioText::ErrorHeading), generated.error.c_str());
    if (!generated.diagnostics.empty())
      ImGui::TextWrapped("%s: %zu. %s", tr(StudioText::Warnings), generated.diagnostics.size(), tr(StudioText::CheckExportReport));

    if (fileExplorer) {
      renderIdeFiles(*ideBundle_);
    } else {
      const auto colors = workspacePanelColors(appearance_);
      ImGui::PushStyleColor(ImGuiCol_ChildBg,colors.well);
      ImGui::PushStyleColor(ImGuiCol_Border,colors.outline);
      if (ImGui::BeginChild("##CodeScroll",ImVec2(0,0),ImGuiChildFlags_Borders,ImGuiWindowFlags_HorizontalScrollbar))
        renderStudioCode(generatedHighlight_,generated.code,generatedLanguage(codeLanguage_),true);
      ImGui::EndChild();
      ImGui::PopStyleColor(2);
    }
  }
  ImGui::End();
}

void StudioApp::resetWorkspaceEditor() {
  ideDocumentClosed_ = false;
  ideCompactExplorer_ = false;
  workspaceSelection_.clear();
  workspaceOriginal_.clear();
  workspaceBuffer_.clear();
  workspaceError_.clear();
  workspaceText_ = false;
  showNewWorkspaceFile_ = false;
  workspaceFileList_.reset();
  launchCombinedPreview_ = false;
}

std::optional<std::filesystem::path> StudioApp::customPreviewPath() const {
  if (projectPath_.empty() || !workspaceIncludes(workspaceMetadata(project_), customPreviewFilename)) return {};
  std::error_code error;
  const auto root = std::filesystem::canonical(projectPath_.parent_path(), error);
  if (error) return {};
  return workspaceFile(root, customPreviewFilename);
}

bool StudioApp::saveWorkspaceFile() {
  if (!projectEditable_) { workspaceError_ = tr(StudioText::IsfsReadOnly); return false; }
  if (!workspaceDirty()) return true;
  std::error_code error;
  const auto root = std::filesystem::canonical(projectPath_.parent_path(), error);
  const auto path = error ? std::nullopt : workspaceFile(root, workspaceSelection_);
  const auto current = path ? readTextFile(*path, workspaceTextLimit) : TextFileResult{};
  if (!path || !current || current.text != workspaceOriginal_) {
    workspaceError_ = tr(StudioText::WorkspaceChanged);
    return false;
  }
  if (const auto result = writeTextFileAtomically(workspaceBuffer_, *path, workspaceTextLimit); !result) {
    workspaceError_ = result.error;
    return false;
  }
  workspaceOriginal_ = workspaceBuffer_;
  workspaceError_.clear();
  refreshIdeBundle_ = true;
  return true;
}

void StudioApp::startCombinedPreview() {
  if (nativeBuild_.busy()) return;
  const auto path = customPreviewPath();
  if (!path) return;
  if (workspaceDirty() && !saveWorkspaceFile()) { fileStatus_ = workspaceError_; return; }
  const auto file = readTextFile(*path, workspaceTextLimit);
  if (!file) { fileStatus_ = file.error; return; }
  auto settings = buildProfiles_.document().active().settings;
  settings.target = BuildTarget::Cpp;
  settings.cppRenderer = ideCppRenderer_;
  try {
    showBuildPanel_ = true;
    launchCombinedPreview_ = nativeBuild_.build(project_, defaultStudioStateDirectory() / "preview-builds", settings, file.text,activeProjectFont());
  } catch (const std::exception& error) { fileStatus_ = error.what(); }
}

void StudioApp::openWorkspaceFile(const std::string& name) {
  std::error_code error;
  const auto root = std::filesystem::canonical(projectPath_.parent_path(),error);
  const auto path = error ? std::nullopt : workspaceFile(root,name);
  const auto file = path ? readTextFile(*path,workspaceTextLimit) : TextFileResult{};
  workspaceSelection_ = name;
  workspaceError_ = path ? file.error : tr(StudioText::WorkspacePathInvalid);
  workspaceText_ = path && file && file.text.find('\0') == std::string::npos;
  workspaceOriginal_ = workspaceText_ ? file.text : "";
  workspaceBuffer_ = workspaceOriginal_;
  ideDocumentClosed_ = false;
}

#ifdef STUDIO_ISEP_LOCAL
void StudioApp::renderIsepSourceEditor() {
  const auto& path=isepAuthor_.opened;
  const auto location=pathToUtf8(path);
  ImGui::PushID(location.c_str());
  if (ImGui::BeginChild("##IsepAuthorSource",{0,150}))
    studioEditableCode(isepAuthor_.buffer,isepAuthorHighlight_,isepAuthorSemantic_,
                       studioFileKind(location).language,location,path.parent_path());
  ImGui::EndChild();
  ImGui::PopID();
}
#endif

void StudioApp::renderNewWorkspaceFile() {
  if (!projectEditable_) { workspaceError_ = tr(StudioText::IsfsReadOnly); return; }
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##NewWorkspaceName",tr(StudioText::WorkspaceFileName),&newWorkspaceName_);
  const bool starter = ImGui::SmallButton(label(StudioText::WorkspaceCustomCpp).c_str());
  if (starter) newWorkspaceName_ = customPreviewFilename;
  if (!starter && !ImGui::SmallButton(label(StudioText::WorkspaceCreateFile).c_str())) return;

  std::error_code error;
  const auto root = std::filesystem::canonical(projectPath_.parent_path(),error);
  const auto path = error ? std::nullopt : workspaceFile(root,newWorkspaceName_,true);
  if (!path) {
    workspaceError_ = tr(StudioText::WorkspacePathInvalid);
    return;
  }
  const std::string contents = newWorkspaceName_ == customPreviewFilename ?
    "#pragma once\n#include \"imgui.h\"\n\ninline void RenderStudioCustomUI() {\n"
    "    if (ImGui::Begin(\"Custom UI\")) ImGui::TextUnformatted(\"Hello from C++\");\n"
    "    ImGui::End();\n}\n" : "";
  if (const auto result = writeTextFileAtomically(contents,*path,workspaceTextLimit,false); !result) {
    workspaceError_ = result.error;
    return;
  }
  auto next = project_;
  auto metadata = workspaceMetadata(project_);
  if (!metadata["files"].is_array()) metadata["files"] = Json::array();
  metadata["files"].push_back(newWorkspaceName_);
  next.source["studioWorkspace"] = std::move(metadata);
  pendingWorkspaceMetadata_ = std::move(next);
  workspaceFileList_.reset();
  workspaceSelection_ = newWorkspaceName_;
  workspaceOriginal_ = workspaceBuffer_ = contents;
  workspaceText_ = true;
  workspaceError_.clear();
  ideDocumentClosed_ = false;
  showNewWorkspaceFile_ = false;
  ideCompactExplorer_ = false;
}

void StudioApp::renderIdeFiles(const CppBundle& bundle) {
  if (!ideDocumentClosed_ && !bundle.files.empty() && !bundle.files.contains(ideSelectedFile_)) {
    const char* primary[] = {"ui.hpp","studio_ui.h","main.py","StudioUI.cs","StudioUI.java","ui.rs"};
    ideSelectedFile_ = bundle.files.begin()->first;
    for (const auto* filename : primary) {
      if (bundle.files.contains(filename)) { ideSelectedFile_ = filename; break; }
    }
  }
  const float width = ImGui::GetContentRegionAvail().x;
  const bool compact = width < StudioDesign::ideCompactWidth;
  const bool explorer = compact ? ideCompactExplorer_ : ideExplorerVisible_;
  const bool document = !compact || !explorer;
  const auto colors = workspacePanelColors(appearance_);
  ImGui::PushStyleColor(ImGuiCol_ChildBg,colors.well);
  ImGui::PushStyleColor(ImGuiCol_Border,colors.outline);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,StudioDesign::panelRadius);
  if (explorer) {
    const float sidebar = compact ? width : std::min(StudioDesign::ideExplorerWidth,std::max(226.f,width*.30f));
    if (ImGui::BeginChild("##IdeFiles",{sidebar,0},ImGuiChildFlags_Borders,
        ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse))
      renderIdeExplorer(bundle,compact);
    ImGui::EndChild();
  }
  if (document) {
    if (explorer) ImGui::SameLine(0,StudioDesign::idePaneGap);
    if (ImGui::BeginChild("##IdeSource",{0,0},ImGuiChildFlags_Borders,
        ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse))
      renderIdeDocument(bundle,compact);
    ImGui::EndChild();
  }
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(2);
}

void StudioApp::renderIdeExplorer(const CppBundle& bundle, bool compact) {
  const auto colors = shellColors(appearance_);
  const auto surface = workspacePanelColors(appearance_);
  paintIdeHeader(surface);
  const auto pos = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  constexpr float button = 26.f;
  constexpr float gap = 5.f;
  const auto heading = ellipsizeUtf8(tr(StudioText::ProjectFiles),std::max(1.f,width-3*(button+gap)-34.f));
  studioGlyph(StudioGlyph::Folder,{pos.x+3,pos.y+3},18,ImGui::GetColorU32(ImGuiCol_CheckMark));
  auto* draw = ImGui::GetWindowDrawList();
  auto* font = StudioDesign::shellFont(StudioDesign::menuFont);
  draw->AddText(font,font->LegacySize,{pos.x+27,pos.y+4},ImGui::GetColorU32(ImGuiCol_Text),heading.c_str());
  ImGui::Dummy({std::max(1.f,width-3*(button+gap)),button});
  ImGui::SameLine(0,gap);
  ImGui::BeginDisabled(workspaceDirty());
  if (studioGlyphButton("###WorkspaceRefresh",StudioGlyph::Refresh,tr(StudioText::WorkspaceRefresh),{button,button})) {
    workspaceFileList_.reset();
    refreshIdeBundle_ = true;
    if (!workspaceSelection_.empty() && workspaceSelection_ != pathToUtf8(projectPath_.filename()))
      openWorkspaceFile(workspaceSelection_);
  }
  ImGui::EndDisabled();
  ImGui::SameLine(0,gap);
  ImGui::BeginDisabled(workspaceSelection_.empty() && (ideDocumentClosed_ || ideSelectedFile_.empty()));
  if (studioGlyphButton("###IdeExplorerCopyPath",StudioGlyph::Copy,tr(StudioText::IdeCopyPath),{button,button}))
    ImGui::SetClipboardText((workspaceSelection_.empty() ? ideSelectedFile_ : workspaceSelection_).c_str());
  ImGui::EndDisabled();
  ImGui::SameLine(0,gap);
  if (studioGlyphButton("###IdeHideFiles",StudioGlyph::Close,tr(StudioText::CloseEditorPanel),{button,button})) {
    if (compact) ideCompactExplorer_ = false;
    else ideExplorerVisible_ = false;
  }

  idePaneBody();
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{5,1});
  ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing,StudioDesign::treeIndent+6);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{5,6});
  ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(0,0,0,0));
  if (ImGui::BeginChild("##IdeTree")) {
    ImGui::BeginDisabled(workspaceDirty());
    if (!projectPath_.empty()) {
      const auto folder = pathToUtf8(projectPath_.parent_path().filename());
      if (ideTreeFolder("###WorkspaceFolder",folder.empty() ? project_.name : folder,ImGuiTreeNodeFlags_DefaultOpen)) {
        const auto projectName = pathToUtf8(projectPath_.filename());
        if (ideFileRow("###WorkspaceManifest",projectName,workspaceSelection_ == projectName,
                       pathToUtf8(projectPath_).c_str(),colors)) {
          workspaceSelection_ = projectName;
          workspaceText_ = false;
          workspaceError_.clear();
          ideDocumentClosed_ = false;
          ideCompactExplorer_ = false;
        }
        if (ImGui::SmallButton(label(StudioText::WorkspaceNewFile).c_str())) {
          showNewWorkspaceFile_ = !showNewWorkspaceFile_;
          newWorkspaceName_.clear();
        }
        if (!workspaceFileList_) workspaceFileList_ = workspaceFiles(projectPath_,workspaceMetadata(project_));
        const auto list = [&](const auto& self, auto begin, auto end, size_t prefix) -> void {
          while (begin != end) {
            const auto& [name,path] = *begin;
            const auto slash = name.find('/',prefix);
            if (slash == std::string::npos) {
              ImGui::PushID(name.c_str());
              if (ideFileRow("##IdeFile",std::string_view(name).substr(prefix),workspaceSelection_ == name,
                             pathToUtf8(path).c_str(),colors)) {
                openWorkspaceFile(name);
                ideCompactExplorer_ = false;
              }
              ImGui::PopID();
              ++begin;
            } else {
              const auto pathPrefix = name.substr(0,slash+1);
              const auto next = std::find_if(begin,end,[&](const auto& entry) { return !entry.first.starts_with(pathPrefix); });
              if (ideTreeFolder(pathPrefix.c_str(),std::string_view(name).substr(prefix,slash-prefix))) {
                self(self,begin,next,slash+1);
                ImGui::TreePop();
              }
              begin = next;
            }
          }
        };
        list(list,workspaceFileList_->begin(),workspaceFileList_->end(),0);
        ImGui::TreePop();
      }
      if (showNewWorkspaceFile_) renderNewWorkspaceFile();
    }
    if (ideTreeFolder("###GeneratedCode",tr(StudioText::GeneratedCode),ImGuiTreeNodeFlags_DefaultOpen)) {
      for (const auto& [name,content] : bundle.files) {
        ImGui::PushID(name.c_str());
        if (ideFileRow("##IdeFile",name,!ideDocumentClosed_ && workspaceSelection_.empty() && ideSelectedFile_ == name,
                       tr(StudioText::GeneratedCode),colors)) {
          workspaceSelection_.clear();
          workspaceText_ = false;
          workspaceError_.clear();
          ideSelectedFile_ = name;
          ideDocumentClosed_ = false;
          ideCompactExplorer_ = false;
        }
        ImGui::PopID();
      }
      ImGui::TreePop();
    }
    ImGui::EndDisabled();
  }
  ImGui::EndChild();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(3);
}

void StudioApp::renderIdeDocument(const CppBundle& bundle, bool compact) {
  const auto surface = workspacePanelColors(appearance_);
  paintIdeHeader(surface);
  if (compact || !ideExplorerVisible_) {
    if (studioGlyphButton("###IdeShowFiles",StudioGlyph::Folder,tr(StudioText::IdeShowFiles),{30,31})) {
      ideExplorerVisible_ = true;
      if (compact) ideCompactExplorer_ = true;
    }
    ImGui::SameLine(0,6);
  }
  const bool workspace = !workspaceSelection_.empty();
  const bool manifest = workspace && workspaceSelection_ == pathToUtf8(projectPath_.filename());
  const auto selected = bundle.files.find(ideSelectedFile_);
  const bool generated = !ideDocumentClosed_ && !workspace && selected != bundle.files.end();
  if (!workspace && !generated) {
    ImGui::TextDisabled("%s",tr(StudioText::IdeChooseDocument));
    return;
  }
  const auto& name = workspace ? workspaceSelection_ : selected->first;
  const auto origin = workspace ? pathToUtf8(projectPath_.parent_path() / pathFromUtf8(name)) :
    std::string(tr(StudioText::GeneratedCode))+" / "+name;
  const bool binary = generated && (name.ends_with(".bin") || selected->second.find('\0') != std::string::npos);
  const bool canCopy = (generated && !binary) || workspaceText_ || manifest;
  const auto copy = [&] {
    if (manifest) ImGui::SetClipboardText(projectToJson(project_).dump(2).c_str());
    else if (workspaceText_) ImGui::SetClipboardText(workspaceBuffer_.c_str());
    else if (generated && !binary) ImGui::SetClipboardText(selected->second.c_str());
  };
  if (studioDocumentTab(name,origin.c_str(),ImGui::GetContentRegionAvail().x*.62f,
                        workspaceDirty(),tr(StudioText::IdeCloseDocument))) {
    workspaceSelection_.clear();
    workspaceText_ = false;
    workspaceOriginal_.clear();
    workspaceBuffer_.clear();
    workspaceError_.clear();
    ideDocumentClosed_ = true;
    return;
  }
  ImGui::SameLine(0,10);
  if (canCopy) {
    const bool wideCopy = ImGui::GetContentRegionAvail().x > 185.f;
    if (wideCopy) {
      const auto caption = label(StudioText::CopyCode);
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{29,5});
      ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign,{0,.5f});
      const bool pressed = ImGui::Button(caption.c_str(),{ImGui::CalcTextSize(tr(StudioText::CopyCode)).x+40,31});
      ImGui::PopStyleVar(2);
      const auto pos = ImGui::GetItemRectMin();
      studioGlyph(StudioGlyph::Copy,{pos.x+7,pos.y+7},17,ImGui::GetColorU32(ImGuiCol_Text));
      if (pressed) copy();
    } else if (studioGlyphButton("###CopyCode",StudioGlyph::Copy,tr(StudioText::CopyCode),{31,31})) copy();
    ImGui::SameLine(0,2);
  }
  if (studioGlyphButton("###IdeCopyOptions",StudioGlyph::ChevronDown,tr(StudioText::IdeCopyOptions),{27,31}))
    ImGui::OpenPopup("##IdeCopy");
  if (ImGui::BeginPopup("##IdeCopy")) {
    if (ImGui::MenuItem(label(StudioText::CopyCode).c_str(),nullptr,false,canCopy)) copy();
    if (ImGui::MenuItem(label(StudioText::IdeCopyPath).c_str())) ImGui::SetClipboardText(name.c_str());
    ImGui::EndPopup();
  }

  idePaneBody();
  if (!workspaceError_.empty()) ImGui::TextWrapped("%s",workspaceError_.c_str());
  if (workspaceText_) {
    ImGui::BeginDisabled(!workspaceDirty());
    if (ImGui::Button(label(StudioText::WorkspaceSaveFile).c_str())) saveWorkspaceFile();
    sameLineIfFits(tr(StudioText::DiscardChanges));
    if (ImGui::Button(label(StudioText::DiscardChanges).c_str())) {
      workspaceBuffer_ = workspaceOriginal_;
      workspaceError_.clear();
    }
    ImGui::EndDisabled();
    ImGui::PushID(workspaceSelection_.c_str());
    ImGui::PushStyleColor(ImGuiCol_FrameBg,shellMix(surface.well,surface.input,.25f));
    const auto path = pathToUtf8(projectPath_.parent_path()/pathFromUtf8(workspaceSelection_));
    if (projectEditable_)
      studioEditableCode(workspaceBuffer_,workspaceHighlight_,semanticHighlight_,studioFileKind(name).language,
                         path,projectPath_.parent_path());
    else renderStudioCode(workspaceHighlight_, workspaceOriginal_, studioFileKind(name).language);
    ImGui::PopStyleColor();
    ImGui::PopID();
  } else if (manifest || generated) {
    ImGui::PushID(name.c_str());
    if (ImGui::BeginChild("##IdeFileContents",{0,0},ImGuiChildFlags_None,ImGuiWindowFlags_HorizontalScrollbar)) {
      if (manifest) renderStudioCode(generatedHighlight_,projectToJson(project_).dump(2),Code::Language::Text);
      else if (binary) ImGui::Text("%s (%zu B)",tr(StudioText::BinaryResource),selected->second.size());
      else renderStudioCode(generatedHighlight_,selected->second,studioFileKind(name).language);
    }
    ImGui::EndChild();
    ImGui::PopID();
  } else if (workspaceError_.empty()) ImGui::TextUnformatted(tr(StudioText::BinaryResource));
}

void StudioApp::renderBuildWindow() {
  ImGui::SetNextWindowSize(ImVec2(820,620),ImGuiCond_FirstUseEver);
  if (ImGui::Begin(surfaceLabel(StudioText::BuildPanel).c_str(),&showBuildPanel_)) {
    ImGui::TextWrapped("%s", surfaceText(StudioText::BuildHint));
    bool preparingIsep = false;
#ifdef STUDIO_ISEP_LOCAL
    preparingIsep = isepBuildJob_.valid() || generatorJob_.valid();
#endif
    ImGui::BeginDisabled(nativeBuild_.busy() || preparingIsep);
    auto& profiles = buildProfiles_.document();
    if (beginStudioSelector(surfaceLabel(StudioText::Profile).c_str(),profiles.active().name.c_str())) {
      for (const auto& entry : profiles.profiles) {
        ImGui::PushID(entry.id.c_str());
        if (ImGui::Selectable(entry.name.c_str(),profiles.activeId == entry.id)) profiles.activeId = entry.id;
        ImGui::PopID();
      }
      ImGui::EndCombo();
    }
    ImGui::BeginDisabled(profiles.profiles.size() >= kMaxBuildProfiles);
    if (ImGui::Button(surfaceLabel(StudioText::DuplicateProfile).c_str())) {
      auto copy = profiles.active(); copy.id = nextId("profile"); copy.name += " (copia)";
      profiles.activeId = copy.id; profiles.profiles.push_back(std::move(copy));
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(profiles.profiles.size() <= 1);
    if (ImGui::Button(surfaceLabel(StudioText::DeleteProfile).c_str())) {
      const auto id = profiles.activeId;
      profiles.profiles.erase(std::remove_if(profiles.profiles.begin(),profiles.profiles.end(),[&](const BuildProfile& p) { return p.id == id; }),profiles.profiles.end());
      profiles.activeId = profiles.profiles.front().id;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!persistenceEnabled_ || !buildProfiles_.writable());
    if (ImGui::Button(surfaceLabel(StudioText::SaveProfiles).c_str())) {
      const auto result = buildProfiles_.save();
      buildProfileStatus_ = result ? std::string(tr(StudioText::SavedStatus)) + pathToUtf8(buildProfiles_.path()) : result.error;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!persistenceEnabled_ || buildProfiles_.path().empty());
    if (ImGui::Button(surfaceLabel(StudioText::ReloadProfiles).c_str())) {
      const auto path = buildProfiles_.path();
      const bool loaded = buildProfiles_.load(path,pathToUtf8(std::filesystem::current_path() / "build" / "studio-projects"));
      buildProfileStatus_ = loaded ? tr(StudioText::ProfilesRestored) : buildProfiles_.error();
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("%s", surfaceText(StudioText::ProfilesHint));
    if (!buildProfileStatus_.empty()) ImGui::TextWrapped("%s",buildProfileStatus_.c_str());
    if (ImGui::Button(surfaceLabel(StudioText::ImportProfile).c_str())) {
      const auto result = projectBuildProfile(project_);
      if (!result) buildProfileStatus_ = result.error;
      else if (profiles.profiles.size() >= kMaxBuildProfiles) buildProfileStatus_ = tr(StudioText::ProfileLimit);
      else {
        auto copy = *result.profile; copy.id = nextId("profile");
        profiles.activeId = copy.id; profiles.profiles.push_back(std::move(copy));
        buildProfileStatus_ = tr(StudioText::ProfileImported);
      }
    }
    ImGui::SameLine();
    if (ImGui::Button(surfaceLabel(StudioText::EmbedProfile).c_str())) {
      const auto result = attachBuildProfile(project_,profiles.active());
      if (result.project) { commitChange(*result.project); buildProfileStatus_ = tr(StudioText::ProfileEmbedded); }
      else buildProfileStatus_ = result.error;
    }
    ImGui::TextDisabled("%s", surfaceText(StudioText::EmbedProfileHint));
    auto& profile = profiles.active();
    auto& buildSettings_ = profile.settings;
    auto& buildWorkspace_ = profile.workspace;
#ifdef STUDIO_ISEP_LOCAL
    const bool generatorProfile = profileHasGenerator(profile);
#else
    constexpr bool generatorProfile = false;
#endif
#ifdef STUDIO_ISEP_LOCAL
    if (profileHasGenerator(profile)) {
      const auto &p = profile.source.at("isepGenerator");
      const auto name = p.is_object() ? p.value("id",Json()).dump() : p.dump();
      ImGui::TextWrapped("%s · %s",tr(StudioText::IsepGeneratorProfile),name.c_str());
      if (ImGui::Button(tr(StudioText::IsepClearGenerator))) profile.source.erase("isepGenerator");
    }
    const bool packaged = profileHasIsepInputs(profile);
    if (packaged) {
      ImGui::TextUnformatted(tr(StudioText::IsepProfileInputs));
      const auto &pins = profile.source.at("isepInputs");
      if (pins.is_object())
        for (const auto &[category,pin] : pins.items()) {
          const auto item = pin.is_object() ? pin.value("id",Json()).dump() + " " + pin.value("version",Json()).dump() : pin.dump();
          ImGui::TextWrapped("%s · %s",category.c_str(),item.c_str());
        }
      if (ImGui::Button(tr(StudioText::IsepClearBuildInputs))) profile.source.erase("isepInputs");
    }
#endif
    const auto pathField = [&](StudioText key,std::string& value,FilePickMode mode,const char* hint = "") {
      nativePathField(surfaceLabel(key).c_str(),tr(key),tr(StudioText::Browse),tr(StudioText::PickerUnavailable),
        value,mode,buildProfileStatus_,{},hint);
    };
    ImGui::InputText(surfaceLabel(StudioText::ProfileName).c_str(),&profile.name);
    pathField(StudioText::WorkingDirectory,buildWorkspace_,FilePickMode::Directory);
    const auto* font = activeProjectFont();
    if (!generatorProfile) {
      if (beginStudioSelector(surfaceLabel(StudioText::BuildTarget).c_str(),buildTargetLabel(buildSettings_.target))) {
        for (const auto target : {BuildTarget::Cpp,BuildTarget::C,BuildTarget::CSharp,BuildTarget::Python,BuildTarget::Java,BuildTarget::Rust})
          if (ImGui::Selectable(buildTargetLabel(target),target == buildSettings_.target)) {
            if (target != buildSettings_.target) toolchainStatus_.clear();
            buildSettings_.target = target;
            if (target == BuildTarget::Rust && buildSettings_.configuration != "Release")
              buildSettings_.configuration = "Debug";
          }
        ImGui::EndCombo();
      }
      const bool c = buildSettings_.target == BuildTarget::C;
      const bool csharp = buildSettings_.target == BuildTarget::CSharp;
      const bool python = buildSettings_.target == BuildTarget::Python;
      const bool java = buildSettings_.target == BuildTarget::Java;
      const bool rust = buildSettings_.target == BuildTarget::Rust;
      if (buildSettings_.target == BuildTarget::Cpp)
        selectCppRenderer(surfaceLabel(StudioText::CppRenderer),buildSettings_.cppRenderer);
      if (rust) {
        pathField(StudioText::CargoExecutable,buildSettings_.cargo,FilePickMode::Open,tr(StudioText::AutoDetectHint));
        studioCheckbox(surfaceLabel(StudioText::CargoCache).c_str(),&buildSettings_.rustOffline);
        ImGui::TextWrapped("%s", surfaceText(StudioText::RustDepsHint));
      } else if (java) {
        pathField(StudioText::JdkDirectory,buildSettings_.jdkHome,FilePickMode::Directory,tr(StudioText::JdkPathHint));
        pathField(StudioText::JarDirectory,buildSettings_.javaBinding,FilePickMode::Directory);
        ImGui::TextWrapped("%s", surfaceText(StudioText::JavaDepsHint));
      } else if (python) {
        pathField(StudioText::CPythonExecutable,buildSettings_.python,FilePickMode::Open);
        pathField(StudioText::BindingPath,buildSettings_.pythonBinding,FilePickMode::Directory,tr(StudioText::PythonBindingHint));
        ImGui::TextWrapped("%s", surfaceText(StudioText::PythonDepsHint));
      } else if (csharp) {
        pathField(StudioText::DotnetExecutable,buildSettings_.dotnet,FilePickMode::Open);
        ImGui::TextWrapped("%s", surfaceText(StudioText::DotnetDepsHint));
      } else {
        nativePathField("##CmakeExecutable","CMake",tr(StudioText::Browse),tr(StudioText::PickerUnavailable),
          buildSettings_.cmake,FilePickMode::Open,buildProfileStatus_);
        ImGui::InputTextWithHint(surfaceLabel(StudioText::CMakeGenerator).c_str(),tr(StudioText::GeneratorHint),&buildSettings_.generator);
        pathField(StudioText::CppCompiler,buildSettings_.compiler,FilePickMode::Open,tr(StudioText::CompilerHint));
        if (c) pathField(StudioText::CCompiler,buildSettings_.cCompiler,FilePickMode::Open,tr(StudioText::CompilerHint));
        if (!c && buildSettings_.cppRenderer == CppRenderer::Vulkan) {
          pathField(StudioText::VulkanSdkDirectory,buildSettings_.vulkanRoot,FilePickMode::Directory,tr(StudioText::AutoDetectHint));
          ImGui::TextWrapped("%s",surfaceText(StudioText::VulkanDependencies));
        }
      }
      if (!python && !java && beginStudioSelector(surfaceLabel(StudioText::BuildConfig).c_str(),buildSettings_.configuration.c_str())) {
        for (const auto* config : {"Debug","Release","RelWithDebInfo","MinSizeRel"})
          if ((!rust || std::string_view(config) == "Debug" || std::string_view(config) == "Release") &&
              ImGui::Selectable(config,buildSettings_.configuration == config)) buildSettings_.configuration = config;
        ImGui::EndCombo();
      }
      if (ImGui::Button(surfaceLabel(StudioText::DetectTools).c_str())) {
        const auto found = detectToolchain();
        const auto pathOrStatus = [&](const std::filesystem::path& path, StudioText status = StudioText::MissingTool) {
          return path.empty() ? std::string(tr(status)) : pathToUtf8(path);
        };
        if (rust) {
          const auto cargo = RustBuild::findCargo(buildSettings_.cargo);
          toolchainStatus_ = "Cargo: " + pathOrStatus(cargo);
        } else if (java) {
          const auto tools = JavaBuild::findTools(buildSettings_.jdkHome);
          toolchainStatus_ = "javac: " + pathOrStatus(tools.javac) + "\njava: " + pathOrStatus(tools.java);
        } else if (python) {
          if (!found.python.empty()) buildSettings_.python = pathToUtf8(found.python);
          toolchainStatus_ = "Python (PATH): " + pathOrStatus(found.python);
        } else if (csharp) {
          if (!found.dotnet.empty()) buildSettings_.dotnet = pathToUtf8(found.dotnet);
          toolchainStatus_ = "dotnet: " + pathOrStatus(found.dotnet);
        } else {
          if (!found.cmake.empty()) buildSettings_.cmake = pathToUtf8(found.cmake);
          toolchainStatus_ = "CMake: " + pathOrStatus(found.cmake) +
            "\nC++ (PATH): " + pathOrStatus(found.compiler, StudioText::DetectByCmake) +
            "\nC (PATH): " + pathOrStatus(found.cCompiler, StudioText::DetectByCmake);
        }
      }
      if (!toolchainStatus_.empty()) ImGui::TextWrapped("%s",toolchainStatus_.c_str());
      if (!python && !csharp && !java && !rust && studioSectionHeader(surfaceLabel(StudioText::LocalDependencies).c_str())) {
        pathField(StudioText::GlfwSources,buildSettings_.glfwSource,FilePickMode::Directory);
        if (c) {
          ImGui::TextWrapped("%s", surfaceText(StudioText::CimguiDepsHint));
          pathField(StudioText::CimguiSources,buildSettings_.cimguiSource,FilePickMode::Directory);
          pathField(StudioText::CimguiDearImGui,buildSettings_.cImguiSource,FilePickMode::Directory);
        } else {
          ImGui::TextWrapped("%s", surfaceText(StudioText::CppDepsHint));
          pathField(StudioText::ImguiSources,buildSettings_.imguiSource,FilePickMode::Directory);
        }
      }
      if (!project_.projectFontId.empty()) {
        ImGui::TextWrapped("%s · %s",tr(StudioText::ProjectFontsCurrent),
          font ? font->name.c_str() : tr(StudioText::ProjectFontMissing));
        const auto policy = buildSettings_.target != BuildTarget::Cpp ? StudioText::ProjectFontExportUnsupported :
          font && font->canDistribute() ? StudioText::ProjectFontExportIncluded : StudioText::ProjectFontExportOmitted;
        ImGui::TextWrapped("%s",tr(policy));
      }
    }
    if (ImGui::Button(surfaceLabel(StudioText::CompileNow).c_str())) {
#ifdef STUDIO_ISEP_LOCAL
      if (profileHasGenerator(profile)) requestGenerator(profile,GeneratorOperation::Build);
      else if (profileHasIsepInputs(profile)) requestIsepBuild(profile,false);
      else
#endif
        nativeBuild_.build(project_,pathFromUtf8(buildWorkspace_),buildSettings_,std::nullopt,font);
    }
    ImGui::SameLine();
    const bool canRun =
#ifdef STUDIO_ISEP_LOCAL
      profileHasGenerator(profile) ? canRunGenerator(profile) :
      profileHasIsepInputs(profile) ? nativeBuild_.canRun(project_) :
#endif
      nativeBuild_.canRun(project_,buildSettings_,pathFromUtf8(buildWorkspace_));
    ImGui::BeginDisabled(!canRun);
    if (ImGui::Button(surfaceLabel(StudioText::RunNow).c_str())) {
#ifdef STUDIO_ISEP_LOCAL
      if (profileHasGenerator(profile)) requestGenerator(profile,GeneratorOperation::Run);
      else if (profileHasIsepInputs(profile)) requestIsepBuild(profile,true);
      else
#endif
        nativeBuild_.run(project_,buildSettings_,pathFromUtf8(buildWorkspace_));
    }
    ImGui::SameLine();
#ifdef STUDIO_ISEP_LOCAL
    if (!profileHasGenerator(profile))
#endif
    if (ImGui::Button(surfaceLabel(StudioText::TestStartup).c_str())) {
#ifdef STUDIO_ISEP_LOCAL
      if (profileHasIsepInputs(profile)) requestIsepBuild(profile,true,true);
      else
#endif
        nativeBuild_.run(project_,buildSettings_,pathFromUtf8(buildWorkspace_),true);
    }
    ImGui::EndDisabled();
#ifdef STUDIO_ISEP_LOCAL
    if (profileHasGenerator(profile) && ImGui::Button(tr(StudioText::IsepExportGenerator)))
      requestGenerator(profile,GeneratorOperation::Export);
#endif
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!nativeBuild_.busy() && !preparingIsep);
    if (ImGui::Button(surfaceLabel(StudioText::StopBuild).c_str())) {
#ifdef STUDIO_ISEP_LOCAL
      if (isepBuildCancel_) isepBuildCancel_->store(true);
      if (generatorCancel_) generatorCancel_->store(true);
#endif
      nativeBuild_.cancel();
    }
    ImGui::EndDisabled();
    ImGui::Text("%s: %s", tr(StudioText::Status), tr(buildStatusText(nativeBuild_.phase())));
    if (nativeBuild_.exitCode()) ImGui::Text("%s: %d", tr(StudioText::ExitCode), *nativeBuild_.exitCode());
    if (!nativeBuild_.executable().empty() && !canRun && !nativeBuild_.busy())
      ImGui::TextWrapped("%s", surfaceText(StudioText::RebuildHint));
#ifdef STUDIO_ISEP_LOCAL
    if (!isepBuildError_.empty()) ImGui::TextWrapped("%s",isepBuildError_.c_str());
    if (!generatorStatus_.empty()) ImGui::TextWrapped("%s",generatorStatus_.c_str());
#endif
    if (!nativeBuild_.error().empty()) ImGui::TextWrapped("%s",nativeBuild_.error().c_str());
    if (!nativeBuild_.sourceDirectory().empty())
      ImGui::TextWrapped("%s: %s", tr(StudioText::OutputPath), pathToUtf8(nativeBuild_.sourceDirectory()).c_str());
    if (studioSectionHeader(("Diagnosticos ("+std::to_string(nativeBuild_.diagnostics().size())+")###BuildDiagnostics").c_str())) {
      ImGui::BeginChild("DiagnosticsList",ImVec2(0,170),true);
      ImGui::TextDisabled("%s", surfaceText(StudioText::BuildLogHint));
      const bool currentBuild = nativeBuild_.matches(project_);
      size_t index = 0;
      for (const auto& d : nativeBuild_.diagnostics()) {
        ImGui::PushID(static_cast<int>(index++));
        auto summary = d.message.substr(0,d.message.find('\n')); if (summary.size() > 180) summary = summary.substr(0,180)+"...";
        const bool expanded = ImGui::TreeNode("##Diagnostic","[%s] %s:%zu %s",diagnosticSeverityLabel(d.severity),pathToUtf8(d.file.filename()).c_str(),d.line,summary.c_str());
        if (expanded) {
        ImGui::TextWrapped("[%s] %s%s%s",d.stage.c_str(),d.code.c_str(),d.code.empty()?"":": ",d.message.c_str());
        if (!d.file.empty()) ImGui::TextWrapped("%s:%zu:%zu",pathToUtf8(d.file).c_str(),d.line,d.column);
        const bool mapped = !d.nodeId.empty() && currentBuild && findNodeById(project_.nodes,d.nodeId);
        if (!d.nodeId.empty()) {
          ImGui::BeginDisabled(!mapped);
          if (ImGui::SmallButton(surfaceLabel(StudioText::SelectWidget).c_str())) { selectNode(d.nodeId); previewMode_ = false; ideOpen_ = false; }
          ImGui::EndDisabled();
          if (!mapped) ImGui::TextDisabled("%s", surfaceText(StudioText::MissingDiagnosticWidget));
        }
        const auto source = nativeBuild_.diagnosticSource(d);
        if (source && ImGui::SmallButton(surfaceLabel(StudioText::ShowExportedCode).c_str())) {
          diagnosticSourceLines_.clear(); std::istringstream lines(*source); std::string line;
          while (std::getline(lines,line)) diagnosticSourceLines_.push_back(line);
          diagnosticSourceTitle_ = pathToUtf8(d.file); diagnosticSourceLine_ = d.line;
          showDiagnosticSource_ = true; scrollDiagnosticSource_ = true;
        }
        ImGui::TreePop(); }
        ImGui::PopID();
      }
      ImGui::EndChild();
    }
    ImGui::BeginChild("BuildOutput",ImVec2(0,0),true,ImGuiWindowFlags_HorizontalScrollbar);
    const bool atEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
    const auto& log = nativeBuild_.log();
    ImGui::TextUnformatted(log.data(),log.data()+log.size());
    if (atEnd) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
  }
  ImGui::End();
}

void StudioApp::renderDiagnosticSource() {
  ImGui::SetNextWindowSize(ImVec2(860,520),ImGuiCond_FirstUseEver);
  if (ImGui::Begin(surfaceLabel(StudioText::BuildSource).c_str(),&showDiagnosticSource_)) {
    ImGui::TextWrapped("%s",diagnosticSourceTitle_.c_str());
    ImGui::TextWrapped("%s", surfaceText(StudioText::BuildSourceHint));
    ImGui::BeginChild("DiagnosticSourceLines",ImVec2(0,0),true,ImGuiWindowFlags_HorizontalScrollbar);
    const float height = ImGui::GetTextLineHeightWithSpacing();
    if (scrollDiagnosticSource_) {
      ImGui::SetScrollY(std::max(0.0f,(static_cast<float>(diagnosticSourceLine_)-4)*height));
      scrollDiagnosticSource_ = false;
    }
    ImGuiListClipper clipper; clipper.Begin(static_cast<int>(diagnosticSourceLines_.size()),height);
    while (clipper.Step()) for (int i=clipper.DisplayStart;i<clipper.DisplayEnd;++i) {
      const bool selected = static_cast<size_t>(i)+1 == diagnosticSourceLine_;
      if (selected) ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(1,0.7f,0.2f,1));
      ImGui::Text("%6d",i+1); ImGui::SameLine(); ImGui::TextUnformatted(diagnosticSourceLines_[static_cast<size_t>(i)].c_str());
      if (selected) ImGui::PopStyleColor();
    }
    ImGui::EndChild();
  }
  ImGui::End();
}

void StudioApp::renderVersionHistoryWindow() {
  SecondaryWindow window(surfaceLabel(StudioText::HistoryPanel).c_str(), showHistoryPanel_, {570,540}, appearance_);
  if (window) {
    secondaryHeading(tr(StudioText::HistoryPanel),StudioGlyph::Clock,appearance_);
    ImGui::InputTextWithHint("##SnapLabel", "Nombre de snapshot...", snapshotLabelBuf_,
                             sizeof(snapshotLabelBuf_));
    ImGui::SameLine();
    if (ImGui::Button(surfaceLabel(StudioText::Save).c_str())) {
      captureSnapshot(snapshotLabelBuf_, SnapshotKind::Manual);
      snapshotLabelBuf_[0] = '\0';
    }

    ImGui::Separator();
    for (const auto& snap : snapshots_.snapshots()) {
      ImGui::PushID(snap.id.c_str());
      ImGui::Text("[%s] %s", snapshotKindLabel(snap.kind).c_str(), snap.label.c_str());
      ImGui::TextDisabled("%d vent. · %d widgets · %s", snap.windowCount, snap.widgetCount,
                          snapshots_.describeDiff(snap, project_).c_str());
      if (ImGui::SmallButton(surfaceLabel(StudioText::RestoreSnapshot).c_str())) {
        auto restored = snapshots_.revertToSnapshot(snap.id, project_);
        historyDirty_ = true; recoveryDirty_ = true;
        if (restored.has_value()) {
          auto design = *restored;
          if (const auto& metadata = workspaceMetadata(project_); !metadata.empty())
            design.source["studioWorkspace"] = metadata;
          else if (design.source.is_object()) design.source.erase("studioWorkspace");
          commitChange(design);
          selectNode(project_.nodes.empty() ? "" : project_.nodes.front().id);
          persistSession();
          ImGui::PopID();
          break;
        }
      }
      ImGui::SameLine();
      if (ImGui::SmallButton(surfaceLabel(StudioText::Delete).c_str())) {
        snapshots_.deleteSnapshot(snap.id);
        historyDirty_ = true; recoveryDirty_ = true;
        persistSession();
        ImGui::PopID();
        break;
      }
      ImGui::Separator();
      ImGui::PopID();
    }
  }
}

}  // namespace ImGuiStudio

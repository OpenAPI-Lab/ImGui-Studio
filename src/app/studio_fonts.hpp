#pragma once

#include "imgui.h"
#include "../editor/studio_design.hpp"
#include "imguistudio/project/studio_session_store.hpp"
#include "imguistudio/project/studio_project_fonts.hpp"

#include <cstring>
#include <map>

namespace ImGuiStudio {

inline void loadStudioIcons(ImFontAtlas& atlas) {
  static const unsigned char tabler[] = {
#include "studio_tabler_outline.inc"
  };
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;
  std::snprintf(config.Name,sizeof(config.Name),"%s",studioIconFontName);
  atlas.AddFontFromMemoryTTF(const_cast<unsigned char*>(tabler),sizeof(tabler),
    studioIconFontPixels,&config,studioIconRanges);
}

using StudioFontInputs = std::map<std::filesystem::path, std::pair<void*, int>>;

inline ImFont* loadStudioFont(ImFontAtlas& atlas, StudioFontInputs& inputs,
                              const std::vector<std::filesystem::path>& candidates,
                              const ImWchar* ranges, bool merge, float size,
                              const char* name, const ImWchar* excluded) {
  for (const auto& file : candidates) {
    if (file.empty()) continue;
    ImFontConfig config;
    config.MergeMode = merge;
    config.GlyphExcludeRanges = excluded;
    config.OversampleH = name ? 2 : 1;
    config.OversampleV = 1;
    if (name) std::snprintf(config.Name,sizeof(config.Name),"%s",name);
    config.Flags |= ImFontFlags_NoLoadError;
    if (const auto found = inputs.find(file); found != inputs.end()) {
      config.FontDataOwnedByAtlas = false;
      if (auto* font = atlas.AddFontFromMemoryTTF(found->second.first,found->second.second,size,&config,ranges))
        return font;
      continue;
    }
    const auto bytes = readTextFile(file, 64 * 1024 * 1024);
    if (!bytes || bytes.text.size() <= 100) continue;
    const auto* header = bytes.text.data();
    if (std::memcmp(header, "ttcf", 4) && std::memcmp(header, "OTTO", 4) &&
        std::memcmp(header, "\0\1\0\0", 4)) continue;
    auto* data = ImGui::MemAlloc(bytes.text.size());
    if (!data) continue;
    std::memcpy(data,header,bytes.text.size());
    const auto sizeBytes = static_cast<int>(bytes.text.size());
    if (auto* font = atlas.AddFontFromMemoryTTF(data,sizeBytes,size,&config,ranges)) {
      inputs.emplace(file,std::pair{data,sizeBytes});
      return font;
    }
  }
  return nullptr;
}

inline ImFont* loadStudioFonts(ImFontAtlas& atlas, std::string_view projectTypeface = {},
                               std::string_view marketplaceTypeface = {}) {
  using Path = std::filesystem::path;
  StudioFontInputs inputs;
  const auto loadFile = [&](const std::vector<Path>& candidates, const ImWchar* ranges, bool merge,
                            float size = StudioDesign::bodyPixels, const char* name = nullptr,
                            const ImWchar* excluded = nullptr) {
    return loadStudioFont(atlas,inputs,candidates,ranges,merge,size,name,excluded);
  };
  Path custom, windows;
  try { custom = defaultStudioStateDirectory() / "fonts"; }
  catch (const std::runtime_error&) { /* System fonts remain available. */ }
#if defined(_WIN32)
  if (const auto* directory = _wgetenv(L"WINDIR")) windows = Path(directory) / "Fonts";
#elif defined(__linux__)
  if (std::getenv("WSL_DISTRO_NAME") || std::getenv("WSL_INTEROP")) windows = "/mnt/c/Windows/Fonts";
#endif
  const auto optional = [](const Path& root, const char* file) { return root.empty() ? Path{} : root / file; };
  constexpr static ImWchar latin[] = {0x0020, 0x024F, 0x0370, 0x052F, 0x2000, 0x206F, 0x20A0, 0x20CF, 0};
  constexpr static ImWchar welcomeLatin[] = {0x0020, 0x017F, 0x2000, 0x206F, 0x20AC, 0x20AC, 0};
  constexpr static ImWchar hangul[] = {0x1100, 0x11FF, 0x3130, 0x318F, 0xAC00, 0xD7A3, 0};
  constexpr static ImWchar kana[] = {0x3040, 0x30FF, 0x31F0, 0x31FF, 0xFF61, 0xFF9F, 0};
  // Dynamic fonts ignore the legacy inclusion ranges. Keep each merged
  // source responsible for its script so CJK fonts cannot mask one another.
  constexpr static ImWchar excludeFromKorean[] = {
    1, 0x10ff, 0x1200, 0x312f, 0x3190, 0xabff, 0xd7a4, IM_UNICODE_CODEPOINT_MAX, 0
  };
  constexpr static ImWchar excludeFromKana[] = {
    1, 0x303f, 0x3100, 0x31ef, 0x3200, 0xff60, 0xffa0, IM_UNICODE_CODEPOINT_MAX, 0
  };
  atlas.Flags |= ImFontAtlasFlags_NoPowerOfTwoHeight;
  static const unsigned char regular[] = {
#include "studio_inter_regular.inc"
  };
  static const unsigned char semibold[] = {
#include "studio_inter_semibold.inc"
  };
  static const unsigned char display[] = {
#include "studio_welcome_display.inc"
  };
  const auto loadInter = [&](const auto& bytes, float pixels, const char* role, const ImWchar* ranges = nullptr) {
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    config.OversampleH = 2;
    config.OversampleV = 1;
    std::snprintf(config.Name,sizeof(config.Name),"%s",role);
    return atlas.AddFontFromMemoryTTF(const_cast<unsigned char*>(bytes),sizeof(bytes),pixels,&config,ranges ? ranges : latin);
  };
  auto* base = loadInter(regular,StudioDesign::bodyPixels,StudioDesign::bodyFont);
  const std::vector<Path> korean{optional(windows, "malgun.ttf"),
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/System/Library/Fonts/AppleSDGothicNeo.ttc"};
  const std::vector<Path> japanese{optional(windows, "YuGothR.ttc"),
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/System/Library/Fonts/ヒラギノ角ゴシック W3.ttc"};
  const std::vector<Path> chinese{optional(windows, "msyh.ttc"),
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/System/Library/Fonts/PingFang.ttc"};
  loadFile(korean,hangul,true,StudioDesign::bodyPixels,nullptr,excludeFromKorean);
  loadFile(japanese,kana,true,StudioDesign::bodyPixels,nullptr,excludeFromKana);
  loadFile(chinese,atlas.GetGlyphRangesChineseFull(),true);
  loadFile(japanese,atlas.GetGlyphRangesJapanese(),true);
  // Bake the translated shell text at its actual display size. Keep the full
  // body atlas as fallback for arbitrary user-provided labels and project names.
  struct ShellRanges {
    ImVector<ImWchar> korean, japanese, chinese;
    explicit ShellRanges(bool welcomeOnly = false) {
      ImFontGlyphRangesBuilder used, ko, ja, zh;
      const auto include = [welcomeOnly](std::string_view key) {
        return !welcomeOnly || key.starts_with("Welcome") || key == "StudioUpdatesTitle" ||
          key == "StudioWelcomeHeadline" || key == "StudioWelcomePitch" ||
          key == "StudioTemplates" || key == "Recents" ||
          key == "TargetVehicle" || key == "TargetCustom" || key == "UpdateReleaseNotes";
      };
#define STUDIO_TEXT_EXTRA(key, fr, kr, jp, cn) if (include(#key)) used.AddText(kr jp cn);
#include "imguistudio/localization/studio_locale_extra.inc"
#undef STUDIO_TEXT_EXTRA
      for (unsigned c = 0x1100; c <= 0xffff; ++c) {
        if (!used.GetBit(c)) continue;
        const auto glyph = static_cast<ImWchar>(c);
        if ((c >= 0xac00 && c <= 0xd7a3) || (c >= 0x3130 && c <= 0x318f) || c <= 0x11ff)
          ko.AddChar(glyph);
        else if ((c >= 0x3040 && c <= 0x30ff) || (c >= 0x31f0 && c <= 0x31ff))
          ja.AddChar(glyph);
        else if (c >= 0x3000) zh.AddChar(glyph);
      }
      ko.BuildRanges(&korean);
      ja.BuildRanges(&japanese);
      zh.BuildRanges(&chinese);
    }
  };
  static const ShellRanges shell;
  static const ShellRanges welcomeShell(true);
  const auto addFallbacks = [&](float pixels, const ShellRanges& ranges) {
    loadFile(korean,ranges.korean.Data,true,pixels,nullptr,excludeFromKorean);
    loadFile(japanese,ranges.japanese.Data,true,pixels,nullptr,excludeFromKana);
    loadFile(chinese,ranges.chinese.Data,true,pixels);
  };
  loadInter(semibold,StudioDesign::brandPixels,StudioDesign::brandFont);
  addFallbacks(StudioDesign::brandPixels,shell);
  loadInter(semibold,StudioDesign::menuPixels,StudioDesign::menuFont);
  addFallbacks(StudioDesign::menuPixels,shell);
  loadInter(regular,StudioDesign::commandPixels,StudioDesign::commandFont);
  addFallbacks(StudioDesign::commandPixels,shell);
  loadInter(regular,StudioDesign::statusPixels,StudioDesign::statusFont);
  addFallbacks(StudioDesign::statusPixels,shell);
  loadInter(display,StudioDesign::welcomeTitlePixels,StudioDesign::welcomeTitleFont);
  addFallbacks(StudioDesign::welcomeTitlePixels,shell);
  loadInter(display,StudioDesign::welcomeTitleCompactPixels,StudioDesign::welcomeCompactDisplayFont,welcomeLatin);
  addFallbacks(StudioDesign::welcomeTitleCompactPixels,welcomeShell);
  for (float pixels : StudioDesign::welcomeRegularSizes) {
    loadInter(regular,pixels,StudioDesign::welcomeRegularFont,welcomeLatin);
    addFallbacks(pixels,welcomeShell);
  }
  for (float pixels : StudioDesign::welcomeSemiboldSizes) {
    loadInter(semibold,pixels,StudioDesign::welcomeSemiboldFont,welcomeLatin);
    addFallbacks(pixels,welcomeShell);
  }

  // Project font overrides are never used for Studio's own controls.
  auto* projectFont = loadFile({optional(custom,"latin.ttf"),optional(windows,"segoeui.ttf"),
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf","/System/Library/Fonts/Supplemental/Arial.ttf"},
    latin,false,StudioDesign::bodyPixels,StudioDesign::projectContentFont);
  if (!projectFont) {
    ImFontConfig fallback;
    fallback.SizePixels = StudioDesign::bodyPixels;
    std::strcpy(fallback.Name,StudioDesign::projectContentFont);
    projectFont = atlas.AddFontDefault(&fallback);
  }
  loadFile({optional(custom,"korean.ttf"),korean[0],korean[1],korean[2]},hangul,true,StudioDesign::bodyPixels,nullptr,excludeFromKorean);
  loadFile({optional(custom,"japanese.ttf"),japanese[0],japanese[1],japanese[2]},kana,true,StudioDesign::bodyPixels,nullptr,excludeFromKana);
  loadFile({optional(custom,"chinese.ttf"),chinese[0],chinese[1],chinese[2]},atlas.GetGlyphRangesChineseFull(),true);
  loadFile({optional(custom,"japanese.ttf")},atlas.GetGlyphRangesJapanese(),true);

  const auto addOwnedTypeface = [&](std::string_view bytes, float pixels, ImFontConfig config,
                                    const ImWchar* ranges) -> ImFont* {
    if (bytes.size() <= 100) return nullptr;
    auto* data = ImGui::MemAlloc(bytes.size());
    if (!data) return nullptr;
    std::memcpy(data,bytes.data(),bytes.size());
    config.Flags |= ImFontFlags_NoLoadError;
    return atlas.AddFontFromMemoryTTF(data,static_cast<int>(bytes.size()),pixels,&config,ranges);
  };
  if (!marketplaceTypeface.empty()) {
    ImFontConfig sample;
    std::strcpy(sample.Name,StudioDesign::marketplaceFont);
    addOwnedTypeface(marketplaceTypeface,24.f,sample,latin);
  }
  if (!projectTypeface.empty()) {
    ImFontConfig config;
    config.OversampleH = 1;
    config.OversampleV = 1;
    std::strcpy(config.Name,StudioDesign::importedProjectFont);
    static constexpr auto ranges = [] {
      std::array<ImWchar,std::size(projectFontRanges)> result{};
      std::copy(std::begin(projectFontRanges),std::end(projectFontRanges),result.begin());
      return result;
    }();
    if (addOwnedTypeface(projectTypeface,StudioDesign::bodyPixels,config,ranges.data())) {
      loadFile(korean,hangul,true,StudioDesign::bodyPixels,nullptr,excludeFromKorean);
      loadFile(japanese,kana,true,StudioDesign::bodyPixels,nullptr,excludeFromKana);
      loadFile(chinese,atlas.GetGlyphRangesChineseFull(),true);
    }
  }
  ImFontConfig code;
  code.SizePixels = StudioDesign::codePixels;
  std::strcpy(code.Name,StudioDesign::codeFont);
  atlas.AddFontDefault(&code);
  loadFile(korean,hangul,true,StudioDesign::codePixels,nullptr,excludeFromKorean);
  loadFile(japanese,kana,true,StudioDesign::codePixels,nullptr,excludeFromKana);
  loadFile(chinese,atlas.GetGlyphRangesChineseFull(),true,StudioDesign::codePixels);
  loadStudioIcons(atlas);
  return base;
}

}  // namespace ImGuiStudio

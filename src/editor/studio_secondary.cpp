#include "studio_ui.hpp"
#include "studio_secondary.hpp"
#include "imgui_internal.h"

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace ImGuiStudio {
namespace {

constexpr char studioRepository[] = "https://github.com/OpenAPI-Lab/ImGui-Studio";
constexpr char studioDocumentation[] = "https://github.com/OpenAPI-Lab/ImGui-Studio#documentation";
constexpr char contributionGuide[] = "https://github.com/OpenAPI-Lab/ImGui-Studio/blob/main/CONTRIBUTING.md";

std::filesystem::path executableLocation() {
#ifdef _WIN32
  std::wstring path(32768, L'\0');
  const auto size = GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
  if (!size || size == path.size()) return {};
  path.resize(size);
  return path;
#elif defined(__APPLE__)
  uint32_t size = 0;
  char sample = '\0';
  _NSGetExecutablePath(&sample,&size);
  std::vector<char> path(size);
  if (_NSGetExecutablePath(path.data(),&size) != 0) return {};
  return path.data();
#elif defined(__linux__)
  std::error_code error;
  return std::filesystem::read_symlink("/proc/self/exe",error);
#else
  return {};
#endif
}

const char* architecture() {
#if defined(_M_ARM64) || defined(__aarch64__)
  return "ARM64";
#elif defined(_M_X64) || defined(__x86_64__)
  return "x86-64";
#elif defined(_M_IX86) || defined(__i386__)
  return "x86";
#else
  return sizeof(void*) == 8 ? "64-bit" : "32-bit";
#endif
}

const char* systemName() {
#if defined(_WIN32)
  return "Windows";
#elif defined(__APPLE__)
  return "macOS";
#elif defined(__linux__)
  return "Linux";
#else
  return "Unix";
#endif
}

void openSecondaryLink(const char* url) {
  if (const auto open = ImGui::GetPlatformIO().Platform_OpenInShellFn)
    open(ImGui::GetCurrentContext(),url);
}

void secondaryClose(bool& open) {
  ImGui::PushStyleColor(ImGuiCol_Button,ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
  if (secondaryAction(surfaceLabel(StudioText::SecondaryClose).c_str(),StudioGlyph::Close,{110,38}))
    open=false;
  ImGui::PopStyleColor();
}

void secondaryBadge(const char* text, const EditorAppearance& appearance, bool primary=false) {
  const auto pos=ImGui::GetCursorScreenPos();
  const auto size=ImGui::CalcTextSize(text);
  const auto colors=workspacePanelColors(appearance);
  const auto shell=shellColors(appearance);
  const ImVec2 end{pos.x+size.x+24,pos.y+size.y+12};
  auto& draw=*ImGui::GetWindowDrawList();
  drawStudioGradient(draw,pos,end,9,primary ? shellMix(colors.headerTop,shell.selected,.55f) : colors.headerTop,
    colors.headerBottom);
  draw.AddRect(pos,end,ImGui::GetColorU32(primary ? shell.selected : colors.rim),9);
  draw.AddText({pos.x+12,pos.y+6},ImGui::GetColorU32(shell.text),text);
  ImGui::Dummy({size.x+24,size.y+12});
}

void secondaryFact(const char* name, const char* value, StudioGlyph glyph) {
  const auto pos=ImGui::GetCursorScreenPos();
  studioGlyph(glyph,{pos.x,pos.y},18,ImGui::GetColorU32(ImGuiCol_TextDisabled));
  ImGui::Indent(26);
  ImGui::TextDisabled("%s",name);
  ImGui::TextWrapped("%s",value);
  ImGui::Unindent(26);
}

} // namespace

void paintSecondaryAurora(ImDrawList& draw, ImVec2 start, ImVec2 end, const EditorAppearance& appearance) {
  const float width=end.x-start.x;
  const float height=end.y-start.y;
  if (width<260.f || height<=0.f) return;
  const auto& palette=appearance.activePalette();
  const auto accent=shellColors(appearance).selected;
  const bool studio=std::string_view(palette.id)=="studio";
  const auto blue=studio ? editorColor(0x268de8) : accent;
  const auto violet=studio ? editorColor(0xa34df4) : shellMix(accent,editorColor(0x9665e0),.24f);
  const auto sample=[&](float at, float band, float lift, float thickness) {
    const auto bend=ImBezierCubicCalc({.39f,.48f},{.66f,1.37f},{.77f,-.06f},{.985f,.37f},at);
    return ImVec2{start.x+bend.x*width,start.y+(bend.y+lift+band*thickness)*height};
  };
  draw.PushClipRect({start.x+1,start.y+5},{end.x-8,end.y-5},true);
  const auto ribbon=[&](float lift,float thickness,float strength) {
    drawStudioMesh(draw,28,6,[&](float at,float band) {
      const float taper=std::min({at*3.5f,1.f,(1.f-at)*6.f});
      auto color=shellMix(blue,violet,at);
      color.w=taper*std::sin(band*3.14159265f)*strength*(palette.light ? .33f : 1.f);
      return std::pair{sample(at,band,lift,thickness),color};
    });
  };
  ribbon(-.19f,.45f,.34f);
  ribbon(-.02f,.15f,.73f);
  draw.PopClipRect();
}

void finishStudioScrollbars(const EditorAppearance& appearance) {
  const auto colors = studioScrollbarColors(appearance);
  const ImVec4 thumbs[] = {colors.thumb,colors.hovered,colors.active};
  constexpr ImU32 rgbMask = ~static_cast<ImU32>(IM_COL32_A_MASK);
  const ImU32 packed[] = {ImGui::ColorConvertFloat4ToU32(thumbs[0])&rgbMask,
    ImGui::ColorConvertFloat4ToU32(thumbs[1])&rgbMask,ImGui::ColorConvertFloat4ToU32(thumbs[2])&rgbMask};
  for (auto* window : GImGui->Windows) {
    if (!window->Active || (!window->ScrollbarX && !window->ScrollbarY)) continue;
    bool projectWindow = false;
    for (auto* owner=window; owner; owner=owner->ParentWindowInBeginStack) {
      const std::string_view name(owner->Name);
      if (name.find("###canvas_") != name.npos || name.find("###canvas-preview_") != name.npos) {
        projectWindow = true;
        break;
      }
    }
    if (projectWindow) continue;
    for (const auto axis : {ImGuiAxis_X,ImGuiAxis_Y}) {
      if (axis == ImGuiAxis_X ? !window->ScrollbarX : !window->ScrollbarY) continue;
      const auto track = ImGui::GetWindowScrollbarRect(window,axis);
      auto clip = track;
      clip.ClipWith(window->OuterRectClipped);
      if (clip.IsInverted()) continue;

      struct Thumb {
        ImRect bounds{FLT_MAX,FLT_MAX,-FLT_MAX,-FLT_MAX};
        int state = -1;
        ImU8 alpha = 0;
      };
      const auto findThumb = [&](const ImDrawList& draw) {
        Thumb result;
        for (const auto& v : draw.VtxBuffer) {
          const ImU8 alpha = (v.col&IM_COL32_A_MASK)>>IM_COL32_A_SHIFT;
          if (!alpha || !track.Contains(v.pos)) continue;
          const auto color = v.col&rgbMask;
          for (int state=0; state<3; ++state)
            if (color == packed[state]) {
              result.state = state;
              result.alpha = std::max(result.alpha,alpha);
              result.bounds.Add(v.pos);
              break;
            }
        }
        return result;
      };
      auto* draw = window->DrawList;
      auto thumb = findThumb(*draw);
      // Dear ImGui can submit a child's native decorations to its parent.
      if (thumb.state < 0 && window->ParentWindow && (window->Flags & ImGuiWindowFlags_ChildWindow)) {
        draw = window->ParentWindow->DrawList;
        thumb = findThumb(*draw);
      }
      if (thumb.state < 0 || thumb.bounds.GetWidth()<3 || thumb.bounds.GetHeight()<3) continue;
      auto color = thumbs[thumb.state];
      color.w = thumb.alpha/255.f;
      draw->PushClipRect(clip.Min,clip.Max,false);
      drawStudioScrollbarRelief(*draw,track.Min,track.Max,thumb.bounds.Min,thumb.bounds.Max,
        axis == ImGuiAxis_Y,color);
      draw->PopClipRect();
    }
  }
}

void StudioApp::openNativeSettings(int section) {
  if (settingsHost_) {
    settingsHost_->openNativeSettings(section);
    return;
  }
  if (!settingsDraft_) {
    settingsDraft_.emplace(SettingsDraft{appearance_,locale_.selected(),updates_.preferences(),0,{}});
  }
  if (section>=0) settingsDraft_->section=section;
  settingsRaise_=true;
  FrameRequests::redraw();
}

void StudioApp::cancelNativeSettings() {
  if (!settingsDraft_) return;
  appearance_=settingsDraft_->baseline;
  appearanceDirty_=true;
  settingsDraft_.reset();
  FrameRequests::redraw();
}

void StudioApp::failNativeSettings() {
  cancelNativeSettings();
  settingsWindowFailed_=true;
}

bool StudioApp::applyNativeSettings() {
  auto& draft=*settingsDraft_;
  draft.error.clear();
  const auto current=updates_.preferences();
  if (!draft.startupChanged) draft.updates.checkOnStartup=current.checkOnStartup;
  if (!draft.previewsChanged) draft.updates.includePreviews=current.includePreviews;
  const bool updateChanged=draft.updates.checkOnStartup!=current.checkOnStartup ||
    draft.updates.includePreviews!=current.includePreviews;
  if (updateChanged && updates_.busy()) {
    draft.error=tr(StudioText::UpdateSettingsFailed);
    return false;
  }
  if (draft.baseline.palette!=appearance_.palette) {
    try {
      if (persistenceEnabled_) {
        const auto result=saveEditorAppearance(defaultStudioStateDirectory(),appearance_);
        if (!result) {
          draft.error=std::string(tr(StudioText::AppearanceSaveError))+" "+result.error;
          return false;
        }
      }
      draft.baseline=appearance_;
    } catch (const std::exception& error) {
      draft.error=error.what();
      return false;
    }
  }
  if (draft.language!=locale_.selected()) {
    const auto result=locale_.select(draft.language);
    if (!result) {
      draft.error=std::string(tr(StudioText::LanguageSaveError))+" "+result.error;
      return false;
    }
  }
  if (updateChanged && !updates_.savePreferences(draft.updates)) {
    draft.error=tr(StudioText::UpdateSettingsFailed);
    return false;
  }
  draft.startupChanged=false;
  draft.previewsChanged=false;
  auto layout=layout_;
  const std::array currentPanels{layout_.widgets,layout_.hierarchy,layout_.inspector,layout_.code};
  const std::array pending{&layout.widgets,&layout.hierarchy,&layout.inspector,&layout.code};
  bool layoutChanged=false;
  for (size_t i=0;i<pending.size();++i) {
    if (!draft.designerPanels[i]) continue;
    *pending[i]=*draft.designerPanels[i];
    layoutChanged|=*pending[i]!=currentPanels[i];
  }
  if (layoutChanged && persistenceEnabled_) {
    const auto result=saveEditorLayout(defaultStudioStateDirectory(),layout);
    if (!result) { draft.error=result.error; return false; }
  }
  if (layoutChanged) {
    layout_=layout;
    useInitialDesignerLayout_=false;
  }
  draft.designerPanels={};
  FrameRequests::redraw();
  return true;
}

void StudioApp::renderNativeSettings(StudioWindowChrome* chrome, NativeImageCache* images) {
  if (!settingsDraft_) return;
  const ScopedStudioLocale active(locale_);
  applyEditorAppearance(appearance_);
  const auto* viewport=ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport->Pos);
  ImGui::SetNextWindowSize(viewport->Size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{16,14});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{10,9});
  if (ImGui::Begin("##NativeSettings",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoSavedSettings)) {
    if (chrome && chrome->available) {
      const auto origin=viewport->Pos;
      const auto shell=shellColors(appearance_);
      constexpr float height=44.f, buttonWidth=46.f;
      const float right=viewport->Size.x-(chrome->systemButtons ? 0.f : 3*buttonWidth);
      auto& draw=*ImGui::GetWindowDrawList();
      draw.PushClipRect(origin,{origin.x+viewport->Size.x,origin.y+height},false);
      draw.AddRectFilled(origin,{origin.x+viewport->Size.x,origin.y+height},ImGui::GetColorU32(shell.title));
      draw.AddLine({origin.x,origin.y+height-1},{origin.x+viewport->Size.x,origin.y+height-1},
        ImGui::GetColorU32(shell.rule));
      float titleX=chrome->leadingInset+16.f;
      if (images) {
        const auto logo=images->internalLogoTexture();
        if (logo.id) {
          const auto size=StudioDesign::fitLogo(logo.width,logo.height,28);
          const ImVec2 pos{origin.x+titleX,origin.y+(height-size.y)*.5f};
          draw.AddImage(logo.id,pos,{pos.x+size.x,pos.y+size.y});
          titleX+=size.x+12.f;
        }
      }
      ImGui::PushFont(StudioDesign::shellFont(StudioDesign::menuFont));
      const auto title=ellipsizeUtf8(nativeSettingsTitle(),std::max(16.f,right-titleX-32.f));
      draw.AddText({origin.x+titleX,origin.y+(height-ImGui::GetFontSize())*.5f},
        ImGui::GetColorU32(shell.text),title.c_str());
      chrome->captionStart=std::min(right,titleX+ImGui::CalcTextSize(title.c_str()).x+10.f);
      ImGui::PopFont();
      chrome->captionEnd=right;
      chrome->captionHeight=height;
      draw.PopClipRect();
      if (!chrome->systemButtons) {
        ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0,0,0,0));
        ImGui::SetCursorPos({right,0});
        if (studioGlyphButton("##SettingsMinimize",StudioGlyph::Minimize,tr(StudioText::StudioMinimizeWindow),{buttonWidth,height}))
          chrome->command=StudioWindowCommand::Minimize;
        ImGui::SetCursorPos({right+buttonWidth,0});
        if (chrome->maximizeHovered) ImGui::PushStyleColor(ImGuiCol_Button,ImGui::GetStyleColorVec4(
          chrome->maximizePressed ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered));
        if (studioGlyphButton("##SettingsMaximize",chrome->maximized ? StudioGlyph::Restore : StudioGlyph::Maximize,
              tr(chrome->maximized ? StudioText::StudioRestoreWindow : StudioText::StudioMaximizeWindow),{buttonWidth,height}))
          chrome->command=StudioWindowCommand::ToggleMaximize;
        if (chrome->maximizeHovered) ImGui::PopStyleColor();
        chrome->maximizeMin={right+buttonWidth,0};
        chrome->maximizeMax={right+2*buttonWidth,height};
        ImGui::SetCursorPos({right+2*buttonWidth,0});
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,IM_COL32(191,43,53,255));
        if (studioGlyphButton("##SettingsClose",StudioGlyph::Close,tr(StudioText::StudioCloseWindow),{buttonWidth,height}))
          chrome->command=StudioWindowCommand::Close;
        ImGui::PopStyleColor(2);
      }
      ImGui::SetCursorPos({16,height+14});
    }
    auto& draft=*settingsDraft_;
    constexpr StudioText titles[]{StudioText::StudioSettingsGeneral,StudioText::EditorAppearance,StudioText::Designer,
      StudioText::Ide,StudioText::StudioSettingsBuild,StudioText::Assistant,StudioText::MarketExtensions,
      StudioText::StudioUpdatesTitle,StudioText::StudioSettingsAdvanced};
    constexpr StudioGlyph icons[]{StudioGlyph::Settings,StudioGlyph::Design,StudioGlyph::Screen,StudioGlyph::Code,
      StudioGlyph::Build,StudioGlyph::News,StudioGlyph::Store,StudioGlyph::Download,StudioGlyph::FileSettings};
    const bool wide=ImGui::GetContentRegionAvail().x>=700.f;
    const float bodyHeight=std::max(80.f,ImGui::GetContentRegionAvail().y-(wide ? 68.f : 113.f));
    const float navWidth=std::clamp(viewport->Size.x*.24f,128.f,218.f);
    if (ImGui::BeginChild("##SettingsCategories",{navWidth,bodyHeight},ImGuiChildFlags_Borders)) {
      for (int i=0;i<IM_ARRAYSIZE(titles);++i) {
        const bool selected=i==draft.section;
        const auto text=label(titles[i],ImGui::GetContentRegionAvail().x-38);
        if (selected) {
          ImGui::PushStyleColor(ImGuiCol_Button,shellColors(appearance_).selected);
          if (appearance_.activePalette().light)
            ImGui::PushStyleColor(ImGuiCol_Text,editorColor(0xffffff));
        }
        if (secondaryAction(text.c_str(),icons[i],{-1,40})) draft.section=i;
        if (selected) ImGui::PopStyleColor(appearance_.activePalette().light ? 2 : 1);
        ImGui::SetItemTooltip("%s",tr(titles[i]));
      }
      ImGui::Separator();
      if (secondaryAction(label(StudioText::StudioAbout,ImGui::GetContentRegionAvail().x-38).c_str(),
                          StudioGlyph::DiagnosticInfo,{-1,40})) {
        showAboutStudio_=true;
        pendingSecondaryFocus_=StudioText::StudioAbout;
        settingsMainFocus_=true;
        FrameRequests::redraw();
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##SettingsSection",{0,bodyHeight},ImGuiChildFlags_Borders)) {
      secondaryHeading<true>(tr(titles[draft.section]),icons[draft.section],appearance_);
      if (draft.section==0) {
        if (beginSecondaryCardGroup("##SettingsGeneral",134,appearance_)) {
        ImGui::TextUnformatted(tr(StudioText::Language));
        ImGui::SetNextItemWidth(-1);
        if (beginStudioSelector("##SettingsLocale",locale_.name(draft.language).c_str())) {
          for (size_t i=0;i<locale_.size();++i) {
            const auto option=locale_.name(i)+"###locale_"+locale_.id(i);
            if (ImGui::Selectable(option.c_str(),i==draft.language)) draft.language=i;
          }
          ImGui::EndCombo();
        }
        if (secondaryCard("##GeneralAppearance",tr(StudioText::EditorAppearance),
                          appearance_.activePalette().name,StudioGlyph::Design,appearance_,54))
          draft.section=1;
        }
        ImGui::EndChild();
      } else if (draft.section==1) {
        ImGui::TextWrapped("%s",tr(StudioText::EditorAppearanceHint));
        ImGui::TextUnformatted(tr(StudioText::EditorTheme));
        ImGui::SetNextItemWidth(-1);
        if (beginStudioSelector("##SettingsTheme",appearance_.activePalette().name)) {
          for (size_t i=0;i<editorPalettes.size();++i) {
            if (ImGui::Selectable(editorPalettes[i].name,!appearance_.useCustom && i==appearance_.palette)) {
              appearance_.palette=i;
              appearance_.useCustom=false;
              appearanceDirty_=true;
              FrameRequests::redraw();
            }
          }
          if (!appearance_.custom.name.empty() &&
              ImGui::Selectable((appearance_.custom.name + "###IsepPalette").c_str(),appearance_.useCustom)) {
            appearance_.useCustom=true;
            appearanceDirty_=true;
            FrameRequests::redraw();
          }
          if (!appearance_.previousCustom.name.empty() &&
              ImGui::Selectable((appearance_.previousCustom.name + "###IsepPreviousPalette").c_str())) {
            appearance_.restoreCustom();
            appearanceDirty_=true;
            FrameRequests::redraw();
          }
          ImGui::EndCombo();
        }
      } else if (draft.section==2) {
        const std::array values{layout_.widgets,layout_.hierarchy,layout_.inspector,layout_.code};
        constexpr StudioText names[]{StudioText::Widgets,StudioText::Hierarchy,StudioText::Inspector,StudioText::CodePanel};
        if (beginSecondaryCardGroup("##DesignerPreferences",174,appearance_)) {
          for (size_t i=0;i<values.size();++i) {
            bool selected=draft.designerPanels[i].value_or(values[i]);
            if (studioCheckbox(label(names[i],ImGui::GetContentRegionAvail().x).c_str(),&selected))
              draft.designerPanels[i]=selected;
          }
        }
        ImGui::EndChild();
      } else if (draft.section==7) {
        const auto current=updates_.preferences();
        if (!draft.startupChanged) draft.updates.checkOnStartup=current.checkOnStartup;
        if (!draft.previewsChanged) draft.updates.includePreviews=current.includePreviews;
        draft.startupChanged|=studioCheckbox(label(StudioText::UpdateOnStartup,ImGui::GetContentRegionAvail().x).c_str(),
          &draft.updates.checkOnStartup);
        draft.previewsChanged|=studioCheckbox(label(StudioText::UpdateIncludePreviews,ImGui::GetContentRegionAvail().x).c_str(),
          &draft.updates.includePreviews);
        if (secondaryAction(label(StudioText::StudioUpdatesTitle).c_str(),StudioGlyph::Download)) {
          openUpdates();
          settingsMainFocus_=true;
        }
      } else {
        const bool available=!welcomeOpen_ || draft.section==6 || draft.section==8;
        if (!available) ImGui::TextWrapped("%s",tr(StudioText::StudioSettingsNeedsProject));
        ImGui::BeginDisabled(!available);
        if (draft.section==3 && secondaryAction(label(StudioText::ProjectFiles).c_str(),StudioGlyph::Folder)) {
          ideOpen_=true; previewMode_=false; showWidgetStore_=false; settingsMainFocus_=true;
        }
        if (draft.section==4 && secondaryAction(label(StudioText::RunBuild).c_str(),StudioGlyph::Build)) {
          showBuildPanel_=true; settingsMainFocus_=true;
        }
        if (draft.section==5 && secondaryAction(label(StudioText::AssistantPanel).c_str(),StudioGlyph::News)) {
          showAssistant_=true; showWidgetStore_=false; settingsMainFocus_=true;
        }
        if (draft.section==6 && secondaryAction(label(StudioText::WidgetStore).c_str(),StudioGlyph::Store)) {
          showWidgetStore_=true; settingsMainFocus_=true;
        }
        if (draft.section==8 && secondaryAction(label(StudioText::StudioThirdParty).c_str(),StudioGlyph::FileText)) {
          aboutDetail_=2; showAboutStudio_=true; pendingSecondaryFocus_=StudioText::StudioAbout; settingsMainFocus_=true;
        }
        ImGui::EndDisabled();
        if (settingsMainFocus_) FrameRequests::redraw();
      }
    }
    ImGui::EndChild();
    ImGui::Separator();
    if (!draft.error.empty()) ImGui::TextWrapped("%s",draft.error.c_str());
    constexpr float actionWidth=116;
    const float actionsWidth=3.f*actionWidth+2.f*ImGui::GetStyle().ItemSpacing.x;
    const auto footerRight=ImGui::GetCursorPosX()+ImGui::GetContentRegionAvail().x;
    const auto defaultsWidth=wide ? ImGui::GetContentRegionAvail().x-actionsWidth-50.f
                                  : ImGui::GetContentRegionAvail().x-40.f;
    if (secondaryAction(label(StudioText::StudioSettingsDefaults,defaultsWidth).c_str(),
                        StudioGlyph::Restore,{0,40})) {
      draft.language=0;
      draft.updates={};
      draft.startupChanged=true;
      draft.previewsChanged=true;
      const EditorLayout defaults;
      draft.designerPanels={defaults.widgets,defaults.hierarchy,defaults.inspector,defaults.code};
      draft.error.clear();
      appearance_={};
      appearanceDirty_=true;
      FrameRequests::redraw();
    }
    if (wide) ImGui::SameLine(footerRight-actionsWidth);
    ImGui::PushStyleColor(ImGuiCol_Button,shellColors(appearance_).selected);
    if (appearance_.activePalette().light)
      ImGui::PushStyleColor(ImGuiCol_Text,editorColor(0xffffff));
    if (secondaryAction(label(StudioText::StudioSettingsApply,actionWidth-38).c_str(),StudioGlyph::Check,{actionWidth,40}))
      applyNativeSettings();
    ImGui::PopStyleColor(appearance_.activePalette().light ? 2 : 1);
    ImGui::SameLine();
    if (secondaryAction(label(StudioText::Cancel,actionWidth-38).c_str(),StudioGlyph::Close,{actionWidth,40}))
      cancelNativeSettings();
    ImGui::SameLine();
    if (secondaryAction(label(StudioText::StudioSettingsAccept,actionWidth-38).c_str(),StudioGlyph::Check,{actionWidth,40}) &&
        settingsDraft_ && applyNativeSettings()) settingsDraft_.reset();
  }
  ImGui::End();
  ImGui::PopStyleVar(2);
  finishStudioScrollbars(appearance_);
}

void StudioApp::focusSecondary(StudioText title) {
  if (pendingSecondaryFocus_!=title) return;
  pendingSecondaryFocus_.reset();
  ImGui::SetNextWindowFocus();
}

void StudioApp::renderSecondaryWindows() {
  {
    const SecondaryDialogStyle style(appearance_);
    const auto error=label(StudioText::StudioSettingsWindowError);
    if (std::exchange(settingsWindowFailed_,false)) ImGui::OpenPopup(error.c_str());
    if (ImGui::IsPopupOpen(error.c_str())) sizeSecondaryModal(480.f);
    if (ImGui::BeginPopupModal(error.c_str(),nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
      secondaryHeading(tr(StudioText::StudioSettingsWindowError),StudioGlyph::DiagnosticAlert,appearance_);
      if (dialogAction(label(StudioText::CloseMessage).c_str(),StudioGlyph::Close,appearance_) ||
          ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
  }
  if (showCommunity_) renderCommunity();
  if (showNotifications_) renderNotifications();
  if (showAboutStudio_) renderAboutStudio();
  if (showUpdates_) renderUpdates();
#ifdef STUDIO_ISEP_LOCAL
  if (showIsepAuthoring_) renderIsepAuthoring();
#endif
}

#ifdef STUDIO_ISEP_LOCAL
std::filesystem::path StudioApp::isepCompilerLocation() const {
  const auto executable=executableLocation();
  if (executable.empty()) return {};
#ifdef _WIN32
  constexpr auto name="extension_compiler.exe";
#else
  constexpr auto name="extension_compiler";
#endif
  const auto sibling=executable.parent_path()/name;
  if (std::filesystem::is_regular_file(sibling)) return sibling;
  // A multi-config build can put the editor under bin while the CLI is in
  // the build root. Prefer the installed sibling on every platform.
  const auto build=executable.parent_path().parent_path()/name;
  if (std::filesystem::is_regular_file(build)) return build;
  return {};
}
#endif

bool StudioApp::hasUnreadNotifications() const {
  if (updateFailureNotice_ && !updateFailureRead_ && !updateFailureDismissed_) return true;
  if (const auto& update=updates_.release(); update && !news_.read(StudioNews::updateKey(*update))) return true;
  return std::ranges::any_of(news_.active(),[&](const auto* item) { return !news_.read("ANNOUNCEMENT="+item->id); });
}

void StudioApp::observeUpdateNotifications() {
  using Status=StudioUpdates::Status;
  const auto status=updates_.status();
  if (std::exchange(previousUpdateStatus_,status)==status) return;
  switch (status) {
    case Status::CheckFailed: updateFailureNotice_=StudioText::UpdateCheckFailed; break;
    case Status::DownloadFailed: updateFailureNotice_=StudioText::UpdateDownloadFailed; break;
    case Status::ChecksumMismatch: updateFailureNotice_=StudioText::UpdateChecksumMismatch; break;
    case Status::SaveFailed: updateFailureNotice_=StudioText::UpdateSaveFailed; break;
    default: return;
  }
  updateFailureRead_=false;
  updateFailureDismissed_=false;
}

void StudioApp::renderNotifications() {
  focusSecondary(StudioText::StudioNotifications);
  const auto title=label(StudioText::StudioNotifications);
  const auto announcements=news_.active();
  const auto& update=updates_.release();
  const bool failure=updateFailureNotice_ && !updateFailureDismissed_;
  const size_t count=announcements.size()+static_cast<size_t>(!!update)+static_cast<size_t>(failure);
  SecondaryWindow window(title.c_str(),showNotifications_,{608,count>1 ? 455.f : 296.f},
    appearance_,ImGuiCond_Appearing);
  if (!window) return;
  secondaryHeading(tr(StudioText::StudioNotifications),StudioGlyph::Bell,appearance_);
  const auto colors=studioStatusColors(appearance_);
  std::vector<std::string> unread;
  if (update && !news_.read(StudioNews::updateKey(*update))) unread.push_back(StudioNews::updateKey(*update));
  for (const auto* item : announcements) {
    auto key="ANNOUNCEMENT="+item->id;
    if (!news_.read(key)) unread.push_back(std::move(key));
  }
  ImGui::BeginDisabled(unread.empty() && (!failure || updateFailureRead_));
  if (ImGui::Button(label(StudioText::StudioMarkAllRead).c_str())) {
    news_.markRead(unread);
    updateFailureRead_=true;
  }
  ImGui::EndDisabled();
  if (news_.saveFailed()) ImGui::TextWrapped("%s",tr(StudioText::NewsReadSaveFailed));

  if (ImGui::BeginChild("##NotificationList")) {
    const auto notice=[&](const char* id,const char* caption,const char* message, ImVec4 accent,
                          bool read, auto markRead, auto actions) {
      ImGui::PushID(id);
      ImGui::Separator();
      ImGui::TextUnformatted(caption);
      ImGui::TextColored(read ? colors.neutral : accent,"%s",tr(read ? StudioText::NoticeRead : StudioText::NoticeUnread));
      if (message && *message) ImGui::TextWrapped("%s",message);
      ImGui::BeginDisabled(read);
      if (studioGlyphButton("##Read",StudioGlyph::Check,tr(StudioText::StudioMarkRead),{40,32})) markRead();
      ImGui::EndDisabled();
      actions();
      ImGui::Spacing();
      ImGui::PopID();
    };
    if (failure) {
      notice("##UpdateFailure",tr(StudioText::StudioUpdatesTitle),tr(*updateFailureNotice_),
        colors.error,updateFailureRead_,[&] { updateFailureRead_=true; },[&] {
          ImGui::SameLine();
          if (ImGui::Button(label(StudioText::StudioUpdatesTitle).c_str())) { openUpdates(); updateFailureRead_=true; }
          ImGui::SameLine();
          if (studioGlyphButton("##Dismiss",StudioGlyph::Trash,tr(StudioText::StudioDismissNotice),{40,32}))
            updateFailureDismissed_=true;
        });
    }
    if (update) {
      const auto key=StudioNews::updateKey(*update);
      const auto mark=[&] { news_.markRead(std::span{&key,1}); };
      notice("##UpdateAvailable",tr(StudioText::UpdateNewVersion),update->version.c_str(),
        colors.busy,news_.read(key),mark,[&] {
          ImGui::SameLine();
          if (ImGui::Button(label(StudioText::StudioUpdatesTitle).c_str())) { openUpdates(); mark(); }
          ImGui::SameLine();
          if (ImGui::TextLink(label(StudioText::UpdateReleaseNotes).c_str())) { openSecondaryLink(update->page.c_str()); mark(); }
        });
    }
    for (const auto* item : announcements) {
      const auto& text=item->text(locale_.id(locale_.selected()));
      const auto key="ANNOUNCEMENT="+item->id;
      const auto mark=[&] { news_.markRead(std::span{&key,1}); };
      notice(item->id.c_str(),text.title.c_str(),text.content.c_str(),
        item->priority=="CRITICAL" ? colors.error : colors.busy,news_.read(key),mark,[&] {
          if (text.link.empty()) return;
          ImGui::SameLine();
          if (ImGui::TextLink(label(StudioText::WelcomeNewsDetails).c_str())) { openSecondaryLink(text.link.c_str()); mark(); }
        });
    }
    if (count==0) secondarySectionTitle(tr(StudioText::StudioNoNotifications),StudioGlyph::Check);
  }
  ImGui::EndChild();
}

void StudioApp::renderCommunity() {
  focusSecondary(StudioText::WelcomeCommunity);
  const auto title=label(StudioText::WelcomeCommunity);
  SecondaryWindow window(title.c_str(),showCommunity_,{1190,682},appearance_);
  if (!window) return;
  secondaryHeading<true>(tr(StudioText::WelcomeCommunity),StudioGlyph::People,appearance_);
  ImGui::TextWrapped("%s",tr(StudioText::StudioCommunityIntro));
  const auto link=[&](StudioText name,StudioGlyph glyph,const char* url,float height,StudioText hint,bool primary=false) {
    const auto id=label(name);
    ImGui::BeginDisabled(!url);
    const bool clicked=secondaryCard(id.c_str()+id.find("###"),tr(name),
      hint==StudioText::Count ? nullptr : tr(hint),glyph,appearance_,height,primary);
    ImGui::EndDisabled();
    if (clicked && url) openSecondaryLink(url);
  };
  const bool wide=ImGui::GetContentRegionAvail().x>=780;
  if (ImGui::BeginTable("##CommunityQuickLinks",wide ? 4 : 2,ImGuiTableFlags_SizingStretchSame)) {
    ImGui::TableNextColumn();
    link(StudioText::WelcomeGitHub,StudioGlyph::Code,studioRepository,68,StudioText::CommunityGitHubHint,true);
    ImGui::TableNextColumn();
    link(StudioText::CommunityDiscussions,StudioGlyph::People,nullptr,68,StudioText::CommunityUnavailable);
    ImGui::TableNextColumn();
    link(StudioText::StudioIssuesLink,StudioGlyph::DiagnosticAlert,
      "https://github.com/OpenAPI-Lab/ImGui-Studio/issues/new?template=bug_report.md",68,StudioText::CommunityBugHint);
    ImGui::TableNextColumn();
    link(StudioText::CommunityFeature,StudioGlyph::Plus,
      "https://github.com/OpenAPI-Lab/ImGui-Studio/issues/new?title=%5BFeature%5D%20",68,StudioText::CommunityFeatureHint);
    ImGui::EndTable();
  }
  if (ImGui::BeginTable("##CommunityGroups",wide ? 2 : 1,ImGuiTableFlags_SizingStretchProp)) {
    if (wide) {
      ImGui::TableSetupColumn("News",ImGuiTableColumnFlags_WidthStretch,1.58f);
      ImGui::TableSetupColumn("Contribution",ImGuiTableColumnFlags_WidthStretch,1.f);
    }
    ImGui::TableNextColumn();
    if (beginSecondaryCardGroup("##CommunityNews",158,appearance_)) {
      secondarySectionTitle(tr(StudioText::WelcomeNewsTitle),StudioGlyph::News);
      ImGui::Spacing();
      const auto announcements=news_.active();
      ImGui::TextWrapped("%s",announcements.empty() ? tr(StudioText::WelcomeNewsEmpty) :
        announcements.front()->text(locale_.id(locale_.selected())).title.c_str());
      ImGui::TextLinkOpenURL(label(StudioText::UpdateReleaseNotes).c_str(),studioReleasesPage);
    }
    ImGui::EndChild();
    ImGui::TableNextColumn();
    if (beginSecondaryCardGroup("##CommunityContribution",158,appearance_)) {
      secondarySectionTitle(tr(StudioText::StudioContributeLink),StudioGlyph::People);
      link(StudioText::StudioTasksLink,StudioGlyph::List,
        "https://github.com/OpenAPI-Lab/ImGui-Studio/blob/main/docs/MACOS_VALIDATION.md",43,StudioText::Count);
      link(StudioText::StudioContributeLink,StudioGlyph::Book,contributionGuide,43,StudioText::Count,true);
    }
    ImGui::EndChild();
    ImGui::TableNextColumn();
    if (beginSecondaryCardGroup("##CommunityResources",wide ? 157.f : 204.f,appearance_)) {
      secondarySectionTitle(tr(StudioText::StudioResourceLinks),StudioGlyph::Book);
      if (ImGui::BeginTable("##CommunityResourceCards",wide ? 3 : 1,ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextColumn();
        link(StudioText::StudioDocumentation,StudioGlyph::Book,studioDocumentation,45,StudioText::Count);
        ImGui::TableNextColumn();
        link(StudioText::StudioExamplesLink,StudioGlyph::Code,
          "https://github.com/OpenAPI-Lab/ImGui-Studio/tree/main/examples",45,StudioText::Count);
        ImGui::TableNextColumn();
        link(StudioText::StudioUpdatesTitle,StudioGlyph::Download,studioReleasesPage,45,StudioText::Count);
        ImGui::EndTable();
      }
    }
    ImGui::EndChild();
    ImGui::TableNextColumn();
    if (beginSecondaryCardGroup("##CommunityUseful",157,appearance_)) {
      secondarySectionTitle(tr(StudioText::CommunityUseful),StudioGlyph::List);
      link(StudioText::UpdateReleaseNotes,StudioGlyph::FileText,studioReleasesPage,43,StudioText::Count);
      link(StudioText::CatalogLicense,StudioGlyph::FileText,
        "https://github.com/OpenAPI-Lab/ImGui-Studio/blob/main/LICENSE",43,StudioText::Count);
    }
    ImGui::EndChild();
    ImGui::EndTable();
  }
  ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(),ImGui::GetWindowHeight()-56.f));
  ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(),ImGui::GetWindowContentRegionMax().x-110.f));
  secondaryClose(showCommunity_);
}

void StudioApp::renderAboutStudio() {
  focusSecondary(StudioText::StudioAbout);
  const auto title=label(StudioText::StudioAbout);
  SecondaryWindow window(title.c_str(),showAboutStudio_,{940,660},appearance_);
  if (!window) return;
  if (!std::exchange(aboutResourcesLoaded_,true)) {
    const auto bin=executableLocation().parent_path();
    const std::filesystem::path candidates[]{
#ifdef STUDIO_INSTALLED_NOTICES
      (bin / STUDIO_INSTALLED_NOTICES).lexically_normal(),
#endif
      bin/"../Resources", bin/"../share/doc/ImGuiStudioNative", bin/"../share/doc/imgui-studio"
    };
    std::error_code error;
    for (const auto& candidate : candidates) {
      if (bin.empty()) break;
      const auto thirdParty=candidate/"third-party";
      if (!std::filesystem::is_directory(thirdParty,error)) continue;
      noticeDirectory_=candidate;
      for (std::filesystem::recursive_directory_iterator it(
             thirdParty,std::filesystem::directory_options::skip_permission_denied,error), end;
           !error && it!=end; it.increment(error)) {
        if (!it->is_regular_file(error) || it->is_symlink(error)) continue;
        thirdPartyLicenses_.push_back(it->path().lexically_relative(thirdParty));
      }
      std::sort(thirdPartyLicenses_.begin(),thirdPartyLicenses_.end());
      const auto registry=readTextFile(candidate/"contributors.json",1024*1024);
      if (registry) {
        auto data=Json::parse(registry.text,nullptr,false);
        if (data.is_object() && data.contains("contributors") && data["contributors"].is_array())
          contributorRegistry_=std::move(data["contributors"]);
      }
      auto license=readTextFile(candidate/"LICENSE.txt",64*1024);
      if (!license) license=readTextFile(candidate/"copyright",64*1024);
      if (license) studioLicenseText_=std::move(license.text);
      break;
    }
  }
  const bool wide=ImGui::GetContentRegionAvail().x>=700;
  const auto start=ImGui::GetCursorScreenPos();
  const auto width=ImGui::GetContentRegionAvail().x;
  paintSecondaryAurora(*ImGui::GetWindowDrawList(),{start.x,start.y},{start.x+width,start.y+118},appearance_);
  if (ImGui::BeginTable("##AboutIdentity",wide ? 2 : 1,ImGuiTableFlags_SizingStretchProp)) {
    if (wide) {
      ImGui::TableSetupColumn("Logo",ImGuiTableColumnFlags_WidthFixed,165);
      ImGui::TableSetupColumn("Identity",ImGuiTableColumnFlags_WidthStretch);
    }
    if (images_) {
      const auto logo=images_->internalLogoTexture();
      if (logo.id) {
        ImGui::TableNextColumn();
        ImGui::Image(logo.id,StudioDesign::fitLogo(logo.width,logo.height,wide ? 142.f : 76.f));
      } else if (wide) ImGui::TableNextColumn();
    } else if (wide) ImGui::TableNextColumn();
    ImGui::TableNextColumn();
    ImGui::PushFont(StudioDesign::shellFont(StudioDesign::welcomeTitleFont),wide ? 43.f : 34.f);
    ImGui::TextUnformatted("ImGui");
    ImGui::SameLine(0,12);
    ImGui::TextColored(shellColors(appearance_).selected,"Studio");
    ImGui::PopFont();
    ImGui::TextWrapped("%s",tr(StudioText::StudioAboutIntro));
    secondaryBadge("v" STUDIO_APP_VERSION,appearance_,true);
    const std::string imguiVersion=std::string("Dear ImGui ")+ImGui::GetVersion();
    if (ImGui::GetContentRegionAvail().x>370.f) ImGui::SameLine();
    secondaryBadge(imguiVersion.c_str(),appearance_);
    ImGui::SameLine();
    secondaryBadge("MIT",appearance_);
    ImGui::EndTable();
  }
  if (beginSecondaryCardGroup("##AboutTechnical",wide ? 196.f : 300.f,appearance_)) {
    if (ImGui::BeginTable("##AboutTechnicalColumns",wide ? 2 : 1,ImGuiTableFlags_BordersInnerV)) {
      ImGui::TableNextColumn();
      if (ImGui::BeginTable("##AboutTechnicalFacts",2,ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextColumn();
#ifndef STUDIO_BUILD_REVISION
#define STUDIO_BUILD_REVISION __DATE__ " " __TIME__
#endif
        secondaryFact(tr(StudioText::StudioVersionLabel),STUDIO_APP_VERSION " · " STUDIO_BUILD_REVISION,StudioGlyph::Code);
        ImGui::TableNextColumn();
        secondaryFact("Dear ImGui",ImGui::GetVersion(),StudioGlyph::Layers);
        ImGui::TableNextColumn();
        secondaryFact(tr(StudioText::StudioBuildDate),__DATE__ " " __TIME__,StudioGlyph::Clock);
        ImGui::TableNextColumn();
        secondaryFact(tr(StudioText::StudioArchitecture),architecture(),StudioGlyph::Chip);
        ImGui::TableNextColumn();
        secondaryFact(tr(StudioText::ShellPlatform),systemName(),StudioGlyph::Screen);
        ImGui::TableNextColumn();
#ifdef STUDIO_BUILD_CONFIGURATION
        secondaryFact(tr(StudioText::StudioBuildConfiguration),STUDIO_BUILD_CONFIGURATION,StudioGlyph::Build);
#endif
        ImGui::EndTable();
      }
      ImGui::TableNextColumn();
      secondarySectionTitle(tr(StudioText::StudioDescription),StudioGlyph::FileText);
      ImGui::TextWrapped("%s",tr(StudioText::StudioAboutIntro));
      ImGui::EndTable();
    }
  }
  ImGui::EndChild();
  if (ImGui::BeginTable("##AboutLinks",wide ? 4 : 2,ImGuiTableFlags_SizingStretchSame)) {
    const auto card=[&](StudioText key,StudioGlyph glyph) {
      ImGui::TableNextColumn();
      const auto id=label(key);
      return secondaryCard(id.c_str()+id.find("###"),tr(key),nullptr,glyph,appearance_,48);
    };
    if (card(StudioText::WelcomeGitHub,StudioGlyph::Code)) openSecondaryLink(studioRepository);
    if (card(StudioText::StudioDocumentation,StudioGlyph::Book)) openSecondaryLink(studioDocumentation);
    if (card(StudioText::WelcomeCommunity,StudioGlyph::People)) { showCommunity_=true; pendingSecondaryFocus_=StudioText::WelcomeCommunity; FrameRequests::redraw(); }
    if (card(StudioText::StudioContributeLink,StudioGlyph::List)) openSecondaryLink(contributionGuide);
    ImGui::EndTable();
  }
  const auto detail=[&](int index,const char* text,StudioGlyph glyph) {
    if (secondaryAction(text,glyph,{0,32})) aboutDetail_=aboutDetail_==index ? 0 : index;
  };
  detail(1,label(StudioText::StudioContributors).c_str(),StudioGlyph::People);
  if (wide) ImGui::SameLine();
  detail(2,label(StudioText::StudioThirdParty).c_str(),StudioGlyph::FileText);
  if (wide) ImGui::SameLine();
  detail(3,(std::string(tr(StudioText::CatalogLicense))+" MIT###StudioLicense").c_str(),StudioGlyph::Book);
  if (aboutDetail_ && beginSecondaryCardGroup("##AboutDetails",216,appearance_)) {
    if (aboutDetail_==1) {
      ImGui::TextWrapped("%s",tr(StudioText::StudioCredits));
      ImGui::TextLinkOpenURL("Dear ImGui","https://github.com/ocornut/imgui");
      if (contributorRegistry_) {
        for (const auto& contributor : *contributorRegistry_) {
          if (!contributor.is_object() || !contributor.contains("name") || !contributor["name"].is_string() ||
              !contributor.contains("profile") || !contributor["profile"].is_string()) continue;
          const auto name=contributor["name"].get<std::string>();
          const auto profile=contributor["profile"].get<std::string>();
          const std::string id=name+"##"+profile;
          if (profile.starts_with("https://github.com/")) ImGui::TextLinkOpenURL(id.c_str(),profile.c_str());
          else ImGui::TextUnformatted(name.c_str());
          if (contributor.contains("contributions") && contributor["contributions"].is_array()) {
            std::string categories;
            for (const auto& category : contributor["contributions"]) {
              if (!category.is_string()) continue;
              if (!categories.empty()) categories+=" · ";
              categories+=category.get_ref<const std::string&>();
            }
            ImGui::TextDisabled("%s",categories.c_str());
          }
          if (name=="IronBoy-Tech") ImGui::TextWrapped("%s",tr(StudioText::StudioContributorIronBoy));
        }
      } else ImGui::TextDisabled("%s",tr(StudioText::StudioNoticesMissing));
    } else if (aboutDetail_==2) {
      if (!noticeDirectory_ || thirdPartyLicenses_.empty()) {
        ImGui::TextWrapped("%s",tr(StudioText::StudioNoticesMissing));
      } else {
        if (selectedThirdPartyLicense_.empty()) selectedThirdPartyLicense_=thirdPartyLicenses_.front();
        const auto current=pathToUtf8(selectedThirdPartyLicense_);
        ImGui::SetNextItemWidth(-1.f);
        if (beginStudioSelector("##InstalledNotice",current.c_str())) {
          for (const auto& path : thirdPartyLicenses_) {
            const auto name=pathToUtf8(path);
            if (ImGui::Selectable(name.c_str(),path==selectedThirdPartyLicense_)) {
              selectedThirdPartyLicense_=path;
              thirdPartyLicenseText_.clear();
            }
          }
          ImGui::EndCombo();
        }
        if (thirdPartyLicenseText_.empty()) {
          const auto file=readTextFile(*noticeDirectory_/"third-party"/selectedThirdPartyLicense_,4*1024*1024);
          thirdPartyLicenseText_=file ? file.text : tr(StudioText::StudioLicenseReadFailed);
        }
        if (ImGui::BeginChild("##InstalledNoticeText",{0,std::max(100.f,ImGui::GetContentRegionAvail().y-58)},
            ImGuiChildFlags_Borders)) ImGui::TextWrapped("%s",thirdPartyLicenseText_.c_str());
        ImGui::EndChild();
      }
    } else {
      ImGui::TextWrapped("%s",studioLicenseText_.empty() ? tr(StudioText::StudioNoticesMissing) : studioLicenseText_.c_str());
    }
  }
  if (aboutDetail_) ImGui::EndChild();
  ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(),ImGui::GetWindowHeight()-98.f));
  ImGui::Separator();
  ImGui::BeginGroup();
  ImGui::TextUnformatted("ImGui Studio");
  ImGui::TextDisabled("Copyright © 2026");
  ImGui::TextDisabled("%s",tr(StudioText::StudioLicenseFooter));
  ImGui::EndGroup();
  if (wide) ImGui::SameLine(std::max(0.f,ImGui::GetWindowContentRegionMax().x-110.f));
  secondaryClose(showAboutStudio_);
}

} // namespace ImGuiStudio


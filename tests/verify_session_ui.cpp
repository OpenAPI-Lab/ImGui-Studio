#include "editor/studio_ui.hpp"
#include "editor/studio_workspace_files.hpp"
#include "app/studio_fonts.hpp"
#include "imgui.h"
#include "studio_pointer_test.hpp"

#include <cassert>
#include <iostream>
#include <thread>

int main(int argc,char** argv) {
  using namespace ImGuiStudio;
  const auto root = std::filesystem::temp_directory_path() / nextId("studio_ui_test");
  std::filesystem::create_directory(root);
  const auto recent = root / pathFromUtf8("Proyecto reciente ñ.json");
  const auto saved = createDefaultProject("Proyecto reciente");
  assert(!saved.nodes.front().props.showCollapseArrow);
  assert(writeTextFileAtomically(projectToJson(saved).dump(), recent));
  assert(writeTextFileAtomically(Json::array({pathToUtf8(recent)}).dump(), root / "recent_projects.json"));
  const auto localeDir = root / "locales";
  std::filesystem::create_directory(localeDir);
  const auto veryLong = std::string(400, 'W');
  const Json custom{{"name", "English (large labels)"}, {"strings", {
    {"WelcomeNew", veryLong}, {"WelcomeOpen", "Open 100% compatible projects"},
    {"File", veryLong}, {"Language", "Invalid###id"}, {"PreviewReset", false}}}};
  assert(writeTextFileAtomically(custom.dump(), localeDir / "en-wide.json"));
  assert(writeTextFileAtomically("{broken", localeDir / "broken.json"));
  {
    StudioLocale locale;
    locale.load(root);
    assert(locale.size() == 7 && locale.id(locale.selected()) == "es");
    assert(locale.select(6));
    StudioLocale restored;
    restored.load(root);
    assert(restored.id(restored.selected()) == "en-wide");
    assert(restored.text(StudioText::WelcomeNew) == veryLong);
    assert(std::string(restored.text(StudioText::Language)) == "Language");
    assert(std::string(restored.text(StudioText::PreviewReset)) == "Reset preview");
    assert(restored.select(0));
  }
  {
    RecoverySession interrupted;
    assert(interrupted.initialize(root));
    RecoveryDocument document;
    document.project = createDefaultProject("UI recovery fixture");
    document.savedAtMs = nowUnixMs();
    document.snapshots.saveSnapshot(document.project, "Checkpoint", SnapshotKind::Manual);
    assert(interrupted.checkpoint(document));
  }
#if defined(_WIN32)
  const auto oldValue = _wgetenv(L"IMGUI_STUDIO_STATE_DIR");
  const std::wstring original = oldValue ? oldValue : L"";
  _wputenv_s(L"IMGUI_STUDIO_STATE_DIR", root.c_str());
#else
  const auto oldValue = std::getenv("IMGUI_STUDIO_STATE_DIR");
  const std::string original = oldValue ? oldValue : "";
  const bool wasSet = oldValue != nullptr;
  setenv("IMGUI_STUDIO_STATE_DIR", root.c_str(), 1);
#endif
  ImGui::CreateContext();
  assert(std::string_view(editorPalettes[loadEditorAppearance(root).palette].id) == "studio");
  const auto themes = root / "theme-roundtrip";
  std::filesystem::create_directory(themes);
  for (size_t index = 0; index < editorPalettes.size(); ++index) {
    const EditorAppearance selected{index};
    assert(saveEditorAppearance(themes, selected));
    assert(loadEditorAppearance(themes).palette == index);
    applyEditorAppearance(selected);
    assert(ImGui::GetColorU32(ImGuiCol_Button) != ImGui::GetColorU32(ImGuiCol_ButtonHovered));
    assert(ImGui::GetColorU32(ImGuiCol_ButtonHovered) != ImGui::GetColorU32(ImGuiCol_ButtonActive));
    assert(ImGui::GetColorU32(ImGuiCol_Text) != ImGui::GetColorU32(ImGuiCol_TextDisabled));
    assert(ImGui::GetColorU32(ImGuiCol_NavCursor) != ImGui::GetColorU32(ImGuiCol_WindowBg));
    constexpr ImGuiCol scrollRoles[] = {ImGuiCol_ScrollbarBg,ImGuiCol_ScrollbarGrab,
      ImGuiCol_ScrollbarGrabHovered,ImGuiCol_ScrollbarGrabActive};
    for (size_t i=0; i<std::size(scrollRoles); ++i)
      for (size_t j=i+1; j<std::size(scrollRoles); ++j)
        assert(ImGui::GetColorU32(scrollRoles[i]) != ImGui::GetColorU32(scrollRoles[j]));
    assert(ImGui::GetStyle().ScrollbarSize == StudioDesign::scrollbarWidth);
    assert(ImGui::GetStyle().ScrollbarRounding == StudioDesign::scrollbarRadius);
    const auto& style = ImGui::GetStyle();
    const auto checked = studioCheckboxColors(style,true,false,false);
    const auto hot = studioCheckboxColors(style,true,true,false);
    const auto held = studioCheckboxColors(style,true,true,true);
    const auto unchecked = studioCheckboxColors(style,false,false,false);
    const auto packed = [](ImVec4 color) { return ImGui::ColorConvertFloat4ToU32(color); };
    assert(packed(checked.top) != packed(checked.bottom));
    assert(packed(checked.top) != packed(hot.top) && packed(hot.top) != packed(held.top));
    assert(packed(unchecked.top) != packed(checked.top) && packed(unchecked.outline) != packed(unchecked.top));
  }
  applyEditorAppearance({});
  auto& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = ImVec2(1440, 860);
  io.DeltaTime = 1.0f / 60.0f;
  unsigned char* pixels = nullptr;
  int width = 0, height = 0;
  io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
  {
    io.Fonts->Clear();
    io.Fonts->AddFontDefault();
    loadStudioIcons(*io.Fonts);
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    bool enabled = false, disabled = true;
    const auto render = [&] {
      ImGui::NewFrame();
      ImGui::SetNextWindowPos({25,25});
      ImGui::SetNextWindowSize({300,140});
      ImGui::Begin("Checkbox appearance");
      studioCheckbox("Enabled",&enabled);
      ImGui::BeginDisabled();
      studioCheckbox("Disabled",&disabled);
      ImGui::EndDisabled();
      ImGui::End();
      ImGui::Render();
    };
    render(); render();
    auto* panel = ImGui::FindWindowByName("Checkbox appearance");
    assert(panel && panel->Active);
    const auto id = panel->GetID("Enabled");
    const auto rect = StudioPointerTest::bounds(id,render);
    const auto fill = [&](ImRect target, ImVec4 color) {
      return StudioPointerTest::colorBounds(*panel->DrawList,target,ImGui::ColorConvertFloat4ToU32(color));
    };
    const auto style = ImGui::GetStyle();
    const auto hasTint = [&](ImVec4 color) {
      const auto target = ImGui::ColorConvertFloat4ToU32(color);
      return std::any_of(panel->DrawList->VtxBuffer.begin(),panel->DrawList->VtxBuffer.end(),[&](const ImDrawVert& v) {
        if (!rect.Contains(v.pos) || (v.col&IM_COL32_A_MASK) != IM_COL32_A_MASK) return false;
        const auto componentMatches = [&](int shift) {
          return std::abs(static_cast<int>((v.col>>shift)&255)-static_cast<int>((target>>shift)&255)) <= 2;
        };
        return componentMatches(IM_COL32_R_SHIFT) && componentMatches(IM_COL32_G_SHIFT) &&
          componentMatches(IM_COL32_B_SHIFT);
      });
    };
    const auto check = [&](bool hovered,bool held) {
      const auto theme = studioCheckboxColors(style,enabled,hovered,held);
      assert(hasTint(theme.top) && hasTint(theme.bottom));
    };
    check(false,false);
    StudioPointerTest::move(rect.GetCenter(),render);
    assert(GImGui->HoveredId == id);
    check(true,false);
    io.AddMouseButtonEvent(0,true); render();
    assert(ImGui::GetActiveID() == id && !enabled);
    check(true,true);
    io.AddMouseButtonEvent(0,false); render();
    assert(enabled);
    StudioPointerTest::move({440,210},render);
    check(false,false);
    const auto theme = studioCheckboxColors(style,true,false,false);
    assert(theme.mark.x == 1.f && fill(rect,theme.mark).GetWidth()>5);
    const auto inactive = StudioPointerTest::bounds(panel->GetID("Disabled"),render);
    StudioPointerTest::move(inactive.GetCenter(),render);
    io.AddMouseButtonEvent(0,true); render();
    io.AddMouseButtonEvent(0,false); render();
    assert(disabled);
    auto muted = theme.mark;
    muted.w *= style.DisabledAlpha;
    assert(fill(inactive,muted).GetWidth()>5);
    // Other fixtures intentionally use the stock atlas and its original geometry.
    io.Fonts->Clear();
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    io.AddMousePosEvent(-FLT_MAX,-FLT_MAX);
  }
  const auto frame = [&](StudioApp& editor) {
    ImGui::NewFrame();
    editor.renderFrame();
    ImGui::Render();
  };
  const auto welcomeContent = [] {
    const auto* window = ImGui::FindWindowByName("##StudioWelcome");
    assert(window && window->Active && window->DC.ChildWindows.Size == 1);
    return window->DC.ChildWindows[0];
  };
  const auto welcomeSection = [&](const char* name) -> ImGuiWindow* {
    for (auto* child : welcomeContent()->DC.ChildWindows)
      if (std::string_view(child->Name).find(name) != std::string_view::npos) return child;
    return nullptr;
  };
  const auto popupOpen = [](const char* name) {
    const auto* parent = ImGui::FindWindowByName("Debug##Default");
    assert(parent);
    return ImGui::IsPopupOpen(ImHashStr(name, 0, parent->ID), ImGuiPopupFlags_AnyPopupLevel);
  };
  const auto addWindow = [&](StudioApp& editor) {
    const auto* palette = ImGui::FindWindowByName("##WidgetPalette");
    assert(palette && palette->Active && palette->DC.ChildWindows.Size == 1);
    const auto* items = palette->DC.ChildWindows[0];
    ImGui::ActivateItemByID(ImHashStr("###PaletteWindow", 0, items->ID));
    frame(editor); frame(editor);
  };
  {
    io.DisplaySize = {1600,900};
    const auto favoritesState = root / "favorites-test";
    std::filesystem::create_directory(favoritesState);
#if defined(_WIN32)
    _wputenv_s(L"IMGUI_STUDIO_STATE_DIR",favoritesState.c_str());
#else
    setenv("IMGUI_STUDIO_STATE_DIR",favoritesState.c_str(),1);
#endif
    const auto favoritePath = favoritesState / "widget-favorites.json";
    const auto paletteWindow = [] {
      auto* palette = ImGui::FindWindowByName("##WidgetPalette");
      assert(palette && palette->Active && palette->DC.ChildWindows.Size == 1);
      return palette;
    };
    const auto listWindow = [&] { return paletteWindow()->DC.ChildWindows.front(); };
    const auto starId = [&](const char* widget) {
      return ImHashStr("###FavoriteWidget",0,ImHashStr(widget,0,listWindow()->ID));
    };
    const auto click = [&](StudioApp& editor, ImGuiID id) {
      StudioPointerTest::click(id,[&] { frame(editor); });
    };
    const auto favoriteView = [&](StudioApp& editor) {
      click(editor,paletteWindow()->GetID("###WidgetFavorites"));
    };
    const auto starPaint = [&](StudioApp& editor, const char* widget, bool selected) {
      const auto render = [&] { frame(editor); };
      StudioPointerTest::move({25,25},render);
      auto bounds = StudioPointerTest::bounds(starId(widget),render);
      bounds.Expand(1.f);
      const auto colors = workspacePanelColors({});
      const auto fill = ImGui::GetColorU32(selected ? ImGui::GetStyleColorVec4(ImGuiCol_TabSelected) : colors.category);
      const auto paint = StudioPointerTest::colorBounds(*listWindow()->DrawList,bounds,fill);
      assert(paint.GetWidth()>10.f && paint.GetHeight()>10.f);
    };
    const auto containsTarget = [](StudioApp& app, const char* id) {
      return std::any_of(app.editTargets().begin(),app.editTargets().end(),
        [&](const PreviewItem& item) { return item.paletteType && item.nodeId == id; });
    };
    {
      const auto document = createDefaultProject("Favorites UI");
      StudioApp editor(true,document);
      frame(editor); frame(editor);
      auto* list = listWindow();
      const auto render = [&] { frame(editor); };
      const auto track = ImGui::GetWindowScrollbarRect(list,ImGuiAxis_Y);
      assert(list->ScrollbarY && track.GetWidth() == StudioDesign::scrollbarWidth);
      // Dear ImGui submits the first child's decorations to its parent's draw list.
      const auto paint = [&](ImGuiCol role) {
        return StudioPointerTest::colorBounds(*list->ParentWindow->DrawList,track,ImGui::GetColorU32(role));
      };
      const auto grab = paint(ImGuiCol_ScrollbarGrab);
      assert(grab.GetWidth()>5.f && grab.GetHeight()>12.f);
      const auto& vertices = list->ParentWindow->DrawList->VtxBuffer;
      const ImU32 thumb = ImGui::GetColorU32(ImGuiCol_ScrollbarGrab);
      const ImU32 channel = ImGui::GetColorU32(ImGuiCol_ScrollbarBg);
      assert(std::any_of(vertices.begin(),vertices.end(),[&](const ImDrawVert& vertex) {
        return grab.Contains(vertex.pos) && (vertex.col&IM_COL32_A_MASK) == IM_COL32_A_MASK &&
          vertex.col != thumb && vertex.col != channel;
      }));
      auto pointer = grab.GetCenter();
      StudioPointerTest::move(pointer,render);
      assert(paint(ImGuiCol_ScrollbarGrabHovered).GetWidth()>5.f);
      const auto start = list->Scroll.y;
      io.AddMouseButtonEvent(ImGuiMouseButton_Left,true); render();
      assert(ImGui::GetActiveID() == ImGui::GetWindowScrollbarID(list,ImGuiAxis_Y));
      assert(paint(ImGuiCol_ScrollbarGrabActive).GetWidth()>5.f);
      pointer.y += 35;
      StudioPointerTest::move(pointer,render);
      io.AddMouseButtonEvent(ImGuiMouseButton_Left,false); render();
      assert(list->Scroll.y > start);
      StudioPointerTest::move({25,25},render);
      ImGui::SetScrollY(list,0);
      render(); render();
      const auto group = StudioPointerTest::bounds(list->GetID("###LibraryBase"),render);
      const auto folder = StudioPointerTest::bounds(list->GetID("###PaletteContainers"),render);
      const auto leaf = StudioPointerTest::bounds(list->GetID("###PaletteWindow"),render);
      assert(group.Min.x+8 < folder.Min.x && folder.Min.x+8 < leaf.Min.x);
      click(editor,list->GetID("###PaletteContainers"));
      assert(!containsTarget(editor,"palette/window"));
      click(editor,list->GetID("###PaletteContainers"));
      assert(containsTarget(editor,"palette/window"));
      starPaint(editor,"palette/window",false);
      click(editor,starId("palette/window"));
      const auto favorite = readTextFile(favoritePath,64*1024);
      assert(favorite && Json::parse(favorite.text) == Json::array({"palette/window"}));
      starPaint(editor,"palette/window",true);
      favoriteView(editor);
      assert(containsTarget(editor,"palette/window") && !containsTarget(editor,"palette/child"));
      assert(projectToJson(editor.project()) == projectToJson(document) && editor.undoCount() == 0);
      assert(editor.requestClose());
    }
    {
      const auto document = createDefaultProject("Different project, same favorites profile");
      StudioApp editor(true,document);
      frame(editor); frame(editor);
      starPaint(editor,"palette/window",true);
      favoriteView(editor);
      assert(containsTarget(editor,"palette/window"));
      click(editor,starId("palette/window"));
      assert(Json::parse(readTextFile(favoritePath,64*1024).text).empty());
      assert(!containsTarget(editor,"palette/window"));
      favoriteView(editor);
      starPaint(editor,"palette/window",false);
      assert(projectToJson(editor.project()) == projectToJson(document) && editor.requestClose());
    }
    {
      auto document = createDefaultProject("Indented inspector");
      const auto rootId = document.nodes.front().id;
      StudioApp editor(false,std::move(document));
      const auto render = [&] { frame(editor); };
      render(); render();
      auto* inspector = ImGui::FindWindowByName("##RightInspector");
      assert(inspector && inspector->Active);
      const ImGuiID root = ImHashStr(rootId.c_str(),0,inspector->ID);
      const auto subheading = ImHashStr("###WindowAppearance",0,root);
      const auto header = StudioPointerTest::bounds(inspector->GetID("###TitleBar"),render);
      const auto subsection = StudioPointerTest::bounds(subheading,render);
      assert(subsection.Min.x > header.Min.x+8.f);
      click(editor,subheading);
      const auto fieldId = ImHashStr("###TransparentTitle",0,root);
      const auto field = StudioPointerTest::bounds(fieldId,render);
      assert(field.Min.x > subsection.Min.x+8.f);
      click(editor,fieldId);
      assert(editor.project().nodes.front().props.windowAppearance.transparentTitle && editor.undoCount() == 1);
    }
    {
      StudioApp editor(false,createDefaultProject("Hierarchy actions"));
      frame(editor); frame(editor);
      auto* tree = ImGui::FindWindowByName("##Hierarchy");
      assert(tree && tree->Active);
      ImGui::ActivateItemByID(tree->GetID("###DesignerAddWidget"));
      frame(editor); frame(editor);
      assert(!GImGui->OpenPopupStack.empty() && GImGui->OpenPopupStack.back().Window);
      ImGui::ActivateItemByID(GImGui->OpenPopupStack.back().Window->GetID("###PaletteButton"));
      frame(editor); frame(editor);
      assert(editor.project().nodes.front().children.back().type == WidgetType::Button);
      ImGui::ActivateItemByID(tree->GetID("###DeleteTreeWidgets"));
      frame(editor); frame(editor);
      assert(editor.project().nodes.front().children.empty() && editor.undoCount() == 2);
    }
#if defined(_WIN32)
    _wputenv_s(L"IMGUI_STUDIO_STATE_DIR",root.c_str());
#else
    setenv("IMGUI_STUDIO_STATE_DIR",root.c_str(),1);
#endif
    io.DisplaySize = {1440,860};
  }
  const auto enterText = [&](StudioApp& editor, ImGuiID field, const std::string& value) {
    ImGui::ActivateItemByID(field);
    frame(editor); frame(editor);
    assert(ImGui::GetActiveID() == field);
    io.AddKeyEvent(ImGuiMod_Ctrl,true); io.AddKeyEvent(ImGuiKey_A,true); frame(editor);
    io.AddKeyEvent(ImGuiKey_A,false); io.AddKeyEvent(ImGuiMod_Ctrl,false); frame(editor);
    io.AddInputCharactersUTF8(value.c_str()); frame(editor);
  };
  const auto selectProjectEntry = [&](StudioApp& editor, ImGuiWindow* dialog,
      const std::filesystem::path& path) {
    enterText(editor, dialog->GetID("##PickerPath"), pathToUtf8(path));
  };
  const auto settingsFrame = [&](StudioApp& editor) {
    ImGui::NewFrame();
    editor.renderNativeSettings();
    ImGui::Render();
  };
  const auto settingsChild = [](const char* id) {
    auto* settings=ImGui::FindWindowByName("##NativeSettings");
    assert(settings && settings->Active);
    const auto wanted=settings->GetID(id);
    for (auto* child : settings->DC.ChildWindows) if (child->ChildId==wanted) return child;
    return static_cast<ImGuiWindow*>(nullptr);
  };
  const auto openWelcomeSettings = [&](StudioApp& editor) {
    ImGui::ActivateItemByID(welcomeContent()->GetID("###WelcomeSettings"));
    frame(editor); frame(editor);
    assert(editor.nativeSettingsOpen());
    assert(!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId));
    settingsFrame(editor); settingsFrame(editor);
  };
  const auto chooseLanguage = [&](StudioApp& editor, const char* option) {
    openWelcomeSettings(editor);
    auto* section=settingsChild("##SettingsSection");
    assert(section && section->DC.ChildWindows.Size==1);
    ImGui::ActivateItemByID(section->DC.ChildWindows.front()->GetID("##SettingsLocale"));
    settingsFrame(editor);
    auto* languages=ImGui::FindWindowByName("##Combo_00");
    assert(languages && languages->Active);
    ImGui::ActivateItemByID(languages->GetID(option));
    settingsFrame(editor); settingsFrame(editor);
    auto* settings=ImGui::FindWindowByName("##NativeSettings");
    ImGui::ActivateItemByID(settings->GetID("###StudioSettingsAccept"));
    settingsFrame(editor); frame(editor); frame(editor);
    assert(!editor.nativeSettingsOpen());
    assert(!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId));
  };
  {
    StudioApp editor;
    frame(editor); frame(editor);
    assert(popupOpen("###RecoveryTitle"));
    welcomeContent();
    auto* modal = ImGui::FindWindowByName("###RecoveryTitle");
    assert(modal && modal->DC.ChildWindows.Size == 1);
    assert(std::string(modal->Name).find("Recuperar") == 0);
    const auto* list = modal->DC.ChildWindows[0];
    const int first = 0;
    const auto rowId = ImHashData(&first, sizeof(first), list->ID);
    ImGui::ActivateItemByID(ImHashStr("###DiscardRecovery", 0, rowId));
    frame(editor);
    ImGui::ActivateItemByID(modal->GetID("###DiscardConfirm"));
    frame(editor); frame(editor);
    assert(!popupOpen("###RecoveryTitle"));
    chooseLanguage(editor, "###locale_en");
    assert(Json::parse(readTextFile(root / "language.json", 8192).text).at("language") == "en");
    assert(editor.requestClose());
  }
  {
    StudioApp editor;
    frame(editor); frame(editor);
    assert(!popupOpen("###RecoveryTitle"));
    ImGui::ActivateItemByID(welcomeContent()->GetID("##WelcomeAnnouncements"));
    frame(editor); frame(editor);
    auto* notifications = ImGui::FindWindowByName("###StudioNotifications");
    assert(notifications && notifications->Active);
    ImGui::ActivateItemByID(welcomeContent()->GetID("###StudioUpdatesTitle"));
    frame(editor); frame(editor);
    auto* updates = ImGui::FindWindowByName("###StudioUpdatesTitle");
    assert(updates && updates->Active && ImGui::GetCurrentContext()->NavWindow->RootWindow==updates);
    ImGui::FocusWindow(notifications);
    ImGui::ActivateItemByID(welcomeContent()->GetID("###StudioUpdatesTitle"));
    frame(editor); frame(editor);
    assert(ImGui::GetCurrentContext()->NavWindow->RootWindow==updates);
    auto* content = welcomeSection("##WelcomeProjects");
    assert(content);
    ImGui::ActivateItemByID(ImHashStr("###WelcomeOpen", 0, content->ID));
    frame(editor); frame(editor);
    auto* fileDialog = ImGui::FindWindowByName("###OpenJson");
    assert(fileDialog && fileDialog->Active && std::string(fileDialog->Name).find("Open project") == 0);
    ImGui::ActivateItemByID(fileDialog->GetID("###Cancel"));
    frame(editor); frame(editor);
    const auto invalid = root / "malformed.json";
    assert(writeTextFileAtomically("{malformed", invalid));
    ImGui::ActivateItemByID(ImHashStr("###WelcomeOpen", 0, content->ID));
    frame(editor); frame(editor);
    assert(popupOpen("###OpenJson"));
    selectProjectEntry(editor, fileDialog, invalid);
    ImGui::ActivateItemByID(fileDialog->GetID("###Open"));
    frame(editor); frame(editor);
    assert(popupOpen("###OpenJson"));
    assert(welcomeContent()->Active);
    selectProjectEntry(editor, fileDialog, recent);
    ImGui::ActivateItemByID(fileDialog->GetID("###Open"));
    frame(editor); frame(editor);
    assert(!popupOpen("###OpenJson"));
    assert(projectToJson(editor.project()) == projectToJson(saved));
    assert(!notifications->Active);
    auto* navigation=ImGui::FindWindowByName("##StudioNavigation");
    assert(navigation && navigation->Active);
    ImGui::ActivateItemByID(navigation->GetID("##NavigateSettings"));
    frame(editor); frame(editor);
    assert(editor.nativeSettingsOpen() && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId));
    editor.cancelNativeSettings();
    auto* menubar=ImGui::FindWindowByName("##MainMenuBar");
    assert(menubar && menubar->Active);
    ImGui::ActivateItemByID(ImHashStr("###View",0,menubar->GetID("##MenuBar")));
    frame(editor);
    const auto& menus=ImGui::GetCurrentContext()->OpenPopupStack;
    assert(menus.Size==1 && menus[0].Window);
    ImGui::ActivateItemByID(menus[0].Window->GetID("###StudioUpdatesTitle"));
    frame(editor); frame(editor);
    assert(updates->Active && ImGui::GetCurrentContext()->NavWindow->RootWindow==updates);
    addWindow(editor);
    assert(editor.project().nodes.size() == 2);
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    io.AddKeyEvent(ImGuiKey_S, true);
    frame(editor);
    io.AddKeyEvent(ImGuiKey_S, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    frame(editor);
    const auto savedAgain = loadProjectFile(recent);
    assert(savedAgain && savedAgain.project->nodes.size() == 2);
    addWindow(editor);
    assert(editor.project().nodes.size() == 3 && !editor.requestClose());
    frame(editor);
    auto* unsaved = ImGui::FindWindowByName("###UnsavedTitle");
    assert(unsaved && popupOpen("###UnsavedTitle"));
    assert(std::string(unsaved->Name).find("Unsaved changes") == 0);
    frame(editor); frame(editor);
    assert(unsaved->Size.x <= 538 && unsaved->Size.y <= 210);
    assert(unsaved->Pos.x >= 0 && unsaved->Pos.x + unsaved->Size.x <= io.DisplaySize.x);
    ImGui::ActivateItemByID(unsaved->GetID("###DiscardChanges"));
    frame(editor);
    assert(editor.shouldClose());
    const auto final = loadProjectFile(recent);
    assert(final && final.project->nodes.size() == 2);
  }
  {
    const auto destinationFolder = root / pathFromUtf8(u8"Carpeta de prueba ñ");
    std::filesystem::create_directory(destinationFolder);
    StudioApp editor;
    frame(editor); frame(editor);
    const auto* content = welcomeSection("##WelcomeProjects");
    assert(content);
    const int first = 0;
    const auto recentId = ImHashData(&first, sizeof(first), content->ID);
    ImGui::ActivateItemByID(ImHashStr("###recent", 0, recentId));
    frame(editor); frame(editor);
    assert(!ImGui::FindWindowByName("##StudioWelcome")->Active);
    const auto launchSaveAs = [&] {
      io.AddKeyEvent(ImGuiMod_Ctrl, true);
      io.AddKeyEvent(ImGuiMod_Shift, true);
      io.AddKeyEvent(ImGuiKey_S, true);
      frame(editor);
      io.AddKeyEvent(ImGuiKey_S, false);
      io.AddKeyEvent(ImGuiMod_Shift, false);
      io.AddKeyEvent(ImGuiMod_Ctrl, false);
      frame(editor);
      auto* dialog = ImGui::FindWindowByName("###SaveAs");
      assert(dialog && dialog->Active && popupOpen("###SaveAs"));
      return dialog;
    };
    auto* dialog = launchSaveAs();
    ImGui::ActivateItemByID(dialog->GetID("###Cancel"));
    frame(editor); frame(editor);
    assert(!popupOpen("###SaveAs"));

    dialog = launchSaveAs();
    const auto originalJson = readTextFile(recent, ProjectJson::kMaxProjectBytes);
    selectProjectEntry(editor, dialog, destinationFolder / pathFromUtf8(u8"Copia portátil"));
    ImGui::ActivateItemByID(dialog->GetID("###Save"));
    frame(editor); frame(editor);
    const auto portablePath = destinationFolder / pathFromUtf8(u8"Copia portátil.isfs");
    const auto copy = openStudioProjectFile(portablePath).result;
    assert(copy && projectToJson(*copy.project) == projectToJson(editor.project()));
    assert(originalJson && readTextFile(recent, ProjectJson::kMaxProjectBytes).text == originalJson.text);
    ProjectHistoryFile portableHistory;
    SnapshotManager inherited;
    assert(portableHistory.open(portablePath, inherited) && inherited.snapshots().size() >= 2);
    assert(!popupOpen("###SaveAs"));
    addWindow(editor);
    io.AddKeyEvent(ImGuiMod_Ctrl, true); io.AddKeyEvent(ImGuiKey_O, true);
    frame(editor);
    io.AddKeyEvent(ImGuiKey_O, false); io.AddKeyEvent(ImGuiMod_Ctrl, false);
    frame(editor);
    auto* unsaved = ImGui::FindWindowByName("###UnsavedTitle");
    assert(unsaved && popupOpen("###UnsavedTitle"));
    ImGui::ActivateItemByID(unsaved->GetID("###DiscardChanges"));
    frame(editor); frame(editor);
    auto* openDialog = ImGui::FindWindowByName("###OpenJson");
    assert(openDialog && popupOpen("###OpenJson"));
    selectProjectEntry(editor, openDialog, recent);
    ImGui::ActivateItemByID(openDialog->GetID("###Open"));
    frame(editor); frame(editor);
    assert(!popupOpen("###OpenJson"));
    assert(projectToJson(editor.project()) == projectToJson(*loadProjectFile(recent).project));
    addWindow(editor);
    assert(editor.requestOpenDocument(portablePath));
    frame(editor); frame(editor);
    assert(popupOpen("###UnsavedTitle"));
    ImGui::ActivateItemByID(unsaved->GetID("###Cancel"));
    frame(editor); frame(editor);
    assert(editor.projectPath() == recent && !popupOpen("###UnsavedTitle"));
    assert(editor.requestOpenDocument(portablePath));
    frame(editor); frame(editor);
    ImGui::ActivateItemByID(unsaved->GetID("###DiscardChanges"));
    frame(editor); frame(editor);
    assert(editor.projectPath() == portablePath && !popupOpen("###OpenJson"));
    assert(projectToJson(editor.project()) == projectToJson(*copy.project));
    assert(editor.requestClose());
  }
  {
    StudioApp editor;
    frame(editor); frame(editor);
    auto* content = welcomeSection("##WelcomeProjects");
    assert(content);
    ImGui::ActivateItemByID(ImHashStr("###WelcomeNew",0,content->ID));
    frame(editor); frame(editor);
    auto* dialog = ImGui::FindWindowByName("###ProjectSetup");
    assert(dialog && popupOpen("###ProjectSetup"));
    ImGuiWindow* fields = nullptr;
    for (auto* child : dialog->DC.ChildWindows)
      if (child->ChildId == dialog->GetID("##NewProjectContent")) fields = child;
    assert(fields);
    const auto folder = root / pathFromUtf8(u8"Proyecto recién creado");
    const auto expected = folder / "MyProject.isfs";
    std::filesystem::create_directory(folder);
    assert(writeTextFileAtomically("preserve original",expected));
    enterText(editor,fields->GetID("##ProjectLocation"),pathToUtf8(folder));
    ImGui::ActivateItemByID(dialog->GetID("###CreateProject"));
    frame(editor); frame(editor);
    assert(popupOpen("###ProjectSetup"));
    ImGui::ActivateItemByID(dialog->GetID("###IgnoreExistingFiles"));
    frame(editor); frame(editor);
    auto* confirmation = ImGui::FindWindowByName("###ReplaceProjectTitle");
    assert(confirmation && confirmation->Active);
    ImGui::ActivateItemByID(confirmation->GetID("###Cancel"));
    frame(editor); frame(editor);
    assert(popupOpen("###ProjectSetup") && !confirmation->Active);
    assert(readTextFile(expected,1024).text == "preserve original");
    const auto fresh = root / pathFromUtf8(u8"Nueva ubicación ñ");
    enterText(editor,fields->GetID("##ProjectLocation"),pathToUtf8(fresh));
    ImGui::ActivateItemByID(dialog->GetID("###CreateProject"));
    frame(editor); frame(editor);
    assert(!popupOpen("###ProjectSetup") && openStudioProjectFile(fresh / "MyProject.isfs").result);
    auto* navigation = ImGui::FindWindowByName("##StudioNavigation");
    assert(navigation && navigation->Active);
    ImGui::ActivateItemByID(navigation->GetID("##NavigateAssistant"));
    frame(editor); frame(editor);
    auto* assistant = ImGui::FindWindowByName("###AssistantPanel");
    assert(assistant && assistant->Active && (assistant->Flags & ImGuiWindowFlags_NoMove) == 0);
    assert((assistant->Flags & ImGuiWindowFlags_NoResize) == 0);
    assert(editor.requestClose());
  }
  {
    StudioApp editor(true, saved);
    frame(editor); frame(editor);
    addWindow(editor);
    assert(!editor.requestClose());
    frame(editor);
    auto* unsaved = ImGui::FindWindowByName("###UnsavedTitle");
    assert(unsaved && popupOpen("###UnsavedTitle"));
    io.AddKeyEvent(ImGuiKey_Escape,true); frame(editor);
    io.AddKeyEvent(ImGuiKey_Escape,false); frame(editor);
    assert(!popupOpen("###UnsavedTitle") && !editor.shouldClose());
    assert(editor.project().nodes.size() == 2 && !editor.requestClose());
    frame(editor);

    ImGui::ActivateItemByID(unsaved->GetID("###SaveContinue"));
    frame(editor); frame(editor);
    auto* dialog = ImGui::FindWindowByName("###SaveAs");
    assert(dialog && popupOpen("###SaveAs"));
    ImGui::ActivateItemByID(dialog->GetID("###Cancel"));
    frame(editor); frame(editor);
    assert(!editor.shouldClose() && editor.project().nodes.size() == 2);
    assert(!editor.requestClose());
    frame(editor);
    assert(popupOpen("###UnsavedTitle"));
    ImGui::ActivateItemByID(unsaved->GetID("###DiscardChanges"));
    frame(editor);
    assert(editor.shouldClose());
  }
  {
    const Json legacyAppearance{{"palette", "porcelain"}, {"rounding", 14}};
    assert(writeTextFileAtomically(legacyAppearance.dump(), root / "appearance.json"));
    StudioApp editor;
    frame(editor); frame(editor);
    assert(ImGui::GetStyle().WindowRounding == StudioDesign::panelRadius);
    assert(editor.workspaceColor().x == editorColor(editorPalettes[5].workspace).x);
    openWelcomeSettings(editor);
    auto* categories=settingsChild("##SettingsCategories");
    assert(categories);
    ImGui::ActivateItemByID(categories->GetID("###MarketExtensions"));
    settingsFrame(editor); settingsFrame(editor);
    auto* section=settingsChild("##SettingsSection");
    assert(section);
    ImGui::ActivateItemByID(section->GetID("###WidgetStore"));
    settingsFrame(editor);
    editor.cancelNativeSettings();
    frame(editor); frame(editor);
    auto* store = ImGui::FindWindowByName("###WidgetStore");
    const auto* canvas = ImGui::FindWindowByName("##CenterCanvas");
    assert(store && store->Active && (!canvas || !canvas->Active));
    for (auto* child : store->DC.ChildWindows)
      if (child->ChildId == store->GetID("##MarketContent"))
        ImGui::ActivateItemByID(child->GetID("###CloseMarketplace"));
    frame(editor); frame(editor);
    assert(!store->Active);
    openWelcomeSettings(editor);
    categories=settingsChild("##SettingsCategories");
    assert(categories);
    ImGui::ActivateItemByID(categories->GetID("###EditorAppearance"));
    settingsFrame(editor); settingsFrame(editor);
    section=settingsChild("##SettingsSection");
    assert(section);
    ImGui::ActivateItemByID(section->GetID("##SettingsTheme"));
    settingsFrame(editor);
    auto* palette=ImGui::FindWindowByName("##Combo_00");
    assert(palette && palette->Active);
    ImGui::ActivateItemByID(palette->GetID("Ocean"));
    settingsFrame(editor); settingsFrame(editor);
    auto* settings=ImGui::FindWindowByName("##NativeSettings");
    ImGui::ActivateItemByID(settings->GetID("###StudioSettingsAccept"));
    settingsFrame(editor); frame(editor); frame(editor);
    assert(loadEditorAppearance(root).palette == 2);
    assert(editor.workspaceColor().x == editorColor(editorPalettes[2].workspace).x);
    assert(editor.requestClose());
  }
  {
    StudioApp editor;
    io.DisplaySize = ImVec2(720, 480);
    frame(editor); frame(editor);
    assert(!popupOpen("###RecoveryTitle"));
    for (const auto* id : {"fr", "ko", "ja", "zh"}) {
      const auto option = std::string("###locale_") + id;
      chooseLanguage(editor, option.c_str());
      assert(Json::parse(readTextFile(root / "language.json", 8192).text).at("language") == id);
      assert(welcomeContent()->ContentSizeIdeal.x < welcomeContent()->Size.x);
    }
    chooseLanguage(editor, "###locale_en-wide");
    assert(Json::parse(readTextFile(root / "language.json", 8192).text).at("language") == "en-wide");
    assert(welcomeContent()->ContentSizeIdeal.x < welcomeContent()->Size.x);
    auto* news = welcomeSection("##WelcomeNews");
    assert(news && news->Active && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId));
    // In the stacked layout, scroll the announcement card into view.
    auto* scroll = welcomeContent();
    ImGui::SetScrollY(scroll,news->Pos.y - scroll->Pos.y + scroll->Scroll.y - 12);
    frame(editor); frame(editor);
    assert(news->Pos.y >= scroll->Pos.y && news->Pos.y < scroll->Pos.y + scroll->Size.y);
    assert(writeTextFileAtomically(R"({"dismissed":"workspace-1.0.2"})",root / "welcome_news.json"));
    assert(editor.requestClose());

    StudioApp reopened;
    frame(reopened); frame(reopened);
    ImGui::SetScrollY(welcomeContent(),0);
    frame(reopened);
    assert(welcomeSection("##WelcomeNews"));
    auto* content = welcomeSection("##WelcomeProjects");
    assert(content && content->ContentSizeIdeal.x < content->Size.x);
    ImGui::ActivateItemByID(content->GetID("###WelcomeTemplatePlugin"));
    frame(reopened); frame(reopened);
    const auto* pluginSetup = ImGui::FindWindowByName("###ProjectSetup");
    assert(!pluginSetup || !pluginSetup->Active);
    const auto destination = root / "new-project-test";
    assert(std::filesystem::create_directory(destination));
    assert(writeTextFileAtomically("int existing = 1;\n", destination / "existing.cpp"));
#if defined(_WIN32)
    const auto priorHome = _wgetenv(L"USERPROFILE");
    const std::wstring home = priorHome ? priorHome : L"";
    _wputenv_s(L"USERPROFILE", destination.c_str());
#else
    const auto priorHome = std::getenv("HOME");
    const std::string home = priorHome ? priorHome : "";
    const bool hadHome = priorHome != nullptr;
    setenv("HOME", destination.c_str(), 1);
#endif
    ImGui::ActivateItemByID(content->GetID("###WelcomeNew"));
    frame(reopened); frame(reopened);
#if defined(_WIN32)
    _wputenv_s(L"USERPROFILE", home.c_str());
#else
    if (hadHome) setenv("HOME", home.c_str(), 1);
    else unsetenv("HOME");
#endif
    auto* setup = ImGui::FindWindowByName("###ProjectSetup");
    assert(setup && setup->Active && !std::filesystem::exists(destination / "MyProject.isfs"));
    ImGuiWindow* setupFields = nullptr;
    for (auto* child : setup->DC.ChildWindows)
      if (child->ChildId == setup->GetID("##NewProjectContent")) setupFields = child;
    assert(setupFields);
    ImGui::ActivateItemByID(setupFields->GetID("###ShowTitle"));
    frame(reopened); frame(reopened);
    ImGui::ActivateItemByID(setup->GetID("###CreateProject"));
    frame(reopened); frame(reopened);
    assert(!std::filesystem::exists(destination / "MyProject.isfs"));
    const auto oldProjectFile = destination / "MyProject.isfs";
    const auto oldProject = createDefaultProject("Replace fixture");
    assert(saveStudioIsfsFile(oldProject,oldProjectFile));
    ImGui::ActivateItemByID(setup->GetID("###IgnoreExistingFiles"));
    frame(reopened); frame(reopened);
    auto* overwrite = ImGui::FindWindowByName("###ReplaceProjectTitle");
    assert(overwrite && overwrite->Active);
    assert(openStudioProjectFile(oldProjectFile).result.project->name == "Replace fixture");
    ImGui::ActivateItemByID(overwrite->GetID("###ReplaceProjectConfirm"));
    frame(reopened); frame(reopened);
    assert(!popupOpen("###ProjectSetup"));
    const auto projectFile = destination / "MyProject.isfs";
    const auto created = openStudioProjectFile(projectFile).result;
    assert(created && reopened.project().name == "MyProject" && created.project->canvas.freePlacement);
    assert(created.project->canvas.width == 1280 && created.project->nodes.front().props.noTitleBar);
    assert(workspaceFiles(projectFile, workspaceMetadata(*created.project)).empty());
    assert(!workspaceFile(destination, "../existing.cpp"));
    const auto existing = workspaceFiles(projectFile, Json{{"adoptExisting", true}});
    assert(existing.size() == 1 && existing.contains("existing.cpp"));
    assert(!writeTextFileAtomically("overwritten", destination / "existing.cpp", workspaceTextLimit, false));
    assert(readTextFile(destination / "existing.cpp", workspaceTextLimit).text == "int existing = 1;\n");
    auto* menu = ImGui::FindWindowByName("##MainMenuBar");
    assert(menu);
    ImGui::ActivateItemByID(ImHashStr("###Ide", 0, menu->GetID("##MenuBar")));
    frame(reopened); frame(reopened);
    auto* ide = ImGui::FindWindowByName("##IdeWorkspace");
    assert(ide && ide->Active);
    auto* actions = ImGui::FindWindowByName("##StudioIdeActions");
    assert(actions && actions->Active);
    const auto choose = [&](const char* selector, const char* value) {
      ImGui::ActivateItemByID(actions->GetID(selector));
      frame(reopened); frame(reopened);
      const auto& stack = ImGui::GetCurrentContext()->OpenPopupStack;
      assert(stack.Size == 1 && stack[0].Window);
      ImGui::ActivateItemByID(stack[0].Window->GetID(value));
      frame(reopened); frame(reopened);
      assert(stack.empty());
    };
    choose("##IdeRenderer", "Vulkan");
    choose("##Lenguaje", "Python");
    choose("##Lenguaje", "C++");
    choose("##IdeRenderer", "OpenGL");
    const auto child = [&](const char* name) -> ImGuiWindow* {
      for (auto* window : ide->DC.ChildWindows)
        if (window->ChildId == ide->GetID(name)) return window;
      return nullptr;
    };
    auto* files = child("##IdeFiles");
    assert(files && files->Active && files->DC.ChildWindows.Size == 1);
    auto* tree = files->DC.ChildWindows.front();
    const auto render = [&] { frame(reopened); };
    const auto clickIde = [&](ImGuiID id) { StudioPointerTest::click(id,render); };
    clickIde(ImHashStr("###WorkspaceNewFile",0,tree->GetID("###WorkspaceFolder")));
    clickIde(tree->GetID("###WorkspaceCustomCpp"));
    const auto path = destination / customPreviewFilename;
    const auto custom = readTextFile(path,workspaceTextLimit);
    const auto updated = openStudioProjectFile(projectFile).result;
    assert(custom && custom.text.find("RenderStudioCustomUI()") != std::string::npos);
    assert(updated && workspaceFiles(projectFile,workspaceMetadata(*updated.project)).size() == 1);
    auto* status = ImGui::FindWindowByName("###ProjectStatus");
    if (status && status->Active) clickIde(status->GetID("###CloseMessage"));

    auto& platform = ImGui::GetPlatformIO();
    auto* previousClipboard = platform.Platform_SetClipboardTextFn;
    auto* previousClipboardRead = platform.Platform_GetClipboardTextFn;
    auto* previousClipboardData = platform.Platform_ClipboardUserData;
    std::string clipboard;
    platform.Platform_ClipboardUserData = &clipboard;
    platform.Platform_SetClipboardTextFn = [](ImGuiContext* context,const char* text) {
      *static_cast<std::string*>(context->PlatformIO.Platform_ClipboardUserData) = text;
    };
    platform.Platform_GetClipboardTextFn = [](ImGuiContext* context) {
      return static_cast<std::string*>(context->PlatformIO.Platform_ClipboardUserData)->c_str();
    };
    auto* doc = child("##IdeSource");
    assert(doc && doc->Active);
    clickIde(files->GetID("###IdeExplorerCopyPath"));
    assert(clipboard == customPreviewFilename);
    std::string external = custom.text+"// refreshed source\n";
    for (int i=0; i<1100; ++i) external += "// scrolling fixture\r\n";
    external += "/* Café 한글 日本語 中文\r */"+std::string(177,' ')+"\tconstexpr int numero = 42;\r\n";
    assert(writeTextFileAtomically(external,path,workspaceTextLimit));
    clickIde(files->GetID("###WorkspaceRefresh"));
    clickIde(doc->GetID("###CopyCode"));
    assert(clipboard == external);

    const auto inputId = ImHashStr("##WorkspaceEdit",0,ImHashStr(customPreviewFilename,0,doc->ID));
    ImGui::ActivateItemByID(inputId);
    render(); render();
    assert(ImGui::GetActiveID() == inputId);
    io.AddKeyEvent(ImGuiMod_Ctrl,true);
    io.AddKeyEvent(ImGuiKey_End,true);
    render();
    io.AddKeyEvent(ImGuiKey_End,false);
    io.AddKeyEvent(ImGuiMod_Ctrl,false);
    render();
    // The last non-empty line is outside both original scroll ranges.
    const auto press = [&](ImGuiKey key, bool shortcut = false) {
      if (shortcut) io.AddKeyEvent(ImGuiMod_Ctrl,true);
      io.AddKeyEvent(key,true); render();
      io.AddKeyEvent(key,false);
      if (shortcut) io.AddKeyEvent(ImGuiMod_Ctrl,false);
      render();
    };
    press(ImGuiKey_UpArrow);
    press(ImGuiKey_End);
    const auto* input = doc->DC.ChildWindows.front();
    assert(input->ChildId == inputId && input->Scroll.y > 1000);
    assert(ImGui::GetInputTextState(inputId)->Scroll.x > 100);
    const auto palette = StudioDesign::syntaxColors();
    const auto tokenVisible = [&](Code::Role role) {
      const auto ink = palette[static_cast<size_t>(role)];
      return std::any_of(input->DrawList->VtxBuffer.begin(),input->DrawList->VtxBuffer.end(),
        [ink](const ImDrawVert& vertex) { return vertex.col == ink; });
    };
    for (int i=0; i<150 && !tokenVisible(Code::Role::Keyword); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(4));
      render();
    }
    assert(tokenVisible(Code::Role::Keyword) && tokenVisible(Code::Role::Number));

    press(ImGuiKey_End,true);
    constexpr char additional[] = "\n// Café 한글 日本語 中文\n";
    clipboard = additional;
    press(ImGuiKey_V,true);
    auto* state = ImGui::GetInputTextState(inputId);
    assert(std::string_view(state->TextA.Data,state->TextLen) == external+additional);
    press(ImGuiKey_Z,true);
    assert(std::string_view(state->TextA.Data,state->TextLen) == external);
    press(ImGuiKey_Y,true);
    assert(std::string_view(state->TextA.Data,state->TextLen) == external+additional);
    const auto close = StudioPointerTest::bounds(doc->GetID("###IdeCloseDocument"),render);
    StudioPointerTest::move(close.GetCenter(),render);
    io.AddMouseButtonEvent(0,true); render();
    io.AddMouseButtonEvent(0,false); render();
    assert(readTextFile(path,workspaceTextLimit).text == external);
    clickIde(doc->GetID("###WorkspaceSaveFile"));
    const auto edited = readTextFile(path,workspaceTextLimit);
    assert(edited && edited.text == external+additional);
    clickIde(doc->GetID("###IdeCloseDocument"));
    assert(doc->DC.ChildWindows.empty());

    clickIde(files->GetID("###IdeHideFiles"));
    assert(!files->Active);
    clickIde(doc->GetID("###IdeShowFiles"));
    assert(files->Active && tree->Active);
    const auto generated = ImHashStr("##IdeFile",0,ImHashStr("CMakeLists.txt",0,tree->GetID("###GeneratedCode")));
    clickIde(generated);
    clickIde(doc->GetID("###CopyCode"));
    assert(clipboard.find("project(StudioExport") != std::string::npos);

    io.DisplaySize = {680,480};
    render(); render();
    assert(!files->Active && doc->Active);
    clickIde(doc->GetID("###IdeShowFiles"));
    assert(files->Active && !doc->Active);
    clickIde(files->GetID("###IdeHideFiles"));
    assert(!files->Active && doc->Active);
    io.DisplaySize = {1440,860};
    render(); render();
    ImGui::ActivateItemByID(ImHashStr("###Preview",0,menu->GetID("##MenuBar")));
    render(); render();
    const auto* preview = ImGui::FindWindowByName("##PreviewCanvas");
    auto* previewActions = ImGui::FindWindowByName("##StudioActions");
    assert(preview && preview->Active && previewActions && previewActions->Active);
    const auto combinedPreview = previewActions->GetID("###PreviewWithCode");
    assert(StudioPointerTest::bounds(combinedPreview,render).GetWidth() > 0);
    io.DisplaySize = {580,480};
    render(); render();
    const auto compactAction = StudioPointerTest::bounds(combinedPreview,render);
    assert(compactAction.Min.x >= 0 && compactAction.Max.x <= io.DisplaySize.x);
    io.DisplaySize = {1440,860};
    render(); render();
    platform.Platform_SetClipboardTextFn = previousClipboard;
    platform.Platform_GetClipboardTextFn = previousClipboardRead;
    platform.Platform_ClipboardUserData = previousClipboardData;
    if (argc == 3) {
      const auto fontFile = destination / "test-font.ttf";
      const auto noticeFile = destination / "font-OFL.txt";
      assert(std::filesystem::copy_file(pathFromUtf8(argv[1]),fontFile));
      assert(std::filesystem::copy_file(pathFromUtf8(argv[2]),noticeFile));
      const auto activate = [&](ImGuiID id) {
        ImGui::ActivateItemByID(id); render(); render();
      };
      activate(ImHashStr("###View",0,menu->GetID("##MenuBar")));
      const auto& popups = ImGui::GetCurrentContext()->OpenPopupStack;
      assert(popups.Size == 1 && popups[0].Window);
      activate(popups[0].Window->GetID("###ProjectFonts"));
      auto* library = ImGui::FindWindowByName("###ProjectFonts");
      assert(library && library->Active);
      const auto chooseFile = [&](const char* key,const std::filesystem::path& path) {
        enterText(reopened,library->GetID(key),pathToUtf8(path));
      };
      chooseFile("###ProjectFontChoose",fontFile);
      chooseFile("###ProjectFontChooseNotice",noticeFile);
      activate(library->GetID("###ProjectFontConsent"));
      activate(library->GetID("###ProjectFontDistribution"));
      activate(library->GetID("###ProjectFontImport"));
      const auto ids = listProjectFontIds(root);
      assert(ids.size() == 1);
      activate(library->GetID("###ProjectFontApply"));
      assert(reopened.project().projectFontId == ids.front());
      const auto* imported = reopened.activeProjectFont();
      assert(imported && imported->canDistribute() && imported->name == "test-font.ttf");
      assert(imported->notice == readTextFile(noticeFile,projectFontNoticeLimit).text);
      activate(library->GetID("###ProjectFontDefault"));
      assert(reopened.project().projectFontId.empty() && !reopened.activeProjectFont());
      assert(listProjectFontIds(root) == ids);
    }
    assert(reopened.requestClose());
  }
  std::string reusableId;
  {
    io.DisplaySize = ImVec2(1440, 860);
    StudioApp editor(true, saved);
    frame(editor); frame(editor);
    const auto activate = [&](ImGuiID id) {
      ImGui::ActivateItemByID(id);
      frame(editor); frame(editor);
    };
    const auto type = [&](ImGuiID id, const std::string& value) {
      activate(id);
      assert(ImGui::GetActiveID() == id);
      io.AddInputCharactersUTF8(value.c_str()); frame(editor);
      io.AddKeyEvent(ImGuiKey_Enter, true); frame(editor);
      io.AddKeyEvent(ImGuiKey_Enter, false); frame(editor);
    };
    const auto selectTab = [&](const char* key) {
      const auto* library = ImGui::FindWindowByName("###Library");
      assert(library && library->Active);
      const auto barId = ImHashStr("##WidgetLibraryTabs", 0, library->ID);
      auto* tabs = ImGui::GetCurrentContext()->TabBars.GetByKey(barId);
      assert(tabs && tabs->Tabs.Size == 3);
      const auto id = ImHashStr(key, 0, barId);
      for (const auto& tab : tabs->Tabs) {
        if (tab.ID != id) continue;
        io.AddMousePosEvent(tabs->BarRect.Min.x + tab.Offset + tab.Width * 0.5f, tabs->BarRect.GetCenter().y);
        frame(editor);
        io.AddMouseButtonEvent(0, true); frame(editor);
        io.AddMouseButtonEvent(0, false); frame(editor); frame(editor);
        assert(tabs->SelectedTabId == id);
        return id;
      }
      std::abort();
    };
    const auto paletteItems = [] {
      const auto* win = ImGui::FindWindowByName("##WidgetPalette");
      assert(win && win->DC.ChildWindows.Size == 1);
      return win->DC.ChildWindows[0]->ID;
    };
    const auto toolbar = [] {
      auto* window = ImGui::FindWindowByName("##MainMenuBar");
      assert(window);
      return window->GetID("##MenuBar");
    };

    const auto* palette = ImGui::FindWindowByName("##WidgetPalette");
    activate(ImHashStr("###Library", 0, palette->ID));
    const auto createTab = selectTab("###LibraryCreate");
    type(ImHashStr("##LibraryName", 0, createTab), "Grupo reusable");
    activate(ImHashStr("###LibraryCreateDesign", 0, createTab));
    assert(!ImGui::FindWindowByName("###Library")->Active);
    activate(ImHashStr("###PaletteText", 0, paletteItems()));
    activate(ImHashStr("###PaletteButton", 0, paletteItems()));
    activate(ImHashStr("###LibrarySave", 0, toolbar()));
    assert(projectToJson(editor.project()) == projectToJson(saved));
    StudioWidgetLibrary library;
    assert(library.load(root) && library.entries().size() == 1);
    reusableId = library.entries().front().id;
    assert(library.entries().front().node->type == WidgetType::Group);
    assert(library.entries().front().node->children.size() == 2);

    const auto ownTab = selectTab("###LibraryCustom");
    activate(ImHashStr("###LibraryEdit", 0, ownTab));
    const auto nameField = ImHashStr("##WidgetDraftName", 0, toolbar());
    activate(nameField);
    assert(ImGui::GetActiveID() == nameField);
    io.AddKeyEvent(ImGuiMod_Ctrl, true); io.AddKeyEvent(ImGuiKey_A, true); frame(editor);
    io.AddKeyEvent(ImGuiKey_A, false); io.AddKeyEvent(ImGuiMod_Ctrl, false); frame(editor);
    io.AddInputCharactersUTF8("Grupo editado"); frame(editor);
    io.AddKeyEvent(ImGuiKey_Enter, true); frame(editor);
    io.AddKeyEvent(ImGuiKey_Enter, false); frame(editor);
    activate(ImHashStr("###LibrarySave", 0, toolbar()));
    assert(library.load(root) && library.find(reusableId)->name == "Grupo editado");

    selectTab("###LibraryCreate");
    type(ImHashStr("##LibraryName", 0, createTab), "Casilla reusable");
    ImGui::ActivateItemByID(ImHashStr("##LibraryBaseControl", 0, createTab));
    frame(editor);
    auto* templates = ImGui::FindWindowByName("##Combo_00");
    assert(templates && templates->Active);
    activate(templates->GetID("###PaletteCheckbox"));
    activate(ImHashStr("###LibraryCreateDesign", 0, createTab));
    activate(ImHashStr("###LibrarySave", 0, toolbar()));
    assert(library.load(root) && library.entries().size() == 2);
    assert(library.entries().back().node->type == WidgetType::Checkbox);
    assert(projectToJson(editor.project()) == projectToJson(saved));

    const auto path = root / pathFromUtf8(u8"widget portátil.json");
    assert(library.exportFile(*library.find(reusableId), path));
    const auto importTab = selectTab("###LibraryImport");
    type(ImHashStr("##LibraryImportPath", 0, importTab), pathToUtf8(path));
    activate(ImHashStr("###LibraryImport", 0, importTab));
    assert(library.load(root) && library.entries().size() == 3);

    selectTab("###LibraryCustom");
    activate(ImHashStr("###LibraryInsert", 0, ownTab));
    const auto& children = editor.project().nodes.front().children;
    assert(children.size() == 1 && children.front().type == WidgetType::Group);
    assert(children.front().children.size() == 2 && editor.undoCount() == 1);
    assert(!editor.requestClose());
    frame(editor);
    auto* unsaved = ImGui::FindWindowByName("###UnsavedTitle");
    activate(unsaved->GetID("###DiscardChanges"));
    assert(editor.shouldClose());
  }
  {
    KnobsPackage files;
    for (size_t i = 0; i < files.size(); ++i) files[i] = KnobsSource::files[i].contents;
    assert(installKnobsPackage(root, files));
    StudioApp reopened(true, saved);
    frame(reopened); frame(reopened);
    const auto* palette = ImGui::FindWindowByName("##WidgetPalette");
    assert(palette && palette->DC.ChildWindows.Size == 1);
    auto* list = palette->DC.ChildWindows[0];
    ImGui::SetScrollY(list, list->ScrollMax.y);
    frame(reopened); frame(reopened);
    const auto entry = std::find_if(reopened.editTargets().begin(), reopened.editTargets().end(),
      [&](const auto& item) { return item.nodeId == "library/" + reusableId; });
    assert(entry != reopened.editTargets().end() && entry->paletteTemplate);
    const ImVec2 source((entry->minimum.x + entry->maximum.x) * 0.5f, (entry->minimum.y + entry->maximum.y) * 0.5f);
    assert(source.y >= entry->clipMinimum.y && source.y <= entry->clipMaximum.y);
    const auto& report = reopened.designReport().items;
    const auto anchor = std::find_if(report.begin(), report.end(), [&](const auto& item) {
      return item.nodeId == saved.nodes.front().id && item.optionIndex == -1;
    });
    assert(anchor != report.end());
    const ImVec2 drop(anchor->minimum.x + 90, anchor->minimum.y + 100);
    io.AddMousePosEvent(source.x, source.y); frame(reopened);
    io.AddMouseButtonEvent(0, true); frame(reopened);
    io.AddMousePosEvent(drop.x, drop.y); frame(reopened);
    io.AddMouseButtonEvent(0, false); frame(reopened); frame(reopened);
    assert(reopened.project().nodes.front().children.size() == 1);
    assert(reopened.project().nodes.front().children.front().children.size() == 2);
    assert(reopened.undoCount() == 1);

    ImGui::ActivateItemByID(ImHashStr("###CatalogKnob", 0, list->ID));
    frame(reopened); frame(reopened);
    assert(reopened.project().nodes.front().children.front().children.back().type == WidgetType::Knob);
    assert(reopened.designReport().limitations.empty());
    const auto withDial = projectToJson(reopened.project());

    auto* menubar = ImGui::FindWindowByName("##MainMenuBar");
    assert(menubar);
    ImGui::ActivateItemByID(ImHashStr("###ShellTools", 0, menubar->GetID("##MenuBar")));
    frame(reopened);
    const auto& settings = ImGui::GetCurrentContext()->OpenPopupStack;
    assert(settings.Size == 1 && settings[0].Window);
    ImGui::ActivateItemByID(settings[0].Window->GetID("###WidgetStore"));
    frame(reopened); frame(reopened);
    auto* store = ImGui::FindWindowByName("###WidgetStore");
    assert(store && store->Active);
    const auto child = [&](const char* name) {
      for (auto* window : store->DC.ChildWindows)
        if (window->ChildId == store->GetID(name)) return window;
      return static_cast<ImGuiWindow*>(nullptr);
    };
    auto* content = child("##MarketContent");
    auto* sidebar = child("##MarketSidebar");
    assert(content && content->Active && sidebar && sidebar->Active);
    const auto render = [&] { frame(reopened); };
    const auto search = sidebar->GetID("##StoreSearch");
    StudioPointerTest::click(search,render);
    io.AddInputCharactersUTF8("implot");
    render(); render();
    const auto* searchState = ImGui::GetInputTextState(search);
    assert(searchState && std::string_view(searchState->TextA.Data,searchState->TextLen) == "implot");
    auto& platform = ImGui::GetPlatformIO();
    const auto open = platform.Platform_OpenInShellFn;
    static std::string openedUrl;
    openedUrl.clear();
    platform.Platform_OpenInShellFn = [](ImGuiContext*,const char* url) { openedUrl = url; return true; };
    const auto implot = content->GetID("ImPlot");
    StudioPointerTest::click(ImHashStr("###MarketDownloadSource",0,implot),render);
    assert(openedUrl == "https://github.com/epezent/implot/archive/v0.17.zip");
    platform.Platform_OpenInShellFn = open;
    StudioPointerTest::click(content->GetID("###MarketClear"),render);
    StudioPointerTest::click(content->GetID("###MarketFonts"),render);
    assert(StudioPointerTest::bounds(content->GetID("###ProjectFonts"),render).GetWidth() > 0);
    const auto font = content->GetID("Inter");
    assert(StudioPointerTest::bounds(ImHashStr("###MarketFontSource",0,font),render).GetWidth() > 0);
    StudioPointerTest::click(sidebar->GetID("###MarketInstalledSide"),render);
    const auto knob = content->GetID("imgui-knobs");
    StudioPointerTest::click(ImHashStr("###CatalogRemove",0,knob),render);
    assert(hasInstalledKnobs(root));
    auto* removal = GImGui->OpenPopupStack.back().Window;
    assert(removal);
    StudioPointerTest::click(removal->GetID("###CatalogRemove"),render);
    assert(!hasInstalledKnobs(root) && projectToJson(reopened.project()) == withDial);
    auto* rail = ImGui::FindWindowByName("##StudioNavigation");
    assert(rail && rail->Active);
    StudioPointerTest::click(rail->GetID("##NavigateStore"),render);
    assert(!reopened.designReport().limitations.empty() && projectToJson(reopened.project()) == withDial);
    StudioPointerTest::click(rail->GetID("##NavigateStore"),render);
    StudioPointerTest::click(content->GetID("###MarketAdd"),render);
    const auto& popups = ImGui::GetCurrentContext()->OpenPopupStack;
    assert(popups.Size == 1 && popups[0].Window);
    StudioPointerTest::click(popups[0].Window->GetID("###MarketManageSources"),render);
    StudioPointerTest::click(content->GetID("##RepositoryUrl"),render);
    io.AddInputCharactersUTF8("https://github.com/epezent/ImPlot");
    render(); render();
    StudioPointerTest::click(content->GetID("###MarketAddRepository"),render);
    StudioMarketplace sourcePrefs;
    sourcePrefs.load(root);
    assert(sourcePrefs.repositories().size() == 1 && sourcePrefs.repositories()[0].slug == "epezent/implot");
    const auto repositoryId = content->GetID("epezent/implot");
    platform.Platform_OpenInShellFn = [](ImGuiContext*,const char* url) { openedUrl = url; return true; };
    StudioPointerTest::click(ImHashStr("###Open",0,repositoryId),render);
    assert(openedUrl == "https://github.com/epezent/implot");
    platform.Platform_OpenInShellFn = open;
    StudioPointerTest::click(ImHashStr("###MarketRemoveRepository",0,repositoryId),render);
    sourcePrefs.load(root);
    assert(sourcePrefs.repositories().empty());
    StudioPointerTest::click(content->GetID("###MarketAdd"),render);
    assert(popups.Size == 1 && popups[0].Window);
    StudioPointerTest::click(popups[0].Window->GetID("###MarketImportWidget"),render);
    render(); // Dear ImGui applies the queued tab selection on the following frame.
    assert(store->Active && content->Active);
    const auto barId = content->GetID("##WidgetLibraryTabs");
    const auto* tabs = ImGui::GetCurrentContext()->TabBars.GetByKey(barId);
    assert(tabs && tabs->SelectedTabId == ImHashStr("###LibraryImport",0,barId));
  }
  {
    const auto layoutRoot = root / "layout-tests";
    assert(std::filesystem::create_directory(layoutRoot));
#if defined(_WIN32)
    _wputenv_s(L"IMGUI_STUDIO_STATE_DIR", layoutRoot.c_str());
#else
    setenv("IMGUI_STUDIO_STATE_DIR", layoutRoot.c_str(), 1);
#endif
    auto layout = loadEditorLayout(layoutRoot);
    assert(!layout.code);
    layout.code = true;
    assert(saveEditorLayout(layoutRoot, layout));
    StudioApp editor(true, saved);
    io.AddMousePosEvent(40, 40);
    frame(editor); frame(editor);
    const auto panel = [](const char* name) {
      auto* window = ImGui::FindWindowByName(name);
      assert(window);
      return window;
    };
    const auto panelMenu = [&](StudioApp& app, const char* item) {
      const auto menubar = panel("##MainMenuBar")->GetID("##MenuBar");
      ImGui::ActivateItemByID(ImHashStr("###View", 0, menubar));
      frame(app);
      const auto& popups = ImGui::GetCurrentContext()->OpenPopupStack;
      assert(popups.Size == 1 && popups[0].Window);
      ImGui::ActivateItemByID(popups[0].Window->GetID("###EditorPanels"));
      frame(app);
      assert(popups.Size == 2 && popups[1].Window);
      ImGui::ActivateItemByID(popups[1].Window->GetID(item));
      frame(app); frame(app);
    };
    const auto drag = [&](const char* divider, float dx, float dy) {
      const auto bounds = panel(divider)->Rect();
      const bool vertical = dx != 0;
      assert((vertical ? bounds.GetWidth() : bounds.GetHeight()) == 4.0f);
      const auto center = bounds.GetCenter();
      const auto outside = vertical ? ImVec2(bounds.Max.x + 2, center.y) : ImVec2(center.x, bounds.Max.y + 2);
      const auto cursor = vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS;
      io.AddMousePosEvent(outside.x, outside.y); frame(editor);
      assert(ImGui::GetMouseCursor() != cursor);
      if (vertical) assert(panel(divider)->DrawList->VtxBuffer.Size >= 8);
      io.AddMousePosEvent(center.x, center.y); frame(editor);
      assert(ImGui::GetMouseCursor() == cursor);
      io.AddMouseButtonEvent(ImGuiMouseButton_Left, true); frame(editor);
      auto* splitter = panel(divider);
      if (ImGui::GetActiveID() != splitter->GetID("##Resize")) {
        const auto* hovered = ImGui::GetCurrentContext()->HoveredWindow;
        std::cerr << divider << " was not grabbed at " << center.x << ", " << center.y
                  << " (hovered " << (hovered ? hovered->Name : "none") << ")\n";
      }
      assert(ImGui::GetActiveID() == splitter->GetID("##Resize"));
      io.AddMousePosEvent(center.x + dx, center.y + dy); frame(editor);
      io.AddMouseButtonEvent(ImGuiMouseButton_Left, false); frame(editor); frame(editor);
    };
    drag("##LeftSplitter", 45, 0);
    drag("##InspectorSplitter", -50, 0);
    drag("##HierarchySplitter", 0, 40);
    drag("##CodeSplitter", 0, -36);
    const auto customLayout = loadEditorLayout(layoutRoot);
    assert(customLayout.leftWidth == 305 && customLayout.inspectorWidth == 350);
    assert(customLayout.hierarchyHeight == 184 && customLayout.codeHeight == 260);
    assert(projectToJson(editor.project()) == projectToJson(saved) && editor.undoCount() == 0);
    const auto codePanel = EditorPanel::Code;
    const auto codeClick = [&](const char* id) {
      StudioPointerTest::click(panel("##CodeDrawer")->GetID(id),[&] { frame(editor); });
    };
    codeClick("###PinPanel");
    assert(loadEditorLayout(layoutRoot).panel(codePanel).floating);
    codeClick("###PanelOptions");
    auto* popup = GImGui->OpenPopupStack.back().Window;
    assert(popup && popup->Active);
    StudioPointerTest::click(popup->GetID("###PanelDock"),[&] { frame(editor); });
    assert(GImGui->OpenPopupStack.empty() && !loadEditorLayout(layoutRoot).panel(codePanel).floating);
    codeClick("###MinimizePanel");
    assert(panel("##CodeDrawer")->Active && panel("##CodeDrawer")->Size.y < 60);
    assert(loadEditorLayout(layoutRoot).code && loadEditorLayout(layoutRoot).panel(codePanel).folded);
    codeClick("###MinimizePanel");
    assert(panel("##CodeDrawer")->Size.y == 260 && !loadEditorLayout(layoutRoot).panel(codePanel).folded);
    codeClick("###ClosePanel");
    assert(!panel("##CodeDrawer")->Active && !loadEditorLayout(layoutRoot).code);
    assert(editor.requestClose());

    StudioApp reopened(true, createDefaultProject("Different project"));
    frame(reopened); frame(reopened);
    assert(panel("##WidgetPalette")->Size.x == 305 && panel("##RightInspector")->Size.x == 350);
    assert(panel("##Hierarchy")->Size.y == 184 && !panel("##CodeDrawer")->Active);
    assert(panel("##CenterCanvas")->Size.y == ImGui::GetMainViewport()->WorkSize.y);
    io.DisplaySize = ImVec2(720, 480);
    frame(reopened); frame(reopened);
    assert(panel("##CenterCanvas")->Size.x >= 280);
    const auto compactLayout = loadEditorLayout(layoutRoot);
    assert(compactLayout.leftWidth == 305 && compactLayout.inspectorWidth == 350);
    io.DisplaySize = ImVec2(1440, 860);
    frame(reopened); frame(reopened);
    assert(panel("##WidgetPalette")->Size.x == 305 && panel("##RightInspector")->Size.x == 350);
    panelMenu(reopened, "###CanvasOnly");
    assert(loadEditorLayout(layoutRoot).canvasOnly);
    assert(reopened.requestClose());

    StudioApp canvasOnly(true, saved);
    frame(canvasOnly); frame(canvasOnly);
    assert(panel("##CenterCanvas")->Size.x == ImGui::GetMainViewport()->WorkSize.x);
    assert(!panel("##WidgetPalette")->Active && !panel("##Hierarchy")->Active &&
           !panel("##RightInspector")->Active && !panel("##CodeDrawer")->Active);
    panelMenu(canvasOnly, "###CanvasOnly");
    assert(panel("##WidgetPalette")->Active && panel("##RightInspector")->Active && !panel("##CodeDrawer")->Active);
    panelMenu(canvasOnly, "###CodePanel");
    assert(panel("##CodeDrawer")->Active && panel("##CodeDrawer")->Size.y == 260);
    panelMenu(canvasOnly, "###ResetEditorLayout");
    assert(panel("##WidgetPalette")->Size.x == 260 && panel("##RightInspector")->Size.x == 300);
    const auto dragHeader = [&](const char* name, EditorPanel id, ImVec2 delta) {
      auto* window = panel(name);
      const ImVec2 from(window->Pos.x + 40, window->Pos.y + 18);
      io.AddMousePosEvent(from.x - 2, from.y); frame(canvasOnly);
      io.AddMousePosEvent(from.x, from.y); frame(canvasOnly);
      io.AddMouseButtonEvent(0, true); frame(canvasOnly);
      assert(ImGui::GetActiveID() == window->GetID("##MovePanel"));
      io.AddMousePosEvent(from.x + delta.x, from.y + delta.y); frame(canvasOnly);
      io.AddMouseButtonEvent(0, false); frame(canvasOnly); frame(canvasOnly);
      assert(loadEditorLayout(layoutRoot).panel(id).floating);
    };
    dragHeader("##RightInspector", EditorPanel::Inspector, {-60, 100});
    auto* right = panel("##RightInspector");
    const auto resizeFloating = [&](bool vertical) {
      const ImVec2 from(vertical ? right->Pos.x + 130 : right->Pos.x + right->Size.x - 1,
        vertical ? right->Pos.y + right->Size.y - 1 : right->Pos.y + 160);
      const float previous = vertical ? right->Size.y : right->Size.x;
      const auto cursor = vertical ? ImGuiMouseCursor_ResizeNS : ImGuiMouseCursor_ResizeEW;
      io.AddMousePosEvent(from.x, from.y);
      for (int i = 0; i < 8; ++i) frame(canvasOnly);
      assert(ImGui::GetMouseCursor() == cursor);
      io.AddMouseButtonEvent(0, true); frame(canvasOnly);
      io.AddMousePosEvent(from.x + (vertical ? 0 : 32), from.y + (vertical ? 32 : 0)); frame(canvasOnly);
      io.AddMouseButtonEvent(0, false); frame(canvasOnly); frame(canvasOnly);
      assert((vertical ? right->Size.y : right->Size.x) >= previous + 30);
    };
    resizeFloating(false);
    resizeFloating(true);
    const ImVec4 debugGrip{1,0,1,1};
    ImGui::PushStyleColor(ImGuiCol_ResizeGrip, debugGrip);
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    frame(canvasOnly); frame(canvasOnly);
    ImGui::PopStyleColor();
    const ImU32 gripColor = ImGui::ColorConvertFloat4ToU32(debugGrip);
    for (const auto& vertex : right->DrawList->VtxBuffer) assert(vertex.col != gripColor);
    const ImVec2 corner(right->Pos.x + right->Size.x - 2,right->Pos.y + right->Size.y - 2);
    const ImVec2 previous = right->Size;
    io.AddMousePosEvent(corner.x,corner.y);
    frame(canvasOnly); frame(canvasOnly);
    assert(ImGui::GetMouseCursor() == ImGuiMouseCursor_ResizeNWSE);
    io.AddMouseButtonEvent(0,true); frame(canvasOnly);
    io.AddMousePosEvent(corner.x+16,corner.y+14); frame(canvasOnly);
    io.AddMouseButtonEvent(0,false); frame(canvasOnly); frame(canvasOnly);
    assert(right->Size.x >= previous.x+14 && right->Size.y >= previous.y+12);
    dragHeader("##WidgetPalette", EditorPanel::Widgets, {24, 55});
    dragHeader("##Hierarchy", EditorPanel::Hierarchy, {380, -430});
    panelMenu(canvasOnly, "###CodePanel");
    dragHeader("##CodeDrawer", EditorPanel::Code, {80, -425});
    const auto floating = loadEditorLayout(layoutRoot);
    assert(canvasOnly.requestClose());
    StudioApp restored(true, saved);
    frame(restored); frame(restored);
    assert(panel("##RightInspector")->Size.x == floating.panel(EditorPanel::Inspector).width);
    assert(panel("##RightInspector")->Size.y == floating.panel(EditorPanel::Inspector).height);
    assert(panel("##CodeDrawer")->Pos.y < 300 && floating.panel(EditorPanel::Code).floating);
    assert(restored.requestClose());
  }
  {
    StudioApp compact(false, saved);
    io.DisplaySize = {500,360};
    frame(compact); frame(compact);
    auto* modes = ImGui::FindWindowByName("##StudioCompactModes");
    assert(modes && modes->Active);
    const auto activate = [&](const char* name) {
      ImGui::ActivateItemByID(ImHashStr(name,0,modes->GetID("##MenuBar")));
      frame(compact); frame(compact);
      assert(ImGui::FindWindowByName("##StudioTitle")->Active);
      assert(ImGui::FindWindowByName("##MainMenuBar")->Active);
      assert(ImGui::FindWindowByName("##StudioStatus")->Active);
    };
    activate("###Ide");
    assert(ImGui::FindWindowByName("##IdeWorkspace")->Active);
    activate("###Preview");
    assert(!ImGui::FindWindowByName("##IdeWorkspace")->Active);
    activate("###Designer");
    assert(ImGui::FindWindowByName("##CenterCanvas")->Active);
    io.DisplaySize = {1440,860};
    frame(compact); frame(compact);
    auto* rail = ImGui::FindWindowByName("##StudioNavigation");
    auto* menu = ImGui::FindWindowByName("##MainMenuBar");
    assert(rail && rail->Active && menu && menu->Active);
    const auto openStore = [&] {
      ImGui::ActivateItemByID(rail->GetID("##NavigateStore"));
      frame(compact); frame(compact);
      assert(ImGui::FindWindowByName("###WidgetStore")->Active);
    };
    const auto menuAction = [&](const char* top, const char* action) {
      ImGui::ActivateItemByID(ImHashStr(top,0,menu->GetID("##MenuBar")));
      frame(compact);
      const auto& stack = ImGui::GetCurrentContext()->OpenPopupStack;
      assert(stack.Size == 1 && stack[0].Window);
      ImGui::ActivateItemByID(stack[0].Window->GetID(action));
      frame(compact); frame(compact);
      assert(!ImGui::FindWindowByName("###WidgetStore")->Active);
    };
    openStore();
    menuAction("###File","###Export");
    assert(ImGui::FindWindowByName("##IdeWorkspace")->Active);
    const auto* actions = ImGui::FindWindowByName("##StudioIdeActions");
    assert(actions && actions->Active && actions->Size.y == 50);
    assert(rail->Pos.y == actions->Pos.y + actions->Size.y && rail->Size.x == 60);
    assert(ImGui::FindWindowByName("##StudioStatus")->Size.y == 54);
    openStore();
    const auto* marketActions = ImGui::FindWindowByName("##StudioMarketActions");
    assert(!actions->Active && marketActions && marketActions->Active);
    assert(rail->Size.x == 60 && rail->Pos.y == marketActions->Pos.y + marketActions->Size.y);
    StudioPointerTest::click(rail->GetID("##NavigateIde"),[&] { frame(compact); });
    assert(ImGui::FindWindowByName("##IdeWorkspace")->Active);
    openStore();
    menuAction("###View","###PreviewMode");
    assert(!ImGui::FindWindowByName("##IdeWorkspace")->Active);
    assert(ImGui::FindWindowByName("##StudioStatus")->Active);
  }
  ImGui::DestroyContext();
#if defined(_WIN32)
  _wputenv_s(L"IMGUI_STUDIO_STATE_DIR", original.c_str());
#else
  if (wasSet) setenv("IMGUI_STUDIO_STATE_DIR", original.c_str(), 1);
  else unsetenv("IMGUI_STUDIO_STATE_DIR");
#endif
  assert(std::filesystem::weakly_canonical(root).parent_path() ==
         std::filesystem::weakly_canonical(std::filesystem::temp_directory_path()));
  assert(root.filename().string().find("studio_ui_test_") == 0);
  std::filesystem::remove_all(root);
  std::cout << "[OK] Welcome, recovery, languages and the reusable widget workflow.\n";
}

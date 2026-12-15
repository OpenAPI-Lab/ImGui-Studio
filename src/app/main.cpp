#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_glfw.h"
#include "studio_vulkan.hpp"
#include "editor/studio_ui.hpp"
#include "studio_fonts.hpp"
#include "studio_window_chrome.hpp"
#include "services/studio_frame_requests.hpp"

#include <GLFW/glfw3.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#ifdef _WIN32
#include <shellapi.h>
#endif

#ifdef __APPLE__
namespace ImGuiStudio {
void registerMacDocumentEvents();
std::optional<std::filesystem::path> takeMacDocumentEvent();
}
#endif

static void glfwErrorCallback(int error, const char* description) {
  std::fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

namespace {

struct SurfaceState {
  int width{}, height{}, framebufferWidth{}, framebufferHeight{};
  int focused{}, iconified{}, maximized{};
  float scaleX{}, scaleY{};

  explicit SurfaceState(GLFWwindow* window) {
    glfwGetWindowSize(window, &width, &height);
    glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
    glfwGetWindowContentScale(window, &scaleX, &scaleY);
    focused = glfwGetWindowAttrib(window, GLFW_FOCUSED);
    iconified = glfwGetWindowAttrib(window, GLFW_ICONIFIED);
    maximized = glfwGetWindowAttrib(window, GLFW_MAXIMIZED);
  }

  bool operator==(const SurfaceState&) const = default;
};

// The event pump owns both windows. Callbacks run on its thread.
bool refreshRequested = false;
std::atomic_bool redrawPending = false;

void wakeEditor() {
  if (!redrawPending.exchange(true)) glfwPostEmptyEvent();
}

struct ScopedFrameWake {
  ScopedFrameWake() { ImGuiStudio::FrameRequests::wakeCallback.store(wakeEditor); }
  ~ScopedFrameWake() { ImGuiStudio::FrameRequests::wakeCallback.store(nullptr); }
};

bool textCursorActive(const ImGuiContext& context) {
  return context.ActiveId != 0 && context.ActiveId == context.InputTextState.ID;
}

double textCursorDelay(const ImGuiContext& context) {
  // Match the blink phases in the pinned Dear ImGui InputText implementation.
  const float age = context.InputTextState.CursorAnim;
  const float phase = age < 0.f ? age : std::fmod(age, 1.20f);
  return (phase <= 0.80f ? 0.80f : 1.20f) - phase + 0.001;
}

// Settings has an on-demand surface and independent input focus. Its resources
// are released before the primary editor context and before GLFW terminates.
class SettingsSurface {
 public:
  void open() {
    window_=glfwCreateWindow(940,660,"ImGui Studio",nullptr,nullptr);
    if (!window_) throw std::runtime_error("Cannot create the GLFW Settings window.");
    const ContextScope scope;
    context_=ImGui::CreateContext();
    ImGui::SetCurrentContext(context_);
    ImGui::GetIO().IniFilename=nullptr;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::GetIO().FontDefault=ImGuiStudio::loadStudioFonts(*ImGui::GetIO().Fonts);
    ImGuiStudio::setStudioWindowIcon(window_);
    glfwSetWindowSizeLimits(window_,500,380,GLFW_DONT_CARE,GLFW_DONT_CARE);
    glfwSetWindowRefreshCallback(window_,[](GLFWwindow*) { refreshRequested=true; });
    if (!ImGui_ImplGlfw_InitForVulkan(window_,true))
      throw std::runtime_error("Cannot initialize input for the Settings window.");
    renderer_=std::make_unique<ImGuiStudio::VulkanRenderer>(window_);
    images_=std::make_unique<ImGuiStudio::NativeImageCache>(*renderer_);
    chrome_=std::make_unique<ImGuiStudio::NativeWindowChrome>(window_);
  }
  ~SettingsSurface() {
    const ContextScope scope;
    if (context_) {
      ImGui::SetCurrentContext(context_);
      chrome_.reset();
      images_.reset();
      renderer_.reset();
      if (ImGui::GetIO().BackendPlatformUserData) ImGui_ImplGlfw_Shutdown();
      ImGui::DestroyContext(context_);
    }
    if (window_) glfwDestroyWindow(window_);
  }
  GLFWwindow* window() const { return window_; }
  bool inputReady() const { return !context_->InputEventsQueue.empty(); }
  bool active() const {
    if (glfwGetWindowAttrib(window_,GLFW_ICONIFIED)) return false;
    return (glfwGetWindowAttrib(window_,GLFW_FOCUSED) && context_->ActiveId != 0) || inputReady();
  }
  bool render(ImGuiStudio::StudioApp& app) {
    if (glfwGetWindowAttrib(window_,GLFW_ICONIFIED)) return false;
    const ContextScope scope;
    ImGui::SetCurrentContext(context_);
    const auto title=app.nativeSettingsTitle();
    if (caption_!=title) {
      caption_=title;
      glfwSetWindowTitle(window_,caption_.c_str());
    }
    const bool drawable=renderer_->beginFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::GetIO().DeltaTime=std::min(ImGui::GetIO().DeltaTime,1.f/15.f);
    ImGui::NewFrame();
    images_->beginFrame();
    chrome_->state.captionHeight=0;
    app.renderNativeSettings(&chrome_->state,images_.get());
    ImGui::Render();
    const bool presented=drawable && renderer_->present(ImGui::GetDrawData(),app.workspaceColor());
    chrome_->update();
    return presented;
  }

 private:
  struct ContextScope {
    ImGuiContext* previous=ImGui::GetCurrentContext();
    ~ContextScope() { ImGui::SetCurrentContext(previous); }
  };
  GLFWwindow* window_=nullptr;
  ImGuiContext* context_=nullptr;
  std::unique_ptr<ImGuiStudio::VulkanRenderer> renderer_;
  std::unique_ptr<ImGuiStudio::NativeImageCache> images_;
  std::unique_ptr<ImGuiStudio::NativeWindowChrome> chrome_;
  std::string caption_;
};

} // namespace

static void runEditor(GLFWwindow* window, ImGuiStudio::VulkanRenderer& renderer,
                      bool smokeTest, bool settingsSmokeTest, std::optional<std::filesystem::path> document) {
  const ScopedFrameWake frameWake;
  ImGuiStudio::NativeImageCache images(renderer);
  ImGuiStudio::StudioApp app(!smokeTest, std::nullopt, &images, ImGuiStudio::FrameRequests::redraw);
  ImGuiStudio::NativeWindowChrome chrome(window);
  app.setWindowChrome(&chrome.state);
  std::unique_ptr<SettingsSurface> settings;
  std::string atlasProjectFont, atlasMarketFont, atlasMarketVersion;
  int frames = 0;
  std::optional<SurfaceState> smokeInitialSettings;
  bool smokeResized=false;
  const double smokeDeadline=glfwGetTime()+12.0;
  const bool testDocument = smokeTest && document.has_value();
  if (settingsSmokeTest) app.openNativeSettings();
  bool waitForEvent = false;
  std::optional<double> idleDeadline;
  double lastInteraction = glfwGetTime();
  ImVec2 previousDisplay{};
  glfwSetWindowRefreshCallback(window, [](GLFWwindow*) { refreshRequested = true; });
  try {
    while (true) {
      // Keep jobs and persistence polling while iconified, without presentation.
      const bool wasWaiting = waitForEvent;
      const auto settingsBefore=settings ? std::optional(SurfaceState(settings->window())) : std::nullopt;
      refreshRequested=false;
      if (wasWaiting) {
        const SurfaceState previous(window);
        const double remaining = idleDeadline ? *idleDeadline - glfwGetTime() : 0.0;
        if (redrawPending.load() || (idleDeadline && remaining <= 0.0)) glfwPollEvents();
        else if (idleDeadline) glfwWaitEventsTimeout(remaining);
        else glfwWaitEvents();
        const double awakeAt = glfwGetTime();
        const bool windowChanged = refreshRequested || !(previous == SurfaceState(window)) ||
          (settings && *settingsBefore!=SurfaceState(settings->window()));
        const bool inputReady = !ImGui::GetCurrentContext()->InputEventsQueue.empty() ||
          (settings && settings->inputReady());
        const bool workDue = idleDeadline && awakeAt >= *idleDeadline;
        // Treat empty compositor wakes and requested work separately from interaction.
        if (!windowChanged && !inputReady && !redrawPending.load() && !workDue &&
            !glfwWindowShouldClose(window) && !(settings && glfwWindowShouldClose(settings->window())))
          continue;
        if (windowChanged || inputReady) lastInteraction = awakeAt;
      }
      else if (!smokeTest && !settings && glfwGetWindowAttrib(window,GLFW_ICONIFIED)) glfwWaitEventsTimeout(.1);
      else glfwPollEvents();
#ifdef __APPLE__
      if (!document && !smokeTest) document = ImGuiStudio::takeMacDocumentEvent();
#endif
      if (document && app.requestOpenDocument(*document)) {
        if (testDocument) {
          if (app.projectPath() != *document) throw std::runtime_error("Could not open the launch document.");
          std::puts("[OK] Opened the launch document.");
        }
        document.reset();
      }
      if (settings && settings->inputReady()) lastInteraction=glfwGetTime();
      if (glfwWindowShouldClose(window)) {
        if (app.requestClose()) break;
        glfwSetWindowShouldClose(window, GLFW_FALSE);
        if (glfwGetWindowAttrib(window,GLFW_ICONIFIED)) glfwRestoreWindow(window);
      }
      // Consume the request before rendering. A worker publishing during the frame
      // can still wake the next iteration. Studio and its workers end before GLFW.
      const bool workRequested=redrawPending.exchange(false);
      ImGuiStudio::FrameRequests::animationVisible = false;

      const bool visible = !glfwGetWindowAttrib(window, GLFW_ICONIFIED);
      const auto* font = app.activeProjectFont();
      const std::string_view id = font ? std::string_view(font->id) : std::string_view{};
      const auto* sample = app.marketplaceSample();
      const std::string_view sampleId = sample ? std::string_view(sample->id) : std::string_view{};
      const std::string_view sampleVersion = sample ? std::string_view(sample->catalogVersion) : std::string_view{};
      if (visible && (atlasProjectFont != id || atlasMarketFont != sampleId || atlasMarketVersion != sampleVersion)) {
        renderer.resetFonts();
        auto& io = ImGui::GetIO();
        io.Fonts->ClearFonts();
        io.FontDefault = ImGuiStudio::loadStudioFonts(*io.Fonts,font ? std::string_view(font->bytes) : std::string_view{},
          sample ? std::string_view(sample->bytes) : std::string_view{});
        atlasMarketFont = sampleId;
        atlasMarketVersion = sampleVersion;
        atlasProjectFont = id;
        const bool loaded = std::any_of(io.Fonts->Fonts.begin(),io.Fonts->Fonts.end(),[](const ImFont* role) {
          return std::strcmp(role->GetDebugName(),ImGuiStudio::StudioDesign::importedProjectFont) == 0;
        });
        app.setPreparedProjectFont(loaded ? atlasProjectFont : std::string{});
      }

      const bool drawable = renderer.beginFrame();
      ImGui_ImplGlfw_NewFrame();
      // A stationary tooltip or key should not advance by the whole idle period
      // on the first frame after a wake. Service timers use their own clocks.
      if (wasWaiting) {
        auto& context = *ImGui::GetCurrentContext();
        const float elapsed = context.IO.DeltaTime;
        context.IO.DeltaTime = std::min(elapsed, 1.f / 60.f);
        // ImGui uses DeltaTime for both interaction and settings persistence.
        // Account for the real sleep only on the persistence timer and caret.
        if (context.SettingsDirtyTimer > 0.f)
          context.SettingsDirtyTimer = std::max(context.IO.DeltaTime,
            context.SettingsDirtyTimer - (elapsed - context.IO.DeltaTime));
        if (visible && textCursorActive(context))
          context.InputTextState.CursorAnim += elapsed - context.IO.DeltaTime;
      }
      ImGui::NewFrame();
      images.beginFrame();

      chrome.state.captionHeight = 0;
      app.renderFrame();
      if (app.shouldClose()) break;

      ImGui::Render();
      const bool presented = drawable && renderer.present(ImGui::GetDrawData(), app.workspaceColor());
      chrome.update();
      if (settings && glfwWindowShouldClose(settings->window())) app.cancelNativeSettings();
      if (!app.nativeSettingsOpen()) settings.reset();
      bool settingsPresented=false;
      if (app.nativeSettingsOpen()) {
        try {
          if (!settings) {
            settings=std::make_unique<SettingsSurface>();
            settings->open();
          }
          if (app.takeSettingsRaiseRequest() && !settingsSmokeTest && glfwGetPlatform()!=GLFW_PLATFORM_WAYLAND)
            glfwFocusWindow(settings->window());
          if (smokeTest || !settingsBefore || workRequested || refreshRequested || settings->active() ||
              *settingsBefore!=SurfaceState(settings->window()) || glfwGetTime()-lastInteraction < .45)
            settingsPresented=settings->render(app);
          if (!app.nativeSettingsOpen()) settings.reset();
          if (app.takeSettingsMainFocusRequest() && glfwGetPlatform()!=GLFW_PLATFORM_WAYLAND)
            glfwFocusWindow(window);
        } catch (const std::exception& error) {
          if (smokeTest) throw;
          std::fprintf(stderr,"ImGui Studio Settings: %s\n",error.what());
          settings.reset();
          app.failNativeSettings();
        }
      }
#ifdef STUDIO_ISEP_LOCAL
      app.afterIsepPresent(presented, renderer.submittedSerial(), renderer.completedSerial());
#endif
      waitForEvent = false;
      if (!smokeTest && (presented || !visible)) {
        const auto& context = *ImGui::GetCurrentContext();
        const auto& io = ImGui::GetIO();
        const auto& style = ImGui::GetStyle();
        const double now = glfwGetTime();
        if (!context.InputEventsTrail.empty() ||
            previousDisplay.x != io.DisplaySize.x || previousDisplay.y != io.DisplaySize.y)
          lastInteraction = now;
        previousDisplay = io.DisplaySize;
        const bool keyHeld = std::any_of(std::begin(io.KeysData),std::end(io.KeysData),
          [](const auto& key) { return key.Down; });
        // Use the configured ImGui hover deadlines to let tooltips settle.
        const double hoverSettle = style.HoverStationaryDelay + std::max(style.HoverDelayNormal,style.HoverDelayShort);
        const bool textCursor = textCursorActive(context);
        waitForEvent = !keyHeld && !ImGui::IsAnyMouseDown() &&
          (!ImGui::IsAnyItemActive() || textCursor) &&
          context.InputEventsQueue.empty() &&
          (!settings || !settings->active()) &&
          (!visible || !ImGuiStudio::FrameRequests::animationVisible) &&
          now - lastInteraction >= hoverSettle;
        if (waitForEvent) {
          auto delay = app.nextIdleWorkDelay();
          if (context.SettingsDirtyTimer > 0.f) {
            const double settingsSave = context.SettingsDirtyTimer;
            delay = std::min(delay.value_or(settingsSave), settingsSave);
          }
          if (visible && textCursor && io.ConfigInputTextCursorBlink) {
            const double blink = textCursorDelay(context);
            delay = std::min(delay.value_or(blink), blink);
          }
          idleDeadline = delay ? std::optional(now + *delay) : std::nullopt;
        }
      }
      if (smokeTest) {
        if (glfwGetTime()>smokeDeadline) throw std::runtime_error("Timed out presenting the editor and resized Settings window.");
        if (settingsPresented) {
          const SurfaceState actual(settings->window());
          if (!smokeInitialSettings) {
            smokeInitialSettings=actual;
            glfwSetWindowSize(settings->window(),720,500);
          } else if (actual.framebufferWidth!=smokeInitialSettings->framebufferWidth &&
                     actual.framebufferHeight!=smokeInitialSettings->framebufferHeight) {
            smokeResized=true;
            app.cancelNativeSettings();
            settings.reset();
          }
        } else if (!settings && presented && ++frames>=3) break;
      }
    }
    if (settingsSmokeTest && (!smokeResized || frames<3))
      throw std::runtime_error("Settings test ended before resize and editor presentation completed.");
    if (testDocument && document) throw std::runtime_error("The launch document was not opened.");
  } catch (...) {
    try {
      app.checkpointRecovery();
    } catch (const std::exception& recoveryError) {
      std::fprintf(stderr, "ImGui Studio recovery checkpoint: %s\n", recoveryError.what());
    }
    throw;
  }
}

static std::optional<std::filesystem::path> launchDocument(int argc, char** argv, bool documentTest) {
  int index = 0;
  if (documentTest) index = 3;
  else if (argc == 3 && std::strcmp(argv[1], "--open") == 0) index = 2;
  else if (argc == 2 && argv[1][0] != '-') index = 1;
  if (index == 0) return std::nullopt;
#ifdef _WIN32
  int count = 0;
  const std::unique_ptr<wchar_t*, decltype(&LocalFree)> arguments(
    CommandLineToArgvW(GetCommandLineW(), &count), &LocalFree);
  if (!arguments || count <= index) return std::nullopt;
  return std::filesystem::path(arguments.get()[index]);
#else
  return std::filesystem::path(argv[index]);
#endif
}

static int runStudio(int argc, char** argv) {
  const bool settingsSmokeTest = argc == 2 && std::strcmp(argv[1], "--settings-smoke-test") == 0;
  const bool documentTest = argc == 4 && std::strcmp(argv[1], "--smoke-test") == 0 &&
    std::strcmp(argv[2], "--open") == 0;
  const bool smokeTest = settingsSmokeTest || documentTest || (argc == 2 && std::strcmp(argv[1], "--smoke-test") == 0);
  auto document = launchDocument(argc, argv, documentTest);
  if (documentTest && !document) return 1;
  if (argc == 2 && std::strcmp(argv[1], "--font-smoke-test") == 0) {
    ImFontAtlas atlas;
    atlas.RendererHasTextures = true;
    auto* font = ImGuiStudio::loadStudioFonts(atlas);
    using namespace ImGuiStudio::StudioDesign;
    ImFont* code = nullptr;
    ImFont* project = nullptr;
    for (auto* role : atlas.Fonts) {
      if (std::strcmp(role->GetDebugName(),codeFont) == 0) code = role;
      if (std::strcmp(role->GetDebugName(),projectContentFont) == 0) project = role;
    }
    const bool fontRoles = std::strcmp(font->GetDebugName(),bodyFont) == 0 &&
      project && project != font && code && code != font && code != project &&
      code->GetFontBaked(code->LegacySize)->GetCharAdvance('i') == code->GetFontBaked(code->LegacySize)->GetCharAdvance('W');
    std::printf("Inter UI, separate project font, monospace code: %s\n",fontRoles ? "OK" : "FAIL");
    ImGuiStudio::StudioLocale locale;
    size_t missing = 0;
    const auto atlasFont = [&](const char* name, float pixels) -> ImFont* {
      for (auto* candidate : atlas.Fonts)
        if (candidate->LegacySize == pixels && std::strcmp(candidate->GetDebugName(),name) == 0)
          return candidate;
      return nullptr;
    };
    auto* compactTitle = atlasFont(welcomeCompactDisplayFont,welcomeTitleCompactPixels);
    auto* actionTitle = atlasFont(welcomeSemiboldFont,27.f);
    auto* pitch = atlasFont(welcomeRegularFont,27.f);
    for (size_t choice = 0; choice < locale.size(); ++choice) {
      locale.select(choice);
      size_t absent = 0;
      const auto check = [&](const char* value) {
        while (*value) {
          unsigned int codepoint;
          value += ImTextCharFromUtf8(&codepoint, value, nullptr);
          const auto cp = static_cast<ImWchar>(codepoint);
          if (codepoint > IM_UNICODE_CODEPOINT_MAX || !font->GetFontBaked(font->LegacySize)->FindGlyphNoFallback(cp)) ++absent;
          for (auto* role : atlas.Fonts)
            if (std::strncmp(role->GetDebugName(),"Studio project",14) == 0 && !role->GetFontBaked(role->LegacySize)->FindGlyphNoFallback(cp))
              ++absent;
        }
      };
      check(locale.name(choice).c_str());
      for (size_t key = 0; key < static_cast<size_t>(ImGuiStudio::StudioText::Count); ++key)
        check(locale.text(static_cast<ImGuiStudio::StudioText>(key)));
      const auto checkWelcome = [&](ImFont* role, ImGuiStudio::StudioText key) {
        const char* value = locale.text(key);
        while (*value) {
          unsigned codepoint;
          value += ImTextCharFromUtf8(&codepoint,value,nullptr);
          if (!role || codepoint > IM_UNICODE_CODEPOINT_MAX ||
              !role->GetFontBaked(role->LegacySize)->FindGlyphNoFallback(static_cast<ImWchar>(codepoint))) ++absent;
        }
      };
      checkWelcome(compactTitle,ImGuiStudio::StudioText::StudioWelcomeHeadline);
      checkWelcome(actionTitle,ImGuiStudio::StudioText::WelcomeNew);
      checkWelcome(pitch,ImGuiStudio::StudioText::StudioWelcomePitch);
      std::printf("%s: %zu missing glyphs\n", locale.id(choice).c_str(), absent);
      missing += absent;
    }
    auto* iconFont = ImGuiStudio::studioIconFont(atlas);
    size_t missingIcons = 0;
    for (const ImWchar codepoint : ImGuiStudio::studioIconCodepoints) {
      const auto* icon = iconFont ? iconFont->GetFontBaked(iconFont->LegacySize)->FindGlyphNoFallback(codepoint) : nullptr;
      if (!icon || !icon->Visible) ++missingIcons;
    }
    std::printf("Tabler icons: %zu missing glyphs\n",missingIcons);
    return fontRoles && missing == 0 && missingIcons == 0 ? 0 : 1;
  }
  glfwSetErrorCallback(glfwErrorCallback);
#ifdef __APPLE__
  if (!smokeTest) ImGuiStudio::registerMacDocumentEvents();
#endif
#ifdef STUDIO_WAYLAND_CHROME
  ImGuiStudio::WaylandWindowChrome::configureGlfw();
#endif
  if (!glfwInit()) {
    return 1;
  }

  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
  // Wayland needs a mapped surface before the compositor will release presented buffers.
  if (smokeTest && glfwGetPlatform() != GLFW_PLATFORM_WAYLAND)
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

  GLFWwindow* window = glfwCreateWindow(1440, 860, "ImGui Studio", nullptr, nullptr);
  if (!window) {
    glfwTerminate();
    return 1;
  }

  ImGuiStudio::setStudioWindowIcon(window);
#ifdef _WIN32
  // Leave room for common one-third and stacked Windows Snap zones.
  glfwSetWindowSizeLimits(window, 500, 360, GLFW_DONT_CARE, GLFW_DONT_CARE);
#else
  glfwSetWindowSizeLimits(window, 720, 480, GLFW_DONT_CARE, GLFW_DONT_CARE);
#endif

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.FontDefault = ImGuiStudio::loadStudioFonts(*io.Fonts);
  if (smokeTest) io.IniFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

  int status = 0;
  try {
    if (!ImGui_ImplGlfw_InitForVulkan(window, true))
      throw std::runtime_error("Cannot initialize GLFW input for Vulkan.");
    ImGuiStudio::VulkanRenderer renderer(window);
    runEditor(window, renderer, smokeTest, settingsSmokeTest, std::move(document));
  } catch (const std::exception& error) {
    std::fprintf(stderr, "ImGui Studio could not continue with Vulkan: %s\n", error.what());
#ifdef _WIN32
    if (!smokeTest) MessageBoxA(nullptr, error.what(), "ImGui Studio - Vulkan", MB_OK | MB_ICONERROR);
#endif
    status = 1;
  }
  if (io.BackendPlatformUserData) ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();

  glfwDestroyWindow(window);
  glfwTerminate();
  if (settingsSmokeTest && status == 0)
    std::puts("[OK] Native GLFW/Vulkan Settings presented before and after resizing; editor presented three frames after closing Settings.");
  else if (smokeTest && status == 0)
    std::puts("[OK] Native GLFW/Vulkan startup and three presented editor frames.");
  return status;
}

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
  return runStudio(__argc, __argv);
}
#else
int main(int argc, char** argv) {
  return runStudio(argc, argv);
}
#endif

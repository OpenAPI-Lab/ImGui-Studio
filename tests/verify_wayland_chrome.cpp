#include "app/studio_wayland_chrome.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

using namespace ImGuiStudio;

int main(int argc, char** argv) {
  StudioWindowChrome state;
  state.captionStart = 300;
  state.captionEnd = 580;
  state.captionHeight = 38;
  struct Case { double x, y; int expected; };
  for (const auto& sample : {
      Case{1,1,GLFW_STUDIO_TOP_LEFT}, Case{640,1,GLFW_STUDIO_TOP},
      Case{1279,1,GLFW_STUDIO_TOP_RIGHT}, Case{1279,400,GLFW_STUDIO_RIGHT},
      Case{1279,799,GLFW_STUDIO_BOTTOM_RIGHT}, Case{640,799,GLFW_STUDIO_BOTTOM},
      Case{1,799,GLFW_STUDIO_BOTTOM_LEFT}, Case{1,400,GLFW_STUDIO_LEFT},
      Case{310,20,GLFW_STUDIO_CAPTION}, Case{610,20,GLFW_STUDIO_CLIENT},
      Case{50,20,GLFW_STUDIO_CLIENT}, Case{-1,40,GLFW_STUDIO_CLIENT},
      Case{320,50,GLFW_STUDIO_CLIENT}}) {
    if (waylandHitRegion(state,1280,800,sample.x,sample.y) != sample.expected) return 1;
  }
  state.maximized = true;
  if (waylandHitRegion(state,1280,800,1,1) != GLFW_STUDIO_CLIENT ||
      waylandHitRegion(state,1280,800,310,20) != GLFW_STUDIO_CAPTION) return 2;
  state.maximized = false;

  if (argc == 1) return 0;
  const bool x11 = std::strcmp(argv[1], "--x11") == 0;
  glfwInitHint(GLFW_PLATFORM, x11 ? GLFW_PLATFORM_X11 : GLFW_PLATFORM_WAYLAND);
  WaylandWindowChrome::configureGlfw();
  if (!glfwInit()) return 3;
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  auto* window = glfwCreateWindow(640,480,"Studio chrome verification",nullptr,nullptr);
  if (!window) {
    glfwTerminate();
    return 4;
  }
  int result = 0;
  {
    WaylandWindowChrome chrome;
    chrome.attach(window,state);
    if (glfwStudioWaylandChromeActive(window)) result = 5;
    chrome.update();
    for (int attempt = 0; attempt < 50; ++attempt) {
      glfwPollEvents();
      chrome.update();
      if (state.available || x11) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (x11) {
      if (state.available || !glfwGetWindowAttrib(window,GLFW_DECORATED)) result = 6;
    } else if (glfwGetWindowAttrib(window,GLFW_DECORATED)) result = 7;
    else if (state.available) {
      int left, top, right, bottom;
      glfwGetWindowFrameSize(window, &left, &top, &right, &bottom);
      if (left || top || right || bottom) result = 10;
      std::puts("Wayland client decoration active.");
    }
    else std::puts("Compositor decoration retained. Client chrome unavailable.");

    state.captionHeight = 0;
    chrome.update();
    if (state.available || glfwStudioWaylandChromeActive(window) ||
        !glfwGetWindowAttrib(window,GLFW_DECORATED)) result = 8;
  }
  // Verify callback lifetime even when the adapter is destroyed while active.
  state.captionHeight = 38;
  {
    WaylandWindowChrome chrome;
    chrome.attach(window,state);
    chrome.update();
  }
  if (glfwStudioWaylandChromeActive(window) ||
      !glfwGetWindowAttrib(window,GLFW_DECORATED)) result = 9;
  glfwDestroyWindow(window);
  glfwTerminate();
  return result;
}

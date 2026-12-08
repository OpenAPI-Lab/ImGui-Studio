#pragma once

#include "../editor/studio_design.hpp"
#include <GLFW/studio_wayland_chrome.h>

namespace ImGuiStudio {

inline int waylandHitRegion(const StudioWindowChrome& state, int width, int height, double x, double y) {
  if (state.captionHeight <= 0 || x < 0 || y < 0 || x >= width || y >= height)
    return GLFW_STUDIO_CLIENT;

  constexpr double grip = 6;
  if (!state.maximized) {
    const bool left = x < grip;
    const bool right = x >= width - grip;
    if (y < grip)
      return left ? GLFW_STUDIO_TOP_LEFT : right ? GLFW_STUDIO_TOP_RIGHT : GLFW_STUDIO_TOP;
    if (y >= height - grip)
      return left ? GLFW_STUDIO_BOTTOM_LEFT : right ? GLFW_STUDIO_BOTTOM_RIGHT : GLFW_STUDIO_BOTTOM;
    if (left || right) return left ? GLFW_STUDIO_LEFT : GLFW_STUDIO_RIGHT;
  }

  if (y < state.captionHeight && x >= state.captionStart && x < state.captionEnd)
    return GLFW_STUDIO_CAPTION;
  return GLFW_STUDIO_CLIENT;
}

class WaylandWindowChrome {
 public:
  static void configureGlfw() {
    // GLFW's xdg-shell backend exposes the negotiated decoration mode. It
    // supplies fallback client decorations when xdg-decoration is absent.
    glfwInitHint(GLFW_WAYLAND_LIBDECOR, GLFW_WAYLAND_DISABLE_LIBDECOR);
  }

  void attach(GLFWwindow* window, StudioWindowChrome& state) {
    if (glfwGetPlatform() != GLFW_PLATFORM_WAYLAND) return;
    window_ = window;
    state_ = &state;
    glfwSetStudioWaylandHitTest(window_, hitTest, this);
  }

  ~WaylandWindowChrome() {
    if (window_) {
      glfwSetStudioWaylandHitTest(window_, nullptr, nullptr);
      if (requested_) glfwSetWindowAttrib(window_, GLFW_DECORATED, GLFW_TRUE);
    }
  }

  void update() {
    if (!window_) return;
    const bool requested = state_->captionHeight > 0;
    if (requested != requested_) {
      glfwSetWindowAttrib(window_, GLFW_DECORATED, requested ? GLFW_FALSE : GLFW_TRUE);
      requested_ = requested;
    }
    state_->available = requested && glfwStudioWaylandChromeActive(window_);
    glfwGetWindowSize(window_, &width_, &height_);
  }

 private:
  GLFWwindow* window_ = nullptr;
  StudioWindowChrome* state_ = nullptr;
  bool requested_ = false;
  int width_ = 0;
  int height_ = 0;

  static int hitTest(void* data, double x, double y) {
    auto& host = *static_cast<WaylandWindowChrome*>(data);
    const int width = host.width_, height = host.height_;
    const auto& state = *host.state_;
    return waylandHitRegion(state, width, height, x, y);
  }
};

} // namespace ImGuiStudio

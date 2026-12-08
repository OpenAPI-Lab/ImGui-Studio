#pragma once

#include "../editor/studio_design.hpp"
#include "../services/studio_frame_requests.hpp"
#include <GLFW/glfw3.h>
#include <algorithm>

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <windowsx.h>
#include <commctrl.h>
#endif

#ifdef STUDIO_X11_CHROME
#include "studio_x11_chrome.hpp"
#endif

#ifdef STUDIO_WAYLAND_CHROME
#include "studio_wayland_chrome.hpp"
#endif

namespace ImGuiStudio {

#ifdef __APPLE__
void* createCocoaChrome(GLFWwindow* window, StudioWindowChrome& state);
void updateCocoaChrome(void* adapter);
void destroyCocoaChrome(void* adapter);
#endif

class NativeWindowChrome {
 public:
  explicit NativeWindowChrome(GLFWwindow* window) : window_(window) {
#ifdef _WIN32
    handle_ = glfwGetWin32Window(window);
    state.available = SetWindowSubclass(handle_, windowProc, subclassId,
                                        reinterpret_cast<DWORD_PTR>(this)) != FALSE;
#elif defined(__APPLE__)
    cocoa_ = createCocoaChrome(window,state);
#elif defined(STUDIO_X11_CHROME)
    x11_.attach(window,state);
#endif
#ifdef STUDIO_WAYLAND_CHROME
    wayland_.attach(window,state);
#endif
  }

  ~NativeWindowChrome() {
#ifdef _WIN32
    if (state.available) {
      setIntegrated(false);
      RemoveWindowSubclass(handle_, windowProc, subclassId);
    }
#elif defined(__APPLE__)
    destroyCocoaChrome(cocoa_);
#endif
  }

  NativeWindowChrome(const NativeWindowChrome&) = delete;
  NativeWindowChrome& operator=(const NativeWindowChrome&) = delete;

  void update() {
#ifdef _WIN32
    setIntegrated(state.available && state.captionHeight > 0);
    POINT position{};
    setMaximizeFeedback(integrated_ && GetCursorPos(&position) && WindowFromPoint(position) == handle_ &&
      ScreenToClient(handle_, &position) && isMaximizePoint(position));
#elif defined(__APPLE__)
    updateCocoaChrome(cocoa_);
#elif defined(STUDIO_X11_CHROME)
    x11_.update();
#endif
#ifdef STUDIO_WAYLAND_CHROME
    wayland_.update();
#endif
    if (state.command == StudioWindowCommand::Minimize) glfwIconifyWindow(window_);
    if (state.command == StudioWindowCommand::ToggleMaximize) {
      if (glfwGetWindowAttrib(window_, GLFW_MAXIMIZED)) glfwRestoreWindow(window_);
      else glfwMaximizeWindow(window_);
    }
    if (state.command == StudioWindowCommand::Close) glfwSetWindowShouldClose(window_, GLFW_TRUE);
    state.command = StudioWindowCommand::None;
    state.maximized = glfwGetWindowAttrib(window_, GLFW_MAXIMIZED) != 0;
  }

  StudioWindowChrome state;

 private:
  GLFWwindow* window_;
#ifdef STUDIO_WAYLAND_CHROME
  WaylandWindowChrome wayland_;
#endif
#ifdef __APPLE__
  void* cocoa_ = nullptr;
#elif defined(STUDIO_X11_CHROME)
  X11WindowChrome x11_;
#endif

#ifdef _WIN32
  static constexpr UINT_PTR subclassId = 1;
  HWND handle_ = nullptr;
  bool integrated_ = false;
  bool maximizeCaptured_ = false;

  bool isMaximizePoint(POINT point) const {
    return point.x >= state.maximizeMin.x && point.x < state.maximizeMax.x &&
           point.y >= state.maximizeMin.y && point.y < state.maximizeMax.y &&
           (GetWindowLongPtrW(handle_, GWL_STYLE) & WS_MAXIMIZEBOX) != 0;
  }

  void setMaximizeFeedback(bool hovered) {
    const bool pressed = maximizeCaptured_ && hovered;
    if (state.maximizeHovered == hovered && state.maximizePressed == pressed) return;
    if (hovered && !state.maximizeHovered) {
      TRACKMOUSEEVENT tracking{sizeof(TRACKMOUSEEVENT), TME_NONCLIENT | TME_LEAVE, handle_, 0};
      TrackMouseEvent(&tracking);
    }
    state.maximizeHovered = hovered;
    state.maximizePressed = pressed;
    FrameRequests::redraw();
  }

  void setIntegrated(bool integrated) {
    if (integrated_ == integrated) return;
    integrated_ = integrated;
    if (!integrated && maximizeCaptured_) {
      maximizeCaptured_ = false;
      if (GetCapture() == handle_) ReleaseCapture();
    }
    SetWindowPos(handle_, nullptr, 0, 0, 0, 0,
      SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
  }

  static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
                                     UINT_PTR, DWORD_PTR instance) {
    auto& host = *reinterpret_cast<NativeWindowChrome*>(instance);
    if (!host.integrated_) return DefSubclassProc(hwnd, message, wParam, lParam);

    if (message == WM_NCCALCSIZE && wParam) {
      // Preserve the system work area and avoid drawing underneath the maximized resize frame.
      if (IsZoomed(hwnd)) {
        auto& bounds = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam)->rgrc[0];
        MONITORINFO monitor{sizeof(MONITORINFO)};
        if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor)) {
          bounds.left = (std::max)(bounds.left, monitor.rcWork.left);
          bounds.top = (std::max)(bounds.top, monitor.rcWork.top);
          bounds.right = (std::min)(bounds.right, monitor.rcWork.right);
          bounds.bottom = (std::min)(bounds.bottom, monitor.rcWork.bottom);
        }
      }
      return 0;
    }

    if (message == WM_NCHITTEST) {
      POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
      ScreenToClient(hwnd, &point);
      RECT bounds{};
      GetClientRect(hwnd, &bounds);
      if (!IsZoomed(hwnd)) {
        const UINT dpi = GetDpiForWindow(hwnd);
        const int pad = GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
        const int x = GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + pad;
        const int y = GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + pad;
        const bool left = point.x < x, right = point.x >= bounds.right - x;
        if (point.y < y) return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
        if (point.y >= bounds.bottom - y) return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
        if (left || right) return left ? HTLEFT : HTRIGHT;
      }
      if (host.isMaximizePoint(point)) return HTMAXBUTTON;
      if (point.y >= 0 && point.y < host.state.captionHeight &&
          point.x >= host.state.captionStart && point.x < host.state.captionEnd)
        return HTCAPTION;
      return HTCLIENT;
    }

    // Windows handles non-client hover and owns the Snap flyout. The editor
    // paints the button and queues one system command on release over it.
    // GLFW does not enqueue these non-client moves as ImGui input.
    if (message == WM_NCMOUSEMOVE) {
      host.setMaximizeFeedback(wParam == HTMAXBUTTON);
    } else if (message == WM_NCMOUSELEAVE) {
      host.setMaximizeFeedback(false);
    }
    if ((message == WM_NCLBUTTONDOWN || message == WM_NCLBUTTONDBLCLK) && wParam == HTMAXBUTTON) {
      SetCapture(hwnd);
      host.maximizeCaptured_ = GetCapture() == hwnd;
      host.setMaximizeFeedback(true);
      return 0;
    }
    if (host.maximizeCaptured_ && (message == WM_LBUTTONUP || message == WM_NCLBUTTONUP)) {
      POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
      if (message == WM_NCLBUTTONUP) ScreenToClient(hwnd, &point);
      host.maximizeCaptured_ = false;
      ReleaseCapture();
      host.setMaximizeFeedback(host.isMaximizePoint(point));
      if (host.isMaximizePoint(point))
        PostMessageW(hwnd, WM_SYSCOMMAND, IsZoomed(hwnd) ? SC_RESTORE : SC_MAXIMIZE, 0);
      return 0;
    }
    if (message == WM_CANCELMODE || message == WM_CAPTURECHANGED) {
      host.maximizeCaptured_ = false;
      host.setMaximizeFeedback(host.state.maximizeHovered);
      if (message == WM_CANCELMODE && GetCapture() == hwnd) ReleaseCapture();
    }
    return DefSubclassProc(hwnd, message, wParam, lParam);
  }
#endif
};

} // namespace ImGuiStudio

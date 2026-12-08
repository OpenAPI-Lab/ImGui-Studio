#pragma once

#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>
#include <X11/Xatom.h>
// Xlib defines None, which is also a scoped editor enumerator.
#undef None

namespace ImGuiStudio {
class X11WindowChrome {
 public:
  void attach(GLFWwindow* window, StudioWindowChrome& state) {
    if (glfwGetPlatform() != GLFW_PLATFORM_X11 || glfwGetWindowUserPointer(window)) return;
    display_ = glfwGetX11Display();
    root_ = DefaultRootWindow(display_);
    moveresize_ = XInternAtom(display_,"_NET_WM_MOVERESIZE",True);
    const Atom supported = XInternAtom(display_,"_NET_SUPPORTED",True);
    if (!moveresize_ || !supported) return;
    Atom type;
    int format;
    unsigned long count, remaining;
    unsigned char* data = nullptr;
    const int result = XGetWindowProperty(display_,root_,supported,0,4096,False,XA_ATOM,
                                          &type,&format,&count,&remaining,&data);
    bool capable = false;
    if (result == Success && type == XA_ATOM && format == 32 && data) {
      auto* atoms = reinterpret_cast<Atom*>(data);
      capable = std::find(atoms,atoms+count,moveresize_) != atoms+count;
    }
    if (data) XFree(data);
    if (!capable) return;
    window_ = window;
    state_ = &state;
    state.available = true;
    glfwSetWindowUserPointer(window_,this);
    previous_ = glfwSetMouseButtonCallback(window_,button);
  }

  void update() {
    if (!window_) return;
    const bool requested = state_->captionHeight > 0;
    if (requested == integrated_) return;
    integrated_ = requested;
    glfwSetWindowAttrib(window_,GLFW_DECORATED,!requested);
  }

  ~X11WindowChrome() {
    if (!window_) return;
    glfwSetMouseButtonCallback(window_,previous_);
    glfwSetWindowUserPointer(window_,nullptr);
    if (integrated_) glfwSetWindowAttrib(window_,GLFW_DECORATED,GLFW_TRUE);
  }

 private:
  GLFWwindow* window_ = nullptr;
  StudioWindowChrome* state_ = nullptr;
  GLFWmousebuttonfun previous_ = nullptr;
  Display* display_ = nullptr;
  Window root_{};
  Atom moveresize_{};
  bool integrated_ = false;
  double lastClick_ = -1, lastX_ = 0, lastY_ = 0;

  static void button(GLFWwindow* window, int key, int action, int mods) {
    auto& host = *static_cast<X11WindowChrome*>(glfwGetWindowUserPointer(window));
    if (host.integrated_ && key == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS && host.beginGesture()) return;
    if (host.previous_) host.previous_(window,key,action,mods);
  }

  bool beginGesture() {
    int w,h;
    double x,y;
    glfwGetWindowSize(window_,&w,&h);
    glfwGetCursorPos(window_,&x,&y);
    int direction = -1;
    if (!glfwGetWindowAttrib(window_,GLFW_MAXIMIZED)) {
      const bool left = x<6, right = x>=w-6;
      if (y<6) direction = left ? 0 : right ? 2 : 1;
      else if (y>=h-6) direction = left ? 6 : right ? 4 : 5;
      else if (left || right) direction = left ? 7 : 3;
    }
    if (direction < 0) {
      if (y < 0 || y >= state_->captionHeight || x < state_->captionStart || x >= state_->captionEnd) return false;
      direction = 8;
      const double now = glfwGetTime();
      if (now-lastClick_ < .4 && std::abs(x-lastX_) < 4 && std::abs(y-lastY_) < 4) {
        state_->command = StudioWindowCommand::ToggleMaximize;
        lastClick_ = -1;
        return true;
      }
      lastClick_ = now;
      lastX_ = x;
      lastY_ = y;
    }
    const Window native = glfwGetX11Window(window_);
    int rx,ry;
    Window child;
    if (!XTranslateCoordinates(display_,native,root_,static_cast<int>(x),static_cast<int>(y),&rx,&ry,&child)) return false;
    XEvent event{};
    event.xclient.type = ClientMessage;
    event.xclient.window = native;
    event.xclient.message_type = moveresize_;
    event.xclient.format = 32;
    event.xclient.data.l[0] = rx;
    event.xclient.data.l[1] = ry;
    event.xclient.data.l[2] = direction;
    event.xclient.data.l[3] = Button1;
    event.xclient.data.l[4] = 1;
    XUngrabPointer(display_,CurrentTime);
    XSendEvent(display_,root_,False,SubstructureRedirectMask|SubstructureNotifyMask,&event);
    XFlush(display_);
    return true;
  }
};
} // namespace ImGuiStudio

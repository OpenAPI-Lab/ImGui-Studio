#import <AppKit/AppKit.h>
#define GLFW_EXPOSE_NATIVE_COCOA
#include "studio_window_chrome.hpp"
#include <GLFW/glfw3native.h>

namespace ImGuiStudio {
namespace {
struct CocoaChrome {
  NSWindow* window;
  StudioWindowChrome& state;
  id monitor = nil;
  bool integrated = false;
  bool wasTransparent = false;
  bool hadFullContent = false;
  NSWindowTitleVisibility visibility = NSWindowTitleVisible;

  void integrate(bool enabled) {
    if (enabled == integrated) return;
    integrated = enabled;
    if (enabled) {
      hadFullContent = (window.styleMask & NSWindowStyleMaskFullSizeContentView) != 0;
      visibility = window.titleVisibility;
      wasTransparent = window.titlebarAppearsTransparent;
      window.styleMask |= NSWindowStyleMaskFullSizeContentView;
      window.titleVisibility = NSWindowTitleHidden;
      window.titlebarAppearsTransparent = YES;
    } else {
      if (!hadFullContent) window.styleMask &= ~NSWindowStyleMaskFullSizeContentView;
      window.titleVisibility = visibility;
      window.titlebarAppearsTransparent = wasTransparent;
      state.leadingInset = 0;
    }
  }
};
}

void* createCocoaChrome(GLFWwindow* window, StudioWindowChrome& state) {
  auto* host = new CocoaChrome{glfwGetCocoaWindow(window),state};
  state.available = host->window != nil;
  state.systemButtons = state.available;
  host->monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskLeftMouseDown
    handler:^NSEvent*(NSEvent* event) {
      if (!host->integrated || event.window != host->window) return event;
      NSView* view = host->window.contentView;
      const NSPoint point = [view convertPoint:event.locationInWindow fromView:nil];
      const CGFloat y = view.isFlipped ? point.y : NSMaxY(view.bounds)-point.y;
      if (y < 0 || y >= host->state.captionHeight || point.x < host->state.captionStart ||
          point.x >= host->state.captionEnd) return event;
      if (event.clickCount == 2) {
        NSString* action = [[NSUserDefaults standardUserDefaults] stringForKey:@"AppleActionOnDoubleClick"];
        if ([action isEqualToString:@"Minimize"]) [host->window performMiniaturize:nil];
        else if (![action isEqualToString:@"None"]) [host->window performZoom:nil];
      } else [host->window performWindowDragWithEvent:event];
      return nil;
    }];
  return host;
}

void updateCocoaChrome(void* adapter) {
  auto* host = static_cast<CocoaChrome*>(adapter);
  host->integrate(host->state.available && host->state.captionHeight > 0);
  if (!host->integrated) return;
  CGFloat right = 0;
  for (NSWindowButton type : {NSWindowCloseButton,NSWindowMiniaturizeButton,NSWindowZoomButton}) {
    NSButton* button = [host->window standardWindowButton:type];
    if (button && !button.hidden)
      right = std::max(right, NSMaxX([host->window.contentView convertRect:button.bounds fromView:button]));
  }
  host->state.leadingInset = right ? right+12 : 0;
}

void destroyCocoaChrome(void* adapter) {
  auto* host = static_cast<CocoaChrome*>(adapter);
  if (host->monitor) [NSEvent removeMonitor:host->monitor];
  host->integrate(false);
  delete host;
}
} // namespace ImGuiStudio

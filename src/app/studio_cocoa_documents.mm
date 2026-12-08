#import <AppKit/AppKit.h>
#import <CoreServices/CoreServices.h>

#include "services/studio_frame_requests.hpp"

#include <deque>
#include <filesystem>
#include <optional>
#include <utility>

namespace {
std::deque<std::filesystem::path> openDocuments;
}

@interface StudioDocumentEvents : NSObject
- (void)openDocument:(NSAppleEventDescriptor*)event withReply:(NSAppleEventDescriptor*)reply;
@end

@implementation StudioDocumentEvents
- (void)openDocument:(NSAppleEventDescriptor*)event withReply:(NSAppleEventDescriptor*)reply {
  (void)reply;
  if (openDocuments.size() >= 16) return;
  NSAppleEventDescriptor* files = [event paramDescriptorForKeyword:keyDirectObject];
  NSURL* url = [[files descriptorAtIndex:1] fileURLValue];
  if (!url.isFileURL || (url.host.length != 0 && ![url.host isEqualToString:@"localhost"])) return;
  if (const char* path = url.fileSystemRepresentation) {
    openDocuments.emplace_back(path);
    ImGuiStudio::FrameRequests::redraw();
  }
}
@end

namespace ImGuiStudio {

void registerMacDocumentEvents() {
  static StudioDocumentEvents* handler = [[StudioDocumentEvents alloc] init];
  [[NSAppleEventManager sharedAppleEventManager] setEventHandler:handler
    andSelector:@selector(openDocument:withReply:) forEventClass:kCoreEventClass andEventID:kAEOpenDocuments];
}

std::optional<std::filesystem::path> takeMacDocumentEvent() {
  if (openDocuments.empty()) return std::nullopt;
  auto path = std::move(openDocuments.front());
  openDocuments.pop_front();
  return path;
}

} // namespace ImGuiStudio

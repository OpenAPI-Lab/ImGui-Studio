#include "studio_native_file.hpp"
#import <AppKit/AppKit.h>

namespace ImGuiStudio {

FilePickResult pickNativeFile(const FilePickRequest& request) {
  @autoreleasepool {
    NSSavePanel* panel;
    if (request.mode == FilePickMode::Save) {
      panel = [NSSavePanel savePanel];
      [panel setNameFieldStringValue:[NSString stringWithUTF8String:request.filename.c_str()]];
    } else {
      NSOpenPanel* open = [NSOpenPanel openPanel];
      [open setCanChooseFiles:request.mode == FilePickMode::Open];
      [open setCanChooseDirectories:request.mode == FilePickMode::Directory];
      [open setAllowsMultipleSelection:NO];
      panel = open;
    }
    [panel setTitle:[NSString stringWithUTF8String:request.title.c_str()]];
    [panel setCanCreateDirectories:request.mode != FilePickMode::Open];
    if (!request.extensions.empty()) {
      NSMutableArray<NSString*>* types = [NSMutableArray array];
      for (const auto& extension : request.extensions)
        [types addObject:[NSString stringWithUTF8String:extension.c_str()+1]];
      [panel setAllowedFileTypes:types];
    }
    if (!request.folder.empty())
      [panel setDirectoryURL:[NSURL fileURLWithFileSystemRepresentation:request.folder.c_str()
                                                isDirectory:YES relativeToURL:nil]];
    if ([panel runModal] != NSModalResponseOK) return {};
    const char* path = [[panel URL] fileSystemRepresentation];
    return path ? FilePickResult{std::filesystem::path(path)} : FilePickResult{{}, true};
  }
}

} // namespace ImGuiStudio

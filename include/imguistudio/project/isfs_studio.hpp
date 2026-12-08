#pragma once

#include "isfs_writer.hpp"
#include "studio_serialization.hpp"

namespace ImGuiStudio {

struct StudioProjectOpen {
  ProjectLoadResult result;
  std::unique_ptr<Isfs::Reader> revision;
  bool editable = true;
};

// The signature selects the reader. Legacy JSON remains available.
StudioProjectOpen openStudioProjectFile(const std::filesystem::path& path);

// Write the subset Studio can currently edit. Passing a source revision keeps
// project, window and catalog identities on updates and Save As.
std::unique_ptr<Isfs::Reader> saveStudioIsfsFile(const StudioProject& project,
    const std::filesystem::path& destination, Isfs::SaveOptions options = {},
    const std::filesystem::path& workspaceOrigin = {});

bool hasIsfsExtension(const std::filesystem::path& path);

} // namespace ImGuiStudio

#pragma once

#include "isfs_writer.hpp"

#include <vector>

namespace ImGuiStudio::Isfs {

struct LegacyWorkspaceEntry {
  std::string path;
  bool available = false;
};

struct LegacyImportReport {
  std::string projectId;
  std::string name;
  std::filesystem::path suggestedDestination;
  std::vector<LegacyWorkspaceEntry> listedFiles;
  std::vector<std::string> discoveredFiles;
  std::vector<std::string> warnings;
  std::size_t embeddedImages = 0;
  std::size_t uniqueImageBlobs = 0;
  bool usedDynamicWorkspace = false;
  bool inventoryIncomplete = false;
};

// A preview and conversion plan for one observed legacy JSON revision.
// Preparing the report reads the JSON and, when requested by its workspace
// settings, inventories the original project folder without opening its files.
class LegacyImport {
public:
  explicit LegacyImport(const std::filesystem::path& source, std::stop_token stop = {});

  const LegacyImportReport& report() const noexcept;

  // Creates a new ISFS file. Pass the discovered files the user opted to keep.
  // Listed files always migrate. A destination with relative references must
  // be in the original project folder until relocation is supported.
  void write(const std::filesystem::path& destination, std::span<const std::string_view> adoptedFiles = {},
             std::stop_token stop = {}) const;

private:
  struct State;
  std::shared_ptr<const State> state_;
};

} // namespace ImGuiStudio::Isfs

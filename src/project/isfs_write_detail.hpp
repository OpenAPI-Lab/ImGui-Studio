#pragma once

#include "imguistudio/project/isfs_writer.hpp"

#include <functional>
#include <utility>

namespace ImGuiStudio::Isfs {

struct WriterAccess {
  static std::string_view projectId(const Reader& reader);
  static void requireCurrent(const Reader& reader, const std::filesystem::path& path, std::stop_token stop);
  static void requireCurrent(const DestinationRevision& revision, const std::filesystem::path& path,
                             std::stop_token stop);
  static std::pair<std::string, DestinationRevision> readLegacyInput(const std::filesystem::path& path,
                                                                    std::stop_token stop);

  // The sink is a private transaction file. Verify before it can be published.
  static void copy(const Reader& reader, const Section& entry,
                   const std::function<void(std::string_view)>& sink, std::stop_token stop);
};

SaveStatus saveChecked(const std::filesystem::path& path, std::string_view projectId,
                       std::span<const SectionWrite> sections, SaveOptions options,
                       const std::function<void(const Reader&)>& verifyStaged, std::stop_token stop);

} // namespace ImGuiStudio::Isfs

#pragma once

#include "isfs_reader.hpp"

#include <optional>

namespace ImGuiStudio::Isfs {

// Observe the identity and content of an existing regular file before asking
// the user to confirm replacing it. This token is specific to that revision.
class DestinationRevision {
public:
  explicit DestinationRevision(const std::filesystem::path& path, std::stop_token stop = {});

private:
  friend struct WriterAccess;
  struct State;
  explicit DestinationRevision(std::shared_ptr<const State> state);
  std::shared_ptr<const State> state_;
};

struct SectionWrite {
  std::string_view key;
  // nullopt reuses the named section from SaveOptions::source. An empty string
  // view writes a zero-length payload.
  std::optional<std::string_view> bytes;
  bool required = true;
};

enum class SaveIntent { Create, Update, Replace };
enum class SaveStatus { Committed, Unchanged };

struct SaveOptions {
  SaveIntent intent = SaveIntent::Create;
  const Reader* source = nullptr;
  const DestinationRevision* confirmedTarget = nullptr;
};

// Writes ISFS 1.0/schema 1/codec 0. Input views and any source reader must
// remain valid and unmodified until this call returns. Update requires a
// source reader for the destination. Replace requires a confirmed revision.
SaveStatus save(const std::filesystem::path& path, std::string_view projectId,
                std::span<const SectionWrite> sections, SaveOptions options = {},
                std::stop_token stop = {});

} // namespace ImGuiStudio::Isfs

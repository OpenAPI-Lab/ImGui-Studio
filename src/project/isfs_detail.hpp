#pragma once

#include "imguistudio/project/isfs_reader.hpp"
#include "../../third_party/nlohmann/json.hpp"

#include <optional>

namespace ImGuiStudio::Isfs::Detail {

using Json = nlohmann::json;
inline constexpr std::uint64_t maxJsonBytes = 32 * 1024 * 1024;
inline constexpr std::uint64_t maxFileBytes = 1ULL << 40;
inline constexpr std::uint64_t maxDirectoryBytes = 16ULL << 20;
inline constexpr std::uint64_t maxBlobBytes = 8ULL << 30;
inline constexpr std::size_t maxEntries = 65'536;
inline constexpr std::size_t ioBlock = 256 * 1024;
inline constexpr std::size_t headerSize = 128;
inline constexpr std::string_view magic{"ISFS\r\n\x1a\n", 8};

void require(bool condition, ErrorCode code, const char* message);
void checkStopped(std::stop_token stop);
bool isUuid(std::string_view text);
bool isDigest(std::string_view text);
bool isKnown(const Section& section);
bool isPortablePath(std::string_view path);
bool isSectionKey(std::string_view key);
const Section* findSection(std::span<const Section> sections, std::string_view key);
Json readJson(std::string_view text, ErrorCode code, std::stop_token stop,
              std::optional<std::size_t> directoryCount = {});
Metadata metadata(const Json& document, std::string_view projectId);
void validateModel(const Reader& reader, std::string_view projectId, std::stop_token stop);

} // namespace ImGuiStudio::Isfs::Detail

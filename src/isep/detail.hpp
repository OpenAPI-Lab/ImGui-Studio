#pragma once
#include "imguistudio/isep/reader.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <map>
#include <picosha2.h>
#include <sodium.h>

namespace ImGuiStudio::Isep {
using Bytes = std::span<const unsigned char>;
using Hash = std::array<unsigned char, 32>;
using U64 = std::uint64_t;
constexpr U64 MiB = 1024 * 1024;
struct Limits {
  U64 file, member, total, count, manifest, index, path, depth;
};
constexpr Limits light{1024 * MiB, 256 * MiB, 2048 * MiB, 8192, MiB, 4 * MiB, 256, 16};
constexpr Limits general{4096 * MiB, 1024 * MiB, 12288 * MiB, 32768, 2 * MiB, 12 * MiB, 384, 24};
constexpr Limits development{16384 * MiB, 8192 * MiB, 49152 * MiB, 131072, 4 * MiB, 32 * MiB, 512, 32};
inline void check(bool ok, Code c = Code::InvalidFormat, const char *why = "Invalid ISEP structure") {
  if (!ok)
    throw Error(c, why);
}
inline void limit(bool ok) { check(ok, Code::LimitExceeded, "ISEP budget exceeded"); }
inline void quota(const char *dimension, U64 value, U64 maximum) {
  if (value > maximum)
    throw Error(Code::LimitExceeded,
                std::string(dimension) + " " + std::to_string(value) + " > " + std::to_string(maximum));
}
inline void enforce(const Limits &used, const Limits &cap) {
  quota("package", used.file, cap.file);
  quota("member", used.member, cap.member);
  quota("output", used.total, cap.total);
  quota("entries", used.count, cap.count);
  quota("manifest", used.manifest, cap.manifest);
  quota("index", used.index, cap.index);
  quota("path", used.path, cap.path);
  quota("depth", used.depth, cap.depth);
}
inline thread_local auto deadline = std::chrono::steady_clock::time_point::max();
inline void poll(std::stop_token stop) {
  check(!stop.stop_requested() && std::chrono::steady_clock::now() < deadline, Code::Cancelled,
        "Cancelled or timed out");
}
inline Hash finish(picosha2::hash256_one_by_one &sha) {
  Hash result;
  sha.finish();
  sha.get_hash_bytes(result.begin(), result.end());
  return result;
}
inline Hash digest(Bytes data, std::stop_token stop = {}) {
  picosha2::hash256_one_by_one sha;
  while (!data.empty()) {
    poll(stop);
    auto block = data.first(std::min<size_t>(data.size(), 256 * 1024));
    sha.process(block.begin(), block.end());
    data = data.subspan(block.size());
  }
  return finish(sha);
}
inline std::string hex(Bytes data) { return picosha2::bytes_to_hex_string(data.begin(), data.end()); }
using Descriptors = std::map<size_t, bool>;
Limits validate(Inspection &, Descriptors &, const Policy &, unsigned minor, const Hash &index,
                std::span<const Member>, std::stop_token, const CatalogArtifact *);
void descriptor(std::string_view, bool widget, std::stop_token);
} // namespace ImGuiStudio::Isep

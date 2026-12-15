#include "detail.hpp"
#include <algorithm>
#include <atomic>
#include <fstream>
#include <semaphore>
#include <zstd.h>
#include <zstd_errors.h>

namespace ImGuiStudio::Isep {
namespace {
constexpr size_t chunk = 256 * 1024;
std::counting_semaphore<2> workers(2);
std::binary_semaphore parser(1);
// Bound metadata kept alive across calls, leaving the other half for two jobs.
// A single parser can coexist with a streaming job, including its decoder window.
std::atomic<U64> retained{0};
struct Reservation {
  U64 held = 0;
  void reserve(U64 bytes) {
    auto prior = retained.fetch_add(bytes);
    held = bytes;
    quota("retained metadata", prior + bytes, 96 * MiB);
  }
  ~Reservation() { retained.fetch_sub(held); }
};
struct Job {
  bool parsing;
  explicit Job(std::stop_token stop, bool parse = false, const std::function<bool()> &cancelled = {}) : parsing(parse) {
    deadline = std::chrono::steady_clock::now() + std::chrono::minutes(30);
    if (cancelled)
      deadline = std::chrono::steady_clock::time_point::max();
    auto wait = [&] {
      poll(stop);
      check(!cancelled || !cancelled(), Code::Cancelled, "Catalog transfer cancelled");
    };
    wait();
    while (!workers.try_acquire_for(std::chrono::milliseconds(20)))
      wait();
    if (parsing) {
      try {
        while (!parser.try_acquire_for(std::chrono::milliseconds(20)))
          poll(stop);
      } catch (...) {
        workers.release();
        throw;
      }
    }
  }
  ~Job() {
    if (parsing)
      parser.release();
    workers.release();
    deadline = std::chrono::steady_clock::time_point::max();
  }
};
U64 number(Bytes b, size_t start, size_t width = 8) {
  U64 value = 0;
  for (size_t i = 0; i < width; ++i)
    value |= U64(b[start + i]) << (8 * i);
  return value;
}
Hash hashAt(Bytes b, size_t pos) {
  Hash h;
  std::copy_n(b.begin() + pos, 32, h.begin());
  return h;
}
void region(U64 &cursor, U64 offset, U64 length, U64 end) {
  check(cursor == offset && offset <= end && length <= end - offset);
  cursor += length;
}
void safe(bool ok) { check(ok, Code::UnsafePath, "Unsafe or conflicting ISEP path"); }
std::string fold(std::string path) {
  for (char &c : path) {
    if (c >= 'A' && c <= 'Z')
      c += 'a' - 'A';
    safe((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '/' || c == '.' || c == '-' || c == '_');
  }
  size_t begin = 0;
  for (;;) {
    auto end = path.find('/', begin);
    auto part = path.substr(begin, end - begin);
    safe(!part.empty() && part.back() != '.');
    auto base = part.substr(0, part.find('.'));
    safe(base != "con" && base != "prn" && base != "aux" && base != "nul");
    safe(!(base.size() == 4 && (base.starts_with("com") || base.starts_with("lpt")) && base.back() >= '1' &&
           base.back() <= '9'));
    if (end == path.npos)
      return path;
    begin = end + 1;
  }
}
void integrity(bool ok) { check(ok, Code::IntegrityFailure, "ISEP integrity check failed"); }
void supported(bool ok) { check(ok, Code::UnsupportedFormat, "Unsupported ISEP version or feature"); }
} // namespace

std::uint64_t checkedCatalogBytes(U64 received, U64 block, U64 expected) {
  check(received <= expected && block <= expected - received, Code::IntegrityFailure,
        "Catalog artifact exceeds authenticated length");
  return received + block;
}
void checkCatalogSize(const CatalogArtifact &target) {
  check(target.authorizedMaximum == light.file || target.authorizedMaximum == general.file ||
            target.authorizedMaximum == development.file,
        Code::InvalidManifest, "Invalid authorized catalog profile");
  check(target.length >= 192, Code::InvalidFormat, "Catalog artifact shorter than ISEP header");
  quota("catalog artifact", target.length, target.authorizedMaximum);
}
void verifyCatalogStream(const CatalogArtifact &target,
                         const std::function<void(const CatalogSink &)> &source,
                         const CatalogSink &writer, const std::function<bool()> &cancelled) {
  checkCatalogSize(target);
  Job job({}, false, cancelled);
  U64 count = 0;
  picosha2::hash256_one_by_one sha;
  auto checkCancelled = [&] {
    check(!cancelled || !cancelled(), Code::Cancelled, "Catalog transfer cancelled");
  };
  source([&](Bytes bytes) {
    count = checkedCatalogBytes(count, bytes.size(), target.length);
    while (!bytes.empty()) {
      checkCancelled();
      const auto block = bytes.first(std::min(chunk, bytes.size()));
      writer(block);
      sha.process(block.begin(), block.end());
      bytes = bytes.subspan(block.size());
    }
  });
  checkCancelled();
  check(count == target.length && hex(finish(sha)) == target.sha256, Code::IntegrityFailure,
        "Catalog artifact length or SHA-256 mismatch");
}
struct Reader::State {
  Reservation reservation;
  std::ifstream input;
  Inspection info;
  Descriptors descriptors;
  std::vector<Member> entries;
  std::vector<std::pair<Hash, Hash>> hashes;

  void seek(U64 pos) {
    input.clear();
    input.seekg(static_cast<std::streamoff>(pos));
    check(input.good(), Code::IoFailure, "Seek failed");
  }
  void fetch(std::span<unsigned char> out, std::stop_token stop) {
    while (!out.empty()) {
      poll(stop);
      auto size = std::min(out.size(), chunk);
      auto start = std::chrono::steady_clock::now();
      input.read(reinterpret_cast<char *>(out.data()), size);
      check(input.good(), Code::IoFailure, "Short ISEP read");
      check(std::chrono::steady_clock::now() - start < std::chrono::seconds(30), Code::Cancelled,
            "Read timed out");
      out = out.subspan(size);
    }
  }
  void verifyTransport(U64 length, const CatalogArtifact &target, const Policy &policy, std::stop_token stop) {
    check(length == target.length, Code::IntegrityFailure, "Catalog artifact length mismatch");
    checkCatalogSize(target);
    quota("catalog artifact", length, policy.allowDevelopment ? development.file : general.file);
    Job job(stop);
    seek(0);
    picosha2::hash256_one_by_one sha;
    std::vector<unsigned char> buffer(chunk);
    for (auto remaining = length; remaining != 0;) {
      auto block = std::span(buffer).first(std::min<U64>(remaining, buffer.size()));
      fetch(block, stop);
      sha.process(block.begin(), block.end());
      remaining -= block.size();
    }
    check(hex(finish(sha)) == target.sha256 && input.peek() == std::char_traits<char>::eof() &&
              input.eof() && !input.bad(),
          Code::IntegrityFailure, "Catalog artifact SHA-256 or length mismatch");
  }
  void open(const std::filesystem::path &path, const Policy &policy, std::stop_token stop,
            const CatalogArtifact *target = nullptr) {
    static_assert(std::string_view(SODIUM_VERSION_STRING) == "1.0.22");
    static_assert(sizeof(std::streamoff) >= 8 && ZSTD_VERSION_NUMBER == 10600);
    poll(stop);
    supported(sodium_init() >= 0 && std::string_view(sodium_version_string()) == "1.0.22" &&
              ZSTD_versionNumber() == 10600);
    std::error_code ec;
    check(path.native().find(std::filesystem::path::value_type{}) == path.native().npos &&
              std::filesystem::is_regular_file(std::filesystem::symlink_status(path, ec)),
          Code::IoFailure, "Expected a regular file");
    input.open(path, std::ios::binary | std::ios::ate);
    auto length = input.tellg();
    check(length >= 0, Code::IoFailure, "Cannot open ISEP");
    if (target)
      verifyTransport(static_cast<U64>(length), *target, policy, stop);
    Job job(stop, true);
    check(length >= 10);
    seek(0);
    std::array<unsigned char, 192> h;
    fetch(std::span(h).first(10), stop);
    check(number(h, 0) == 0x0a1a0a0d50455349ULL);
    supported(number(h, 8, 2) == 1);
    check(length >= 192);
    fetch(std::span(h).subspan(10), stop);
    supported(number(h, 12, 4) == 192 && number(h, 20, 2) == 1);
    const auto flags = number(h, 16, 4);
    supported(flags <= 1 && number(h, 22, 2) <= 1 && !number(h, 176) && !number(h, 184));
    check(flags == number(h, 22, 2) && number(h, 72) == flags * 96);
    const U64 file = number(h, 24), count = number(h, 96), total = number(h, 104);
    const U64 manifest = number(h, 40), index = number(h, 56);
    check(file == U64(length) && manifest && count && count <= index / 112);
    U64 cursor = 192;
    for (size_t pos = 32; pos <= 80; pos += 16)
      region(cursor, number(h, pos), number(h, pos + 8), file);
    check(cursor == file);
    Limits cost{file, 0, total, count, manifest, index, 0, 0};
    enforce(cost, development);
    reservation.reserve(2 * manifest + index +
                        count * (sizeof(Member) + sizeof(std::pair<Hash, Hash>) + 48 - 112));
    info.manifest.resize(manifest);
    auto raw = std::span(reinterpret_cast<unsigned char *>(info.manifest.data()), manifest);
    fetch(raw, stop);
    integrity(digest(raw, stop) == hashAt(h, 112));
    // Authenticate fixed records and the trailing string pool in their physical order.
    auto indexHash = hashAt(h, 144);
    if (flags)
      seek(number(h, 64));
    if (flags) {
      std::array<unsigned char, 96> sig;
      fetch(sig, stop);
      constexpr char domain[] = "ImGuiStudio/ISEP/package/v1";
      std::array<unsigned char, sizeof(domain) + 192> message;
      std::copy_n(domain, sizeof(domain), message.begin());
      std::copy(h.begin(), h.end(), message.begin() + sizeof(domain));
      integrity(crypto_sign_verify_detached(sig.data() + 32, message.data(), message.size(), sig.data()) ==
                0);
      info.signer = hex(digest(Bytes(sig).first(32)));
    }
    U64 nameCursor = 0, plainSum = 0, maxPlain = 0, longest = 0, depth = 0;
    cursor = number(h, 80);
    entries.reserve(count);
    hashes.reserve(count);
    seek(number(h, 48));
    const auto poolSize = index - count * 112;
    picosha2::hash256_one_by_one indexDigest;
    std::vector<unsigned char> page(chunk);
    size_t pos = 0, validBytes = 0;
    auto refill = [&](size_t n) {
      auto block = std::span(page).first(n);
      fetch(block, stop);
      indexDigest.process(block.begin(), block.end());
      pos = 0;
      validBytes = n;
    };
    for (U64 i = 0; i < count; ++i) {
      poll(stop);
      if (pos == validBytes)
        refill(std::min<U64>(chunk / 112, count - i) * 112);
      const auto row = Bytes(page).subspan(pos, 112);
      pos += 112;
      const auto begin = number(row, 0), size = number(row, 8, 4);
      region(nameCursor, begin, size, poolSize);
      check(size > 0);
      quota("path", size, development.path);
      std::string name(size, '\0');
      longest = std::max(longest, size);
      const auto codec = number(row, 12, 2);
      supported(codec <= 1 && !number(row, 14, 2) && !number(row, 104));
      Member m{std::move(name), number(row, 16), number(row, 24), number(row, 32), unsigned(codec)};
      region(cursor, m.offset, m.stored, file);
      check(m.plain <= total - plainSum);
      plainSum += m.plain;
      maxPlain = std::max(maxPlain, m.plain);
      hashes.emplace_back(hashAt(row, 40), hashAt(row, 72));
      if (!codec) {
        check(m.stored == m.plain);
        integrity(hashes.back().first == hashes.back().second);
        if (!m.plain)
          integrity(hashes.back().first == digest({}));
      } else {
        check(m.stored && m.plain);
        quota("expansion", m.plain, 200 * m.stored); // file was capped at 16 GiB
      }
      entries.push_back(std::move(m));
    }
    check(cursor == file && plainSum == total && nameCursor == poolSize);
    U64 remaining = poolSize;
    std::string_view previous;
    for (auto &m : entries) {
      poll(stop);
      size_t copied = 0;
      while (copied < m.path.size()) {
        if (pos == validBytes) {
          refill(std::min<U64>(chunk, remaining));
          remaining -= validBytes;
        }
        size_t n = std::min(validBytes - pos, m.path.size() - copied);
        std::copy_n(page.data() + pos, n, m.path.data() + copied);
        copied += n;
        pos += n;
      }
      safe(previous < m.path);
      previous = m.path;
      depth = std::max(depth, U64(std::count(m.path.begin(), m.path.end(), '/')));
      quota("depth", depth, development.depth);
    }
    integrity(finish(indexDigest) == indexHash);
    {
      std::set<std::string> paths;
      for (auto &m : entries) {
        poll(stop);
        safe(paths.insert(fold(m.path)).second);
      }
      for (auto &name : paths) {
        poll(stop);
        auto next = paths.lower_bound(name + "/");
        safe(next == paths.end() || !next->starts_with(name + "/"));
      }
    }
    auto profile = validate(info, descriptors, policy, number(h, 10, 2), indexHash, entries, stop, target);
    const Limits used{file, maxPlain, total, count, manifest, index, longest, depth};
    enforce(used, profile);
    if (target)
      enforce(used, target->authorizedMaximum == light.file ? light :
                    target->authorizedMaximum == development.file ? development : general);
  }

  void recheckSize() {
    input.clear();
    input.seekg(0, std::ios::end);
    auto length = input.tellg();
    check(length >= 0, Code::IoFailure, "Cannot determine ISEP length");
    check(U64(length) == entries.back().offset + entries.back().stored, Code::IntegrityFailure,
          "ISEP length changed");
  }

  void verifyOne(size_t ordinal, std::vector<unsigned char> *result, std::stop_token stop,
                 const std::function<void(Bytes)> *sink = nullptr) {
    check(ordinal < entries.size());
    const auto &m = entries[ordinal];
    poll(stop);
    auto desc = descriptors.find(ordinal);
    std::vector<unsigned char> local;
    if (desc != descriptors.end()) {
      limit(m.plain <= development.manifest);
      if (!result)
        result = &local;
      result->reserve(m.plain);
    }
    seek(m.offset);
    picosha2::hash256_one_by_one stored, plain;
    U64 remaining = m.stored, produced = 0;
    std::vector<unsigned char> in(chunk), out(m.codec ? chunk : 0);
    auto emit = [&](Bytes data) {
      check(data.size() <= m.plain - produced);
      produced += data.size();
      plain.process(data.begin(), data.end());
      if (result)
        result->insert(result->end(), data.begin(), data.end());
      if (sink)
        (*sink)(data);
    };
    std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)> ctx(nullptr, ZSTD_freeDCtx);
    size_t pending = 0;
    while (remaining) {
      auto block = std::span(in).first(std::min<U64>(chunk, remaining));
      fetch(block, stop);
      remaining -= block.size();
      stored.process(block.begin(), block.end());
      if (!m.codec) {
        emit(block);
        continue;
      }
      if (!ctx) {
        check(block.size() >= 5 && number(block, 0, 4) == ZSTD_MAGICNUMBER && !(block[4] & 3));
        check(ZSTD_getFrameContentSize(block.data(), block.size()) == m.plain);
        // Enforce the declared window even if a decoder fast path needs no allocation.
        if (block[4] & 32)
          quota("window", m.plain, 16 * MiB);
        else {
          check(block.size() >= 6);
          U64 base = U64(1) << (10 + (block[5] >> 3));
          quota("window", base + (base / 8) * (block[5] & 7), 16 * MiB);
        }
        ctx.reset(ZSTD_createDCtx());
        limit(ctx && !ZSTD_isError(ZSTD_DCtx_setParameter(ctx.get(), ZSTD_d_windowLogMax, 24)));
      }
      ZSTD_inBuffer src{block.data(), block.size(), 0};
      bool drain;
      do {
        poll(stop);
        ZSTD_outBuffer dst{out.data(), out.size(), 0};
        auto before = src.pos;
        pending = ZSTD_decompressStream(ctx.get(), &dst, &src);
        if (ZSTD_isError(pending)) {
          auto error = ZSTD_getErrorCode(pending);
          limit(error != ZSTD_error_frameParameter_windowTooLarge && error != ZSTD_error_memory_allocation);
          check(false);
        }
        emit(Bytes(out).first(dst.pos));
        if (!pending)
          check(!remaining && src.pos == src.size);
        drain = pending && (src.pos < src.size || dst.pos == dst.size);
        check(!drain || src.pos > before || dst.pos);
      } while (drain);
    }
    check(!pending && produced == m.plain);
    integrity(finish(stored) == hashes[ordinal].first && finish(plain) == hashes[ordinal].second);
    if (desc != descriptors.end()) {
      check(!result->empty(), Code::InvalidManifest, "Empty descriptor");
      ctx.reset();
      descriptor({reinterpret_cast<const char *>(result->data()), result->size()}, desc->second, stop);
    }
  }
};

Reader::Reader(const std::filesystem::path &path, const Policy &policy, std::stop_token stop)
    : state(std::make_unique<State>()) {
  state->open(path, policy, stop);
}
Reader::Reader(const std::filesystem::path &path, const Policy &policy, std::stop_token stop,
               const CatalogArtifact &target)
    : state(std::make_unique<State>()) {
  auto effective = policy;
  effective.allowDevelopment = target.authorizedMaximum == development.file;
  state->open(path, effective, stop, &target);
}
void Inspection::checkHost(std::span<const std::string> selected) const {
  check(missingHost.empty() && missingRequired.empty(), Code::UnsupportedVariant,
        "Missing host prerequisite");
  for (const auto &id : selected)
    check(std::ranges::find(unavailableContributions, id) == unavailableContributions.end(),
          Code::UnsupportedVariant, "Selected contribution unavailable");
}
Reader::~Reader() = default;
const Inspection &Reader::inspection() const { return state->info; }
std::span<const Member> Reader::members() const { return state->entries; }
void Reader::verify(std::span<const size_t> selection, std::stop_token stop) {
  Job job(stop, !state->descriptors.empty());
  state->recheckSize();
  for (auto i : selection)
    state->verifyOne(i, nullptr, stop);
}
void Reader::verifyAll(std::stop_token stop) {
  Job job(stop, !state->descriptors.empty());
  state->recheckSize();
  for (size_t i = 0; i < state->entries.size(); ++i)
    state->verifyOne(i, nullptr, stop);
}
std::vector<unsigned char> Reader::read(size_t i, std::stop_token stop) {
  Job job(stop, !state->descriptors.empty());
  state->recheckSize();
  check(i < state->entries.size());
  limit(state->entries[i].plain <= 32 * MiB);
  std::vector<unsigned char> result;
  result.reserve(state->entries[i].plain);
  state->verifyOne(i, &result, stop);
  return result;
}
void Reader::verifyTo(size_t i, const std::function<void(Bytes)> &sink, std::stop_token stop) {
  Job job(stop, !state->descriptors.empty());
  state->recheckSize();
  state->verifyOne(i, nullptr, stop, &sink);
}
} // namespace ImGuiStudio::Isep

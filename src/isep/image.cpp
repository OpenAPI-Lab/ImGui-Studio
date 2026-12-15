#include "image.hpp"
namespace ImGuiStudio::Isep {
namespace {
void require(bool yes) {
  check(yes, Code::UnsupportedVariant,
        "Expected a freestanding 64-bit module with isep_query_v1");
}
struct Image {
  Bytes b;
  U64 get(U64 off, unsigned size = 4) const {
    require(off <= b.size() && size <= b.size() - off);
    U64 n = 0;
    for (unsigned i = 0; i < size; i++)
      n |= U64(b[off + i]) << (8 * i);
    return n;
  }
  bool query(U64 off) const {
    constexpr char symbol[] = "isep_query_v1";
    return off <= b.size() && sizeof(symbol) <= b.size() - off &&
           std::equal(std::begin(symbol), std::end(symbol), b.begin() + off);
  }
  void pe(bool arm) const {
    require(get(0, 2) == 0x5a4d);
    auto p = get(60);
    require(get(p) == 0x4550 && get(p + 4, 2) == (arm ? 0xaa64 : 0x8664) &&
            (get(p + 22, 2) & 8192));
    auto h = p + 24, n = get(p + 6, 2), s = h + get(p + 20, 2);
    require(n > 0 && n <= 96 && s >= h + 240 && get(h, 2) == 0x20b &&
            get(h + 16) == 0 && get(h + 108) == 16);
    // No imported, delayed or managed runtime and no TLS callbacks.
    for (auto i : {9, 11, 13, 14})
      require(!get(h + 112 + i * 8, 8));
    auto offset = [&](U64 rva, bool code = false) -> U64 {
      for (U64 i = 0; i < n; i++) {
        auto sec = s + i * 40, base = get(sec + 12);
        if (rva >= base && rva - base < get(sec + 16)) {
          require(!code || (get(sec + 36) & 0x20000000));
          return get(sec + 20) + rva - base;
        }
      }
      throw Error(Code::UnsupportedVariant, "Missing PE section");
    };
    if (auto imports = get(h + 120)) {
      auto base = offset(imports);
      require(!get(base, 8) && !get(base + 8, 8) && !get(base + 16));
    }
    auto exp = get(h + 112), e = offset(exp);
    require(get(e + 20) == 1 && get(e + 24) == 1 &&
            query(offset(get(offset(get(e + 32))))) &&
            !get(offset(get(e + 36)), 2));
    auto fn = get(offset(get(e + 28)));
    require(fn < exp || fn >= exp + get(h + 116));
    get(offset(fn, true), 1);
  }
  void elf(bool arm) const {
    require(get(0) == 0x464c457f && get(4, 2) == 0x102 && get(16, 2) == 3 &&
            get(18, 2) == (arm ? 183 : 62) && get(54, 2) == 56 &&
            get(58, 2) == 64);
    auto ph = get(32, 8), sh = get(40, 8);
    bool dyn = false, found = false;
    auto count = get(56, 2);
    require(count <= 128 && ph < b.size() && sh < b.size());
    for (U64 i = 0; i < count; i++) {
      auto p = ph + i * 56, t = get(p);
      require(t != 3 && t != 7);
      if (t != 2)
        continue;
      require(!dyn);
      dyn = true;
      auto off = get(p + 8, 8), sz = get(p + 32, 8);
      require(sz <= 65536 && off < b.size() && sz <= b.size() - off &&
              sz % 16 == 0);
      for (U64 k = 0; k < sz; k += 16) {
        auto tag = get(off + k, 8);
        if (!tag)
          break;
        // Reject unknown dynamic loader directives, including NEEDED, INIT,
        // AUDIT and RUNPATH.
        require(tag == 4 || tag == 5 || tag == 6 || tag == 7 || tag == 8 ||
                tag == 9 || tag == 10 || tag == 11 || tag == 0x6ffffef5 ||
                tag == 0x6ffffff9 || tag == 30 || tag == 0x6ffffffb);
      }
    }
    auto sections = get(60, 2);
    require(sections <= 512);
    for (U64 i = 0; i < sections; i++) {
      auto s = sh + i * 64;
      if (get(s + 4) != 11)
        continue;
      auto off = get(s + 24, 8), sz = get(s + 32, 8), link = get(s + 40);
      require(sz <= 65536 && off < b.size() && sz <= b.size() - off &&
              link < sections && get(s + 56, 8) == 24 && sz % 24 == 0);
      auto strings = get(sh + 64 * link + 24, 8);
      require(strings < b.size());
      for (U64 j = 24; j < sz; j += 24) {
        auto entry = off + j;
        require(get(entry + 6, 2) != 0);
        if (query(strings + get(entry))) {
          require(!found && get(entry + 4, 1) == 18);
          found = true;
        }
      }
    }
    require(dyn && found);
  }
};
} // namespace
void inspectModule(Bytes b, std::string_view os, std::string_view arch) {
  limit(b.size() <= moduleLimit);
  require(arch == "x86-64" || arch == "arm64");
  if (os == "windows")
    Image{b}.pe(arch == "arm64");
  else {
    require(os == "linux");
    Image{b}.elf(arch == "arm64");
  }
}
void inspectVariant(const Json &m, const Json &v, Reader &reader,
                    std::stop_token stop) {
  poll(stop);
  require(!reader.inspection().signer.empty() && v.at("scope") == "host" &&
          (v.at("abi") == widgetAbi() || v.at("abi") == actionAbi()) && v.at("runtime") == "freestanding" &&
          m.contains("provenance") && m.at("provenance").is_object() &&
          !m.at("provenance").empty());
  auto path = v.at("entry").get<std::string>();

  auto ms = reader.members();
  auto it = std::ranges::lower_bound(ms, path, {}, &Member::path);
  require(it != ms.end() && it->path == path && it->plain <= moduleLimit);
  auto data = reader.read(it - ms.begin(), stop);
  const auto &provenance = m.at("provenance");
  const auto &proof =
      provenance.contains("variants")
          ? provenance.at("variants").at(v.at("id").get<std::string>())
          : provenance;
  const auto sdk = proof.value("sdkSha256", std::string{});
  check(proof.value("sha256", std::string{}) == hex(digest(data)) &&
            !proof.value("compiler", std::string{}).empty() &&
            sdk.size() == 64 &&
            sdk.find_first_not_of("0123456789abcdef") == sdk.npos,
        Code::IntegrityFailure, "Native provenance does not match variant");
  inspectModule(data, v.at("os").get<std::string>(),
                v.at("arch").get<std::string>());
  // On-disk size does not include BSS. Only the generation adapter
  // promises that a second image fits the overlap reservation.
  for (const auto &contribution : m.at("contributions")) {
    if (contribution.at("activation").value("reload", "") != "generation")
      continue;
    Image image{data};
    if (v.at("os") == "windows") {
      auto mapped = image.get(image.get(60) + 24 + 56);
      limit(mapped && mapped <= moduleLimit);
    } else {
      U64 total = 0;
      for (U64 i = 0; i < image.get(56, 2); ++i) {
        auto h = image.get(32, 8) + 56 * i;
        if (image.get(h) != 1)
          continue;
        auto start = image.get(h + 16, 8), size = image.get(h + 40, 8);
        limit(start <= moduleLimit && size <= moduleLimit - start &&
              size <= moduleLimit - total);
        total += size;
      }
    }
    break;
  }
}
void inspectModules(const Json &m, Reader &reader, std::stop_token stop) {
  std::set<std::string> entries;
  for (auto &v : m.at("variants")) {
    if (v.at("role") != "studio-module")
      continue;
    require(entries.insert(v.at("entry").get<std::string>()).second);
    inspectVariant(m, v, reader, stop);
  }
  if (hasModule(m))
    require(!entries.empty());
}
} // namespace ImGuiStudio::Isep

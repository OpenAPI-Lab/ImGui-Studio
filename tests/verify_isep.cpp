#include "isep/detail.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <picosha2.h>

namespace fs = std::filesystem;
using namespace ImGuiStudio::Isep;
using Json = nlohmann::json;

namespace {
int cases = 0;
void expect(bool result, const char *message) {
  ++cases;
  if (!result)
    throw std::runtime_error(message);
}
template <class Fn> void rejects(Code code, Fn operation) {
  try {
    operation();
  } catch (const Error &e) {
    if (e.code != code)
      throw std::runtime_error("Unexpected error in case " + std::to_string(cases + 1) + ": " + e.what());
    ++cases;
    return;
  }
  throw std::runtime_error("Accepted invalid case " + std::to_string(cases + 1));
}
std::string load(fs::path file) {
  std::ifstream in(file, std::ios::binary);
  if (!in)
    throw std::runtime_error("Fixture missing");
  return {std::istreambuf_iterator<char>(in), {}};
}
void put(std::string &data, size_t offset, uint64_t value, int count = 8) {
  for (int i = 0; i < count; ++i)
    data.at(offset + i) = char(value >> (8 * i));
}
struct Sample {
  fs::path path;
  ~Sample() {
    std::error_code ec;
    fs::remove(path, ec);
  }
  Reader open(const std::string &data, const Policy &p = {}) {
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), data.size());
    out.close();
    if (!out)
      throw std::runtime_error("Cannot write test sample");
    return Reader(path, p);
  }
};
void refresh(std::string &data) {
  picosha2::hash256(data.begin() + 2241, data.begin() + 2728, data.begin() + 144, data.begin() + 176);
  auto pos = data.find("\"indexSha256\":\"") + 15;
  data.replace(pos, 64, picosha2::hash256_hex_string(data.substr(2241, 487)));
  picosha2::hash256(data.begin() + 192, data.begin() + 2241, data.begin() + 112, data.begin() + 144);
}
// Mutations keep the reference metadata geometry fixed. Signed mutations never re-sign.
std::string manifest(std::string data, Json j, std::string extra = "") {
  j["description"] = "";
  auto encoded = j.dump();
  if (!extra.empty())
    encoded.insert(1, extra + ",");
  encoded.insert(encoded.find("\"description\":\"") + 15, 2049 - encoded.size(), 'x');
  data.replace(192, 2049, encoded);
  refresh(data);
  return data;
}
} // namespace

int main(int argc, char **argv) try {
  if (argc != 2)
    return 2;
  if (std::string_view(argv[1]) == "--sha-carry") {
    picosha2::hash256_one_by_one hash;
    std::vector<unsigned char> block(256 * 1024);
    for (int i = 0; i < 16384; ++i)
      hash.process(block.begin(), block.end());
    block[0] = '!';
    hash.process(block.begin(), block.begin() + 1);
    // Independent SHA-256 of 2^32 zero bytes followed by one exclamation mark.
    expect(hex(finish(hash)) == "3e9f7d9f4b73e7a67d43d21ce5365877daf3fbd487515fad61fb8dd3496bd225",
           "SHA carry");
    return 0;
  }
  for (auto profile : {light, general, development}) {
    for (auto dim : {&Limits::file, &Limits::member, &Limits::total, &Limits::count, &Limits::manifest,
                     &Limits::index, &Limits::path, &Limits::depth}) {
      auto used = profile;
      --(used.*dim);
      enforce(used, profile);
      ++(used.*dim);
      enforce(used, profile);
      ++(used.*dim);
      rejects(Code::LimitExceeded, [&] { enforce(used, profile); });
    }
  }
  fs::path root = argv[1];
  expect(picosha2::hash256_hex_string(std::string("abc")) ==
             "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
         "SHA abc");
  Hash a{};
  for (size_t i = 0; i < a.size(); ++i)
    a[i] = static_cast<unsigned char>(i);
  Hash b = a, c = a;
  for (int round = 0; round < 1000; ++round) {
    picosha2::hash256_one_by_one sha;
    for (auto &value : {a, b, c})
      sha.process(value.begin(), value.end());
    a = b;
    b = c;
    c = finish(sha);
  }
  expect(hex(c) == "0d0a4b6dc0ba9a5e7089a00eb0042f465641fa860944bcb074a88d76e8df7893", "SHA Monte Carlo");
  // RFC 8032 section 7.1, TEST 1, empty message. No private material.
  auto decode = [](std::string_view s) {
    std::vector<unsigned char> out(s.size() / 2);
    expect(sodium_hex2bin(out.data(), out.size(), s.data(), s.size(), nullptr, nullptr, nullptr) == 0, "hex");
    return out;
  };
  expect(sodium_init() >= 0, "sodium");
  auto pub = decode("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
  auto sig = decode("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
                    "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
  expect(crypto_sign_verify_detached(sig.data(), pub.data(), 0, pub.data()) == 0, "RFC8032");
  expect(crypto_sign_verify_detached(sig.data(), pub.data(), 1, pub.data()) != 0, "wrong message");
  Sample sample{
      fs::current_path() /
      ("isep-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp")};
  auto g0 = load(root / "G0.isep"), g1 = load(root / "G1.isep"), g2 = load(root / "G2.isep");
  constexpr const char *golden[] = {"07764f8b43d95c3c9b38fab6af48d76d039a90943622a5b069b346fee7e3e23c",
                                    "a65c124a40dbf2a47391197c21ec718967298a8a774060c0040cf73ea2a4e0a1",
                                    "a97586cf4610e3c78dde47fc6254d04e155ee3997e7d5b23033ed8136a8a30ff",
                                    "280232f073b2762e7c0fddef6880b52cbb91ea2e7f68f08d5a984d92ffb90962",
                                    "b752bd860f577d4541894fae016d83ac1fa1c6c44a549f53c620d495f4483657",
                                    "4c394ab80c5e0597fa90676d53ebae48fe43f5f74c736e1e5eafa62b2c79651a",
                                    "f1af56f6f71795e0eb5527da2986d8a8c6ee364fa05019fcae9b22abea47c342",
                                    "9af94d5bf7647f8640b87e7cbe2558cbcd9874f7bfc0c72b88ef7a39becf1ef9",
                                    "51c3b7ccf1116d701225ba779f177fc98ddb00aab07932dbf372644862066576"};
  for (size_t i = 0; i < std::size(golden); ++i)
    expect(picosha2::hash256_hex_string(load(root / ("G" + std::to_string(i) + ".isep"))) == golden[i],
           "golden hash");
  auto doc = Json::parse(g0.substr(192, 2049));
  for (int n = 0; n < 5; ++n) {
    Reader r(root / ("G" + std::to_string(n) + ".isep"));
    expect(r.members().size() == 4 && r.inspection().signer.empty() == (n == 0), "signature status");
    r.verifyAll();
    expect(r.read(1).empty(), "empty");
    auto bytes = r.read(3);
    expect(std::string(bytes.begin(), bytes.end()) == g0.substr(3872), "decoded widget");
    rejects(Code::InvalidFormat, [&] { r.read(4); });
  }
  auto readOffset = [](std::string_view raw, size_t start) {
    uint64_t value = 0;
    for (size_t i = 0; i < 8; ++i)
      value |= uint64_t(static_cast<unsigned char>(raw.at(start + i))) << (8 * i);
    return value;
  };
  auto catalog = [&](const std::string &raw, std::string hash) {
    auto manifest = raw.substr(readOffset(raw, 32), readOffset(raw, 40));
    auto fields = Json::parse(manifest);
    return CatalogArtifact{raw.size(), std::move(hash),
                           picosha2::hash256_hex_string(manifest),
                           fields.at("publisher").at("id"), fields.at("id"), fields.at("version")};
  };
  const auto expected = catalog(g1, golden[1]);
  Reader(root / "G1.isep", {}, {}, expected).verifyAll();
  for (auto maximum : {light.file, general.file, development.file}) {
    auto bound = expected;
    bound.authorizedMaximum = maximum;
    bound.length = maximum;
    checkCatalogSize(bound);
    expect(checkedCatalogBytes(maximum - 7, 7, maximum) == maximum, "64-bit catalog counter");
    rejects(Code::IntegrityFailure, [&] { checkedCatalogBytes(maximum - 7, 8, maximum); });
    bound.length++;
    rejects(Code::LimitExceeded, [&] { checkCatalogSize(bound); });
  }
  auto runStream = [&](std::string input, bool cancelled = false) {
    std::string output;
    verifyCatalogStream(expected, [&](const CatalogSink &sink) {
      const auto data = std::span(reinterpret_cast<const unsigned char *>(input.data()), input.size());
      sink(data.first(200));
      sink(data.subspan(200));
    }, [&](Bytes block) {
      output.append(reinterpret_cast<const char *>(block.data()), block.size());
    }, [&] { return cancelled; });
    expect(output == g1, "Catalog stream output");
  };
  runStream(g1);
  {
    auto large = expected;
    large.length = 17 * MiB;
    large.sha256 = "22427fd5e24f1989afefbda75c8daf74aa02a1d4b2ba47dae755b275d35da5cf";
    size_t writeCalls = 0;
    verifyCatalogStream(large, [&](const CatalogSink &sink) {
      const std::vector<unsigned char> reusable(256 * 1024);
      for (int i = 0; i != 68; ++i)
        sink(reusable);
    }, [&](Bytes block) {
      expect(block.size() == 256 * 1024, "Bounded streaming chunk");
      ++writeCalls;
    }, [] { return false; });
    expect(writeCalls == 68, "Streamed 17 MiB with a reusable block");
  }
  rejects(Code::IntegrityFailure, [&] { runStream(g1.substr(0, g1.size() - 1)); });
  rejects(Code::IntegrityFailure, [&] { runStream(g1 + 'x'); });
  auto alteredDownload = g1;
  alteredDownload.back() ^= 1;
  rejects(Code::IntegrityFailure, [&] { runStream(alteredDownload); });
  rejects(Code::Cancelled, [&] { runStream(g1, true); });
  rejects(Code::IoFailure, [&] {
    verifyCatalogStream(expected, [&](const CatalogSink &sink) {
      sink({reinterpret_cast<const unsigned char *>(g1.data()), g1.size()});
    }, [](Bytes) { throw Error(Code::IoFailure, "Simulated staging write failure"); }, [] { return false; });
  });
  for (auto field : {&CatalogArtifact::sha256, &CatalogArtifact::manifestSha256,
                     &CatalogArtifact::publisherId, &CatalogArtifact::packageId, &CatalogArtifact::version}) {
    auto wrong = expected;
    (wrong.*field).front() = '~';
    rejects(Code::IntegrityFailure, [&] { Reader(root / "G1.isep", {}, {}, wrong); });
  }
  for (auto length : {expected.length - 1, expected.length + 1}) {
    auto wrong = expected;
    wrong.length = length;
    rejects(Code::IntegrityFailure, [&] { Reader(root / "G1.isep", {}, {}, wrong); });
  }
  rejects(Code::UntrustedPublisher, [&] {
    Reader(root / "G0.isep", {}, {}, catalog(g0, golden[0]));
  });
  Policy catalogRevoked;
  catalogRevoked.revokedKeys.insert(Reader(root / "G1.isep").inspection().signer);
  rejects(Code::Revoked, [&] { Reader(root / "G1.isep", catalogRevoked, {}, expected); });
  auto damagedSignature = g1;
  damagedSignature.at(readOffset(g1, 64) + 32) ^= 1;
  // A fresh transport hash cannot authorize tampered package bytes.
  {
    std::ofstream out(sample.path, std::ios::binary);
    out.write(damagedSignature.data(), damagedSignature.size());
    if (!out)
      throw std::runtime_error("Cannot write signed fixture mutation");
  }
  auto matchingDamaged = catalog(damagedSignature, picosha2::hash256_hex_string(damagedSignature));
  rejects(Code::IntegrityFailure, [&] {
    Reader(sample.path, {}, {}, matchingDamaged).verifyAll();
  });
  std::stop_source catalogStop;
  catalogStop.request_stop();
  rejects(Code::Cancelled, [&] { Reader(root / "G1.isep", {}, catalogStop.get_token(), expected); });
  Policy host;
  host.studioRange = [](auto) { return true; };
  Reader(root / "G7.isep").verifyAll();
  rejects(Code::Revoked, [&] { Reader bad(root / "G8.isep"); });
  Policy rotation;
  rotation.lastSequence = 1;
  rotation.lastProofHash = "827a85c7b794b9213c9d5e6b77fa6deed7c98f472a3e937ca9fe40ba9490de22";
  Reader(root / "G6.isep", rotation).verifyAll();
  rejects(Code::IntegrityFailure, [&] { Reader(root / "G1.isep", rotation); });
  rotation.lastProofHash[0] = 'a';
  rejects(Code::IntegrityFailure, [&] { Reader(root / "G6.isep", rotation); });
  Reader compound(root / "G5.isep", host);
  compound.verifyAll();
  compound.inspection().checkHost();
  rejects(Code::UnsupportedVariant,
          [&] { compound.inspection().checkHost(std::array<std::string, 1>{"secondary"}); });
  for (size_t len = 0; len < 192; ++len)
    rejects(Code::InvalidFormat, [&] { sample.open(g0.substr(0, len)); });
  for (auto offset : {24, 32, 40, 48, 56, 64, 72, 80, 88, 96}) {
    auto data = g0;
    put(data, offset, UINT64_MAX);
    rejects(Code::InvalidFormat, [&] { sample.open(data); });
  }
  for (auto offset : {8, 16, 20, 22, 176}) {
    auto data = g0;
    data[offset] = 2;
    rejects(Code::UnsupportedFormat, [&] { sample.open(data); });
  }
  for (auto offset : {112, 144, 2728, 2760}) {
    auto data = g1;
    data[offset] ^= 1;
    rejects(Code::IntegrityFailure, [&] { sample.open(data); });
  }
  auto future = g0;
  future[10] = 1;
  rejects(Code::InvalidManifest, [&] { sample.open(future); });
  auto j = doc;
  j["format"]["minor"] = 1;
  auto futureData = manifest(future, j);
  sample.open(futureData).verifyAll();
  j["extensions"] = {{"org.example.badge", "new"}};
  j["contributions"][0]["extensions"] = {{"org.example.badge", "different"}};
  auto opaque = manifest(future, j);
  expect(sample.open(opaque).inspection().manifest == opaque.substr(192, 2049), "opaque fields");
  auto invalid = j;
  invalid["badge"] = "new";
  rejects(Code::InvalidManifest, [&] { sample.open(manifest(future, invalid)); });
  invalid = j;
  invalid["dependencies"]["badge"] = true;
  rejects(Code::InvalidManifest, [&] { sample.open(manifest(future, invalid)); });
  invalid = j;
  invalid.erase("permissions");
  rejects(Code::InvalidManifest, [&] { sample.open(manifest(future, invalid)); });
  Policy p;
  p.hostFeatures.insert("org.example.badge");
  p.criticalExtension = [](auto publisher, auto scope, auto key) {
    return publisher.starts_with("dev-") && scope.empty() && key == "org.example.badge";
  };
  auto g4 = load(root / "G4.isep");
  rejects(Code::InvalidManifest, [&] { sample.open(g4, p); });
  sample.open(opaque, p).verifyAll(); // Unsigned data cannot claim the authenticated namespace.
  g4[g4.find("badge")] = 'c';
  rejects(Code::IntegrityFailure, [&] { sample.open(g4); });
  refresh(g4);
  rejects(Code::IntegrityFailure, [&] { sample.open(g4); });
  j["format"]["requiredFeatures"] = {"org.example.badge"};
  j["contributions"][0].erase("extensions");
  rejects(Code::UnsupportedFormat, [&] { sample.open(manifest(future, j), p); });
  p.readerFeatures.insert("org.example.badge");
  p.validateFeature = [](auto name, auto raw) {
    return name == "org.example.badge" && Json::parse(raw).contains("extensions");
  };
  sample.open(manifest(future, j), p).verifyAll();
  j.erase("extensions");
  rejects(Code::InvalidManifest, [&] { sample.open(manifest(future, j), p); });
  j = doc;
  j["compatibility"]["requiredFeatures"] = {"missing"};
  j["contributions"][0]["requirements"]["features"] = {"missing"};
  j["contributions"][0]["optional"] = true;
  j["capabilities"] = {"offered"};
  p.studioRange = [](auto) { return false; };
  auto report = sample.open(manifest(g0, j), p).inspection();
  expect(report.missingHost.size() == 2 && report.unavailableContributions.size() == 1, "scope");
  rejects(Code::UnsupportedVariant, [&] { report.checkHost(); });
  p.studioRange = [](auto) { return true; };
  j["compatibility"]["requiredFeatures"] = Json::array();
  report = sample.open(manifest(g0, j), p).inspection();
  report.checkHost();
  rejects(Code::UnsupportedVariant, [&] { report.checkHost(std::array<std::string, 1>{"demo"}); });
  j["contributions"][0]["optional"] = false;
  rejects(Code::UnsupportedVariant, [&] { sample.open(manifest(g0, j), p).inspection().checkHost(); });
  auto corrupt = opaque;
  corrupt[corrupt.find("badge")] = 'c';
  rejects(Code::IntegrityFailure, [&] { sample.open(corrupt); });
  auto signedDoc = Json::parse(g1.substr(192, 2049));
  signedDoc["extensions"] = {{"org.example.badge", "new"}};
  rejects(Code::IntegrityFailure, [&] { sample.open(manifest(g1, signedDoc)); });
  Policy revoked;
  revoked.revokedKeys.insert(signedDoc["publisher"]["signingKey"].get<std::string>());
  rejects(Code::Revoked, [&] { sample.open(g1, revoked); });
  for (auto text : {"\"architectures\":[\"any\"]", "\"z\":1", "\"architectures\":null"}) {
    rejects(Code::InvalidManifest, [&] { sample.open(manifest(g0, doc, text)); });
  }
  for (auto name : {"../go.png", "CON.x.png", "logo.////", "EMPTY.BIN"}) {
    auto data = g0;
    data.replace(2709, 9, name);
    refresh(data);
    rejects(Code::UnsafePath, [&] { sample.open(data); });
  }
  for (auto offset : {2241, 2257, 2353, 2473, 2681}) {
    auto data = g0;
    data[offset] ^= 1;
    refresh(data);
    rejects(offset == 2681 ? Code::UnsupportedFormat : Code::InvalidFormat, [&] { sample.open(data); });
  }
  for (auto offset : {2728, 3804, 4081}) {
    auto data = g0;
    data[offset] ^= 1;
    auto r = sample.open(data);
    r.verify(std::array<size_t, 1>{1});
    rejects(Code::IntegrityFailure, [&] { r.verifyAll(); });
  }
  for (auto offset : {3968, 3972, 3973}) {
    auto data = g2;
    data[offset] ^= 1;
    rejects(Code::InvalidFormat, [&] { sample.open(data).verifyAll(); });
  }
  for (auto n : {0, 1}) {
    auto data = g0;
    data[10] = char(n);
    j = doc;
    j["format"]["minor"] = n;
    j["authors"][0]["contact"] = false;
    rejects(Code::InvalidManifest, [&] { sample.open(manifest(data, j)); });
    j = doc;
    j["format"]["minor"] = n;
    j["badge"] = "new";
    rejects(Code::InvalidManifest, [&] { sample.open(manifest(data, j)); });
  }
  auto rawExtra = [&](std::string value) {
    auto data = g0;
    auto raw = data.substr(192, 2049);
    auto field = ",\"extensions\":{\"org.example.badge\":" + value + "}";
    raw.erase(raw.find("\"description\":\"") + 15, field.size());
    raw.insert(raw.find(",\"fileSets\""), field);
    data.replace(192, 2049, raw);
    refresh(data);
    return data;
  };
  sample.open(rawExtra(R"({"permissions":["native.execute"],"x":1e-7})"), p).inspection().checkHost();
  for (auto v : {"5e-324", "-5e-324", "0.000001", "333333333.3333333", "9007199254740991",
                 "-9007199254740991", "1e-27"})
    sample.open(rawExtra(v)).verifyAll();
  std::string astral = "\xf0\x9f\x98\x80", bmp = "\xee\x80\x80";
  auto ordered = [](std::string a, std::string b) { return "{\"" + a + "\":1,\"" + b + "\":2}"; };
  sample.open(rawExtra(ordered(astral, bmp))).verifyAll();
  rejects(Code::InvalidManifest, [&] { sample.open(rawExtra(ordered(bmp, astral))); });
  for (auto v : {"1e-07", "-0", "1.0", "9007199254740992", "null", "\"\xff\"", "1,\"org.example.badge\":1",
                 R"({"x":1,"x":2})", R"({"b":1,"a":2})"})
    rejects(Code::InvalidManifest, [&] { sample.open(rawExtra(v)); });
  rejects(Code::LimitExceeded,
          [&] { sample.open(rawExtra(std::string(33, '[') + "0" + std::string(33, ']'))); });
  auto major = g0.substr(0, 10);
  major[8] = 2;
  rejects(Code::UnsupportedFormat, [&] { sample.open(major); });
  for (auto at : {0, 24, 104}) {
    auto data = g0;
    data[at] ^= 1;
    rejects(Code::InvalidFormat, [&] { sample.open(data); });
  }
  for (auto offset : {2241 + 40, 2353 + 72}) {
    auto data = g0;
    data[offset] ^= 1;
    refresh(data);
    rejects(Code::IntegrityFailure, [&] { sample.open(data); });
  }
  auto badFrame = load(root / "G3.isep");
  badFrame.back() ^= 1;
  rejects(Code::InvalidFormat, [&] { sample.open(badFrame).verifyAll(); });
  for (auto ver : {"latest", "1.0", "1.0.0-01", "01.1.2", "1.0.0+"}) {
    j = doc;
    j["version"] = ver;
    rejects(Code::InvalidManifest, [&] { sample.open(manifest(g0, j)); });
  }
  j = doc;
  j["compatibility"]["studio"] = {
      {"min", "2.0.0-alpha"}, {"minInclusive", true}, {"max", "2.0.0"}, {"maxInclusive", false}};
  sample.open(manifest(g0, j)).verifyAll();
  j["compatibility"]["studio"]["min"] = "2.0.0";
  rejects(Code::InvalidManifest, [&] { sample.open(manifest(g0, j)); });
  j = doc;
  j["fileSets"][1]["ranges"] = {{0, 1}};
  rejects(Code::InvalidManifest, [&] { sample.open(manifest(g0, j)); });
  j = doc;
  j["permissions"] =
      Json::array({{{"id", "new"}, {"purpose", "test"}, {"scope", "profile"}, {"required", true}}});
  rejects(Code::UnsupportedVariant, [&] { sample.open(manifest(g0, j), p).inspection().checkHost(); });
  // Exercise the decoder independently of signature failures by mutating the unsigned sample.
  auto compressed = [&](std::string frame, uint64_t plain = 210) {
    auto data = g0.substr(0, 3872) + frame;
    put(data, 24, data.size());
    put(data, 88, data.size() - 2728);
    put(data, 104, 1144 + plain);
    put(data, 2577 + 12, 1, 2);
    put(data, 2577 + 24, frame.size());
    put(data, 2577 + 32, plain);
    picosha2::hash256(frame.begin(), frame.end(), data.begin() + 2617, data.begin() + 2649);
    refresh(data);
    return data;
  };
  auto frame = g2.substr(3968);
  sample.open(compressed(frame)).verifyAll();
  for (auto broken : {frame + frame, frame + "x", frame.substr(0, frame.size() - 1)}) {
    rejects(Code::InvalidFormat, [&] { sample.open(compressed(broken)).verifyAll(); });
  }
  for (int flags : {0, 1, 2, 3}) {
    auto broken = frame;
    broken[4] = flags ? char(32 + flags) : 0;
    rejects(Code::InvalidFormat, [&] { sample.open(compressed(broken)).verifyAll(); });
  }
  // RFC 8878 non-single segment, 4-byte content size and explicit window descriptor.
  auto window = frame.substr(0, 4) + std::string("\x80\x70\xd2\0\0\0", 6) + frame.substr(6);
  sample.open(compressed(window)).verifyAll();
  window[5] = 0x71;
  rejects(Code::LimitExceeded, [&] { sample.open(compressed(window)).verifyAll(); });
  auto skippable = frame;
  put(skippable, 0, 0x184d2a50, 4);
  rejects(Code::InvalidFormat, [&] { sample.open(compressed(skippable)).verifyAll(); });
  sample.open(compressed(frame, 200 * frame.size()));
  rejects(Code::LimitExceeded, [&] { sample.open(compressed(frame, 200 * frame.size() + 1)); });
  auto invalidDescriptor = g0;
  invalidDescriptor.replace(3872 + 2, 6, "extraX");
  for (auto dest : {2617, 2649})
    picosha2::hash256(invalidDescriptor.begin() + 3872, invalidDescriptor.end(),
                      invalidDescriptor.begin() + dest, invalidDescriptor.begin() + dest + 32);
  refresh(invalidDescriptor);
  rejects(Code::InvalidManifest, [&] { sample.open(invalidDescriptor).read(3); });
  auto altered = sample.open(g0);
  {
    std::ofstream append(sample.path, std::ios::binary | std::ios::app);
    append.put('x');
  }
  rejects(Code::IntegrityFailure, [&] { altered.verifyAll(); });
#ifdef __linux__
  // Sparse local test file. Skip the unverified large member and read the original PNG past 4 GiB.
  {
    constexpr uint64_t gap = uint64_t(1) << 32;
    auto large = g0;
    for (auto [pos, n] : {std::pair{24, 4082},
                          {88, 1354},
                          {104, 1354},
                          {2353 + 24, 0},
                          {2353 + 32, 0},
                          {2465 + 16, 3804},
                          {2577 + 16, 3872}})
      put(large, pos, gap + n);
    j = doc;
    j["type"] = "sdk";
    j["contributions"][0]["type"] = "sdk";
    j["fileSets"][1]["role"] = "header";
    large = manifest(large, j);
    std::ofstream sparse(sample.path, std::ios::binary);
    sparse.write(large.data(), 3804);
    sparse.seekp(gap + 3804);
    sparse.write(large.data() + 3804, 278);
    sparse.close();
    expect(sparse.good(), "sparse file");
    rejects(Code::LimitExceeded, [&] { Reader reader(sample.path); });
    Policy dev;
    dev.allowDevelopment = true;
    Reader reader(sample.path, dev);
    auto png = reader.read(2);
    expect(std::string(png.begin(), png.end()) == g0.substr(3804, 68), "64-bit seek");
    rejects(Code::LimitExceeded, [&] { reader.read(1); });
  }
#endif
  auto malformed = g0;
  put(malformed, 2241 + 12, 2, 2);
  refresh(malformed);
  rejects(Code::UnsupportedFormat, [&] { sample.open(malformed); });
  std::stop_source cancelled;
  cancelled.request_stop();
  rejects(Code::Cancelled, [&] { Reader r(root / "G0.isep", {}, cancelled.get_token()); });
  Reader r(root / "G0.isep");
  rejects(Code::Cancelled, [&] { r.verifyAll(cancelled.get_token()); });
  std::cout << cases << " checks passed\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "After " << cases << " checks: " << e.what() << '\n';
  return 1;
}

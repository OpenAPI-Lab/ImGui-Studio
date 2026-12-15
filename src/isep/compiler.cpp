#include "compiler.hpp"
#include "image.hpp"
#include <fstream>
#include <mutex>
#include <zstd.h>
#ifdef _WIN32
#include <windows.h>
#endif

namespace ImGuiStudio::Isep {
namespace {
namespace fs = std::filesystem;
constexpr size_t blockSize = 256 * 1024;
std::mutex assembly;

void io(bool ok) {
  check(ok, Code::IoFailure, "Compiler file operation failed");
}
void schema(bool ok, const char *message) {
  check(ok, Code::InvalidManifest, message);
}

struct Scratch {
  fs::path directory;
  explicit Scratch(const fs::path &output) : directory(output) {
    directory += ".isep-work";
    io(fs::create_directory(directory));
  }
  ~Scratch() {
    std::error_code ignored;
    for (auto name : {"payload", "trial", "artifact"})
      fs::remove(directory / name, ignored);
    fs::remove(directory, ignored);
  }
};

fs::path source(const fs::path &root, const std::string &relative) {
  fs::path path = utf8Path(relative);
  check(!path.empty() && !path.has_root_path(), Code::UnsafePath,
        "Expected a relative source path");
  auto cursor = root;
  for (const auto &part : path) {
    check(part != "." && part != ".." && !part.empty(), Code::UnsafePath,
          "Unsafe source path");
    cursor /= part;
    auto status = fs::symlink_status(cursor);
    check(!fs::is_symlink(status), Code::UnsafePath, "Linked input path");
    auto actual = fs::canonical(cursor);
    check(actual == cursor, Code::UnsafePath, "Redirected input path");
  }
  io(fs::is_regular_file(cursor));
  return cursor;
}
std::ifstream input(const fs::path &path) {
  std::ifstream file(path, std::ios::binary);
  io(file.is_open());
  return file;
}
std::ofstream output(const fs::path &path) {
  std::ofstream file(path, std::ios::binary);
  io(file.is_open());
  return file;
}
void write(std::ostream &file, Bytes data) {
  if (!data.empty())
    file.write(reinterpret_cast<const char *>(data.data()), data.size());
  io(bool(file));
}
Bytes asBytes(std::string_view s) {
  return {reinterpret_cast<const unsigned char *>(s.data()), s.size()};
}
void append(std::string &data, U64 value, int width = 8) {
  for (int i = 0; i < width; ++i)
    data.push_back(static_cast<char>(value >> (i * 8)));
}
template <class Receive>
Hash stream(std::istream &file, U64 size, std::stop_token stop,
            Receive receive) {
  std::vector<unsigned char> buffer(blockSize);
  picosha2::hash256_one_by_one sha;
  while (size) {
    poll(stop);
    auto count = std::min<U64>(size, buffer.size());
    file.read(reinterpret_cast<char *>(buffer.data()), count);
    io(file.gcount() == static_cast<std::streamsize>(count));
    sha.process(buffer.begin(), buffer.begin() + count);
    receive(Bytes(buffer).first(count));
    size -= count;
  }
  io(file.peek() == EOF && !file.bad());
  return finish(sha);
}
struct Entry {
  std::string path, group;
  U64 plain = 0, stored = 0;
  unsigned codec = 0;
  Hash plainHash{}, storedHash{};
};
void member(Entry &entry, const fs::path &path, const fs::path &trialPath,
            std::ostream &spool, bool compress, U64 budget,
            U64 maxMember, std::stop_token stop) {
  entry.plain = fs::file_size(path);
  quota("input member", entry.plain, maxMember);
  quota("free spool space", entry.plain, budget);
  auto file = input(path);
  if (compress && entry.plain) {
    std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> ctx(ZSTD_createCCtx(),
                                                             ZSTD_freeCCtx);
    limit(bool(ctx));
    auto zcheck = [](size_t result) {
      check(!ZSTD_isError(result), Code::IoFailure, "Zstd encode failed");
    };
    for (auto [key, value] : {std::pair{ZSTD_c_compressionLevel, 3},
                              {ZSTD_c_windowLog, 24},
                              {ZSTD_c_checksumFlag, 1},
                              {ZSTD_c_contentSizeFlag, 1},
                              {ZSTD_c_nbWorkers, 0}})
      zcheck(ZSTD_CCtx_setParameter(ctx.get(), key, value));
    zcheck(ZSTD_CCtx_setPledgedSrcSize(ctx.get(), entry.plain));
    auto trial = output(trialPath);
    std::vector<unsigned char> encoded(blockSize);
    bool candidate = true;
    U64 encodedSize = 0;
    auto encode = [&](Bytes raw, ZSTD_EndDirective mode) {
      ZSTD_inBuffer from{raw.data(), raw.size(), 0};
      size_t pending;
      do {
        poll(stop);
        ZSTD_outBuffer to{encoded.data(), encoded.size(), 0};
        pending = ZSTD_compressStream2(ctx.get(), &to, &from, mode);
        zcheck(pending);
        if (to.pos >= entry.plain - encodedSize) {
          candidate = false;
          return;
        }
        encodedSize += to.pos;
        write(trial, Bytes(encoded).first(to.pos));
      } while (from.pos < from.size || (mode == ZSTD_e_end && pending));
    };
    entry.plainHash = stream(file, entry.plain, stop, [&](Bytes chunk) {
      if (candidate)
        encode(chunk, ZSTD_e_continue);
    });
    if (candidate)
      encode({}, ZSTD_e_end);
    trial.close();
    io(bool(trial));
    if (candidate && encodedSize && entry.plain <= 200 * encodedSize) {
      auto packed = input(trialPath);
      entry.stored = encodedSize;
      entry.codec = 1;
      entry.storedHash = stream(packed, encodedSize, stop,
                                [&](Bytes chunk) { write(spool, chunk); });
      return;
    }
    file.clear();
    file.seekg(0);
    io(bool(file));
    auto again = stream(file, entry.plain, stop,
                        [&](Bytes chunk) { write(spool, chunk); });
    check(again == entry.plainHash, Code::IntegrityFailure,
          "Input changed between passes");
  } else {
    entry.plainHash = stream(file, entry.plain, stop,
                             [&](Bytes chunk) { write(spool, chunk); });
  }
  entry.stored = entry.plain;
  entry.storedHash = entry.plainHash;
}
void preserve(const Json &old, const Json &next) {
  schema(old.at("publisher").at("id") == next.at("publisher").at("id") &&
             old.at("id") == next.at("id") &&
             compareVersions(next.at("version").get<std::string>(),
                             old.at("version").get<std::string>()) > 0,
         "Reedition requires the same identity and a higher package version");
  check(old.at("format").at("minor") == next.at("format").at("minor"),
        Code::UnsupportedFormat, "Reedition cannot change the original minor");
  auto exact = [](const Json &a, const Json &b, const char *name) {
    if (a.contains(name))
      schema(b.contains(name) && b.at(name) == a.at(name),
             "Reedition loses opaque data or requirements");
  };
  exact(old, next, "extensions");
  exact(old.at("format"), next.at("format"), "requiredFeatures");
  exact(old.at("compatibility"), next.at("compatibility"), "requiredFeatures");
  const auto previousProofs =
      old.at("publisher").value("proofs", Json::array());
  const auto newProofs = next.at("publisher").value("proofs", Json::array());
  schema(previousProofs.is_array() && newProofs.is_array() &&
             newProofs.size() >= previousProofs.size() &&
             std::equal(previousProofs.begin(), previousProofs.end(),
                        newProofs.begin()),
         "Reedition loses authenticated publisher history");
  for (const auto &c : old.at("contributions")) {
    if (!c.contains("extensions") &&
        c.at("requirements").at("features").empty())
      continue;
    auto found =
        std::ranges::find_if(next.at("contributions"), [&](const auto &n) {
          return n.at("id") == c.at("id");
        });
    schema(found != next.at("contributions").end(),
           "Reedition loses a contribution with requirements or opaque data");
    exact(c, *found, "extensions");
    exact(c.at("requirements"), found->at("requirements"), "features");
  }
}
void sortManifest(Json &m) {
  auto sortField = [](Json &o, const char *key) {
    auto &a = o.at(key);
    schema(a.is_array(), "Expected an authoring array");
    std::sort(a.begin(), a.end());
  };
  for (auto key : {"capabilities", "platforms", "architectures"})
    sortField(m, key);
  sortField(m.at("format"), "requiredFeatures");
  sortField(m.at("compatibility"), "requiredFeatures");
  for (auto key : {"contributions", "variants", "fileSets"}) {
    auto &a = m.at(key);
    schema(a.is_array(), "Expected an authoring array");
    for (auto &item : a)
      schema(item.at("id").is_string(), "Expected an identifier");
    std::sort(a.begin(), a.end(), [](const auto &l, const auto &r) {
      return l.at("id") < r.at("id");
    });
  }
  for (auto &c : m.at("contributions")) {
    for (auto key : {"capabilities", "fileSetIds", "variantIds"})
      sortField(c, key);
    for (auto key : {"features", "platforms", "architectures"})
      sortField(c.at("requirements"), key);
  }
  for (auto &v : m.at("variants"))
    sortField(v, "fileSetIds");
}
} // namespace

std::string readAuthoring(const fs::path &path, U64 max) {
  io(fs::is_regular_file(fs::symlink_status(path)));
  auto size = fs::file_size(path);
  quota("authoring input", size, max);
  std::string data;
  data.reserve(size);
  auto file = input(path);
  stream(file, size, {}, [&](Bytes part) {
    data.append(reinterpret_cast<const char *>(part.data()), part.size());
  });
  return data;
}
Json canonicalInput(const fs::path &path) {
  return Json::parse(canonicalAuthoring(readAuthoring(path)));
}

Json assemble(const Json &recipe, const fs::path &sourceRoot,
              const fs::path &destination, const Policy &policy,
              const Signer *signer, std::stop_token stop, bool publish) {
  std::unique_lock guard(assembly, std::try_to_lock);
  check(guard.owns_lock(), Code::LimitExceeded,
        "An authoring job is already running");
  poll(stop);
  auto root = fs::canonical(sourceRoot);
  auto dest = fs::absolute(destination);
  const auto &budget = policy.allowDevelopment ? development : general;
  const auto spoolLimit = std::max<U64>(24 * 1024 * MiB, 2 * (budget.file + budget.member));
  io(!fs::exists(fs::symlink_status(dest)));
  schema(recipe.at("redistributionReviewed") == true,
         "Redistribution review is required");
  auto m = recipe.at("manifest");
  schema(m.at("format").at("major") == 1 && m.at("format").at("minor") == 0,
         "Extension Compiler emits ISEP 1.0");
  for (const auto &c : m.at("contributions"))
    check(c.at("activation").at("mode") == "data" ||
              c.at("activation").at("mode") == "host-recipe" ||
              (signer && (c.at("activation").at("mode") == "build-input" ||
                          c.at("activation").at("mode") == "external-tool")) ||
              (signer && (c.at("type") == "widget" || c.at("type") == "extension") &&
               c.at("activation").at("mode") == "sdk-module"),
          Code::UnsupportedVariant, "Expected data or a signed native or build contribution");
  for (const auto &v : m.at("variants"))
    check(v.at("role") == "data" || bool(signer),
          Code::UnsupportedVariant, "Native modules require signing");
  sortManifest(m);
  if (signer)
    m.at("publisher")["signingKey"] = hex(digest(signer->key));
  else
    schema(!m.at("publisher").contains("signingKey") &&
               !m.at("publisher").contains("proofs"),
           "Signed publisher metadata requires a signer");
  if (recipe.contains("base")) {
    Reader base(source(root, recipe.at("base").get<std::string>()), policy,
                stop);
    base.verifyAll(stop);
    schema(base.inspection().signer.empty() || signer,
           "A signed package requires a new signature");
    preserve(Json::parse(base.inspection().manifest), m);
  }

  std::map<std::string, std::pair<fs::path, std::string>> sources;
  std::map<std::string, Json *> groups;
  for (auto &group : m.at("fileSets")) {
    const auto role = group.at("role").get<std::string>();
    check(role == "common" || role == "descriptor" || role == "asset" ||
              role == "source" || role == "header" ||
              (signer && (role == "module" || role == "library" || role == "runtime" || role == "executable")),
          Code::UnsupportedVariant,
          "Unsupported declarative authoring file role");
    schema(groups.emplace(group.at("id").get<std::string>(), &group).second,
           "Duplicate file group");
    group["ranges"] = Json::array();
  }
  const auto &files = recipe.at("files");
  schema(files.is_array() && !files.empty(),
         "Expected explicit file assignments");
  quota("entries", files.size(), budget.count);
  for (const auto &f : files) {
    auto path = f.at("path").get<std::string>();
    quota("archive path", path.size(), budget.path);
    auto group = f.at("group").get<std::string>();
    schema(groups.contains(group), "Unknown file group");
    schema(
        sources
            .emplace(path, std::make_pair(
                               source(root, f.at("source").get<std::string>()),
                               group))
            .second,
        "Duplicate archive path");
  }
  U64 ordinal = 0;
  for (const auto &[path, assignment] : sources) {
    auto &ranges = groups.at(assignment.second)->at("ranges");
    if (!ranges.empty() &&
        ranges.back()[0].get<U64>() + ranges.back()[1].get<U64>() == ordinal) {
      ranges.back()[1] = ranges.back()[1].get<U64>() + 1;
    } else
      ranges.push_back(Json::array({ordinal, 1}));
    ++ordinal;
  }
  auto compression = recipe.value("compression", std::string("zstd"));
  schema(compression == "store" || compression == "zstd",
         "Unknown compression policy");

  Scratch scratch(dest);
  const auto trial = scratch.directory / "trial";
  auto payload = scratch.directory / "payload";
  auto spool = output(payload);
  std::vector<Entry> entries;
  U64 stored = 0, plain = 0, indexSize = 112 * sources.size();
  const std::set<std::string> packedExtensions{
      ".png", ".jpg", ".jpeg", ".webp", ".zip", ".gz", ".zst", ".woff2"};
  for (const auto &[path, assignment] : sources) {
    poll(stop);
    Entry entry;
    entry.path = path;
    entry.group = assignment.second;
    auto size = fs::file_size(assignment.first);
    auto space = fs::space(scratch.directory).available;
    quota("input member", size, budget.member);
    quota("spool", 2 * stored + 2 * size, spoolLimit);
    quota("working disk", 2 * size + std::max<U64>(512 * MiB, size / 5), space);
    quota("planned output", plain + size, budget.total);
    member(entry, assignment.first, trial, spool,
           compression == "zstd" &&
               !packedExtensions.contains(fs::path(path).extension().string()),
           std::min<U64>(space, spoolLimit), budget.member, stop);
    stored += entry.stored;
    plain += entry.plain;
    indexSize += path.size();
    entries.push_back(std::move(entry));
  }
  spool.close();
  io(bool(spool));
  quota("index", indexSize, budget.index);
  m["integrity"] = {{"algorithm", "sha256"},
                    {"indexSha256", std::string(64, '0')}};
  auto manifest = canonicalAuthoring(m.dump(), stop);
  auto signingOffset = 192 + manifest.size() + indexSize;
  auto payloadOffset = signingOffset + (signer ? 96 : 0);
  quota("output", payloadOffset + stored, budget.file);
  quota("promotion disk",
        payloadOffset + stored +
            std::max<U64>(512 * MiB, (payloadOffset + stored) / 10),
        fs::space(scratch.directory).available);
  std::string index, pool;
  index.reserve(indexSize);
  auto position = payloadOffset;
  for (const auto &e : entries) {
    append(index, pool.size());
    append(index, e.path.size(), 4);
    append(index, e.codec, 2);
    append(index, 0, 2);
    append(index, position);
    append(index, e.stored);
    append(index, e.plain);
    for (const auto &h : {e.storedHash, e.plainHash})
      index.append(reinterpret_cast<const char *>(h.data()), h.size());
    append(index, 0);
    pool += e.path;
    position += e.stored;
  }
  index += pool;
  m["integrity"]["indexSha256"] = hex(digest(asBytes(index), stop));
  auto finalManifest = canonicalAuthoring(m.dump(), stop);
  schema(finalManifest.size() == manifest.size(),
         "Manifest size changed while binding index");
  std::string header = "ISEP\r\n\x1a\n";
  append(header, 1, 2);
  append(header, 0, 2);
  append(header, 192, 4);
  append(header, signer ? 1 : 0, 4);
  append(header, 1, 2);
  append(header, signer ? 1 : 0, 2);
  for (U64 field : {position, U64(192), U64(finalManifest.size()),
                    192 + U64(finalManifest.size()), indexSize,
                    U64(signingOffset), U64(signer ? 96 : 0),
                    U64(payloadOffset), stored, U64(entries.size()), plain})
    append(header, field);
  for (const auto &h :
       {digest(asBytes(finalManifest), stop), digest(asBytes(index), stop)})
    header.append(reinterpret_cast<const char *>(h.data()), h.size());
  header.append(16, '\0');
  auto temp = scratch.directory / "artifact";
  auto out = output(temp);
  picosha2::hash256_one_by_one artifactHash;
  auto emit = [&](Bytes part) {
    write(out, part);
    artifactHash.process(part.begin(), part.end());
  };
  emit(asBytes(header));
  emit(asBytes(finalManifest));
  emit(asBytes(index));
  if (signer) {
    std::string message = "ImGuiStudio/ISEP/package/v1";
    message.push_back('\0');
    message += header;
    auto signature = signer->sign(asBytes(message));
    emit(signer->key);
    emit(signature);
  }
  auto packed = input(payload);
  stream(packed, stored, stop, emit);
  out.close();
  io(bool(out));
  {
    Reader verification(temp, policy, stop);
    verification.verifyAll(stop);
    inspectModules(m, verification, stop);
  }
  auto manifestHash = hex(digest(asBytes(finalManifest)));
  Json report = {{"sha256", hex(finish(artifactHash))},
                 {"bytes", position},
                 {"entries", entries.size()},
                 {"manifestSha256", manifestHash},
                 {"signer", signer ? hex(digest(signer->key)) : ""},
                 {"compression", compression},
                 {"zstd", "1.6.0"},
                 {"compressionLevel", 3},
                 {"windowLog", 24},
                 {"checksum", true},
                 {"workers", 0}};
  report["inventory"] = Json::array();
  for (const auto &entry : entries)
    report["inventory"].push_back({{"path", entry.path},
                                   {"group", entry.group},
                                   {"plainBytes", entry.plain},
                                   {"storedBytes", entry.stored},
                                   {"plainSha256", hex(entry.plainHash)},
                                   {"storedSha256", hex(entry.storedHash)},
                                   {"codec", entry.codec}});
  if (recipe.contains("resolution")) {
    auto request = recipe.at("resolution");
    schema(request.at("packages").is_array(), "Expected local candidate list");
    request["packages"].push_back({{"draft", true},
                                   {"allowUnsigned", true},
                                   {"channel", "authoring"},
                                   {"origin", "authoring"},
                                   {"manifestSha256", manifestHash}});
    request["channels"].push_back("authoring");
    request["roots"] =
        Json::array({{{"publisherId", m.at("publisher").at("id")},
                      {"id", m.at("id")},
                      {"versionRange", m.at("version")},
                      {"role", "design"}}});
    report["lock"] = resolve(request, root, stop, &temp);
    if (recipe.contains("lock"))
      check(report.at("lock") == recipe.at("lock"), Code::DependencyConflict,
            "Offline resolution changed from supplied lock");
  } else
    schema(!recipe.contains("lock"),
           "A supplied lock requires offline resolution inputs");
  poll(stop);
  if (publish) {
#ifdef _WIN32
    io(MoveFileExW(temp.c_str(), dest.c_str(), MOVEFILE_WRITE_THROUGH) != 0);
#else
    fs::create_hard_link(temp, dest);
#endif
  }
  return report;
}

Json identityRecord(const Json &body, std::span<const Signer> signers) {
  const auto action = body.at("action").get<std::string>();
  schema(
      (action == "rotate-root" && signers.size() == 2) ||
          ((action == "delegate" || action == "revoke") && signers.size() == 1),
      "Incorrect proof signer count");
  std::string message = "ImGuiStudio/ISEP/identity/v1";
  message.push_back('\0');
  message += canonicalAuthoring(body.dump());
  std::map<std::string, std::string> signatures;
  for (const auto &signer : signers)
    schema(
        signatures.emplace(hex(signer.key), hex(signer.sign(asBytes(message))))
            .second,
        "Duplicate proof key");
  if (action == "rotate-root")
    schema(signatures.contains(body.at("publicKey").get<std::string>()),
           "Rotation requires incoming key");
  auto result = Json::array();
  for (const auto &[key, sig] : signatures)
    result.push_back({{"key", key}, {"signature", sig}});
  return {{"body", body}, {"signatures", result}};
}
} // namespace ImGuiStudio::Isep

#pragma once
#include "studio_isep_build.hpp"

namespace ImGuiStudio::Isep {
struct GeneratorOutput {
  std::map<std::string,std::string> files;
  std::string entry, artifact;
};

inline bool generatorFilename(std::string_view name) {
  if (name.empty() || name.size() > 80 || name.front() == '.' || name.back() == '.' ||
      name.starts_with("isep-") || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") != name.npos)
    return false;
  const auto base = name.substr(0,name.find('.'));
  return base != "con" && base != "prn" && base != "aux" && base != "nul" &&
      !(base.size() == 4 && (base.starts_with("com") || base.starts_with("lpt")) &&
        base[3] >= '0' && base[3] <= '9');
}

inline GeneratorOutput parseGeneratorOutput(std::string_view response,bool compiled) {
  check(response.size() <= 512 * 1024 && canonicalAuthoring(response) == response,
        Code::InvalidManifest,"Invalid canonical generator response");
  const auto json = Json::parse(response);
  check(json.is_object() && json.size() == (compiled ? 4 : 3) && json.value("protocol",Json()) == 1 &&
            json.value("entry",Json()).is_string() && json.value("files",Json()).is_array() &&
            (!compiled || json.value("artifact",Json()).is_string()),
        Code::InvalidManifest,"Invalid generator response schema");
  GeneratorOutput result;
  result.entry = json.at("entry");
  if (compiled) result.artifact = json.at("artifact");
  const auto &files = json.at("files");
  check(!files.empty() && files.size() <= 32,Code::LimitExceeded,"Generator must return 1 to 32 files");
  size_t remaining = 256 * 1024;
  for (const auto &row : files) {
    check(row.is_object() && row.size() == 2 && row.value("name",Json()).is_string(),
          Code::InvalidManifest,"Invalid generator file record");
    const auto name = row.at("name").get<std::string>();
    check(generatorFilename(name),Code::UnsafePath,"Unsafe generator filename");
    auto text = row.value("text",Json());
    const auto hexData = row.value("hex",Json());
    check(text.is_string() || hexData.is_string(),Code::InvalidManifest,"Generator file needs text or hex data");
    std::string bytes;
    if (hexData.is_string()) {
      const auto &encoded = hexData.get_ref<const std::string &>();
      check(encoded.size() % 2 == 0 && encoded.find_first_not_of("0123456789abcdef") == encoded.npos,
            Code::InvalidManifest,"Invalid binary resource encoding");
      bytes = decodeHex(encoded);
    } else {
      bytes = text.get<std::string>();
    }
    check(bytes.size() <= remaining,Code::LimitExceeded,"Generated files exceed 256 KiB");
    remaining -= bytes.size();
    check(result.files.emplace(name,std::move(bytes)).second,Code::InvalidManifest,"Duplicate generator filename");
  }
  check(result.files.contains(result.entry) &&
            (!compiled || (generatorFilename(result.artifact) && !result.files.contains(result.artifact))),
        Code::InvalidManifest,"Missing entry or invalid compiled artifact name");
  return result;
}

inline std::string generatorRequest(StudioProject project,std::string_view mode) {
  project.source = nullptr;
  project.canvas.source = nullptr;
  project.style.source = nullptr;
  project.projectFontId.clear();
  auto clean = [](auto &self,auto &nodes) -> void {
    for (auto &node : nodes) {
      check(!node.source.contains("isepContribution"),Code::UnsupportedVariant,
            "External generator project projection does not include installed widgets");
      node.source = nullptr;
      node.props.source = nullptr;
      self(self,node.children);
    }
  };
  clean(clean,project.nodes);
  auto request = canonicalAuthoring(Json{{"protocol",1},{"project",projectToJson(project)},{"mode",mode}}.dump());
  check(request.size() <= MiB,Code::LimitExceeded,"Generator request exceeds 1 MiB");
  return request;
}

struct GeneratorBuild {
  Json pin;
  std::string projectHash;
  std::filesystem::path workspace, directory;
  std::string entry, artifact;
  std::map<std::string,std::string> digests;
};

inline std::string hashGeneratorBytes(std::string_view data) { return hex(digest(StoreIo::bytes(data))); }
inline std::string generatorFileHash(const StoreIo::Directory &directory,const std::string &name,size_t limit) {
#ifdef _WIN32
  auto file = directory.open(name,StoreIo::Open::Read);
#else
  StoreIo::Handle file(::openat(directory.handle(),name.c_str(),O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
  struct stat info{};
  StoreIo::io(file.fd >= 0 && ::fstat(file.fd,&info) == 0,"Cannot inspect generator output");
  check(S_ISREG(info.st_mode) && info.st_nlink == 1 && info.st_uid == ::geteuid() && !(info.st_mode & 0022),
        Code::UnsafePath,"Generator output is redirected or writable by another principal");
#endif
  picosha2::hash256_one_by_one sha;
  std::array<unsigned char,32768> buffer;
  size_t processed = 0;
  for (size_t n; (n=StoreIo::read(file,buffer)) != 0;) {
    check(n <= limit - processed,Code::LimitExceeded,"Generator output file exceeds its budget");
    processed += n;
    sha.process(buffer.begin(),buffer.begin()+n);
  }
  return hex(finish(sha));
}

inline ContributionLease acquireGenerator(Store &store,const Json &pin,const Trust &trust) {
  auto lease = acquireBuildInput(store,pin,store.inspect().generation,"build",trust,"");
  check(lease.adapter().at("status") == "generator",Code::UnsupportedVariant,"Expected a versioned language generator");
  return lease;
}

inline GeneratorBuild produceGeneratorOutput(Store &store,const Json &pin,const Trust &trust,
    const std::filesystem::path &profile,const StudioProject &project,const std::filesystem::path &workspace,
    const std::filesystem::path &destination,bool build,const std::atomic<bool> &cancelled,std::string &output) {
  auto source = acquireGenerator(store,pin,trust);
  PackagedProgram program(source,profile,trust,cancelled);
  const auto mode = source.adapter().at("options").at("mode").get<std::string>();
  const auto request = program.requestFile(generatorRequest(project,mode));
  const auto generated = program.run({"--generate",pathToUtf8(request)},program.folder(),512 * 1024);
  if (generated.exitCode != 0) throw Error(Code::IoFailure,"Generator failed: " + generated.output);
  const bool compiled = mode == "compiled";
  auto bundle = parseGeneratorOutput(generated.output,compiled);
  GeneratorBuild result{pin,hashGeneratorBytes(projectToJson(project).dump()),workspace,destination,
                        bundle.entry,bundle.artifact,{}};
  for (const auto &[name,data] : bundle.files) result.digests.emplace(name,hashGeneratorBytes(data));
  auto exact = pin;
  exact["variants"] = source.selection().at("variants");
  exact["dependencies"] = source.selection().at("dependencies");
  bundle.files["isep-inputs.json"] = Json{{"generator",exact},{"entry",bundle.entry},
                                          {"artifact",bundle.artifact}}.dump(2) + "\n";
  auto licenses = source.licenseDocuments();
  size_t noticeBytes = 0;
  unsigned ordinal = 0;
  for (const auto &[name,content] : licenses.items()) {
    auto text = decodeHex(content.get_ref<const std::string &>());
    check(text.size() <= MiB - noticeBytes,Code::LimitExceeded,"Generator notices exceed 1 MiB");
    noticeBytes += text.size();
    const auto filename = "isep-generator-license-" + std::to_string(++ordinal) + ".txt";
    bundle.files["isep-generator-licenses.txt"] += filename + "  " + name + "\n";
    bundle.files[filename] = std::move(text);
  }
  check(!cancelled.load(),Code::Cancelled,"Generator cancelled");
  source.verifyAuthorized();
  const auto saved = writeNewExportDirectory(bundle.files,destination,MiB,build);
  if (!saved) throw Error(Code::IoFailure,saved.error);
  if (build && compiled) {
    auto compiledResult = program.run({"--build",bundle.entry,bundle.artifact},destination);
    output = std::move(compiledResult.output);
    if (compiledResult.exitCode != 0) throw Error(Code::IoFailure,"Generator Build failed: " + output);
    StoreIo::Directory path(std::filesystem::canonical(destination));
    result.digests.emplace(bundle.artifact,generatorFileHash(path,bundle.artifact,16 * MiB));
  }
  result.pin["variants"] = exact.at("variants");
  result.pin["dependencies"] = exact.at("dependencies");
  return result;
}

inline CommandResult runGeneratorOutput(Store &store,const Json &pin,const Trust &trust,
    const std::filesystem::path &profile,const GeneratorBuild &build,const std::atomic<bool> &cancelled) {
  auto source = acquireGenerator(store,pin,trust);
  auto exact = pin;
  exact["variants"] = source.selection().at("variants");
  exact["dependencies"] = source.selection().at("dependencies");
  check(build.pin == exact,Code::StoreConflict,"Generator inputs changed; build again");
  StoreIo::Directory directory(std::filesystem::canonical(build.directory));
  for (const auto &[name,digest] : build.digests)
    check(digest == generatorFileHash(directory,name,16 * MiB),Code::IntegrityFailure,
          "Generated build files changed; build again");
  const PackagedProgram program(source,profile,trust,cancelled);
  return program.run({"--run",build.artifact.empty() ? build.entry : build.artifact},build.directory);
}
} // namespace ImGuiStudio::Isep

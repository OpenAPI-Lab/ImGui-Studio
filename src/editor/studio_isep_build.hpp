#pragma once
#include "compiler.hpp"
#include "store.hpp"
#include "store_io.hpp"
#include "imguistudio/build/studio_build.hpp"

#include <atomic>
#include <thread>

namespace ImGuiStudio::Isep {

inline Json pinBuildInput(const ContributionLease &source) {
  auto pin = source.selection();
  for (auto field : {"generation", "object", "role", "variants", "dependencies"}) pin.erase(field);
  return pin;
}

struct CommandResult {
  std::string output;
  int exitCode;
};

inline CommandResult runExplicitCommand(const ProcessCommand &command, const std::atomic<bool> &cancelled,
                                        const std::function<void()> &authorize = {}, size_t outputLimit = 64 * 1024) {
  NativeProcess child;
  auto authorizeStart = [&] {
    check(!cancelled.load(), Code::Cancelled, "ISEP operation cancelled");
    if (authorize) authorize();
  };
  authorizeStart();
  if (!child.start(command)) throw Error(Code::IoFailure, child.error());
  std::string output;
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  auto nextAuthorization = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
  do {
    if (cancelled.load() || std::chrono::steady_clock::now() >= deadline) {
      child.cancel();
      throw Error(Code::Cancelled, "ISEP operation cancelled or timed out");
    }
    if (authorize && std::chrono::steady_clock::now() >= nextAuthorization) {
      authorize();
      nextAuthorization = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
    }
    child.poll();
    auto block = child.takeOutput();
    check(block.size() <= outputLimit - output.size(), Code::LimitExceeded, "ISEP command output exceeds its budget");
    output += block;
    if (child.running()) std::this_thread::sleep_for(std::chrono::milliseconds(15));
  } while (child.running());
  if (!child.error().empty()) throw Error(Code::IoFailure, child.error());
  return {std::move(output), child.exitCode().value_or(-1)};
}

inline std::string firstCommandLine(const CommandResult &result) {
  check(result.exitCode == 0, Code::UnsupportedVariant, "ISEP version probe failed");
  return result.output.substr(0,result.output.find_first_of("\r\n"));
}

inline ContributionLease acquireBuildInput(Store &store, const Json &pin, std::string_view generation,
                                          std::string_view role, const Trust &trust,std::string_view target = "desktop-cpp") {
  const auto package = pin.at("publisherId").get<std::string>() + "/" + pin.at("id").get<std::string>();
  const auto contribution = pin.at("contributionId").get<std::string>();
  auto source = store.acquireContribution({generation,package,contribution,role,
                                            trust.os,trust.architecture,target},trust);
  check(pinBuildInput(source) == pin, Code::StoreConflict, "ISEP input changed; explicitly select the installed version again");
  return source;
}

struct DesktopBuildInputs {
  BuildSettings settings;
  Json identities = Json::object();
  std::vector<ContributionLease> sources;

  const ContributionLease *find(std::string_view type) const {
    auto it = std::ranges::find_if(sources,[&](const auto &source) { return source.adapter().at("type") == type; });
    return it == sources.end() ? nullptr : &*it;
  }
};

inline DesktopBuildInputs resolveDesktopInputs(Store &store,const Json &pins,std::string_view role,
                                               BuildSettings settings,const Trust &trust,
                                               const std::atomic<bool> &cancelled) {
  check(pins.is_object() && pins.size() <= 4, Code::InvalidManifest, "Invalid ISEP build profile inputs");
  DesktopBuildInputs result{std::move(settings),Json::object(),{}};
  if (pins.empty()) return result;
  check(result.settings.target == BuildTarget::Cpp, Code::UnsupportedVariant, "ISEP desktop inputs require a C++ profile");
  const auto generation = store.inspect().generation;
  for (const auto &[type,pin] : pins.items()) {
    check(type == "target" || type == "backend" || type == "sdk" || type == "toolchain",
          Code::UnsupportedVariant, "Unknown ISEP build profile input");
    const auto roleForInput = type == "toolchain" ? std::string_view("build") : role;
    auto source = acquireBuildInput(store,pin,generation,roleForInput,trust);
    check(source.adapter().at("type") == type && source.adapter().at("status") == "build-input",
          Code::UnsupportedVariant, "Unexpected ISEP build profile input");
    auto exact = pin;
    exact["variants"] = source.selection().at("variants");
    exact["dependencies"] = source.selection().at("dependencies");
    result.identities[type] = std::move(exact);
    result.sources.push_back(std::move(source));
  }
  result.settings.packagedInputs = result.identities.dump();
  result.settings.offlineCpp = true;
  if (const auto *target = result.find("target"))
    result.settings.configuration = target->adapter().at("options").at("configuration");
  if (const auto *backend = result.find("backend")) {
    result.settings.cppRenderer = CppRenderer::OpenGL;
    if (role == "build") {
      check(!result.settings.imguiSource.empty(), Code::MissingExternal, "Configure the local Dear ImGui source tree");
      const auto header = readTextFile(pathFromUtf8(result.settings.imguiSource) / "imgui.h",MiB);
      const auto token = "\"" + backend->adapter().at("options").at("imgui").get<std::string>() + "\"";
      const auto marker = header.text.find("#define IMGUI_VERSION ");
      check(header && marker != std::string::npos &&
                header.text.substr(marker,header.text.find('\n',marker)-marker).find(token) != std::string::npos,
            Code::MissingExternal, "Dear ImGui source does not match the packaged backend");
    }
  }
  if (const auto *toolchain = result.find("toolchain"); toolchain && role == "build") {
    const auto &options = toolchain->adapter().at("options");
    const auto compiler = findExecutable(pathFromUtf8(result.settings.compiler));
    check(!result.settings.compiler.empty() && !compiler.empty(), Code::MissingExternal,
          "Configure an existing GNU C++ compiler explicitly in this build profile");
    const auto checkCurrent = [&] { toolchain->verifyAuthorized(); };
    const auto cwd = compiler.parent_path();
    const auto version = firstCommandLine(runExplicitCommand({compiler,cwd,{"-dumpfullversion","-dumpversion"}},cancelled,checkCurrent));
    check(options.at("compilerVersion") == version, Code::MissingExternal, "GNU compiler version does not match ISEP");
    auto linkerName = pathFromUtf8(firstCommandLine(runExplicitCommand({compiler,cwd,{"-print-prog-name=ld"}},cancelled,checkCurrent)));
    if (linkerName.has_parent_path() && linkerName.is_relative()) linkerName = cwd / linkerName;
    const auto linker = findExecutable(linkerName);
    check(!linker.empty(), Code::MissingExternal, "GNU compiler linker could not be resolved");
    const auto linkerVersion = firstCommandLine(runExplicitCommand({linker,linker.parent_path(),{"--version"}},cancelled,checkCurrent));
    check(options.at("linkerVersion") == linkerVersion, Code::MissingExternal, "GNU linker version does not match ISEP");
    result.settings.compiler = pathToUtf8(compiler);
    result.settings.linker = pathToUtf8(linker);
  }
  return result;
}

inline std::string decodeHex(std::string_view hex) {
  std::string result;
  result.reserve(hex.size() / 2);
  auto nibble = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
  for (size_t i = 0; i + 1 < hex.size(); i += 2)
    result.push_back(char(nibble(hex[i]) * 16 + nibble(hex[i + 1])));
  return result;
}

inline CppBundle desktopBundle(const StudioProject &project,const DesktopBuildInputs &inputs,
                               std::optional<std::string_view> customUi,const ProjectFontAsset *font) {
  auto bundle = generateCppBundle(project,inputs.settings.cppRenderer,customUi,font);
  if (!bundle.generated.error.empty() || inputs.sources.empty()) return bundle;
  auto &cmake = bundle.files.at("CMakeLists.txt");
  if (const auto *backend = inputs.find("backend")) {
    const std::string original = "${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp";
    const auto location = cmake.find(original);
    check(location != std::string::npos, Code::UnsupportedVariant, "OpenGL backend template changed");
    cmake.replace(location,original.size(),"isep-backend.cpp");
    bundle.files["isep-backend.cpp"] = backend->readResource("source",2 * MiB);
  }
  if (const auto *sdk = inputs.find("sdk")) {
    auto library = sdk->readResource("library",4 * MiB);
    check(library.starts_with("!<arch>\n"), Code::UnsupportedVariant, "Expected a full static archive");
    bundle.files["isep-sdk.a"] = std::move(library);
    size_t remaining = MiB;
    for (const auto &[role,path] : sdk->adapter().at("resources").items())
      if (role.starts_with("header.")) {
        auto data = sdk->readResource(role,remaining);
        remaining -= data.size();
        bundle.files[role.substr(7)] = std::move(data);
      }
    cmake += "\ntarget_include_directories(studio_export PRIVATE \"${CMAKE_CURRENT_SOURCE_DIR}\")\n";
    cmake += "target_link_libraries(studio_export PRIVATE \"${CMAKE_CURRENT_SOURCE_DIR}/isep-sdk.a\")\n";
  }
  bundle.files["ISEP-inputs.json"] = inputs.identities.dump(2) + "\n";
  if (cmake.find("install(TARGETS studio_export ") == std::string::npos)
    cmake += "\ninstall(TARGETS studio_export RUNTIME DESTINATION .)\n";
  size_t licenseBytes = 0;
  for (const auto &source : inputs.sources) {
    const auto category = source.adapter().at("type").get<std::string>();
    auto decoded = source.licenseDocuments();
    unsigned ordinal = 0;
    for (const auto &[name,encoded] : decoded.items()) {
      const auto content = decodeHex(encoded.get_ref<const std::string &>());
      check(content.size() <= 2 * MiB - licenseBytes, Code::LimitExceeded, "ISEP build notices exceed 2 MiB");
      licenseBytes += content.size();
      const auto filename = "ISEP-" + category + "-license-" + std::to_string(++ordinal) + ".txt";
      bundle.files[filename] = content;
      const auto sourceFile = "\"${CMAKE_CURRENT_SOURCE_DIR}/" + filename + "\"";
      const auto runtimeFile = "\"$<TARGET_FILE_DIR:studio_export>/" + filename + "\"";
      cmake += "\nadd_custom_command(TARGET studio_export POST_BUILD COMMAND ${CMAKE_COMMAND}"
          " -E copy_if_different " + sourceFile + " " + runtimeFile + " VERBATIM)\n";
      cmake += "install(FILES " + sourceFile + " DESTINATION .)\n";
      bundle.files["ISEP-" + category + "-licenses.txt"] += filename + "  " + name + "\n";
    }
  }
  return bundle;
}

inline void inspectToolProgram(std::string_view program, const Trust &trust) {
  const auto data = StoreIo::bytes(program);
  auto u16 = [&](size_t pos) { return uint16_t(data[pos]) | (uint16_t(data[pos + 1]) << 8); };
  auto u32 = [&](size_t pos) { return uint32_t(u16(pos)) | (uint32_t(u16(pos + 2)) << 16); };
  const bool arm = trust.architecture == "arm64";
  check(arm || trust.architecture == "x86-64", Code::UnsupportedVariant, "Unsupported tool architecture");
  if (trust.os == "windows" && data.size() >= 64 && program.starts_with("MZ")) {
    const auto offset = u32(60);
    check(offset <= data.size() - 26 && program.substr(offset,4) == std::string_view("PE\0\0",4) &&
              u16(offset + 4) == (arm ? 0xaa64 : 0x8664) &&
              (u16(offset + 22) & 0x2002) == 0x0002 && u16(offset + 24) == 0x20b,
          Code::UnsupportedVariant, "Tool is not an executable PE for the current host");
    return;
  }
  if (trust.os == "linux" && data.size() >= 64 && program.substr(0,6) == std::string_view("\x7f""ELF\x02\x01",6)) {
    check((u16(16) == 2 || u16(16) == 3) && u16(18) == (arm ? 183 : 62) &&
              (u32(24) != 0 || u32(28) != 0),
          Code::UnsupportedVariant, "Tool is not an executable ELF for the current host");
    return;
  }
  throw Error(Code::UnsupportedVariant, "Unsupported packaged tool executable for this host");
}

#ifdef _WIN32
inline std::filesystem::path packagedCommandDirectory(const std::filesystem::path &directory,
                                                      size_t childSuffix = 0) {
  if (directory.native().size() + childSuffix < MAX_PATH)
    return directory;
  // CreateProcessW still requires a short working directory even in a long-path-aware host.
  wchar_t alias[MAX_PATH]{};
  const auto length = GetShortPathNameW(directory.c_str(),alias,MAX_PATH);
  check(length && length < MAX_PATH && length + childSuffix < MAX_PATH,
        Code::IoFailure,"Windows requires a shorter generator workspace or profile on this volume");
  const std::filesystem::path shortened(alias);
  check(std::filesystem::equivalent(directory,shortened),Code::UnsafePath,
        "Short Windows path does not identify the original ISEP execution directory");
  return shortened;
}
#endif

class PackagedProgram {
public:
  PackagedProgram(const ContributionLease &source,const std::filesystem::path &root,
                  const Trust &trust,const std::atomic<bool> &cancelled)
      : source_(source),root_(root),name_("tool-run-" + StoreIo::nonce()),
        filename_(trust.os == "windows" ? "program.exe" : "program"),cancelled_(cancelled) {
    const auto bytes = source_.readResource("program",16 * MiB);
    inspectToolProgram(bytes,trust);
    directory_.emplace(root_.child(name_,true));
    try {
      {
        auto file = directory_->open(filename_,StoreIo::Open::Create);
        StoreIo::write(file,StoreIo::bytes(bytes));
#ifndef _WIN32
        StoreIo::io(::fchmod(file.fd,0700) == 0,"Cannot make the private tool executable");
#endif
      }
#ifdef _WIN32
      stable_.emplace(CreateFileW(executable().c_str(),GENERIC_READ,FILE_SHARE_READ,
                                  nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
      StoreIo::ordinary(*stable_,false);
      commandFolder_ = packagedCommandDirectory(directory_->path(),sizeof("/request.json") - 1);
#else
      stable_.emplace(directory_->open(filename_,StoreIo::Open::Read));
#endif
      std::array<unsigned char,32768> buffer;
      auto remaining = StoreIo::bytes(bytes);
      while (!remaining.empty()) {
        const auto n = StoreIo::read(*stable_,std::span(buffer).first(std::min(buffer.size(),remaining.size())));
        check(n && std::equal(buffer.begin(),buffer.begin()+n,remaining.begin()),
              Code::IntegrityFailure,"Staged ISEP executable differs from its verified bytes");
        remaining = remaining.subspan(n);
      }
      check(!StoreIo::read(*stable_,buffer),Code::IntegrityFailure,"Staged ISEP executable changed length");
      const auto version = firstCommandLine(run({"--version"},directory_->path()));
      check(source_.adapter().at("options").at("versionOutput") == version,
            Code::UnsupportedVariant,"Packaged executable version does not match its descriptor");
    } catch (...) {
      cleanup();
      throw;
    }
  }
  ~PackagedProgram() { cleanup(); }
  CommandResult run(std::vector<std::string> args,const std::filesystem::path &cwd,
                    size_t outputLimit = 64 * 1024) const {
#ifdef _WIN32
    const auto program = commandFolder_ / filename_;
    const auto workingDirectory = packagedCommandDirectory(cwd);
#else
    const auto workingDirectory = cwd;
    const auto program = executable();
#endif
    return runExplicitCommand({program,workingDirectory,std::move(args)},cancelled_,
                              [&] { source_.verifyAuthorized(); },outputLimit);
  }
  std::filesystem::path requestFile(std::string_view data) {
    auto file = directory_->open("request.json",StoreIo::Open::Create);
    StoreIo::write(file,StoreIo::bytes(data));
    return folder() / "request.json";
  }
  std::filesystem::path folder() const {
#ifdef _WIN32
    return commandFolder_;
#else
    return directory_->path();
#endif
  }

private:
  const ContributionLease &source_;
  StoreIo::Directory root_;
  std::string name_,filename_;
  const std::atomic<bool> &cancelled_;
  std::optional<StoreIo::Directory> directory_;
  std::optional<StoreIo::Handle> stable_;
#ifdef _WIN32
  std::filesystem::path commandFolder_;
#endif
  std::filesystem::path executable() const { return directory_->path() / filename_; }
  void cleanup() noexcept {
    stable_.reset();
    if (directory_) {
      directory_->unlink("request.json");
      directory_->unlink(filename_);
      directory_.reset();
      root_.unlink(name_,true);
    }
  }
};

inline CommandResult usePackagedTool(Store &store,const Json &pin,const std::filesystem::path &root,
                                     const Trust &trust,const std::atomic<bool> &cancelled) {
  const auto source = acquireBuildInput(store,pin,store.inspect().generation,"build",trust);
  check(source.adapter().at("status") == "command-tool", Code::UnsupportedVariant, "Expected ISEP command tool");
  const PackagedProgram program(source,root,trust,cancelled);
  const auto arguments = source.adapter().at("options").value("arguments",Json::array());
  return program.run(arguments.get<std::vector<std::string>>(),program.folder());
}
} // namespace ImGuiStudio::Isep

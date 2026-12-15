#include "image.hpp"
#include "imguistudio/build/studio_process.hpp"
#include <thread>
namespace ImGuiStudio::Isep {
namespace fs = std::filesystem;
Json buildNative(const fs::path &recipe, const fs::path &profiles,
                 std::stop_token stop) {
  auto r = canonicalInput(recipe), p = canonicalInput(profiles);
  auto root = fs::canonical(fs::absolute(recipe).parent_path());
  auto id = p.at("activeProfile");
  check(id.is_string() && !id.empty() && p.at("profiles").is_array() &&
            p.at("profiles").size() <= 32,
        Code::InvalidManifest, "Invalid build profiles");
  std::set<std::string> ids;
  for (auto &profile : p.at("profiles"))
    check(ids.insert(profile.at("id").get<std::string>()).second,
          Code::InvalidManifest, "Duplicate build profile");
  check(p.at("schemaVersion") == 1 && id == r.at("profile") &&
            r.at("sdk") == "isep-1.0" && r.at("runtime") == "freestanding",
        Code::UnsupportedVariant, "Expected authorized ISEP 1.0 profile");
  auto &entries = p.at("profiles");
  auto it =
      std::ranges::find_if(entries, [&](auto &x) { return x.at("id") == id; });
  check(it != entries.end() &&
            it->at("settings").at("configuration") == "Release",
        Code::UnsupportedVariant, "Missing Release profile");
  auto compiler =
      utf8Path(it->at("settings").at("compiler").get<std::string>());
  auto sdk = utf8Path(r.at("include").get<std::string>());
  check(compiler.is_absolute() && fs::is_regular_file(compiler) &&
            sdk.is_absolute() &&
            fs::is_regular_file(sdk / "imguistudio/isep/sdk.h"),
        Code::UnsafePath, "Use absolute compiler and SDK locations");
  auto leaf = [&](const char *field) {
    auto f = utf8Path(r.at(field).get<std::string>());
    check(!f.empty() && f == f.filename() && f != "." && f != ".." &&
              f.string().find(':') == std::string::npos,
          Code::UnsafePath, "Expected local filename");
    return root / f;
  };
  auto src = leaf("source"), dest = leaf("output");
  bool cpp = src.extension() == ".cpp";
  check((cpp || src.extension() == ".c") &&
            fs::is_regular_file(fs::symlink_status(src)) &&
            !fs::exists(fs::symlink_status(dest)),
        Code::UnsafePath, "Expected new output and regular C/C++ source");
  auto sha = [](auto &data) {
    return hex(digest(Bytes(
        reinterpret_cast<const unsigned char *>(data.data()), data.size())));
  };
  auto source = readAuthoring(src),
       header = readAuthoring(sdk / "imguistudio/isep/sdk.h");
  std::vector<std::string> args = {cpp ? "-std=c++20" : "-std=c11",
                                   "-O2",
                                   "-shared",
                                   "-nostdlib",
                                   "-fno-stack-protector",
                                   "-I" + pathToUtf8(sdk)};
  if (cpp)
    args.insert(args.end(), {"-fno-exceptions", "-fno-rtti"});
#ifdef _WIN32
  const char *os = "windows";
  args.push_back("-Wl,--entry,0,--no-insert-timestamp");
#elif defined(__linux__)
  const char *os = "linux";
  args.insert(args.end(),
              {"-fPIC", "-fvisibility=hidden", "-Wl,-z,defs,--build-id=none"});
#else
  const char *os = "unsupported";
#endif
  auto arch = r.at("arch").get<std::string>();
  check(r.at("os") == os && (arch == "x86-64" || arch == "arm64"),
        Code::UnsupportedVariant, "Build on the designated host");
  std::array<unsigned char, 12> rnd{};
  randombytes_buf(rnd.data(), rnd.size());
  auto tmp = root / ("build-" + hex(rnd));
  check(fs::create_directory(tmp), Code::IoFailure, "Cannot prepare build");
  struct Cleanup {
    fs::path p;
    ~Cleanup() {
      std::error_code ec;
      fs::remove(p / "module.dll", ec);
      fs::remove(p, ec);
    }
  } cleanup{tmp};
  auto out = tmp / "module.dll";
  args.insert(args.end(), {pathToUtf8(src), "-o", pathToUtf8(out)});
  NativeProcess job;
  check(job.start({compiler, root, args}), Code::IoFailure,
        "Cannot start selected compiler");
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(90);
  while (job.running()) {
    job.poll();
    if (stop.stop_requested() || std::chrono::steady_clock::now() > deadline) {
      job.cancel();
      poll(stop);
      throw Error(Code::LimitExceeded, "Native build timeout");
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  check(job.exitCode() == 0, Code::IoFailure,
        "Native compilation failed; check freestanding profile and SDK paths");
  auto data = readAuthoring(out, moduleLimit);
  inspectModule(
      Bytes(reinterpret_cast<const unsigned char *>(data.data()), data.size()),
      os, arch);
  check(source == readAuthoring(src) &&
            header == readAuthoring(sdk / "imguistudio/isep/sdk.h"),
        Code::IntegrityFailure, "Changed build input");
  poll(stop);
#ifdef _WIN32
  check(MoveFileExW(out.c_str(), dest.c_str(), MOVEFILE_WRITE_THROUGH) != 0,
        Code::IoFailure, "Failed to publish native build");
#else
  fs::create_hard_link(out, dest);
#endif
  auto recipeData = canonicalAuthoring(r.dump());
  auto profileData = canonicalAuthoring(it->dump());
  return {{"profile", id},
          {"compiler", compiler.filename().string()},
          {"profileSha256", sha(profileData)},
          {"sdkSha256", sha(header)},
          {"sourceSha256", sha(source)},
          {"recipeSha256", sha(recipeData)},
          {"sha256", sha(data)},
          {"compiled", true},
          {"inspected", true},
          {"executed", false}};
}
} // namespace ImGuiStudio::Isep

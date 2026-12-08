#include "setup_files.hpp"

#include <array>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <fstream>
#include <spawn.h>
#include <stdexcept>
#include <system_error>
#include <unistd.h>

#if defined(__APPLE__)
#include <crt_externs.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#else
#include <linux/fs.h>
#include <sys/syscall.h>
extern char** environ;
#endif

namespace setup::portable {
namespace {
constexpr auto ordinaryPermissions = fs::perms::owner_all | fs::perms::group_read |
    fs::perms::group_exec | fs::perms::others_read | fs::perms::others_exec;

class Stage {
public:
    explicit Stage(const fs::path& parent) {
        auto pattern = (parent / ".imgui-studio-install.XXXXXX").string();
        if (!mkdtemp(pattern.data())) throw std::system_error(errno, std::generic_category(), "Create local staging folder");
        path = std::move(pattern);
    }
    ~Stage() {
        if (!path.empty()) {
            std::error_code error;
            fs::remove_all(path, error);
        }
    }
    fs::path path;
};

bool samplePath(const fs::path& path) {
#ifdef __APPLE__
    return path.generic_string().starts_with("Contents/Resources/examples/");
#else
    return path.generic_string().starts_with("share/doc/imgui-studio/examples/");
#endif
}

void publish(const fs::path& stage, const fs::path& destination) {
#ifdef __APPLE__
    const auto status = renamex_np(stage.c_str(), destination.c_str(), RENAME_EXCL);
#else
    const auto status = syscall(SYS_renameat2, AT_FDCWD, stage.c_str(), AT_FDCWD, destination.c_str(), RENAME_NOREPLACE);
#endif
    if (status != 0) throw std::system_error(errno, std::generic_category(), "Move verified files to the destination");
}
}

std::uintmax_t Payload::bytes(bool samples) const {
    std::uintmax_t result{};
    for (const auto& file : files)
        if (samples || !file.sample) result += file.bytes;
    return result;
}

Payload inspectPayload(const fs::path& path) {
    Payload result;
    result.root = fs::canonical(path);
#ifdef __APPLE__
    result.editor = "Contents/MacOS/ImGui Studio";
#else
    result.editor = "bin/imgui_studio";
#endif
    if (!fs::is_regular_file(fs::symlink_status(result.root / result.editor)))
        throw std::runtime_error("The editor is missing from the installation payload.");
    for (const auto& entry : fs::recursive_directory_iterator(result.root)) {
        const auto status = entry.symlink_status();
        if (fs::is_directory(status)) continue;
        if (!fs::is_regular_file(status))
            throw std::runtime_error("The installation payload contains an unsupported file or link.");
        auto relative = entry.path().lexically_relative(result.root);
        if (relative.empty()) throw std::runtime_error("Could not identify a payload file.");
        const bool sample = samplePath(relative);
        result.files.push_back({std::move(relative), entry.file_size(), sample});
    }
    return result;
}

fs::path defaultDestination() {
    const char* home = std::getenv("HOME");
    const auto base = home && *home ? fs::path(home) : fs::current_path();
#ifdef __APPLE__
    const auto applications = base / "Applications";
    return (fs::is_directory(applications) ? applications : base) / "ImGui Studio.app";
#else
    const auto local = base / ".local" / "opt";
    return (fs::is_directory(local) ? local : base) / "ImGui Studio";
#endif
}

fs::path executablePath() {
#ifdef __APPLE__
    std::array<char, 4096> path{};
    auto size = static_cast<std::uint32_t>(path.size());
    if (_NSGetExecutablePath(path.data(), &size) != 0) throw std::runtime_error("Could not locate the setup bundle.");
    return fs::canonical(path.data());
#else
    return fs::canonical("/proc/self/exe");
#endif
}

void install(const Payload& payload, const fs::path& destination, bool samples, std::stop_token stop,
             const std::function<void(Progress)>& report) {
    if (!destination.is_absolute() || destination.filename().empty() ||
        destination.filename() == "." || destination.filename() == "..")
        throw std::runtime_error("Choose an absolute path with a new folder name.");
    const auto parent = fs::canonical(destination.parent_path());
    const auto output = parent / destination.filename();
    if (fs::exists(fs::symlink_status(output))) throw std::runtime_error("Choose a new folder. This destination already exists.");
    const auto relative = parent.lexically_relative(payload.root);
    if (!relative.empty() && *relative.begin() != "..")
        throw std::runtime_error("Choose a folder outside the installation media.");
    const auto required = payload.bytes(samples);
    if (fs::space(parent).available < required)
        throw std::runtime_error("There is insufficient space for the selected components.");
    Stage stage(parent);
    Progress state{0, required, {}};
    report(state);
    std::array<char, 128 * 1024> buffer{};
    for (const auto& file : payload.files) {
        if (!samples && file.sample) continue;
        if (stop.stop_requested()) throw std::runtime_error("Installation cancelled.");
        auto input = payload.root / file.relative;
        if (!fs::is_regular_file(fs::symlink_status(input)))
            throw std::runtime_error("An installation file changed during copying.");
        auto target = stage.path / file.relative;
        fs::create_directories(target.parent_path());
        std::ifstream from(input, std::ios::binary);
        std::ofstream to(target, std::ios::binary);
        if (!from || !to) throw std::runtime_error("Could not open a payload file or create its copy.");
        state.file = file.relative.generic_string();
        std::uintmax_t written{};
        report(state);
        while (from.read(buffer.data(), buffer.size()) || from.gcount()) {
            if (stop.stop_requested()) throw std::runtime_error("Installation cancelled.");
            const auto count = from.gcount();
            to.write(buffer.data(), count);
            if (!to) throw std::runtime_error("Could not write a file to the destination.");
            written += static_cast<std::uintmax_t>(count);
            state.copied += static_cast<std::uintmax_t>(count);
            report(state);
        }
        to.close();
        if (from.bad() || !to || written != file.bytes)
            throw std::runtime_error("A payload file could not be copied completely.");
        fs::permissions(target, fs::status(input).permissions() & ordinaryPermissions);
    }
    if (stop.stop_requested()) throw std::runtime_error("Installation cancelled.");
    publish(stage.path, output);
    stage.path.clear();
}

void launch(const Payload& payload, const fs::path& destination) {
    auto editor = (destination / payload.editor).string();
    char* arguments[]{editor.data(), nullptr};
    pid_t process{};
#ifdef __APPLE__
    char** environment = *_NSGetEnviron();
#else
    char** environment = environ;
#endif
    const auto error = posix_spawn(&process, editor.c_str(), nullptr, nullptr, arguments, environment);
    if (error) throw std::system_error(error, std::generic_category(), "Launch ImGui Studio");
}

}


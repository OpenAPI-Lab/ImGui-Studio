#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <stop_token>
#include <string>
#include <vector>

namespace setup::portable {

namespace fs = std::filesystem;

struct File {
    fs::path relative;
    std::uintmax_t bytes;
    bool sample;
};

struct Payload {
    fs::path root;
    fs::path editor;
    std::vector<File> files;
    std::uintmax_t bytes(bool samples) const;
};

struct Progress {
    std::uintmax_t copied{};
    std::uintmax_t total{};
    std::string file;
};

Payload inspectPayload(const fs::path& path);
fs::path defaultDestination();
fs::path executablePath();
void install(const Payload& payload, const fs::path& destination, bool samples, std::stop_token stop,
             const std::function<void(Progress)>& report);
void launch(const Payload& payload, const fs::path& destination);

}

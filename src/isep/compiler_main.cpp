#include "compiler.hpp"
#include <csignal>
#include <fstream>
#include <iostream>
#include <thread>

namespace ImGuiStudio::Isep {
Json buildNative(const std::filesystem::path &, const std::filesystem::path &,
                 std::stop_token);
}
namespace {
using namespace ImGuiStudio::Isep;
namespace fs = std::filesystem;
volatile std::sig_atomic_t interrupted = 0;
void cancel(int) { interrupted = 1; }

class LocalSigner {
  std::array<unsigned char, crypto_sign_SECRETKEYBYTES> secret{};

public:
  Signer signer;
  explicit LocalSigner(std::istream &input = std::cin) {
    std::array<char, 65> encoded{};
    std::array<unsigned char, crypto_sign_SEEDBYTES> seed{};
    struct Erase {
      void *data;
      size_t bytes;
      ~Erase() { sodium_memzero(data, bytes); }
    } eraseEncoded{encoded.data(), encoded.size()},
        eraseSeed{seed.data(), seed.size()};
    input.read(encoded.data(), 64);
    const auto digits = input.gcount();
    auto end = input.get();
    if (end == '\r') end = input.get();
    check(digits == 64 && (end == '\n' || input.eof()),
          Code::InvalidManifest,
          "Expected one hexadecimal Ed25519 seed on standard input");
    check(sodium_hex2bin(seed.data(), seed.size(), encoded.data(), 64, nullptr,
                         nullptr, nullptr) == 0,
          Code::InvalidManifest, "Invalid Ed25519 seed");
    crypto_sign_seed_keypair(signer.key.data(), secret.data(), seed.data());
    signer.sign = [this](Bytes data) {
      Signature signature{};
      check(crypto_sign_detached(signature.data(), nullptr, data.data(),
                                 data.size(), secret.data()) == 0,
            Code::IntegrityFailure, "Signature failed");
      return signature;
    };
  }
  ~LocalSigner() { sodium_memzero(secret.data(), secret.size()); }
};

const char *codeName(Code code) {
  switch (code) {
#define ISEP_ERROR(name)                                                       \
  case Code::name:                                                             \
    return #name
    ISEP_ERROR(InvalidFormat);
    ISEP_ERROR(UnsupportedFormat);
    ISEP_ERROR(InvalidManifest);
    ISEP_ERROR(IntegrityFailure);
    ISEP_ERROR(UnsafePath);
    ISEP_ERROR(LimitExceeded);
    ISEP_ERROR(Cancelled);
    ISEP_ERROR(IoFailure);
    ISEP_ERROR(Revoked);
    ISEP_ERROR(UnsupportedVariant);
    ISEP_ERROR(UntrustedPublisher);
    ISEP_ERROR(DependencyConflict);
    ISEP_ERROR(ResolutionLimit);
    ISEP_ERROR(MissingExternal);
    ISEP_ERROR(PermissionDenied);
    ISEP_ERROR(StoreConflict);
    ISEP_ERROR(InUse);
    ISEP_ERROR(CommitUncertain);
    ISEP_ERROR(InsufficientSpace);
#undef ISEP_ERROR
  }
  return "Unknown";
}

int run(int argc, char **argv) {
  const std::string command = argc > 1 ? argv[1] : "";
  const std::string help =
      "extension_compiler build RECIPE PROFILES --authorize-build\n"
      "extension_compiler validate RECIPE [--development] [--sign-stdin]\n"
      "extension_compiler assemble RECIPE OUTPUT [--development] [--sign-stdin]\n"
      "extension_compiler verify-all PACKAGE [--development]\n"
      "extension_compiler resolve REQUEST\n"
      "extension_compiler identity-key --sign-stdin\n"
      "extension_compiler identity-record BODY --sign-stdin\n"
      "validate, assemble and identity-key also accept --sign-file PRIVATE_SEED\n";
  if (command.empty() || command == "--help") {
    std::cout << help;
    return command.empty() ? 2 : 0;
  }
  try {
    std::stop_source stop;
    std::signal(SIGINT, cancel);
    std::jthread watcher([&](std::stop_token done) {
      while (!done.stop_requested() && !interrupted)
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
      if (interrupted)
        stop.request_stop();
    });
    auto token = stop.get_token();
    auto path = [&](int i) { return utf8Path(argv[i]); };
    bool withSigner =
        argc > 2 && std::string_view(argv[argc - 1]) == "--sign-stdin";
    const bool signFile = argc > 3 && std::string_view(argv[argc - 2]) == "--sign-file" &&
      (command == "assemble" || command == "validate" || command == "identity-key");
    int positional = argc - (signFile ? 2 : withSigner ? 1 : 0);
    const auto privateSeed = signFile ? path(argc-1) : fs::path{};
    const auto signerForCommand = [&]() {
      if (!signFile) return std::make_unique<LocalSigner>();
      std::ifstream input(privateSeed, std::ios::binary);
      check(bool(input), Code::IoFailure, "Cannot open private signing seed");
      auto signer = std::make_unique<LocalSigner>(input);
      check(input.peek() == std::char_traits<char>::eof(), Code::InvalidManifest,
            "Expected one seed in the private signing file");
      return signer;
    };
    Policy policy;
    if ((command == "assemble" || command == "validate" || command == "verify-all") && positional > 2 &&
        std::string_view(argv[positional - 1]) == "--development") {
      policy.allowDevelopment = true;
      --positional;
    }
    check(sodium_init() >= 0, Code::IntegrityFailure,
          "Cannot initialize Ed25519");
    Json result;
    if (command == "build" && argc == 5 &&
        std::string_view(argv[4]) == "--authorize-build")
      result = buildNative(path(2), path(3), token);
    else if ((command == "assemble" && positional == 4) ||
             (command == "validate" && positional == 3)) {
      auto recipePath = fs::absolute(path(2));
      auto recipe = canonicalInput(recipePath);
      if (signFile) {
        const auto checkInput=[&](const std::string &name) {
          std::error_code error;
          const bool same=fs::equivalent(recipePath.parent_path()/utf8Path(name),privateSeed,error);
          check(!same, Code::UnsafePath, "A private signing seed cannot be packaged");
        };
        for (const auto &entry : recipe.at("files")) checkInput(entry.at("source").get<std::string>());
        if (recipe.contains("base")) checkInput(recipe.at("base").get<std::string>());
      }
      auto nonce = std::array<unsigned char, 16>{};
      randombytes_buf(nonce.data(), nonce.size());
      auto output =
          command == "assemble"
              ? path(3)
              : recipePath.parent_path() / ("validate-" + hex(nonce) + ".isep");
      std::unique_ptr<LocalSigner> signer;
      if (withSigner || signFile)
        signer = signerForCommand();
      result = assemble(recipe, recipePath.parent_path(), output, policy,
                        signer ? &signer->signer : nullptr, token,
                        command == "assemble");
    } else if (command == "verify-all" && positional == 3 && !withSigner) {
      Reader reader(path(2), policy, token);
      reader.verifyAll(token);
      result = {{"verified", true},
                {"members", reader.members().size()},
                {"signer", reader.inspection().signer}};
    } else if (command == "resolve" && argc == 3) {
      auto file = fs::absolute(path(2));
      result = resolve(canonicalInput(file), file.parent_path(), token);
    } else if (command == "identity-key" && positional == 2 && (withSigner || signFile)) {
      const auto signer=signerForCommand();
      auto fingerprint = hex(digest(signer->signer.key));
      result = {{"developerId", "dev-" + fingerprint},
                {"publicKey", hex(signer->signer.key)}};
    } else if (command == "identity-record" && positional == 3 && withSigner) {
      auto body = canonicalInput(path(2));
      LocalSigner first;
      if (body.at("action") == "rotate-root") {
        LocalSigner second;
        result = identityRecord(body, std::array{first.signer, second.signer});
      } else
        result = identityRecord(body, std::array{first.signer});
    } else {
      std::cerr << help;
      return 2;
    }
    std::cout << result.dump(2) << '\n';
    return 0;
  } catch (const Error &e) {
    std::cerr << Json{{"stage", command},
                      {"code", codeName(e.code)},
                      {"cause", e.what()}}
                     .dump()
              << '\n';
  } catch (const Json::exception &) {
    std::cerr << Json{{"stage", command},
                      {"code", "InvalidManifest"},
                      {"cause", "Invalid authoring fields"}}
                     .dump()
              << '\n';
  } catch (const fs::filesystem_error &e) {
    std::cerr << Json{{"stage", command},
                      {"code", "IoFailure"},
                      {"cause", e.code().message()}}
                     .dump()
              << '\n';
  }
  return 1;
}
} // namespace

#ifdef _WIN32
// clang-format off
#include <windows.h>
#include <shellapi.h>
// clang-format on
int main() {
  int argc = 0;
  auto wide = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (!wide)
    return 2;
  std::vector<std::string> storage;
  for (int i = 0; i < argc; ++i) {
    auto utf8 = std::filesystem::path(wide[i]).u8string();
    storage.emplace_back(utf8.begin(), utf8.end());
  }
  LocalFree(wide);
  std::vector<char *> args;
  for (auto &s : storage)
    args.push_back(s.data());
  return run(argc, args.data());
}
#else
int main(int argc, char **argv) { return run(argc, argv); }
#endif

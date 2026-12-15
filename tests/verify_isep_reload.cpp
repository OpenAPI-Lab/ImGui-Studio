#include "reload.hpp"
#include <fstream>
#include <iostream>
#include <picosha2.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <filesystem>
using namespace ImGuiStudio::Isep;
using namespace std::chrono_literals;
namespace fs = std::filesystem;
void expect(bool ok, const char *why) {
  if (!ok)
    throw std::runtime_error(why);
}
template <class F> void deferred(F fn) {
  try {
    fn();
  } catch (const Error &e) {
    if (e.code == Code::InUse)
      return;
    throw;
  }
  throw std::runtime_error("Expected deferral");
}
int main(int argc, char **argv) try {
  if (argc < 3)
    return 2;
  auto file = fs::absolute(argv[1]), folder = file.parent_path();
  auto root = folder / (argc > 3 ? argv[3] : "generations");
  Store store(root);
  Trust t;
  t.os = argv[2];
  t.studio = "2.0.0-alpha";
  t.architecture = "x86-64";
  t.permissions = {"native.execute@project", "host.widget.draw@instance",
                   "host.widget.input@instance"};
  auto plan = [&](fs::path path) {
    auto p = planLocalPackage(store, path, t.studio, t.os, t.architecture);
    t.nativeKeys.insert(
        p.review.begin().value().at("signedBy").get<std::string>());
    for (auto &pkg : p.selection.at("packages"))
      t.localManifests.insert(pkg.at("manifestSha256").get<std::string>());
    return p;
  };
  if (argc == 4 && std::string_view(argv[3]).starts_with("catalog-")) {
    const std::string_view scenario = argv[3];
    auto choiceFor = [&](const fs::path &source) {
      Reader reader(source);
      const auto &inspection = reader.inspection();
      const auto manifest = Json::parse(inspection.manifest);
      const auto digest = picosha2::hash256_hex_string(inspection.manifest);
      std::ifstream file(source, std::ios::binary);
      std::string bytes{std::istreambuf_iterator<char>(file), {}};
      CatalogSelection choice{"official-test",
                              "stable",
                              {bytes.size(),
                               picosha2::hash256_hex_string(bytes), digest,
                               manifest.at("publisher").at("id"),
                               manifest.at("id"), manifest.at("version")}};
      return choice;
    };
    auto install = [&](const fs::path &source) {
      const auto choice = choiceFor(source);
      const auto &digest = choice.artifact.manifestSha256;
      const auto review = planLocalPackage(store, source, t.studio, t.os,
                                          t.architecture, {}, &choice);
      store.approveCatalogArtifact(choice);
      store.approveLocalManifest(digest, Reader(source).inspection().signer);
      auto trust = store.localTrust();
      trust.catalogTargets.push_back(choice);
      trust.permissions = t.permissions;
      store.commit(review, review.confirmation, trust);
      return choice;
    };
    auto first = install(file);
    auto runtime = [&] {
      auto trust = store.localTrust();
      trust.os = t.os;
      trust.studio = t.studio;
      trust.architecture = t.architecture;
      trust.permissions = t.permissions;
      return trust;
    };
    const auto initial = store.inspect().generation;
    auto ref = store.widgets(runtime()).front().reference;
    auto live = store.prepareNative(ref, runtime(), initial);
    live->activate();
    float value = 0.5f;
    auto paint = [](float, float, float &) {};
    expect(live->draw(ref, "active-widget", true, value, paint),
           "Catalog module drawing");
    if (scenario != "catalog-native") {
      auto path = folder / "v1.isep";
      auto choice = choiceFor(path);
      const auto review = planLocalPackage(store, path, t.studio, t.os,
                                          t.architecture, {}, &choice);
      auto trust = runtime();
      const auto &artifact = choice.artifact;
      trust.catalogTargets.push_back(choice);
      trust.approvedCatalogArtifacts.emplace(
          choice.origin, artifact.publisherId, artifact.manifestSha256);
      trust.localManifests.insert(artifact.manifestSha256);
      ConsumerState consumer{7, 12, 9, 9};
      unsigned checks = 0;
      auto reload = Reload::prepare(
          store, review, review.confirmation, trust, live->widget(), {},
          consumer, {}, [&](std::stop_token) {
            ++checks;
            if (scenario == "catalog-old-probe")
              store.rememberCatalogRevocations(first.origin,
                                               first.artifact.publisherId,
                                               {first.artifact.manifestSha256});
            if (scenario == "catalog-changed" || scenario == "catalog-old")
              throw Error(Code::StoreConflict, "Test target changed");
          });
      const auto now = Reload::Clock::now();
      expect(reload->advance(live, consumer, true, now) ==
                 ReloadPhase::Observing,
             "Catalog observation");
      if (scenario == "catalog-old-probe") {
        expect(!reload->probe([](float, float, float &) {}),
               "Broken candidate probe must fail");
        expect(reload->advance(live, consumer, true, now + 1s) ==
                       ReloadPhase::CheckingRecovery &&
                   !live->active(ref),
               "Old generation resumed before checking catalog");
        reload->checkRecovery();
        reload->finish(false);
        expect(checks == 1 && !live->active(ref) &&
                   reload->phase() == ReloadPhase::Disabled &&
                   store.inspect().generation == initial,
               "Revoked old generation resumed after probe failure");
        std::cout << scenario << " OK\n";
        return 0;
      }
      if (scenario == "catalog-candidate" || scenario == "catalog-old") {
        const auto &revoked =
            scenario == "catalog-old" ? first.artifact : artifact;
        store.rememberCatalogRevocations(choice.origin, revoked.publisherId,
                                         {revoked.manifestSha256});
      }
      for (int i = 0; i <= 10; ++i) {
        expect(reload->probe([](float high, float, float &v) { v = high; }),
               "Catalog probe");
        reload->advance(live, consumer, true,
                        now + std::chrono::seconds(i + 1));
      }
      expect(reload->phase() == ReloadPhase::Ready, "Catalog ready");
      bool committed = false;
      try {
        reload->persist();
        committed = true;
      } catch (const Error &error) {
        expect(error.code == (scenario == "catalog-candidate"
                                  ? Code::Revoked
                                  : Code::StoreConflict),
               "Unexpected catalog transition error");
      }
      expect(checks == 1 && committed == (scenario == "catalog-ok"),
             "Final source revalidation");
      reload->finish(committed);
      if (committed) {
        expect(reload->candidate()->widget().reloadSchema == 2 &&
                   store.localTrust().approvedCatalogArtifacts.contains(
                       {choice.origin, artifact.publisherId,
                        artifact.manifestSha256}),
               "Catalog consent or state lost");
      } else {
        expect(store.inspect().generation == initial &&
                   live->active(ref) == (scenario != "catalog-old"),
               "Unsafe rollback or lost active generation");
      }
      std::cout << scenario << " OK\n";
      return 0;
    }
    store.rememberCatalogRevocations("external-test",
                                     first.artifact.publisherId,
                                     {first.artifact.manifestSha256});
    expect(!live->denyRevoked(runtime().catalogRevocations, 9),
           "Revocation crossed sources");
    store.rememberCatalogRevocations(first.origin, first.artifact.publisherId,
                                     {first.artifact.manifestSha256});
    expect(live->denyRevoked(runtime().catalogRevocations, 9),
           "Loaded module not closed");
    expect(!live->draw(ref, "late", true, value, paint),
           "Draw after revocation");
    expect(live->retirementPending() && !live->retirementReady(8) &&
               live->retirementReady(9),
           "Revocation did not honor the last renderer fence");
    live.reset();
    expect(store.inspect().generation == initial &&
               store.widgets(runtime()).empty(),
           "Revocation rewrote the installed selection or left a live widget");

    const auto next = install(folder / "v1.isep");
    const auto current = store.inspect();
    const auto &slot = current.packages.begin().value();
    expect(slot.at("prior").at("manifestSha256") ==
               first.artifact.manifestSha256,
           "Revoked generation not retained for diagnosis");
    bool rejected = false;
    try {
      store.rollback(current.generation, runtime());
    } catch (const Error &error) {
      rejected = error.code == Code::Revoked;
    }
    expect(rejected && store.inspect().generation == current.generation,
           "Rollback can restore revoked selection");

    const auto available = store.widgets(runtime());
    expect(!available.empty() &&
               available.front().reference.at("manifestSha256") ==
                   next.artifact.manifestSha256,
           "Clean upgrade unavailable");
    auto waiting = store.prepareNative(available.front().reference, runtime(),
                                       current.generation);
    store.rememberCatalogRevocations(next.origin, next.artifact.publisherId,
                                     {next.artifact.manifestSha256});
    rejected = false;
    try {
      waiting->activate();
    } catch (const Error &error) {
      rejected = error.code == Code::Revoked;
    }
    expect(rejected, "Queued activation executed after durable revocation");
    std::cout << "Revoked native widget drained; revoked rollback and queued "
                 "activation blocked\n";
    return 0;
  }
  if (argc == 5) {
    auto view = store.inspect();
    expect(view.safeMode && !view.recovery.empty(), "Expected recovery mode");
    auto policy = store.localTrust();
    t.localManifests = policy.localManifests;
    t.nativeKeys = policy.nativeKeys;
    store.recover(view.recovery, t);
    auto selected = store.inspect();
    expect(!selected.safeMode, "Recovery failed");
    auto previous = store.widgets(t).front().reference;
    expect(previous.at("version") == "1.0.0", "Unexpected restored version");
    auto old = store.prepareNative(previous, t, selected.generation);
    old->activate();
    expect(old->active(previous), "Recovered activation");
    return 0;
  }
  auto initial = plan(file);
  store.commit(initial, initial.confirmation, t);
  auto ref = store.widgets(t).front().reference;
  store.approveLocalManifest(*t.localManifests.begin(), *t.nativeKeys.begin());
  auto live = store.prepareNative(ref, t, store.inspect().generation);
  live->activate();
  auto packages = store.inspect().packages;
  auto &active = packages.begin().value().at("active");
  fs::path image;
  for (auto &member : active.at("record").at("members"))
    if (member.at("path") == "module.bin")
      image = root / ("object-" + active.at("object").get<std::string>()) /
              ("member-" + member.at("ordinal").dump());
#ifdef _WIN32
  auto held = LoadLibraryW((image.wstring() + L".").c_str());
#else
  auto held = dlopen(image.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
  expect(held != nullptr, "Cannot hold image");
  ConsumerState state{7, 12, 4, 4};
  auto start = Reload::Clock::now();
  auto probe = [](float hi, float lo, float &v) {
    expect(lo == 0 && hi == 1, "Descending range");
    v = hi;
  };
  for (int i = 1; i <= 10; i++) {
    auto p = plan(folder / ("v" + std::to_string(i) + ".isep"));
    auto prepare = [&] {
      return Reload::prepare(store, p, p.confirmation, t, live->widget(), {},
                             state);
    };
    auto id = live->widget().reference;
    float v = .5f;
    expect(live->draw(id, "control", true, v, probe) && v == .5f,
           "Initial state");
    if (i == 2) {
      auto r = prepare();
      expect(r->advance(live, state, true, start) == ReloadPhase::Reverted &&
                 live->active(id) &&
                 r->diagnostic().find("Two module") != std::string::npos,
             "Third resident image");
#ifdef _WIN32
      FreeLibrary(held);
#else
      dlclose(held);
#endif
    }
    if (i == 1 && argc == 3) {
      auto incompatible = plan(folder / "schema.isep");
      {
        auto r = Reload::prepare(store, incompatible, incompatible.confirmation,
                                 t, live->widget(), {}, state);
        expect(r->advance(live, state, true, start) == ReloadPhase::Reverted &&
                   live->active(id),
               "Schema mismatch");
      }
      deferred([&] {
        Reload::prepare(store, p, p.confirmation, t, live->widget(),
                        {id.at("manifestSha256").get<std::string>()}, state);
      });
      for (int scenario = 0; scenario < 11; scenario++) {
        auto r = prepare();
        auto c = state;
        deferred(prepare);
        if (scenario == 0)
          c.workers = 1;
        if (scenario == 1)
          c.completed = 0;
        auto phase = r->advance(live, c, true, start);
        if (scenario <= 1) {
          expect(phase == ReloadPhase::Draining, "Drain");
          expect(!live->draw(id, "late", false, v, probe), "Late call");
          phase = r->advance(live, c, true, start + 5s);
        } else {
          expect(phase == ReloadPhase::Observing, "Start observation");
          if (scenario == 2)
            c.revision++;
          if (scenario == 3)
            c.marketplace = false;
          if (scenario == 4)
            c.deviceLost = true;
          if (scenario == 5)
            c.vram = 129ull * 1024 * 1024;
          if (scenario == 8)
            c.project++;
          if (scenario == 9)
            c.blocked = true;
          if (scenario == 10)
            c.ram = 17ull * 1024 * 1024;
          if (scenario == 6)
            expect(!r->probe([](float, float, float &) {}), "False positive");
          phase = r->advance(live, c, true, start + (scenario == 7 ? 60s : 1s));
        }
        expect((phase == ReloadPhase::Deferred ||
                phase == ReloadPhase::Reverted) &&
                   live->active(id),
               "Resume");
        expect(store.inspect().generation == p.expected, "Published too early");
      }
    }
    auto change = prepare();
    auto c = state;
    c.completed = 2;
    expect(change->advance(live, c, true, start) == ReloadPhase::Draining,
           "GPU fence");
    c.completed = 4;
    expect(change->advance(live, c, true, start + 1s) == ReloadPhase::Observing,
           "Candidate");
    if (argc == 4 && std::string(argv[3]) == "observe")
      std::_Exit(73);
    for (int k = 0; k <= 10; k++) {
      expect(change->probe(probe), "Probe");
      auto phase =
          change->advance(live, c, true, start + 2s + std::chrono::seconds(k));
      expect(phase == (k == 10 ? ReloadPhase::Ready : ReloadPhase::Observing),
             "Observation duration");
    }
    expect(store.inspect().generation == p.expected, "Visibility");
    if (i == 1 && argc == 3) {
      change->cancelPublication();
      bool cancelled = false;
      try {
        change->persist();
      } catch (const Error &e) {
        cancelled = e.code == Code::Cancelled;
      }
      expect(cancelled, "Cancelled publication");
      change->finish(false);
      expect(live->active(id) && store.inspect().generation == p.expected,
             "Cancellation rollback");
      change.reset();
      change = prepare();
      expect(change->advance(live, c, true, start) == ReloadPhase::Observing,
             "Retry");
      for (int k = 0; k <= 10; k++) {
        expect(change->probe(probe), "Retry probe");
        change->advance(live, c, true, start + std::chrono::seconds(k + 1));
      }
    }
    change->persist();
    if (argc == 4)
      std::_Exit(73);
    change->finish(true);
    live = change->candidate();
    expect(live->widget().reloadSchema == 2, "Expected new capture schema");
    expect(live->active(live->widget().reference) && !live->active(id), "Swap");
    expect(store.inspect().generation != p.expected, "Not published");
    std::cout << "Generation " << i << " OK\n";
  }
  auto good = live->widget();
  live.reset();
  auto consumer = plan(folder / "consumer.isep");
  store.commit(consumer, consumer.confirmation, t);
  for (auto &digest : t.localManifests)
    store.approveLocalManifest(digest, *t.nativeKeys.begin());
  auto update = plan(folder / "v11.isep");
  live = store.prepareNative(good.reference, t, update.expected);
  live->activate();
  deferred([&] {
    Reload::prepare(store, update, update.confirmation, t, good, {}, state);
  });
  expect(live->active(good.reference) &&
             store.inspect().generation == update.expected,
         "Dependent consumer");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << "\n";
  return 1;
}

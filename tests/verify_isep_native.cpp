#include "native.hpp"
#include <fstream>
#include <iostream>
using namespace ImGuiStudio::Isep;
namespace fs = std::filesystem;
void expect(bool yes) {
  if (!yes)
    throw std::runtime_error("Unexpected native result");
}
template <class F> void reject(Code c, F fn) {
  try {
    fn();
  } catch (const Error &e) {
    if (e.code == c)
      return;
    throw;
  }
  throw std::runtime_error("Expected rejection");
}
int main(int argc, char **argv) try {
  if (argc != 4)
    return 2;
  auto file = fs::absolute(argv[1]);
  Store store(file.parent_path() / "test-profile");
  auto plan = planLocalPackage(store, file, "2.0.0-alpha", argv[2], "x86-64");
  auto digest =
      plan.selection.at("packages")[0].at("manifestSha256").get<std::string>();
  auto key = plan.review.begin().value().at("signedBy").get<std::string>();
  Trust t;
  t.studio = "2.0.0-alpha";
  t.os = argv[2];
  t.architecture = "x86-64";
  t.localManifests.insert(digest);
  auto commit = [&] { store.commit(plan, plan.confirmation, t); };
  reject(Code::UntrustedPublisher, commit);
  t.nativeKeys.insert(key);
  reject(Code::PermissionDenied, commit);
  t.permissions = {"native.execute@project", "host.widget.draw@instance",
                   "host.widget.input@instance"};
  commit();
  store.approveLocalManifest(digest, key);
  expect(store.localTrust().nativeKeys.contains(key));
  auto sel = store.inspect();
  auto widgets = store.widgets(t);
  expect(widgets.size() == 1 && widgets.front().native &&
         widgets.front().cppExport);
  auto ref = widgets.front().reference;
  auto load = [&] { return store.prepareNative(ref, t, sel.generation); };
  reject(Code::StoreConflict, [&] { store.prepareNative(ref, t, "stale"); });
  t.revokedKeys.insert(key);
  expect(store.widgets(t).empty());
  t.revokedKeys.clear();
  auto session = load();
  expect(!session->active(ref));
  if (std::string(argv[3]) == "bad") {
    reject(Code::UnsupportedVariant, [&] { session->activate(); });
    return 0;
  }
  session->activate();
  expect(session->active(ref));
  reject(Code::InUse, load);
  float value = .5f;
  int count = 0;
  auto slider = [&](float a, float b, float &v) {
    expect(a == 1 && b == 0);
    v = .875f;
    ++count;
  };
  expect(session->draw(ref, "node", true, value, slider) && value == .5f);
  expect(session->draw(ref, "node", false, value, slider) && value == .875f &&
         count == 2);
  session->clear(false);
  session->releaseMissing({});
  auto id = sel.packages.begin().key();
  reject(Code::InUse, [&] { store.remove(id, sel.generation); });
  reject(Code::InUse, [&] { store.rollback(sel.generation, t); });
  auto upgradePath = file.parent_path() / "update.isep";
  if (fs::exists(upgradePath)) {
    auto upgrade =
        planLocalPackage(store, upgradePath, t.studio, t.os, t.architecture);
    auto next = upgrade.selection.at("packages")[0]
                    .at("manifestSha256")
                    .get<std::string>();
    auto update = [&] { store.commit(upgrade, upgrade.confirmation, t); };
    reject(Code::UntrustedPublisher, update);
    t.localManifests.insert(next);
    reject(Code::InUse, update);
    expect(store.inspect().generation == sel.generation);
    session.reset();
    update();
    auto changed = store.inspect();
    expect(changed.generation != sel.generation);
    store.rollback(changed.generation, t);
    sel = store.inspect();
    session = load();
    session->activate();
    expect(session->active(ref));
  }
  session.reset();
  bool tampered = false;
  auto &active = sel.packages.begin().value().at("active");
  for (auto &item : active.at("record").at("members")) {
    if (item.at("path") != "module.bin")
      continue;
    auto path = file.parent_path() / "test-profile" /
                ("object-" + active.at("object").get<std::string>()) /
                ("member-" + item.at("ordinal").dump());
    std::ofstream(path, std::ios::binary).put('x');
    reject(Code::IntegrityFailure, load);
    tampered = true;
  }
  expect(tampered);
  store.remove(id, sel.generation);
  expect(store.inspect().packages.empty());
  std::cout << "Signed SDK module, trust, permissions, lifetime, tamper and "
               "removal OK\n";
  return 0;
} catch (std::exception &e) {
  std::cerr << e.what() << "\n";
  return 1;
}

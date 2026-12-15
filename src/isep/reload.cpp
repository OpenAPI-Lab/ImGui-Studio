#include "reload.hpp"
#include "native_internal.hpp"
#include <atomic>
#include <cmath>
#ifdef __linux__
#include <sys/sysinfo.h>
#endif
namespace ImGuiStudio::Isep {
namespace {
using namespace StoreIo;
using namespace std::chrono_literals;
std::atomic_flag transitioning = ATOMIC_FLAG_INIT;
struct Reservation {
  Reservation() {
    check(!transitioning.test_and_set(), Code::InUse,
          "Another native transition is in progress");
  }
  ~Reservation() { transitioning.clear(); }
};
void require(bool ok, const char *message) { check(ok, Code::InUse, message); }
bool budget(const ConsumerState &c) {
  // 192 MiB staging budget, 32 MiB state, 16 MiB image and 16 MiB metadata.
  if (c.ram > 16 * MiB || c.vram > 128 * MiB)
    return false;
#ifdef _WIN32
  MEMORYSTATUSEX m{};
  m.dwLength = sizeof(m);
  return GlobalMemoryStatusEx(&m) && m.ullAvailPhys >= 256 * MiB &&
         m.ullAvailVirtual >= 256 * MiB;
#elif defined(__linux__)
  struct sysinfo m{};
  return !sysinfo(&m) && U64(m.freeram) * m.mem_unit >= 256 * MiB;
#else
  return false;
#endif
}
struct Capture {
  std::pair<bool, std::string> node;
  U64 instance = 0;
  uint32_t schema = 0;
  std::vector<uint8_t> bytes;
  Hash hash{};
  bool invalid = false;
};
struct Sink {
  U64 token;
  Capture &capture;
  size_t remaining;
};
thread_local Sink *sink = nullptr;
isep_status ISEP_CALL writeState(U64 token, const uint8_t *data,
                                 uint32_t count) noexcept {
  if (!sink || sink->token != token)
    return ISEP_INVALID;
  auto &c = sink->capture;
  if (c.invalid || (!data && count) || count > sink->remaining ||
      count > 4 * MiB - c.bytes.size()) {
    c.invalid = true;
    return ISEP_INVALID;
  }
  try {
    if (count)
      c.bytes.insert(c.bytes.end(), data, data + count);
    sink->remaining -= count;
    return ISEP_OK;
  } catch (...) {
    c.invalid = true;
    return ISEP_FAILURE;
  }
}
void transfer(NativeState &old, NativeState &next,
              const std::vector<Capture> &states) {
  auto *api = next.reload;
  require(api && std::find(api->accepted, api->accepted + api->accepted_count,
                           old.reload->schema) !=
                     api->accepted + api->accepted_count,
          "Incompatible state schema");
  const auto &id =
      next.widget.reference.at("contributionId").get_ref<const std::string &>();
  for (auto &c : states) {
    require(c.hash == digest(c.bytes) && old.instances.at(c.node) == c.instance,
            "Captured state changed");
    auto instance = NativeSession::nextToken();
    require(next.api->create(next.generation, instance,
                             {id.data(), static_cast<uint32_t>(id.size())}) ==
                ISEP_OK,
            "Replacement instance failed");
    next.instances.emplace(c.node, instance);
    require(api->restoreState(next.generation, instance, c.schema,
                              c.bytes.data(),
                              static_cast<uint32_t>(c.bytes.size())) == ISEP_OK,
            "Restore failed");
  }
  require(api->validate(next.generation) == ISEP_OK,
          "Candidate validation failed");
}
} // namespace
struct ReloadData {
  Reservation reservation;
  std::stop_source cancellation;
  Store store;
  Trust trust;
  Handle guard;
  ConsumerState start;
  std::string expected, key, sha, error;
  std::shared_ptr<NativeSession> old, next;
  ReloadPhase phase = ReloadPhase::Prepared;
  Reload::Clock::time_point begin{}, observation{}, last{};
  Reload::Clock::duration activity{};
  U64 fence = 0;
  unsigned cycles = 0;
  bool armed = false, committed = false;
  Reload::Revalidate revalidate;
  ~ReloadData() {
    if (armed)
      clearAttempt();
  }
  void clearAttempt() noexcept {
    try {
      Directory root(path);
      root.unlink("reload-attempt");
      root.sync();
    } catch (...) {
    }
  }
  std::filesystem::path path;
  bool suspended = false, probed = false, bad = false;
  ReloadData(Store source, Trust policy, const Directory &dir, ConsumerState c)
      : store(std::move(source)), trust(std::move(policy)),
        guard(lease(dir, true, "reload-lease")), start(c) {}
};
Reload::Reload(std::unique_ptr<ReloadData> d) : data(std::move(d)) {}
Reload::~Reload() {
  if (!data->committed && data->old && data->phase != ReloadPhase::Confirmed &&
      data->phase != ReloadPhase::Disabled) {
    if (data->revalidate) {
      data->old->state->closed = true;
      data->old->state->failed = true;
    } else {
      revert(ReloadPhase::Deferred);
    }
  }
}
std::shared_ptr<Reload> Reload::prepare(
    Store store, const InstallationPlan &plan, std::string_view confirmation,
    const Trust &trust, const Widget &old, const std::set<std::string> &pins,
    ConsumerState initial, std::stop_token stop, Revalidate revalidate) {
  require(old.native && old.reloadSchema,
          "Module requires deferred activation");
  require(initial.marketplace && !initial.blocked && !initial.deviceLost &&
              budget(initial),
          "Insufficient margin or busy consumer");
  Directory root(store.directory_);
  auto d = std::make_unique<ReloadData>(store, trust, root, initial);
  d->revalidate = std::move(revalidate);
  require(!root.exists("reload-attempt"),
          "Interrupted update requires recovery");
  auto current = store.inspect();
  auto &ref = old.reference;
  auto id = ref.at("publisherId").get<std::string>() + "/" +
            ref.at("id").get<std::string>();
  require(current.generation == plan.expected && current.packages.contains(id),
          "Provider changed");
  auto &slot = current.packages.at(id);
  auto oldSha = ref.at("manifestSha256").get<std::string>();
  require(slot.at("active").at("manifestSha256") == oldSha &&
              !pins.contains(oldSha),
          "Project or history pins the active widget");
  require(plan.review.contains(id) && plan.review.at(id).value("native", false),
          "No replacement for active module");
  d->expected = plan.expected;
  d->key = plan.review.at(id).at("signedBy").get<std::string>();
  require(slot.at("active").at("signer") == d->key, "Signing identity changed");
  // No cross-module imports are allowed by the freestanding host.
  // Multi-provider transitions are deferred unless the rest of the resolved
  // graph is identical.
  d->store.staged_ = Json::object();
  d->store.commit(plan, confirmation, trust, pins, stop);
  auto &slots = *d->store.staged_;
  require(slots.size() == current.packages.size(), "Provider closure changed");
  for (const auto &[name, other] : slots.items())
    if (name != id)
      require(current.packages.contains(name) &&
                  other == current.packages.at(name),
              "Dependency or consumer changed");
  auto &active = slots.at(id).at("active");
  require(active.at("origin") == slot.at("active").at("origin") &&
              active.at("channel") == slot.at("active").at("channel"),
          "Provider source or channel changed");
  require(active.at("origin") == "local" || bool(d->revalidate),
          "Catalog reload needs fresh target verification");
  d->sha = active.at("manifestSha256").get<std::string>();
  require(d->sha != oldSha &&
              active.at("record").at("contributions").size() == 1 &&
              slot.at("active").at("record").at("contributions").size() == 1,
          "Expected one updated widget");
  auto items = d->store.widgets(trust);
  auto match = std::ranges::find_if(items, [&](const auto &w) {
    return w.preferred && w.native && w.reloadSchema &&
           w.reference.at("manifestSha256") == d->sha &&
           w.reference.at("contributionId") == ref.at("contributionId");
  });
  require(match != items.end() && match->minimum == old.minimum &&
              match->maximum == old.maximum &&
              match->reference.at("propertySchemaVersion") ==
                  ref.at("propertySchemaVersion"),
          "Unproven widget compatibility");
  poll(stop);
  d->next = d->store.prepareNative(match->reference, trust, d->expected);
  auto &n = *d->next->state;
  replace(n.root, n.marker,
          canonicalAuthoring(Json{{"phase", "candidate"},
                                  {"base", d->expected},
                                  {"digest", d->sha},
                                  {"lock", "reload-lease"},
                                  {"reference", match->reference}}
                                 .dump()));
  d->path = store.directory_;
  replace(n.root, "reload-attempt",
          canonicalAuthoring(Json{
              {"phase", "candidate"},
              {"base", d->expected},
              {"digest", d->sha},
              {"lock", "reload-lease"},
              {"previous", ref}}.dump()));
  d->armed = true;
  n.root.sync();
  return std::shared_ptr<Reload>(new Reload(std::move(d)));
}
ReloadPhase Reload::phase() const { return data->phase; }
const std::string &Reload::diagnostic() const { return data->error; }
std::shared_ptr<NativeSession> Reload::candidate() const {
  require(data->phase == ReloadPhase::Confirmed, "Unconfirmed candidate");
  return data->next;
}
void Reload::revert(ReloadPhase result) {
  auto &d = *data;
  d.next.reset();
  if (d.old) {
    auto &s = *d.old->state;
    std::optional<Handle> policyLease;
    try {
      if (s.origin != "local")
        policyLease.emplace(lease(s.root, false, "catalog-revocation-lease"));
    } catch (...) {
      // A concurrent or unreadable policy change cannot authorize resume.
    }
    if ((s.origin != "local" && !policyLease) || d.old->catalogRevoked()) {
      d.old->retireAfter(d.fence);
      s.failed = true;
      d.old.reset();
      d.phase = ReloadPhase::Disabled;
      d.error = "Previous generation revoked or its trust state is unavailable";
      return;
    }
    if (d.suspended && (s.reload->resume(s.generation) != ISEP_OK ||
                        s.reload->validate(s.generation) != ISEP_OK)) {
      s.failed = true;
      result = ReloadPhase::Disabled;
      d.error = "Previous generation failed recovery";
    }
    s.closed = false;
    d.old.reset();
  }
  d.phase = result;
}
bool Reload::probe(const NativeSession::Slider &draw) {
  auto &d = *data;
  if (d.phase != ReloadPhase::Observing || d.probed || d.bad)
    return false;
  auto &w = d.next->widget();
  float v = w.minimum;
  bool rendered = false;
  auto probeDraw = [&](float a, float b, float &value) {
    if (a != w.maximum || b != w.minimum)
      return;
    draw(a, b, value);
    rendered = value == w.maximum;
  };
  bool ok = d.next->draw(w.reference, "###isep-health", false, v, probeDraw);
  d.bad = !ok || !rendered || v != w.maximum;
  d.probed = !d.bad;
  return d.probed;
}
ReloadPhase Reload::advance(const std::shared_ptr<NativeSession> &old,
                            ConsumerState c, bool presented,
                            Clock::time_point now) {
  auto &d = *data;
  if (d.phase != ReloadPhase::Prepared && d.phase != ReloadPhase::Draining &&
      d.phase != ReloadPhase::Observing)
    return d.phase;
  try {
    require(old && (!d.old || old == d.old) && !NativeSession::dispatching() &&
                old->state->thread == std::this_thread::get_id(),
            "Invalid transition owner");
    auto &s = *old->state;
    require(!c.deviceLost && c.marketplace && !c.blocked &&
                c.project == d.start.project &&
                c.revision == d.start.revision && budget(c),
            "Consumer, revision or resource margin changed");
    if (d.phase == ReloadPhase::Prepared) {
      require(s.reload && s.initialized && !s.failed && !s.closed &&
                  s.widget.reference.at("manifestSha256") ==
                      d.store.staged_->at(s.moduleKey)
                          .at("prior")
                          .at("manifestSha256"),
              "Invalid source session");
      require(!s.instances.contains({false, "###isep-health"}),
              "Reserved probe instance is occupied");
      d.old = old;
      d.fence = c.submitted;
      require(!old->catalogRevoked(),
              "Previous generation revoked before transition");
      d.begin = now;
      s.closed = true;
      d.phase = ReloadPhase::Draining;
    }
    if (d.phase == ReloadPhase::Draining) {
      require(now - d.begin < 5s, "Consumer drain timed out");
      if (c.workers || c.completed < d.fence || !presented)
        return d.phase;
      require(s.reload->prepareReload(s.generation) == ISEP_OK,
              "Module cannot prepare");
      std::vector<Capture> states;
      size_t remaining = 32 * MiB;
      for (auto &[node, instance] : s.instances) {
        auto &capture = states.emplace_back();
        capture.node = node;
        capture.instance = instance;
        capture.schema = s.reload->schema;
        Sink target{NativeSession::nextToken(), capture, remaining};
        sink = &target;
        auto status = s.reload->captureState(s.generation, instance,
                                             target.token, writeState);
        sink = nullptr;
        require(status == ISEP_OK && !capture.invalid,
                "State capture rejected or over budget");
        remaining = target.remaining;
        capture.hash = digest(capture.bytes);
      }
      require(s.reload->suspend(s.generation) == ISEP_OK,
              "Module cannot suspend");
      d.suspended = true;
      require(budget(c), "Insufficient memory after capture");
      d.next->activate();
      transfer(s, *d.next->state, states);
      d.observation = now;
      d.phase = ReloadPhase::Observing;
    } else {
      require(!d.bad && !d.next->failed(), "Functional probe failed");
      require(now - d.observation < 60s,
              "Insufficient positive presentation evidence");
      if (d.probed && presented) {
        if (d.cycles && now > d.last && now - d.last <= 1s)
          d.activity += now - d.last;
        d.last = now;
        ++d.cycles;
        if (d.activity >= 10s && d.cycles >= 3) {
          auto &next = *d.next->state;
          require(next.reload->validate(next.generation) == ISEP_OK,
                  "Final validation failed");
          auto probe = next.instances.find({false, "###isep-health"});
          require(probe != next.instances.end(), "Missing test instance");
          if (next.api->destroy(next.generation, probe->second) != ISEP_OK)
            next.failed = next.pinned = true;
          next.instances.erase(probe);
          require(!d.next->failed(), "Probe retirement failed");
          d.phase = ReloadPhase::Ready;
        }
      } else
        d.last = now - 2s;
      d.probed = false;
    }
  } catch (const std::exception &e) {
    d.error = e.what();
    if (d.old && d.revalidate)
      d.phase = ReloadPhase::CheckingRecovery;
    else
      revert(d.suspended ? ReloadPhase::Reverted : ReloadPhase::Deferred);
  }
  return d.phase;
}
void Reload::cancelPublication() { data->cancellation.request_stop(); }
void Reload::persist() {
  auto &d = *data;
  require(d.phase == ReloadPhase::Ready, "Missing observation evidence");
  require(!d.committed, "Already published");
  if (d.revalidate)
    d.revalidate(d.cancellation.get_token());
  require(budget(d.start), "Insufficient margin to commit");
  d.store.publishReload(d.expected, d.trust, d.sha, d.key,
                        d.cancellation.get_token());
  d.committed = true;
}
void Reload::checkRecovery() {
  auto &d = *data;
  require(d.phase == ReloadPhase::CheckingRecovery && bool(d.revalidate),
          "No recovery to check");
  try {
    // A missing new target is consistent with recovering a previously approved
    // old generation. The refresh must still retain any authenticated denylist.
    d.revalidate({});
  } catch (const std::exception &e) {
    d.error += std::string("; ") + e.what();
  }
}
void Reload::finish(bool committed) {
  auto &d = *data;
  require((d.phase == ReloadPhase::Ready ||
           (!committed && d.phase == ReloadPhase::CheckingRecovery)) &&
              committed == d.committed,
          "Invalid confirmation");
  if (!committed) {
    revert(ReloadPhase::Reverted);
    return;
  }
  d.phase = ReloadPhase::Confirmed;
  d.old.reset();
}
} // namespace ImGuiStudio::Isep

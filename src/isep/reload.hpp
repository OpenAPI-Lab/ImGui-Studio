#pragma once
#include "native.hpp"
#include <chrono>
namespace ImGuiStudio::Isep {
struct ReloadData;
enum class ReloadPhase {
  Prepared,
  Draining,
  Observing,
  Ready,
  CheckingRecovery,
  Confirmed,
  Reverted,
  Deferred,
  Disabled
};
struct ConsumerState {
  uint64_t project = 0, revision = 0, submitted = 0, completed = 0;
  bool marketplace = true, blocked = false, deviceLost = false;
  uint32_t workers = 0;
  uint64_t ram = 0, vram = 0;
};
// Prepare on a worker. All module calls, swap and retirement run on the
// originating UI thread after submission of all surfaces.
class Reload {
  std::unique_ptr<ReloadData> data;
  explicit Reload(std::unique_ptr<ReloadData>);
  void revert(ReloadPhase);

public:
  using Clock = std::chrono::steady_clock;
  using Revalidate = std::function<void(std::stop_token)>;
  static std::shared_ptr<Reload>
  prepare(Store, const InstallationPlan &, std::string_view, const Trust &,
          const Widget &, const std::set<std::string> &pins, ConsumerState,
          std::stop_token = {}, Revalidate = {});
  ~Reload();
  ReloadPhase phase() const;
  const std::string &diagnostic() const;
  std::shared_ptr<NativeSession> candidate() const;
  bool probe(const NativeSession::Slider &);
  ReloadPhase advance(const std::shared_ptr<NativeSession> &, ConsumerState,
                      bool presented, Clock::time_point now = Clock::now());
  void cancelPublication();
  void persist();
  void checkRecovery();
  void finish(bool committed);
};
} // namespace ImGuiStudio::Isep

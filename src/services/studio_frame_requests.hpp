#pragma once

#include <atomic>
#include <future>
#include <type_traits>
#include <utility>

namespace ImGuiStudio::FrameRequests {

// Installed while the editor and its workers are alive. Only the event pump
// handles the request. Background threads never access ImGui state.
inline std::atomic<void (*)()> wakeCallback{nullptr};
inline thread_local bool animationVisible = false;

inline void redraw() {
  if (auto wake = wakeCallback.load()) wake();
}

inline void animate() { animationVisible = true; }

template<class Result>
class Job {
 public:
  Job() = default;
  template<class Work>
  explicit Job(Work work) {
    std::packaged_task<Result()> task(std::move(work));
    result_ = task.get_future();
    worker_ = std::async(std::launch::async, [task = std::move(task)]() mutable {
      task();
      redraw();
    });
  }
  bool valid() const { return result_.valid(); }
  void wait() const { worker_.wait(); }
  auto wait_for(std::chrono::seconds duration) const { return result_.wait_for(duration); }
  Result get() { return result_.get(); }

 private:
  std::future<Result> result_;
  // The async future joins the worker on destruction, as for the previous jobs.
  std::future<void> worker_;
};

template<class Work>
auto run(Work work) {
  return Job<std::invoke_result_t<Work>>(std::move(work));
}

} // namespace ImGuiStudio::FrameRequests

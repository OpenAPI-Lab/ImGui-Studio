#pragma once
#include "store.hpp"
namespace ImGuiStudio::Isep {
struct NativeState;
class NativeSession final : public std::enable_shared_from_this<NativeSession> {
  friend class Store;
  friend class Reload;
  std::unique_ptr<NativeState> state;
  explicit NativeSession(std::unique_ptr<NativeState>);

public:
  ~NativeSession();
  NativeSession(const NativeSession &) = delete;
  void activate();
  std::string invokeAction();
  bool catalogRevoked() const noexcept;
  bool denyRevoked(const CatalogRevocations &, uint64_t submitted);
  void retireAfter(uint64_t submitted);
  bool retirementPending() const;
  bool retirementReady(uint64_t completed) const;
  bool active(const Json &) const;
  bool failed() const;
  static uint64_t nextToken();
  static bool dispatching();
  const Widget &widget() const;
  using Slider = std::function<void(float, float, float &)>;
  bool draw(const Json &, const std::string &node, bool designer, float &value,
            const Slider &);
  void clear(bool designer);
  void releaseMissing(const std::set<std::string> &);
};
} // namespace ImGuiStudio::Isep

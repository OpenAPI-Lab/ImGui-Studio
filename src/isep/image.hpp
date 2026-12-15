#pragma once
#include "compiler.hpp"
namespace ImGuiStudio::Isep {
constexpr U64 moduleLimit = 16 * MiB;
inline Json widgetAbi() { return {{"major", 1}, {"minimumMinor", 0}}; }
inline Json actionAbi() { return {{"major",1},{"minimumMinor",2}}; }
inline std::set<std::string> widgetPermissions() {
  return {"native.execute@project", "host.widget.draw@instance",
          "host.widget.input@instance"};
}
inline bool hasModule(const Json &m) {
  return std::ranges::any_of(
             m.at("variants"),
             [](const auto &v) { return v.at("role") == "studio-module"; }) ||
         std::ranges::any_of(m.at("contributions"), [](const auto &c) {
           return c.at("activation").at("mode") == "sdk-module";
         });
}
void inspectModule(Bytes, std::string_view os, std::string_view arch);
void inspectVariant(const Json &, const Json &, Reader &, std::stop_token);
void inspectModules(const Json &, Reader &, std::stop_token);
} // namespace ImGuiStudio::Isep

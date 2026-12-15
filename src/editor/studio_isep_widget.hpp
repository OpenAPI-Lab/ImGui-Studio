#pragma once
#include "imguistudio/project/studio_serialization.hpp"
#include "store.hpp"

namespace ImGuiStudio {
inline ImGuiNode makeIsepWidget(const Isep::Widget &widget) {
  ImGuiNode node;
  node.id = "isep-" + widget.reference.at("manifestSha256").get<std::string>() + "-" +
            widget.reference.at("contributionId").get<std::string>();
  node.type = WidgetType::SliderFloat;
  node.varName = "isep_slider";
  node.label = widget.label;
  node.props.floatValue = widget.initial;
  node.props.minFloat = widget.minimum;
  node.props.maxFloat = widget.maximum;
  node.source = ProjectJson::nodeJson(node);
  node.source["isepContribution"] = widget.reference;
  return node;
}
inline void visitIsepReferences(const std::vector<ImGuiNode> &nodes,
                                const std::function<void(const nlohmann::json &)> &callback) {
  for (const auto &node : nodes) {
    if (node.source.contains("isepContribution"))
      callback(node.source.at("isepContribution"));
    visitIsepReferences(node.children, callback);
  }
}
} // namespace ImGuiStudio

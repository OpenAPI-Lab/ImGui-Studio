#pragma once

#include "imgui_internal.h"

#include <cassert>

namespace StudioPointerTest {

// The pinned Dear ImGui locator outlines the actual submitted item. Reading
// that outline keeps pointer tests independent of font, translated text and layout.
template<class Frame>
ImRect bounds(ImGuiID id, Frame&& frame) {
  auto& style = ImGui::GetStyle();
  const bool antialias = style.AntiAliasedLines;
  style.AntiAliasedLines = false;
  ImGui::DebugLocateItem(id);
  frame();
  style.AntiAliasedLines = antialias;
  ImRect result(FLT_MAX,FLT_MAX,-FLT_MAX,-FLT_MAX);
  int count = 0;
  for (const auto& v : ImGui::GetForegroundDrawList()->VtxBuffer) {
    if (v.col != IM_COL32(0,255,0,255)) continue;
    result.Add(v.pos);
    if (++count == 8) break; // Four corner pairs of the 1.93 outline, before the locator's mouse line.
  }
  assert(GImGui->DebugLocateId == 0 && count == 8);
  result.Expand(-3.f);
  return result;
}

template<class Frame>
void move(ImVec2 point, Frame&& frame) {
  ImGui::GetIO().AddMousePosEvent(point.x,point.y);
  frame();
}

template<class Frame>
void click(ImGuiID id, Frame&& frame) {
  const auto rect = bounds(id,frame);
  move(rect.GetCenter(),frame);
  assert(GImGui->HoveredId == id);
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left,true);
  frame();
  assert(ImGui::GetActiveID() == id || GImGui->HoveredId == id);
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left,false);
  frame();
  frame();
}

inline ImRect colorBounds(const ImDrawList& draw, ImRect region, ImU32 color) {
  ImRect result(FLT_MAX,FLT_MAX,-FLT_MAX,-FLT_MAX);
  for (const auto& v : draw.VtxBuffer)
    if (v.col == color && region.Contains(v.pos)) result.Add(v.pos);
  return result;
}

} // namespace StudioPointerTest

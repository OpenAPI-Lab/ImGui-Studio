#pragma once

#include "imgui.h"

#include <memory>
#include <cstdint>

struct GLFWwindow;

namespace ImGuiStudio {

class VulkanRenderer {
 public:
  // The ImGui context and GLFW window must outlive the renderer.
  explicit VulkanRenderer(GLFWwindow* window);
  ~VulkanRenderer();
  VulkanRenderer(const VulkanRenderer&) = delete;
  VulkanRenderer& operator=(const VulkanRenderer&) = delete;

  bool beginFrame();
  uint64_t submittedSerial() const;
  uint64_t completedSerial() const;
  bool present(ImDrawData* data, ImVec4 background);
  void resetFonts();

  ImTextureID upload(const unsigned char* pixels, int width, int height, bool mipmaps);
  void retire(ImTextureID id) noexcept;

 private:
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace ImGuiStudio

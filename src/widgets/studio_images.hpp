#pragma once

#include "imguistudio/project/studio_types.hpp"
#include "imgui.h"

#include <filesystem>

struct GLFWwindow;

namespace ImGuiStudio {

struct ImageImport {
  std::shared_ptr<const nlohmann::json> asset;
  std::string error;
};
ImageImport importImage(const std::filesystem::path& path);
void setStudioWindowIcon(GLFWwindow* window);

class VulkanRenderer;

class NativeImageCache {
 public:
  struct Texture {
    ImTextureID id = 0;
    int width = 0, height = 0;
    std::string error;
  };

  explicit NativeImageCache(VulkanRenderer& renderer) : renderer_(renderer) {}
  NativeImageCache(const NativeImageCache&) = delete;
  NativeImageCache& operator=(const NativeImageCache&) = delete;
  ~NativeImageCache();
  void beginFrame();
  Texture texture(const std::shared_ptr<const nlohmann::json>& asset);
  Texture welcomeTexture();
  Texture appIconTexture();
  Texture internalLogoTexture();

 private:
  Texture loadTexture(const std::shared_ptr<const nlohmann::json>& asset, bool mipmaps);
  struct Entry {
    Texture texture;
    int lastFrame;
    size_t storageBytes;
  };
  using Entries = std::map<std::shared_ptr<const nlohmann::json>, Entry>;
  VulkanRenderer& renderer_;
  Entries entries_;
  size_t bytes_ = 0;
  void erase(Entries::iterator entry);
};

} // namespace ImGuiStudio

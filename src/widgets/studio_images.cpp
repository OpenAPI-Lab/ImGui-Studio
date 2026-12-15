#include "studio_images.hpp"
#include "app/studio_vulkan.hpp"
#include "imguistudio/widgets/studio_image_data.hpp"
#include "imguistudio/project/studio_project_io.hpp"

#include <GLFW/glfw3.h>
#include <string_view>

#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 4096
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

namespace ImGuiStudio {
namespace {
constexpr size_t textureBudget = 128 * 1024 * 1024;
constexpr unsigned char appIcon[] = {
#include "studio_app_icon.inc"
};

template<size_t Size>
std::string_view imageBytes(const unsigned char (&bytes)[Size]) {
  return {reinterpret_cast<const char*>(bytes), Size};
}

std::shared_ptr<const Json> embeddedAsset(const char* name, std::string_view bytes) {
  return std::make_shared<const Json>(Json{{"name", name}, {"data", ImageData::encode(bytes)}});
}

using Pixels = std::unique_ptr<stbi_uc, decltype(&stbi_image_free)>;
Pixels decodePixels(std::string_view bytes, int& width, int& height) {
  const auto* start = reinterpret_cast<const stbi_uc*>(bytes.data());
  return Pixels(stbi_load_from_memory(start, static_cast<int>(bytes.size()), &width, &height,
                                     nullptr, STBI_rgb_alpha), &stbi_image_free);
}

} // namespace

ImageImport importImage(const std::filesystem::path& path) {
  std::error_code status;
  if (!std::filesystem::is_regular_file(path, status))
    return {nullptr, "Indica un archivo PNG o JPEG local."};
  const auto bytes = readTextFile(path, ImageData::maxFileSize);
  if (!bytes) return {nullptr, "No se pudo leer la imagen. El límite por archivo es 2 MiB."};
  return importImageBytes(pathToUtf8(path.filename()), bytes.text);
}

ImageImport importImageBytes(std::string_view name, std::string_view bytes) {
  int width = 0, height = 0;
  if (bytes.empty() || bytes.size() > ImageData::maxFileSize || !decodePixels(bytes, width, height))
    return {nullptr, "La imagen debe ser PNG o JPEG válida de hasta 4096 × 4096 píxeles."};
  return {std::make_shared<const Json>(Json{{"name", name}, {"data", ImageData::encode(bytes)}}), {}};
}

void setStudioWindowIcon(GLFWwindow* window) {
  const int platform = glfwGetPlatform();
  if (platform != GLFW_PLATFORM_WIN32 && platform != GLFW_PLATFORM_X11) return;
  GLFWimage icon{};
  const auto rgba = decodePixels(imageBytes(appIcon), icon.width, icon.height);
  if (!rgba) return;
  icon.pixels = rgba.get();
  glfwSetWindowIcon(window, 1, &icon);
}

NativeImageCache::~NativeImageCache() {
  while (!entries_.empty()) erase(entries_.begin());
}

void NativeImageCache::erase(Entries::iterator entry) {
  const auto& texture = entry->second.texture;
  if (texture.id) {
    renderer_.retire(texture.id);
    bytes_ -= entry->second.storageBytes;
  }
  entries_.erase(entry);
}

void NativeImageCache::beginFrame() {
  const int frame = ImGui::GetFrameCount();
  for (auto it = entries_.begin(); it != entries_.end();) {
    if (frame - it->second.lastFrame > 120) erase(it++);
    else ++it;
  }
}

NativeImageCache::Texture NativeImageCache::welcomeTexture() {
  static constexpr unsigned char artwork[] = {
#include "studio_welcome_image.inc"
  };
  static const auto asset = embeddedAsset("welcome.jpg", imageBytes(artwork));
  return texture(asset);
}

NativeImageCache::Texture NativeImageCache::internalLogoTexture() {
  static constexpr unsigned char logo[] = {
#include "studio_internal_logo.inc"
  };
  static const auto asset = embeddedAsset("ImGui_Studio_Logo_Transparent.png", imageBytes(logo));
  return loadTexture(asset,true);
}

NativeImageCache::Texture NativeImageCache::appIconTexture() {
  static const auto asset = embeddedAsset("app-icon.png", imageBytes(appIcon));
  return texture(asset);
}

NativeImageCache::Texture NativeImageCache::texture(const std::shared_ptr<const Json>& asset) {
  return loadTexture(asset,false);
}

NativeImageCache::Texture NativeImageCache::loadTexture(const std::shared_ptr<const Json>& asset, bool mipmaps) {
  if (!asset) return {};
  const int frame = ImGui::GetFrameCount();
  const auto existing = entries_.find(asset);
  if (existing != entries_.end()) {
    existing->second.lastFrame = frame;
    return existing->second.texture;
  }
  Texture result;
  const auto* encoded = ImageData::encoded(*asset);
  const auto bytes = encoded ? ImageData::decode(*encoded) : std::string();
  auto pixels = bytes.empty() ? Pixels(nullptr, &stbi_image_free) : decodePixels(bytes, result.width, result.height);
  size_t required = 0;
  if (!pixels) result.error = "Datos de imagen inválidos o demasiado grandes.";
  else {
    required = static_cast<size_t>(result.width) * result.height * 4;
    if (mipmaps) {
      int w = result.width, h = result.height;
      while (w > 1 || h > 1) {
        w = std::max(1,w/2);
        h = std::max(1,h/2);
        required += static_cast<size_t>(w)*h*4;
      }
    }
    for (auto it = entries_.begin(); bytes_ + required > textureBudget && it != entries_.end();) {
      if (it->second.lastFrame != frame) erase(it++);
      else ++it;
    }
    if (bytes_ + required > textureBudget) return {0, 0, 0, "Límite de texturas visibles alcanzado."};
    result.id = renderer_.upload(pixels.get(), result.width, result.height, mipmaps);
    if (result.id) bytes_ += required;
    else return {0, 0, 0, "No se pudo preparar la textura Vulkan."};
  }
  entries_.emplace(asset, Entry{result, frame, required});
  return result;
}
} // namespace ImGuiStudio

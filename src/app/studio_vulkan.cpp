#include "studio_vulkan.hpp"

#include "imgui_impl_vulkan.h"
#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace ImGuiStudio {
namespace {

template<class T>
T vkInfo(VkStructureType type) {
  T value{};
  value.sType = type;
  return value;
}

const char* resultMessage(VkResult error) {
  switch (error) {
    case VK_ERROR_INCOMPATIBLE_DRIVER: return "Incompatible Vulkan driver or no available device";
    case VK_ERROR_DEVICE_LOST: return "Graphics device lost";
    case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "Graphics memory exhausted";
    case VK_ERROR_OUT_OF_HOST_MEMORY: return "System memory exhausted";
    case VK_ERROR_EXTENSION_NOT_PRESENT: return "Required Vulkan extension unavailable";
    default: return "Vulkan operation failed";
  }
}

struct VulkanError : std::runtime_error {
  VkResult result;
  VulkanError(const char* operation, VkResult error)
      : std::runtime_error(std::string(operation) + ": " + resultMessage(error) + " (VkResult " + std::to_string(error) + ")"), result(error) {}
};

void check(VkResult result, const char* operation) {
  if (result != VK_SUCCESS) throw VulkanError(operation, result);
}

template<class T>
T load(VkInstance instance, const char* name) {
  auto function = reinterpret_cast<T>(glfwGetInstanceProcAddress(instance, name));
  if (!function) throw std::runtime_error(std::string("Missing Vulkan entry point: ") + name);
  return function;
}

template<class T, class Query>
std::vector<T> enumerate(Query query) {
  for (;;) {
    uint32_t count = 0;
    check(query(&count, static_cast<T*>(nullptr)), "Query Vulkan properties");
    if (count == 0) return {};
    std::vector<T> values(count);
    const auto result = query(&count, values.data());
    if (result == VK_INCOMPLETE) continue;
    check(result, "Read Vulkan properties");
    values.resize(count);
    return values;
  }
}

bool hasExtension(const std::vector<VkExtensionProperties>& extensions, const char* name) {
  return std::ranges::any_of(extensions, [name](const auto& extension) {
    return std::strcmp(extension.extensionName, name) == 0;
  });
}

// Resolve through GLFW so a missing Vulkan loader can reach Studio's diagnostic.
#define STUDIO_VK_FUNCTIONS(X) \
  X(vkDestroyInstance) X(vkDestroySurfaceKHR) X(vkEnumeratePhysicalDevices) \
  X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceQueueFamilyProperties) \
  X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkEnumerateDeviceExtensionProperties) \
  X(vkGetPhysicalDeviceSurfaceFormatsKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
  X(vkGetPhysicalDeviceMemoryProperties) X(vkGetPhysicalDeviceFormatProperties) \
  X(vkCreateDevice) X(vkDestroyDevice) X(vkGetDeviceQueue) X(vkDeviceWaitIdle) \
  X(vkCreateCommandPool) X(vkDestroyCommandPool) X(vkAllocateCommandBuffers) \
  X(vkResetCommandBuffer) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) \
  X(vkCreateSemaphore) X(vkDestroySemaphore) X(vkCreateFence) X(vkDestroyFence) \
  X(vkResetFences) X(vkWaitForFences) X(vkCreateDescriptorPool) X(vkDestroyDescriptorPool) X(vkFreeDescriptorSets) \
  X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) \
  X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR) X(vkQueueSubmit) X(vkQueuePresentKHR) \
  X(vkCreateRenderPass) X(vkDestroyRenderPass) X(vkCreateImageView) X(vkDestroyImageView) \
  X(vkCreateFramebuffer) X(vkDestroyFramebuffer) X(vkCmdBeginRenderPass) X(vkCmdEndRenderPass) \
  X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory) \
  X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) \
  X(vkAllocateMemory) X(vkFreeMemory) X(vkMapMemory) X(vkUnmapMemory) X(vkFlushMappedMemoryRanges) \
  X(vkCmdPipelineBarrier) X(vkCmdCopyBufferToImage) X(vkCmdBlitImage)

constexpr VkFormat textureFormat = VK_FORMAT_R8G8B8A8_UNORM;
constexpr const char* portabilitySubset = "VK_KHR_portability_subset";
constexpr uint32_t maxTextures = 4096;
constexpr size_t frameCount = 2;
constexpr VkDeviceSize stagingLimit = 128ull * 1024 * 1024;
constexpr VkDeviceSize textureMemoryLimit = 256ull * 1024 * 1024;

struct Texture {
  VkImage image{};
  VkDeviceMemory memory{};
  VkImageView view{};
  VkDescriptorSet descriptor{};
  VkExtent2D size{};
  uint32_t levels = 1;
  bool pending = false;
  bool retired = false;
  uint64_t lastUse = 0;
  VkDeviceSize allocatedBytes = 0;
};

struct Staging {
  VkBuffer buffer{};
  VkDeviceMemory memory{};
  unsigned char* mapping{};
  VkDeviceSize capacity{};
  VkDeviceSize used{};
  bool coherent = false;
};

struct Upload {
  ImTextureID id;
  VkBuffer staging;
  VkDeviceSize offset;
};

struct Frame {
  VkCommandBuffer commands{};
  VkSemaphore acquired{};
  VkFence done{};
  uint64_t serial = 0;
  std::vector<Staging> staging;
};

struct SurfaceImage {
  VkImageView view{};
  VkFramebuffer framebuffer{};
  // Reacquiring this image guarantees its previous present wait was consumed.
  VkSemaphore presentReady{};
};

} // namespace

struct VulkanRenderer::State {
#define STUDIO_DECLARE(name) PFN_##name name{};
  STUDIO_VK_FUNCTIONS(STUDIO_DECLARE)
#undef STUDIO_DECLARE

  GLFWwindow* window;
  VkInstance instance{};
  VkPhysicalDevice physical{};
  VkPhysicalDeviceMemoryProperties memory{};
  VkDevice device{};
  VkSurfaceKHR surface{};
  VkQueue graphicsQueue{}, presentQueue{};
  uint32_t graphicsFamily{}, presentFamily{};
  VkCommandPool commandPool{};
  VkDescriptorPool descriptors{};
  bool linearBlit = false;
  VkSwapchainKHR swapchain{};
  VkExtent2D extent{};
  VkFormat renderFormat = VK_FORMAT_UNDEFINED;
  VkRenderPass renderPass{};
  std::vector<SurfaceImage> images;
  std::array<Frame, frameCount> frames;
  size_t frameIndex = 0;
  uint64_t submitted = 0, completed = 0;
  bool backendReady = false, swapchainDirty = true, surfaceLost = false;
  int windowWidth = 0, windowHeight = 0;
  std::map<ImTextureID, Texture> textures;
  std::vector<Upload> uploads;
  VkDeviceSize textureBytes = 0;

  explicit State(GLFWwindow* owner) : window(owner) {}
  ~State() {
    if (device) {
      vkDeviceWaitIdle(device);
      for (auto& entry : textures) destroyTexture(entry.second);
      if (ImGui::GetIO().BackendRendererUserData) ImGui_ImplVulkan_Shutdown();
      destroySwapchain();
      if (renderPass) vkDestroyRenderPass(device, renderPass, nullptr);
      if (descriptors) vkDestroyDescriptorPool(device, descriptors, nullptr);
      for (auto& frame : frames) {
        for (auto& staging : frame.staging) destroyStaging(staging);
        if (frame.done) vkDestroyFence(device, frame.done, nullptr);
        if (frame.acquired) vkDestroySemaphore(device, frame.acquired, nullptr);
      }
      if (commandPool) vkDestroyCommandPool(device, commandPool, nullptr);
      vkDestroyDevice(device, nullptr);
    }
    if (surface) vkDestroySurfaceKHR(instance, surface, nullptr);
    if (instance) vkDestroyInstance(instance, nullptr);
  }

  void initialize() {
    if (!glfwVulkanSupported())
      throw std::runtime_error("Vulkan is unavailable. Install or update the GPU driver and Vulkan loader.");
    const auto createInstance = load<PFN_vkCreateInstance>(nullptr, "vkCreateInstance");
    const auto enumerateExtensions = load<PFN_vkEnumerateInstanceExtensionProperties>(
      nullptr, "vkEnumerateInstanceExtensionProperties");
    uint32_t count = 0;
    const auto required = glfwGetRequiredInstanceExtensions(&count);
    if (!required || !count)
      throw std::runtime_error("The current window system cannot create a Vulkan surface.");
    std::vector<const char*> extensions(required, required + count);
    const auto supported = enumerate<VkExtensionProperties>([&](auto* n, auto* values) {
      return enumerateExtensions(nullptr, n, values);
    });
    auto app = vkInfo<VkApplicationInfo>(VK_STRUCTURE_TYPE_APPLICATION_INFO);
    app.pApplicationName = "ImGui Studio";
    app.apiVersion = VK_API_VERSION_1_1;
    auto create = vkInfo<VkInstanceCreateInfo>(VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO);
    create.pApplicationInfo = &app;
    if (hasExtension(supported, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME)) {
      extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
      create.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    }
    create.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    create.ppEnabledExtensionNames = extensions.data();
    check(createInstance(&create, nullptr, &instance), "Create Vulkan 1.1 instance");
#define STUDIO_LOAD(name) name = load<PFN_##name>(instance, #name);
    STUDIO_VK_FUNCTIONS(STUDIO_LOAD)
#undef STUDIO_LOAD
    const auto loader = [](const char* name, void* data) {
      return reinterpret_cast<PFN_vkVoidFunction>(glfwGetInstanceProcAddress(
        static_cast<State*>(data)->instance, name));
    };
    if (!ImGui_ImplVulkan_LoadFunctions(VK_API_VERSION_1_1, loader, this))
      throw std::runtime_error("Dear ImGui could not load the required Vulkan functions.");
    check(glfwCreateWindowSurface(instance, window, nullptr, &surface), "Create Vulkan window surface");
    createDevice();
    createFrameResources();
  }

  void createDevice() {
    const auto devices = enumerate<VkPhysicalDevice>([&](auto* count, auto* values) {
      return vkEnumeratePhysicalDevices(instance, count, values);
    });
    int best = -1;
    bool portability = false;
    VkPhysicalDeviceProperties chosen{};
    for (auto candidate : devices) {
      VkPhysicalDeviceProperties properties{};
      vkGetPhysicalDeviceProperties(candidate, &properties);
      if (properties.apiVersion < VK_API_VERSION_1_1) continue;
      const auto extensions = enumerate<VkExtensionProperties>([&](auto* count, auto* values) {
        return vkEnumerateDeviceExtensionProperties(candidate, nullptr, count, values);
      });
      if (!hasExtension(extensions, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) continue;
      uint32_t count = 0;
      vkGetPhysicalDeviceQueueFamilyProperties(candidate, &count, nullptr);
      std::vector<VkQueueFamilyProperties> queues(count);
      vkGetPhysicalDeviceQueueFamilyProperties(candidate, &count, queues.data());
      std::optional<uint32_t> graphics, present;
      for (uint32_t i = 0; i < count; ++i) {
        if (!queues[i].queueCount) continue;
        VkBool32 support = VK_FALSE;
        check(vkGetPhysicalDeviceSurfaceSupportKHR(candidate, i, surface, &support), "Query Vulkan presentation");
        const bool draw = (queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
        if (draw && support) { graphics = present = i; break; }
        if (draw && !graphics) graphics = i;
        if (support && !present) present = i;
      }
      if (!graphics || !present) continue;
      const int score = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 :
                        properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 :
                        properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? 0 : 1;
      if (score <= best) continue;
      best = score;
      physical = candidate;
      chosen = properties;
      graphicsFamily = *graphics;
      presentFamily = *present;
      portability = hasExtension(extensions, portabilitySubset);
    }
    if (!physical) throw std::runtime_error(
      "No graphics device can present Vulkan 1.1 on this display. Check the GPU driver and window system.");
    constexpr float priority = 1.0f;
    std::array<VkDeviceQueueCreateInfo, 2> queues;
    size_t index = 0;
    for (const auto family : {graphicsFamily, presentFamily}) {
      if (index && family == graphicsFamily) break;
      auto& queue = queues[index++];
      queue = vkInfo<VkDeviceQueueCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO);
      queue.queueFamilyIndex = family;
      queue.queueCount = 1;
      queue.pQueuePriorities = &priority;
    }
    const char* extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME, portabilitySubset};
    auto create = vkInfo<VkDeviceCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO);
    create.queueCreateInfoCount = static_cast<uint32_t>(index);
    create.pQueueCreateInfos = queues.data();
    create.enabledExtensionCount = portability ? 2 : 1;
    create.ppEnabledExtensionNames = extensions;
    check(vkCreateDevice(physical, &create, nullptr, &device), "Create Vulkan device");
    vkGetDeviceQueue(device, graphicsFamily, 0, &graphicsQueue);
    vkGetDeviceQueue(device, presentFamily, 0, &presentQueue);
    vkGetPhysicalDeviceMemoryProperties(physical, &memory);
    VkFormatProperties format{};
    vkGetPhysicalDeviceFormatProperties(physical, textureFormat, &format);
    constexpr auto features = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT |
                              VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    linearBlit = (format.optimalTilingFeatures & features) == features;
    std::fprintf(stderr, "Studio renderer: Vulkan. Device: %s. GLFW platform: 0x%x\n",
                 chosen.deviceName, glfwGetPlatform());
  }

  void createFrameResources() {
    auto pool = vkInfo<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);
    pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool.queueFamilyIndex = graphicsFamily;
    check(vkCreateCommandPool(device, &pool, nullptr, &commandPool), "Create Vulkan command pool");
    auto allocate = vkInfo<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);
    allocate.commandPool = commandPool;
    allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocate.commandBufferCount = static_cast<uint32_t>(frames.size());
    std::array<VkCommandBuffer, frameCount> commands{};
    check(vkAllocateCommandBuffers(device, &allocate, commands.data()), "Allocate Vulkan command buffers");
    auto semaphore = vkInfo<VkSemaphoreCreateInfo>(VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO);
    auto fence = vkInfo<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);
    for (size_t i = 0; i < frames.size(); ++i) {
      auto& frame = frames[i];
      frame.commands = commands[i];
      check(vkCreateSemaphore(device, &semaphore, nullptr, &frame.acquired), "Create image acquisition semaphore");
      check(vkCreateFence(device, &fence, nullptr, &frame.done), "Create Vulkan frame fence");
    }
    constexpr uint32_t images = maxTextures + IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE;
    constexpr uint32_t samplers = IMGUI_IMPL_VULKAN_MINIMUM_SAMPLER_POOL_SIZE;
    const VkDescriptorPoolSize sizes[] = {
      {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, images}, {VK_DESCRIPTOR_TYPE_SAMPLER, samplers}
    };
    auto descriptor = vkInfo<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);
    descriptor.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    descriptor.maxSets = images + samplers;
    descriptor.poolSizeCount = std::size(sizes);
    descriptor.pPoolSizes = sizes;
    check(vkCreateDescriptorPool(device, &descriptor, nullptr, &descriptors), "Create texture descriptor pool");
  }
  void destroySwapchain() noexcept {
    for (const auto& image : images) {
      if (image.framebuffer) vkDestroyFramebuffer(device, image.framebuffer, nullptr);
      if (image.view) vkDestroyImageView(device, image.view, nullptr);
      if (image.presentReady) vkDestroySemaphore(device, image.presentReady, nullptr);
    }
    images.clear();
    if (swapchain) vkDestroySwapchainKHR(device, swapchain, nullptr);
    swapchain = {};
  }

  VkImageView createView(VkImage image, VkFormat format, uint32_t levels = 1) {
    auto info = vkInfo<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
    info.image = image;
    info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    info.format = format;
    info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, 1};
    VkImageView view{};
    check(vkCreateImageView(device, &info, nullptr, &view), "Create Vulkan image view");
    return view;
  }

  void createRenderPass(VkFormat format) {
    VkAttachmentDescription color{};
    color.format = format;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    const VkAttachmentReference attachment{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &attachment;
    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    auto info = vkInfo<VkRenderPassCreateInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO);
    info.attachmentCount = info.subpassCount = info.dependencyCount = 1;
    info.pAttachments = &color;
    info.pSubpasses = &subpass;
    info.pDependencies = &dependency;
    check(vkCreateRenderPass(device, &info, nullptr, &renderPass), "Create Vulkan render pass");
  }

  void initBackend(uint32_t count) {
    ImGui_ImplVulkan_InitInfo info{};
    info.ApiVersion = VK_API_VERSION_1_1;
    info.Instance = instance;
    info.PhysicalDevice = physical;
    info.Device = device;
    info.QueueFamily = graphicsFamily;
    info.Queue = graphicsQueue;
    info.DescriptorPool = descriptors;
    info.PipelineInfoMain.RenderPass = renderPass;
    info.MinImageCount = 2;
    info.ImageCount = count;
    info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    info.CheckVkResultFn = [](VkResult result) { check(result, "Dear ImGui Vulkan backend"); };
    if (!ImGui_ImplVulkan_Init(&info)) throw std::runtime_error("Cannot initialize Dear ImGui with Vulkan.");
    backendReady = true;
  }

  bool rebuild(int width, int height) {
    VkSurfaceCapabilitiesKHR caps{};
    check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps), "Query swapchain capabilities");
    auto size = caps.currentExtent;
    if (size.width == std::numeric_limits<uint32_t>::max()) {
      size.width = std::clamp(static_cast<uint32_t>(width), caps.minImageExtent.width, caps.maxImageExtent.width);
      size.height = std::clamp(static_cast<uint32_t>(height), caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (!size.width || !size.height) return false;
    auto formats = enumerate<VkSurfaceFormatKHR>([&](auto* n, auto* items) {
      return vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, n, items);
    });
    if (formats.empty()) throw std::runtime_error("The display does not expose a Vulkan surface format.");
    auto format = formats.front();
    if (format.format == VK_FORMAT_UNDEFINED) format.format = VK_FORMAT_B8G8R8A8_UNORM;
    for (const auto candidate : formats) {
      if (candidate.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR &&
          (candidate.format == VK_FORMAT_B8G8R8A8_UNORM || candidate.format == VK_FORMAT_R8G8B8A8_UNORM)) {
        format = candidate;
        break;
      }
    }
    if ((caps.maxImageCount && caps.maxImageCount < 2) ||
        !(caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT))
      throw std::runtime_error("The display cannot present the required Vulkan swapchain.");
    // With FIFO, a third image lets rendering continue while the compositor
    // scans out one image and queues another. Keep the in-flight frame budget.
    const uint32_t desired = std::min(std::max(3u, caps.minImageCount),
      caps.maxImageCount ? caps.maxImageCount : std::numeric_limits<uint32_t>::max());
    const auto previousCount = images.size();
    if (swapchain) {
      // Reconfiguration only. The normal frame loop waits on reusable frame fences.
      check(vkDeviceWaitIdle(device), "Wait for Vulkan swapchain replacement");
      completed = submitted;
      destroySwapchain();
    }
    if (renderFormat != format.format) {
      if (backendReady) ImGui_ImplVulkan_Shutdown();
      backendReady = false;
      if (renderPass) vkDestroyRenderPass(device, renderPass, nullptr);
      renderPass = {};
      createRenderPass(format.format);
      renderFormat = format.format;
    }
    auto create = vkInfo<VkSwapchainCreateInfoKHR>(VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR);
    create.surface = surface;
    create.minImageCount = desired;
    create.imageFormat = format.format;
    create.imageColorSpace = format.colorSpace;
    create.imageExtent = size;
    create.imageArrayLayers = 1;
    create.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    const uint32_t families[] = {graphicsFamily, presentFamily};
    if (graphicsFamily != presentFamily) {
      create.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
      create.queueFamilyIndexCount = 2;
      create.pQueueFamilyIndices = families;
    }
    create.preTransform = caps.currentTransform;
    for (auto alpha : {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                       VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR}) {
      if (caps.supportedCompositeAlpha & alpha) { create.compositeAlpha = alpha; break; }
    }
    create.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    create.clipped = VK_TRUE;
    check(vkCreateSwapchainKHR(device, &create, nullptr, &swapchain), "Create Vulkan swapchain");
    const auto targets = enumerate<VkImage>([&](auto* count, auto* values) {
      return vkGetSwapchainImagesKHR(device, swapchain, count, values);
    });
    if (targets.size() < 2) throw std::runtime_error("The Vulkan swapchain returned too few images.");
    images.resize(targets.size());
    const auto semaphore = vkInfo<VkSemaphoreCreateInfo>(VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO);
    for (size_t i = 0; i < images.size(); ++i) {
      auto& image = images[i];
      image.view = createView(targets[i], renderFormat);
      auto framebuffer = vkInfo<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);
      framebuffer.renderPass = renderPass;
      framebuffer.attachmentCount = framebuffer.layers = 1;
      framebuffer.pAttachments = &image.view;
      framebuffer.width = size.width;
      framebuffer.height = size.height;
      check(vkCreateFramebuffer(device, &framebuffer, nullptr, &image.framebuffer), "Create Vulkan framebuffer");
      check(vkCreateSemaphore(device, &semaphore, nullptr, &image.presentReady), "Create presentation semaphore");
    }
    if (backendReady && images.size() != previousCount) {
      ImGui_ImplVulkan_Shutdown();
      backendReady = false;
    }
    if (!backendReady) initBackend(static_cast<uint32_t>(images.size()));
    extent = size;
    windowWidth = width;
    windowHeight = height;
    swapchainDirty = false;
    return true;
  }

  void recoverSurface() {
    check(vkDeviceWaitIdle(device), "Wait for Vulkan surface recovery");
    completed = submitted;
    destroySwapchain();
    vkDestroySurfaceKHR(instance, surface, nullptr);
    surface = {};
    check(glfwCreateWindowSurface(instance, window, nullptr, &surface), "Recreate Vulkan window surface");
    VkBool32 support = VK_FALSE;
    check(vkGetPhysicalDeviceSurfaceSupportKHR(physical, presentFamily, surface, &support),
          "Check presentation on the replacement surface");
    if (!support) throw std::runtime_error("Vulkan can no longer present on this display. Reopen Studio.");
    surfaceLost = false;
    swapchainDirty = true;
  }

  void collectTextures() {
    for (auto it = textures.begin(); it != textures.end();) {
      if (!it->second.retired || it->second.pending || it->second.lastUse > completed) {
        ++it;
        continue;
      }
      destroyTexture(it->second);
      it = textures.erase(it);
    }
  }

  void prepareSlot() {
    auto& frame = frames[frameIndex];
    if (frame.serial) {
      check(vkWaitForFences(device, 1, &frame.done, VK_TRUE, UINT64_MAX), "Wait for Vulkan frame");
      completed = std::max(completed, frame.serial);
      frame.serial = 0;
      for (auto& staging : frame.staging) staging.used = 0;
      // Keep small upload arenas hot without retaining the peak of rare large imports.
      std::erase_if(frame.staging, [&](auto& staging) {
        if (staging.capacity <= 8 * 1024 * 1024) return false;
        destroyStaging(staging);
        return true;
      });
      collectTextures();
    }
  }

  bool beginFrame() {
    prepareSlot();
    int width = 0, height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    if (width <= 0 || height <= 0 || glfwGetWindowAttrib(window, GLFW_ICONIFIED)) return false;
    if (surfaceLost) recoverSurface();
    if (swapchainDirty || windowWidth != width || windowHeight != height) {
      try {
        if (!rebuild(width, height)) return false;
      } catch (const VulkanError& error) {
        if (error.result != VK_ERROR_SURFACE_LOST_KHR) throw;
        surfaceLost = true;
        return false;
      }
    }
    ImGui_ImplVulkan_NewFrame();
    return true;
  }
  uint32_t memoryType(uint32_t supported, VkMemoryPropertyFlags required, VkMemoryPropertyFlags preferred = 0) {
    std::optional<uint32_t> fallback;
    for (uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
      const auto flags = memory.memoryTypes[i].propertyFlags;
      if (!(supported & (1u << i)) || (flags & required) != required) continue;
      if ((flags & preferred) == preferred) return i;
      if (!fallback) fallback = i;
    }
    if (fallback) return *fallback;
    throw std::runtime_error("The Vulkan device has no compatible memory type.");
  }

  VkDeviceMemory allocateMemory(const VkMemoryRequirements& limits, uint32_t type) {
    auto allocate = vkInfo<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);
    allocate.allocationSize = limits.size;
    allocate.memoryTypeIndex = type;
    VkDeviceMemory allocation{};
    check(vkAllocateMemory(device, &allocate, nullptr, &allocation), "Allocate Vulkan graphics memory");
    return allocation;
  }

  void destroyTexture(Texture& texture) noexcept {
    if (texture.descriptor) vkFreeDescriptorSets(device, descriptors, 1, &texture.descriptor);
    if (texture.view) vkDestroyImageView(device, texture.view, nullptr);
    if (texture.image) vkDestroyImage(device, texture.image, nullptr);
    if (texture.memory) {
      vkFreeMemory(device, texture.memory, nullptr);
      textureBytes -= texture.allocatedBytes;
    }
  }

  void destroyStaging(Staging& staging) noexcept {
    if (staging.mapping) vkUnmapMemory(device, staging.memory);
    if (staging.buffer) vkDestroyBuffer(device, staging.buffer, nullptr);
    if (staging.memory) vkFreeMemory(device, staging.memory, nullptr);
    staging = {};
  }

  Staging* stagingFor(VkDeviceSize bytes) {
    auto& blocks = frames[frameIndex].staging;
    for (auto& block : blocks)
      if (block.capacity - block.used >= bytes) return &block;
    VkDeviceSize reserved = 0;
    for (const auto& block : blocks) reserved += block.capacity;
    if (bytes > stagingLimit - reserved) return nullptr;
    auto& block = blocks.emplace_back();
    try {
      block.capacity = std::min(stagingLimit - reserved, std::max<VkDeviceSize>(2u * 1024 * 1024, bytes));
      auto create = vkInfo<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);
      create.size = block.capacity;
      create.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
      check(vkCreateBuffer(device, &create, nullptr, &block.buffer), "Create Vulkan staging buffer");
      VkMemoryRequirements limits{};
      vkGetBufferMemoryRequirements(device, block.buffer, &limits);
      const auto type = memoryType(limits.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
                                   VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
      block.coherent = (memory.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0;
      block.memory = allocateMemory(limits, type);
      check(vkBindBufferMemory(device, block.buffer, block.memory, 0), "Bind Vulkan staging memory");
      void* mapping = nullptr;
      check(vkMapMemory(device, block.memory, 0, VK_WHOLE_SIZE, 0, &mapping), "Map Vulkan staging memory");
      block.mapping = static_cast<unsigned char*>(mapping);
    } catch (...) {
      destroyStaging(block);
      blocks.pop_back();
      throw;
    }
    return &block;
  }

  ImTextureID upload(const unsigned char* pixels, int width, int height, bool mipmaps) {
    if (!backendReady) return 0;
    prepareSlot();
    if (textures.size() >= maxTextures) return 0;
    const auto bytes = static_cast<VkDeviceSize>(width) * height * 4;
    auto* staging = stagingFor(bytes);
    if (!staging) return 0;
    Texture texture;
    texture.size = {static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
    if (mipmaps && linearBlit) texture.levels = std::bit_width(std::max(texture.size.width, texture.size.height));
    auto create = vkInfo<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);
    create.imageType = VK_IMAGE_TYPE_2D;
    create.format = textureFormat;
    create.extent = {texture.size.width, texture.size.height, 1};
    create.mipLevels = texture.levels;
    create.arrayLayers = 1;
    create.samples = VK_SAMPLE_COUNT_1_BIT;
    create.tiling = VK_IMAGE_TILING_OPTIMAL;
    create.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (texture.levels > 1) create.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    try {
      check(vkCreateImage(device, &create, nullptr, &texture.image), "Create Vulkan texture");
      VkMemoryRequirements limits{};
      vkGetImageMemoryRequirements(device, texture.image, &limits);
      if (limits.size > textureMemoryLimit - textureBytes) {
        destroyTexture(texture);
        return 0;
      }
      texture.memory = allocateMemory(limits, memoryType(limits.memoryTypeBits, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT));
      texture.allocatedBytes = limits.size;
      textureBytes += limits.size;
      check(vkBindImageMemory(device, texture.image, texture.memory, 0), "Bind Vulkan texture memory");
      texture.view = createView(texture.image, textureFormat, texture.levels);
      texture.descriptor = ImGui_ImplVulkan_AddTexture(texture.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      const auto id = std::bit_cast<ImTextureID>(texture.descriptor);
      texture.pending = true;
      auto it = textures.emplace(id, texture).first;
      try {
        uploads.push_back({id, staging->buffer, staging->used});
      } catch (...) {
        textures.erase(it);
        throw;
      }
      std::memcpy(staging->mapping + staging->used, pixels, static_cast<size_t>(bytes));
      staging->used += bytes;
      return id;
    } catch (...) {
      destroyTexture(texture);
      throw;
    }
  }

  void transition(VkCommandBuffer commands, const Texture& texture, uint32_t first, uint32_t count,
                  VkImageLayout from, VkImageLayout to, VkAccessFlags src, VkAccessFlags dst,
                  VkPipelineStageFlags before, VkPipelineStageFlags after) {
    auto barrier = vkInfo<VkImageMemoryBarrier>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER);
    barrier.srcAccessMask = src;
    barrier.dstAccessMask = dst;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = texture.image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, first, count, 0, 1};
    vkCmdPipelineBarrier(commands, before, after, 0, 0, nullptr, 0, nullptr, 1, &barrier);
  }

  void copyTexture(VkCommandBuffer commands, const Texture& texture, const Upload& upload) {
    constexpr auto readOnly = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    constexpr auto send = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    constexpr auto receive = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    constexpr auto transfer = VK_PIPELINE_STAGE_TRANSFER_BIT;
    constexpr auto shader = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    transition(commands, texture, 0, texture.levels, VK_IMAGE_LAYOUT_UNDEFINED, receive, 0,
               VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, transfer);
    VkBufferImageCopy region{};
    region.bufferOffset = upload.offset;
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {texture.size.width, texture.size.height, 1};
    vkCmdCopyBufferToImage(commands, upload.staging, texture.image, receive, 1, &region);

    int width = static_cast<int>(texture.size.width), height = static_cast<int>(texture.size.height);
    for (uint32_t level = 1; level < texture.levels; ++level) {
      transition(commands, texture, level - 1, 1, receive, send, VK_ACCESS_TRANSFER_WRITE_BIT,
                 VK_ACCESS_TRANSFER_READ_BIT, transfer, transfer);
      const int nextWidth = std::max(1, width / 2), nextHeight = std::max(1, height / 2);
      VkImageBlit blit{};
      blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1};
      blit.srcOffsets[1] = {width, height, 1};
      blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
      blit.dstOffsets[1] = {nextWidth, nextHeight, 1};
      vkCmdBlitImage(commands, texture.image, send, texture.image, receive, 1, &blit, VK_FILTER_LINEAR);
      transition(commands, texture, level - 1, 1, send, readOnly, VK_ACCESS_TRANSFER_READ_BIT,
                 VK_ACCESS_SHADER_READ_BIT, transfer, shader);
      width = nextWidth;
      height = nextHeight;
    }
    transition(commands, texture, texture.levels - 1, 1, receive, readOnly, VK_ACCESS_TRANSFER_WRITE_BIT,
               VK_ACCESS_SHADER_READ_BIT, transfer, shader);
  }

  bool handleSurfaceResult(VkResult result, const char* operation) {
    if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) return true;
    if (result == VK_ERROR_OUT_OF_DATE_KHR) swapchainDirty = true;
    else if (result == VK_ERROR_SURFACE_LOST_KHR) surfaceLost = true;
    else if (result != VK_TIMEOUT && result != VK_NOT_READY) check(result, operation);
    return false;
  }

  bool present(ImDrawData* data, ImVec4 background) {
    auto& frame = frames[frameIndex];
    uint32_t index = 0;
    auto result = vkAcquireNextImageKHR(device, swapchain, 50'000'000, frame.acquired, {}, &index);
    if (!handleSurfaceResult(result, "Acquire Vulkan swapchain image")) return false;
    auto& image = images[index];

    check(vkResetCommandBuffer(frame.commands, 0), "Reset Vulkan frame commands");
    auto begin = vkInfo<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(frame.commands, &begin), "Begin Vulkan frame commands");
    for (const auto& block : frame.staging) {
      if (!block.used || block.coherent) continue;
      auto range = vkInfo<VkMappedMemoryRange>(VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE);
      range.memory = block.memory;
      range.size = VK_WHOLE_SIZE;
      check(vkFlushMappedMemoryRanges(device, 1, &range), "Flush Vulkan image upload");
    }
    for (const auto& upload : uploads) {
      auto& texture = textures.at(upload.id);
      if (!texture.retired) copyTexture(frame.commands, texture, upload);
      texture.pending = false;
    }
    uploads.clear();
    const VkClearValue clear{{{background.x, background.y, background.z, background.w}}};
    auto pass = vkInfo<VkRenderPassBeginInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO);
    pass.renderPass = renderPass;
    pass.framebuffer = image.framebuffer;
    pass.renderArea.extent = extent;
    pass.clearValueCount = 1;
    pass.pClearValues = &clear;
    vkCmdBeginRenderPass(frame.commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
    ImGui_ImplVulkan_RenderDrawData(data, frame.commands);
    vkCmdEndRenderPass(frame.commands);
    check(vkEndCommandBuffer(frame.commands), "End Vulkan frame commands");

    const VkPipelineStageFlags wait = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    auto submit = vkInfo<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);
    submit.waitSemaphoreCount = submit.commandBufferCount = submit.signalSemaphoreCount = 1;
    submit.pWaitSemaphores = &frame.acquired;
    submit.pWaitDstStageMask = &wait;
    submit.pCommandBuffers = &frame.commands;
    submit.pSignalSemaphores = &image.presentReady;
    check(vkResetFences(device, 1, &frame.done), "Reset Vulkan frame fence");
    check(vkQueueSubmit(graphicsQueue, 1, &submit, frame.done), "Submit Vulkan frame");
    frame.serial = ++submitted;
    frameIndex = (frameIndex + 1) % frames.size();

    auto present = vkInfo<VkPresentInfoKHR>(VK_STRUCTURE_TYPE_PRESENT_INFO_KHR);
    present.waitSemaphoreCount = present.swapchainCount = 1;
    present.pWaitSemaphores = &image.presentReady;
    present.pSwapchains = &swapchain;
    present.pImageIndices = &index;
    return handleSurfaceResult(vkQueuePresentKHR(presentQueue, &present), "Present Vulkan frame");
  }
};

VulkanRenderer::VulkanRenderer(GLFWwindow* window) : state_(std::make_unique<State>(window)) {
  state_->initialize();
}

VulkanRenderer::~VulkanRenderer() = default;

uint64_t VulkanRenderer::submittedSerial() const { return state_->submitted; }
uint64_t VulkanRenderer::completedSerial() const { return state_->completed; }

bool VulkanRenderer::beginFrame() { return state_->beginFrame(); }

bool VulkanRenderer::present(ImDrawData* data, ImVec4 background) { return state_->present(data, background); }

void VulkanRenderer::resetFonts() {
  if (!state_->backendReady) return;
  check(state_->vkDeviceWaitIdle(state_->device), "Wait for the old Vulkan font atlas");
}

ImTextureID VulkanRenderer::upload(const unsigned char* pixels, int width, int height, bool mipmaps) {
  return state_->upload(pixels, width, height, mipmaps);
}

void VulkanRenderer::retire(ImTextureID id) noexcept {
  if (auto it = state_->textures.find(id); it != state_->textures.end()) {
    it->second.retired = true;
    it->second.lastUse = state_->submitted;
  }
}

} // namespace ImGuiStudio

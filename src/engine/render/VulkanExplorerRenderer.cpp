#include "engine/render/VulkanExplorerRenderer.hpp"

#include "engine/core/Log.hpp"
#include "engine/terrain/PlanetHeightfield.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define VK_USE_PLATFORM_WIN32_KHR
#include <windows.h>
#endif

#include <vulkan/vulkan.h>

namespace oc {
namespace {

constexpr u32 kMaxFramesInFlight = 2;

struct PlanetSurfaceUniforms {
  float planetCenter[3];
  float planetRadius;
  float sunDirection[3];
  float atmosphereHeight;
  float cameraForward[3];
  float altitude;
  float cameraRight[3];
  float atmosphereDensity;
  float cameraUp[3];
  float verticalFov;
  float viewport[2];
  u32 planetType;
  u32 starClass;
  float starLuminosity;
  u32 terrainSeedLo;
  u32 terrainSeedHi;
  u32 surfaceBand;
  float climate[4];
  float terrainA[4];
  float terrainB[4];
  float terrainC[4];
};

struct QueueFamilyIndices {
  std::optional<u32> graphics;
  std::optional<u32> present;

  bool complete() const {
    return graphics.has_value() && present.has_value();
  }
};

struct SwapchainSupport {
  VkSurfaceCapabilitiesKHR capabilities{};
  std::vector<VkSurfaceFormatKHR> formats;
  std::vector<VkPresentModeKHR> presentModes;
};

struct GpuBuffer {
  VkBuffer buffer{VK_NULL_HANDLE};
  VkDeviceMemory memory{VK_NULL_HANDLE};
  VkDeviceSize size{};
};

struct GpuTerrainPatch {
  GpuBuffer vertexBuffer{};
  GpuBuffer indexBuffer{};
  GpuBuffer instanceBuffer{};
  u32 indexCount{};
  u32 instanceCount{};
  u64 lastUsedFrame{};
};

struct PendingUploadBatch {
  GpuBuffer stagingBuffer{};
  VkCommandBuffer commandBuffer{VK_NULL_HANDLE};
  VkFence fence{VK_NULL_HANDLE};
};

std::vector<char> readBinaryFile(const std::string& path) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file) {
    return {};
  }

  const std::streamsize size = file.tellg();
  if (size <= 0) {
    return {};
  }

  std::vector<char> buffer(static_cast<std::size_t>(size));
  file.seekg(0, std::ios::beg);
  file.read(buffer.data(), size);
  return buffer;
}

std::string shaderDirectory() {
#ifdef OC_SHADER_OUTPUT_DIR
  return OC_SHADER_OUTPUT_DIR;
#else
  return "shaders";
#endif
}

#if defined(_WIN32)
std::string executableShaderDirectory() {
  wchar_t path[MAX_PATH]{};
  const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
  if (length == 0 || length >= MAX_PATH) {
    return {};
  }

  std::wstring wpath(path, length);
  const std::size_t slash = wpath.find_last_of(L"\\/");
  if (slash == std::wstring::npos) {
    return {};
  }

  const std::wstring directory = wpath.substr(0, slash);
  const std::wstring shaderDirectory = directory + L"\\shaders";
  const int bytesNeeded = WideCharToMultiByte(CP_UTF8, 0, shaderDirectory.c_str(), -1, nullptr, 0, nullptr, nullptr);
  if (bytesNeeded <= 0) {
    return {};
  }

  std::string utf8(static_cast<std::size_t>(bytesNeeded - 1), '\0');
  WideCharToMultiByte(CP_UTF8, 0, shaderDirectory.c_str(), -1, utf8.data(), bytesNeeded, nullptr, nullptr);
  return utf8;
}
#endif

std::string findShaderPath(const char* fileName) {
  std::vector<std::string> candidates = {
    shaderDirectory() + "/" + fileName,
    std::string("shaders/") + fileName,
    std::string("../shaders/") + fileName
  };
#if defined(_WIN32)
  const std::string exeShaderDir = executableShaderDirectory();
  if (!exeShaderDir.empty()) {
    candidates.insert(candidates.begin(), exeShaderDir + "/" + fileName);
  }
#endif
  for (const std::string& candidate : candidates) {
    std::ifstream probe(candidate, std::ios::binary);
    if (probe) {
      return candidate;
    }
  }
  return candidates.empty() ? std::string(fileName) : candidates.front();
}

VkShaderModule createShaderModule(VkDevice device, const std::vector<char>& code) {
  if (code.empty()) {
    return VK_NULL_HANDLE;
  }

  VkShaderModuleCreateInfo createInfo{};
  createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  createInfo.codeSize = code.size();
  createInfo.pCode = reinterpret_cast<const u32*>(code.data());

  VkShaderModule module = VK_NULL_HANDLE;
  if (vkCreateShaderModule(device, &createInfo, nullptr, &module) != VK_SUCCESS) {
    return VK_NULL_HANDLE;
  }
  return module;
}

u32 planetTypeToUint(PlanetType type) {
  return static_cast<u32>(type);
}

u32 starClassToUint(StarClass starClass) {
  return static_cast<u32>(starClass);
}

} // namespace

class VulkanExplorerRendererImpl {
public:
  VulkanExplorerRendererImpl() = default;
  bool initialize(
    void* windowHandle,
    u32 width,
    u32 height,
    TerrainStreamingConfig terrainConfig) {
    windowHandle_ = windowHandle;
    width_ = std::max<u32>(1, width);
    height_ = std::max<u32>(1, height);
    terrainConfig_ = terrainConfig;
    terrainStreamer_.setConfig(terrainConfig_);

    if (!createInstance()) {
      return false;
    }
    if (!createSurface()) {
      return false;
    }
    if (!pickPhysicalDevice()) {
      return false;
    }
    if (!createLogicalDevice()) {
      return false;
    }
    if (!createSwapchain()) {
      return false;
    }
    if (!createImageViews()) {
      return false;
    }
    if (!createDepthResources()) {
      return false;
    }
    if (!createRenderPass()) {
      return false;
    }
    if (!createDescriptorSetLayout()) {
      return false;
    }
    if (!createGraphicsPipeline()) {
      return false;
    }
    if (!createFramebuffers()) {
      return false;
    }
    if (!createCommandPool()) {
      return false;
    }
    if (!createUniformBuffers()) {
      return false;
    }
    if (!createDescriptorPool()) {
      return false;
    }
    if (!createDescriptorSets()) {
      return false;
    }
    if (!createCommandBuffers()) {
      return false;
    }
    if (!createSyncObjects()) {
      return false;
    }

    ready_ = true;
    logInfo("vulkan explorer renderer ready");
    return true;
  }

  void shutdown() {
    if (device_ != VK_NULL_HANDLE) {
      vkDeviceWaitIdle(device_);
    }

    terrainStreamer_.clear();
    for (PendingUploadBatch& batch : pendingUploadBatches_) {
      destroyBuffer(batch.stagingBuffer);
      if (batch.commandBuffer != VK_NULL_HANDLE && commandPool_ != VK_NULL_HANDLE) {
        vkFreeCommandBuffers(device_, commandPool_, 1, &batch.commandBuffer);
      }
      if (batch.fence != VK_NULL_HANDLE) {
        vkDestroyFence(device_, batch.fence, nullptr);
      }
    }
    pendingUploadBatches_.clear();
    for (auto& [hash, patch] : gpuTerrainPatches_) {
      (void)hash;
      destroyGpuPatch(patch);
    }
    gpuTerrainPatches_.clear();

    for (u32 i = 0; i < kMaxFramesInFlight; ++i) {
      if (uniformBuffersMapped_[i] != nullptr) {
        vkUnmapMemory(device_, uniformBuffersMemory_[i]);
        uniformBuffersMapped_[i] = nullptr;
      }
      if (uniformBuffers_[i] != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, uniformBuffers_[i], nullptr);
        uniformBuffers_[i] = VK_NULL_HANDLE;
      }
      if (uniformBuffersMemory_[i] != VK_NULL_HANDLE) {
        vkFreeMemory(device_, uniformBuffersMemory_[i], nullptr);
        uniformBuffersMemory_[i] = VK_NULL_HANDLE;
      }
    }

    for (u32 i = 0; i < kMaxFramesInFlight; ++i) {
      if (imageAvailable_[i] != VK_NULL_HANDLE) {
        vkDestroySemaphore(device_, imageAvailable_[i], nullptr);
        imageAvailable_[i] = VK_NULL_HANDLE;
      }
      if (renderFinished_[i] != VK_NULL_HANDLE) {
        vkDestroySemaphore(device_, renderFinished_[i], nullptr);
        renderFinished_[i] = VK_NULL_HANDLE;
      }
      if (inFlight_[i] != VK_NULL_HANDLE) {
        vkDestroyFence(device_, inFlight_[i], nullptr);
        inFlight_[i] = VK_NULL_HANDLE;
      }
    }

    if (commandPool_ != VK_NULL_HANDLE) {
      vkDestroyCommandPool(device_, commandPool_, nullptr);
      commandPool_ = VK_NULL_HANDLE;
    }

    for (auto framebuffer : framebuffers_) {
      vkDestroyFramebuffer(device_, framebuffer, nullptr);
    }
    framebuffers_.clear();

    destroyDepthResources();

    if (instancePipeline_ != VK_NULL_HANDLE) {
      vkDestroyPipeline(device_, instancePipeline_, nullptr);
      instancePipeline_ = VK_NULL_HANDLE;
    }
    if (terrainPipeline_ != VK_NULL_HANDLE) {
      vkDestroyPipeline(device_, terrainPipeline_, nullptr);
      terrainPipeline_ = VK_NULL_HANDLE;
    }
    if (pipeline_ != VK_NULL_HANDLE) {
      vkDestroyPipeline(device_, pipeline_, nullptr);
      pipeline_ = VK_NULL_HANDLE;
    }
    if (pipelineLayout_ != VK_NULL_HANDLE) {
      vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
      pipelineLayout_ = VK_NULL_HANDLE;
    }
    if (renderPass_ != VK_NULL_HANDLE) {
      vkDestroyRenderPass(device_, renderPass_, nullptr);
      renderPass_ = VK_NULL_HANDLE;
    }

    for (auto imageView : swapchainImageViews_) {
      vkDestroyImageView(device_, imageView, nullptr);
    }
    swapchainImageViews_.clear();

    if (swapchain_ != VK_NULL_HANDLE) {
      vkDestroySwapchainKHR(device_, swapchain_, nullptr);
      swapchain_ = VK_NULL_HANDLE;
    }

    if (descriptorPool_ != VK_NULL_HANDLE) {
      vkDestroyDescriptorPool(device_, descriptorPool_, nullptr);
      descriptorPool_ = VK_NULL_HANDLE;
    }
    if (descriptorSetLayout_ != VK_NULL_HANDLE) {
      vkDestroyDescriptorSetLayout(device_, descriptorSetLayout_, nullptr);
      descriptorSetLayout_ = VK_NULL_HANDLE;
    }

    if (device_ != VK_NULL_HANDLE) {
      vkDestroyDevice(device_, nullptr);
      device_ = VK_NULL_HANDLE;
    }

    if (surface_ != VK_NULL_HANDLE) {
      vkDestroySurfaceKHR(instance_, surface_, nullptr);
      surface_ = VK_NULL_HANDLE;
    }

    if (instance_ != VK_NULL_HANDLE) {
      vkDestroyInstance(instance_, nullptr);
      instance_ = VK_NULL_HANDLE;
    }

    ready_ = false;
  }

  void resize(u32 width, u32 height) {
    if (!ready_) {
      return;
    }

    const u32 nextWidth = std::max<u32>(1, width);
    const u32 nextHeight = std::max<u32>(1, height);
    if (nextWidth == width_ && nextHeight == height_) {
      return;
    }

    width_ = nextWidth;
    height_ = nextHeight;
    recreateSwapchain();
  }

  bool render(const SurfaceExplorerScene& scene) {
    if (!ready_ || scene.planet == nullptr) {
      return false;
    }

    vkWaitForFences(device_, 1, &inFlight_[currentFrame_], VK_TRUE, UINT64_MAX);

    TerrainViewRequest terrainRequest;
    terrainRequest.observerUnit = normalized(-scene.planetCenterMeters);
    terrainRequest.cameraForward = scene.cameraBasis.forward;
    terrainRequest.planetCenterFromCameraMeters = scene.planetCenterMeters;
    terrainRequest.observerAltitudeMeters = scene.altitudeMeters;
    terrainRequest.verticalFovRadians = scene.projection.verticalFovRadians;
    terrainRequest.viewportHeight = scene.projection.height;
    terrainRequest.maxLevel = terrainConfig_.maxLevel;
    terrainRequest.maxPatches = terrainConfig_.maxVisiblePatches;
    terrainRequest.targetScreenErrorPixels = terrainConfig_.targetScreenErrorPixels;

    if (planetHasSolidTerrain(scene.planet->type)) {
      terrainStreamer_.update(*scene.planet, terrainRequest);
      syncGpuTerrainPatches();
    } else {
      terrainStreamer_.clear();
      terrainStats_ = {};
    }

    u32 imageIndex = 0;
    VkResult acquireResult = vkAcquireNextImageKHR(
      device_,
      swapchain_,
      UINT64_MAX,
      imageAvailable_[currentFrame_],
      VK_NULL_HANDLE,
      &imageIndex);

    if (acquireResult == VK_ERROR_OUT_OF_DATE_KHR) {
      recreateSwapchain();
      return true;
    }
    if (acquireResult != VK_SUCCESS && acquireResult != VK_SUBOPTIMAL_KHR) {
      logError("vulkan failed to acquire swapchain image");
      return false;
    }

    updateUniforms(scene);
    recordCommandBuffer(imageIndex);

    VkSemaphore waitSemaphores[] = {imageAvailable_[currentFrame_]};
    VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
    VkSemaphore signalSemaphores[] = {renderFinished_[currentFrame_]};

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = waitSemaphores;
    submitInfo.pWaitDstStageMask = waitStages;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffers_[currentFrame_];
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = signalSemaphores;

    vkResetFences(device_, 1, &inFlight_[currentFrame_]);
    if (vkQueueSubmit(graphicsQueue_, 1, &submitInfo, inFlight_[currentFrame_]) != VK_SUCCESS) {
      logError("vulkan failed to submit draw");
      return false;
    }

    pendingImageIndex_ = imageIndex;
    frameSubmitted_ = true;
    ++renderFrameIndex_;
    return true;
  }

  void present() {
    if (!ready_ || !frameSubmitted_) {
      return;
    }

    VkSemaphore signalSemaphores[] = {renderFinished_[currentFrame_]};
    VkSwapchainKHR swapchains[] = {swapchain_};
    u32 imageIndex = pendingImageIndex_;

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = signalSemaphores;
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = swapchains;
    presentInfo.pImageIndices = &imageIndex;

    const VkResult presentResult = vkQueuePresentKHR(presentQueue_, &presentInfo);
    if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR) {
      recreateSwapchain();
    } else if (presentResult != VK_SUCCESS) {
      logError("vulkan failed to present frame");
    }

    currentFrame_ = (currentFrame_ + 1) % kMaxFramesInFlight;
    frameSubmitted_ = false;
  }

  bool isReady() const {
    return ready_;
  }

  TerrainStreamingStats terrainStats() const {
    return terrainStats_;
  }

private:
  bool createInstance() {
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "Observable Cosmos Explorer";
    appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.pEngineName = "Observable Cosmos";
    appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_2;

    std::vector<const char*> extensions = {
      VK_KHR_SURFACE_EXTENSION_NAME,
#if defined(_WIN32)
      VK_KHR_WIN32_SURFACE_EXTENSION_NAME
#endif
    };

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = static_cast<u32>(extensions.size());
    createInfo.ppEnabledExtensionNames = extensions.data();

    if (vkCreateInstance(&createInfo, nullptr, &instance_) != VK_SUCCESS) {
      logError("failed to create vulkan instance for explorer");
      return false;
    }
    return true;
  }

  bool createSurface() {
#if defined(_WIN32)
    VkWin32SurfaceCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    createInfo.hinstance = GetModuleHandleW(nullptr);
    createInfo.hwnd = static_cast<HWND>(windowHandle_);
    if (vkCreateWin32SurfaceKHR(instance_, &createInfo, nullptr, &surface_) != VK_SUCCESS) {
      logError("failed to create Win32 vulkan surface");
      return false;
    }
    return true;
#else
    logError("vulkan explorer surface is only implemented on Windows");
    return false;
#endif
  }

  bool pickPhysicalDevice() {
    u32 deviceCount = 0;
    vkEnumeratePhysicalDevices(instance_, &deviceCount, nullptr);
    if (deviceCount == 0) {
      logError("no vulkan physical devices found");
      return false;
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(instance_, &deviceCount, devices.data());

    for (VkPhysicalDevice device : devices) {
      QueueFamilyIndices indices = findQueueFamilies(device);
      if (!indices.complete()) {
        continue;
      }

      const SwapchainSupport support = querySwapchainSupport(device);
      if (support.formats.empty() || support.presentModes.empty()) {
        continue;
      }

      VkPhysicalDeviceProperties properties{};
      vkGetPhysicalDeviceProperties(device, &properties);
      physicalDevice_ = device;
      queueIndices_ = indices;
      {
        std::ostringstream stream;
        stream << "vulkan explorer using device: " << properties.deviceName;
        logInfo(stream.str());
      }
      return true;
    }

    logError("no suitable vulkan physical device found");
    return false;
  }

  bool createLogicalDevice() {
    std::set<u32> uniqueFamilies = {queueIndices_.graphics.value(), queueIndices_.present.value()};
    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
    float queuePriority = 1.0f;
    for (u32 family : uniqueFamilies) {
      VkDeviceQueueCreateInfo queueCreateInfo{};
      queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
      queueCreateInfo.queueFamilyIndex = family;
      queueCreateInfo.queueCount = 1;
      queueCreateInfo.pQueuePriorities = &queuePriority;
      queueCreateInfos.push_back(queueCreateInfo);
    }

    VkPhysicalDeviceFeatures deviceFeatures{};

    const char* deviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.queueCreateInfoCount = static_cast<u32>(queueCreateInfos.size());
    createInfo.pQueueCreateInfos = queueCreateInfos.data();
    createInfo.pEnabledFeatures = &deviceFeatures;
    createInfo.enabledExtensionCount = 1;
    createInfo.ppEnabledExtensionNames = deviceExtensions;

    if (vkCreateDevice(physicalDevice_, &createInfo, nullptr, &device_) != VK_SUCCESS) {
      logError("failed to create vulkan logical device");
      return false;
    }

    vkGetDeviceQueue(device_, queueIndices_.graphics.value(), 0, &graphicsQueue_);
    vkGetDeviceQueue(device_, queueIndices_.present.value(), 0, &presentQueue_);
    return true;
  }

  SwapchainSupport querySwapchainSupport(VkPhysicalDevice device) const {
    SwapchainSupport support;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface_, &support.capabilities);

    u32 formatCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface_, &formatCount, nullptr);
    if (formatCount > 0) {
      support.formats.resize(formatCount);
      vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface_, &formatCount, support.formats.data());
    }

    u32 presentCount = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface_, &presentCount, nullptr);
    if (presentCount > 0) {
      support.presentModes.resize(presentCount);
      vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface_, &presentCount, support.presentModes.data());
    }
    return support;
  }

  QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device) const {
    QueueFamilyIndices indices;
    u32 familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, families.data());

    for (u32 i = 0; i < familyCount; ++i) {
      if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
        indices.graphics = i;
      }

      VkBool32 presentSupport = VK_FALSE;
      vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface_, &presentSupport);
      if (presentSupport == VK_TRUE) {
        indices.present = i;
      }
    }
    return indices;
  }

  VkSurfaceFormatKHR chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& formats) const {
    for (const auto& format : formats) {
      if (format.format == VK_FORMAT_B8G8R8A8_UNORM && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
        return format;
      }
    }
    return formats.front();
  }

  VkPresentModeKHR chooseSwapPresentMode(const std::vector<VkPresentModeKHR>& modes) const {
    for (VkPresentModeKHR mode : modes) {
      if (mode == VK_PRESENT_MODE_MAILBOX_KHR) {
        return mode;
      }
    }
    return VK_PRESENT_MODE_FIFO_KHR;
  }

  VkExtent2D chooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities) const {
    if (capabilities.currentExtent.width != std::numeric_limits<u32>::max()) {
      return capabilities.currentExtent;
    }

    VkExtent2D extent{width_, height_};
    extent.width = std::clamp(extent.width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
    extent.height = std::clamp(extent.height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);
    return extent;
  }

  bool createSwapchain() {
    const SwapchainSupport support = querySwapchainSupport(physicalDevice_);
    const VkSurfaceFormatKHR surfaceFormat = chooseSwapSurfaceFormat(support.formats);
    const VkPresentModeKHR presentMode = chooseSwapPresentMode(support.presentModes);
    const VkExtent2D extent = chooseSwapExtent(support.capabilities);

    u32 imageCount = support.capabilities.minImageCount + 1;
    if (support.capabilities.maxImageCount > 0 && imageCount > support.capabilities.maxImageCount) {
      imageCount = support.capabilities.maxImageCount;
    }

    VkSwapchainCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    createInfo.surface = surface_;
    createInfo.minImageCount = imageCount;
    createInfo.imageFormat = surfaceFormat.format;
    createInfo.imageColorSpace = surfaceFormat.colorSpace;
    createInfo.imageExtent = extent;
    createInfo.imageArrayLayers = 1;
    createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    createInfo.preTransform = support.capabilities.currentTransform;
    createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    createInfo.presentMode = presentMode;
    createInfo.clipped = VK_TRUE;

    const u32 queueFamilies[] = {queueIndices_.graphics.value(), queueIndices_.present.value()};
    if (queueIndices_.graphics.value() != queueIndices_.present.value()) {
      createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
      createInfo.queueFamilyIndexCount = 2;
      createInfo.pQueueFamilyIndices = queueFamilies;
    }

    if (vkCreateSwapchainKHR(device_, &createInfo, nullptr, &swapchain_) != VK_SUCCESS) {
      logError("failed to create vulkan swapchain");
      return false;
    }

    vkGetSwapchainImagesKHR(device_, swapchain_, &imageCount, nullptr);
    swapchainImages_.resize(imageCount);
    vkGetSwapchainImagesKHR(device_, swapchain_, &imageCount, swapchainImages_.data());

    swapchainImageFormat_ = surfaceFormat.format;
    swapchainExtent_ = extent;
    return true;
  }

  bool createImageViews() {
    swapchainImageViews_.resize(swapchainImages_.size());
    for (std::size_t i = 0; i < swapchainImages_.size(); ++i) {
      VkImageViewCreateInfo createInfo{};
      createInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
      createInfo.image = swapchainImages_[i];
      createInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
      createInfo.format = swapchainImageFormat_;
      createInfo.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
      createInfo.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
      createInfo.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
      createInfo.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
      createInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
      createInfo.subresourceRange.baseMipLevel = 0;
      createInfo.subresourceRange.levelCount = 1;
      createInfo.subresourceRange.baseArrayLayer = 0;
      createInfo.subresourceRange.layerCount = 1;

      if (vkCreateImageView(device_, &createInfo, nullptr, &swapchainImageViews_[i]) != VK_SUCCESS) {
        logError("failed to create swapchain image view");
        return false;
      }
    }
    return true;
  }

  VkFormat findDepthFormat() const {
    const VkFormat candidates[] = {
      VK_FORMAT_D32_SFLOAT,
      VK_FORMAT_D24_UNORM_S8_UINT,
      VK_FORMAT_D32_SFLOAT_S8_UINT
    };
    for (VkFormat format : candidates) {
      VkFormatProperties properties{};
      vkGetPhysicalDeviceFormatProperties(physicalDevice_, format, &properties);
      if ((properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0) {
        return format;
      }
    }
    return VK_FORMAT_D32_SFLOAT;
  }

  bool createDepthResources() {
    depthFormat_ = findDepthFormat();
    depthImages_.resize(swapchainImages_.size(), VK_NULL_HANDLE);
    depthImageMemories_.resize(swapchainImages_.size(), VK_NULL_HANDLE);
    depthImageViews_.resize(swapchainImages_.size(), VK_NULL_HANDLE);

    for (std::size_t i = 0; i < swapchainImages_.size(); ++i) {
      VkImageCreateInfo imageInfo{};
      imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
      imageInfo.imageType = VK_IMAGE_TYPE_2D;
      imageInfo.extent = {swapchainExtent_.width, swapchainExtent_.height, 1};
      imageInfo.mipLevels = 1;
      imageInfo.arrayLayers = 1;
      imageInfo.format = depthFormat_;
      imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
      imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      imageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
      imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
      imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
      if (vkCreateImage(device_, &imageInfo, nullptr, &depthImages_[i]) != VK_SUCCESS) {
        logError("failed to create terrain depth image");
        return false;
      }

      VkMemoryRequirements requirements{};
      vkGetImageMemoryRequirements(device_, depthImages_[i], &requirements);
      VkMemoryAllocateInfo allocation{};
      allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
      allocation.allocationSize = requirements.size;
      allocation.memoryTypeIndex = findMemoryType(
        requirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
      if (vkAllocateMemory(device_, &allocation, nullptr, &depthImageMemories_[i]) != VK_SUCCESS) {
        logError("failed to allocate terrain depth memory");
        return false;
      }
      vkBindImageMemory(device_, depthImages_[i], depthImageMemories_[i], 0);

      VkImageViewCreateInfo viewInfo{};
      viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
      viewInfo.image = depthImages_[i];
      viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
      viewInfo.format = depthFormat_;
      viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
      viewInfo.subresourceRange.baseMipLevel = 0;
      viewInfo.subresourceRange.levelCount = 1;
      viewInfo.subresourceRange.baseArrayLayer = 0;
      viewInfo.subresourceRange.layerCount = 1;
      if (vkCreateImageView(device_, &viewInfo, nullptr, &depthImageViews_[i]) != VK_SUCCESS) {
        logError("failed to create terrain depth image view");
        return false;
      }
    }
    return true;
  }

  void destroyDepthResources() {
    for (VkImageView view : depthImageViews_) {
      if (view != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, view, nullptr);
      }
    }
    for (VkImage image : depthImages_) {
      if (image != VK_NULL_HANDLE) {
        vkDestroyImage(device_, image, nullptr);
      }
    }
    for (VkDeviceMemory memory : depthImageMemories_) {
      if (memory != VK_NULL_HANDLE) {
        vkFreeMemory(device_, memory, nullptr);
      }
    }
    depthImageViews_.clear();
    depthImages_.clear();
    depthImageMemories_.clear();
  }

  bool createRenderPass() {
    VkAttachmentDescription colorAttachment{};
    colorAttachment.format = swapchainImageFormat_;
    colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAttachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentDescription depthAttachment{};
    depthAttachment.format = depthFormat_;
    depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference colorRef{};
    colorRef.attachment = 0;
    colorRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference depthRef{};
    depthRef.attachment = 1;
    depthRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    subpass.pDepthStencilAttachment = &depthRef;

    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask =
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
      VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.dstStageMask =
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
      VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.srcAccessMask = 0;
    dependency.dstAccessMask =
      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    const VkAttachmentDescription attachments[] = {colorAttachment, depthAttachment};
    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = 2;
    renderPassInfo.pAttachments = attachments;
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = 1;
    renderPassInfo.pDependencies = &dependency;

    if (vkCreateRenderPass(device_, &renderPassInfo, nullptr, &renderPass_) != VK_SUCCESS) {
      logError("failed to create vulkan render pass");
      return false;
    }
    return true;
  }

  bool createDescriptorSetLayout() {
    VkDescriptorSetLayoutBinding uboLayoutBinding{};
    uboLayoutBinding.binding = 0;
    uboLayoutBinding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    uboLayoutBinding.descriptorCount = 1;
    uboLayoutBinding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 1;
    layoutInfo.pBindings = &uboLayoutBinding;

    if (vkCreateDescriptorSetLayout(device_, &layoutInfo, nullptr, &descriptorSetLayout_) != VK_SUCCESS) {
      logError("failed to create descriptor set layout");
      return false;
    }
    return true;
  }

  bool createGraphicsPipeline() {
    const std::string vertPath = findShaderPath("planet_surface.vert.spv");
    const std::string fragPath = findShaderPath("planet_surface.frag.spv");
    const std::vector<char> vertCode = readBinaryFile(vertPath);
    const std::vector<char> fragCode = readBinaryFile(fragPath);
    if (vertCode.empty() || fragCode.empty()) {
      logError("failed to load planet surface shader SPIR-V binaries");
      return false;
    }

    VkShaderModule vertModule = createShaderModule(device_, vertCode);
    VkShaderModule fragModule = createShaderModule(device_, fragCode);
    if (vertModule == VK_NULL_HANDLE || fragModule == VK_NULL_HANDLE) {
      logError("failed to create shader modules");
      if (vertModule != VK_NULL_HANDLE) {
        vkDestroyShaderModule(device_, vertModule, nullptr);
      }
      if (fragModule != VK_NULL_HANDLE) {
        vkDestroyShaderModule(device_, fragModule, nullptr);
      }
      return false;
    }

    VkPipelineShaderStageCreateInfo vertStage{};
    vertStage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    vertStage.stage = VK_SHADER_STAGE_VERTEX_BIT;
    vertStage.module = vertModule;
    vertStage.pName = "main";

    VkPipelineShaderStageCreateInfo fragStage{};
    fragStage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    fragStage.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    fragStage.module = fragModule;
    fragStage.pName = "main";

    VkPipelineShaderStageCreateInfo stages[] = {vertStage, fragStage};

    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(swapchainExtent_.width);
    viewport.height = static_cast<float>(swapchainExtent_.height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;

    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = swapchainExtent_;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.pViewports = &viewport;
    viewportState.scissorCount = 1;
    viewportState.pScissors = &scissor;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.cullMode = VK_CULL_MODE_NONE;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState colorBlendAttachment{};
    colorBlendAttachment.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAttachment;

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    VkPipelineLayoutCreateInfo pipelineLayoutInfo{};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = 1;
    pipelineLayoutInfo.pSetLayouts = &descriptorSetLayout_;

    if (vkCreatePipelineLayout(device_, &pipelineLayoutInfo, nullptr, &pipelineLayout_) != VK_SUCCESS) {
      vkDestroyShaderModule(device_, vertModule, nullptr);
      vkDestroyShaderModule(device_, fragModule, nullptr);
      logError("failed to create pipeline layout");
      return false;
    }

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.layout = pipelineLayout_;
    pipelineInfo.renderPass = renderPass_;
    pipelineInfo.subpass = 0;

    const VkResult pipelineResult = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline_);
    vkDestroyShaderModule(device_, vertModule, nullptr);
    vkDestroyShaderModule(device_, fragModule, nullptr);

    if (pipelineResult != VK_SUCCESS) {
      logError("failed to create graphics pipeline");
      return false;
    }
    return createTerrainPipelines();
  }

  bool createTerrainPipelines() {
    const std::vector<char> terrainVertCode = readBinaryFile(findShaderPath("terrain_mesh.vert.spv"));
    const std::vector<char> terrainFragCode = readBinaryFile(findShaderPath("terrain_mesh.frag.spv"));
    const std::vector<char> instanceVertCode = readBinaryFile(findShaderPath("surface_instances.vert.spv"));
    const std::vector<char> instanceFragCode = readBinaryFile(findShaderPath("surface_instances.frag.spv"));
    if (
      terrainVertCode.empty() ||
      terrainFragCode.empty() ||
      instanceVertCode.empty() ||
      instanceFragCode.empty()) {
      logError("failed to load streamed terrain shader SPIR-V binaries");
      return false;
    }

    VkShaderModule terrainVert = createShaderModule(device_, terrainVertCode);
    VkShaderModule terrainFrag = createShaderModule(device_, terrainFragCode);
    VkShaderModule instanceVert = createShaderModule(device_, instanceVertCode);
    VkShaderModule instanceFrag = createShaderModule(device_, instanceFragCode);
    if (
      terrainVert == VK_NULL_HANDLE ||
      terrainFrag == VK_NULL_HANDLE ||
      instanceVert == VK_NULL_HANDLE ||
      instanceFrag == VK_NULL_HANDLE) {
      logError("failed to create streamed terrain shader modules");
      for (VkShaderModule module : {terrainVert, terrainFrag, instanceVert, instanceFrag}) {
        if (module != VK_NULL_HANDLE) {
          vkDestroyShaderModule(device_, module, nullptr);
        }
      }
      return false;
    }

    auto makeStage = [](VkShaderStageFlagBits stage, VkShaderModule module) {
      VkPipelineShaderStageCreateInfo info{};
      info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
      info.stage = stage;
      info.module = module;
      info.pName = "main";
      return info;
    };

    VkViewport viewport{};
    viewport.width = static_cast<float>(swapchainExtent_.width);
    viewport.height = static_cast<float>(swapchainExtent_.height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    VkRect2D scissor{{0, 0}, swapchainExtent_};
    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.pViewports = &viewport;
    viewportState.scissorCount = 1;
    viewportState.pScissors = &scissor;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.cullMode = VK_CULL_MODE_NONE;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;

    VkPipelineColorBlendAttachmentState blendAttachment{};
    blendAttachment.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT |
      VK_COLOR_COMPONENT_G_BIT |
      VK_COLOR_COMPONENT_B_BIT |
      VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &blendAttachment;

    VkVertexInputBindingDescription terrainBinding{};
    terrainBinding.binding = 0;
    terrainBinding.stride = sizeof(TerrainMeshVertex);
    terrainBinding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    const VkVertexInputAttributeDescription terrainAttributes[] = {
      {0, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<u32>(offsetof(TerrainMeshVertex, unitSpherePosition))},
      {1, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<u32>(offsetof(TerrainMeshVertex, normal))},
      {2, 0, VK_FORMAT_R32_SFLOAT, static_cast<u32>(offsetof(TerrainMeshVertex, heightMeters))},
      {3, 0, VK_FORMAT_R32_SFLOAT, static_cast<u32>(offsetof(TerrainMeshVertex, moisture))},
      {4, 0, VK_FORMAT_R32_SFLOAT, static_cast<u32>(offsetof(TerrainMeshVertex, temperatureKelvin))},
      {5, 0, VK_FORMAT_R32_SFLOAT, static_cast<u32>(offsetof(TerrainMeshVertex, materialBlend))}
    };
    VkPipelineVertexInputStateCreateInfo terrainVertexInput{};
    terrainVertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    terrainVertexInput.vertexBindingDescriptionCount = 1;
    terrainVertexInput.pVertexBindingDescriptions = &terrainBinding;
    terrainVertexInput.vertexAttributeDescriptionCount = static_cast<u32>(std::size(terrainAttributes));
    terrainVertexInput.pVertexAttributeDescriptions = terrainAttributes;

    const VkPipelineShaderStageCreateInfo terrainStages[] = {
      makeStage(VK_SHADER_STAGE_VERTEX_BIT, terrainVert),
      makeStage(VK_SHADER_STAGE_FRAGMENT_BIT, terrainFrag)
    };
    VkGraphicsPipelineCreateInfo terrainInfo{};
    terrainInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    terrainInfo.stageCount = 2;
    terrainInfo.pStages = terrainStages;
    terrainInfo.pVertexInputState = &terrainVertexInput;
    terrainInfo.pInputAssemblyState = &inputAssembly;
    terrainInfo.pViewportState = &viewportState;
    terrainInfo.pRasterizationState = &rasterizer;
    terrainInfo.pMultisampleState = &multisampling;
    terrainInfo.pDepthStencilState = &depthStencil;
    terrainInfo.pColorBlendState = &colorBlending;
    terrainInfo.layout = pipelineLayout_;
    terrainInfo.renderPass = renderPass_;
    if (vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &terrainInfo, nullptr, &terrainPipeline_) != VK_SUCCESS) {
      logError("failed to create streamed terrain pipeline");
    }

    VkVertexInputBindingDescription instanceBinding{};
    instanceBinding.binding = 0;
    instanceBinding.stride = sizeof(SurfaceInstance);
    instanceBinding.inputRate = VK_VERTEX_INPUT_RATE_INSTANCE;
    const VkVertexInputAttributeDescription instanceAttributes[] = {
      {0, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<u32>(offsetof(SurfaceInstance, unitSpherePosition))},
      {1, 0, VK_FORMAT_R32_SFLOAT, static_cast<u32>(offsetof(SurfaceInstance, scaleMeters))},
      {2, 0, VK_FORMAT_R32_SFLOAT, static_cast<u32>(offsetof(SurfaceInstance, heightMeters))},
      {3, 0, VK_FORMAT_R32_UINT, static_cast<u32>(offsetof(SurfaceInstance, type))},
      {4, 0, VK_FORMAT_R32_SFLOAT, static_cast<u32>(offsetof(SurfaceInstance, variation))}
    };
    VkPipelineVertexInputStateCreateInfo instanceVertexInput{};
    instanceVertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    instanceVertexInput.vertexBindingDescriptionCount = 1;
    instanceVertexInput.pVertexBindingDescriptions = &instanceBinding;
    instanceVertexInput.vertexAttributeDescriptionCount = static_cast<u32>(std::size(instanceAttributes));
    instanceVertexInput.pVertexAttributeDescriptions = instanceAttributes;

    VkPipelineRasterizationStateCreateInfo instanceRasterizer = rasterizer;
    instanceRasterizer.cullMode = VK_CULL_MODE_NONE;
    VkPipelineColorBlendAttachmentState instanceBlend = blendAttachment;
    instanceBlend.blendEnable = VK_TRUE;
    instanceBlend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    instanceBlend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    instanceBlend.colorBlendOp = VK_BLEND_OP_ADD;
    instanceBlend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    instanceBlend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    instanceBlend.alphaBlendOp = VK_BLEND_OP_ADD;
    VkPipelineColorBlendStateCreateInfo instanceColorBlending = colorBlending;
    instanceColorBlending.pAttachments = &instanceBlend;
    VkPipelineDepthStencilStateCreateInfo instanceDepth = depthStencil;
    instanceDepth.depthWriteEnable = VK_FALSE;
    const VkPipelineShaderStageCreateInfo instanceStages[] = {
      makeStage(VK_SHADER_STAGE_VERTEX_BIT, instanceVert),
      makeStage(VK_SHADER_STAGE_FRAGMENT_BIT, instanceFrag)
    };
    VkGraphicsPipelineCreateInfo instanceInfo = terrainInfo;
    instanceInfo.pStages = instanceStages;
    instanceInfo.pVertexInputState = &instanceVertexInput;
    instanceInfo.pRasterizationState = &instanceRasterizer;
    instanceInfo.pDepthStencilState = &instanceDepth;
    instanceInfo.pColorBlendState = &instanceColorBlending;
    if (vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &instanceInfo, nullptr, &instancePipeline_) != VK_SUCCESS) {
      logError("failed to create surface instance pipeline");
    }

    for (VkShaderModule module : {terrainVert, terrainFrag, instanceVert, instanceFrag}) {
      vkDestroyShaderModule(device_, module, nullptr);
    }
    return terrainPipeline_ != VK_NULL_HANDLE && instancePipeline_ != VK_NULL_HANDLE;
  }

  bool createFramebuffers() {
    framebuffers_.resize(swapchainImageViews_.size());
    for (std::size_t i = 0; i < swapchainImageViews_.size(); ++i) {
      VkImageView attachments[] = {swapchainImageViews_[i], depthImageViews_[i]};

      VkFramebufferCreateInfo framebufferInfo{};
      framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
      framebufferInfo.renderPass = renderPass_;
      framebufferInfo.attachmentCount = 2;
      framebufferInfo.pAttachments = attachments;
      framebufferInfo.width = swapchainExtent_.width;
      framebufferInfo.height = swapchainExtent_.height;
      framebufferInfo.layers = 1;

      if (vkCreateFramebuffer(device_, &framebufferInfo, nullptr, &framebuffers_[i]) != VK_SUCCESS) {
        logError("failed to create framebuffer");
        return false;
      }
    }
    return true;
  }

  bool createCommandPool() {
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueIndices_.graphics.value();

    if (vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_) != VK_SUCCESS) {
      logError("failed to create command pool");
      return false;
    }
    return true;
  }

  bool createUniformBuffers() {
    const VkDeviceSize bufferSize = sizeof(PlanetSurfaceUniforms);
    for (u32 i = 0; i < kMaxFramesInFlight; ++i) {
      VkBufferCreateInfo bufferInfo{};
      bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
      bufferInfo.size = bufferSize;
      bufferInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
      bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

      if (vkCreateBuffer(device_, &bufferInfo, nullptr, &uniformBuffers_[i]) != VK_SUCCESS) {
        logError("failed to create uniform buffer");
        return false;
      }

      VkMemoryRequirements memRequirements;
      vkGetBufferMemoryRequirements(device_, uniformBuffers_[i], &memRequirements);

      VkMemoryAllocateInfo allocInfo{};
      allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
      allocInfo.allocationSize = memRequirements.size;
      allocInfo.memoryTypeIndex = findMemoryType(memRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

      if (vkAllocateMemory(device_, &allocInfo, nullptr, &uniformBuffersMemory_[i]) != VK_SUCCESS) {
        logError("failed to allocate uniform buffer memory");
        return false;
      }

      vkBindBufferMemory(device_, uniformBuffers_[i], uniformBuffersMemory_[i], 0);
      vkMapMemory(device_, uniformBuffersMemory_[i], 0, bufferSize, 0, &uniformBuffersMapped_[i]);
    }
    return true;
  }

  u32 findMemoryType(u32 typeFilter, VkMemoryPropertyFlags properties) const {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProperties);

    for (u32 i = 0; i < memProperties.memoryTypeCount; ++i) {
      if ((typeFilter & (1u << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
        return i;
      }
    }
    return 0;
  }

  bool createBuffer(
    VkDeviceSize size,
    VkBufferUsageFlags usage,
    VkMemoryPropertyFlags properties,
    GpuBuffer& buffer) {
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(device_, &bufferInfo, nullptr, &buffer.buffer) != VK_SUCCESS) {
      return false;
    }

    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device_, buffer.buffer, &requirements);
    VkMemoryAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = findMemoryType(requirements.memoryTypeBits, properties);
    if (vkAllocateMemory(device_, &allocation, nullptr, &buffer.memory) != VK_SUCCESS) {
      vkDestroyBuffer(device_, buffer.buffer, nullptr);
      buffer.buffer = VK_NULL_HANDLE;
      return false;
    }
    vkBindBufferMemory(device_, buffer.buffer, buffer.memory, 0);
    buffer.size = size;
    return true;
  }

  void destroyBuffer(GpuBuffer& buffer) {
    if (buffer.buffer != VK_NULL_HANDLE) {
      vkDestroyBuffer(device_, buffer.buffer, nullptr);
      buffer.buffer = VK_NULL_HANDLE;
    }
    if (buffer.memory != VK_NULL_HANDLE) {
      vkFreeMemory(device_, buffer.memory, nullptr);
      buffer.memory = VK_NULL_HANDLE;
    }
    buffer.size = 0;
  }

  void destroyGpuPatch(GpuTerrainPatch& patch) {
    destroyBuffer(patch.vertexBuffer);
    destroyBuffer(patch.indexBuffer);
    destroyBuffer(patch.instanceBuffer);
    patch = {};
  }

  void collectCompletedGpuUploads() {
    for (auto it = pendingUploadBatches_.begin(); it != pendingUploadBatches_.end();) {
      if (vkGetFenceStatus(device_, it->fence) != VK_SUCCESS) {
        ++it;
        continue;
      }
      destroyBuffer(it->stagingBuffer);
      vkFreeCommandBuffers(device_, commandPool_, 1, &it->commandBuffer);
      vkDestroyFence(device_, it->fence, nullptr);
      it = pendingUploadBatches_.erase(it);
    }
  }

  void syncGpuTerrainPatches() {
    collectCompletedGpuUploads();
    visibleGpuPatchHashes_.clear();
    std::unordered_set<std::size_t> visibleSet;

    struct UploadItem {
      std::shared_ptr<const TerrainPatchMesh> patch;
      std::size_t hash{};
      VkDeviceSize vertexOffset{};
      VkDeviceSize indexOffset{};
      VkDeviceSize instanceOffset{};
      VkDeviceSize vertexBytes{};
      VkDeviceSize indexBytes{};
      VkDeviceSize instanceBytes{};
    };

    auto align4 = [](VkDeviceSize value) {
      return (value + 3u) & ~VkDeviceSize{3u};
    };

    std::vector<UploadItem> uploadItems;
    VkDeviceSize stagingBytes = 0;
    for (const auto& patch : terrainStreamer_.visiblePatches()) {
      const std::size_t hash = terrainQuadHash(patch->key);
      visibleSet.insert(hash);
      if (!gpuTerrainPatches_.contains(hash)) {
        UploadItem item;
        item.patch = patch;
        item.hash = hash;
        item.vertexBytes = static_cast<VkDeviceSize>(patch->vertices.size() * sizeof(TerrainMeshVertex));
        item.indexBytes = static_cast<VkDeviceSize>(patch->indices.size() * sizeof(u32));
        item.instanceBytes = static_cast<VkDeviceSize>(patch->instances.size() * sizeof(SurfaceInstance));
        item.vertexOffset = stagingBytes;
        stagingBytes = align4(stagingBytes + item.vertexBytes);
        item.indexOffset = stagingBytes;
        stagingBytes = align4(stagingBytes + item.indexBytes);
        item.instanceOffset = stagingBytes;
        stagingBytes = align4(stagingBytes + item.instanceBytes);
        uploadItems.push_back(std::move(item));
      }
    }

    if (!uploadItems.empty()) {
      PendingUploadBatch batch;
      if (createBuffer(
            stagingBytes,
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            batch.stagingBuffer)) {
        void* mapped = nullptr;
        if (vkMapMemory(device_, batch.stagingBuffer.memory, 0, stagingBytes, 0, &mapped) == VK_SUCCESS) {
          std::vector<UploadItem> readyItems;
          readyItems.reserve(uploadItems.size());
          for (const UploadItem& item : uploadItems) {
            GpuTerrainPatch gpuPatch;
            const bool buffersReady =
              createBuffer(
                item.vertexBytes,
                VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                gpuPatch.vertexBuffer) &&
              createBuffer(
                item.indexBytes,
                VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                gpuPatch.indexBuffer) &&
              (item.instanceBytes == 0 ||
               createBuffer(
                 item.instanceBytes,
                 VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                 gpuPatch.instanceBuffer));
            if (!buffersReady) {
              destroyGpuPatch(gpuPatch);
              continue;
            }

            auto* bytes = static_cast<u8*>(mapped);
            std::memcpy(
              bytes + item.vertexOffset,
              item.patch->vertices.data(),
              static_cast<std::size_t>(item.vertexBytes));
            std::memcpy(
              bytes + item.indexOffset,
              item.patch->indices.data(),
              static_cast<std::size_t>(item.indexBytes));
            if (item.instanceBytes > 0) {
              std::memcpy(
                bytes + item.instanceOffset,
                item.patch->instances.data(),
                static_cast<std::size_t>(item.instanceBytes));
            }
            gpuPatch.indexCount = static_cast<u32>(item.patch->indices.size());
            gpuPatch.instanceCount = static_cast<u32>(item.patch->instances.size());
            gpuPatch.lastUsedFrame = renderFrameIndex_;
            gpuTerrainPatches_.emplace(item.hash, std::move(gpuPatch));
            readyItems.push_back(item);
          }
          vkUnmapMemory(device_, batch.stagingBuffer.memory);

          if (!readyItems.empty()) {
            VkCommandBufferAllocateInfo allocation{};
            allocation.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
            allocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocation.commandPool = commandPool_;
            allocation.commandBufferCount = 1;
            if (vkAllocateCommandBuffers(device_, &allocation, &batch.commandBuffer) == VK_SUCCESS) {
              VkCommandBufferBeginInfo begin{};
              begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
              begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
              vkBeginCommandBuffer(batch.commandBuffer, &begin);

              std::vector<VkBufferMemoryBarrier> barriers;
              barriers.reserve(readyItems.size() * 3u);
              auto copyBuffer = [&](VkDeviceSize sourceOffset, VkDeviceSize size, const GpuBuffer& destination) {
                if (size == 0 || destination.buffer == VK_NULL_HANDLE) {
                  return;
                }
                const VkBufferCopy copy{sourceOffset, 0, size};
                vkCmdCopyBuffer(
                  batch.commandBuffer,
                  batch.stagingBuffer.buffer,
                  destination.buffer,
                  1,
                  &copy);
                VkBufferMemoryBarrier barrier{};
                barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
                barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                barrier.dstAccessMask =
                  VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT |
                  VK_ACCESS_INDEX_READ_BIT;
                barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                barrier.buffer = destination.buffer;
                barrier.offset = 0;
                barrier.size = VK_WHOLE_SIZE;
                barriers.push_back(barrier);
              };

              for (const UploadItem& item : readyItems) {
                const GpuTerrainPatch& gpuPatch = gpuTerrainPatches_.at(item.hash);
                copyBuffer(item.vertexOffset, item.vertexBytes, gpuPatch.vertexBuffer);
                copyBuffer(item.indexOffset, item.indexBytes, gpuPatch.indexBuffer);
                copyBuffer(item.instanceOffset, item.instanceBytes, gpuPatch.instanceBuffer);
              }
              vkCmdPipelineBarrier(
                batch.commandBuffer,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                0,
                0,
                nullptr,
                static_cast<u32>(barriers.size()),
                barriers.data(),
                0,
                nullptr);
              vkEndCommandBuffer(batch.commandBuffer);

              VkFenceCreateInfo fenceInfo{};
              fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
              if (vkCreateFence(device_, &fenceInfo, nullptr, &batch.fence) == VK_SUCCESS) {
                VkSubmitInfo submit{};
                submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
                submit.commandBufferCount = 1;
                submit.pCommandBuffers = &batch.commandBuffer;
                if (vkQueueSubmit(graphicsQueue_, 1, &submit, batch.fence) == VK_SUCCESS) {
                  pendingUploadBatches_.push_back(batch);
                  batch = {};
                }
              }
            }
          }

          if (batch.stagingBuffer.buffer != VK_NULL_HANDLE) {
            for (const UploadItem& item : readyItems) {
              auto found = gpuTerrainPatches_.find(item.hash);
              if (found != gpuTerrainPatches_.end()) {
                destroyGpuPatch(found->second);
                gpuTerrainPatches_.erase(found);
              }
            }
            if (batch.commandBuffer != VK_NULL_HANDLE) {
              vkFreeCommandBuffers(device_, commandPool_, 1, &batch.commandBuffer);
            }
            if (batch.fence != VK_NULL_HANDLE) {
              vkDestroyFence(device_, batch.fence, nullptr);
            }
          }
        }
      }
      if (batch.stagingBuffer.buffer != VK_NULL_HANDLE) {
        destroyBuffer(batch.stagingBuffer);
      }
    }

    for (const auto& patch : terrainStreamer_.visiblePatches()) {
      const std::size_t hash = terrainQuadHash(patch->key);
      auto found = gpuTerrainPatches_.find(hash);
      if (found != gpuTerrainPatches_.end()) {
        found->second.lastUsedFrame = renderFrameIndex_;
        visibleGpuPatchHashes_.push_back(hash);
      }
    }

    for (auto it = gpuTerrainPatches_.begin(); it != gpuTerrainPatches_.end();) {
      if (
        !visibleSet.contains(it->first) &&
        renderFrameIndex_ > it->second.lastUsedFrame + 180u) {
        destroyGpuPatch(it->second);
        it = gpuTerrainPatches_.erase(it);
      } else {
        ++it;
      }
    }

    terrainStats_ = terrainStreamer_.stats();
    terrainStats_.readyPatches = visibleGpuPatchHashes_.size();
    terrainStats_.visibleTriangles = 0;
    terrainStats_.generatedInstances = 0;
    for (std::size_t hash : visibleGpuPatchHashes_) {
      const GpuTerrainPatch& patch = gpuTerrainPatches_.at(hash);
      terrainStats_.visibleTriangles += patch.indexCount / 3u;
      terrainStats_.generatedInstances += patch.instanceCount;
    }
  }

  bool createDescriptorPool() {
    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSize.descriptorCount = kMaxFramesInFlight;

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    poolInfo.maxSets = kMaxFramesInFlight;

    if (vkCreateDescriptorPool(device_, &poolInfo, nullptr, &descriptorPool_) != VK_SUCCESS) {
      logError("failed to create descriptor pool");
      return false;
    }
    return true;
  }

  bool createDescriptorSets() {
    std::vector<VkDescriptorSetLayout> layouts(kMaxFramesInFlight, descriptorSetLayout_);
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = descriptorPool_;
    allocInfo.descriptorSetCount = kMaxFramesInFlight;
    allocInfo.pSetLayouts = layouts.data();

    descriptorSets_.resize(kMaxFramesInFlight);
    if (vkAllocateDescriptorSets(device_, &allocInfo, descriptorSets_.data()) != VK_SUCCESS) {
      logError("failed to allocate descriptor sets");
      return false;
    }

    for (u32 i = 0; i < kMaxFramesInFlight; ++i) {
      VkDescriptorBufferInfo bufferInfo{};
      bufferInfo.buffer = uniformBuffers_[i];
      bufferInfo.offset = 0;
      bufferInfo.range = sizeof(PlanetSurfaceUniforms);

      VkWriteDescriptorSet descriptorWrite{};
      descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      descriptorWrite.dstSet = descriptorSets_[i];
      descriptorWrite.dstBinding = 0;
      descriptorWrite.dstArrayElement = 0;
      descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
      descriptorWrite.descriptorCount = 1;
      descriptorWrite.pBufferInfo = &bufferInfo;
      vkUpdateDescriptorSets(device_, 1, &descriptorWrite, 0, nullptr);
    }
    return true;
  }

  bool createCommandBuffers() {
    commandBuffers_.resize(kMaxFramesInFlight);
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool_;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = static_cast<u32>(commandBuffers_.size());

    if (vkAllocateCommandBuffers(device_, &allocInfo, commandBuffers_.data()) != VK_SUCCESS) {
      logError("failed to allocate command buffers");
      return false;
    }
    return true;
  }

  bool createSyncObjects() {
    VkSemaphoreCreateInfo semaphoreInfo{};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    for (u32 i = 0; i < kMaxFramesInFlight; ++i) {
      if (vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &imageAvailable_[i]) != VK_SUCCESS ||
          vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &renderFinished_[i]) != VK_SUCCESS ||
          vkCreateFence(device_, &fenceInfo, nullptr, &inFlight_[i]) != VK_SUCCESS) {
        logError("failed to create sync objects");
        return false;
      }
    }
    return true;
  }

  void updateUniforms(const SurfaceExplorerScene& scene) {
    const PlanetDescription& planet = *scene.planet;
    const PlanetTerrainProfile profile = derivePlanetTerrainProfile(planet);
    PlanetSurfaceUniforms uniforms{};

    uniforms.planetCenter[0] = static_cast<float>(scene.planetCenterMeters.x);
    uniforms.planetCenter[1] = static_cast<float>(scene.planetCenterMeters.y);
    uniforms.planetCenter[2] = static_cast<float>(scene.planetCenterMeters.z);
    uniforms.planetRadius = static_cast<float>(planet.radiusMeters);
    uniforms.sunDirection[0] = static_cast<float>(scene.sunDirection.x);
    uniforms.sunDirection[1] = static_cast<float>(scene.sunDirection.y);
    uniforms.sunDirection[2] = static_cast<float>(scene.sunDirection.z);
    uniforms.atmosphereHeight = static_cast<float>(scene.atmosphereHeightMeters);
    uniforms.cameraForward[0] = static_cast<float>(scene.cameraBasis.forward.x);
    uniforms.cameraForward[1] = static_cast<float>(scene.cameraBasis.forward.y);
    uniforms.cameraForward[2] = static_cast<float>(scene.cameraBasis.forward.z);
    uniforms.altitude = static_cast<float>(scene.altitudeMeters);
    uniforms.cameraRight[0] = static_cast<float>(scene.cameraBasis.right.x);
    uniforms.cameraRight[1] = static_cast<float>(scene.cameraBasis.right.y);
    uniforms.cameraRight[2] = static_cast<float>(scene.cameraBasis.right.z);
    uniforms.atmosphereDensity = static_cast<float>(planet.atmosphereSurfaceDensity);
    uniforms.cameraUp[0] = static_cast<float>(scene.cameraBasis.up.x);
    uniforms.cameraUp[1] = static_cast<float>(scene.cameraBasis.up.y);
    uniforms.cameraUp[2] = static_cast<float>(scene.cameraBasis.up.z);
    uniforms.verticalFov = static_cast<float>(scene.projection.verticalFovRadians);
    uniforms.viewport[0] = static_cast<float>(scene.projection.width);
    uniforms.viewport[1] = static_cast<float>(scene.projection.height);
    uniforms.planetType = planetTypeToUint(planet.type);
    uniforms.starClass = starClassToUint(scene.starClass);
    uniforms.starLuminosity = static_cast<float>(scene.starLuminositySolar);
    uniforms.terrainSeedLo = static_cast<u32>(planet.terrainSeed & 0xffffffffu);
    uniforms.terrainSeedHi = static_cast<u32>((planet.terrainSeed >> 32u) & 0xffffffffu);
    uniforms.surfaceBand = scene.surfaceBand ? 1u : 0u;
    uniforms.climate[0] = static_cast<float>(planet.meanSurfaceTemperatureKelvin);
    uniforms.climate[1] = static_cast<float>(planet.hydrosphereFraction);
    uniforms.climate[2] = static_cast<float>(planet.precipitationMetersPerYear);
    uniforms.climate[3] = static_cast<float>(planet.crustSilicateFraction);
    uniforms.terrainA[0] = static_cast<float>(planet.surfaceIceFraction);
    uniforms.terrainA[1] = static_cast<float>(profile.reliefScaleMeters);
    uniforms.terrainA[2] = static_cast<float>(profile.oceanDepthMeters);
    uniforms.terrainA[3] = static_cast<float>(profile.erosion);
    uniforms.terrainB[0] = static_cast<float>(profile.roughness);
    uniforms.terrainB[1] = static_cast<float>(profile.iceCover);
    uniforms.terrainB[2] = static_cast<float>(profile.volcanicActivity);
    uniforms.terrainB[3] = static_cast<float>(profile.continentFrequency);
    uniforms.terrainC[0] = static_cast<float>(profile.ridgeFrequency);
    uniforms.terrainC[1] = static_cast<float>(profile.detailFrequency);
    uniforms.terrainC[2] = static_cast<float>(scene.simulationTimeSeconds);
    uniforms.terrainC[3] = 0.0f;

    std::memcpy(uniformBuffersMapped_[currentFrame_], &uniforms, sizeof(uniforms));
  }

  void recordCommandBuffer(u32 imageIndex) {
    VkCommandBuffer commandBuffer = commandBuffers_[currentFrame_];
    vkResetCommandBuffer(commandBuffer, 0);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;

    vkBeginCommandBuffer(commandBuffer, &beginInfo);

    VkClearValue clearColor{};
    clearColor.color = {{0.02f, 0.04f, 0.08f, 1.0f}};
    VkClearValue clearDepth{};
    clearDepth.depthStencil = {1.0f, 0};
    const VkClearValue clearValues[] = {clearColor, clearDepth};

    VkRenderPassBeginInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassInfo.renderPass = renderPass_;
    renderPassInfo.framebuffer = framebuffers_[imageIndex];
    renderPassInfo.renderArea.offset = {0, 0};
    renderPassInfo.renderArea.extent = swapchainExtent_;
    renderPassInfo.clearValueCount = 2;
    renderPassInfo.pClearValues = clearValues;

    vkCmdBeginRenderPass(commandBuffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    vkCmdBindDescriptorSets(
      commandBuffer,
      VK_PIPELINE_BIND_POINT_GRAPHICS,
      pipelineLayout_,
      0,
      1,
      &descriptorSets_[currentFrame_],
      0,
      nullptr);
    vkCmdDraw(commandBuffer, 3, 1, 0, 0);

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, terrainPipeline_);
    for (std::size_t hash : visibleGpuPatchHashes_) {
      const auto found = gpuTerrainPatches_.find(hash);
      if (found == gpuTerrainPatches_.end() || found->second.indexCount == 0) {
        continue;
      }
      const VkDeviceSize offset = 0;
      vkCmdBindVertexBuffers(commandBuffer, 0, 1, &found->second.vertexBuffer.buffer, &offset);
      vkCmdBindIndexBuffer(commandBuffer, found->second.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
      vkCmdDrawIndexed(commandBuffer, found->second.indexCount, 1, 0, 0, 0);
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, instancePipeline_);
    for (std::size_t hash : visibleGpuPatchHashes_) {
      const auto found = gpuTerrainPatches_.find(hash);
      if (
        found == gpuTerrainPatches_.end() ||
        found->second.instanceCount == 0 ||
        found->second.instanceBuffer.buffer == VK_NULL_HANDLE) {
        continue;
      }
      const VkDeviceSize offset = 0;
      vkCmdBindVertexBuffers(commandBuffer, 0, 1, &found->second.instanceBuffer.buffer, &offset);
      vkCmdDraw(commandBuffer, 6, found->second.instanceCount, 0, 0);
    }

    vkCmdEndRenderPass(commandBuffer);
    vkEndCommandBuffer(commandBuffer);
  }

  void recreateSwapchain() {
    if (device_ == VK_NULL_HANDLE) {
      return;
    }

    vkDeviceWaitIdle(device_);

    for (auto framebuffer : framebuffers_) {
      vkDestroyFramebuffer(device_, framebuffer, nullptr);
    }
    framebuffers_.clear();

    destroyDepthResources();

    for (auto imageView : swapchainImageViews_) {
      vkDestroyImageView(device_, imageView, nullptr);
    }
    swapchainImageViews_.clear();

    if (swapchain_ != VK_NULL_HANDLE) {
      vkDestroySwapchainKHR(device_, swapchain_, nullptr);
      swapchain_ = VK_NULL_HANDLE;
    }

    if (pipeline_ != VK_NULL_HANDLE) {
      vkDestroyPipeline(device_, pipeline_, nullptr);
      pipeline_ = VK_NULL_HANDLE;
    }
    if (terrainPipeline_ != VK_NULL_HANDLE) {
      vkDestroyPipeline(device_, terrainPipeline_, nullptr);
      terrainPipeline_ = VK_NULL_HANDLE;
    }
    if (instancePipeline_ != VK_NULL_HANDLE) {
      vkDestroyPipeline(device_, instancePipeline_, nullptr);
      instancePipeline_ = VK_NULL_HANDLE;
    }

    if (
      !createSwapchain() ||
      !createImageViews() ||
      !createDepthResources() ||
      !createGraphicsPipeline() ||
      !createFramebuffers()) {
      ready_ = false;
      logError("failed to recreate vulkan swapchain resources");
    }
  }

  void* windowHandle_{nullptr};
  u32 width_{1};
  u32 height_{1};
  bool ready_{false};
  bool frameSubmitted_{false};
  u32 pendingImageIndex_{0};
  u32 currentFrame_{0};

  VkInstance instance_{VK_NULL_HANDLE};
  VkSurfaceKHR surface_{VK_NULL_HANDLE};
  VkPhysicalDevice physicalDevice_{VK_NULL_HANDLE};
  VkDevice device_{VK_NULL_HANDLE};
  VkQueue graphicsQueue_{VK_NULL_HANDLE};
  VkQueue presentQueue_{VK_NULL_HANDLE};
  QueueFamilyIndices queueIndices_{};

  VkSwapchainKHR swapchain_{VK_NULL_HANDLE};
  std::vector<VkImage> swapchainImages_;
  std::vector<VkImageView> swapchainImageViews_;
  VkFormat swapchainImageFormat_{};
  VkExtent2D swapchainExtent_{};
  VkFormat depthFormat_{};
  std::vector<VkImage> depthImages_;
  std::vector<VkDeviceMemory> depthImageMemories_;
  std::vector<VkImageView> depthImageViews_;

  VkRenderPass renderPass_{VK_NULL_HANDLE};
  VkDescriptorSetLayout descriptorSetLayout_{VK_NULL_HANDLE};
  VkPipelineLayout pipelineLayout_{VK_NULL_HANDLE};
  VkPipeline pipeline_{VK_NULL_HANDLE};
  VkPipeline terrainPipeline_{VK_NULL_HANDLE};
  VkPipeline instancePipeline_{VK_NULL_HANDLE};
  std::vector<VkFramebuffer> framebuffers_;

  VkCommandPool commandPool_{VK_NULL_HANDLE};
  std::vector<VkCommandBuffer> commandBuffers_;

  VkBuffer uniformBuffers_[kMaxFramesInFlight]{};
  VkDeviceMemory uniformBuffersMemory_[kMaxFramesInFlight]{};
  void* uniformBuffersMapped_[kMaxFramesInFlight]{};
  VkDescriptorPool descriptorPool_{VK_NULL_HANDLE};
  std::vector<VkDescriptorSet> descriptorSets_;

  VkSemaphore imageAvailable_[kMaxFramesInFlight]{};
  VkSemaphore renderFinished_[kMaxFramesInFlight]{};
  VkFence inFlight_[kMaxFramesInFlight]{};

  TerrainStreamingConfig terrainConfig_{};
  PlanetTerrainStreamer terrainStreamer_{};
  TerrainStreamingStats terrainStats_{};
  std::unordered_map<std::size_t, GpuTerrainPatch> gpuTerrainPatches_;
  std::vector<std::size_t> visibleGpuPatchHashes_;
  std::vector<PendingUploadBatch> pendingUploadBatches_;
  u64 renderFrameIndex_{};
};

VulkanExplorerRenderer::VulkanExplorerRenderer() = default;

VulkanExplorerRenderer::~VulkanExplorerRenderer() {
  shutdown();
}

bool VulkanExplorerRenderer::initialize(
  void* windowHandle,
  u32 width,
  u32 height,
  TerrainStreamingConfig terrainConfig) {
  shutdown();
  impl_ = std::make_unique<VulkanExplorerRendererImpl>();
  return impl_->initialize(windowHandle, width, height, terrainConfig);
}

void VulkanExplorerRenderer::shutdown() {
  if (impl_) {
    impl_->shutdown();
    impl_.reset();
  }
}

void VulkanExplorerRenderer::resize(u32 width, u32 height) {
  if (impl_) {
    impl_->resize(width, height);
  }
}

bool VulkanExplorerRenderer::render(const SurfaceExplorerScene& scene) {
  return impl_ && impl_->render(scene);
}

void VulkanExplorerRenderer::present() {
  if (impl_) {
    impl_->present();
  }
}

TerrainStreamingStats VulkanExplorerRenderer::terrainStats() const {
  return impl_ ? impl_->terrainStats() : TerrainStreamingStats{};
}

} // namespace oc

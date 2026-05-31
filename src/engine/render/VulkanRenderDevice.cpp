#include "engine/render/VulkanRenderDevice.hpp"

#include "engine/core/Log.hpp"

#include <stdexcept>
#include <vulkan/vulkan.h>

namespace oc {
namespace {

class VulkanRenderDevice final : public RenderDevice {
public:
  bool initialize(const RendererConfig& config) override {
    config_ = config;

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "Observable Cosmos Explorer";
    appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.pEngineName = "Observable Cosmos";
    appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_3;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;

    const VkResult result = vkCreateInstance(&createInfo, nullptr, &instance_);
    if (result != VK_SUCCESS) {
      logError("failed to create Vulkan instance");
      return false;
    }

    logInfo("vulkan renderer initialized with instance bootstrap");
    return true;
  }

  void beginFrame(const FrameContext& context) override {
    currentFrame_ = context.frameIndex;
  }

  void submitFrameGraph(const FrameGraph& graph) override {
    stats_.submittedPasses += static_cast<u64>(graph.passes().size());
    graph.execute();
  }

  void endFrame() override {
    ++completedFrames_;
  }

  void shutdown() override {
    if (instance_ != VK_NULL_HANDLE) {
      vkDestroyInstance(instance_, nullptr);
      instance_ = VK_NULL_HANDLE;
    }
    logInfo("vulkan renderer shutdown");
  }

  RenderStats stats() const override {
    return stats_;
  }

  std::string backendName() const override {
    return "Vulkan";
  }

private:
  RendererConfig config_{};
  VkInstance instance_{VK_NULL_HANDLE};
  RenderStats stats_{};
  u64 currentFrame_{};
  u64 completedFrames_{};
};

} // namespace

std::unique_ptr<RenderDevice> createVulkanRenderDevice() {
  return std::make_unique<VulkanRenderDevice>();
}

} // namespace oc


#include "engine/render/RenderDevice.hpp"

#include "engine/core/Log.hpp"
#include "engine/render/NullRenderDevice.hpp"
#include "engine/render/VulkanRenderDevice.hpp"

namespace oc {

const char* rendererBackendName(RendererBackend backend) {
  switch (backend) {
  case RendererBackend::Null:
    return "Null";
  case RendererBackend::Vulkan:
    return "Vulkan";
  }
  return "Unknown";
}

std::unique_ptr<RenderDevice> createRenderDevice(const RendererConfig& config) {
  if (config.backend == RendererBackend::Vulkan) {
#if OC_ENABLE_VULKAN
    return createVulkanRenderDevice();
#else
    logWarning("Vulkan backend requested but OC_ENABLE_VULKAN is off; falling back to null renderer");
    return createNullRenderDevice();
#endif
  }

  return createNullRenderDevice();
}

} // namespace oc


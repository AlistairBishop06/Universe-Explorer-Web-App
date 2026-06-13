#include "engine/core/Application.hpp"
#include "engine/core/Log.hpp"

#include <string>
#include <string_view>

namespace {

bool argEquals(char* arg, std::string_view expected) {
  return std::string_view(arg) == expected;
}

} // namespace

int main(int argc, char** argv) {
  oc::ApplicationConfig config;

#if OC_ENABLE_VULKAN
  config.preferVulkanVisual = true;
  config.renderer.backend = oc::RendererBackend::Vulkan;
#endif

  for (int i = 1; i < argc; ++i) {
    if (argEquals(argv[i], "--vulkan")) {
      config.preferVulkanVisual = true;
      config.renderer.backend = oc::RendererBackend::Vulkan;
    } else if (argEquals(argv[i], "--software")) {
      config.preferVulkanVisual = false;
      config.renderer.backend = oc::RendererBackend::Null;
    } else if (argEquals(argv[i], "--headless")) {
      config.visual = false;
    } else if (argEquals(argv[i], "--stars") && i + 1 < argc) {
      config.starSampleBudget = static_cast<std::size_t>(std::stoull(argv[++i]));
    } else if (argEquals(argv[i], "--seed") && i + 1 < argc) {
      config.universeSeed = static_cast<oc::u64>(std::stoull(argv[++i]));
    } else if (argEquals(argv[i], "--width") && i + 1 < argc) {
      config.windowWidth = static_cast<oc::u32>(std::stoul(argv[++i]));
    } else if (argEquals(argv[i], "--height") && i + 1 < argc) {
      config.windowHeight = static_cast<oc::u32>(std::stoul(argv[++i]));
    } else if (argEquals(argv[i], "--terrain-quality") && i + 1 < argc) {
      const std::string quality = argv[++i];
      if (quality == "low") {
        config.terrainStreaming = {13, 128, 4, 13, 96, 5.0};
      } else if (quality == "high") {
        config.terrainStreaming = {25, 384, 8, 18, 256, 1.75};
      } else {
        config.terrainStreaming = {17, 256, 6, 16, 192, 3.0};
      }
    } else if (argEquals(argv[i], "--terrain-cache") && i + 1 < argc) {
      config.terrainStreaming.cachePatchLimit = static_cast<std::size_t>(std::stoull(argv[++i]));
    } else if (argEquals(argv[i], "--terrain-jobs") && i + 1 < argc) {
      config.terrainStreaming.generationBudgetPerUpdate = static_cast<std::size_t>(std::stoull(argv[++i]));
    }
  }

  oc::Application app(config);
  return app.run();
}

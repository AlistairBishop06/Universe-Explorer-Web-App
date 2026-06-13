#pragma once

#include "engine/core/Types.hpp"
#include "engine/render/RenderDevice.hpp"
#include "engine/terrain/PlanetTerrainStreamer.hpp"

#include <memory>

namespace oc {

struct ApplicationConfig {
  RendererConfig renderer{};
#if OC_ENABLE_VULKAN
  bool preferVulkanVisual{true};
#else
  bool preferVulkanVisual{false};
#endif
  u64 universeSeed{0xC05A105ull};
  std::size_t starSampleBudget{4096};
  bool visual{true};
  u32 windowWidth{1280};
  u32 windowHeight{720};
  TerrainStreamingConfig terrainStreaming{};
};

class Application {
public:
  explicit Application(ApplicationConfig config);

  int run();

private:
  int runVisual();
  int runHeadless();

  ApplicationConfig config_;
  std::unique_ptr<RenderDevice> renderer_;
};

} // namespace oc

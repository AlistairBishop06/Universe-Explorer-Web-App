#pragma once

#include "engine/core/Types.hpp"
#include "engine/terrain/PlanetTerrainStreamer.hpp"
#include "engine/visual/SurfaceExplorerRenderer.hpp"

#include <memory>

namespace oc {

class VulkanExplorerRendererImpl;

class VulkanExplorerRenderer {
public:
  VulkanExplorerRenderer();
  ~VulkanExplorerRenderer();

  VulkanExplorerRenderer(const VulkanExplorerRenderer&) = delete;
  VulkanExplorerRenderer& operator=(const VulkanExplorerRenderer&) = delete;

  bool initialize(
    void* windowHandle,
    u32 width,
    u32 height,
    TerrainStreamingConfig terrainConfig = {});
  void shutdown();
  void resize(u32 width, u32 height);
  bool render(const SurfaceExplorerScene& scene);
  void present();
  TerrainStreamingStats terrainStats() const;

  bool isReady() const {
    return impl_ != nullptr;
  }

private:
  std::unique_ptr<VulkanExplorerRendererImpl> impl_;
};

} // namespace oc

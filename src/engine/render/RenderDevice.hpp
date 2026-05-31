#pragma once

#include "engine/math/Coordinate.hpp"
#include "engine/render/FrameGraph.hpp"

#include <memory>
#include <string>

namespace oc {

enum class RendererBackend {
  Null,
  Vulkan
};

struct RendererConfig {
  RendererBackend backend{RendererBackend::Null};
  u32 width{1920};
  u32 height{1080};
  bool hdr{true};
  bool gpuDriven{true};
};

struct FrameContext {
  u64 frameIndex{};
  double simulationTimeSeconds{};
  UniversalPosition cameraPosition{};
};

struct RenderStats {
  u64 submittedPasses{};
  u64 submittedDrawItems{};
};

class RenderDevice {
public:
  virtual ~RenderDevice() = default;

  virtual bool initialize(const RendererConfig& config) = 0;
  virtual void beginFrame(const FrameContext& context) = 0;
  virtual void submitFrameGraph(const FrameGraph& graph) = 0;
  virtual void endFrame() = 0;
  virtual void shutdown() = 0;
  virtual RenderStats stats() const = 0;
  virtual std::string backendName() const = 0;
};

std::unique_ptr<RenderDevice> createRenderDevice(const RendererConfig& config);
const char* rendererBackendName(RendererBackend backend);

} // namespace oc


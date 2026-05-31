#include "engine/render/NullRenderDevice.hpp"

#include "engine/core/Log.hpp"

#include <sstream>

namespace oc {
namespace {

class NullRenderDevice final : public RenderDevice {
public:
  bool initialize(const RendererConfig& config) override {
    config_ = config;
    std::ostringstream stream;
    stream << "null renderer initialized at " << config.width << 'x' << config.height
           << ", hdr=" << (config.hdr ? "on" : "off");
    logInfo(stream.str());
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
    logInfo("null renderer shutdown");
  }

  RenderStats stats() const override {
    return stats_;
  }

  std::string backendName() const override {
    return "Null";
  }

private:
  RendererConfig config_{};
  RenderStats stats_{};
  u64 currentFrame_{};
  u64 completedFrames_{};
};

} // namespace

std::unique_ptr<RenderDevice> createNullRenderDevice() {
  return std::make_unique<NullRenderDevice>();
}

} // namespace oc


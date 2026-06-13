#include "engine/core/Application.hpp"

#include "engine/camera/ScaleCamera.hpp"
#include "engine/core/Log.hpp"
#include "engine/jobs/ThreadPool.hpp"
#include "engine/math/Units.hpp"
#include "engine/platform/NativeWindow.hpp"
#include "engine/render/FrameGraph.hpp"
#include "engine/terrain/PlanetTerrain.hpp"
#include "engine/universe/UniverseStreamer.hpp"
#include "engine/visual/UniverseView.hpp"

#if OC_ENABLE_VULKAN
#include "engine/render/VulkanExplorerRenderer.hpp"
#endif

#include <chrono>
#include <sstream>
#include <thread>

namespace oc {
namespace {

std::string describeSnapshot(const StreamSnapshot& snapshot) {
  std::ostringstream stream;
  stream << "streamed " << snapshot.galaxyCatalog.size() << " galaxy proxies, "
         << snapshot.starCatalog.size() << " star proxies, "
         << snapshot.resolvedSystems.size() << " resolved systems, "
         << snapshot.terrainKeys.size() << " terrain LOD keys";

  if (!snapshot.starCatalog.empty()) {
    const GeneratedStar& star = snapshot.starCatalog.front();
    stream << "; first star=" << star.name
           << " class=" << starClassName(star.spectralClass)
           << " mass=" << star.massSolar << " solar";
  }

  if (!snapshot.resolvedSystems.empty() && !snapshot.resolvedSystems.front().planets.empty()) {
    const PlanetDescription& planet = snapshot.resolvedSystems.front().planets.front();
    stream << "; first planet=" << planet.name
           << " type=" << planetTypeName(planet.type)
           << " radius=" << planet.radiusMeters / units::kilometer << " km";
  }

  return stream.str();
}

StreamSnapshot buildInitialSnapshot(ThreadPool& jobs, const ApplicationConfig& config) {
  UniverseStreamer streamer(jobs);

  StreamRequest streamRequest;
  streamRequest.universeSeed = config.universeSeed;
  streamRequest.starBudget = config.starSampleBudget;
  streamRequest.resolvedSystemBudget = 12;
  streamRequest.terrainObserverAltitudeMeters = 150'000.0;

  return streamer.requestAround(streamRequest).get();
}

VisualInput collectVisualInput(NativeWindow& window) {
  VisualInput input;
  input.moveForward += window.isKeyDown(Key::W) ? 1.0 : 0.0;
  input.moveForward -= window.isKeyDown(Key::S) ? 1.0 : 0.0;
  input.moveRight += window.isKeyDown(Key::D) ? 1.0 : 0.0;
  input.moveRight -= window.isKeyDown(Key::A) ? 1.0 : 0.0;
  input.moveUp += window.isKeyDown(Key::Space) ? 1.0 : 0.0;
  input.moveUp -= window.isKeyDown(Key::Control) ? 1.0 : 0.0;
  input.lookYawAxis += window.isKeyDown(Key::Right) ? 1.0 : 0.0;
  input.lookYawAxis -= window.isKeyDown(Key::Left) ? 1.0 : 0.0;
  input.lookPitchAxis += window.isKeyDown(Key::Up) ? 1.0 : 0.0;
  input.lookPitchAxis -= window.isKeyDown(Key::Down) ? 1.0 : 0.0;
  const MouseDelta mouseDelta = window.consumeMouseDelta();
  if (window.isMouseButtonDown(MouseButton::Right)) {
    input.lookDeltaX = static_cast<double>(mouseDelta.x);
    input.lookDeltaY = static_cast<double>(mouseDelta.y);
  }
  input.previousTarget = window.isKeyDown(Key::Q);
  input.nextTarget = window.isKeyDown(Key::E);
  input.travelToTarget = window.isKeyDown(Key::T);
  input.toggleTimePaused = window.isKeyDown(Key::P);
  input.resetView = window.isKeyDown(Key::R);
  input.requestUniverseBand = window.isKeyDown(Key::Digit1);
  input.requestGalaxyBand = window.isKeyDown(Key::Digit2);
  input.requestSystemBand = window.isKeyDown(Key::Digit3);
  input.requestPlanetBand = window.isKeyDown(Key::Digit4);
  input.requestAtmosphereBand = window.isKeyDown(Key::Digit5);
  input.requestSurfaceBand = window.isKeyDown(Key::Digit6);
  input.fast = window.isKeyDown(Key::Shift);
  input.leftClick = window.consumeLeftClick();
  const MousePosition mousePosition = window.mousePosition();
  input.mouseX = mousePosition.x;
  input.mouseY = mousePosition.y;
  input.mouseWheelDelta = window.consumeMouseWheelDelta();
  return input;
}

} // namespace

Application::Application(ApplicationConfig config)
  : config_(config) {}

int Application::run() {
  return config_.visual ? runVisual() : runHeadless();
}

int Application::runVisual() {
  logInfo("starting Observable Cosmos visual explorer");

  ThreadPool jobs;
  StreamSnapshot snapshot = buildInitialSnapshot(jobs, config_);
  logInfo(describeSnapshot(snapshot));

  NativeWindow window;
  if (!window.create("Observable Cosmos Explorer", config_.windowWidth, config_.windowHeight)) {
    logWarning("visual window unavailable; running headless bootstrap instead");
    return runHeadless();
  }

  UniverseView view(std::move(snapshot));

#if OC_ENABLE_VULKAN
  std::unique_ptr<VulkanExplorerRenderer> vulkanRenderer;
  if (config_.preferVulkanVisual) {
    config_.renderer.backend = RendererBackend::Vulkan;
    vulkanRenderer = std::make_unique<VulkanExplorerRenderer>();
    const WindowSize initialSize = window.clientSize();
    if (vulkanRenderer->initialize(
          window.nativeHandle(),
          initialSize.width,
          initialSize.height,
          config_.terrainStreaming)) {
      view.setGpuSurfaceEnabled(true);
      logInfo("vulkan planetary renderer active");
    } else {
      vulkanRenderer.reset();
      logWarning("vulkan planetary renderer unavailable; software fallback enabled");
    }
  }
#else
  (void)config_.renderer;
#endif

  auto previous = std::chrono::steady_clock::now();
  u64 frameIndex = 0;

  while (window.pumpEvents()) {
    if (window.isKeyDown(Key::Escape)) {
      break;
    }

    const auto now = std::chrono::steady_clock::now();
    const double deltaSeconds = std::chrono::duration<double>(now - previous).count();
    previous = now;

    view.update(deltaSeconds, collectVisualInput(window));

    const WindowSize size = window.clientSize();
#if OC_ENABLE_VULKAN
    if (vulkanRenderer) {
      TerrainStreamingStats diagnostics = vulkanRenderer->terrainStats();
      diagnostics.frameTimeMilliseconds = deltaSeconds * 1000.0;
      view.setSurfaceDiagnostics(diagnostics);
    }
#endif
    const SoftwareFrame& frame = view.render(size.width, size.height);
    SurfaceExplorerScene surfaceScene{};
    const bool gpuSurfaceFrame = view.usesGpuSurface() && view.buildSurfaceScene(surfaceScene);
    bool gpuSurfacePresented = false;

#if OC_ENABLE_VULKAN
    if (vulkanRenderer) {
      vulkanRenderer->resize(size.width, size.height);
    }
    if (gpuSurfaceFrame && vulkanRenderer) {
      if (vulkanRenderer->render(surfaceScene)) {
        vulkanRenderer->present();
        gpuSurfacePresented = true;
      }
    }
#else
    (void)gpuSurfaceFrame;
#endif

    if (gpuSurfacePresented) {
      window.presentOverlay(frame);
    } else {
      window.present(frame);
    }

    ++frameIndex;
  }

  {
    std::ostringstream stream;
    stream << "visual explorer closed after " << frameIndex << " frames";
    logInfo(stream.str());
  }

  return 0;
}

int Application::runHeadless() {
  logInfo("starting Observable Cosmos foundation bootstrap");

  CoordinateSystem coordinates;
  ScaleCamera camera;
  ThreadPool jobs;

  renderer_ = createRenderDevice(config_.renderer);
  if (!renderer_->initialize(config_.renderer)) {
    logError("renderer initialization failed");
    return 1;
  }

  StreamSnapshot snapshot = buildInitialSnapshot(jobs, config_);
  logInfo(describeSnapshot(snapshot));

  if (!snapshot.terrainKeys.empty() && !snapshot.resolvedSystems.empty() && !snapshot.resolvedSystems.front().planets.empty()) {
    const PlanetDescription& planet = snapshot.resolvedSystems.front().planets.front();
    PlanetTerrainGenerator terrain(TerrainSettings{planet.radiusMeters, planet.terrainSeed});
    TerrainPatch patch = terrain.generatePatch(snapshot.terrainKeys.front(), 8);
    std::ostringstream stream;
    stream << "generated terrain patch face=" << cubeFaceName(patch.key.face)
           << " lod=" << patch.key.level
           << " samples=" << patch.samples.size()
           << " error=" << patch.geometricErrorMeters << " m";
    logInfo(stream.str());
  }

  UniversalPosition farTravel = coordinates.translated(camera.position(), {0.0, 0.0, 2.5 * units::lightYear});
  camera.setPosition(farTravel, coordinates);
  {
    std::ostringstream stream;
    stream << "camera rebased to " << camera.position();
    logInfo(stream.str());
  }

  for (u64 frame = 0; frame < 3; ++frame) {
    FrameGraph graph;
    graph.addPass("classify scale representations");
    graph.addPass("stream camera-relative star proxies");
    graph.addPass("select planetary terrain lod");
    graph.addPass("record hdr and temporal upscaling hooks");

    FrameContext context;
    context.frameIndex = frame;
    context.simulationTimeSeconds = static_cast<double>(frame) / 60.0;
    context.cameraPosition = camera.position();

    renderer_->beginFrame(context);
    renderer_->submitFrameGraph(graph);
    renderer_->endFrame();
  }

  const RenderStats stats = renderer_->stats();
  {
    std::ostringstream stream;
    stream << "renderer backend=" << renderer_->backendName()
           << " submittedPasses=" << stats.submittedPasses;
    logInfo(stream.str());
  }

  renderer_->shutdown();
  logInfo("bootstrap complete");
  return 0;
}

} // namespace oc

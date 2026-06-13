#pragma once

#include "engine/core/Types.hpp"
#include "engine/math/Coordinate.hpp"
#include "engine/universe/CelestialTypes.hpp"
#include "engine/universe/GalaxyGenerator.hpp"
#include "engine/universe/StarSystemGenerator.hpp"
#include "engine/universe/UniverseGenerator.hpp"
#include "engine/universe/UniverseStreamer.hpp"
#include "engine/terrain/PlanetTerrainStreamer.hpp"
#include "engine/visual/CameraMath.hpp"
#include "engine/visual/SoftwareFrame.hpp"
#include "engine/visual/SurfaceExplorerRenderer.hpp"

#include <limits>
#include <string>

namespace oc {

enum class ExplorerScaleBand {
  Universe,
  Galaxy,
  StarSystem,
  PlanetaryOrbit,
  Atmosphere,
  Surface
};

struct VisualInput {
  double moveForward{};
  double moveRight{};
  double moveUp{};
  double lookDeltaX{};
  double lookDeltaY{};
  double lookYawAxis{};
  double lookPitchAxis{};
  bool nextTarget{};
  bool previousTarget{};
  bool travelToTarget{};
  bool toggleTimePaused{};
  bool resetView{};
  bool requestUniverseBand{};
  bool requestGalaxyBand{};
  bool requestSystemBand{};
  bool requestPlanetBand{};
  bool requestAtmosphereBand{};
  bool requestSurfaceBand{};
  bool fast{};
  bool leftClick{};
  int mouseX{};
  int mouseY{};
  int mouseWheelDelta{};
};

class UniverseView {
public:
  explicit UniverseView(StreamSnapshot snapshot);

  void update(double deltaSeconds, const VisualInput& input);
  void setGpuSurfaceEnabled(bool enabled) {
    gpuSurfaceEnabled_ = enabled;
  }
  bool usesGpuSurface() const {
    return gpuSurfaceEnabled_;
  }
  bool buildSurfaceScene(SurfaceExplorerScene& scene) const;
  void setSurfaceDiagnostics(TerrainStreamingStats stats) {
    surfaceDiagnostics_ = stats;
  }
  const SoftwareFrame& render(u32 width, u32 height);

  ExplorerScaleBand scaleBand() const {
    return scaleBand_;
  }

  UniversalPosition cameraPosition() const {
    return cameraPosition_;
  }

private:
  struct BodyRenderPoint {
    bool visible{};
    int x{};
    int y{};
    double depthMeters{};
    double radiusPixels{};
  };

  void resetCamera();
  void resizeFrame(u32 width, u32 height);
  void updateSelection(double deltaSeconds, const VisualInput& input);
  void updateCamera(double deltaSeconds, const VisualInput& input);
  void updateTravel(double deltaSeconds);
  void updateProximitySelection();
  void updateScaleBand();
  void updatePlanetaryAltitudeConstraints();
  void toggleTimePaused();
  void startTravelToSelectedGalaxy();
  void startTravelToBand(ExplorerScaleBand requestedBand);
  void startTravelToTarget();
  void orientToward(const UniversalPosition& target, double blend);
  void resolveActiveSystem(std::size_t starCatalogIndex);
  void resolveActiveGalaxy(std::size_t galaxyCatalogIndex);
  std::size_t nearestGalaxyCatalogIndex(double& outDistanceMeters) const;
  std::size_t nearestStarCatalogIndex(double& outDistanceMeters) const;
  std::size_t nearestPlanetIndex(const StarSystem& system, double& outDistanceMeters) const;

  UniversalPosition galaxyPosition(const GeneratedGalaxy& galaxy) const;
  UniversalPosition activeGalaxyPosition() const;
  UniversalPosition positionFromGalaxyMeters(const Vec3d& galaxyMeters) const;
  UniversalPosition offsetPosition(const UniversalPosition& origin, const Vec3d& offsetMeters) const;
  UniversalPosition selectedStarPosition() const;
  UniversalPosition selectedPlanetPosition() const;
  Vec3d selectedPlanetUp() const;
  double selectedPlanetAltitudeMeters() const;
  double selectedPlanetAtmosphereHeightMeters() const;
  double selectedPlanetTerrainHeightMeters(const Vec3d& unitPosition) const;
  Vec3d cameraRelativeMeters(const UniversalPosition& position) const;
  CameraBasis currentCameraBasis() const;
  CameraBasis planetLocalCameraBasis(const Vec3d& up) const;

  BodyRenderPoint projectBody(const UniversalPosition& position, double radiusMeters, double minimumPixels, double maximumPixels) const;
  BodyRenderPoint projectGalaxyProxy(const GeneratedGalaxy& galaxy) const;
  BodyRenderPoint projectGalaxyPoint(const GeneratedStar& star) const;

  void clearBackground();
  void drawAtmosphereSurfaceFallback();
  void drawAtmosphereAndSurfaceView();
  void drawUniverseGalaxies();
  void drawUniverseGrid();
  void drawGalaxyPointCloud();
  void drawScaleGrid();
  void drawSelectedSystem3D();
  void drawOrbitPath(const StarSystem& system, const PlanetDescription& planet, u32 colorRgb, u8 alpha);
  void drawPlanetaryFocus(const StarSystem& system, const PlanetDescription& planet);
  void drawHud();

  void blendPixel(int x, int y, u32 rgb, u8 alpha);
  void drawFilledCircle(int cx, int cy, int radius, u32 rgb, u8 alpha);
  void drawShadedSphere(int cx, int cy, int radius, u32 rgb, u8 alpha, double lightX, double lightY);
  void drawAtmosphereGlow(int cx, int cy, int radius, u32 rgb, u8 alpha);
  void drawCircleOutline(int cx, int cy, int radius, u32 rgb, u8 alpha);
  void drawLine(int x0, int y0, int x1, int y1, u32 rgb, u8 alpha);
  void drawRect(int x, int y, int width, int height, u32 rgb, u8 alpha);
  void addText(int x, int y, u32 rgb, const std::string& text);

  const StarSystem* selectedSystem() const;
  const PlanetDescription* selectedPlanet() const;

  StreamSnapshot snapshot_;
  SoftwareFrame frame_;
  CoordinateSystem coordinates_;
  StarSystemGenerator systemGenerator_;
  PerspectiveProjection projection_;
  UniversalPosition cameraPosition_{};
  Vec3d cameraVelocityMetersPerSecond_{};
  double yawRadians_{0.0};
  double pitchRadians_{-0.08};
  double movementSpeedMetersPerSecond_{1.0};
  double speedScale_{1.0};
  double simulationTimeSeconds_{0.0};
  double selectionCooldownSeconds_{0.0};
  double timeToggleCooldownSeconds_{0.0};
  double nearestGalaxyDistanceMeters_{std::numeric_limits<double>::infinity()};
  double nearestStarDistanceMeters_{std::numeric_limits<double>::infinity()};
  double nearestPlanetDistanceMeters_{std::numeric_limits<double>::infinity()};
  double selectedPlanetAltitudeMeters_{std::numeric_limits<double>::infinity()};
  double selectedPlanetTerrainHeightMeters_{0.0};
  bool timePaused_{false};
  bool traveling_{false};
  UniversalPosition travelTarget_{};
  Vec3d planetTravelDirection_{1.0, 0.0, 0.0};
  ExplorerScaleBand travelTargetBand_{ExplorerScaleBand::Universe};
  ExplorerScaleBand scaleBand_{ExplorerScaleBand::Universe};
  GeneratedGalaxy activeGalaxy_{};
  bool activeGalaxyValid_{false};
  std::size_t activeGalaxyCatalogIndex_{0};
  std::size_t selectedGalaxyIndex_{0};
  StarSystem activeSystem_{};
  bool activeSystemValid_{false};
  std::size_t activeStarCatalogIndex_{0};
  std::size_t selectedSystemIndex_{0};
  std::size_t selectedPlanetIndex_{0};
  bool gpuSurfaceEnabled_{false};
  TerrainStreamingStats surfaceDiagnostics_{};
};

const char* explorerScaleBandName(ExplorerScaleBand band);

} // namespace oc

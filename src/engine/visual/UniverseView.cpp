#include "engine/visual/UniverseView.hpp"

#include "engine/math/Hash.hpp"
#include "engine/math/Noise.hpp"
#include "engine/math/Units.hpp"
#include "engine/physics/Orbit.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <numbers>
#include <sstream>
#include <utility>
#include <vector>

namespace oc {
namespace {

u8 red(u32 rgb) {
  return static_cast<u8>((rgb >> 16u) & 0xffu);
}

u8 green(u32 rgb) {
  return static_cast<u8>((rgb >> 8u) & 0xffu);
}

u8 blue(u32 rgb) {
  return static_cast<u8>(rgb & 0xffu);
}

u32 rgb(u8 r, u8 g, u8 b) {
  return (static_cast<u32>(r) << 16u) | (static_cast<u32>(g) << 8u) | static_cast<u32>(b);
}

u32 scaleColor(u32 color, double scale) {
  return rgb(
    static_cast<u8>(std::clamp(static_cast<int>(std::lround(red(color) * scale)), 0, 255)),
    static_cast<u8>(std::clamp(static_cast<int>(std::lround(green(color) * scale)), 0, 255)),
    static_cast<u8>(std::clamp(static_cast<int>(std::lround(blue(color) * scale)), 0, 255)));
}

u32 starColor(StarClass starClass) {
  switch (starClass) {
  case StarClass::O:
    return 0x9fc5ffu;
  case StarClass::B:
    return 0xb8d4ffu;
  case StarClass::A:
    return 0xd8e6ffu;
  case StarClass::F:
    return 0xfff1c1u;
  case StarClass::G:
    return 0xffdd82u;
  case StarClass::K:
    return 0xffa65au;
  case StarClass::M:
    return 0xff6d5au;
  case StarClass::WhiteDwarf:
    return 0xd9f1ffu;
  case StarClass::NeutronStar:
    return 0x92fff4u;
  case StarClass::BlackHole:
    return 0x7f5cffu;
  }
  return 0xffffffu;
}

u32 planetColor(PlanetType type) {
  switch (type) {
  case PlanetType::BarrenRock:
    return 0xa8a095u;
  case PlanetType::Terrestrial:
    return 0x62b889u;
  case PlanetType::Ocean:
    return 0x4f9dffu;
  case PlanetType::Desert:
    return 0xd7a35bu;
  case PlanetType::Ice:
    return 0xc8efffu;
  case PlanetType::GasGiant:
    return 0xe0b37eu;
  case PlanetType::IceGiant:
    return 0x83d8e8u;
  case PlanetType::Lava:
    return 0xff6844u;
  case PlanetType::Dwarf:
    return 0xb7b7b7u;
  case PlanetType::Artificial:
    return 0xd8d8ffu;
  }
  return 0xffffffu;
}

u32 galaxyColor(GalaxyType type) {
  switch (type) {
  case GalaxyType::Spiral:
    return 0xcfdcffu;
  case GalaxyType::Elliptical:
    return 0xffd8a5u;
  case GalaxyType::Irregular:
    return 0x9fd7ffu;
  }
  return 0xffffffu;
}

std::string formatFixed(double value, int precision) {
  std::ostringstream stream;
  stream << std::fixed << std::setprecision(precision) << value;
  return stream.str();
}

std::string formatDistanceMeters(double meters) {
  const double absMeters = std::abs(meters);
  if (absMeters >= units::lightYear * 0.1) {
    return formatFixed(meters / units::lightYear, 2) + " ly";
  }
  if (absMeters >= units::astronomicalUnit * 0.1) {
    return formatFixed(meters / units::astronomicalUnit, 2) + " AU";
  }
  if (absMeters >= units::kilometer) {
    return formatFixed(meters / units::kilometer, 0) + " km";
  }
  return formatFixed(meters, 0) + " m";
}

std::string formatSpeed(double metersPerSecond) {
  if (metersPerSecond >= units::lightYear) {
    return formatFixed(metersPerSecond / units::lightYear, 1) + " ly/s";
  }
  if (metersPerSecond >= units::astronomicalUnit) {
    return formatFixed(metersPerSecond / units::astronomicalUnit, 2) + " AU/s";
  }
  if (metersPerSecond >= units::kilometer) {
    return formatFixed(metersPerSecond / units::kilometer, 0) + " km/s";
  }
  return formatFixed(metersPerSecond, 0) + " m/s";
}

double lengthOrZero(const Vec3d& value) {
  return std::sqrt(std::max(0.0, value.lengthSquared()));
}

Vec3d safeNormalized(const Vec3d& value, const Vec3d& fallback) {
  const double len = lengthOrZero(value);
  return len > 1.0e-9 ? value / len : fallback;
}

bool pointInRect(int px, int py, int x, int y, int width, int height) {
  return px >= x && py >= y && px < x + width && py < y + height;
}

u32 terrainBaseColor(PlanetType type) {
  switch (type) {
  case PlanetType::Ocean:
    return 0x2f78b7u;
  case PlanetType::Desert:
    return 0xb8894bu;
  case PlanetType::Ice:
    return 0xb8dce8u;
  case PlanetType::Lava:
    return 0x653328u;
  case PlanetType::Terrestrial:
    return 0x3f7d4bu;
  case PlanetType::GasGiant:
  case PlanetType::IceGiant:
    return 0x9c9fb0u;
  default:
    return 0x68645du;
  }
}

} // namespace

const char* explorerScaleBandName(ExplorerScaleBand band) {
  switch (band) {
  case ExplorerScaleBand::Universe:
    return "Universe";
  case ExplorerScaleBand::Galaxy:
    return "Galaxy";
  case ExplorerScaleBand::StarSystem:
    return "Star system";
  case ExplorerScaleBand::PlanetaryOrbit:
    return "Planetary orbit";
  case ExplorerScaleBand::Atmosphere:
    return "Atmosphere";
  case ExplorerScaleBand::Surface:
    return "Surface";
  }
  return "Unknown";
}

UniverseView::UniverseView(StreamSnapshot snapshot)
  : snapshot_(std::move(snapshot)),
    systemGenerator_(snapshot_.universeSeed) {
  if (!snapshot_.galaxyCatalog.empty()) {
    resolveActiveGalaxy(0);
  } else if (!snapshot_.starCatalog.empty()) {
    resolveActiveSystem(0);
  }
  resetCamera();
}

void UniverseView::update(double deltaSeconds, const VisualInput& input) {
  deltaSeconds = std::clamp(deltaSeconds, 0.0, 0.1);
  timeToggleCooldownSeconds_ = std::max(0.0, timeToggleCooldownSeconds_ - deltaSeconds);
  const bool pauseButtonClicked = input.leftClick && pointInRect(input.mouseX, input.mouseY, 352, 26, 118, 30);
  if ((input.toggleTimePaused || pauseButtonClicked) && timeToggleCooldownSeconds_ <= 0.0) {
    toggleTimePaused();
  }

  if (!timePaused_) {
    simulationTimeSeconds_ += deltaSeconds * units::secondsPerDay * 16.0;
  }

  updateProximitySelection();
  updateSelection(deltaSeconds, input);

  if (input.requestUniverseBand) {
    startTravelToBand(ExplorerScaleBand::Universe);
  } else if (input.requestGalaxyBand) {
    startTravelToBand(ExplorerScaleBand::Galaxy);
  } else if (input.requestSystemBand) {
    startTravelToBand(ExplorerScaleBand::StarSystem);
  } else if (input.requestPlanetBand) {
    startTravelToBand(ExplorerScaleBand::PlanetaryOrbit);
  } else if (input.requestAtmosphereBand) {
    startTravelToBand(ExplorerScaleBand::Atmosphere);
  } else if (input.requestSurfaceBand) {
    startTravelToBand(ExplorerScaleBand::Surface);
  } else if (input.travelToTarget) {
    startTravelToTarget();
  }

  if (input.resetView) {
    resetCamera();
  }

  if (input.mouseWheelDelta != 0) {
    speedScale_ = std::clamp(speedScale_ * std::pow(1.28, static_cast<double>(input.mouseWheelDelta)), 0.00001, 500.0);
  }

  updateCamera(deltaSeconds, input);
  updateTravel(deltaSeconds);
  updateProximitySelection();
  updatePlanetaryAltitudeConstraints();
  updateScaleBand();
}

const SoftwareFrame& UniverseView::render(u32 width, u32 height) {
  resizeFrame(width, height);
  frame_.text.clear();
  projection_ = {width, height, 1.0471975512, 0.05};

  if (scaleBand_ == ExplorerScaleBand::Atmosphere || scaleBand_ == ExplorerScaleBand::Surface) {
    drawAtmosphereAndSurfaceView();
  } else if (scaleBand_ == ExplorerScaleBand::Universe) {
    clearBackground();
    drawUniverseGrid();
    drawUniverseGalaxies();
  } else {
    clearBackground();
    drawScaleGrid();
    drawGalaxyPointCloud();
    drawSelectedSystem3D();
  }
  drawHud();

  return frame_;
}

void UniverseView::resetCamera() {
  UniversalPosition overview;
  overview.localMeters = {0.0, 12'000'000.0 * units::lightYear, -96'000'000.0 * units::lightYear};
  cameraPosition_ = coordinates_.normalize(overview);
  cameraVelocityMetersPerSecond_ = {};
  yawRadians_ = 0.0;
  pitchRadians_ = -0.115;
  speedScale_ = 1.0;
  traveling_ = false;
  updateScaleBand();
}

void UniverseView::resizeFrame(u32 width, u32 height) {
  width = std::max<u32>(1, width);
  height = std::max<u32>(1, height);
  if (frame_.width != width || frame_.height != height || frame_.pixelsRgb.size() != static_cast<std::size_t>(width) * height) {
    frame_.width = width;
    frame_.height = height;
    frame_.pixelsRgb.assign(static_cast<std::size_t>(width) * height, 0);
  }
}

void UniverseView::updateSelection(double deltaSeconds, const VisualInput& input) {
  selectionCooldownSeconds_ = std::max(0.0, selectionCooldownSeconds_ - deltaSeconds);
  if (selectionCooldownSeconds_ > 0.0) {
    return;
  }

  const bool cycleNext = input.nextTarget;
  const bool cyclePrevious = input.previousTarget;
  if (!cycleNext && !cyclePrevious) {
    return;
  }

  if (scaleBand_ == ExplorerScaleBand::Universe && !snapshot_.galaxyCatalog.empty()) {
    if (cycleNext) {
      selectedGalaxyIndex_ = (selectedGalaxyIndex_ + 1u) % snapshot_.galaxyCatalog.size();
    } else {
      selectedGalaxyIndex_ = selectedGalaxyIndex_ == 0 ? snapshot_.galaxyCatalog.size() - 1u : selectedGalaxyIndex_ - 1u;
    }
    resolveActiveGalaxy(selectedGalaxyIndex_);
  } else if (scaleBand_ == ExplorerScaleBand::Galaxy && !snapshot_.starCatalog.empty()) {
    if (cycleNext) {
      selectedSystemIndex_ = (selectedSystemIndex_ + 1u) % snapshot_.starCatalog.size();
    } else {
      selectedSystemIndex_ = selectedSystemIndex_ == 0 ? snapshot_.starCatalog.size() - 1u : selectedSystemIndex_ - 1u;
    }
    resolveActiveSystem(selectedSystemIndex_);
    selectedPlanetIndex_ = 0;
  } else if (const StarSystem* system = selectedSystem()) {
    if (!system->planets.empty()) {
      if (cycleNext) {
        selectedPlanetIndex_ = (selectedPlanetIndex_ + 1u) % system->planets.size();
      } else {
        selectedPlanetIndex_ = selectedPlanetIndex_ == 0 ? system->planets.size() - 1u : selectedPlanetIndex_ - 1u;
      }
    }
  }

  selectionCooldownSeconds_ = 0.18;
}

void UniverseView::updateCamera(double deltaSeconds, const VisualInput& input) {
  const double mouseSensitivity = 0.0022;
  yawRadians_ += input.lookDeltaX * mouseSensitivity;
  pitchRadians_ -= input.lookDeltaY * mouseSensitivity;

  const double keyLookSpeed = input.fast ? 1.7 : 0.9;
  yawRadians_ += input.lookYawAxis * keyLookSpeed * deltaSeconds;
  pitchRadians_ += input.lookPitchAxis * keyLookSpeed * deltaSeconds;
  pitchRadians_ = std::clamp(pitchRadians_, -1.48, 1.48);

  const CameraBasis basis = makeCameraBasis(yawRadians_, pitchRadians_);
  double bandBaseSpeed =
    scaleBand_ == ExplorerScaleBand::Universe ? 3'000'000.0 * units::lightYear :
    scaleBand_ == ExplorerScaleBand::Galaxy ? 3200.0 * units::lightYear :
    scaleBand_ == ExplorerScaleBand::StarSystem ? 2.0 * units::astronomicalUnit :
    scaleBand_ == ExplorerScaleBand::PlanetaryOrbit ? 450.0 * units::kilometer :
    scaleBand_ == ExplorerScaleBand::Atmosphere ? 12.0 * units::kilometer :
    35.0;

  if (scaleBand_ == ExplorerScaleBand::Universe && std::isfinite(nearestGalaxyDistanceMeters_) && nearestGalaxyDistanceMeters_ < 8'000'000.0 * units::lightYear) {
    bandBaseSpeed = std::clamp(nearestGalaxyDistanceMeters_ * 0.30, 1500.0 * units::lightYear, 3'000'000.0 * units::lightYear);
  } else if (scaleBand_ == ExplorerScaleBand::Galaxy && std::isfinite(nearestStarDistanceMeters_) && nearestStarDistanceMeters_ < 120.0 * units::lightYear) {
    bandBaseSpeed = std::clamp(nearestStarDistanceMeters_ * 0.35, 0.25 * units::astronomicalUnit, 3200.0 * units::lightYear);
  } else if (scaleBand_ == ExplorerScaleBand::StarSystem) {
    const double activeStarDistance = lengthOrZero(cameraRelativeMeters(selectedStarPosition()));
    if (activeStarDistance > 100.0 * units::astronomicalUnit) {
      bandBaseSpeed = std::clamp(activeStarDistance * 0.35, 2.0 * units::astronomicalUnit, 1.0 * units::lightYear);
    } else if (std::isfinite(nearestPlanetDistanceMeters_) && nearestPlanetDistanceMeters_ < 2.0 * units::astronomicalUnit) {
      bandBaseSpeed = std::clamp(nearestPlanetDistanceMeters_ * 0.45, 50.0 * units::kilometer, 2.0 * units::astronomicalUnit);
    }
  } else if (scaleBand_ == ExplorerScaleBand::PlanetaryOrbit && std::isfinite(nearestPlanetDistanceMeters_)) {
    bandBaseSpeed = std::clamp(nearestPlanetDistanceMeters_ * 0.18, 5.0 * units::kilometer, 0.02 * units::astronomicalUnit);
  } else if (scaleBand_ == ExplorerScaleBand::Atmosphere && std::isfinite(selectedPlanetAltitudeMeters_)) {
    bandBaseSpeed = std::clamp(std::max(500.0, selectedPlanetAltitudeMeters_) * 0.24, 80.0, 30.0 * units::kilometer);
  } else if (scaleBand_ == ExplorerScaleBand::Surface) {
    bandBaseSpeed = std::clamp(18.0 + selectedPlanetAltitudeMeters_ * 0.015, 12.0, 120.0);
  }

  movementSpeedMetersPerSecond_ = bandBaseSpeed * speedScale_ * (input.fast ? 8.0 : 1.0);

  Vec3d move;
  if (scaleBand_ == ExplorerScaleBand::Atmosphere || scaleBand_ == ExplorerScaleBand::Surface) {
    const Vec3d up = selectedPlanetUp();
    const Vec3d tangentForward = safeNormalized(basis.forward - up * dot(basis.forward, up), basis.forward);
    const Vec3d tangentRight = safeNormalized(basis.right - up * dot(basis.right, up), basis.right);
    move =
      tangentForward * input.moveForward +
      tangentRight * input.moveRight +
      up * input.moveUp;
  } else {
    move =
      basis.forward * input.moveForward +
      basis.right * input.moveRight +
      basis.up * input.moveUp;
  }

  if (move.lengthSquared() > 1.0e-9) {
    traveling_ = false;
    move = normalized(move);
    cameraPosition_ = coordinates_.translated(cameraPosition_, move * movementSpeedMetersPerSecond_ * deltaSeconds);
  }
}

void UniverseView::updateTravel(double deltaSeconds) {
  if (!traveling_) {
    return;
  }

  const Vec3d relative = coordinates_.cameraRelativeMeters(travelTarget_, cameraPosition_);
  const double distance = lengthOrZero(relative);
  const double tolerance =
    travelTargetBand_ == ExplorerScaleBand::Universe ? 20'000.0 * units::lightYear :
    travelTargetBand_ == ExplorerScaleBand::Galaxy ? 5'000.0 * units::lightYear :
    travelTargetBand_ == ExplorerScaleBand::StarSystem ? 0.02 * units::astronomicalUnit :
    travelTargetBand_ == ExplorerScaleBand::PlanetaryOrbit ? std::max(100'000.0, selectedPlanet() ? selectedPlanet()->radiusMeters * 0.04 : 100'000.0) :
    travelTargetBand_ == ExplorerScaleBand::Atmosphere ? 2'000.0 :
    8.0;

  if (distance <= tolerance) {
    cameraPosition_ = coordinates_.normalize(travelTarget_);
    traveling_ = false;
    scaleBand_ = travelTargetBand_;
    return;
  }

  const double travelRate =
    travelTargetBand_ == ExplorerScaleBand::Universe ? 0.85 :
    travelTargetBand_ == ExplorerScaleBand::Galaxy ? 1.05 :
    travelTargetBand_ == ExplorerScaleBand::StarSystem ? 1.45 :
    travelTargetBand_ == ExplorerScaleBand::PlanetaryOrbit ? 2.0 :
    travelTargetBand_ == ExplorerScaleBand::Atmosphere ? 2.8 :
    3.4;
  const double fraction = std::clamp(1.0 - std::exp(-travelRate * deltaSeconds), 0.0, 0.24);
  cameraPosition_ = coordinates_.translated(cameraPosition_, relative * fraction);
  orientToward(travelTarget_, 0.08);
}

void UniverseView::updateProximitySelection() {
  double nearestGalaxyDistance = std::numeric_limits<double>::infinity();
  const std::size_t nearestGalaxy = nearestGalaxyCatalogIndex(nearestGalaxyDistance);
  nearestGalaxyDistanceMeters_ = nearestGalaxyDistance;

  if (nearestGalaxy != std::numeric_limits<std::size_t>::max()) {
    const bool shouldResolveNearest =
      !activeGalaxyValid_ ||
      nearestGalaxyDistance < 1'200'000.0 * units::lightYear ||
      activeGalaxyCatalogIndex_ >= snapshot_.galaxyCatalog.size();

    if (shouldResolveNearest && nearestGalaxy != activeGalaxyCatalogIndex_) {
      resolveActiveGalaxy(nearestGalaxy);
    }
  }

  double nearestStarDistance = std::numeric_limits<double>::infinity();
  const std::size_t nearestStar = nearestStarCatalogIndex(nearestStarDistance);
  nearestStarDistanceMeters_ = nearestStarDistance;

  if (nearestStar != std::numeric_limits<std::size_t>::max()) {
    const bool shouldResolveNearest =
      !activeSystemValid_ ||
      nearestStarDistance < 120.0 * units::lightYear ||
      activeStarCatalogIndex_ >= snapshot_.starCatalog.size();

    if (shouldResolveNearest && nearestStar != activeStarCatalogIndex_) {
      resolveActiveSystem(nearestStar);
    }
  }

  nearestPlanetDistanceMeters_ = std::numeric_limits<double>::infinity();
  if (const StarSystem* system = selectedSystem()) {
    if (!system->planets.empty()) {
      double nearestPlanetDistance = std::numeric_limits<double>::infinity();
      const std::size_t nearestPlanet = nearestPlanetIndex(*system, nearestPlanetDistance);
      nearestPlanetDistanceMeters_ = nearestPlanetDistance;

      const bool shouldSelectNearestPlanet =
        nearestPlanet != std::numeric_limits<std::size_t>::max() &&
        (scaleBand_ == ExplorerScaleBand::PlanetaryOrbit ||
         nearestPlanetDistance < 0.4 * units::astronomicalUnit ||
         nearestStarDistanceMeters_ < 0.25 * units::lightYear);

      if (shouldSelectNearestPlanet) {
        selectedPlanetIndex_ = nearestPlanet;
      }
    }
  }
}

void UniverseView::updatePlanetaryAltitudeConstraints() {
  selectedPlanetAltitudeMeters_ = selectedPlanetAltitudeMeters();
  selectedPlanetTerrainHeightMeters_ = 0.0;

  const PlanetDescription* planet = selectedPlanet();
  if (!planet || !std::isfinite(selectedPlanetAltitudeMeters_)) {
    return;
  }

  const Vec3d up = selectedPlanetUp();
  selectedPlanetTerrainHeightMeters_ = selectedPlanetTerrainHeightMeters(up);
  const double minClearance =
    scaleBand_ == ExplorerScaleBand::Surface ? 2.0 :
    scaleBand_ == ExplorerScaleBand::Atmosphere ? 8.0 :
    0.0;

  if (selectedPlanetAltitudeMeters_ < minClearance) {
    const UniversalPosition planetPosition = selectedPlanetPosition();
    const double targetRadius = planet->radiusMeters + selectedPlanetTerrainHeightMeters_ + minClearance;
    cameraPosition_ = offsetPosition(planetPosition, up * targetRadius);
    selectedPlanetAltitudeMeters_ = minClearance;
  }
}

void UniverseView::toggleTimePaused() {
  timePaused_ = !timePaused_;
  timeToggleCooldownSeconds_ = 0.22;
}

void UniverseView::startTravelToSelectedGalaxy() {
  if (!activeGalaxyValid_ && !snapshot_.galaxyCatalog.empty()) {
    resolveActiveGalaxy(selectedGalaxyIndex_ % snapshot_.galaxyCatalog.size());
  }

  const UniversalPosition galaxy = activeGalaxyPosition();
  const double offset = activeGalaxyValid_ ? activeGalaxy_.radiusMeters * 2.8 : 180'000.0 * units::lightYear;
  travelTarget_ = offsetPosition(galaxy, {0.0, offset * 0.22, -offset});
  travelTargetBand_ = ExplorerScaleBand::Galaxy;
  traveling_ = true;
  orientToward(galaxy, 1.0);
}

void UniverseView::updateScaleBand() {
  const double galaxyDistance = activeGalaxyValid_
    ? lengthOrZero(cameraRelativeMeters(activeGalaxyPosition()))
    : std::numeric_limits<double>::infinity();
  const Vec3d starRelative = cameraRelativeMeters(selectedStarPosition());
  const double starDistance = lengthOrZero(starRelative);
  const PlanetDescription* planet = selectedPlanet();
  const double planetDistance = planet ? lengthOrZero(cameraRelativeMeters(selectedPlanetPosition())) : std::numeric_limits<double>::infinity();

  const double atmosphereHeight = planet ? selectedPlanetAtmosphereHeightMeters() : 0.0;
  const double altitude = planet ? selectedPlanetAltitudeMeters() : std::numeric_limits<double>::infinity();

  if (galaxyDistance > 900'000.0 * units::lightYear) {
    scaleBand_ = ExplorerScaleBand::Universe;
  } else if (planet && altitude <= std::max(250.0, planet->radiusMeters * 0.0015)) {
    scaleBand_ = ExplorerScaleBand::Surface;
  } else if (planet && altitude <= atmosphereHeight) {
    scaleBand_ = ExplorerScaleBand::Atmosphere;
  } else if (planet && planetDistance < std::max(planet->radiusMeters * 500.0, 0.08 * units::astronomicalUnit)) {
    scaleBand_ = ExplorerScaleBand::PlanetaryOrbit;
  } else if (starDistance < 4.0 * units::lightYear) {
    scaleBand_ = ExplorerScaleBand::StarSystem;
  } else {
    scaleBand_ = ExplorerScaleBand::Galaxy;
  }
}

void UniverseView::startTravelToBand(ExplorerScaleBand requestedBand) {
  travelTargetBand_ = requestedBand;

  if (requestedBand == ExplorerScaleBand::Universe) {
    UniversalPosition overview;
    overview.localMeters = {0.0, 12'000'000.0 * units::lightYear, -96'000'000.0 * units::lightYear};
    travelTarget_ = coordinates_.normalize(overview);
    traveling_ = true;
    orientToward(activeGalaxyPosition(), 1.0);
    return;
  }

  if (requestedBand == ExplorerScaleBand::Galaxy) {
    startTravelToSelectedGalaxy();
    return;
  }

  if (requestedBand == ExplorerScaleBand::StarSystem || !selectedPlanet()) {
    travelTargetBand_ = ExplorerScaleBand::StarSystem;
    const UniversalPosition star = selectedStarPosition();
    travelTarget_ = offsetPosition(star, {-18.0 * units::astronomicalUnit, 7.0 * units::astronomicalUnit, -24.0 * units::astronomicalUnit});
    traveling_ = true;
    orientToward(star, 1.0);
    return;
  }

  const UniversalPosition star = selectedStarPosition();
  const UniversalPosition planet = selectedPlanetPosition();
  const Vec3d starToPlanet = safeNormalized(coordinates_.cameraRelativeMeters(planet, star), {1.0, 0.0, 0.0});
  const double radius = selectedPlanet()->radiusMeters;

  if (requestedBand == ExplorerScaleBand::Atmosphere) {
    travelTarget_ = offsetPosition(planet, starToPlanet * (radius + selectedPlanetAtmosphereHeightMeters() * 0.55));
  } else if (requestedBand == ExplorerScaleBand::Surface) {
    const double terrainHeight = selectedPlanetTerrainHeightMeters(starToPlanet);
    travelTarget_ = offsetPosition(planet, starToPlanet * (radius + terrainHeight + 2.0));
  } else {
    travelTarget_ = offsetPosition(planet, starToPlanet * radius * 10.0 + Vec3d{0.0, radius * 3.5, 0.0});
  }
  traveling_ = true;
  orientToward(planet, 1.0);
}

void UniverseView::startTravelToTarget() {
  if (scaleBand_ == ExplorerScaleBand::Universe) {
    startTravelToBand(ExplorerScaleBand::Galaxy);
  } else if (scaleBand_ == ExplorerScaleBand::Galaxy) {
    startTravelToBand(ExplorerScaleBand::StarSystem);
  } else if (scaleBand_ == ExplorerScaleBand::StarSystem) {
    startTravelToBand(ExplorerScaleBand::PlanetaryOrbit);
  } else if (scaleBand_ == ExplorerScaleBand::PlanetaryOrbit) {
    startTravelToBand(ExplorerScaleBand::Atmosphere);
  } else if (scaleBand_ == ExplorerScaleBand::Atmosphere) {
    startTravelToBand(ExplorerScaleBand::Surface);
  } else {
    startTravelToBand(ExplorerScaleBand::PlanetaryOrbit);
  }
}

void UniverseView::orientToward(const UniversalPosition& target, double blend) {
  const Vec3d relative = cameraRelativeMeters(target);
  const Vec3d direction = safeNormalized(relative, {0.0, 0.0, 1.0});
  const double targetYaw = std::atan2(direction.x, direction.z);
  const double targetPitch = std::asin(std::clamp(direction.y, -1.0, 1.0));
  blend = std::clamp(blend, 0.0, 1.0);

  double yawDelta = targetYaw - yawRadians_;
  while (yawDelta > std::numbers::pi) {
    yawDelta -= 2.0 * std::numbers::pi;
  }
  while (yawDelta < -std::numbers::pi) {
    yawDelta += 2.0 * std::numbers::pi;
  }

  yawRadians_ += yawDelta * blend;
  pitchRadians_ += (targetPitch - pitchRadians_) * blend;
  pitchRadians_ = std::clamp(pitchRadians_, -1.48, 1.48);
}

void UniverseView::resolveActiveSystem(std::size_t starCatalogIndex) {
  if (starCatalogIndex >= snapshot_.starCatalog.size()) {
    return;
  }

  selectedSystemIndex_ = starCatalogIndex;
  activeStarCatalogIndex_ = starCatalogIndex;
  activeSystem_ = systemGenerator_.generate(snapshot_.starCatalog[starCatalogIndex]);
  activeSystemValid_ = true;

  if (activeSystem_.planets.empty()) {
    selectedPlanetIndex_ = 0;
  } else {
    selectedPlanetIndex_ %= activeSystem_.planets.size();
  }
}

void UniverseView::resolveActiveGalaxy(std::size_t galaxyCatalogIndex) {
  if (galaxyCatalogIndex >= snapshot_.galaxyCatalog.size()) {
    return;
  }

  selectedGalaxyIndex_ = galaxyCatalogIndex;
  activeGalaxyCatalogIndex_ = galaxyCatalogIndex;
  activeGalaxy_ = snapshot_.galaxyCatalog[galaxyCatalogIndex];
  activeGalaxyValid_ = true;

  GalaxyGenerator galaxy(galaxyParamsFor(activeGalaxy_));
  const std::size_t starCount = std::max<std::size_t>(1024, snapshot_.starCatalog.size());
  snapshot_.starCatalog = galaxy.generateCatalogWindow(0, starCount);
  systemGenerator_ = StarSystemGenerator(activeGalaxy_.seed);
  selectedSystemIndex_ = 0;
  selectedPlanetIndex_ = 0;
  activeSystemValid_ = false;

  if (!snapshot_.starCatalog.empty()) {
    resolveActiveSystem(0);
  }
}

std::size_t UniverseView::nearestGalaxyCatalogIndex(double& outDistanceMeters) const {
  outDistanceMeters = std::numeric_limits<double>::infinity();
  std::size_t nearest = std::numeric_limits<std::size_t>::max();

  for (std::size_t i = 0; i < snapshot_.galaxyCatalog.size(); ++i) {
    const double distance = lengthOrZero(coordinates_.cameraRelativeMeters(galaxyPosition(snapshot_.galaxyCatalog[i]), cameraPosition_));
    if (distance < outDistanceMeters) {
      outDistanceMeters = distance;
      nearest = i;
    }
  }

  return nearest;
}

std::size_t UniverseView::nearestStarCatalogIndex(double& outDistanceMeters) const {
  outDistanceMeters = std::numeric_limits<double>::infinity();
  std::size_t nearest = std::numeric_limits<std::size_t>::max();

  for (std::size_t i = 0; i < snapshot_.starCatalog.size(); ++i) {
    const UniversalPosition position = positionFromGalaxyMeters(snapshot_.starCatalog[i].positionInGalaxyMeters);
    const double distance = lengthOrZero(coordinates_.cameraRelativeMeters(position, cameraPosition_));
    if (distance < outDistanceMeters) {
      outDistanceMeters = distance;
      nearest = i;
    }
  }

  return nearest;
}

std::size_t UniverseView::nearestPlanetIndex(const StarSystem& system, double& outDistanceMeters) const {
  outDistanceMeters = std::numeric_limits<double>::infinity();
  std::size_t nearest = std::numeric_limits<std::size_t>::max();
  const UniversalPosition starPosition = selectedStarPosition();

  for (std::size_t i = 0; i < system.planets.size(); ++i) {
    const UniversalPosition planetPosition = offsetPosition(
      starPosition,
      positionFromOrbitalElements(system.planets[i].orbit, simulationTimeSeconds_));
    const double distance = lengthOrZero(cameraRelativeMeters(planetPosition));
    if (distance < outDistanceMeters) {
      outDistanceMeters = distance;
      nearest = i;
    }
  }

  return nearest;
}

UniversalPosition UniverseView::positionFromGalaxyMeters(const Vec3d& galaxyMeters) const {
  return offsetPosition(activeGalaxyPosition(), galaxyMeters);
}

UniversalPosition UniverseView::galaxyPosition(const GeneratedGalaxy& galaxy) const {
  UniversalPosition position;
  position.localMeters = galaxy.positionMeters;
  return coordinates_.normalize(position);
}

UniversalPosition UniverseView::activeGalaxyPosition() const {
  return activeGalaxyValid_ ? galaxyPosition(activeGalaxy_) : UniversalPosition::origin();
}

UniversalPosition UniverseView::offsetPosition(const UniversalPosition& origin, const Vec3d& offsetMeters) const {
  return coordinates_.translated(origin, offsetMeters);
}

UniversalPosition UniverseView::selectedStarPosition() const {
  const StarSystem* system = selectedSystem();
  return system ? positionFromGalaxyMeters(system->primary.positionInGalaxyMeters) : UniversalPosition::origin();
}

UniversalPosition UniverseView::selectedPlanetPosition() const {
  const StarSystem* system = selectedSystem();
  const PlanetDescription* planet = selectedPlanet();
  if (!system || !planet) {
    return selectedStarPosition();
  }

  const Vec3d orbitPosition = positionFromOrbitalElements(planet->orbit, simulationTimeSeconds_);
  return offsetPosition(selectedStarPosition(), orbitPosition);
}

Vec3d UniverseView::selectedPlanetUp() const {
  const PlanetDescription* planet = selectedPlanet();
  if (!planet) {
    return {0.0, 1.0, 0.0};
  }

  const Vec3d fromPlanet = coordinates_.cameraRelativeMeters(cameraPosition_, selectedPlanetPosition());
  return safeNormalized(fromPlanet, {0.0, 1.0, 0.0});
}

double UniverseView::selectedPlanetAltitudeMeters() const {
  const PlanetDescription* planet = selectedPlanet();
  if (!planet) {
    return std::numeric_limits<double>::infinity();
  }

  const Vec3d fromPlanet = coordinates_.cameraRelativeMeters(cameraPosition_, selectedPlanetPosition());
  const double distanceFromCenter = lengthOrZero(fromPlanet);
  if (distanceFromCenter <= 0.0) {
    return std::numeric_limits<double>::infinity();
  }

  const Vec3d unitPosition = fromPlanet / distanceFromCenter;
  const double terrainHeight = selectedPlanetTerrainHeightMeters(unitPosition);
  return distanceFromCenter - planet->radiusMeters - terrainHeight;
}

double UniverseView::selectedPlanetAtmosphereHeightMeters() const {
  const PlanetDescription* planet = selectedPlanet();
  if (!planet) {
    return 0.0;
  }

  const double density = std::max(0.0, planet->atmosphereSurfaceDensity);
  const double densityScale = std::sqrt(std::max(0.05, density));
  const double nominalHeight = planet->radiusMeters * (0.006 + densityScale * 0.008);
  const double minimumHeight = density > 0.08 ? 28'000.0 : 12'000.0;
  return std::clamp(nominalHeight, minimumHeight, planet->radiusMeters * 0.12);
}

double UniverseView::selectedPlanetTerrainHeightMeters(const Vec3d& unitPosition) const {
  const PlanetDescription* planet = selectedPlanet();
  if (!planet) {
    return 0.0;
  }

  if (planet->type == PlanetType::GasGiant || planet->type == PlanetType::IceGiant) {
    return 0.0;
  }

  const u64 seed = planet->terrainSeed;
  const double continents = fbmNoise3D(unitPosition * 1.8, seed, 5, 2.03, 0.52);
  const double ridges = fbmNoise3D(unitPosition * 12.0, hashCombine(seed, 1), 6, 2.1, 0.48);
  const double detail = fbmNoise3D(unitPosition * 90.0, hashCombine(seed, 2), 4, 2.0, 0.45);
  const double landMask = std::clamp((continents + 0.18) / 0.4, 0.0, 1.0);
  const double mountainMask = std::clamp((ridges - 0.28) / 0.44, 0.0, 1.0);
  const double oceanFloor = -3200.0 * (1.0 - landMask);
  const double plains = landMask * continents * 2400.0;
  const double mountains = mountainMask * 7200.0;
  return oceanFloor + plains + mountains + detail * 90.0;
}

Vec3d UniverseView::cameraRelativeMeters(const UniversalPosition& position) const {
  return coordinates_.cameraRelativeMeters(position, cameraPosition_);
}

UniverseView::BodyRenderPoint UniverseView::projectBody(const UniversalPosition& position, double radiusMeters, double minimumPixels, double maximumPixels) const {
  const ProjectedPoint3D projected = projectCameraRelative(cameraRelativeMeters(position), makeCameraBasis(yawRadians_, pitchRadians_), projection_);
  if (!projected.visible) {
    return {};
  }

  const double radiusPixels = std::clamp(radiusMeters * projected.pixelsPerMeter, minimumPixels, maximumPixels);
  return {true, projected.x, projected.y, projected.depthMeters, radiusPixels};
}

UniverseView::BodyRenderPoint UniverseView::projectGalaxyProxy(const GeneratedGalaxy& galaxy) const {
  const ProjectedPoint3D projected = projectCameraRelative(
    cameraRelativeMeters(galaxyPosition(galaxy)),
    makeCameraBasis(yawRadians_, pitchRadians_),
    projection_);
  if (!projected.visible) {
    return {};
  }

  const double radiusPixels = std::clamp(galaxy.radiusMeters * projected.pixelsPerMeter, 2.0, 18.0);
  return {true, projected.x, projected.y, projected.depthMeters, radiusPixels};
}

UniverseView::BodyRenderPoint UniverseView::projectGalaxyPoint(const GeneratedStar& star) const {
  const ProjectedPoint3D projected = projectCameraRelative(
    cameraRelativeMeters(positionFromGalaxyMeters(star.positionInGalaxyMeters)),
    makeCameraBasis(yawRadians_, pitchRadians_),
    projection_);
  if (!projected.visible) {
    return {};
  }

  const double luminosity = std::max(star.luminositySolar, 0.00001);
  const double radiusPixels = std::clamp(0.85 + std::log10(1.0 + luminosity) * 1.8, 1.0, 5.5);
  return {true, projected.x, projected.y, projected.depthMeters, radiusPixels};
}

void UniverseView::clearBackground() {
  for (u32 y = 0; y < frame_.height; ++y) {
    const double t = static_cast<double>(y) / static_cast<double>(std::max<u32>(1, frame_.height - 1u));
    const u8 r = static_cast<u8>(4.0 + 3.0 * (1.0 - t));
    const u8 g = static_cast<u8>(7.0 + 7.0 * (1.0 - t));
    const u8 b = static_cast<u8>(15.0 + 20.0 * (1.0 - t));
    const u32 color = rgb(r, g, b);
    for (u32 x = 0; x < frame_.width; ++x) {
      frame_.pixelsRgb[static_cast<std::size_t>(y) * frame_.width + x] = color;
    }
  }
}

void UniverseView::drawAtmosphereAndSurfaceView() {
  const PlanetDescription* planet = selectedPlanet();
  const StarSystem* system = selectedSystem();
  if (!planet || !system) {
    return;
  }

  const double atmosphereHeight = std::max(1.0, selectedPlanetAtmosphereHeightMeters());
  const double altitude = std::max(0.0, selectedPlanetAltitudeMeters_);
  const double atmosphereAmount = std::clamp(1.0 - altitude / atmosphereHeight, 0.0, 1.0);
  const bool nearSurface = scaleBand_ == ExplorerScaleBand::Surface;
  const int width = static_cast<int>(frame_.width);
  const int height = static_cast<int>(frame_.height);
  if (width <= 0 || height <= 0) {
    return;
  }

  auto writeSolidRect = [this, width, height](int x0, int y0, int x1, int y1, u32 color) {
    x0 = std::clamp(x0, 0, width);
    x1 = std::clamp(x1, 0, width);
    y0 = std::clamp(y0, 0, height);
    y1 = std::clamp(y1, 0, height);
    for (int y = y0; y < y1; ++y) {
      const std::size_t row = static_cast<std::size_t>(y) * frame_.width;
      for (int x = x0; x < x1; ++x) {
        frame_.pixelsRgb[row + static_cast<std::size_t>(x)] = color;
      }
    }
  };

  const int horizonY = std::clamp(
    static_cast<int>(std::lround(static_cast<double>(height) * (nearSurface ? 0.55 : 0.50) + pitchRadians_ * height * 0.55)),
    height / 5,
    (height * 9) / 10);

  const u32 zenith = planet->atmosphereSurfaceDensity > 0.08
    ? scaleColor(0x2f7ec4u, 0.35 + atmosphereAmount * 0.85)
    : 0x07111du;
  const u32 horizon = planet->atmosphereSurfaceDensity > 0.08
    ? scaleColor(0xb9d9f2u, 0.45 + atmosphereAmount * 0.55)
    : 0x1a2230u;
  const u32 groundBase = terrainBaseColor(planet->type);

  for (int y = 0; y < height; ++y) {
    const double t = y < horizonY
      ? static_cast<double>(y) / static_cast<double>(std::max(1, horizonY))
      : 1.0 + static_cast<double>(y - horizonY) / static_cast<double>(std::max(1, height - horizonY)) * 0.18;
    const double clamped = std::clamp(t, 0.0, 1.0);
    const u8 r = static_cast<u8>(std::lerp(red(zenith), red(horizon), clamped));
    const u8 g = static_cast<u8>(std::lerp(green(zenith), green(horizon), clamped));
    const u8 b = static_cast<u8>(std::lerp(blue(zenith), blue(horizon), clamped));
    const u32 color = y < horizonY ? rgb(r, g, b) : scaleColor(horizon, 0.86);
    const std::size_t row = static_cast<std::size_t>(y) * frame_.width;
    for (int x = 0; x < width; ++x) {
      frame_.pixelsRgb[row + static_cast<std::size_t>(x)] = color;
    }
  }

  const CameraBasis basis = makeCameraBasis(yawRadians_, pitchRadians_);
  const Vec3d up = selectedPlanetUp();
  const Vec3d tangentForward = safeNormalized(basis.forward - up * dot(basis.forward, up), {0.0, 0.0, 1.0});
  const Vec3d tangentRight = safeNormalized(cross(tangentForward, up), {1.0, 0.0, 0.0});
  const double altitudeScale = std::clamp(altitude / std::max(1.0, atmosphereHeight), 0.0, 1.0);

  const int blockSize = nearSurface
    ? std::max(5, std::max(width / 180, height / 110))
    : std::max(6, std::max(width / 170, height / 100));
  const int columns = std::max(1, (width + blockSize - 1) / blockSize);
  const int rows = std::max(1, (height + blockSize - 1) / blockSize);

  std::vector<int> ridge(static_cast<std::size_t>(columns), horizonY);
  for (int col = 0; col < columns; ++col) {
    const int x = std::min(width - 1, col * blockSize + blockSize / 2);
    const double sx = (static_cast<double>(x) / static_cast<double>(std::max(1, width - 1)) - 0.5) * 2.0;
    const Vec3d sampleUnit = safeNormalized(up + tangentRight * (sx * 0.055) + tangentForward * 0.035, up);
    const double mountain = fbmNoise3D(sampleUnit * 36.0, hashCombine(planet->terrainSeed, 91), 5, 2.0, 0.52);
    const double ridgePixels = (nearSurface ? 42.0 : 22.0) * (0.45 + atmosphereAmount) * std::max(0.0, mountain);
    ridge[static_cast<std::size_t>(col)] = std::clamp(static_cast<int>(std::lround(horizonY - ridgePixels)), 0, height - 1);
  }

  for (int rowBlock = 0; rowBlock < rows; ++rowBlock) {
    const int y0 = rowBlock * blockSize;
    const int y1 = std::min(height, y0 + blockSize);
    const int sampleY = std::min(height - 1, y0 + blockSize / 2);

    for (int col = 0; col < columns; ++col) {
      const int x0 = col * blockSize;
      const int x1 = std::min(width, x0 + blockSize);
      const int sampleX = std::min(width - 1, x0 + blockSize / 2);
      const int ridgeY = ridge[static_cast<std::size_t>(col)];
      if (y1 <= ridgeY) {
        continue;
      }

      const int fillY0 = std::max(y0, ridgeY);
      const double depth = static_cast<double>(sampleY - ridgeY) / static_cast<double>(std::max(1, height - ridgeY));
      const double sx = (static_cast<double>(sampleX) / static_cast<double>(std::max(1, width - 1)) - 0.5) * 2.0;
      const Vec3d sampleUnit = safeNormalized(
        up +
          tangentRight * (sx * (0.018 + depth * 0.075)) +
          tangentForward * (0.02 + depth * (nearSurface ? 0.16 : 0.08)),
        up);
      const double roughness = fbmNoise3D(sampleUnit * (nearSurface ? 420.0 : 160.0), hashCombine(planet->terrainSeed, 73), 4, 2.1, 0.5);
      const double shade = std::clamp(0.42 + std::max(0.0, depth) * 0.5 + roughness * 0.18 - altitudeScale * 0.16, 0.18, 1.12);
      writeSolidRect(x0, fillY0, x1, y1, scaleColor(groundBase, shade));
    }
  }

  if (planet->atmosphereSurfaceDensity > 0.08) {
    drawRect(0, horizonY - 14, width, 28, 0xd6ecffu, static_cast<u8>(std::clamp(atmosphereAmount * 60.0, 8.0, 60.0)));
  }

  const ProjectedPoint3D starPoint = projectCameraRelative(
    cameraRelativeMeters(selectedStarPosition()),
    basis,
    projection_);
  if (starPoint.visible) {
    const int sunRadius = static_cast<int>(std::clamp(10.0 + system->primary.luminositySolar * 2.0, 8.0, 24.0));
    const u32 color = starColor(system->primary.spectralClass);
    drawAtmosphereGlow(starPoint.x, starPoint.y, sunRadius * 3, color, 48);
    drawFilledCircle(starPoint.x, starPoint.y, sunRadius, color, 245);
  }

  if (nearSurface) {
    const int crossX = width / 2;
    const int crossY = height / 2;
    drawLine(crossX - 10, crossY, crossX - 3, crossY, 0xd7edfcu, 120);
    drawLine(crossX + 3, crossY, crossX + 10, crossY, 0xd7edfcu, 120);
    drawLine(crossX, crossY - 10, crossX, crossY - 3, 0xd7edfcu, 120);
    drawLine(crossX, crossY + 3, crossX, crossY + 10, 0xd7edfcu, 120);
  }
}

void UniverseView::drawUniverseGrid() {
  const double radiiLy[] = {10'000'000.0, 30'000'000.0, 60'000'000.0};
  for (double radiusLy : radiiLy) {
    bool hasPrevious = false;
    ProjectedPoint3D previous;
    for (int i = 0; i <= 192; ++i) {
      const double t = (static_cast<double>(i) / 192.0) * 2.0 * std::numbers::pi;
      UniversalPosition position;
      position.localMeters = {std::cos(t) * radiusLy * units::lightYear, 0.0, std::sin(t) * radiusLy * units::lightYear};
      position = coordinates_.normalize(position);

      const ProjectedPoint3D projected = projectCameraRelative(
        cameraRelativeMeters(position),
        makeCameraBasis(yawRadians_, pitchRadians_),
        projection_);
      if (hasPrevious && projected.visible && previous.visible) {
        drawLine(previous.x, previous.y, projected.x, projected.y, 0x223246u, 68);
      }
      previous = projected;
      hasPrevious = true;
    }
  }
}

void UniverseView::drawUniverseGalaxies() {
  for (const GeneratedGalaxy& galaxy : snapshot_.galaxyCatalog) {
    const BodyRenderPoint point = projectGalaxyProxy(galaxy);
    if (!point.visible) {
      continue;
    }

    const double fade = std::clamp(1.0 - point.depthMeters / (180'000'000.0 * units::lightYear), 0.20, 1.0);
    const int radius = static_cast<int>(std::lround(point.radiusPixels));
    const u32 color = galaxyColor(galaxy.type);
    drawFilledCircle(point.x, point.y, std::max(1, radius), color, static_cast<u8>(72.0 + fade * 128.0));

    if (galaxy.type == GalaxyType::Spiral && radius >= 4) {
      drawLine(point.x - radius, point.y, point.x + radius, point.y, scaleColor(color, 1.15), 90);
      drawLine(point.x, point.y - radius / 2, point.x, point.y + radius / 2, scaleColor(color, 0.85), 60);
    } else if (galaxy.type == GalaxyType::Irregular && radius >= 3) {
      drawFilledCircle(point.x + radius / 2, point.y - radius / 3, std::max(1, radius / 2), 0x7fbfffu, 80);
    }
  }

  if (activeGalaxyValid_) {
    const BodyRenderPoint active = projectGalaxyProxy(activeGalaxy_);
    if (active.visible) {
      const int radius = static_cast<int>(std::lround(active.radiusPixels));
      drawCircleOutline(active.x, active.y, radius + 9, 0xf6fbffu, 220);
      drawCircleOutline(active.x, active.y, radius + 16, 0x8ed8ffu, 120);
      drawLine(active.x - radius - 22, active.y, active.x - radius - 9, active.y, 0x8ed8ffu, 170);
      drawLine(active.x + radius + 9, active.y, active.x + radius + 22, active.y, 0x8ed8ffu, 170);
    }
  }
}

void UniverseView::drawGalaxyPointCloud() {
  for (const GeneratedStar& star : snapshot_.starCatalog) {
    const BodyRenderPoint point = projectGalaxyPoint(star);
    if (!point.visible) {
      continue;
    }

    const double distanceFade = std::clamp(1.0 - point.depthMeters / (180'000.0 * units::lightYear), 0.18, 1.0);
    const u8 alpha = static_cast<u8>(std::clamp(55.0 + distanceFade * 155.0, 20.0, 210.0));
    drawFilledCircle(point.x, point.y, static_cast<int>(std::lround(point.radiusPixels)), starColor(star.spectralClass), alpha);
  }

  if (const StarSystem* system = selectedSystem()) {
    const BodyRenderPoint point = projectGalaxyPoint(system->primary);
    if (point.visible) {
      drawCircleOutline(point.x, point.y, 12, 0xf6fbffu, 230);
      drawCircleOutline(point.x, point.y, 20, 0x51d7ffu, 130);
      drawLine(point.x - 28, point.y, point.x - 15, point.y, 0x51d7ffu, 190);
      drawLine(point.x + 15, point.y, point.x + 28, point.y, 0x51d7ffu, 190);
      drawLine(point.x, point.y - 28, point.x, point.y - 15, 0x51d7ffu, 190);
      drawLine(point.x, point.y + 15, point.x, point.y + 28, 0x51d7ffu, 190);
    }
  }
}

void UniverseView::drawScaleGrid() {
  if (scaleBand_ != ExplorerScaleBand::Galaxy) {
    return;
  }

  const double radiiLy[] = {10'000.0, 30'000.0, 60'000.0};
  for (double radiusLy : radiiLy) {
    bool hasPrevious = false;
    ProjectedPoint3D previous;
    for (int i = 0; i <= 160; ++i) {
      const double t = (static_cast<double>(i) / 160.0) * 2.0 * std::numbers::pi;
      const Vec3d position{std::cos(t) * radiusLy * units::lightYear, 0.0, std::sin(t) * radiusLy * units::lightYear};
      const ProjectedPoint3D projected = projectCameraRelative(
        cameraRelativeMeters(positionFromGalaxyMeters(position)),
        makeCameraBasis(yawRadians_, pitchRadians_),
        projection_);
      if (hasPrevious && projected.visible && previous.visible) {
        drawLine(previous.x, previous.y, projected.x, projected.y, 0x26394du, 80);
      }
      previous = projected;
      hasPrevious = true;
    }
  }
}

void UniverseView::drawSelectedSystem3D() {
  const StarSystem* system = selectedSystem();
  if (!system) {
    return;
  }

  const UniversalPosition starPosition = selectedStarPosition();
  const BodyRenderPoint starPoint = projectBody(
    starPosition,
    system->primary.radiusSolar * units::solarRadiusMeters,
    scaleBand_ == ExplorerScaleBand::Galaxy ? 4.0 : 9.0,
    scaleBand_ == ExplorerScaleBand::Galaxy ? 13.0 : 44.0);

  if (starPoint.visible) {
    const u32 color = starColor(system->primary.spectralClass);
    drawAtmosphereGlow(starPoint.x, starPoint.y, static_cast<int>(std::lround(starPoint.radiusPixels * 2.2)), color, 42);
    drawShadedSphere(starPoint.x, starPoint.y, static_cast<int>(std::lround(starPoint.radiusPixels)), color, 255, -0.35, -0.45);
  }

  if (scaleBand_ == ExplorerScaleBand::Galaxy) {
    return;
  }

  for (const PlanetDescription& planet : system->planets) {
    drawOrbitPath(*system, planet, 0x4d637du, 95);
  }

  for (std::size_t i = 0; i < system->planets.size(); ++i) {
    const PlanetDescription& planet = system->planets[i];
    const UniversalPosition planetPosition = offsetPosition(starPosition, positionFromOrbitalElements(planet.orbit, simulationTimeSeconds_));
    const double minPixels =
      i == selectedPlanetIndex_ ? 7.0 :
      planet.type == PlanetType::GasGiant || planet.type == PlanetType::IceGiant ? 5.0 : 3.0;
    const BodyRenderPoint point = projectBody(planetPosition, planet.radiusMeters, minPixels, scaleBand_ == ExplorerScaleBand::PlanetaryOrbit ? 420.0 : 28.0);
    if (!point.visible) {
      continue;
    }

    const int radius = static_cast<int>(std::lround(point.radiusPixels));
    const u32 color = planetColor(planet.type);
    if (planet.atmosphereSurfaceDensity > 0.08) {
      drawAtmosphereGlow(point.x, point.y, radius + 5, 0x72bdfdu, static_cast<u8>(std::clamp(planet.atmosphereSurfaceDensity * 18.0, 28.0, 90.0)));
    }

    const BodyRenderPoint starScreen = projectBody(starPosition, system->primary.radiusSolar * units::solarRadiusMeters, 1.0, 2.0);
    const double lightX = starScreen.visible ? static_cast<double>(starScreen.x - point.x) / std::max(1, radius) : -0.55;
    const double lightY = starScreen.visible ? static_cast<double>(starScreen.y - point.y) / std::max(1, radius) : -0.35;
    drawShadedSphere(point.x, point.y, radius, color, 245, lightX, lightY);

    if (i == selectedPlanetIndex_) {
      drawCircleOutline(point.x, point.y, radius + 8, 0x8ee8ffu, 180);
      drawLine(point.x - radius - 16, point.y, point.x - radius - 7, point.y, 0x8ee8ffu, 170);
      drawLine(point.x + radius + 7, point.y, point.x + radius + 16, point.y, 0x8ee8ffu, 170);
    }
  }

  if (scaleBand_ == ExplorerScaleBand::PlanetaryOrbit) {
    if (const PlanetDescription* planet = selectedPlanet()) {
      drawPlanetaryFocus(*system, *planet);
    }
  }
}

void UniverseView::drawOrbitPath(const StarSystem& system, const PlanetDescription& planet, u32 colorRgb, u8 alpha) {
  (void)system;
  const UniversalPosition star = selectedStarPosition();
  bool hasPrevious = false;
  ProjectedPoint3D previous;
  for (int i = 0; i <= 192; ++i) {
    OrbitalElements sample = planet.orbit;
    sample.meanAnomalyAtEpochRadians = (static_cast<double>(i) / 192.0) * 2.0 * std::numbers::pi;
    sample.epochSeconds = 0.0;
    const UniversalPosition position = offsetPosition(star, positionFromOrbitalElements(sample, 0.0));
    const ProjectedPoint3D projected = projectCameraRelative(cameraRelativeMeters(position), makeCameraBasis(yawRadians_, pitchRadians_), projection_);
    if (hasPrevious && projected.visible && previous.visible) {
      drawLine(previous.x, previous.y, projected.x, projected.y, colorRgb, alpha);
    }
    previous = projected;
    hasPrevious = true;
  }
}

void UniverseView::drawPlanetaryFocus(const StarSystem& system, const PlanetDescription& planet) {
  (void)system;
  const BodyRenderPoint planetPoint = projectBody(selectedPlanetPosition(), planet.radiusMeters, 18.0, 520.0);
  if (!planetPoint.visible) {
    return;
  }

  const int radius = static_cast<int>(std::lround(planetPoint.radiusPixels));
  if (radius > 28) {
    drawCircleOutline(planetPoint.x, planetPoint.y, radius + 18, 0x4fa6ffu, 58);
    drawCircleOutline(planetPoint.x, planetPoint.y, radius + 32, 0x4fa6ffu, 32);
  }
}

void UniverseView::drawHud() {
  const int panelWidth = std::min<int>(470, static_cast<int>(frame_.width) - 36);
  drawRect(18, 18, panelWidth, 158, 0x07111du, 214);
  drawRect(18, 18, panelWidth, 1, 0x335477u, 200);
  drawRect(352, 26, 118, 30, timePaused_ ? 0x275a40u : 0x263a56u, 232);
  drawRect(352, 26, 118, 1, 0x79b8ffu, 170);

  addText(34, 30, 0xf3f7ffu, "Observable Cosmos 3D Explorer");
  addText(367, 33, 0xf3f7ffu, timePaused_ ? "Resume Time" : "Pause Time");
  addText(34, 52, 0x9fb6ccu, std::string("Scale band: ") + explorerScaleBandName(scaleBand_) + (traveling_ ? "  traveling" : ""));
  addText(34, 72, 0x9fb6ccu, "Galaxies: " + std::to_string(snapshot_.galaxyCatalog.size()) +
    "  active galaxy stars: " + std::to_string(snapshot_.starCatalog.size()));
  addText(34, 92, 0x9fb6ccu, "Camera speed: " + formatSpeed(movementSpeedMetersPerSecond_) +
    "  time " + (timePaused_ ? std::string("paused") : std::string("running")));

  if (activeGalaxyValid_ && scaleBand_ == ExplorerScaleBand::Universe) {
    const double distanceToGalaxy = lengthOrZero(cameraRelativeMeters(activeGalaxyPosition()));
    addText(34, 112, 0xbdd4e9u, activeGalaxy_.name + "  " + galaxyTypeName(activeGalaxy_.type) +
      "  est stars " + formatFixed(static_cast<double>(activeGalaxy_.estimatedStarCount) / 1.0e9, 0) + "B");
    addText(34, 132, 0xbdd4e9u, "Distance to active galaxy: " + formatDistanceMeters(distanceToGalaxy) +
      "  nearest galaxy: " + formatDistanceMeters(nearestGalaxyDistanceMeters_));
  } else if (const StarSystem* system = selectedSystem()) {
    const double distanceToStar = lengthOrZero(cameraRelativeMeters(selectedStarPosition()));
    addText(34, 112, 0xbdd4e9u, system->name + "  class " + starClassName(system->primary.spectralClass) +
      "  planets " + std::to_string(system->planets.size()));
    std::string distanceLine = "Distance to active star: " + formatDistanceMeters(distanceToStar);
    if (const PlanetDescription* planet = selectedPlanet()) {
      (void)planet;
      distanceLine += "  altitude: " + formatDistanceMeters(selectedPlanetAltitudeMeters_);
    }
    addText(34, 132, 0xbdd4e9u, distanceLine);
  }

  const int controlsWidth = std::min<int>(720, static_cast<int>(frame_.width) - 36);
  const int controlsY = std::max<int>(192, static_cast<int>(frame_.height) - 96);
  drawRect(18, controlsY, controlsWidth, 74, 0x07111du, 190);
  addText(34, controlsY + 12, 0xb9d0e6u, "W/S move forward  A/D strafe  Space/Ctrl vertical  Right mouse or arrows look");
  addText(34, controlsY + 34, 0xb9d0e6u, "T zooms inward  1 universe  2 galaxy  3 system  4 orbit  5 atmosphere  6 surface");

  if (const PlanetDescription* planet = selectedPlanet()) {
    const int infoWidth = std::min<int>(430, static_cast<int>(frame_.width) - 36);
    const int infoX = std::max<int>(18, static_cast<int>(frame_.width) - infoWidth - 22);
    const int infoY = 18;
    drawRect(infoX, infoY, infoWidth, 134, 0x07111du, 204);
    drawRect(infoX, infoY, infoWidth, 1, 0x335477u, 190);
    addText(infoX + 16, infoY + 14, 0xf3f7ffu, planet->name + "  " + planetTypeName(planet->type));
    addText(infoX + 16, infoY + 38, 0xb9d0e6u, "Radius " + formatDistanceMeters(planet->radiusMeters) +
      "  orbit " + formatDistanceMeters(planet->orbit.semiMajorAxisMeters));
    addText(infoX + 16, infoY + 60, 0xb9d0e6u, "Temperature " + formatFixed(planet->meanSurfaceTemperatureKelvin, 0) +
      " K  atmosphere " + formatFixed(planet->atmosphereSurfaceDensity, 2));
    addText(infoX + 16, infoY + 82, 0xb9d0e6u, "Hydrosphere " + formatFixed(planet->hydrosphereFraction * 100.0, 0) +
      "%  terrain seed " + std::to_string(planet->terrainSeed));
  }
}

void UniverseView::blendPixel(int x, int y, u32 color, u8 alpha) {
  if (x < 0 || y < 0 || x >= static_cast<int>(frame_.width) || y >= static_cast<int>(frame_.height)) {
    return;
  }

  u32& target = frame_.pixelsRgb[static_cast<std::size_t>(y) * frame_.width + static_cast<std::size_t>(x)];
  const u32 invAlpha = 255u - alpha;
  const u8 r = static_cast<u8>((static_cast<u32>(red(target)) * invAlpha + static_cast<u32>(red(color)) * alpha) / 255u);
  const u8 g = static_cast<u8>((static_cast<u32>(green(target)) * invAlpha + static_cast<u32>(green(color)) * alpha) / 255u);
  const u8 b = static_cast<u8>((static_cast<u32>(blue(target)) * invAlpha + static_cast<u32>(blue(color)) * alpha) / 255u);
  target = rgb(r, g, b);
}

void UniverseView::drawFilledCircle(int cx, int cy, int radius, u32 color, u8 alpha) {
  radius = std::max(1, radius);
  const int radiusSquared = radius * radius;
  for (int y = -radius; y <= radius; ++y) {
    for (int x = -radius; x <= radius; ++x) {
      const int d = x * x + y * y;
      if (d <= radiusSquared) {
        const double edge = 1.0 - static_cast<double>(d) / static_cast<double>(radiusSquared);
        const auto localAlpha = static_cast<u8>(std::clamp(static_cast<int>(std::lround(alpha * std::clamp(edge * 1.7, 0.25, 1.0))), 0, 255));
        blendPixel(cx + x, cy + y, color, localAlpha);
      }
    }
  }
}

void UniverseView::drawShadedSphere(int cx, int cy, int radius, u32 color, u8 alpha, double lightX, double lightY) {
  radius = std::max(1, radius);
  const Vec3d light = safeNormalized({lightX, -lightY, 0.85}, {-0.45, 0.35, 0.85});
  const int radiusSquared = radius * radius;

  for (int y = -radius; y <= radius; ++y) {
    for (int x = -radius; x <= radius; ++x) {
      const int d = x * x + y * y;
      if (d > radiusSquared) {
        continue;
      }

      const double nx = static_cast<double>(x) / static_cast<double>(radius);
      const double ny = -static_cast<double>(y) / static_cast<double>(radius);
      const double nz = std::sqrt(std::max(0.0, 1.0 - nx * nx - ny * ny));
      const double lambert = std::max(0.0, dot(Vec3d{nx, ny, nz}, light));
      const double rim = std::pow(std::max(0.0, 1.0 - nz), 2.0);
      const double shade = std::clamp(0.20 + lambert * 0.86 + rim * 0.08, 0.0, 1.25);
      blendPixel(cx + x, cy + y, scaleColor(color, shade), alpha);
    }
  }
}

void UniverseView::drawAtmosphereGlow(int cx, int cy, int radius, u32 color, u8 alpha) {
  radius = std::max(2, radius);
  for (int ring = radius; ring >= std::max(1, radius - 10); --ring) {
    const double t = static_cast<double>(radius - ring) / 10.0;
    const u8 ringAlpha = static_cast<u8>(std::clamp(alpha * (1.0 - t), 0.0, 255.0));
    drawCircleOutline(cx, cy, ring, color, ringAlpha);
  }
  drawFilledCircle(cx, cy, radius, color, static_cast<u8>(std::min<int>(alpha / 4, 36)));
}

void UniverseView::drawCircleOutline(int cx, int cy, int radius, u32 color, u8 alpha) {
  radius = std::max(1, radius);
  int x = radius;
  int y = 0;
  int decision = 1 - x;
  while (y <= x) {
    blendPixel(cx + x, cy + y, color, alpha);
    blendPixel(cx + y, cy + x, color, alpha);
    blendPixel(cx - y, cy + x, color, alpha);
    blendPixel(cx - x, cy + y, color, alpha);
    blendPixel(cx - x, cy - y, color, alpha);
    blendPixel(cx - y, cy - x, color, alpha);
    blendPixel(cx + y, cy - x, color, alpha);
    blendPixel(cx + x, cy - y, color, alpha);
    ++y;
    if (decision <= 0) {
      decision += 2 * y + 1;
    } else {
      --x;
      decision += 2 * (y - x) + 1;
    }
  }
}

void UniverseView::drawLine(int x0, int y0, int x1, int y1, u32 color, u8 alpha) {
  const int dx = std::abs(x1 - x0);
  const int sx = x0 < x1 ? 1 : -1;
  const int dy = -std::abs(y1 - y0);
  const int sy = y0 < y1 ? 1 : -1;
  int error = dx + dy;

  while (true) {
    blendPixel(x0, y0, color, alpha);
    if (x0 == x1 && y0 == y1) {
      break;
    }
    const int e2 = 2 * error;
    if (e2 >= dy) {
      error += dy;
      x0 += sx;
    }
    if (e2 <= dx) {
      error += dx;
      y0 += sy;
    }
  }
}

void UniverseView::drawRect(int x, int y, int width, int height, u32 color, u8 alpha) {
  const int x0 = std::max(0, x);
  const int y0 = std::max(0, y);
  const int x1 = std::min(static_cast<int>(frame_.width), x + width);
  const int y1 = std::min(static_cast<int>(frame_.height), y + height);
  for (int yy = y0; yy < y1; ++yy) {
    for (int xx = x0; xx < x1; ++xx) {
      blendPixel(xx, yy, color, alpha);
    }
  }
}

void UniverseView::addText(int x, int y, u32 color, const std::string& text) {
  frame_.text.push_back({x, y, color, text});
}

const StarSystem* UniverseView::selectedSystem() const {
  if (!activeSystemValid_) {
    return nullptr;
  }
  return &activeSystem_;
}

const PlanetDescription* UniverseView::selectedPlanet() const {
  const StarSystem* system = selectedSystem();
  if (!system || system->planets.empty()) {
    return nullptr;
  }
  return &system->planets[selectedPlanetIndex_ % system->planets.size()];
}

} // namespace oc

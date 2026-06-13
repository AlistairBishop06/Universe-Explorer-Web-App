#pragma once

#include "engine/universe/CelestialTypes.hpp"
#include "engine/visual/CameraMath.hpp"
#include "engine/visual/SoftwareFrame.hpp"

namespace oc {

struct SurfaceExplorerScene {
  const PlanetDescription* planet{};
  StarClass starClass{StarClass::G};
  double starLuminositySolar{1.0};
  Vec3d planetCenterMeters{};
  Vec3d sunDirection{};
  CameraBasis cameraBasis{};
  PerspectiveProjection projection{};
  double atmosphereHeightMeters{};
  double altitudeMeters{};
  double simulationTimeSeconds{};
  bool surfaceBand{};
};

void renderSurfaceExplorerView(SoftwareFrame& frame, const SurfaceExplorerScene& scene);

} // namespace oc

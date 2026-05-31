#pragma once

#include "engine/math/Vec3.hpp"

namespace oc {

struct OrbitalElements {
  double semiMajorAxisMeters{};
  double eccentricity{};
  double inclinationRadians{};
  double longitudeOfAscendingNodeRadians{};
  double argumentOfPeriapsisRadians{};
  double meanAnomalyAtEpochRadians{};
  double epochSeconds{};
  double centralMu{};
};

Vec3d positionFromOrbitalElements(const OrbitalElements& elements, double timeSeconds);
double orbitalPeriodSeconds(const OrbitalElements& elements);

} // namespace oc


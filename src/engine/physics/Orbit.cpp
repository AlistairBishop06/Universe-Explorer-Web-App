#include "engine/physics/Orbit.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace oc {
namespace {

double solveEccentricAnomaly(double meanAnomaly, double eccentricity) {
  double eccentricAnomaly = meanAnomaly;
  for (int i = 0; i < 8; ++i) {
    const double f = eccentricAnomaly - eccentricity * std::sin(eccentricAnomaly) - meanAnomaly;
    const double fp = 1.0 - eccentricity * std::cos(eccentricAnomaly);
    eccentricAnomaly -= f / std::max(fp, 1.0e-8);
  }
  return eccentricAnomaly;
}

Vec3d rotateFromOrbitalPlane(const Vec3d& position, const OrbitalElements& elements) {
  const double cosOmega = std::cos(elements.longitudeOfAscendingNodeRadians);
  const double sinOmega = std::sin(elements.longitudeOfAscendingNodeRadians);
  const double cosInclination = std::cos(elements.inclinationRadians);
  const double sinInclination = std::sin(elements.inclinationRadians);
  const double cosArgument = std::cos(elements.argumentOfPeriapsisRadians);
  const double sinArgument = std::sin(elements.argumentOfPeriapsisRadians);

  const double x =
    position.x * (cosOmega * cosArgument - sinOmega * sinArgument * cosInclination) -
    position.y * (cosOmega * sinArgument + sinOmega * cosArgument * cosInclination);
  const double y =
    position.x * (sinOmega * cosArgument + cosOmega * sinArgument * cosInclination) +
    position.y * (cosOmega * cosArgument * cosInclination - sinOmega * sinArgument);
  const double z =
    position.x * (sinArgument * sinInclination) +
    position.y * (cosArgument * sinInclination);

  return {x, y, z};
}

} // namespace

double orbitalPeriodSeconds(const OrbitalElements& elements) {
  if (elements.centralMu <= 0.0 || elements.semiMajorAxisMeters <= 0.0) {
    return 0.0;
  }

  return 2.0 * std::numbers::pi *
    std::sqrt((elements.semiMajorAxisMeters * elements.semiMajorAxisMeters * elements.semiMajorAxisMeters) / elements.centralMu);
}

Vec3d positionFromOrbitalElements(const OrbitalElements& elements, double timeSeconds) {
  if (elements.semiMajorAxisMeters <= 0.0 || elements.centralMu <= 0.0) {
    return {};
  }

  const double meanMotion = std::sqrt(elements.centralMu /
    (elements.semiMajorAxisMeters * elements.semiMajorAxisMeters * elements.semiMajorAxisMeters));
  double meanAnomaly = elements.meanAnomalyAtEpochRadians + meanMotion * (timeSeconds - elements.epochSeconds);
  meanAnomaly = std::fmod(meanAnomaly, 2.0 * std::numbers::pi);
  if (meanAnomaly < 0.0) {
    meanAnomaly += 2.0 * std::numbers::pi;
  }

  const double eccentricity = std::clamp(elements.eccentricity, 0.0, 0.95);
  const double eccentricAnomaly = solveEccentricAnomaly(meanAnomaly, eccentricity);
  const double x = elements.semiMajorAxisMeters * (std::cos(eccentricAnomaly) - eccentricity);
  const double y = elements.semiMajorAxisMeters * std::sqrt(1.0 - eccentricity * eccentricity) * std::sin(eccentricAnomaly);

  return rotateFromOrbitalPlane({x, y, 0.0}, elements);
}

} // namespace oc


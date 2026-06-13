#pragma once

#include "engine/math/Vec3.hpp"
#include "engine/universe/CelestialTypes.hpp"

namespace oc {

struct PlanetHeightSample {
  double heightMeters{};
  double landMask{};
  double moisture{};
  double temperatureKelvin{};
};

struct PlanetTerrainProfile {
  double reliefScaleMeters{8'800.0};
  double oceanDepthMeters{4'200.0};
  double continentFrequency{1.8};
  double ridgeFrequency{12.0};
  double detailFrequency{90.0};
  double erosion{0.35};
  double roughness{0.5};
  double iceCover{};
  double volcanicActivity{};
};

bool planetHasSolidTerrain(PlanetType type);

PlanetTerrainProfile derivePlanetTerrainProfile(const PlanetDescription& planet);
PlanetHeightSample samplePlanetHeightfield(const Vec3d& unitPosition, const PlanetDescription& planet);
PlanetHeightSample samplePlanetHeightfield(const Vec3d& unitPosition, u64 terrainSeed, PlanetType type);

double planetHeightMeters(const Vec3d& unitPosition, const PlanetDescription& planet);
double planetHeightMeters(const Vec3d& unitPosition, u64 terrainSeed, PlanetType type);

Vec3d planetSurfaceNormal(const Vec3d& unitPosition, const PlanetDescription& planet);
Vec3d planetSurfaceNormal(const Vec3d& unitPosition, u64 terrainSeed, PlanetType type, double planetRadiusMeters);

} // namespace oc

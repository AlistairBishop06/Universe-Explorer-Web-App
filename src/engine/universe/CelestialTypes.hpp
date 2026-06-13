#pragma once

#include "engine/core/Types.hpp"
#include "engine/math/Coordinate.hpp"
#include "engine/math/Units.hpp"
#include "engine/math/Vec3.hpp"
#include "engine/physics/Orbit.hpp"

#include <string>
#include <vector>

namespace oc {

enum class GalaxyType {
  Spiral,
  Elliptical,
  Irregular
};

enum class StarClass {
  O,
  B,
  A,
  F,
  G,
  K,
  M,
  WhiteDwarf,
  NeutronStar,
  BlackHole
};

enum class PlanetType {
  BarrenRock,
  Terrestrial,
  Ocean,
  Desert,
  Ice,
  GasGiant,
  IceGiant,
  Lava,
  Dwarf,
  Artificial
};

struct GalaxyParams {
  u64 seed{0xC05A105ull};
  GalaxyType type{GalaxyType::Spiral};
  double radiusMeters{60'000.0 * units::lightYear};
  double diskScaleLengthMeters{14'000.0 * units::lightYear};
  double diskThicknessMeters{900.0 * units::lightYear};
  double bulgeRadiusMeters{6'000.0 * units::lightYear};
  double armTwistRadians{7.2};
  double armScatterRadians{0.22};
  u32 armCount{4};
  u64 estimatedStarCount{180'000'000'000ull};
  double centralBlackHoleMassSolar{4.1e6};
};

struct GeneratedGalaxy {
  u64 id{};
  u64 seed{};
  std::string name;
  GalaxyType type{GalaxyType::Spiral};
  Vec3d positionMeters{};
  double radiusMeters{60'000.0 * units::lightYear};
  double luminosity{};
  u32 armCount{4};
  u64 estimatedStarCount{180'000'000'000ull};
};

struct GeneratedStar {
  u64 id{};
  u64 systemSeed{};
  std::string name;
  StarClass spectralClass{StarClass::G};
  Vec3d positionInGalaxyMeters{};
  double massSolar{1.0};
  double radiusSolar{1.0};
  double luminositySolar{1.0};
  double temperatureKelvin{5772.0};
  double ageGyr{4.6};
  double metallicity{0.0};
};

struct PlanetDescription {
  u64 id{};
  std::string name;
  PlanetType type{PlanetType::BarrenRock};
  double radiusMeters{units::earthRadiusMeters};
  double massKg{units::earthMassKg};
  double meanSurfaceTemperatureKelvin{288.0};
  double atmosphereSurfaceDensity{1.0};
  double hydrosphereFraction{0.0};
  double precipitationMetersPerYear{0.0};
  double crustSilicateFraction{0.7};
  double surfaceIceFraction{0.0};
  u64 terrainSeed{};
  OrbitalElements orbit{};
};

struct StarSystem {
  u64 id{};
  u64 seed{};
  std::string name;
  UniversalPosition barycenter{};
  GeneratedStar primary;
  std::vector<PlanetDescription> planets;
};

const char* starClassName(StarClass value);
const char* planetTypeName(PlanetType value);
const char* galaxyTypeName(GalaxyType value);

} // namespace oc

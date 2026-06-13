#include "engine/terrain/PlanetHeightfield.hpp"

#include "engine/math/Units.hpp"

#include <algorithm>
#include <cstdint>
#include <cmath>

namespace oc {
namespace {

double clamp01(double value) {
  return std::clamp(value, 0.0, 1.0);
}

double smoothstep(double edge0, double edge1, double value) {
  const double t = clamp01((value - edge0) / (edge1 - edge0));
  return t * t * (3.0 - 2.0 * t);
}

u32 hash32(u32 value) {
  value ^= value >> 16u;
  value *= 0x7feb352du;
  value ^= value >> 15u;
  value *= 0x846ca68bu;
  value ^= value >> 16u;
  return value;
}

u32 terrainHashCombine(u32 seed, u32 value) {
  return hash32(seed ^ (value + 0x9e3779b9u + (seed << 6u) + (seed >> 2u)));
}

u32 terrainSeed32(u64 seed) {
  return terrainHashCombine(static_cast<u32>(seed), static_cast<u32>(seed >> 32u));
}

u32 hashCell(i32 x, i32 y, i32 z, u32 seed) {
  u32 value = seed;
  value = terrainHashCombine(value, static_cast<u32>(x) * 0x8da6b343u);
  value = terrainHashCombine(value, static_cast<u32>(y) * 0xd8163841u);
  value = terrainHashCombine(value, static_cast<u32>(z) * 0xcb1ab31fu);
  return value;
}

double terrainValueNoise(const Vec3d& position, u32 seed) {
  const i32 ix = static_cast<i32>(std::floor(position.x));
  const i32 iy = static_cast<i32>(std::floor(position.y));
  const i32 iz = static_cast<i32>(std::floor(position.z));
  const double fx = position.x - static_cast<double>(ix);
  const double fy = position.y - static_cast<double>(iy);
  const double fz = position.z - static_cast<double>(iz);
  const double sx = fx * fx * (3.0 - 2.0 * fx);
  const double sy = fy * fy * (3.0 - 2.0 * fy);
  const double sz = fz * fz * (3.0 - 2.0 * fz);

  auto lattice = [seed](i32 x, i32 y, i32 z) {
    return static_cast<double>(hash32(hashCell(x, y, z, seed)) & 0x00ffffffu) /
      static_cast<double>(0x01000000u) * 2.0 - 1.0;
  };
  const double n000 = lattice(ix, iy, iz);
  const double n100 = lattice(ix + 1, iy, iz);
  const double n010 = lattice(ix, iy + 1, iz);
  const double n110 = lattice(ix + 1, iy + 1, iz);
  const double n001 = lattice(ix, iy, iz + 1);
  const double n101 = lattice(ix + 1, iy, iz + 1);
  const double n011 = lattice(ix, iy + 1, iz + 1);
  const double n111 = lattice(ix + 1, iy + 1, iz + 1);

  const double nx00 = std::lerp(n000, n100, sx);
  const double nx10 = std::lerp(n010, n110, sx);
  const double nx01 = std::lerp(n001, n101, sx);
  const double nx11 = std::lerp(n011, n111, sx);
  return std::lerp(std::lerp(nx00, nx10, sy), std::lerp(nx01, nx11, sy), sz);
}

double terrainFbm(const Vec3d& position, u32 seed, int octaves) {
  double sum = 0.0;
  double amplitude = 0.5;
  double frequency = 1.0;
  for (int octave = 0; octave < octaves; ++octave) {
    sum += terrainValueNoise(position * frequency, terrainHashCombine(seed, static_cast<u32>(octave))) * amplitude;
    frequency *= 2.03;
    amplitude *= 0.5;
  }
  return sum;
}

} // namespace

bool planetHasSolidTerrain(PlanetType type) {
  return type != PlanetType::GasGiant && type != PlanetType::IceGiant;
}

PlanetTerrainProfile derivePlanetTerrainProfile(const PlanetDescription& planet) {
  PlanetTerrainProfile profile;
  const double gravity = units::gravitationalConstant * planet.massKg /
    std::max(1.0, planet.radiusMeters * planet.radiusMeters);
  const double earthGravity = units::gravitationalConstant * units::earthMassKg /
    (units::earthRadiusMeters * units::earthRadiusMeters);
  const double radiusScale = std::clamp(std::pow(planet.radiusMeters / units::earthRadiusMeters, 0.28), 0.48, 1.9);
  const double gravityRelief = std::clamp(std::sqrt(earthGravity / std::max(0.2, gravity)), 0.42, 2.2);
  const double climateErosion = std::clamp(
    planet.precipitationMetersPerYear * 0.22 +
      planet.hydrosphereFraction * 0.48 +
      std::min(planet.atmosphereSurfaceDensity, 4.0) * 0.055,
    0.0,
    0.92);

  double materialRelief = 1.0;
  switch (planet.type) {
  case PlanetType::Lava:
    materialRelief = 1.35;
    break;
  case PlanetType::Ice:
    materialRelief = 0.72;
    break;
  case PlanetType::Ocean:
    materialRelief = 0.78;
    break;
  case PlanetType::Dwarf:
    materialRelief = 1.4;
    break;
  case PlanetType::GasGiant:
  case PlanetType::IceGiant:
    materialRelief = 0.2;
    break;
  default:
    materialRelief = 0.82 + planet.crustSilicateFraction * 0.45;
    break;
  }

  profile.erosion = climateErosion;
  profile.roughness = std::clamp(
    0.28 + planet.crustSilicateFraction * 0.48 - climateErosion * 0.22 +
      (planet.type == PlanetType::Lava ? 0.22 : 0.0),
    0.12,
    0.95);
  profile.reliefScaleMeters = 8'800.0 * radiusScale * gravityRelief * materialRelief *
    std::lerp(1.12, 0.62, climateErosion);
  profile.oceanDepthMeters = std::clamp(
    1'200.0 + planet.hydrosphereFraction * 7'000.0 * gravityRelief,
    900.0,
    12'000.0);
  profile.continentFrequency = std::clamp(1.55 / radiusScale + planet.crustSilicateFraction * 0.65, 1.1, 3.2);
  profile.ridgeFrequency = std::clamp(8.0 + profile.roughness * 11.0, 8.0, 20.0);
  profile.detailFrequency = std::clamp(55.0 + profile.roughness * 95.0, 55.0, 150.0);
  profile.iceCover = std::clamp(
    std::max(planet.surfaceIceFraction, (258.0 - planet.meanSurfaceTemperatureKelvin) / 95.0),
    0.0,
    1.0);
  profile.volcanicActivity = std::clamp(
    (planet.type == PlanetType::Lava ? 0.82 : 0.0) +
      std::max(0.0, planet.meanSurfaceTemperatureKelvin - 420.0) / 850.0 +
      planet.crustSilicateFraction * 0.08,
    0.0,
    1.0);
  return profile;
}

PlanetHeightSample samplePlanetHeightfield(const Vec3d& unitPosition, const PlanetDescription& planet) {
  const Vec3d unit = normalized(unitPosition);
  PlanetHeightSample sample{};
  const PlanetTerrainProfile profile = derivePlanetTerrainProfile(planet);
  const u32 seed = terrainSeed32(planet.terrainSeed);

  if (!planetHasSolidTerrain(planet.type)) {
    const double bands = terrainFbm(unit * 6.0, seed, 4);
    sample.heightMeters = bands * 500.0;
    sample.landMask = 1.0;
    sample.moisture = 0.0;
    sample.temperatureKelvin = planet.meanSurfaceTemperatureKelvin;
    return sample;
  }

  const double continents = terrainFbm(unit * profile.continentFrequency, seed, 5);
  const double ridges = terrainFbm(unit * profile.ridgeFrequency, terrainHashCombine(seed, 1u), 5);
  const double detail = terrainFbm(unit * profile.detailFrequency, terrainHashCombine(seed, 2u), 3);
  const double localDetail = terrainFbm(
    unit * profile.detailFrequency * 18.0,
    terrainHashCombine(seed, 5u),
    3);
  const double microDetail = terrainFbm(
    unit * profile.detailFrequency * 90.0,
    terrainHashCombine(seed, 6u),
    2);

  const double seaThreshold = std::lerp(-0.32, 0.32, std::clamp(planet.hydrosphereFraction, 0.0, 1.0));
  const double landMask = smoothstep(seaThreshold - 0.16, seaThreshold + 0.18, continents);
  const double mountainMask = smoothstep(
    std::lerp(0.28, 0.48, profile.erosion),
    std::lerp(0.68, 0.82, profile.erosion),
    ridges);
  const double oceanFloor = -profile.oceanDepthMeters * (1.0 - landMask);
  const double plains = landMask * continents * profile.reliefScaleMeters * 0.30;
  const double mountains = mountainMask * profile.reliefScaleMeters;
  const double volcanic = profile.volcanicActivity *
    std::max(0.0, terrainFbm(unit * 24.0, terrainHashCombine(seed, 4u), 3)) *
    profile.reliefScaleMeters * 0.45;
  sample.heightMeters = oceanFloor + plains + mountains + volcanic +
    detail * profile.reliefScaleMeters * (0.025 + profile.roughness * 0.035) +
    localDetail * profile.reliefScaleMeters * (0.004 + profile.roughness * 0.010) +
    microDetail * profile.reliefScaleMeters * (0.001 + profile.roughness * 0.0025);
  sample.landMask = landMask;

  const double latitude = std::asin(std::clamp(unit.y, -1.0, 1.0));
  const double latitudeFactor = 1.0 - std::abs(latitude) / 1.5707963267948966;
  sample.temperatureKelvin =
    planet.meanSurfaceTemperatureKelvin +
    (latitudeFactor - 0.66) * 42.0 -
    std::max(0.0, sample.heightMeters) * 0.0065;
  const double rainNoise =
    (terrainFbm(unit * 4.0, terrainHashCombine(seed, 3u), 4) + 1.0) * 0.5;
  sample.moisture = clamp01(
    (rainNoise * 0.52 + planet.precipitationMetersPerYear / 5.0 * 0.48) *
    landMask *
    (1.0 - profile.iceCover * 0.65));
  return sample;
}

PlanetHeightSample samplePlanetHeightfield(const Vec3d& unitPosition, u64 terrainSeed, PlanetType type) {
  PlanetDescription planet;
  planet.type = type;
  planet.terrainSeed = terrainSeed;
  planet.radiusMeters = units::earthRadiusMeters;
  planet.massKg = units::earthMassKg;
  planet.hydrosphereFraction = type == PlanetType::Ocean ? 0.82 : type == PlanetType::Terrestrial ? 0.35 : 0.0;
  planet.crustSilicateFraction = type == PlanetType::Ice ? 0.3 : 0.72;
  planet.surfaceIceFraction = type == PlanetType::Ice ? 0.75 : 0.0;
  return samplePlanetHeightfield(unitPosition, planet);
}

double planetHeightMeters(const Vec3d& unitPosition, const PlanetDescription& planet) {
  return samplePlanetHeightfield(unitPosition, planet).heightMeters;
}

double planetHeightMeters(const Vec3d& unitPosition, u64 terrainSeed, PlanetType type) {
  return samplePlanetHeightfield(unitPosition, terrainSeed, type).heightMeters;
}

Vec3d planetSurfaceNormal(const Vec3d& unitPosition, const PlanetDescription& planet) {
  const Vec3d unit = normalized(unitPosition);
  const double epsilon = 2.0e-4;
  const Vec3d tangentA = normalized(cross(unit, std::abs(unit.y) < 0.92 ? Vec3d{0.0, 1.0, 0.0} : Vec3d{1.0, 0.0, 0.0}));
  const Vec3d tangentB = normalized(cross(unit, tangentA));

  const Vec3d p0 = unit * (planet.radiusMeters + planetHeightMeters(unit, planet));
  const Vec3d unitA = normalized(unit + tangentA * epsilon);
  const Vec3d unitB = normalized(unit + tangentB * epsilon);
  const Vec3d pA = unitA * (planet.radiusMeters + planetHeightMeters(unitA, planet));
  const Vec3d pB = unitB * (planet.radiusMeters + planetHeightMeters(unitB, planet));
  return normalized(cross(pA - p0, pB - p0));
}

Vec3d planetSurfaceNormal(const Vec3d& unitPosition, u64 terrainSeed, PlanetType type, double planetRadiusMeters) {
  PlanetDescription planet;
  planet.type = type;
  planet.terrainSeed = terrainSeed;
  planet.radiusMeters = planetRadiusMeters;
  planet.massKg = units::earthMassKg * std::pow(planetRadiusMeters / units::earthRadiusMeters, 3.0);
  return planetSurfaceNormal(unitPosition, planet);
}

} // namespace oc

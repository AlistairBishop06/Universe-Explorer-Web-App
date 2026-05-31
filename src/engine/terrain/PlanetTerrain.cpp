#include "engine/terrain/PlanetTerrain.hpp"

#include "engine/math/Hash.hpp"
#include "engine/math/Noise.hpp"

#include <algorithm>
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

} // namespace

const char* cubeFaceName(CubeFace face) {
  switch (face) {
  case CubeFace::PositiveX:
    return "PositiveX";
  case CubeFace::NegativeX:
    return "NegativeX";
  case CubeFace::PositiveY:
    return "PositiveY";
  case CubeFace::NegativeY:
    return "NegativeY";
  case CubeFace::PositiveZ:
    return "PositiveZ";
  case CubeFace::NegativeZ:
    return "NegativeZ";
  }
  return "Unknown";
}

PlanetTerrainGenerator::PlanetTerrainGenerator(TerrainSettings settings)
  : settings_(settings) {}

std::vector<TerrainQuadKey> PlanetTerrainGenerator::selectLod(double observerAltitudeMeters) const {
  const double safeAltitude = std::max(observerAltitudeMeters, 1.0);
  const double desired = std::log2(settings_.planetRadiusMeters / safeAltitude) + 6.0;
  const u32 level = static_cast<u32>(std::clamp(std::floor(desired), 0.0, static_cast<double>(settings_.maxLevel)));
  const u32 tileCount = 1u << std::min(level, 30u);
  const u32 middle = tileCount > 1 ? tileCount / 2u : 0u;

  std::vector<TerrainQuadKey> keys;
  keys.reserve(6);
  for (CubeFace face : {
         CubeFace::PositiveX,
         CubeFace::NegativeX,
         CubeFace::PositiveY,
         CubeFace::NegativeY,
         CubeFace::PositiveZ,
         CubeFace::NegativeZ
       }) {
    keys.push_back({settings_.seed, face, level, middle, middle});
  }
  return keys;
}

TerrainPatch PlanetTerrainGenerator::generatePatch(const TerrainQuadKey& key, u32 resolution) const {
  resolution = std::max<u32>(2, resolution);

  TerrainPatch patch;
  patch.key = key;
  patch.geometricErrorMeters = settings_.planetRadiusMeters / static_cast<double>(1ull << std::min(key.level + 3u, 30u));
  patch.samples.reserve(static_cast<std::size_t>(resolution) * static_cast<std::size_t>(resolution));

  for (u32 y = 0; y < resolution; ++y) {
    for (u32 x = 0; x < resolution; ++x) {
      const double u = static_cast<double>(x) / static_cast<double>(resolution - 1u);
      const double v = static_cast<double>(y) / static_cast<double>(resolution - 1u);
      patch.samples.push_back(sampleAt(key, u, v));
    }
  }

  return patch;
}

double PlanetTerrainGenerator::heightAt(const TerrainQuadKey& key, double u, double v) const {
  return sampleAt(key, u, v).heightMeters;
}

Vec3d PlanetTerrainGenerator::cubeToSphere(CubeFace face, double u, double v) const {
  const double a = u * 2.0 - 1.0;
  const double b = v * 2.0 - 1.0;

  Vec3d cube;
  switch (face) {
  case CubeFace::PositiveX:
    cube = {1.0, b, -a};
    break;
  case CubeFace::NegativeX:
    cube = {-1.0, b, a};
    break;
  case CubeFace::PositiveY:
    cube = {a, 1.0, -b};
    break;
  case CubeFace::NegativeY:
    cube = {a, -1.0, b};
    break;
  case CubeFace::PositiveZ:
    cube = {a, b, 1.0};
    break;
  case CubeFace::NegativeZ:
    cube = {-a, b, -1.0};
    break;
  }

  return normalized(cube);
}

TerrainVertexSample PlanetTerrainGenerator::sampleAt(const TerrainQuadKey& key, double u, double v) const {
  const double tileScale = 1.0 / static_cast<double>(1u << std::min(key.level, 30u));
  const double globalU = (static_cast<double>(key.x) + u) * tileScale;
  const double globalV = (static_cast<double>(key.y) + v) * tileScale;
  const Vec3d unit = cubeToSphere(key.face, globalU, globalV);

  const u64 seed = hashCombine(settings_.seed, static_cast<u64>(key.face));
  const double continents = fbmNoise3D(unit * 1.8, seed, 5, 2.03, 0.52);
  const double ridges = fbmNoise3D(unit * 12.0, hashCombine(seed, 1), 6, 2.1, 0.48);
  const double detail = fbmNoise3D(unit * 90.0, hashCombine(seed, 2), 4, 2.0, 0.45);

  const double landMask = smoothstep(-0.18, 0.22, continents);
  const double mountainMask = smoothstep(0.36, 0.72, ridges);
  const double oceanFloor = -4200.0 * (1.0 - landMask);
  const double plains = landMask * continents * 2800.0;
  const double mountains = mountainMask * 8800.0;
  const double height = oceanFloor + plains + mountains + detail * 120.0;

  const double latitude = std::asin(std::clamp(unit.y, -1.0, 1.0));
  const double latitudeFactor = 1.0 - std::abs(latitude) / 1.5707963267948966;
  const double temperature = 185.0 + 115.0 * latitudeFactor - std::max(0.0, height) * 0.0065;
  const double moisture = clamp01((fbmNoise3D(unit * 4.0, hashCombine(seed, 3), 4, 2.0, 0.5) + 1.0) * 0.5 * landMask);

  return {unit, height, temperature, moisture};
}

} // namespace oc


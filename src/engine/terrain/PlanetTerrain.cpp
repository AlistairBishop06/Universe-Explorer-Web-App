#include "engine/terrain/PlanetTerrain.hpp"

#include "engine/terrain/PlanetHeightfield.hpp"

#include <algorithm>
#include <cmath>

namespace oc {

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

  const PlanetHeightSample heightSample = samplePlanetHeightfield(unit, settings_.seed, PlanetType::Terrestrial);
  return {unit, heightSample.heightMeters, heightSample.temperatureKelvin, heightSample.moisture};
}

} // namespace oc


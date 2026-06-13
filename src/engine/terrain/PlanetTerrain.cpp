#include "engine/terrain/PlanetTerrain.hpp"

#include "engine/math/Hash.hpp"
#include "engine/terrain/PlanetHeightfield.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <unordered_set>

namespace oc {
namespace {

struct PatchBounds {
  Vec3d center{};
  double angularRadius{};
};

PatchBounds patchBounds(const TerrainQuadKey& key) {
  const double scale = 1.0 / static_cast<double>(1ull << std::min(key.level, 30u));
  const double u0 = static_cast<double>(key.x) * scale;
  const double v0 = static_cast<double>(key.y) * scale;
  const double u1 = u0 + scale;
  const double v1 = v0 + scale;
  const Vec3d center = terrainCubeToSphere(key.face, 0.5 * (u0 + u1), 0.5 * (v0 + v1));
  const Vec3d corners[] = {
    terrainCubeToSphere(key.face, u0, v0),
    terrainCubeToSphere(key.face, u1, v0),
    terrainCubeToSphere(key.face, u0, v1),
    terrainCubeToSphere(key.face, u1, v1)
  };
  double angularRadius = 0.0;
  for (const Vec3d& corner : corners) {
    angularRadius = std::max(angularRadius, std::acos(std::clamp(dot(center, corner), -1.0, 1.0)));
  }
  return {center, angularRadius};
}

u64 instanceHash(const TerrainQuadKey& key, u32 cellX, u32 cellY) {
  u64 value = hashCombine(key.planetSeed, static_cast<u64>(key.face));
  value = hashCombine(value, key.level);
  value = hashCombine(value, key.x);
  value = hashCombine(value, key.y);
  value = hashCombine(value, cellX);
  return hashCombine(value, cellY);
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
  : settings_(settings) {
  planet_.id = settings.seed;
  planet_.terrainSeed = settings.seed;
  planet_.radiusMeters = settings.planetRadiusMeters;
  planet_.massKg = units::earthMassKg *
    std::pow(settings.planetRadiusMeters / units::earthRadiusMeters, 3.0);
  planet_.type = PlanetType::Terrestrial;
  planet_.hydrosphereFraction = 0.35;
  planet_.crustSilicateFraction = 0.72;
}

PlanetTerrainGenerator::PlanetTerrainGenerator(PlanetDescription planet)
  : settings_({planet.radiusMeters, planet.terrainSeed}),
    planet_(std::move(planet)) {}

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

std::vector<TerrainQuadKey> PlanetTerrainGenerator::selectVisibleLod(const TerrainViewRequest& request) const {
  struct Candidate {
    TerrainQuadKey key{};
    double screenErrorPixels{};
  };

  std::vector<Candidate> selected;
  selected.reserve(request.maxPatches);
  const double cameraDistance = settings_.planetRadiusMeters + std::max(0.0, request.observerAltitudeMeters);
  const double horizonCosine = settings_.planetRadiusMeters / std::max(settings_.planetRadiusMeters + 1.0, cameraDistance);
  const double focalPixels =
    static_cast<double>(std::max<u32>(1, request.viewportHeight)) * 0.5 /
    std::tan(std::max(0.05, request.verticalFovRadians) * 0.5);
  const double halfDiagonalFov = request.verticalFovRadians * 0.75 + 0.45;
  const double horizonAngle = std::acos(std::clamp(horizonCosine, -1.0, 1.0));
  const double reliefAllowance = derivePlanetTerrainProfile(planet_).reliefScaleMeters * 1.6;

  auto visible = [&](const PatchBounds& bounds) {
    const double horizonLimit = std::min(
      std::numbers::pi,
      horizonAngle + bounds.angularRadius * 1.45);
    if (dot(bounds.center, request.observerUnit) < std::cos(horizonLimit)) {
      return false;
    }

    const Vec3d centerFromCamera =
      request.planetCenterFromCameraMeters +
      bounds.center * settings_.planetRadiusMeters;
    const double centerDistance = centerFromCamera.length();
    if (centerDistance <= 1.0) {
      return true;
    }
    const double patchRadiusMeters =
      2.0 * settings_.planetRadiusMeters * std::sin(bounds.angularRadius * 0.5) +
      reliefAllowance;
    if (centerDistance <= patchRadiusMeters) {
      return true;
    }
    const double apparentRadius = std::asin(std::clamp(
      patchRadiusMeters / centerDistance,
      0.0,
      1.0));
    const double facing = dot(centerFromCamera / centerDistance, request.cameraForward);
    return facing > std::cos(std::min(
      std::numbers::pi,
      halfDiagonalFov + apparentRadius));
  };

  auto evaluate = [&](const TerrainQuadKey& key) -> std::optional<Candidate> {
    const PatchBounds bounds = patchBounds(key);
    if (!visible(bounds)) {
      return std::nullopt;
    }

    const Vec3d centerFromCamera =
      request.planetCenterFromCameraMeters +
      bounds.center * settings_.planetRadiusMeters;
    const double distance = std::max(1.0, centerFromCamera.length());
    const double geometricError =
      settings_.planetRadiusMeters /
      static_cast<double>(1ull << std::min(key.level + 4u, 30u));
    const double screenError = geometricError / distance * focalPixels;
    return Candidate{key, screenError};
  };

  for (CubeFace face : {
         CubeFace::PositiveX,
         CubeFace::NegativeX,
         CubeFace::PositiveY,
         CubeFace::NegativeY,
         CubeFace::PositiveZ,
         CubeFace::NegativeZ
       }) {
    if (auto root = evaluate(TerrainQuadKey{settings_.seed, face, 0, 0, 0})) {
      selected.push_back(*root);
    }
  }

  while (!selected.empty() && selected.size() < request.maxPatches) {
    std::size_t bestIndex = selected.size();
    double bestError = request.targetScreenErrorPixels;
    for (std::size_t index = 0; index < selected.size(); ++index) {
      const Candidate& candidate = selected[index];
      if (
        candidate.key.level < request.maxLevel &&
        candidate.screenErrorPixels > bestError) {
        bestIndex = index;
        bestError = candidate.screenErrorPixels;
      }
    }
    if (bestIndex == selected.size()) {
      break;
    }

    const TerrainQuadKey parent = selected[bestIndex].key;
    const u32 childLevel = parent.level + 1u;
    const u32 childX = parent.x * 2u;
    const u32 childY = parent.y * 2u;
    std::vector<Candidate> children;
    children.reserve(4);
    for (const TerrainQuadKey& child : {
           TerrainQuadKey{parent.planetSeed, parent.face, childLevel, childX, childY},
           TerrainQuadKey{parent.planetSeed, parent.face, childLevel, childX + 1u, childY},
           TerrainQuadKey{parent.planetSeed, parent.face, childLevel, childX, childY + 1u},
           TerrainQuadKey{parent.planetSeed, parent.face, childLevel, childX + 1u, childY + 1u}
         }) {
      if (auto evaluated = evaluate(child)) {
        children.push_back(*evaluated);
      }
    }

    if (
      children.empty() ||
      selected.size() - 1u + children.size() > request.maxPatches) {
      selected[bestIndex].screenErrorPixels = 0.0;
      continue;
    }

    selected.erase(selected.begin() + static_cast<std::ptrdiff_t>(bestIndex));
    selected.insert(selected.end(), children.begin(), children.end());
  }

  std::vector<TerrainQuadKey> keys;
  keys.reserve(selected.size());
  for (const Candidate& candidate : selected) {
    keys.push_back(candidate.key);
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

TerrainPatchMesh PlanetTerrainGenerator::generateMesh(
  const TerrainQuadKey& key,
  u32 resolution,
  bool addSkirts) const {
  resolution = std::max<u32>(3, resolution);

  TerrainPatchMesh mesh;
  mesh.key = key;
  const PatchBounds bounds = patchBounds(key);
  mesh.centerUnit = bounds.center;
  mesh.angularRadiusRadians = bounds.angularRadius;
  mesh.geometricErrorMeters =
    settings_.planetRadiusMeters /
    static_cast<double>(1ull << std::min(key.level + 4u, 30u));
  mesh.vertices.reserve(static_cast<std::size_t>(resolution) * resolution + resolution * 4u);
  mesh.indices.reserve(static_cast<std::size_t>(resolution - 1u) * (resolution - 1u) * 6u + resolution * 24u);

  for (u32 y = 0; y < resolution; ++y) {
    for (u32 x = 0; x < resolution; ++x) {
      const double u = static_cast<double>(x) / static_cast<double>(resolution - 1u);
      const double v = static_cast<double>(y) / static_cast<double>(resolution - 1u);
      const TerrainVertexSample sample = sampleAt(key, u, v);
      const Vec3d normal = planetSurfaceNormal(sample.unitSpherePosition, planet_);
      const double materialBlend = std::clamp(
        sample.moisture * 0.65 +
          std::max(0.0, 268.0 - sample.temperatureKelvin) / 80.0,
        0.0,
        1.0);
      mesh.vertices.push_back({
        toVec3f(sample.unitSpherePosition),
        toVec3f(normal),
        static_cast<float>(sample.heightMeters),
        static_cast<float>(sample.moisture),
        static_cast<float>(sample.temperatureKelvin),
        static_cast<float>(materialBlend)
      });
    }
  }

  for (u32 y = 0; y + 1u < resolution; ++y) {
    for (u32 x = 0; x + 1u < resolution; ++x) {
      const u32 i00 = y * resolution + x;
      const u32 i10 = i00 + 1u;
      const u32 i01 = i00 + resolution;
      const u32 i11 = i01 + 1u;
      mesh.indices.insert(mesh.indices.end(), {i00, i01, i11, i00, i11, i10});
    }
  }

  if (addSkirts) {
    const float skirtDepth = static_cast<float>(
      std::clamp(mesh.geometricErrorMeters * 0.35, 8.0, 60.0));
    auto addSkirt = [&](const std::vector<u32>& edge) {
      const u32 skirtStart = static_cast<u32>(mesh.vertices.size());
      for (u32 sourceIndex : edge) {
        TerrainMeshVertex vertex = mesh.vertices[sourceIndex];
        vertex.heightMeters -= skirtDepth;
        mesh.vertices.push_back(vertex);
      }
      for (u32 index = 0; index + 1u < edge.size(); ++index) {
        const u32 top0 = edge[index];
        const u32 top1 = edge[index + 1u];
        const u32 bottom0 = skirtStart + index;
        const u32 bottom1 = skirtStart + index + 1u;
        mesh.indices.insert(mesh.indices.end(), {top0, bottom0, bottom1, top0, bottom1, top1});
      }
    };

    std::vector<u32> edge;
    edge.reserve(resolution);
    for (u32 x = 0; x < resolution; ++x) {
      edge.push_back(x);
    }
    addSkirt(edge);
    edge.clear();
    for (u32 y = 0; y < resolution; ++y) {
      edge.push_back(y * resolution + resolution - 1u);
    }
    addSkirt(edge);
    edge.clear();
    for (u32 x = resolution; x-- > 0;) {
      edge.push_back((resolution - 1u) * resolution + x);
    }
    addSkirt(edge);
    edge.clear();
    for (u32 y = resolution; y-- > 0;) {
      edge.push_back(y * resolution);
    }
    addSkirt(edge);
  }

  if (planetHasSolidTerrain(planet_.type) && key.level >= 8u) {
    constexpr u32 instanceGrid = 6;
    const double tileScale = 1.0 / static_cast<double>(1ull << std::min(key.level, 30u));
    for (u32 cellY = 0; cellY < instanceGrid; ++cellY) {
      for (u32 cellX = 0; cellX < instanceGrid; ++cellX) {
        const u64 hash = instanceHash(key, cellX, cellY);
        const double chance = unitDoubleFromHash(hash);
        if (chance < 0.52) {
          continue;
        }
        const double jitterU = unitDoubleFromHash(hashCombine(hash, 1));
        const double jitterV = unitDoubleFromHash(hashCombine(hash, 2));
        const double localU = (static_cast<double>(cellX) + jitterU) / instanceGrid;
        const double localV = (static_cast<double>(cellY) + jitterV) / instanceGrid;
        const double globalU = (static_cast<double>(key.x) + localU) * tileScale;
        const double globalV = (static_cast<double>(key.y) + localV) * tileScale;
        const Vec3d unit = cubeToSphere(key.face, globalU, globalV);
        const PlanetHeightSample sample = samplePlanetHeightfield(unit, planet_);
        const Vec3d normal = planetSurfaceNormal(unit, planet_);
        const double slope = 1.0 - std::clamp(dot(unit, normal), 0.0, 1.0);
        if (sample.heightMeters < -20.0 || slope > 0.34) {
          continue;
        }

        SurfaceInstanceType type = SurfaceInstanceType::Rock;
        if (sample.temperatureKelvin < 255.0 || planet_.surfaceIceFraction > 0.45) {
          type = SurfaceInstanceType::IceFormation;
        } else if (
          sample.moisture > 0.42 &&
          sample.temperatureKelvin > 258.0 &&
          sample.temperatureKelvin < 330.0 &&
          planet_.type != PlanetType::Lava &&
          planet_.type != PlanetType::Desert) {
          type = SurfaceInstanceType::Vegetation;
        }
        const float scale = static_cast<float>(
          std::lerp(0.8, type == SurfaceInstanceType::Vegetation ? 9.0 : 5.0, unitDoubleFromHash(hashCombine(hash, 3))));
        mesh.instances.push_back({
          toVec3f(unit),
          scale,
          static_cast<float>(sample.heightMeters),
          static_cast<u32>(type),
          static_cast<float>(unitDoubleFromHash(hashCombine(hash, 4)))
        });
      }
    }
  }

  return mesh;
}

double PlanetTerrainGenerator::heightAt(const TerrainQuadKey& key, double u, double v) const {
  return sampleAt(key, u, v).heightMeters;
}

Vec3d PlanetTerrainGenerator::cubeToSphere(CubeFace face, double u, double v) const {
  return terrainCubeToSphere(face, u, v);
}

Vec3d terrainCubeToSphere(CubeFace face, double u, double v) {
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

  const PlanetHeightSample heightSample = samplePlanetHeightfield(unit, planet_);
  return {unit, heightSample.heightMeters, heightSample.temperatureKelvin, heightSample.moisture};
}

std::size_t terrainQuadHash(const TerrainQuadKey& key) {
  u64 hash = hashCombine(key.planetSeed, static_cast<u64>(key.face));
  hash = hashCombine(hash, key.level);
  hash = hashCombine(hash, key.x);
  hash = hashCombine(hash, key.y);
  return static_cast<std::size_t>(hash);
}

} // namespace oc

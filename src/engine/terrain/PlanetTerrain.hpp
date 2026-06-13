#pragma once

#include "engine/core/Types.hpp"
#include "engine/math/Vec3.hpp"
#include "engine/universe/CelestialTypes.hpp"

#include <cstddef>
#include <vector>

namespace oc {

enum class CubeFace : u8 {
  PositiveX,
  NegativeX,
  PositiveY,
  NegativeY,
  PositiveZ,
  NegativeZ
};

struct TerrainQuadKey {
  u64 planetSeed{};
  CubeFace face{CubeFace::PositiveX};
  u32 level{};
  u32 x{};
  u32 y{};

  bool operator==(const TerrainQuadKey& rhs) const = default;
};

struct TerrainSettings {
  double planetRadiusMeters{6'371'000.0};
  u64 seed{0x7E44A11ull};
  u32 maxLevel{22};
  double targetScreenErrorPixels{2.0};
};

struct TerrainVertexSample {
  Vec3d unitSpherePosition{};
  double heightMeters{};
  double temperatureKelvin{};
  double moisture{};
};

struct TerrainPatch {
  TerrainQuadKey key{};
  double geometricErrorMeters{};
  std::vector<TerrainVertexSample> samples;
};

struct TerrainMeshVertex {
  Vec3f unitSpherePosition{};
  Vec3f normal{};
  float heightMeters{};
  float moisture{};
  float temperatureKelvin{};
  float materialBlend{};
};

enum class SurfaceInstanceType : u32 {
  Rock,
  Vegetation,
  IceFormation
};

struct SurfaceInstance {
  Vec3f unitSpherePosition{};
  float scaleMeters{1.0f};
  float heightMeters{};
  u32 type{};
  float variation{};
};

struct TerrainPatchMesh {
  TerrainQuadKey key{};
  Vec3d centerUnit{};
  double angularRadiusRadians{};
  double geometricErrorMeters{};
  std::vector<TerrainMeshVertex> vertices;
  std::vector<u32> indices;
  std::vector<SurfaceInstance> instances;
};

struct TerrainViewRequest {
  Vec3d observerUnit{0.0, 1.0, 0.0};
  Vec3d cameraForward{0.0, 0.0, 1.0};
  Vec3d planetCenterFromCameraMeters{};
  double observerAltitudeMeters{100'000.0};
  double verticalFovRadians{1.0471975512};
  u32 viewportHeight{720};
  u32 maxLevel{16};
  std::size_t maxPatches{192};
  double targetScreenErrorPixels{3.0};
};

class PlanetTerrainGenerator {
public:
  explicit PlanetTerrainGenerator(TerrainSettings settings);
  explicit PlanetTerrainGenerator(PlanetDescription planet);

  std::vector<TerrainQuadKey> selectLod(double observerAltitudeMeters) const;
  std::vector<TerrainQuadKey> selectVisibleLod(const TerrainViewRequest& request) const;
  TerrainPatch generatePatch(const TerrainQuadKey& key, u32 resolution) const;
  TerrainPatchMesh generateMesh(const TerrainQuadKey& key, u32 resolution, bool addSkirts = true) const;
  double heightAt(const TerrainQuadKey& key, double u, double v) const;
  Vec3d cubeToSphere(CubeFace face, double u, double v) const;

private:
  TerrainVertexSample sampleAt(const TerrainQuadKey& key, double u, double v) const;

  TerrainSettings settings_;
  PlanetDescription planet_{};
};

Vec3d terrainCubeToSphere(CubeFace face, double u, double v);
std::size_t terrainQuadHash(const TerrainQuadKey& key);
const char* cubeFaceName(CubeFace face);

} // namespace oc

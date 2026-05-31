#pragma once

#include "engine/core/Types.hpp"
#include "engine/math/Vec3.hpp"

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

class PlanetTerrainGenerator {
public:
  explicit PlanetTerrainGenerator(TerrainSettings settings);

  std::vector<TerrainQuadKey> selectLod(double observerAltitudeMeters) const;
  TerrainPatch generatePatch(const TerrainQuadKey& key, u32 resolution) const;
  double heightAt(const TerrainQuadKey& key, double u, double v) const;

private:
  Vec3d cubeToSphere(CubeFace face, double u, double v) const;
  TerrainVertexSample sampleAt(const TerrainQuadKey& key, double u, double v) const;

  TerrainSettings settings_;
};

const char* cubeFaceName(CubeFace face);

} // namespace oc


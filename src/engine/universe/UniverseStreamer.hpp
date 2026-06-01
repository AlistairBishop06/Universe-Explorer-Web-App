#pragma once

#include "engine/jobs/ThreadPool.hpp"
#include "engine/math/Coordinate.hpp"
#include "engine/terrain/PlanetTerrain.hpp"
#include "engine/universe/CelestialTypes.hpp"

#include <future>
#include <vector>

namespace oc {

struct StreamRequest {
  UniversalPosition observer{};
  u64 universeSeed{0xC05A105ull};
  u64 startGalaxyIndex{};
  std::size_t galaxyBudget{4096};
  u64 startStarIndex{};
  std::size_t starBudget{1024};
  std::size_t resolvedSystemBudget{8};
  double terrainObserverAltitudeMeters{1'000'000.0};
};

struct StreamSnapshot {
  u64 universeSeed{0xC05A105ull};
  std::vector<GeneratedGalaxy> galaxyCatalog;
  std::vector<GeneratedStar> starCatalog;
  std::vector<StarSystem> resolvedSystems;
  std::vector<TerrainQuadKey> terrainKeys;
};

class UniverseStreamer {
public:
  explicit UniverseStreamer(ThreadPool& jobs);

  std::future<StreamSnapshot> requestAround(StreamRequest request);

private:
  ThreadPool& jobs_;
};

} // namespace oc

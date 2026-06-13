#pragma once

#include "engine/jobs/ThreadPool.hpp"
#include "engine/terrain/PlanetTerrain.hpp"

#include <future>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace oc {

struct TerrainStreamingConfig {
  u32 patchResolution{17};
  std::size_t cachePatchLimit{256};
  std::size_t generationBudgetPerUpdate{6};
  u32 maxLevel{16};
  std::size_t maxVisiblePatches{192};
  double targetScreenErrorPixels{3.0};
};

struct TerrainStreamingStats {
  std::size_t selectedPatches{};
  std::size_t readyPatches{};
  std::size_t pendingJobs{};
  std::size_t cachedPatches{};
  std::size_t visibleTriangles{};
  std::size_t generatedInstances{};
  double frameTimeMilliseconds{};
};

class PlanetTerrainStreamer {
public:
  explicit PlanetTerrainStreamer(TerrainStreamingConfig config = {});

  void setConfig(TerrainStreamingConfig config);
  void update(const PlanetDescription& planet, const TerrainViewRequest& request);

  const std::vector<std::shared_ptr<const TerrainPatchMesh>>& visiblePatches() const {
    return visiblePatches_;
  }

  TerrainStreamingStats stats() const {
    return stats_;
  }

  void clear();

private:
  struct Entry {
    std::shared_ptr<TerrainPatchMesh> mesh;
    std::future<TerrainPatchMesh> future;
    u64 lastUsedFrame{};
    bool pending{};
  };

  void collectCompleted();
  void scheduleMissing(
    const PlanetDescription& planet,
    const std::vector<TerrainQuadKey>& desired);
  void buildVisibleSet(const std::vector<TerrainQuadKey>& desired);
  void evictUnused(const std::unordered_set<std::size_t>& desiredHashes);
  std::shared_ptr<TerrainPatchMesh> findReadyAncestor(const TerrainQuadKey& key);

  TerrainStreamingConfig config_;
  ThreadPool jobs_{2};
  std::unordered_map<std::size_t, Entry> cache_;
  std::vector<std::shared_ptr<const TerrainPatchMesh>> visiblePatches_;
  TerrainStreamingStats stats_{};
  u64 activePlanetId_{};
  u64 frameIndex_{};
};

} // namespace oc

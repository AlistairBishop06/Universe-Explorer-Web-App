#include "engine/terrain/PlanetTerrainStreamer.hpp"

#include <algorithm>
#include <chrono>

namespace oc {
namespace {

bool isTerrainAncestor(const TerrainQuadKey& ancestor, const TerrainQuadKey& descendant) {
  if (
    ancestor.planetSeed != descendant.planetSeed ||
    ancestor.face != descendant.face ||
    ancestor.level >= descendant.level) {
    return false;
  }
  const u32 levelDifference = descendant.level - ancestor.level;
  return
    (descendant.x >> levelDifference) == ancestor.x &&
    (descendant.y >> levelDifference) == ancestor.y;
}

} // namespace

PlanetTerrainStreamer::PlanetTerrainStreamer(TerrainStreamingConfig config)
  : config_(config) {}

void PlanetTerrainStreamer::setConfig(TerrainStreamingConfig config) {
  config.patchResolution = std::clamp<u32>(config.patchResolution, 9, 65);
  config.cachePatchLimit = std::max<std::size_t>(32, config.cachePatchLimit);
  config.generationBudgetPerUpdate = std::max<std::size_t>(1, config.generationBudgetPerUpdate);
  config.maxVisiblePatches = std::max<std::size_t>(24, config.maxVisiblePatches);
  config.maxLevel = std::clamp<u32>(config.maxLevel, 4, 22);
  config.targetScreenErrorPixels = std::clamp(config.targetScreenErrorPixels, 0.75, 12.0);
  config_ = config;
}

void PlanetTerrainStreamer::update(const PlanetDescription& planet, const TerrainViewRequest& requestInput) {
  ++frameIndex_;
  if (activePlanetId_ != planet.id) {
    clear();
    activePlanetId_ = planet.id;
  }

  collectCompleted();

  TerrainViewRequest request = requestInput;
  request.maxLevel = std::min(request.maxLevel, config_.maxLevel);
  request.maxPatches = std::min(request.maxPatches, config_.maxVisiblePatches);
  request.targetScreenErrorPixels = config_.targetScreenErrorPixels;

  PlanetTerrainGenerator generator(planet);
  const std::vector<TerrainQuadKey> desired = generator.selectVisibleLod(request);
  scheduleMissing(planet, desired);
  collectCompleted();
  buildVisibleSet(desired);

  std::unordered_set<std::size_t> desiredHashes;
  desiredHashes.reserve(desired.size());
  for (const TerrainQuadKey& key : desired) {
    desiredHashes.insert(terrainQuadHash(key));
  }
  evictUnused(desiredHashes);

  stats_ = {};
  stats_.selectedPatches = desired.size();
  stats_.readyPatches = visiblePatches_.size();
  stats_.cachedPatches = cache_.size();
  for (const auto& [hash, entry] : cache_) {
    (void)hash;
    stats_.pendingJobs += entry.pending ? 1u : 0u;
  }
  for (const auto& patch : visiblePatches_) {
    stats_.visibleTriangles += patch->indices.size() / 3u;
    stats_.generatedInstances += patch->instances.size();
  }
}

void PlanetTerrainStreamer::clear() {
  for (auto& [hash, entry] : cache_) {
    (void)hash;
    if (entry.pending && entry.future.valid()) {
      entry.future.wait();
    }
  }
  cache_.clear();
  visiblePatches_.clear();
  stats_ = {};
}

void PlanetTerrainStreamer::collectCompleted() {
  for (auto& [hash, entry] : cache_) {
    (void)hash;
    if (!entry.pending || !entry.future.valid()) {
      continue;
    }
    if (entry.future.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
      continue;
    }
    entry.mesh = std::make_shared<TerrainPatchMesh>(entry.future.get());
    entry.pending = false;
  }
}

void PlanetTerrainStreamer::scheduleMissing(
  const PlanetDescription& planet,
  const std::vector<TerrainQuadKey>& desired) {
  std::vector<TerrainQuadKey> candidates;
  std::unordered_set<std::size_t> candidateHashes;
  for (const TerrainQuadKey& key : desired) {
    const std::size_t desiredHash = terrainQuadHash(key);
    auto desiredEntry = cache_.find(desiredHash);
    if (desiredEntry != cache_.end()) {
      desiredEntry->second.lastUsedFrame = frameIndex_;
      continue;
    }

    TerrainQuadKey ancestor = key;
    while (true) {
      const std::size_t hash = terrainQuadHash(ancestor);
      auto found = cache_.find(hash);
      if (found != cache_.end()) {
        if (found->second.pending) {
          found->second.lastUsedFrame = frameIndex_;
        }
        break;
      }
      if (candidateHashes.insert(hash).second) {
        candidates.push_back(ancestor);
      }
      if (ancestor.level == 0) {
        break;
      }
      --ancestor.level;
      ancestor.x >>= 1u;
      ancestor.y >>= 1u;
    }
  }
  std::stable_sort(
    candidates.begin(),
    candidates.end(),
    [](const TerrainQuadKey& lhs, const TerrainQuadKey& rhs) {
      return lhs.level < rhs.level;
    });

  std::size_t scheduled = 0;
  for (const TerrainQuadKey& key : candidates) {
    const std::size_t hash = terrainQuadHash(key);
    auto found = cache_.find(hash);
    if (found != cache_.end()) {
      found->second.lastUsedFrame = frameIndex_;
      continue;
    }
    if (scheduled >= config_.generationBudgetPerUpdate) {
      return;
    }

    Entry entry;
    entry.lastUsedFrame = frameIndex_;
    entry.pending = true;
    const u32 resolution = config_.patchResolution;
    entry.future = jobs_.submit([planet, key, resolution]() {
      PlanetTerrainGenerator generator(planet);
      return generator.generateMesh(key, resolution, true);
    });
    cache_.emplace(hash, std::move(entry));
    ++scheduled;
  }
}

void PlanetTerrainStreamer::buildVisibleSet(const std::vector<TerrainQuadKey>& desired) {
  visiblePatches_.clear();
  visiblePatches_.reserve(desired.size());
  std::unordered_set<std::size_t> included;
  std::vector<std::shared_ptr<TerrainPatchMesh>> candidates;
  candidates.reserve(desired.size());

  for (const TerrainQuadKey& key : desired) {
    std::shared_ptr<TerrainPatchMesh> patch;
    const auto found = cache_.find(terrainQuadHash(key));
    if (found != cache_.end() && found->second.mesh) {
      patch = found->second.mesh;
    } else {
      patch = findReadyAncestor(key);
    }
    if (!patch) {
      continue;
    }
    const std::size_t hash = terrainQuadHash(patch->key);
    if (included.insert(hash).second) {
      candidates.push_back(std::move(patch));
    }
  }

  for (const auto& candidate : candidates) {
    bool coveredByAncestor = false;
    for (const auto& possibleAncestor : candidates) {
      if (
        candidate != possibleAncestor &&
        isTerrainAncestor(possibleAncestor->key, candidate->key)) {
        coveredByAncestor = true;
        break;
      }
    }
    if (!coveredByAncestor) {
      visiblePatches_.push_back(candidate);
    }
  }
}

void PlanetTerrainStreamer::evictUnused(const std::unordered_set<std::size_t>& desiredHashes) {
  while (cache_.size() > config_.cachePatchLimit) {
    auto victim = cache_.end();
    for (auto it = cache_.begin(); it != cache_.end(); ++it) {
      if (
        it->second.pending ||
        desiredHashes.contains(it->first) ||
        it->second.lastUsedFrame == frameIndex_) {
        continue;
      }
      if (victim == cache_.end() || it->second.lastUsedFrame < victim->second.lastUsedFrame) {
        victim = it;
      }
    }
    if (victim == cache_.end()) {
      break;
    }
    cache_.erase(victim);
  }
}

std::shared_ptr<TerrainPatchMesh> PlanetTerrainStreamer::findReadyAncestor(const TerrainQuadKey& key) {
  TerrainQuadKey ancestor = key;
  while (ancestor.level > 0) {
    --ancestor.level;
    ancestor.x >>= 1u;
    ancestor.y >>= 1u;
    const auto found = cache_.find(terrainQuadHash(ancestor));
    if (found != cache_.end() && found->second.mesh) {
      found->second.lastUsedFrame = frameIndex_;
      return found->second.mesh;
    }
  }
  return {};
}

} // namespace oc

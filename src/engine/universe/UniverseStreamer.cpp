#include "engine/universe/UniverseStreamer.hpp"

#include "engine/universe/GalaxyGenerator.hpp"
#include "engine/universe/StarSystemGenerator.hpp"
#include "engine/universe/UniverseGenerator.hpp"

#include <algorithm>

namespace oc {

UniverseStreamer::UniverseStreamer(ThreadPool& jobs)
  : jobs_(jobs) {}

std::future<StreamSnapshot> UniverseStreamer::requestAround(StreamRequest request) {
  return jobs_.submit([request]() {
    UniverseGenerator universe({request.universeSeed});

    StreamSnapshot snapshot;
    snapshot.universeSeed = request.universeSeed;
    snapshot.galaxyCatalog = universe.generateGalaxyCatalog(request.startGalaxyIndex, request.galaxyBudget);

    const GeneratedGalaxy activeGalaxy = snapshot.galaxyCatalog.empty()
      ? universe.generateGalaxy(0)
      : snapshot.galaxyCatalog.front();
    GalaxyGenerator galaxy(galaxyParamsFor(activeGalaxy));
    StarSystemGenerator systems(activeGalaxy.seed);
    snapshot.starCatalog = galaxy.generateCatalogWindow(request.startStarIndex, request.starBudget);

    const std::size_t systemCount = std::min(request.resolvedSystemBudget, snapshot.starCatalog.size());
    snapshot.resolvedSystems.reserve(systemCount);
    for (std::size_t i = 0; i < systemCount; ++i) {
      snapshot.resolvedSystems.push_back(systems.generate(snapshot.starCatalog[i]));
    }

    if (!snapshot.resolvedSystems.empty() && !snapshot.resolvedSystems.front().planets.empty()) {
      const PlanetDescription& planet = snapshot.resolvedSystems.front().planets.front();
      PlanetTerrainGenerator terrain(TerrainSettings{planet.radiusMeters});
      snapshot.terrainKeys = terrain.selectLod(request.terrainObserverAltitudeMeters);
    }

    return snapshot;
  });
}

} // namespace oc

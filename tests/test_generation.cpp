#include "engine/math/Coordinate.hpp"
#include "engine/math/Units.hpp"
#include "engine/physics/Orbit.hpp"
#include "engine/terrain/PlanetHeightfield.hpp"
#include "engine/terrain/PlanetTerrain.hpp"
#include "engine/terrain/PlanetTerrainStreamer.hpp"
#include "engine/universe/GalaxyGenerator.hpp"
#include "engine/universe/StarSystemGenerator.hpp"
#include "engine/universe/UniverseGenerator.hpp"
#include "engine/visual/CameraMath.hpp"

#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>

int main() {
  oc::GalaxyParams params;
  params.seed = 42;
  oc::GalaxyGenerator galaxy(params);

  oc::UniverseGenerator universe({42});
  const auto galaxies = universe.generateGalaxyCatalog(0, 128);
  assert(galaxies.size() == 128);
  assert(galaxies.front().positionMeters.lengthSquared() == 0.0);
  const oc::GeneratedGalaxy galaxyA = universe.generateGalaxy(12);
  const oc::GeneratedGalaxy galaxyB = universe.generateGalaxy(12);
  assert(galaxyA.id == galaxyB.id);
  assert(galaxyA.positionMeters.x == galaxyB.positionMeters.x);

  const oc::GeneratedStar a = galaxy.generateStar(1234);
  const oc::GeneratedStar b = galaxy.generateStar(1234);
  assert(a.id == b.id);
  assert(a.name == b.name);
  assert(a.positionInGalaxyMeters.x == b.positionInGalaxyMeters.x);

  oc::CoordinateSystem coordinates;
  oc::UniversalPosition position;
  position.localMeters = {0.0, 0.0, 2.5 * oc::units::lightYear};
  position = coordinates.normalize(position);
  assert(position.sector.z == 3);
  assert(std::abs(position.localMeters.z + 0.5 * oc::units::lightYear) < 1.0);

  oc::StarSystemGenerator systems(42);
  const oc::StarSystem system = systems.generate(a);
  const oc::StarSystem repeatedSystem = systems.generate(a);
  assert(!system.planets.empty());
  assert(system.planets.size() == repeatedSystem.planets.size());
  assert(system.planets.front().precipitationMetersPerYear == repeatedSystem.planets.front().precipitationMetersPerYear);
  assert(system.planets.front().crustSilicateFraction == repeatedSystem.planets.front().crustSilicateFraction);
  assert(system.planets.front().surfaceIceFraction == repeatedSystem.planets.front().surfaceIceFraction);

  const oc::Vec3d orbitPosition = oc::positionFromOrbitalElements(system.planets.front().orbit, 10'000.0);
  assert(oc::allFinite(orbitPosition));

  oc::PlanetTerrainGenerator terrain(oc::TerrainSettings{
    system.planets.front().radiusMeters,
    system.planets.front().terrainSeed
  });
  const auto keys = terrain.selectLod(100'000.0);
  assert(keys.size() == 6);
  const oc::TerrainPatch patch = terrain.generatePatch(keys.front(), 4);
  assert(patch.samples.size() == 16);
  assert(std::isfinite(patch.samples.front().heightMeters));

  oc::PlanetDescription dryPlanet;
  dryPlanet.type = oc::PlanetType::Terrestrial;
  dryPlanet.radiusMeters = oc::units::earthRadiusMeters;
  dryPlanet.massKg = oc::units::earthMassKg;
  dryPlanet.meanSurfaceTemperatureKelvin = 305.0;
  dryPlanet.atmosphereSurfaceDensity = 0.7;
  dryPlanet.hydrosphereFraction = 0.05;
  dryPlanet.precipitationMetersPerYear = 0.03;
  dryPlanet.crustSilicateFraction = 0.78;
  dryPlanet.terrainSeed = 99;

  oc::PlanetDescription wetPlanet = dryPlanet;
  wetPlanet.hydrosphereFraction = 0.72;
  wetPlanet.precipitationMetersPerYear = 2.4;

  const oc::PlanetTerrainProfile dryProfile = oc::derivePlanetTerrainProfile(dryPlanet);
  const oc::PlanetTerrainProfile wetProfile = oc::derivePlanetTerrainProfile(wetPlanet);
  assert(wetProfile.erosion > dryProfile.erosion);
  assert(wetProfile.reliefScaleMeters < dryProfile.reliefScaleMeters);
  const oc::PlanetHeightSample terrainSampleA = oc::samplePlanetHeightfield({0.2, 0.9, 0.3}, wetPlanet);
  const oc::PlanetHeightSample terrainSampleB = oc::samplePlanetHeightfield({0.2, 0.9, 0.3}, wetPlanet);
  assert(terrainSampleA.heightMeters == terrainSampleB.heightMeters);
  assert(terrainSampleA.moisture == terrainSampleB.moisture);

  oc::PlanetTerrainGenerator meshGenerator(dryPlanet);
  const oc::TerrainQuadKey deterministicKey{
    dryPlanet.terrainSeed,
    oc::CubeFace::PositiveY,
    8,
    121,
    137
  };
  const oc::TerrainPatchMesh meshA = meshGenerator.generateMesh(deterministicKey, 9, true);
  const oc::TerrainPatchMesh meshB = meshGenerator.generateMesh(deterministicKey, 9, true);
  assert(meshA.vertices.size() == 9u * 9u + 9u * 4u);
  assert(meshA.indices.size() > (9u - 1u) * (9u - 1u) * 6u);
  assert(meshA.vertices.size() == meshB.vertices.size());
  assert(meshA.indices == meshB.indices);
  assert(meshA.instances.size() == meshB.instances.size());
  for (std::size_t i = 0; i < meshA.vertices.size(); ++i) {
    assert(meshA.vertices[i].unitSpherePosition.x == meshB.vertices[i].unitSpherePosition.x);
    assert(meshA.vertices[i].unitSpherePosition.y == meshB.vertices[i].unitSpherePosition.y);
    assert(meshA.vertices[i].unitSpherePosition.z == meshB.vertices[i].unitSpherePosition.z);
    assert(meshA.vertices[i].heightMeters == meshB.vertices[i].heightMeters);
  }
  for (std::size_t i = 0; i < meshA.instances.size(); ++i) {
    assert(meshA.instances[i].unitSpherePosition.x == meshB.instances[i].unitSpherePosition.x);
    assert(meshA.instances[i].unitSpherePosition.y == meshB.instances[i].unitSpherePosition.y);
    assert(meshA.instances[i].unitSpherePosition.z == meshB.instances[i].unitSpherePosition.z);
    assert(meshA.instances[i].heightMeters == meshB.instances[i].heightMeters);
    assert(meshA.instances[i].type == meshB.instances[i].type);
  }

  constexpr oc::u32 seamResolution = 9;
  const oc::TerrainPatchMesh seamLeft = meshGenerator.generateMesh(
    {dryPlanet.terrainSeed, oc::CubeFace::PositiveZ, 3, 2, 4},
    seamResolution,
    true);
  const oc::TerrainPatchMesh seamRight = meshGenerator.generateMesh(
    {dryPlanet.terrainSeed, oc::CubeFace::PositiveZ, 3, 3, 4},
    seamResolution,
    true);
  for (oc::u32 y = 0; y < seamResolution; ++y) {
    const auto& left = seamLeft.vertices[y * seamResolution + seamResolution - 1u];
    const auto& right = seamRight.vertices[y * seamResolution];
    assert(left.unitSpherePosition.x == right.unitSpherePosition.x);
    assert(left.unitSpherePosition.y == right.unitSpherePosition.y);
    assert(left.unitSpherePosition.z == right.unitSpherePosition.z);
    assert(left.heightMeters == right.heightMeters);
  }

  oc::TerrainViewRequest terrainView;
  terrainView.observerUnit = {0.0, 1.0, 0.0};
  terrainView.cameraForward = {0.0, -1.0, 0.0};
  terrainView.planetCenterFromCameraMeters = {
    0.0,
    -(dryPlanet.radiusMeters + 25'000.0),
    0.0
  };
  terrainView.observerAltitudeMeters = 25'000.0;
  terrainView.viewportHeight = 720;
  terrainView.maxLevel = 8;
  terrainView.maxPatches = 48;
  const auto visibleKeys = meshGenerator.selectVisibleLod(terrainView);
  assert(!visibleKeys.empty());
  assert(visibleKeys.size() <= terrainView.maxPatches);

  oc::PlanetTerrainStreamer streamer({9, 64, 8, 8, 48, 4.0});
  bool streamedPatchReady = false;
  for (int attempt = 0; attempt < 100 && !streamedPatchReady; ++attempt) {
    streamer.update(dryPlanet, terrainView);
    streamedPatchReady = !streamer.visiblePatches().empty();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  assert(streamedPatchReady);
  assert(streamer.stats().selectedPatches > 0);
  for (std::size_t i = 0; i < streamer.visiblePatches().size(); ++i) {
    for (std::size_t j = i + 1; j < streamer.visiblePatches().size(); ++j) {
      const oc::TerrainQuadKey& lhs = streamer.visiblePatches()[i]->key;
      const oc::TerrainQuadKey& rhs = streamer.visiblePatches()[j]->key;
      if (lhs.face != rhs.face || lhs.planetSeed != rhs.planetSeed) {
        continue;
      }
      const oc::TerrainQuadKey& coarse = lhs.level < rhs.level ? lhs : rhs;
      const oc::TerrainQuadKey& fine = lhs.level < rhs.level ? rhs : lhs;
      const oc::u32 difference = fine.level - coarse.level;
      assert(
        difference == 0 ||
        (fine.x >> difference) != coarse.x ||
        (fine.y >> difference) != coarse.y);
    }
  }
  streamer.clear();

  bool regeneratedPatchReady = false;
  for (int attempt = 0; attempt < 200 && !regeneratedPatchReady; ++attempt) {
    streamer.update(dryPlanet, terrainView);
    if (!streamer.visiblePatches().empty()) {
      const auto& streamedPatch = streamer.visiblePatches().front();
      const oc::TerrainPatchMesh directPatch =
        meshGenerator.generateMesh(streamedPatch->key, 9, true);
      assert(streamedPatch->vertices.front().heightMeters == directPatch.vertices.front().heightMeters);
      assert(streamedPatch->indices == directPatch.indices);
      regeneratedPatchReady = true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  assert(regeneratedPatchReady);
  streamer.clear();

  oc::TerrainViewRequest cacheView = terrainView;
  cacheView.maxLevel = 2;
  cacheView.maxPatches = 24;
  oc::PlanetTerrainStreamer cacheStreamer({9, 32, 32, 2, 24, 6.0});
  const oc::Vec3d observerDirections[] = {
    {1.0, 0.0, 0.0},
    {-1.0, 0.0, 0.0},
    {0.0, 1.0, 0.0},
    {0.0, -1.0, 0.0},
    {0.0, 0.0, 1.0},
    {0.0, 0.0, -1.0}
  };
  for (const oc::Vec3d& observer : observerDirections) {
    cacheView.observerUnit = observer;
    cacheView.cameraForward = -observer;
    cacheView.planetCenterFromCameraMeters =
      -observer * (dryPlanet.radiusMeters + cacheView.observerAltitudeMeters);
    for (int attempt = 0; attempt < 80; ++attempt) {
      cacheStreamer.update(dryPlanet, cacheView);
      const oc::TerrainStreamingStats stats = cacheStreamer.stats();
      if (stats.pendingJobs == 0 && stats.readyPatches == stats.selectedPatches) {
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
  for (int attempt = 0; attempt < 20; ++attempt) {
    cacheStreamer.update(dryPlanet, cacheView);
    if (cacheStreamer.stats().pendingJobs == 0) {
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  assert(cacheStreamer.stats().cachedPatches <= 32);
  cacheStreamer.clear();

  oc::PlanetDescription desertPlanet = dryPlanet;
  desertPlanet.id = 1001;
  desertPlanet.terrainSeed = 1001;
  desertPlanet.type = oc::PlanetType::Desert;
  desertPlanet.meanSurfaceTemperatureKelvin = 340.0;
  desertPlanet.hydrosphereFraction = 0.0;
  desertPlanet.precipitationMetersPerYear = 0.0;
  oc::PlanetTerrainGenerator desertTerrain(desertPlanet);
  std::size_t desertInstances = 0;
  for (oc::CubeFace face : {
         oc::CubeFace::PositiveX,
         oc::CubeFace::NegativeX,
         oc::CubeFace::PositiveY,
         oc::CubeFace::NegativeY,
         oc::CubeFace::PositiveZ,
         oc::CubeFace::NegativeZ
       }) {
    for (oc::u32 coordinate : {64u, 128u, 192u}) {
      const oc::TerrainPatchMesh desertMesh = desertTerrain.generateMesh(
        {desertPlanet.terrainSeed, face, 8, coordinate, coordinate},
        5,
        true);
      for (const oc::SurfaceInstance& instance : desertMesh.instances) {
        ++desertInstances;
        assert(instance.type != static_cast<oc::u32>(oc::SurfaceInstanceType::Vegetation));
      }
    }
  }
  assert(desertInstances > 0);

  const oc::CameraBasis basis = oc::makeCameraBasis(0.0, 0.0);
  const oc::PerspectiveProjection projection{1280, 720, 1.0471975512, 0.1};
  const oc::ProjectedPoint3D center = oc::projectCameraRelative({0.0, 0.0, 1000.0}, basis, projection);
  assert(center.visible);
  assert(std::abs(center.x - 640) <= 1);
  assert(std::abs(center.y - 360) <= 1);
  assert(center.pixelsPerMeter > 0.0);

  const oc::ProjectedPoint3D behind = oc::projectCameraRelative({0.0, 0.0, -1000.0}, basis, projection);
  assert(!behind.visible);

  std::cout << "observable core tests passed\n";
  return 0;
}

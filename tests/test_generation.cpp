#include "engine/math/Coordinate.hpp"
#include "engine/math/Units.hpp"
#include "engine/physics/Orbit.hpp"
#include "engine/terrain/PlanetHeightfield.hpp"
#include "engine/terrain/PlanetTerrain.hpp"
#include "engine/universe/GalaxyGenerator.hpp"
#include "engine/universe/StarSystemGenerator.hpp"
#include "engine/universe/UniverseGenerator.hpp"
#include "engine/visual/CameraMath.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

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

  oc::PlanetTerrainGenerator terrain({system.planets.front().radiusMeters, system.planets.front().terrainSeed});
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

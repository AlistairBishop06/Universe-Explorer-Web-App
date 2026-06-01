#include "engine/math/Coordinate.hpp"
#include "engine/math/Units.hpp"
#include "engine/physics/Orbit.hpp"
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
  assert(!system.planets.empty());

  const oc::Vec3d orbitPosition = oc::positionFromOrbitalElements(system.planets.front().orbit, 10'000.0);
  assert(oc::allFinite(orbitPosition));

  oc::PlanetTerrainGenerator terrain({system.planets.front().radiusMeters, system.planets.front().terrainSeed});
  const auto keys = terrain.selectLod(100'000.0);
  assert(keys.size() == 6);
  const oc::TerrainPatch patch = terrain.generatePatch(keys.front(), 4);
  assert(patch.samples.size() == 16);
  assert(std::isfinite(patch.samples.front().heightMeters));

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

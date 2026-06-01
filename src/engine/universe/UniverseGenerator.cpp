#include "engine/universe/UniverseGenerator.hpp"

#include "engine/math/Hash.hpp"
#include "engine/math/Random.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <numbers>
#include <sstream>

namespace oc {
namespace {

std::string galaxyName(u64 id) {
  std::ostringstream stream;
  stream << "OCG-" << std::uppercase << std::hex << std::setw(8) << std::setfill('0') << (id & 0xffffffffull);
  return stream.str();
}

GalaxyType sampleGalaxyType(double p) {
  if (p < 0.62) {
    return GalaxyType::Spiral;
  }
  if (p < 0.88) {
    return GalaxyType::Elliptical;
  }
  return GalaxyType::Irregular;
}

} // namespace

UniverseGenerator::UniverseGenerator(UniverseGenerationParams params)
  : params_(params) {}

GeneratedGalaxy UniverseGenerator::generateGalaxy(u64 galaxyIndex) const {
  SeededRng rng(hashCombine(params_.seed, galaxyIndex));

  GeneratedGalaxy galaxy;
  galaxy.id = hashCombine(params_.seed, galaxyIndex ^ 0x6A1A'0000ull);
  galaxy.seed = hashCombine(galaxy.id, 0x9A1A'5EEDull);
  galaxy.name = galaxyName(galaxy.id);
  galaxy.type = sampleGalaxyType(rng.uniform01());

  if (galaxyIndex == 0) {
    galaxy.positionMeters = {};
    galaxy.type = GalaxyType::Spiral;
    galaxy.radiusMeters = 60'000.0 * units::lightYear;
    galaxy.luminosity = 1.0;
    galaxy.armCount = 4;
    return galaxy;
  }

  const double clusterBias = rng.uniform01() < 0.38 ? 0.42 : 1.0;
  const double radius = params_.radiusMeters * clusterBias * std::cbrt(rng.uniform01());
  const double theta = rng.uniform(0.0, 2.0 * std::numbers::pi);
  const double z = rng.normal(0.0, params_.radiusMeters * 0.18 * clusterBias);
  const double diskWarp = rng.normal(0.0, params_.radiusMeters * 0.05);

  galaxy.positionMeters = {
    radius * std::cos(theta),
    z + diskWarp,
    radius * std::sin(theta)
  };

  switch (galaxy.type) {
  case GalaxyType::Spiral:
    galaxy.radiusMeters = rng.uniform(32'000.0, 95'000.0) * units::lightYear;
    galaxy.armCount = static_cast<u32>(2 + rng.uniformIndex(5));
    galaxy.luminosity = rng.uniform(0.55, 1.8);
    break;
  case GalaxyType::Elliptical:
    galaxy.radiusMeters = rng.uniform(45'000.0, 180'000.0) * units::lightYear;
    galaxy.armCount = 0;
    galaxy.luminosity = rng.uniform(0.8, 4.6);
    break;
  case GalaxyType::Irregular:
    galaxy.radiusMeters = rng.uniform(8'000.0, 42'000.0) * units::lightYear;
    galaxy.armCount = 0;
    galaxy.luminosity = rng.uniform(0.08, 0.7);
    break;
  }

  galaxy.estimatedStarCount = static_cast<u64>(std::clamp(galaxy.luminosity, 0.05, 5.0) * 160'000'000'000.0);
  return galaxy;
}

std::vector<GeneratedGalaxy> UniverseGenerator::generateGalaxyCatalog(u64 startIndex, std::size_t count) const {
  std::vector<GeneratedGalaxy> galaxies;
  galaxies.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    galaxies.push_back(generateGalaxy(startIndex + static_cast<u64>(i)));
  }
  return galaxies;
}

GalaxyParams galaxyParamsFor(const GeneratedGalaxy& galaxy) {
  GalaxyParams params;
  params.seed = galaxy.seed;
  params.type = galaxy.type;
  params.radiusMeters = galaxy.radiusMeters;
  params.diskScaleLengthMeters = std::max(1.0, galaxy.radiusMeters * 0.23);
  params.diskThicknessMeters = std::max(200.0 * units::lightYear, galaxy.radiusMeters * 0.015);
  params.bulgeRadiusMeters = std::max(600.0 * units::lightYear, galaxy.radiusMeters * 0.10);
  params.armCount = galaxy.armCount == 0 ? 1 : galaxy.armCount;
  params.estimatedStarCount = galaxy.estimatedStarCount;
  params.centralBlackHoleMassSolar = std::max(50'000.0, galaxy.luminosity * 4.1e6);

  if (galaxy.type == GalaxyType::Elliptical) {
    params.diskThicknessMeters = galaxy.radiusMeters * 0.38;
    params.bulgeRadiusMeters = galaxy.radiusMeters * 0.42;
    params.armScatterRadians = 2.2;
    params.armTwistRadians = 0.4;
  } else if (galaxy.type == GalaxyType::Irregular) {
    params.diskThicknessMeters = galaxy.radiusMeters * 0.16;
    params.bulgeRadiusMeters = galaxy.radiusMeters * 0.08;
    params.armScatterRadians = 1.1;
    params.armTwistRadians = 1.6;
  }

  return params;
}

const char* galaxyTypeName(GalaxyType value) {
  switch (value) {
  case GalaxyType::Spiral:
    return "Spiral";
  case GalaxyType::Elliptical:
    return "Elliptical";
  case GalaxyType::Irregular:
    return "Irregular";
  }
  return "Unknown";
}

} // namespace oc

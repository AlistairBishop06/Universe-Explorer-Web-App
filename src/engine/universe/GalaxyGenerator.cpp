#include "engine/universe/GalaxyGenerator.hpp"

#include "engine/math/Hash.hpp"
#include "engine/math/Random.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <numbers>
#include <sstream>

namespace oc {
namespace {

double lerp(double lhs, double rhs, double t) {
  return lhs + (rhs - lhs) * t;
}

std::string starName(u64 id) {
  std::ostringstream stream;
  stream << "OCS-" << std::uppercase << std::hex << std::setw(8) << std::setfill('0') << (id & 0xffffffffull);
  return stream.str();
}

StarClass sampleStarClass(double p) {
  if (p < 0.0000003) {
    return StarClass::O;
  }
  if (p < 0.0013) {
    return StarClass::B;
  }
  if (p < 0.0073) {
    return StarClass::A;
  }
  if (p < 0.0373) {
    return StarClass::F;
  }
  if (p < 0.1133) {
    return StarClass::G;
  }
  if (p < 0.2343) {
    return StarClass::K;
  }
  if (p < 0.995) {
    return StarClass::M;
  }
  if (p < 0.9992) {
    return StarClass::WhiteDwarf;
  }
  if (p < 0.99985) {
    return StarClass::NeutronStar;
  }
  return StarClass::BlackHole;
}

void assignStellarProperties(GeneratedStar& star, SeededRng& rng) {
  switch (star.spectralClass) {
  case StarClass::O:
    star.massSolar = rng.uniform(16.0, 60.0);
    star.temperatureKelvin = rng.uniform(30'000.0, 45'000.0);
    break;
  case StarClass::B:
    star.massSolar = rng.uniform(2.1, 16.0);
    star.temperatureKelvin = rng.uniform(10'000.0, 30'000.0);
    break;
  case StarClass::A:
    star.massSolar = rng.uniform(1.4, 2.1);
    star.temperatureKelvin = rng.uniform(7'500.0, 10'000.0);
    break;
  case StarClass::F:
    star.massSolar = rng.uniform(1.04, 1.4);
    star.temperatureKelvin = rng.uniform(6'000.0, 7'500.0);
    break;
  case StarClass::G:
    star.massSolar = rng.uniform(0.8, 1.04);
    star.temperatureKelvin = rng.uniform(5'200.0, 6'000.0);
    break;
  case StarClass::K:
    star.massSolar = rng.uniform(0.45, 0.8);
    star.temperatureKelvin = rng.uniform(3'700.0, 5'200.0);
    break;
  case StarClass::M:
    star.massSolar = rng.uniform(0.08, 0.45);
    star.temperatureKelvin = rng.uniform(2'400.0, 3'700.0);
    break;
  case StarClass::WhiteDwarf:
    star.massSolar = rng.uniform(0.45, 1.35);
    star.temperatureKelvin = rng.uniform(6'000.0, 80'000.0);
    star.radiusSolar = rng.uniform(0.008, 0.02);
    star.luminositySolar = rng.uniform(0.0001, 0.1);
    return;
  case StarClass::NeutronStar:
    star.massSolar = rng.uniform(1.1, 2.3);
    star.temperatureKelvin = rng.uniform(100'000.0, 1'000'000.0);
    star.radiusSolar = 0.00002;
    star.luminositySolar = rng.uniform(0.00001, 0.02);
    return;
  case StarClass::BlackHole:
    star.massSolar = rng.uniform(3.0, 40.0);
    star.temperatureKelvin = 0.0;
    star.radiusSolar = 0.00001;
    star.luminositySolar = 0.0;
    return;
  }

  star.radiusSolar = std::pow(star.massSolar, star.massSolar < 1.0 ? 0.8 : 0.57);
  const double exponent = star.massSolar < 0.43 ? 2.3 : (star.massSolar < 2.0 ? 4.0 : 3.5);
  star.luminositySolar = std::pow(star.massSolar, exponent);
}

} // namespace

const char* starClassName(StarClass value) {
  switch (value) {
  case StarClass::O:
    return "O";
  case StarClass::B:
    return "B";
  case StarClass::A:
    return "A";
  case StarClass::F:
    return "F";
  case StarClass::G:
    return "G";
  case StarClass::K:
    return "K";
  case StarClass::M:
    return "M";
  case StarClass::WhiteDwarf:
    return "WhiteDwarf";
  case StarClass::NeutronStar:
    return "NeutronStar";
  case StarClass::BlackHole:
    return "BlackHole";
  }
  return "Unknown";
}

const char* planetTypeName(PlanetType value) {
  switch (value) {
  case PlanetType::BarrenRock:
    return "BarrenRock";
  case PlanetType::Terrestrial:
    return "Terrestrial";
  case PlanetType::Ocean:
    return "Ocean";
  case PlanetType::Desert:
    return "Desert";
  case PlanetType::Ice:
    return "Ice";
  case PlanetType::GasGiant:
    return "GasGiant";
  case PlanetType::IceGiant:
    return "IceGiant";
  case PlanetType::Lava:
    return "Lava";
  case PlanetType::Dwarf:
    return "Dwarf";
  case PlanetType::Artificial:
    return "Artificial";
  }
  return "Unknown";
}

GalaxyGenerator::GalaxyGenerator(GalaxyParams params)
  : params_(params) {
  params_.armCount = std::max<u32>(1, params_.armCount);
}

GeneratedStar GalaxyGenerator::generateStar(u64 starIndex) const {
  SeededRng rng(hashCombine(params_.seed, starIndex));
  GeneratedStar star;
  star.id = hashCombine(params_.seed, starIndex);
  star.systemSeed = hashCombine(star.id, 0xA57A11A5C05A105ull);
  star.name = starName(star.id);
  star.spectralClass = sampleStarClass(rng.uniform01());

  const bool inBulge = rng.uniform01() < 0.16;
  double radius = 0.0;
  double theta = 0.0;
  double z = 0.0;

  if (inBulge) {
    radius = params_.bulgeRadiusMeters * std::cbrt(rng.uniform01());
    theta = rng.uniform(0.0, 2.0 * std::numbers::pi);
    z = rng.normal(0.0, params_.bulgeRadiusMeters * 0.22);
  } else {
    const double exponential = -params_.diskScaleLengthMeters * std::log(std::max(1.0e-6, 1.0 - rng.uniform01() * 0.995));
    radius = std::clamp(exponential, params_.bulgeRadiusMeters * 0.15, params_.radiusMeters);

    const u32 arm = static_cast<u32>(starIndex % params_.armCount);
    const double armBase = (2.0 * std::numbers::pi * static_cast<double>(arm)) / static_cast<double>(params_.armCount);
    const double normalizedRadius = radius / params_.radiusMeters;
    theta = armBase + normalizedRadius * params_.armTwistRadians + rng.normal(0.0, params_.armScatterRadians);
    z = rng.normal(0.0, params_.diskThicknessMeters);
  }

  star.positionInGalaxyMeters = {
    radius * std::cos(theta),
    z,
    radius * std::sin(theta)
  };

  assignStellarProperties(star, rng);
  star.ageGyr = rng.uniform(0.02, star.massSolar > 2.0 ? 1.0 : 12.5);
  star.metallicity = std::clamp(rng.normal(-0.05, 0.24), -1.5, 0.7);
  return star;
}

std::vector<GeneratedStar> GalaxyGenerator::generateCatalogWindow(u64 startIndex, std::size_t count) const {
  std::vector<GeneratedStar> stars;
  stars.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    stars.push_back(generateStar(startIndex + static_cast<u64>(i)));
  }
  return stars;
}

} // namespace oc


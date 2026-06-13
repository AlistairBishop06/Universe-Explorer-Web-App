#include "engine/universe/StarSystemGenerator.hpp"

#include "engine/math/Hash.hpp"
#include "engine/math/Random.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <sstream>

namespace oc {
namespace {

PlanetType choosePlanetType(double orbitAu, double massEarth, double temperatureKelvin, SeededRng& rng) {
  if (massEarth > 35.0) {
    return orbitAu > 3.0 ? PlanetType::IceGiant : PlanetType::GasGiant;
  }
  if (temperatureKelvin > 850.0) {
    return PlanetType::Lava;
  }
  if (temperatureKelvin < 170.0) {
    return massEarth < 0.15 ? PlanetType::Dwarf : PlanetType::Ice;
  }
  if (temperatureKelvin > 330.0) {
    return rng.uniform01() < 0.6 ? PlanetType::Desert : PlanetType::BarrenRock;
  }
  if (temperatureKelvin > 240.0 && temperatureKelvin < 310.0 && massEarth > 0.35 && massEarth < 6.0) {
    return rng.uniform01() < 0.35 ? PlanetType::Ocean : PlanetType::Terrestrial;
  }
  return massEarth < 0.2 ? PlanetType::Dwarf : PlanetType::BarrenRock;
}

std::string planetName(const std::string& starName, std::size_t index) {
  std::ostringstream stream;
  stream << starName << '-' << static_cast<char>('b' + static_cast<int>(index));
  return stream.str();
}

double hydrosphereFor(PlanetType type, SeededRng& rng) {
  switch (type) {
  case PlanetType::Ocean:
    return rng.uniform(0.65, 0.98);
  case PlanetType::Terrestrial:
    return rng.uniform(0.05, 0.72);
  case PlanetType::Ice:
    return rng.uniform(0.1, 0.45);
  default:
    return 0.0;
  }
}

double atmosphereDensityFor(PlanetType type, double massEarth, SeededRng& rng) {
  switch (type) {
  case PlanetType::GasGiant:
  case PlanetType::IceGiant:
    return rng.uniform(30.0, 900.0);
  case PlanetType::Ocean:
  case PlanetType::Terrestrial:
    return std::clamp(rng.uniform(0.15, 4.0) * massEarth, 0.02, 12.0);
  case PlanetType::Desert:
    return rng.uniform(0.01, 2.0);
  case PlanetType::Ice:
    return rng.uniform(0.001, 0.5);
  default:
    return rng.uniform(0.0, 0.05);
  }
}

double silicateFractionFor(PlanetType type, SeededRng& rng) {
  switch (type) {
  case PlanetType::Terrestrial:
  case PlanetType::Desert:
  case PlanetType::BarrenRock:
  case PlanetType::Lava:
    return rng.uniform(0.58, 0.92);
  case PlanetType::Ocean:
    return rng.uniform(0.48, 0.82);
  case PlanetType::Ice:
  case PlanetType::Dwarf:
    return rng.uniform(0.18, 0.62);
  case PlanetType::Artificial:
    return rng.uniform(0.35, 0.75);
  case PlanetType::GasGiant:
  case PlanetType::IceGiant:
    return 0.0;
  }
  return 0.5;
}

double iceFractionFor(PlanetType type, double temperatureKelvin, double hydrosphere, SeededRng& rng) {
  if (type == PlanetType::Ice) {
    return rng.uniform(0.55, 0.95);
  }
  if (type == PlanetType::IceGiant) {
    return rng.uniform(0.35, 0.75);
  }
  const double freezeFactor = std::clamp((273.0 - temperatureKelvin) / 100.0, 0.0, 1.0);
  return std::clamp(hydrosphere * freezeFactor * rng.uniform(0.7, 1.15), 0.0, 0.9);
}

double precipitationFor(
  PlanetType type,
  double temperatureKelvin,
  double hydrosphere,
  double atmosphereDensity,
  SeededRng& rng) {
  if (type == PlanetType::GasGiant || type == PlanetType::IceGiant || hydrosphere <= 0.0) {
    return 0.0;
  }

  const double liquidWaterFactor = std::exp(-std::pow((temperatureKelvin - 286.0) / 68.0, 2.0));
  const double atmosphereFactor = std::clamp(atmosphereDensity / 1.2, 0.0, 2.5);
  const double climateVariation = rng.uniform(0.45, 1.65);
  return std::clamp(hydrosphere * liquidWaterFactor * atmosphereFactor * climateVariation * 2.4, 0.0, 8.0);
}

} // namespace

StarSystemGenerator::StarSystemGenerator(u64 universeSeed)
  : universeSeed_(universeSeed) {}

StarSystem StarSystemGenerator::generate(const GeneratedStar& primary) const {
  SeededRng rng(hashCombine(universeSeed_, primary.systemSeed));

  StarSystem system;
  system.id = primary.id;
  system.seed = primary.systemSeed;
  system.name = primary.name;
  system.primary = primary;
  system.barycenter = UniversalPosition::origin();

  const u64 planetCount = 2 + rng.uniformIndex(10);
  double orbitAu = rng.uniform(0.05, 0.18) * std::sqrt(std::max(primary.luminositySolar, 0.02));
  const double centralMu = units::gravitationalConstant * primary.massSolar * units::solarMassKg;

  system.planets.reserve(static_cast<std::size_t>(planetCount));
  for (u64 i = 0; i < planetCount; ++i) {
    orbitAu *= rng.uniform(1.45, 2.05);
    const double temperature = 278.0 * std::pow(std::max(primary.luminositySolar, 0.0001), 0.25) / std::sqrt(std::max(orbitAu, 0.01));
    const double massEarth = std::exp(rng.uniform(std::log(0.03), std::log(180.0)));
    PlanetType type = choosePlanetType(orbitAu, massEarth, temperature, rng);

    double radiusEarth = std::pow(massEarth, type == PlanetType::GasGiant || type == PlanetType::IceGiant ? 0.35 : 0.28);
    if (type == PlanetType::GasGiant) {
      radiusEarth = rng.uniform(7.5, 13.0);
    } else if (type == PlanetType::IceGiant) {
      radiusEarth = rng.uniform(3.0, 6.5);
    }

    PlanetDescription planet;
    planet.id = hashCombine(primary.systemSeed, i);
    planet.name = planetName(primary.name, static_cast<std::size_t>(i));
    planet.type = type;
    planet.massKg = massEarth * units::earthMassKg;
    planet.radiusMeters = radiusEarth * units::earthRadiusMeters;
    planet.meanSurfaceTemperatureKelvin = temperature;
    planet.hydrosphereFraction = hydrosphereFor(type, rng);
    planet.atmosphereSurfaceDensity = atmosphereDensityFor(type, massEarth, rng);
    planet.precipitationMetersPerYear = precipitationFor(
      type,
      temperature,
      planet.hydrosphereFraction,
      planet.atmosphereSurfaceDensity,
      rng);
    planet.crustSilicateFraction = silicateFractionFor(type, rng);
    planet.surfaceIceFraction = iceFractionFor(type, temperature, planet.hydrosphereFraction, rng);
    planet.terrainSeed = hashCombine(planet.id, 0x7E44A11ull);
    planet.orbit = {
      orbitAu * units::astronomicalUnit,
      rng.uniform(0.0, 0.16),
      rng.uniform(0.0, 0.05),
      rng.uniform(0.0, 2.0 * std::numbers::pi),
      rng.uniform(0.0, 2.0 * std::numbers::pi),
      rng.uniform(0.0, 2.0 * std::numbers::pi),
      0.0,
      centralMu
    };

    system.planets.push_back(planet);
  }

  return system;
}

} // namespace oc

#pragma once

#include "engine/universe/CelestialTypes.hpp"

#include <vector>

namespace oc {

struct UniverseGenerationParams {
  u64 seed{0xC05A105ull};
  double radiusMeters{72'000'000.0 * units::lightYear};
};

class UniverseGenerator {
public:
  explicit UniverseGenerator(UniverseGenerationParams params);

  GeneratedGalaxy generateGalaxy(u64 galaxyIndex) const;
  std::vector<GeneratedGalaxy> generateGalaxyCatalog(u64 startIndex, std::size_t count) const;

private:
  UniverseGenerationParams params_;
};

GalaxyParams galaxyParamsFor(const GeneratedGalaxy& galaxy);

} // namespace oc


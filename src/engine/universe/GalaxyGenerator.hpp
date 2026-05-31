#pragma once

#include "engine/universe/CelestialTypes.hpp"

#include <vector>

namespace oc {

class GalaxyGenerator {
public:
  explicit GalaxyGenerator(GalaxyParams params);

  const GalaxyParams& params() const {
    return params_;
  }

  GeneratedStar generateStar(u64 starIndex) const;
  std::vector<GeneratedStar> generateCatalogWindow(u64 startIndex, std::size_t count) const;

private:
  GalaxyParams params_;
};

} // namespace oc


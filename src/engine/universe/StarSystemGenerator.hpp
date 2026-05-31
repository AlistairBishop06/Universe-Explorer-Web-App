#pragma once

#include "engine/universe/CelestialTypes.hpp"

namespace oc {

class StarSystemGenerator {
public:
  explicit StarSystemGenerator(u64 universeSeed);

  StarSystem generate(const GeneratedStar& primary) const;

private:
  u64 universeSeed_{};
};

} // namespace oc


#pragma once

#include "engine/math/Coordinate.hpp"
#include "engine/math/Vec3.hpp"

#include <string>

namespace oc::ecs {

struct NameComponent {
  std::string name;
};

struct TransformComponent {
  UniversalPosition position{};
  Vec3d velocityMetersPerSecond{};
};

struct RenderProxyComponent {
  double boundingRadiusMeters{};
  u64 rendererResourceId{};
};

struct GenerationSeedComponent {
  u64 seed{};
};

} // namespace oc::ecs


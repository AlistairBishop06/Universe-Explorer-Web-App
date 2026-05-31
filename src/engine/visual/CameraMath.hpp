#pragma once

#include "engine/core/Types.hpp"
#include "engine/math/Vec3.hpp"

namespace oc {

struct CameraBasis {
  Vec3d forward{};
  Vec3d right{};
  Vec3d up{};
};

struct PerspectiveProjection {
  u32 width{};
  u32 height{};
  double verticalFovRadians{1.0471975512};
  double nearPlaneMeters{0.1};
};

struct ProjectedPoint3D {
  bool visible{};
  int x{};
  int y{};
  double depthMeters{};
  double pixelsPerMeter{};
};

CameraBasis makeCameraBasis(double yawRadians, double pitchRadians);
ProjectedPoint3D projectCameraRelative(const Vec3d& relativeMeters, const CameraBasis& basis, const PerspectiveProjection& projection);

} // namespace oc


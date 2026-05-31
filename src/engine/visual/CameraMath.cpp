#include "engine/visual/CameraMath.hpp"

#include <algorithm>
#include <cmath>

namespace oc {

CameraBasis makeCameraBasis(double yawRadians, double pitchRadians) {
  const double cosPitch = std::cos(pitchRadians);
  const Vec3d forward{
    cosPitch * std::sin(yawRadians),
    std::sin(pitchRadians),
    cosPitch * std::cos(yawRadians)
  };

  const Vec3d worldUp{0.0, 1.0, 0.0};
  Vec3d right = normalized(cross(worldUp, forward));
  if (right.lengthSquared() <= 1.0e-12) {
    right = {1.0, 0.0, 0.0};
  }

  const Vec3d up = normalized(cross(forward, right));
  return {normalized(forward), right, up};
}

ProjectedPoint3D projectCameraRelative(const Vec3d& relativeMeters, const CameraBasis& basis, const PerspectiveProjection& projection) {
  const double cameraX = dot(relativeMeters, basis.right);
  const double cameraY = dot(relativeMeters, basis.up);
  const double cameraZ = dot(relativeMeters, basis.forward);

  if (cameraZ <= projection.nearPlaneMeters || projection.width == 0 || projection.height == 0) {
    return {};
  }

  const double focalPixels = (static_cast<double>(projection.height) * 0.5) /
    std::tan(std::max(0.01, projection.verticalFovRadians) * 0.5);
  const double sx = static_cast<double>(projection.width) * 0.5 + (cameraX / cameraZ) * focalPixels;
  const double sy = static_cast<double>(projection.height) * 0.5 - (cameraY / cameraZ) * focalPixels;

  const int margin = 4096;
  const bool visible =
    sx >= -margin &&
    sy >= -margin &&
    sx < static_cast<double>(projection.width + margin) &&
    sy < static_cast<double>(projection.height + margin);

  return {
    visible,
    static_cast<int>(std::lround(sx)),
    static_cast<int>(std::lround(sy)),
    cameraZ,
    focalPixels / cameraZ
  };
}

} // namespace oc


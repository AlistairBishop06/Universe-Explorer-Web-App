#include "engine/camera/ScaleCamera.hpp"

#include <algorithm>

namespace oc {

ScaleCamera::ScaleCamera(UniversalPosition position)
  : position_(position) {}

void ScaleCamera::setPosition(UniversalPosition position, const CoordinateSystem& coordinates) {
  position_ = coordinates.normalize(position);
}

void ScaleCamera::setVelocity(Vec3d velocityMetersPerSecond) {
  velocityMetersPerSecond_ = velocityMetersPerSecond;
}

void ScaleCamera::update(double deltaSeconds, const CameraInput& input, const CoordinateSystem& coordinates) {
  if (deltaSeconds <= 0.0) {
    return;
  }

  const double speedScale = std::max(0.001, input.speedScale);
  velocityMetersPerSecond_ += input.localAcceleration * (baseAccelerationMetersPerSecond2_ * speedScale * deltaSeconds);

  if (input.brake) {
    const double damping = std::clamp(1.0 - 8.0 * deltaSeconds, 0.0, 1.0);
    velocityMetersPerSecond_ *= damping;
  }

  position_ = coordinates.translated(position_, velocityMetersPerSecond_ * deltaSeconds);
}

} // namespace oc


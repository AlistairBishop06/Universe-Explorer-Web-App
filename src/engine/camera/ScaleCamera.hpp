#pragma once

#include "engine/math/Coordinate.hpp"
#include "engine/math/Vec3.hpp"

namespace oc {

struct CameraInput {
  Vec3d localAcceleration{};
  double speedScale{1.0};
  bool brake{false};
};

class ScaleCamera {
public:
  explicit ScaleCamera(UniversalPosition position = UniversalPosition::origin());

  const UniversalPosition& position() const {
    return position_;
  }

  const Vec3d& velocityMetersPerSecond() const {
    return velocityMetersPerSecond_;
  }

  void setPosition(UniversalPosition position, const CoordinateSystem& coordinates);
  void setVelocity(Vec3d velocityMetersPerSecond);
  void update(double deltaSeconds, const CameraInput& input, const CoordinateSystem& coordinates);

private:
  UniversalPosition position_{};
  Vec3d velocityMetersPerSecond_{};
  double baseAccelerationMetersPerSecond2_{30.0};
};

} // namespace oc


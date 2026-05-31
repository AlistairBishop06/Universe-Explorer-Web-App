#pragma once

#include "engine/core/Types.hpp"
#include "engine/math/Hash.hpp"
#include "engine/math/Vec3.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace oc {

class SeededRng {
public:
  explicit SeededRng(u64 seed) : state_(seed) {}

  u64 nextU64() {
    state_ += 0x9E3779B97F4A7C15ull;
    return splitmix64(state_);
  }

  double uniform01() {
    return unitDoubleFromHash(nextU64());
  }

  double uniform(double minValue, double maxValue) {
    return minValue + (maxValue - minValue) * uniform01();
  }

  u64 uniformIndex(u64 exclusiveMax) {
    if (exclusiveMax == 0) {
      return 0;
    }
    return nextU64() % exclusiveMax;
  }

  double normal(double mean, double standardDeviation) {
    const double u1 = std::max(uniform01(), 1.0e-12);
    const double u2 = uniform01();
    const double radius = std::sqrt(-2.0 * std::log(u1));
    const double theta = 2.0 * std::numbers::pi * u2;
    return mean + standardDeviation * radius * std::cos(theta);
  }

  Vec3d unitVector() {
    const double z = uniform(-1.0, 1.0);
    const double theta = uniform(0.0, 2.0 * std::numbers::pi);
    const double radius = std::sqrt(std::max(0.0, 1.0 - z * z));
    return {radius * std::cos(theta), radius * std::sin(theta), z};
  }

private:
  u64 state_{};
};

} // namespace oc


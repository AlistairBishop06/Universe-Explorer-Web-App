#pragma once

#include "engine/core/Types.hpp"
#include "engine/math/Vec3.hpp"

namespace oc {

double valueNoise3D(const Vec3d& position, u64 seed);
double fbmNoise3D(const Vec3d& position, u64 seed, int octaves, double lacunarity, double gain);

} // namespace oc


#include "engine/math/Noise.hpp"

#include "engine/math/Hash.hpp"

#include <cmath>

namespace oc {
namespace {

double smooth(double value) {
  return value * value * value * (value * (value * 6.0 - 15.0) + 10.0);
}

double lerp(double lhs, double rhs, double t) {
  return lhs + (rhs - lhs) * t;
}

double lattice(i64 x, i64 y, i64 z, u64 seed) {
  return unitDoubleFromHash(hashInts(seed, x, y, z)) * 2.0 - 1.0;
}

} // namespace

double valueNoise3D(const Vec3d& position, u64 seed) {
  const auto ix = static_cast<i64>(std::floor(position.x));
  const auto iy = static_cast<i64>(std::floor(position.y));
  const auto iz = static_cast<i64>(std::floor(position.z));

  const double fx = position.x - static_cast<double>(ix);
  const double fy = position.y - static_cast<double>(iy);
  const double fz = position.z - static_cast<double>(iz);

  const double sx = smooth(fx);
  const double sy = smooth(fy);
  const double sz = smooth(fz);

  const double c000 = lattice(ix, iy, iz, seed);
  const double c100 = lattice(ix + 1, iy, iz, seed);
  const double c010 = lattice(ix, iy + 1, iz, seed);
  const double c110 = lattice(ix + 1, iy + 1, iz, seed);
  const double c001 = lattice(ix, iy, iz + 1, seed);
  const double c101 = lattice(ix + 1, iy, iz + 1, seed);
  const double c011 = lattice(ix, iy + 1, iz + 1, seed);
  const double c111 = lattice(ix + 1, iy + 1, iz + 1, seed);

  const double x00 = lerp(c000, c100, sx);
  const double x10 = lerp(c010, c110, sx);
  const double x01 = lerp(c001, c101, sx);
  const double x11 = lerp(c011, c111, sx);
  const double y0 = lerp(x00, x10, sy);
  const double y1 = lerp(x01, x11, sy);
  return lerp(y0, y1, sz);
}

double fbmNoise3D(const Vec3d& position, u64 seed, int octaves, double lacunarity, double gain) {
  double amplitude = 0.5;
  double frequency = 1.0;
  double sum = 0.0;
  double normalizer = 0.0;

  for (int octave = 0; octave < octaves; ++octave) {
    sum += amplitude * valueNoise3D(position * frequency, hashCombine(seed, static_cast<u64>(octave)));
    normalizer += amplitude;
    frequency *= lacunarity;
    amplitude *= gain;
  }

  return normalizer > 0.0 ? sum / normalizer : 0.0;
}

} // namespace oc


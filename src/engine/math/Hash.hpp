#pragma once

#include "engine/core/Types.hpp"

#include <limits>

namespace oc {

inline u64 splitmix64(u64 value) {
  value += 0x9E3779B97F4A7C15ull;
  value = (value ^ (value >> 30u)) * 0xBF58476D1CE4E5B9ull;
  value = (value ^ (value >> 27u)) * 0x94D049BB133111EBull;
  return value ^ (value >> 31u);
}

inline u64 hashCombine(u64 seed, u64 value) {
  return splitmix64(seed ^ (value + 0x9E3779B97F4A7C15ull + (seed << 6u) + (seed >> 2u)));
}

inline u64 hashInts(u64 seed, i64 x, i64 y, i64 z) {
  u64 hash = hashCombine(seed, static_cast<u64>(x));
  hash = hashCombine(hash, static_cast<u64>(y));
  return hashCombine(hash, static_cast<u64>(z));
}

inline double unitDoubleFromHash(u64 value) {
  constexpr double denominator = static_cast<double>(1ull << 53u);
  return static_cast<double>(value >> 11u) / denominator;
}

} // namespace oc


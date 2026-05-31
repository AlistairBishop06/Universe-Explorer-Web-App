#pragma once

#include <cmath>
#include <ostream>

namespace oc {

template <typename T>
struct Vec3 {
  T x{};
  T y{};
  T z{};

  constexpr Vec3() = default;
  constexpr Vec3(T xIn, T yIn, T zIn) : x(xIn), y(yIn), z(zIn) {}

  constexpr Vec3 operator+(const Vec3& rhs) const {
    return {x + rhs.x, y + rhs.y, z + rhs.z};
  }

  constexpr Vec3 operator-(const Vec3& rhs) const {
    return {x - rhs.x, y - rhs.y, z - rhs.z};
  }

  constexpr Vec3 operator-() const {
    return {-x, -y, -z};
  }

  constexpr Vec3 operator*(T scalar) const {
    return {x * scalar, y * scalar, z * scalar};
  }

  constexpr Vec3 operator/(T scalar) const {
    return {x / scalar, y / scalar, z / scalar};
  }

  constexpr Vec3& operator+=(const Vec3& rhs) {
    x += rhs.x;
    y += rhs.y;
    z += rhs.z;
    return *this;
  }

  constexpr Vec3& operator-=(const Vec3& rhs) {
    x -= rhs.x;
    y -= rhs.y;
    z -= rhs.z;
    return *this;
  }

  constexpr Vec3& operator*=(T scalar) {
    x *= scalar;
    y *= scalar;
    z *= scalar;
    return *this;
  }

  constexpr T lengthSquared() const {
    return x * x + y * y + z * z;
  }

  double length() const {
    return std::sqrt(static_cast<double>(lengthSquared()));
  }
};

template <typename T>
constexpr Vec3<T> operator*(T scalar, const Vec3<T>& value) {
  return value * scalar;
}

template <typename T>
constexpr T dot(const Vec3<T>& lhs, const Vec3<T>& rhs) {
  return lhs.x * rhs.x + lhs.y * rhs.y + lhs.z * rhs.z;
}

template <typename T>
constexpr Vec3<T> cross(const Vec3<T>& lhs, const Vec3<T>& rhs) {
  return {
    lhs.y * rhs.z - lhs.z * rhs.y,
    lhs.z * rhs.x - lhs.x * rhs.z,
    lhs.x * rhs.y - lhs.y * rhs.x
  };
}

template <typename T>
Vec3<T> normalized(const Vec3<T>& value) {
  const double len = value.length();
  if (len <= 0.0) {
    return {};
  }
  return value / static_cast<T>(len);
}

using Vec3d = Vec3<double>;
using Vec3f = Vec3<float>;

inline bool allFinite(const Vec3d& value) {
  return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

inline Vec3f toVec3f(const Vec3d& value) {
  return {
    static_cast<float>(value.x),
    static_cast<float>(value.y),
    static_cast<float>(value.z)
  };
}

template <typename T>
std::ostream& operator<<(std::ostream& out, const Vec3<T>& value) {
  out << '(' << value.x << ", " << value.y << ", " << value.z << ')';
  return out;
}

} // namespace oc


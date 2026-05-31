#pragma once

#include "engine/core/Types.hpp"
#include "engine/math/Units.hpp"
#include "engine/math/Vec3.hpp"

#include <array>
#include <ostream>

namespace oc {

enum class ReferenceFrameKind {
  Universe,
  Supercluster,
  Galaxy,
  StarSystem,
  BodyOrbit,
  BodyFixed,
  SurfacePatch,
  InteriorCell
};

struct FrameId {
  u64 value{};
};

struct SectorCoord {
  i64 x{};
  i64 y{};
  i64 z{};

  constexpr bool operator==(const SectorCoord& rhs) const = default;
};

struct UniversalPosition {
  SectorCoord sector{};
  Vec3d localMeters{};

  static UniversalPosition origin() {
    return {};
  }
};

struct HierarchicalLocation {
  ReferenceFrameKind frameKind{ReferenceFrameKind::Universe};
  FrameId frame{};
  UniversalPosition position{};
};

class CoordinateSystem {
public:
  explicit CoordinateSystem(double sectorSizeMeters = units::lightYear);

  double sectorSizeMeters() const {
    return sectorSizeMeters_;
  }

  UniversalPosition normalize(UniversalPosition position) const;
  UniversalPosition translated(UniversalPosition position, const Vec3d& deltaMeters) const;
  Vec3d cameraRelativeMeters(const UniversalPosition& target, const UniversalPosition& observer) const;
  bool isWithinRenderRadius(const UniversalPosition& target, const UniversalPosition& observer, double radiusMeters) const;

private:
  double sectorSizeMeters_{units::lightYear};
};

std::ostream& operator<<(std::ostream& out, const SectorCoord& sector);
std::ostream& operator<<(std::ostream& out, const UniversalPosition& position);

} // namespace oc


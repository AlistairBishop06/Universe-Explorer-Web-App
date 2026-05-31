#include "engine/math/Coordinate.hpp"

#include <cmath>

namespace oc {
namespace {

void normalizeAxis(i64& sector, double& local, double sectorSizeMeters) {
  const double halfExtent = sectorSizeMeters * 0.5;
  if (local >= halfExtent || local < -halfExtent) {
    const double sectorDeltaDouble = std::floor((local + halfExtent) / sectorSizeMeters);
    const auto sectorDelta = static_cast<i64>(sectorDeltaDouble);
    sector += sectorDelta;
    local -= static_cast<double>(sectorDelta) * sectorSizeMeters;
  }
}

} // namespace

CoordinateSystem::CoordinateSystem(double sectorSizeMeters)
  : sectorSizeMeters_(sectorSizeMeters) {}

UniversalPosition CoordinateSystem::normalize(UniversalPosition position) const {
  normalizeAxis(position.sector.x, position.localMeters.x, sectorSizeMeters_);
  normalizeAxis(position.sector.y, position.localMeters.y, sectorSizeMeters_);
  normalizeAxis(position.sector.z, position.localMeters.z, sectorSizeMeters_);
  return position;
}

UniversalPosition CoordinateSystem::translated(UniversalPosition position, const Vec3d& deltaMeters) const {
  position.localMeters += deltaMeters;
  return normalize(position);
}

Vec3d CoordinateSystem::cameraRelativeMeters(const UniversalPosition& target, const UniversalPosition& observer) const {
  const long double dxSector = static_cast<long double>(target.sector.x) - static_cast<long double>(observer.sector.x);
  const long double dySector = static_cast<long double>(target.sector.y) - static_cast<long double>(observer.sector.y);
  const long double dzSector = static_cast<long double>(target.sector.z) - static_cast<long double>(observer.sector.z);

  return {
    static_cast<double>(dxSector * sectorSizeMeters_ + (target.localMeters.x - observer.localMeters.x)),
    static_cast<double>(dySector * sectorSizeMeters_ + (target.localMeters.y - observer.localMeters.y)),
    static_cast<double>(dzSector * sectorSizeMeters_ + (target.localMeters.z - observer.localMeters.z))
  };
}

bool CoordinateSystem::isWithinRenderRadius(const UniversalPosition& target, const UniversalPosition& observer, double radiusMeters) const {
  const Vec3d relative = cameraRelativeMeters(target, observer);
  return relative.lengthSquared() <= radiusMeters * radiusMeters;
}

std::ostream& operator<<(std::ostream& out, const SectorCoord& sector) {
  out << '[' << sector.x << ", " << sector.y << ", " << sector.z << ']';
  return out;
}

std::ostream& operator<<(std::ostream& out, const UniversalPosition& position) {
  out << "{sector=" << position.sector << ", local=" << position.localMeters << '}';
  return out;
}

} // namespace oc


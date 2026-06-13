#include "engine/visual/SurfaceExplorerRenderer.hpp"

#include "engine/math/Hash.hpp"
#include "engine/math/Noise.hpp"
#include "engine/terrain/PlanetHeightfield.hpp"

#include <algorithm>
#include <cmath>
#include <thread>
#include <vector>

namespace oc {
namespace {

u8 channel(double value) {
  return static_cast<u8>(std::clamp(std::lround(value), 0l, 255l));
}

u32 rgb(u8 r, u8 g, u8 b) {
  return (static_cast<u32>(r) << 16u) | (static_cast<u32>(g) << 8u) | static_cast<u32>(b);
}

u32 lerpRgb(u32 a, u32 b, double t) {
  t = std::clamp(t, 0.0, 1.0);
  return rgb(
    channel((1.0 - t) * static_cast<double>((a >> 16u) & 0xffu) + t * static_cast<double>((b >> 16u) & 0xffu)),
    channel((1.0 - t) * static_cast<double>((a >> 8u) & 0xffu) + t * static_cast<double>((b >> 8u) & 0xffu)),
    channel((1.0 - t) * static_cast<double>(a & 0xffu) + t * static_cast<double>(b & 0xffu)));
}

u32 scaleRgb(u32 color, double scale) {
  return rgb(
    channel(static_cast<double>((color >> 16u) & 0xffu) * scale),
    channel(static_cast<double>((color >> 8u) & 0xffu) * scale),
    channel(static_cast<double>(color & 0xffu) * scale));
}

Vec3d viewDirection(const CameraBasis& basis, double screenX, double screenY, double tanHalfFov, double aspect) {
  return normalized(
    basis.forward +
    basis.right * (screenX * aspect * tanHalfFov) +
    basis.up * (screenY * tanHalfFov));
}

bool raySphere(const Vec3d& origin, const Vec3d& direction, const Vec3d& center, double radius, double& outNear, double& outFar) {
  const Vec3d oc = origin - center;
  const double b = dot(oc, direction);
  const double c = dot(oc, oc) - radius * radius;
  const double discriminant = b * b - c;
  if (discriminant < 0.0) {
    return false;
  }

  const double sqrtDisc = std::sqrt(discriminant);
  outNear = -b - sqrtDisc;
  outFar = -b + sqrtDisc;
  return outFar > 0.0;
}

double planetSurfaceRadius(const PlanetDescription& planet, const Vec3d& unit) {
  return planet.radiusMeters + planetHeightMeters(unit, planet);
}

u32 starColor(StarClass starClass) {
  switch (starClass) {
  case StarClass::O:
    return 0x9fc5ffu;
  case StarClass::B:
    return 0xb8d4ffu;
  case StarClass::A:
    return 0xd8e6ffu;
  case StarClass::F:
    return 0xfff1c1u;
  case StarClass::G:
    return 0xffdd82u;
  case StarClass::K:
    return 0xffa65au;
  case StarClass::M:
    return 0xff6d5au;
  case StarClass::WhiteDwarf:
    return 0xd9f1ffu;
  case StarClass::NeutronStar:
    return 0x92fff4u;
  case StarClass::BlackHole:
    return 0x7f5cffu;
  }
  return 0xffffffu;
}

u32 terrainAlbedo(const PlanetDescription& planet, const PlanetHeightSample& sample, double slope) {
  switch (planet.type) {
  case PlanetType::Ocean:
    return sample.heightMeters < -80.0 ? 0x1f4f7au : 0x3f8f5cu;
  case PlanetType::Desert:
    return lerpRgb(0xc9a066u, 0x8f6d43u, slope);
  case PlanetType::Ice:
    return lerpRgb(0xd8eef8u, 0x9ab6c8u, slope * 0.6);
  case PlanetType::Lava:
    return lerpRgb(0x4a1f18u, 0xff5a2eu, std::clamp(sample.temperatureKelvin / 900.0, 0.0, 1.0));
  case PlanetType::Terrestrial:
    return lerpRgb(0x2f6d3du, 0x5f9a4au, sample.moisture * 0.7 + 0.15);
  case PlanetType::GasGiant:
  case PlanetType::IceGiant: {
    const double band = std::sin(sample.heightMeters * 0.0025);
    return lerpRgb(0xc49a62u, 0xe8dcc0u, 0.5 + band * 0.5);
  }
  default:
    return lerpRgb(0x5a5752u, 0x8a857du, slope);
  }
}

struct HitResult {
  bool hit{};
  double distance{};
  Vec3d position{};
  Vec3d normal{};
  PlanetHeightSample sample{};
};

HitResult traceTerrain(
  const PlanetDescription& planet,
  const Vec3d& origin,
  const Vec3d& direction,
  const Vec3d& planetCenter,
  double maxDistance,
  double altitudeMeters,
  double atmosphereHeightMeters) {
  HitResult result{};

  const double maxTerrain = planetHasSolidTerrain(planet.type) ? 12'000.0 : 2'500.0;
  double nearT = 0.0;
  double farT = 0.0;
  if (!raySphere(origin, direction, planetCenter, planet.radiusMeters + maxTerrain + 500.0, nearT, farT)) {
    return result;
  }

  if (farT < 0.0) {
    return result;
  }
  nearT = std::max(0.001, nearT);
  farT = std::min(farT, maxDistance);
  if (nearT >= farT) {
    return result;
  }

  double t = nearT;
  double lastOutsideT = nearT;
  bool wasOutside = true;

  const double detailBlend = std::clamp(1.0 - altitudeMeters / std::max(1.0, atmosphereHeightMeters * 0.65), 0.0, 1.0);
  const int maxSteps = planetHasSolidTerrain(planet.type)
    ? static_cast<int>(std::lround(24.0 + detailBlend * 32.0))
    : 24;
  const int refineIterations = static_cast<int>(std::lround(6.0 + detailBlend * 4.0));
  for (int step = 0; step < maxSteps && t < farT; ++step) {
    const Vec3d position = origin + direction * t;
    const Vec3d local = position - planetCenter;
    const double distanceFromCenter = local.length();
    if (distanceFromCenter <= 1.0e-6) {
      t += 250.0;
      continue;
    }

    const Vec3d unit = local / distanceFromCenter;
    const double surfaceRadius = planetSurfaceRadius(planet, unit);
    const bool outside = distanceFromCenter > surfaceRadius;

    if (outside) {
      lastOutsideT = t;
      wasOutside = true;
      const double gap = distanceFromCenter - surfaceRadius;
      t += std::clamp(gap * 0.35, 80.0, 12'000.0);
      continue;
    }

    if (wasOutside) {
      double low = lastOutsideT;
      double high = t;
      for (int refine = 0; refine < refineIterations; ++refine) {
        const double mid = 0.5 * (low + high);
        const Vec3d midPos = origin + direction * mid;
        const Vec3d midLocal = midPos - planetCenter;
        const double midDistance = midLocal.length();
        const Vec3d midUnit = midLocal / std::max(1.0e-6, midDistance);
        const double midRadius = planetSurfaceRadius(planet, midUnit);
        if (midDistance > midRadius) {
          low = mid;
        } else {
          high = mid;
        }
      }

      result.hit = true;
      result.distance = high;
      result.position = origin + direction * high;
      const Vec3d hitLocal = result.position - planetCenter;
      const Vec3d hitUnit = normalized(hitLocal);
      result.sample = samplePlanetHeightfield(hitUnit, planet);
      result.normal = planetSurfaceNormal(hitUnit, planet);
      return result;
    }

    t += 500.0;
    wasOutside = false;
  }

  return result;
}

Vec3d reflect(const Vec3d& incident, const Vec3d& normal) {
  return incident - normal * (2.0 * dot(incident, normal));
}

u32 shadeSurface(
  const PlanetDescription& planet,
  const HitResult& hit,
  const Vec3d& viewDirection,
  const Vec3d& sunDirection,
  double starLuminosity) {
  const double ndotl = std::max(0.0, dot(hit.normal, sunDirection));
  const double slope = std::clamp(1.0 - hit.normal.y * 0.5, 0.0, 1.0);
  u32 albedo = terrainAlbedo(planet, hit.sample, slope);

  if (planet.type == PlanetType::Ocean && hit.sample.heightMeters < -40.0) {
    albedo = lerpRgb(0x143a5cu, 0x2f78b7u, std::clamp(-hit.sample.heightMeters / 1200.0, 0.0, 1.0));
  }

  const double ambient = 0.14 + starLuminosity * 0.03;
  const double diffuse = ndotl * (0.55 + starLuminosity * 0.12);
  const Vec3d halfVector = normalized(sunDirection - viewDirection);
  const double specular = std::pow(std::max(0.0, dot(hit.normal, halfVector)), 64.0) * 0.12;
  const double lighting = std::clamp(ambient + diffuse + specular, 0.08, 1.35);
  return scaleRgb(albedo, lighting);
}

u32 sampleSky(
  const Vec3d& direction,
  const Vec3d& sunDirection,
  double atmosphereStrength,
  StarClass starClass,
  double starLuminosity,
  u64 starSeed) {
  const double sunAlignment = std::max(0.0, dot(direction, sunDirection));
  const double rayleigh = std::pow(std::max(0.0, 1.0 - direction.y * 0.35), 2.2);
  const Vec3d zenithColor{0.12, 0.28, 0.62};
  const Vec3d horizonColor{0.52, 0.72, 0.95};
  const double horizonMix = std::pow(1.0 - std::abs(direction.y), 1.6);
  Vec3d sky{
    zenithColor.x * (1.0 - horizonMix) + horizonColor.x * horizonMix,
    zenithColor.y * (1.0 - horizonMix) + horizonColor.y * horizonMix,
    zenithColor.z * (1.0 - horizonMix) + horizonColor.z * horizonMix
  };

  sky *= 0.08 + atmosphereStrength * rayleigh * 1.35;

  const double sunDisk = std::pow(sunAlignment, 900.0) * (2.0 + starLuminosity);
  const double sunGlow = std::pow(sunAlignment, 48.0) * (0.35 + starLuminosity * 0.2) * atmosphereStrength;
  const u32 sunTint = starColor(starClass);
  sky.x += static_cast<double>((sunTint >> 16u) & 0xffu) / 255.0 * (sunDisk * 2.4 + sunGlow);
  sky.y += static_cast<double>((sunTint >> 8u) & 0xffu) / 255.0 * (sunDisk * 2.4 + sunGlow);
  sky.z += static_cast<double>(sunTint & 0xffu) / 255.0 * (sunDisk * 2.4 + sunGlow);

  const double starNoise = unitDoubleFromHash(hashCombine(starSeed, static_cast<u64>(direction.x * 997.0 + direction.y * 131.0 + direction.z * 71.0)));
  if (direction.y > 0.08 && starNoise > 0.996) {
    sky += Vec3d{0.8, 0.85, 1.0};
  }

  return rgb(channel(sky.x * 255.0), channel(sky.y * 255.0), channel(sky.z * 255.0));
}

double atmosphericOpticalDepth(
  const PlanetDescription& planet,
  const Vec3d& origin,
  const Vec3d& direction,
  const Vec3d& planetCenter,
  double atmosphereHeight,
  double maxDistance) {
  if (planet.atmosphereSurfaceDensity <= 0.02 || atmosphereHeight <= 1.0) {
    return 0.0;
  }

  const double outerRadius = planet.radiusMeters + atmosphereHeight;
  double nearT = 0.0;
  double farT = 0.0;
  if (!raySphere(origin, direction, planetCenter, outerRadius, nearT, farT)) {
    return 0.0;
  }

  nearT = std::max(0.0, nearT);
  farT = std::min(farT, maxDistance);
  if (nearT >= farT) {
    return 0.0;
  }

  const int steps = 10;
  const double stepSize = (farT - nearT) / static_cast<double>(steps);
  double depth = 0.0;
  for (int i = 0; i < steps; ++i) {
    const double t = nearT + (static_cast<double>(i) + 0.5) * stepSize;
    const Vec3d position = origin + direction * t;
    const Vec3d local = position - planetCenter;
    const double heightAboveSurface = local.length() - planet.radiusMeters;
    const double normalized = std::clamp(1.0 - heightAboveSurface / atmosphereHeight, 0.0, 1.0);
    depth += normalized * normalized * stepSize;
  }

  return depth * planet.atmosphereSurfaceDensity * 2.4e-6;
}

void renderRow(
  SoftwareFrame& frame,
  const SurfaceExplorerScene& scene,
  int yBegin,
  int yEnd,
  double tanHalfFov,
  double aspect,
  u64 starSeed) {
  const int width = static_cast<int>(frame.width);
  const int height = static_cast<int>(frame.height);
  const PlanetDescription& planet = *scene.planet;
  const double atmosphereStrength = std::clamp(planet.atmosphereSurfaceDensity, 0.0, 1.0);
  const double maxRayDistance = planet.radiusMeters * 8.0 + scene.atmosphereHeightMeters;

  for (int y = yBegin; y < yEnd; ++y) {
    const double screenY = 1.0 - (static_cast<double>(y) + 0.5) / static_cast<double>(height) * 2.0;
    const std::size_t row = static_cast<std::size_t>(y) * frame.width;

    for (int x = 0; x < width; ++x) {
      const double screenX = (static_cast<double>(x) + 0.5) / static_cast<double>(width) * 2.0 - 1.0;
      const Vec3d direction = viewDirection(scene.cameraBasis, screenX, screenY, tanHalfFov, aspect);

      const double opticalDepth = atmosphericOpticalDepth(
        planet,
        Vec3d{},
        direction,
        scene.planetCenterMeters,
        scene.atmosphereHeightMeters,
        maxRayDistance);

      if (dot(scene.planetCenterMeters, direction) <= 0.0) {
        const double outerRadius = planet.radiusMeters + scene.atmosphereHeightMeters;
        if (scene.planetCenterMeters.length() > outerRadius) {
          frame.pixelsRgb[row + static_cast<std::size_t>(x)] = sampleSky(
            direction,
            scene.sunDirection,
            atmosphereStrength,
            scene.starClass,
            scene.starLuminositySolar,
            starSeed);
          continue;
        }
      }

      const HitResult hit = traceTerrain(
        planet,
        Vec3d{},
        direction,
        scene.planetCenterMeters,
        maxRayDistance,
        scene.altitudeMeters,
        scene.atmosphereHeightMeters);
      u32 color = sampleSky(direction, scene.sunDirection, atmosphereStrength, scene.starClass, scene.starLuminositySolar, starSeed);

      if (hit.hit) {
        const u32 surfaceColor = shadeSurface(planet, hit, direction, scene.sunDirection, scene.starLuminositySolar);
        const double fog = std::clamp(opticalDepth * 1.8e5 + scene.altitudeMeters / std::max(1.0, scene.atmosphereHeightMeters) * 0.08, 0.0, 0.92);
        color = lerpRgb(surfaceColor, color, fog);

        const double ndotl = std::max(0.0, dot(hit.normal, scene.sunDirection));
        color = scaleRgb(color, 0.92 + ndotl * 0.08);
      } else if (opticalDepth > 1.0e-9) {
        const u32 sky = color;
        const Vec3d scatterColor{0.42, 0.62, 0.95};
        const double scatterAmount = std::clamp(opticalDepth * 2.5e5 * atmosphereStrength, 0.0, 1.0);
        color = lerpRgb(
          sky,
          rgb(
            channel(scatterColor.x * 255.0 * scatterAmount + static_cast<double>((sky >> 16u) & 0xffu) * (1.0 - scatterAmount)),
            channel(scatterColor.y * 255.0 * scatterAmount + static_cast<double>((sky >> 8u) & 0xffu) * (1.0 - scatterAmount)),
            channel(scatterColor.z * 255.0 * scatterAmount + static_cast<double>(sky & 0xffu) * (1.0 - scatterAmount))),
          0.65);
      }

      frame.pixelsRgb[row + static_cast<std::size_t>(x)] = color;
    }
  }
}

} // namespace

void renderSurfaceExplorerView(SoftwareFrame& frame, const SurfaceExplorerScene& scene) {
  if (!scene.planet || frame.width == 0 || frame.height == 0) {
    return;
  }

  const double tanHalfFov = std::tan(std::max(0.01, scene.projection.verticalFovRadians) * 0.5);
  const double aspect = static_cast<double>(frame.width) / static_cast<double>(std::max<u32>(1, frame.height));
  const u64 starSeed = hashCombine(scene.planet->terrainSeed, static_cast<u64>(scene.starClass));

  const unsigned threadCount = std::max(1u, std::thread::hardware_concurrency());
  const int height = static_cast<int>(frame.height);
  const int rowsPerJob = std::max(8, (height + static_cast<int>(threadCount) - 1) / static_cast<int>(threadCount));

  std::vector<std::thread> workers;
  workers.reserve(threadCount);
  for (int yBegin = 0; yBegin < height; yBegin += rowsPerJob) {
    const int yEnd = std::min(height, yBegin + rowsPerJob);
    workers.emplace_back([&frame, &scene, yBegin, yEnd, tanHalfFov, aspect, starSeed]() {
      renderRow(frame, scene, yBegin, yEnd, tanHalfFov, aspect, starSeed);
    });
  }

  for (std::thread& worker : workers) {
    worker.join();
  }
}

} // namespace oc

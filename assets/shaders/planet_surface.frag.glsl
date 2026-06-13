#version 450

layout(location = 0) in vec2 fragUv;
layout(location = 0) out vec4 outColor;

layout(std140, set = 0, binding = 0) uniform SceneBlock {
  vec3 planetCenter;
  float planetRadius;
  vec3 sunDirection;
  float atmosphereHeight;
  vec3 cameraForward;
  float altitude;
  vec3 cameraRight;
  float atmosphereDensity;
  vec3 cameraUp;
  float verticalFov;
  vec2 viewport;
  uint planetType;
  uint starClass;
  float starLuminosity;
  uint terrainSeedLo;
  uint terrainSeedHi;
  uint surfaceBand;
  vec4 climate;
  vec4 terrainA;
  vec4 terrainB;
  vec4 terrainC;
} scene;

const uint PLANET_OCEAN = 2u;
const uint PLANET_GAS_GIANT = 5u;
const uint PLANET_ICE_GIANT = 6u;

float hash31(vec3 p) {
  p = fract(p * 0.1031);
  p += dot(p, p.yzx + 33.33);
  return fract((p.x + p.y) * p.z);
}

float noise3(vec3 p) {
  vec3 cell = floor(p);
  vec3 f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  return mix(
    mix(
      mix(hash31(cell), hash31(cell + vec3(1, 0, 0)), f.x),
      mix(hash31(cell + vec3(0, 1, 0)), hash31(cell + vec3(1, 1, 0)), f.x),
      f.y),
    mix(
      mix(hash31(cell + vec3(0, 0, 1)), hash31(cell + vec3(1, 0, 1)), f.x),
      mix(hash31(cell + vec3(0, 1, 1)), hash31(cell + vec3(1, 1, 1)), f.x),
      f.y),
    f.z);
}

float cloudNoise(vec3 p) {
  float value = noise3(p) * 0.58;
  value += noise3(p * 2.03 + 5.7) * 0.28;
  value += noise3(p * 4.07 + 13.1) * 0.14;
  return value;
}

bool raySphere(vec3 direction, float radius, out float nearT, out float farT) {
  float b = dot(direction, scene.planetCenter);
  float c = dot(scene.planetCenter, scene.planetCenter) - radius * radius;
  float discriminant = b * b - c;
  if (discriminant < 0.0) {
    nearT = 0.0;
    farT = 0.0;
    return false;
  }
  float root = sqrt(discriminant);
  nearT = -b - root;
  farT = -b + root;
  return farT > 0.0;
}

float positiveHit(float nearT, float farT) {
  return nearT > 0.0 ? nearT : farT;
}

float depthForDistance(vec3 direction, float distance) {
  float viewZ = dot(direction * distance, scene.cameraForward);
  float nearPlane = 0.5;
  float farPlane = max(scene.planetRadius * 8.0, scene.atmosphereHeight * 24.0);
  return clamp(
    farPlane / (farPlane - nearPlane) -
      nearPlane * farPlane / ((farPlane - nearPlane) * max(viewZ, nearPlane)),
    0.0,
    1.0);
}

vec3 starTint() {
  if (scene.starClass <= 1u) {
    return vec3(0.72, 0.82, 1.0);
  }
  if (scene.starClass >= 5u) {
    return vec3(1.0, 0.68, 0.42);
  }
  return vec3(1.0, 0.92, 0.73);
}

vec3 skyColor(vec3 direction) {
  vec3 localUp = normalize(-scene.planetCenter);
  vec3 sun = normalize(scene.sunDirection);
  float daylight = smoothstep(-0.2, 0.35, dot(localUp, sun));
  float horizon = pow(1.0 - abs(dot(direction, localUp)), 3.0);
  float density = clamp(scene.atmosphereDensity, 0.0, 1.5);
  vec3 night = vec3(0.003, 0.006, 0.016);
  vec3 day = mix(vec3(0.12, 0.25, 0.47), vec3(0.32, 0.58, 0.92), horizon);
  vec3 color = mix(night, day, daylight * clamp(density, 0.0, 1.0));
  float sunDisc = pow(max(0.0, dot(direction, sun)), 1700.0);
  color += starTint() * sunDisc * (2.0 + min(scene.starLuminosity, 8.0));
  return color;
}

vec3 gasGiantColor(vec3 unit, vec3 normal, vec3 direction) {
  float latitude = asin(clamp(unit.y, -1.0, 1.0));
  float bands = sin(latitude * 38.0 + noise3(unit * 18.0) * 5.0);
  vec3 low = scene.planetType == PLANET_ICE_GIANT
    ? vec3(0.08, 0.28, 0.48)
    : vec3(0.34, 0.20, 0.11);
  vec3 high = scene.planetType == PLANET_ICE_GIANT
    ? vec3(0.35, 0.72, 0.84)
    : vec3(0.84, 0.65, 0.42);
  vec3 albedo = mix(low, high, bands * 0.5 + 0.5);
  float light = 0.08 + max(0.0, dot(normal, normalize(scene.sunDirection))) * 0.92;
  float rim = pow(1.0 - max(0.0, dot(normal, -direction)), 3.0);
  return albedo * light + vec3(0.12, 0.22, 0.34) * rim;
}

vec3 oceanColor(vec3 unit, vec3 normal, vec3 direction) {
  vec3 sun = normalize(scene.sunDirection);
  float wave = noise3(unit * 780.0 + vec3(scene.terrainC.z * 0.00004, 0.0, 0.0));
  float diffuse = max(0.0, dot(normal, sun));
  vec3 halfVector = normalize(sun - direction);
  float specular = pow(max(0.0, dot(normal, halfVector)), mix(80.0, 180.0, wave));
  float fresnel = pow(1.0 - max(0.0, dot(normal, -direction)), 5.0);
  vec3 deep = scene.planetType == PLANET_OCEAN
    ? vec3(0.008, 0.055, 0.12)
    : vec3(0.015, 0.085, 0.13);
  vec3 shallow = vec3(0.04, 0.25, 0.29);
  return mix(deep, shallow, diffuse * 0.55) +
    starTint() * specular * 1.8 +
    skyColor(reflect(direction, normal)) * fresnel * 0.5;
}

void main() {
  vec2 screen = fragUv * 2.0 - 1.0;
  screen.y = -screen.y;
  float aspect = scene.viewport.x / max(scene.viewport.y, 1.0);
  float tanHalfFov = tan(max(scene.verticalFov, 0.01) * 0.5);
  vec3 direction = normalize(
    scene.cameraForward +
    scene.cameraRight * (screen.x * aspect * tanHalfFov) +
    scene.cameraUp * (screen.y * tanHalfFov));

  vec3 color = skyColor(direction);
  float surfaceDistance = 1e30;
  bool hitSurface = false;

  float nearT;
  float farT;
  if (
    (scene.planetType == PLANET_GAS_GIANT || scene.planetType == PLANET_ICE_GIANT) &&
    raySphere(direction, scene.planetRadius, nearT, farT)) {
    surfaceDistance = positiveHit(nearT, farT);
    vec3 hit = direction * surfaceDistance;
    vec3 unit = normalize(hit - scene.planetCenter);
    color = gasGiantColor(unit, unit, direction);
    hitSurface = true;
  } else if (
    scene.climate.y > 0.08 &&
    scene.climate.x > 250.0 &&
    scene.climate.x < 390.0 &&
    raySphere(direction, scene.planetRadius, nearT, farT)) {
    surfaceDistance = positiveHit(nearT, farT);
    vec3 hit = direction * surfaceDistance;
    vec3 unit = normalize(hit - scene.planetCenter);
    color = oceanColor(unit, unit, direction);
    hitSurface = true;
  }

  if (scene.atmosphereDensity > 0.03 && scene.atmosphereHeight > 100.0) {
    float cloudRadius = scene.planetRadius + scene.atmosphereHeight * 0.32;
    float cloudNear;
    float cloudFar;
    if (raySphere(direction, cloudRadius, cloudNear, cloudFar)) {
      float cloudDistance = positiveHit(cloudNear, cloudFar);
      if (cloudDistance < surfaceDistance) {
        vec3 cloudUnit = normalize(direction * cloudDistance - scene.planetCenter);
        vec3 drift = vec3(scene.terrainC.z * 0.000012, 0.0, scene.terrainC.z * 0.000007);
        float coverage = cloudNoise(cloudUnit * 10.0 + drift);
        coverage = smoothstep(
          mix(0.72, 0.50, clamp(scene.climate.z / 3.0, 0.0, 1.0)),
          0.82,
          coverage);
        float cloudLight = 0.32 + max(0.0, dot(cloudUnit, normalize(scene.sunDirection))) * 0.68;
        color = mix(color, vec3(cloudLight), coverage * 0.72);
      }
    }
  }

  if (hitSurface) {
    gl_FragDepth = depthForDistance(direction, surfaceDistance);
  } else {
    gl_FragDepth = 1.0;
  }
  color = color / (color + vec3(1.0));
  outColor = vec4(pow(max(color, vec3(0.0)), vec3(1.0 / 2.2)), 1.0);
}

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

const uint PLANET_BARREN = 0u;
const uint PLANET_TERRESTRIAL = 1u;
const uint PLANET_OCEAN = 2u;
const uint PLANET_DESERT = 3u;
const uint PLANET_ICE = 4u;
const uint PLANET_GAS_GIANT = 5u;
const uint PLANET_ICE_GIANT = 6u;
const uint PLANET_LAVA = 7u;

uint hash32(uint value) {
  value ^= value >> 16u;
  value *= 0x7feb352du;
  value ^= value >> 15u;
  value *= 0x846ca68bu;
  value ^= value >> 16u;
  return value;
}

uint hashCombine(uint seed, uint value) {
  return hash32(seed ^ (value + 0x9e3779b9u + (seed << 6u) + (seed >> 2u)));
}

uint hashCell(ivec3 cell, uint seed) {
  uint value = seed;
  value = hashCombine(value, uint(cell.x) * 0x8da6b343u);
  value = hashCombine(value, uint(cell.y) * 0xd8163841u);
  value = hashCombine(value, uint(cell.z) * 0xcb1ab31fu);
  return value;
}

float hashToUnit(uint value) {
  return float(hash32(value) & 0x00ffffffu) / float(0x01000000u);
}

float valueNoise(vec3 position, uint seed) {
  ivec3 cell = ivec3(floor(position));
  vec3 blend = fract(position);
  blend = blend * blend * (3.0 - 2.0 * blend);

  float n000 = hashToUnit(hashCell(cell + ivec3(0, 0, 0), seed));
  float n100 = hashToUnit(hashCell(cell + ivec3(1, 0, 0), seed));
  float n010 = hashToUnit(hashCell(cell + ivec3(0, 1, 0), seed));
  float n110 = hashToUnit(hashCell(cell + ivec3(1, 1, 0), seed));
  float n001 = hashToUnit(hashCell(cell + ivec3(0, 0, 1), seed));
  float n101 = hashToUnit(hashCell(cell + ivec3(1, 0, 1), seed));
  float n011 = hashToUnit(hashCell(cell + ivec3(0, 1, 1), seed));
  float n111 = hashToUnit(hashCell(cell + ivec3(1, 1, 1), seed));

  float nx00 = mix(n000, n100, blend.x);
  float nx10 = mix(n010, n110, blend.x);
  float nx01 = mix(n001, n101, blend.x);
  float nx11 = mix(n011, n111, blend.x);
  return mix(mix(nx00, nx10, blend.y), mix(nx01, nx11, blend.y), blend.z) * 2.0 - 1.0;
}

float fbm(vec3 position, uint seed, int octaves) {
  float sum = 0.0;
  float amplitude = 0.5;
  float frequency = 1.0;
  for (int octave = 0; octave < 5; ++octave) {
    if (octave >= octaves) {
      break;
    }
    sum += valueNoise(position * frequency, hashCombine(seed, uint(octave))) * amplitude;
    frequency *= 2.03;
    amplitude *= 0.5;
  }
  return sum;
}

uint terrainSeed() {
  return hashCombine(scene.terrainSeedLo, scene.terrainSeedHi);
}

float terrainHeight(
  vec3 unit,
  bool detailed,
  out float landMask,
  out float moisture,
  out float localTemperature) {
  if (scene.planetType == PLANET_GAS_GIANT || scene.planetType == PLANET_ICE_GIANT) {
    landMask = 1.0;
    moisture = 0.0;
    localTemperature = scene.climate.x;
    return fbm(unit * 6.0, terrainSeed(), detailed ? 3 : 2) * 500.0;
  }

  uint seed = terrainSeed();
  float continents = fbm(unit * scene.terrainB.w, seed, detailed ? 5 : 3);
  float ridges = fbm(unit * scene.terrainC.x, hashCombine(seed, 1u), detailed ? 5 : 2);
  float detail = detailed
    ? fbm(unit * scene.terrainC.y, hashCombine(seed, 2u), 3)
    : 0.0;
  float localDetail = detailed
    ? fbm(unit * scene.terrainC.y * 18.0, hashCombine(seed, 5u), 3)
    : 0.0;
  float microDetail = detailed
    ? fbm(unit * scene.terrainC.y * 90.0, hashCombine(seed, 6u), 2)
    : 0.0;

  float seaThreshold = mix(-0.32, 0.32, clamp(scene.climate.y, 0.0, 1.0));
  landMask = smoothstep(seaThreshold - 0.16, seaThreshold + 0.18, continents);
  float erosion = scene.terrainA.w;
  float mountainMask = smoothstep(mix(0.28, 0.48, erosion), mix(0.68, 0.82, erosion), ridges);
  float relief = scene.terrainA.y;
  float oceanFloor = -scene.terrainA.z * (1.0 - landMask);
  float plains = landMask * continents * relief * 0.30;
  float mountains = mountainMask * relief;
  float volcanic = 0.0;
  if (detailed && scene.terrainB.z > 0.02) {
    volcanic =
      max(0.0, fbm(unit * 24.0, hashCombine(seed, 4u), 3)) *
      scene.terrainB.z *
      relief *
      0.45;
  }

  float latitudeFactor = 1.0 - abs(asin(clamp(unit.y, -1.0, 1.0))) / 1.5707963268;
  float height = oceanFloor + plains + mountains + volcanic +
    detail * relief * (0.025 + scene.terrainB.x * 0.035) +
    localDetail * relief * (0.004 + scene.terrainB.x * 0.010) +
    microDetail * relief * (0.001 + scene.terrainB.x * 0.0025);
  localTemperature = scene.climate.x + (latitudeFactor - 0.66) * 42.0 - max(height, 0.0) * 0.0065;
  float rainNoise = (fbm(unit * 4.0, hashCombine(seed, 3u), detailed ? 4 : 2) + 1.0) * 0.5;
  moisture = clamp(
    (rainNoise * 0.52 + scene.climate.z / 5.0 * 0.48) *
    landMask *
    (1.0 - scene.terrainB.y * 0.65),
    0.0,
    1.0);
  return height;
}

float surfaceRadius(vec3 unit, bool detailed) {
  float landMask;
  float moisture;
  float temperature;
  return scene.planetRadius + terrainHeight(unit, detailed, landMask, moisture, temperature);
}

bool raySphere(vec3 origin, vec3 direction, float radius, out float nearT, out float farT) {
  vec3 offset = origin - scene.planetCenter;
  float b = dot(offset, direction);
  float c = dot(offset, offset) - radius * radius;
  float discriminant = b * b - c;
  if (discriminant < 0.0) {
    return false;
  }
  float root = sqrt(discriminant);
  nearT = -b - root;
  farT = -b + root;
  return farT > 0.0;
}

bool tracePlanet(
  vec3 origin,
  vec3 direction,
  out vec3 hitPosition,
  out vec3 hitNormal,
  out float landMask,
  out float moisture,
  out float localTemperature) {
  float reliefEnvelope = scene.terrainA.y * 1.5 + scene.terrainA.z * 0.15 + 800.0;
  float outerNear;
  float outerFar;
  if (!raySphere(origin, direction, scene.planetRadius + reliefEnvelope, outerNear, outerFar)) {
    return false;
  }

  float baseNear;
  float baseFar;
  bool baseHit = raySphere(origin, direction, scene.planetRadius, baseNear, baseFar);
  float t = max(0.001, baseHit ? baseNear : outerNear);
  float previousT = t;
  const int iterationCount = 6;

  for (int iteration = 0; iteration < iterationCount; ++iteration) {
    vec3 position = origin + direction * t;
    vec3 local = position - scene.planetCenter;
    float radialDistance = length(local);
    if (radialDistance <= 1.0) {
      return false;
    }

    vec3 unit = local / radialDistance;
    float radius = surfaceRadius(unit, false);
    float nearT;
    float farT;
    if (!raySphere(origin, direction, radius, nearT, farT)) {
      return false;
    }
    previousT = t;
    t = max(0.001, nearT);
    if (abs(t - previousT) < 8.0) {
      break;
    }
  }

  if (t < max(0.0, outerNear) - 20.0 || t > outerFar + 20.0) {
    return false;
  }

  hitPosition = origin + direction * t;
  vec3 hitLocal = hitPosition - scene.planetCenter;
  vec3 hitUnit = normalize(hitLocal);
  float detailedHeight = terrainHeight(hitUnit, true, landMask, moisture, localTemperature);
  float detailedNear;
  float detailedFar;
  if (raySphere(origin, direction, scene.planetRadius + detailedHeight, detailedNear, detailedFar)) {
    hitPosition = origin + direction * max(0.001, detailedNear);
    hitLocal = hitPosition - scene.planetCenter;
    hitUnit = normalize(hitLocal);
    detailedHeight = terrainHeight(hitUnit, true, landMask, moisture, localTemperature);
  }

  float epsilon = clamp(60.0 / max(scene.planetRadius, 1.0), 8.0e-6, 3.0e-4);
  vec3 tangentA = normalize(cross(hitUnit, abs(hitUnit.y) < 0.92 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
  vec3 tangentB = normalize(cross(hitUnit, tangentA));
  vec3 unitA = normalize(hitUnit + tangentA * epsilon);
  vec3 unitB = normalize(hitUnit + tangentB * epsilon);
  vec3 p0 = hitUnit * (scene.planetRadius + detailedHeight);
  vec3 pA = unitA * surfaceRadius(unitA, true);
  vec3 pB = unitB * surfaceRadius(unitB, true);
  hitNormal = normalize(cross(pA - p0, pB - p0));
  if (dot(hitNormal, hitUnit) < 0.0) {
    hitNormal = -hitNormal;
  }
  return true;
}

float atmosphericDepth(vec3 origin, vec3 direction, float maxDistance) {
  if (scene.atmosphereDensity <= 0.02 || scene.atmosphereHeight <= 1.0) {
    return 0.0;
  }

  float nearT;
  float farT;
  if (!raySphere(origin, direction, scene.planetRadius + scene.atmosphereHeight, nearT, farT)) {
    return 0.0;
  }
  nearT = max(0.0, nearT);
  farT = min(farT, maxDistance);
  if (nearT >= farT) {
    return 0.0;
  }

  const int stepCount = 6;
  float stepSize = (farT - nearT) / float(stepCount);
  float depth = 0.0;
  for (int step = 0; step < stepCount; ++step) {
    float t = nearT + (float(step) + 0.5) * stepSize;
    float altitude = length(origin + direction * t - scene.planetCenter) - scene.planetRadius;
    float density = clamp(1.0 - altitude / scene.atmosphereHeight, 0.0, 1.0);
    depth += density * density * stepSize;
  }
  return depth * min(scene.atmosphereDensity, 12.0) * 2.4e-6;
}

vec3 starTint() {
  if (scene.starClass <= 2u) {
    return vec3(0.72, 0.84, 1.0);
  }
  if (scene.starClass == 3u) {
    return vec3(1.0, 0.96, 0.82);
  }
  if (scene.starClass == 4u) {
    return vec3(1.0, 0.86, 0.55);
  }
  if (scene.starClass <= 6u) {
    return vec3(1.0, 0.58, 0.34);
  }
  return vec3(0.82, 0.92, 1.0);
}

vec3 sampleSky(vec3 direction, vec3 localUp, float atmosphereStrength) {
  float heightDirection = dot(direction, localUp);
  float sunAlignment = max(dot(direction, normalize(scene.sunDirection)), 0.0);
  float horizonMix = pow(clamp(1.0 - abs(heightDirection), 0.0, 1.0), 1.6);

  float temperatureTint = clamp((scene.climate.x - 220.0) / 420.0, 0.0, 1.0);
  vec3 zenith = mix(vec3(0.08, 0.22, 0.55), vec3(0.30, 0.20, 0.16), temperatureTint);
  vec3 horizon = mix(vec3(0.52, 0.72, 0.95), vec3(0.92, 0.58, 0.32), temperatureTint * 0.7);
  vec3 sky = mix(zenith, horizon, horizonMix);
  sky *= 0.025 + atmosphereStrength * (0.52 + horizonMix * 0.62);

  float sunDisk = pow(sunAlignment, 900.0) * (2.0 + scene.starLuminosity);
  float sunGlow = pow(sunAlignment, 46.0) * (0.24 + scene.starLuminosity * 0.16) * atmosphereStrength;
  sky += starTint() * (sunDisk * 2.2 + sunGlow);
  return sky;
}

vec3 terrainColor(
  vec3 unit,
  float height,
  float landMask,
  float moisture,
  float localTemperature,
  float slope) {
  float iceAmount = clamp(
    scene.terrainB.y +
    (268.0 - localTemperature) / 42.0 +
    scene.terrainA.x * 0.45,
    0.0,
    1.0);

  if (landMask < 0.42 && scene.climate.y > 0.04) {
    float shallow = clamp((height + scene.terrainA.z) / max(scene.terrainA.z, 1.0), 0.0, 1.0);
    return mix(vec3(0.025, 0.10, 0.22), vec3(0.05, 0.34, 0.56), shallow);
  }

  if (iceAmount > 0.35 || scene.planetType == PLANET_ICE) {
    return mix(vec3(0.48, 0.64, 0.72), vec3(0.90, 0.96, 1.0), clamp(iceAmount - slope * 0.18, 0.0, 1.0));
  }

  if (scene.planetType == PLANET_LAVA) {
    float fissures = smoothstep(0.45, 0.76, valueNoise(unit * 180.0, hashCombine(terrainSeed(), 19u)));
    return mix(vec3(0.10, 0.055, 0.04), vec3(1.0, 0.18, 0.025), fissures * scene.terrainB.z);
  }

  if (scene.planetType == PLANET_DESERT || scene.climate.z < 0.08) {
    float rockNoise = valueNoise(unit * scene.terrainC.y * 75.0, hashCombine(terrainSeed(), 29u));
    vec3 darkRock = scene.planetType == PLANET_BARREN
      ? vec3(0.22, 0.21, 0.20)
      : vec3(0.34, 0.24, 0.14);
    vec3 lightRock = scene.planetType == PLANET_BARREN
      ? vec3(0.58, 0.54, 0.48)
      : vec3(0.78, 0.58, 0.31);
    return mix(darkRock, lightRock, clamp(0.58 - slope * 0.38 + rockNoise * 0.22, 0.0, 1.0));
  }

  vec3 mineral = mix(vec3(0.30, 0.31, 0.32), vec3(0.47, 0.38, 0.27), scene.climate.w);
  vec3 vegetation = mix(vec3(0.18, 0.29, 0.14), vec3(0.26, 0.48, 0.19), moisture);
  float vegetationAmount = clamp(moisture * 1.3 - slope * 0.75, 0.0, 1.0);
  float materialVariation = valueNoise(unit * scene.terrainC.y * 65.0, hashCombine(terrainSeed(), 23u));
  float microVariation = valueNoise(unit * scene.terrainC.y * 350.0, hashCombine(terrainSeed(), 31u));
  return mix(mineral, vegetation, vegetationAmount) *
    (0.82 + materialVariation * 0.16 + microVariation * 0.06);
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

  vec3 localUp = normalize(-scene.planetCenter);
  float atmosphereStrength = clamp(scene.atmosphereDensity, 0.0, 1.0);
  float maxRayDistance = scene.planetRadius * 3.0 + scene.atmosphereHeight;
  vec3 sky = sampleSky(direction, localUp, atmosphereStrength);

  if (dot(scene.planetCenter, direction) <= 0.0 &&
      length(scene.planetCenter) > scene.planetRadius + scene.atmosphereHeight) {
    outColor = vec4(sky, 1.0);
    return;
  }

  float opticalDepth = atmosphericDepth(vec3(0.0), direction, maxRayDistance);
  vec3 color = sky;
  vec3 hitPosition;
  vec3 hitNormal;
  float landMask;
  float moisture;
  float localTemperature;

  if (tracePlanet(vec3(0.0), direction, hitPosition, hitNormal, landMask, moisture, localTemperature)) {
    vec3 hitUnit = normalize(hitPosition - scene.planetCenter);
    float hitHeight = length(hitPosition - scene.planetCenter) - scene.planetRadius;
    float slope = clamp(1.0 - dot(hitNormal, hitUnit), 0.0, 1.0);
    vec3 albedo = terrainColor(hitUnit, hitHeight, landMask, moisture, localTemperature, slope);
    vec3 sun = normalize(scene.sunDirection);
    float ndotl = max(dot(hitNormal, sun), 0.0);
    float ambient = 0.11 + min(scene.starLuminosity, 4.0) * 0.035;
    float diffuse = ndotl * (0.58 + min(scene.starLuminosity, 4.0) * 0.10);
    vec3 halfVector = normalize(sun - direction);
    float wetness = clamp(moisture + (landMask < 0.42 ? 0.8 : 0.0), 0.0, 1.0);
    float specular = pow(max(dot(hitNormal, halfVector), 0.0), mix(18.0, 96.0, wetness)) * wetness * 0.28;
    vec3 surfaceColor = albedo * clamp(ambient + diffuse, 0.07, 1.25) + starTint() * specular;
    float distanceFog = clamp(length(hitPosition) / max(scene.atmosphereHeight * 1.8, 20000.0), 0.0, 1.0);
    float fog = clamp(opticalDepth * 1.2e5 + distanceFog * atmosphereStrength * 0.32, 0.0, 0.90);
    color = mix(surfaceColor, sky, fog);
  } else if (opticalDepth > 0.0) {
    float scatter = clamp(opticalDepth * 1.8e5 * atmosphereStrength, 0.0, 1.0);
    color = mix(color, mix(vec3(0.36, 0.57, 0.90), starTint(), 0.12), scatter * 0.55);
  }

  color = color / (color + vec3(1.0));
  color = pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));
  outColor = vec4(color, 1.0);
}

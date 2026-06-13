#version 450

layout(location = 0) in vec3 fragUnitPosition;
layout(location = 1) in vec3 fragNormal;
layout(location = 2) in float fragHeight;
layout(location = 3) in float fragMoisture;
layout(location = 4) in float fragTemperature;
layout(location = 5) in float fragMaterialBlend;
layout(location = 6) in float fragDistance;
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
const uint PLANET_LAVA = 7u;

float hash31(vec3 p) {
  p = fract(p * 0.1031);
  p += dot(p, p.yzx + 33.33);
  return fract((p.x + p.y) * p.z);
}

float valueNoise(vec3 p) {
  vec3 cell = floor(p);
  vec3 f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  float n000 = hash31(cell);
  float n100 = hash31(cell + vec3(1, 0, 0));
  float n010 = hash31(cell + vec3(0, 1, 0));
  float n110 = hash31(cell + vec3(1, 1, 0));
  float n001 = hash31(cell + vec3(0, 0, 1));
  float n101 = hash31(cell + vec3(1, 0, 1));
  float n011 = hash31(cell + vec3(0, 1, 1));
  float n111 = hash31(cell + vec3(1, 1, 1));
  return mix(
    mix(mix(n000, n100, f.x), mix(n010, n110, f.x), f.y),
    mix(mix(n001, n101, f.x), mix(n011, n111, f.x), f.y),
    f.z);
}

float fractalNoise(vec3 p) {
  float value = 0.0;
  float weight = 0.55;
  for (int octave = 0; octave < 4; ++octave) {
    value += valueNoise(p) * weight;
    p = p * 2.03 + 7.1;
    weight *= 0.48;
  }
  return value;
}

vec3 materialColor() {
  float seedOffset = float(scene.terrainSeedLo & 1023u) * 0.013;
  float detail = fractalNoise(fragUnitPosition * (180.0 + scene.terrainC.y * 0.02) + seedOffset);
  float slope = 1.0 - clamp(dot(normalize(fragNormal), normalize(fragUnitPosition)), 0.0, 1.0);
  float snow = smoothstep(270.0, 245.0, fragTemperature) *
    smoothstep(-200.0, 900.0, fragHeight);
  float vegetation = smoothstep(0.35, 0.72, fragMoisture) *
    smoothstep(255.0, 278.0, fragTemperature) *
    (1.0 - smoothstep(315.0, 345.0, fragTemperature)) *
    (1.0 - smoothstep(0.08, 0.3, slope));

  vec3 rock = mix(vec3(0.20, 0.18, 0.16), vec3(0.42, 0.39, 0.34), detail);
  vec3 soil = mix(vec3(0.24, 0.17, 0.10), vec3(0.38, 0.29, 0.18), detail);
  vec3 green = mix(vec3(0.035, 0.12, 0.045), vec3(0.19, 0.32, 0.08), detail);
  vec3 ice = mix(vec3(0.57, 0.72, 0.82), vec3(0.91, 0.96, 1.0), detail);
  vec3 sand = mix(vec3(0.42, 0.30, 0.15), vec3(0.72, 0.58, 0.31), detail);
  vec3 lava = mix(vec3(0.08, 0.045, 0.035), vec3(0.7, 0.09, 0.015), smoothstep(0.62, 0.9, detail));

  vec3 color = mix(soil, rock, smoothstep(0.06, 0.28, slope));
  color = mix(color, green, vegetation);
  color = mix(color, ice, max(snow, scene.terrainB.y));
  if (scene.planetType == PLANET_DESERT) {
    color = mix(sand, rock, smoothstep(0.12, 0.4, slope));
  } else if (scene.planetType == PLANET_ICE) {
    color = mix(ice, rock, smoothstep(0.25, 0.55, slope));
  } else if (scene.planetType == PLANET_LAVA) {
    color = lava;
  } else if (scene.planetType == PLANET_BARREN) {
    color = rock;
  } else if (scene.planetType == PLANET_OCEAN && fragHeight < 40.0) {
    color = mix(vec3(0.08, 0.11, 0.10), rock, 0.35);
  }
  return color * mix(0.82, 1.12, detail);
}

void main() {
  vec3 normal = normalize(fragNormal);
  vec3 lightDirection = normalize(scene.sunDirection);
  float diffuse = max(0.0, dot(normal, lightDirection));
  float ambient = 0.075 + clamp(scene.atmosphereDensity * 0.08, 0.0, 0.18);
  vec3 color = materialColor() * (ambient + diffuse * 1.05);

  float cloudScale = mix(7.0, 18.0, clamp(scene.climate.z / 3.0, 0.0, 1.0));
  vec3 cloudPoint = fragUnitPosition * cloudScale +
    vec3(scene.terrainC.z * 0.000015, 0.0, scene.terrainC.z * 0.000009);
  float clouds = smoothstep(
    0.58,
    0.76,
    fractalNoise(cloudPoint) + scene.climate.z * 0.035);
  color *= mix(1.0, 0.58, clouds * clamp(scene.atmosphereDensity, 0.0, 1.0));

  float fogDensity = max(0.0, scene.atmosphereDensity) /
    max(1000.0, scene.atmosphereHeight * 1.6);
  float fog = 1.0 - exp(-fragDistance * fogDensity);
  float sunHeight = clamp(dot(normalize(-scene.planetCenter), lightDirection) * 0.5 + 0.5, 0.0, 1.0);
  vec3 fogColor = mix(vec3(0.12, 0.16, 0.23), vec3(0.45, 0.61, 0.76), sunHeight);
  color = mix(color, fogColor, clamp(fog, 0.0, 0.78));
  outColor = vec4(pow(max(color, vec3(0.0)), vec3(1.0 / 2.2)), 1.0);
}

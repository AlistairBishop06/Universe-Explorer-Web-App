#version 450

layout(location = 0) in vec2 fragLocal;
layout(location = 1) in vec3 fragNormal;
layout(location = 2) flat in uint fragType;
layout(location = 3) in float fragVariation;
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

void main() {
  float edge = 1.0;
  vec3 color;
  if (fragType == 1u) {
    float halfWidth = mix(0.48, 0.04, fragLocal.y);
    edge = 1.0 - smoothstep(halfWidth * 0.78, halfWidth, abs(fragLocal.x));
    color = mix(vec3(0.025, 0.10, 0.035), vec3(0.16, 0.34, 0.075), fragVariation);
  } else if (fragType == 2u) {
    edge = 1.0 - smoothstep(0.35, 0.52, length(vec2(fragLocal.x, fragLocal.y - 0.42)));
    color = mix(vec3(0.52, 0.72, 0.85), vec3(0.88, 0.96, 1.0), fragVariation);
  } else {
    edge = 1.0 - smoothstep(0.37, 0.53, length(vec2(fragLocal.x, fragLocal.y - 0.30)));
    color = mix(vec3(0.17, 0.15, 0.13), vec3(0.39, 0.36, 0.31), fragVariation);
  }
  if (edge <= 0.01) {
    discard;
  }
  float lighting = 0.18 + max(0.0, dot(normalize(fragNormal), normalize(scene.sunDirection))) * 0.9;
  outColor = vec4(pow(color * lighting, vec3(1.0 / 2.2)), edge);
}

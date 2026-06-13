#version 450

layout(location = 0) in vec3 inUnitPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in float inHeight;
layout(location = 3) in float inMoisture;
layout(location = 4) in float inTemperature;
layout(location = 5) in float inMaterialBlend;

layout(location = 0) out vec3 fragUnitPosition;
layout(location = 1) out vec3 fragNormal;
layout(location = 2) out float fragHeight;
layout(location = 3) out float fragMoisture;
layout(location = 4) out float fragTemperature;
layout(location = 5) out float fragMaterialBlend;
layout(location = 6) out float fragDistance;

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
  vec3 relative = scene.planetCenter + inUnitPosition * (scene.planetRadius + inHeight);
  float viewZ = dot(relative, scene.cameraForward);
  float viewX = dot(relative, scene.cameraRight);
  float viewY = dot(relative, scene.cameraUp);
  float focal = 1.0 / tan(max(0.05, scene.verticalFov) * 0.5);
  float aspect = max(0.1, scene.viewport.x / max(1.0, scene.viewport.y));
  float nearPlane = 0.5;
  float farPlane = max(scene.planetRadius * 8.0, scene.atmosphereHeight * 24.0);

  gl_Position = vec4(
    viewX * focal / aspect,
    -viewY * focal,
    viewZ * farPlane / (farPlane - nearPlane) - nearPlane * farPlane / (farPlane - nearPlane),
    viewZ);

  fragUnitPosition = inUnitPosition;
  fragNormal = inNormal;
  fragHeight = inHeight;
  fragMoisture = inMoisture;
  fragTemperature = inTemperature;
  fragMaterialBlend = inMaterialBlend;
  fragDistance = length(relative);
}

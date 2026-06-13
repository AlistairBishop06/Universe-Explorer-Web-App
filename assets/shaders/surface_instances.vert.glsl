#version 450

layout(location = 0) in vec3 inUnitPosition;
layout(location = 1) in float inScale;
layout(location = 2) in float inHeight;
layout(location = 3) in uint inType;
layout(location = 4) in float inVariation;

layout(location = 0) out vec2 fragLocal;
layout(location = 1) out vec3 fragNormal;
layout(location = 2) flat out uint fragType;
layout(location = 3) out float fragVariation;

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
  const vec2 corners[6] = vec2[](
    vec2(-0.5, 0.0), vec2(0.5, 0.0), vec2(0.0, 1.0),
    vec2(-0.5, 0.0), vec2(0.0, 1.0), vec2(-0.12, 0.46)
  );
  vec2 local = corners[gl_VertexIndex];
  vec3 up = normalize(inUnitPosition);
  vec3 tangent = normalize(cross(abs(up.y) < 0.95 ? vec3(0, 1, 0) : vec3(1, 0, 0), up));
  float width = inScale * (inType == 1u ? 0.65 : 1.0);
  float height = inScale * (inType == 1u ? 2.8 : 1.25);
  vec3 base = scene.planetCenter + up * (scene.planetRadius + inHeight);
  vec3 relative = base + tangent * local.x * width + up * local.y * height;

  float viewZ = dot(relative, scene.cameraForward);
  float viewX = dot(relative, scene.cameraRight);
  float viewY = dot(relative, scene.cameraUp);
  float focal = 1.0 / tan(max(0.05, scene.verticalFov) * 0.5);
  float aspect = max(0.1, scene.viewport.x / max(1.0, scene.viewport.y));
  float nearPlane = 0.5;
  float farPlane = max(scene.planetRadius * 8.0, scene.atmosphereHeight * 24.0);
  float projectedHeightPixels = height * focal / max(viewZ, nearPlane) * scene.viewport.y * 0.5;
  if (viewZ <= nearPlane || projectedHeightPixels < 0.75) {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    fragLocal = local;
    fragNormal = up;
    fragType = inType;
    fragVariation = inVariation;
    return;
  }
  gl_Position = vec4(
    viewX * focal / aspect,
    -viewY * focal,
    viewZ * farPlane / (farPlane - nearPlane) - nearPlane * farPlane / (farPlane - nearPlane),
    viewZ);

  fragLocal = local;
  fragNormal = up;
  fragType = inType;
  fragVariation = inVariation;
}

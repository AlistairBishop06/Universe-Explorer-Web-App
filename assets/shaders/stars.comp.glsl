#version 460

struct StarProxy {
  vec4 positionRadius;
  vec4 colorLuminosity;
};

layout(local_size_x = 128) in;
layout(std430, set = 0, binding = 0) readonly buffer InputStars {
  StarProxy stars[];
} inputStars;

layout(std430, set = 0, binding = 1) writeonly buffer VisibleStars {
  StarProxy visible[];
} visibleStars;

void main() {
  uint index = gl_GlobalInvocationID.x;
  visibleStars.visible[index] = inputStars.stars[index];
}


#version 460

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform AtmosphereBlock {
  vec3 rayleighColor;
  float opticalDepth;
} atmosphere;

void main() {
  vec3 sky = atmosphere.rayleighColor * max(atmosphere.opticalDepth, 0.0);
  outColor = vec4(sky, 1.0);
}


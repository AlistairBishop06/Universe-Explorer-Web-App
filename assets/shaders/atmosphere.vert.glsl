#version 460

layout(location = 0) in vec3 inPosition;

layout(push_constant) uniform CameraBlock {
  mat4 viewProjection;
} camera;

void main() {
  gl_Position = camera.viewProjection * vec4(inPosition, 1.0);
}


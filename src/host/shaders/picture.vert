#version 450
// Positions are video memory pixels; w keeps textures straight in perspective.
layout(location = 0) in vec3 at;
layout(location = 1) in vec3 color;
layout(location = 2) in vec2 uv;
layout(location = 3) in uvec4 how;
layout(location = 0) out vec3 outColor;
layout(location = 1) out vec2 outUv;
layout(location = 2) flat out uvec4 outHow;
void main() {
  gl_Position = vec4((at.x / 512.0 - 1.0) * at.z, (1.0 - at.y / 256.0) * at.z, 0.5 * at.z, at.z);
  outColor = color; outUv = uv; outHow = how;
}

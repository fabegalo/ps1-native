#version 450
// Positions are video memory pixels; w keeps textures straight in perspective.
layout(location = 0) in vec3 at;
layout(location = 1) in vec3 color;
layout(location = 2) in vec2 uv;
layout(location = 3) in uvec4 how;
layout(location = 4) in vec3 first;
layout(location = 5) in vec3 second;
layout(location = 6) in vec3 third;
layout(location = 7) in uvec4 beside;
layout(location = 8) in uvec2 last;
layout(location = 0) out vec3 outColor;
layout(location = 1) out vec2 outUv;
layout(location = 2) flat out uvec4 outHow;
layout(location = 3) out vec3 outFirst;
layout(location = 4) out vec3 outSecond;
layout(location = 5) out vec3 outThird;
layout(location = 6) flat out uvec4 outBeside;
layout(location = 7) flat out uvec2 outLast;
void main() {
  gl_Position = vec4((at.x / 512.0 - 1.0) * at.z, (1.0 - at.y / 256.0) * at.z, 0.5 * at.z, at.z);
  outColor = color; outUv = uv; outHow = how;
  outFirst = first; outSecond = second; outThird = third; outBeside = beside; outLast = last;
}

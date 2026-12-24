#version 450
#extension GL_GOOGLE_include_directive : require
// Shows the displayed part of the enhanced picture, or of the original video memory.
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 2, binding = 1) uniform usampler2D memory;
layout(set = 3, binding = 0) uniform Screen { ivec4 area; vec4 info; };   // info: kind (0 enhanced, 1 original, 2 original in 24-bit colour), scale, output size
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;

#include "memory.glsl"

void main() {
  if (info.x > 0.5) {
    // Rounded so that whole pixels stay exact on every card.
    vec2 p = floor((uv * vec2(area.zw) - 0.5) * 256.0 + 0.5) / 256.0, f = fract(p); ivec2 i = ivec2(floor(p));
    result = vec4(mix(mix(original(i), original(i + ivec2(1, 0)), f.x), mix(original(i + ivec2(0, 1)), original(i + ivec2(1, 1)), f.x), f.y), 1.0); return;
  }
  vec2 size = vec2(area.zw) * info.y, whole = vec2(1024.0, 512.0) * info.y, ratio = size / info.zw;
  ivec2 taps = clamp(ivec2(ceil(ratio - 0.01)), ivec2(1), ivec2(8)); vec3 sum = vec3(0.0);
  for (int y = 0; y < taps.y; y++) for (int x = 0; x < taps.x; x++) {
    vec2 p = uv * size + ((vec2(float(x), float(y)) + 0.5) / vec2(taps) - 0.5) * ratio;
    sum += textureLod(picture, (clamp(p, vec2(0.5), size - 0.5) + vec2(area.xy) * info.y) / whole, 0.0).rgb;
  }
  result = vec4(sum / float(taps.x * taps.y), 1.0);
}

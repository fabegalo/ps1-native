#version 450
#extension GL_GOOGLE_include_directive : require
// Shows the displayed part of the enhanced picture, or of the original video memory.
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 2, binding = 1) uniform usampler2D memory;
layout(set = 3, binding = 0) uniform Screen { ivec4 area; vec4 info; };   // info: kind (0 enhanced, 0.25 one in between that was drawn smaller, 1 original, 2 original in 24-bit colour, 3 film), scale, output size
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;

#include "memory.glsl"

// Catmull-Rom between the pixels of the film.
vec4 cubic(float f) { return vec4(((-0.5 * f + 1.0) * f - 0.5) * f, (1.5 * f - 2.5) * f * f + 1.0, ((-1.5 * f + 2.0) * f + 0.5) * f, (0.5 * f - 0.5) * f * f); }

void main() {
  if (info.x > 2.5) {
    vec2 p = uv * vec2(area.zw) - 0.5, f = fract(p); ivec2 i = ivec2(floor(p)); vec4 x = cubic(f.x), y = cubic(f.y); vec3 sum = vec3(0.0);
    for (int n = 0; n < 4; n++) for (int m = 0; m < 4; m++) sum += x[m] * y[n] * texelFetch(picture, clamp(i + ivec2(m - 1, n - 1), ivec2(0), area.zw - 1), 0).rgb;
    result = vec4(clamp(sum, 0.0, 1.0), 1.0); return;
  }
  if (info.x > 0.5) {
    // Rounded so that whole pixels stay exact on every card.
    vec2 p = floor((uv * vec2(area.zw) - 0.5) * 256.0 + 0.5) / 256.0, f = fract(p); ivec2 i = ivec2(floor(p));
    result = vec4(mix(mix(original(i), original(i + ivec2(1, 0)), f.x), mix(original(i + ivec2(0, 1)), original(i + ivec2(1, 1)), f.x), f.y), 1.0); return;
  }
  vec2 size = vec2(area.zw) * info.y, whole = vec2(1024.0, 512.0) * info.y, ratio = size / info.zw;
  ivec2 taps = clamp(ivec2(ceil(ratio - 0.01)), ivec2(1), ivec2(8)); vec3 sum = vec3(0.0);
  // The blend between pixels softens a smaller picture more. Its points lie closer together, so that it is as sharp as the others.
  vec2 spread = info.x > 0.0 ? min(sqrt(max(vec2(0.0), 0.095 - 1.0 / (6.0 * ratio * ratio)) * 12.0 / max(vec2(0.01), 1.0 - 1.0 / vec2(taps * taps))), vec2(1.0)) : vec2(1.0);
  for (int y = 0; y < taps.y; y++) for (int x = 0; x < taps.x; x++) {
    vec2 p = uv * size + ((vec2(float(x), float(y)) + 0.5) / vec2(taps) - 0.5) * ratio * spread;
    sum += textureLod(picture, (clamp(p, vec2(0.5), size - 0.5) + vec2(area.xy) * info.y) / whole, 0.0).rgb;
  }
  result = vec4(sum / float(taps.x * taps.y), 1.0);
}

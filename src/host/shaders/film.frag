#version 450
#extension GL_GOOGLE_include_directive : require
// A film at its own resolution, without the marks of its compression. The decoder works on blocks of 8 by 8 pixels
// and keeps one colour for every 2 by 2, so edges show between the blocks and colours come in squares.
layout(set = 2, binding = 0) uniform sampler2D unused;
layout(set = 2, binding = 1) uniform usampler2D memory;
layout(set = 3, binding = 0) uniform Film { ivec4 area; vec4 info; ivec4 grid; };   // info.x as in memory.glsl; grid: where a block starts, and 1 for a film or 0 for a still picture
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
#include "memory.glsl"

float bright(ivec2 p) { return dot(original(p), vec3(0.299, 0.587, 0.114)); }
// One line of pixels across the nearest edge between two blocks, a to d on this pixel's side, e and f on the other.
// Small steps between two calm sides come from the compression. Larger ones belong to the picture.
float joined(float a, float b, float c, float d, float e, float f, int away, float here) {
  float step = abs(d - e), calm = max(abs(c - d), abs(e - f)); float part = (1.0 - smoothstep(0.05, 0.10, step)) * (1.0 - smoothstep(0.015, 0.04, calm));
  float smoothed = away == 0 ? (b + 2.0 * c + 2.0 * d + 2.0 * e + f) / 8.0 : away == 1 ? (b + c + d + e) / 4.0 : (2.0 * a + 3.0 * b + c + d + e) / 8.0;
  return mix(here, smoothed, part);
}
float along(ivec2 p) {
  int at = (p.x - grid.x) & 7, away = min(at, 7 - at); float here = bright(p); if (away > 2) return here;
  ivec2 side = ivec2(at < 4 ? -1 : 1, 0), edge = p + side * away;
  return joined(bright(edge - 3 * side), bright(edge - 2 * side), bright(edge - side), bright(edge), bright(edge + side), bright(edge + 2 * side), away, here);
}
float luma(ivec2 p) {
  int at = (p.y - grid.y) & 7, away = min(at, 7 - at); float here = along(p); if (away > 2) return here;
  ivec2 side = ivec2(0, at < 4 ? -1 : 1), edge = p + side * away;
  return joined(along(edge - 3 * side), along(edge - 2 * side), along(edge - side), along(edge), along(edge + side), along(edge + 2 * side), away, here);
}
// The colour of 2 by 2 pixels and their brightness.
vec3 cell(ivec2 c) {
  vec3 sum = vec3(0.0); for (int n = 0; n < 4; n++) sum += original(c * 2 + (grid.xy & 1) + ivec2(n & 1, n >> 1));
  sum /= 4.0; float y = dot(sum, vec3(0.299, 0.587, 0.114)); return vec3(sum.r - y, sum.b - y, y);
}

void main() {
  ivec2 p = ivec2(uv * vec2(area.zw)); vec3 here = original(p);
  if (grid.z == 0 || here == vec3(0.0)) { result = vec4(here, 1.0); return; }        // black bars stay black
  vec2 t = (vec2(p - (grid.xy & 1)) + 0.5) / 2.0 - 0.5, f = fract(t); ivec2 c = ivec2(floor(t));
  // Blended with the colours beside it, most with those of the same brightness: they belong to the same thing.
  float y = luma(p), total = 0.0; vec2 colour = vec2(0.0);
  for (int n = 0; n < 4; n++) {
    ivec2 o = ivec2(n & 1, n >> 1); vec3 k = cell(c + o); float w = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y) * (0.02 + exp(-50.0 * (k.z - y) * (k.z - y)));
    colour += k.xy * w; total += w;
  }
  colour /= total;
  result = vec4(clamp(vec3(y + colour.x, y - (0.299 * colour.x + 0.114 * colour.y) / 0.587, y + colour.y), 0.0, 1.0), 1.0);
}

#version 450
// Shows the displayed part of the enhanced picture, or of the original video memory.
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 2, binding = 1) uniform sampler2D memory;
layout(set = 3, binding = 0) uniform Screen { ivec4 area; vec4 info; };   // info: kind (0 enhanced, 1 original, 2 original in 24-bit colour), scale, output size
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;

uint word(int x, int y) { return uint(texelFetch(memory, ivec2(x & 1023, y & 511), 0).r * 65535.0 + 0.5); }
uint octet(int at, int y) { return word(at >> 1, y) >> uint((at & 1) * 8) & 255u; }
vec3 original(ivec2 p) {
  p = clamp(p, ivec2(0), area.zw - 1); int y = area.y + p.y;
  if (info.x > 1.5) { int at = area.x * 2 + p.x * 3; return vec3(float(octet(at, y)), float(octet(at + 1, y)), float(octet(at + 2, y))) / 255.0; }
  uint t = word(area.x + p.x, y); return vec3(float(t & 31u), float(t >> 5 & 31u), float(t >> 10 & 31u)) / 31.0;
}

void main() {
  if (info.x > 0.5) {
    vec2 p = uv * vec2(area.zw) - 0.5, f = fract(p); ivec2 i = ivec2(floor(p));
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

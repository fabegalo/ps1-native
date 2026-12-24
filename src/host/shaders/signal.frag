#version 450
#extension GL_GOOGLE_include_directive : require
// Television, step 1: the signal the console sends, one row for every line and 1024 samples along it.
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 2, binding = 1) uniform usampler2D memory;
layout(set = 3, binding = 0) uniform Signal {
  ivec4 area;
  vec4 info;      // kind of picture as in screen.frag, its scale, cable (0 RGB, 1 NTSC composite, 2 PAL composite), rows between two lines of a field
  vec4 wave;      // colour subcarrier: cycles per sample, per line and at the first line of this frame; softness of the encoder's colour in samples
};
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
#include "memory.glsl"

// Average colour of the picture over one sample.
vec3 source(int x, int row) {
  float from = float(x) * float(area.z) / 1024.0, to = float(x + 1) * float(area.z) / 1024.0;
  if (info.x > 0.5) { int a = int(from), b = int(to); return a == b ? original(ivec2(a, row)) : mix(original(ivec2(a, row)), original(ivec2(b, row)), clamp((to - float(b)) / (to - from), 0.0, 1.0)); }
  int across = max(1, int(ceil((to - from) * info.y * 0.5))), down = max(1, int(info.y) / 2); vec3 sum = vec3(0.0);
  vec2 low = vec2(area.xy) * info.y + 0.5, high = vec2(area.xy + area.zw) * info.y - 0.5;
  for (int j = 0; j < down; j++) for (int i = 0; i < across; i++) {
    vec2 at = vec2(float(area.x) + mix(from, to, (float(i) + 0.5) / float(across)), float(area.y + row) + (float(j) + 0.5) / float(down)) * info.y;
    sum += textureLod(picture, clamp(at, low, high) / (vec2(1024.0, 512.0) * info.y), 0.0).rgb;
  }
  return sum / float(across * down);
}
vec2 chroma(vec3 c) { float y = dot(c, vec3(0.299, 0.587, 0.114)); return vec2(0.493 * (c.b - y), 0.877 * (c.r - y)); }

void main() {
  ivec2 at = ivec2(uv * vec2(1024.0, float(area.w))); vec3 here = source(at.x, at.y);
  if (info.z < 0.5) { result = vec4(here, 1.0); return; }
  vec2 c = vec2(0.0); float total = 0.0;
  for (int k = -6; k <= 6; k++) { float w = exp(-0.5 * float(k * k) / (wave.w * wave.w)); total += w; if (at.x + k >= 0 && at.x + k < 1024) c += w * chroma(source(at.x + k, at.y)); }
  c /= total;
  int line = at.y / int(info.w); float turn = 6.28318531 * fract(float(at.x) * wave.x + fract(float(line) * wave.y + wave.z)), side = info.z > 1.5 && (line & 1) == 1 ? -1.0 : 1.0;
  result = vec4(dot(here, vec3(0.299, 0.587, 0.114)) + c.x * sin(turn) + side * c.y * cos(turn), 0.0, 0.0, 1.0);
}

#version 450
// One pixel of the enhanced picture. The blend unit computes colour + alpha * background.
// The depth buffer holds the console's mask bit: 1 is unmasked, a masked pixel holds the number of its primitive.
layout(set = 2, binding = 0) uniform sampler2D memory;    // the original video memory
layout(set = 2, binding = 1) uniform sampler2D before;    // enhanced picture before a copy
layout(location = 0) in vec3 color;
layout(location = 1) in vec2 uv;
layout(location = 2) flat in uvec4 how;                   // page, flags and clut; texture window and dithering; texture limits; mask number
layout(location = 0) out vec4 result;

const uint Textured = 1u << 9, Raw = 1u << 10, SetMask = 1u << 11, OnlyOpaque = 1u << 12, OnlySemi = 1u << 13, Restore = 1u << 14, Semi = 1u << 15, Copy = 1u << 31, Dithered = 1u << 20;

uint word(int x, int y) { return uint(texelFetch(memory, ivec2(x & 1023, y & 511), 0).r * 65535.0 + 0.5); }
vec3 unpack(uint t) { return vec3(float(t & 31u), float(t >> 5 & 31u), float(t >> 10 & 31u)); }

uint texel(ivec2 at) {
  uint page = how.x, window = how.y;
  int mx = int(window & 31u) << 3, my = int(window >> 5 & 31u) << 3, ox = int(window >> 10 & 31u) << 3, oy = int(window >> 15 & 31u) << 3;
  int u = (at.x & 255 & ~mx) | (ox & mx), v = (at.y & 255 & ~my) | (oy & my);
  int row = int(page >> 4 & 1u) * 256 + v, base = int(page & 15u) * 64, cx = int(page >> 16 & 63u) * 16, cy = int(page >> 22 & 511u);
  uint depth = page >> 7 & 3u;
  if (depth == 0u) return word(cx + int(word(base + (u >> 2), row) >> uint((u & 3) * 4) & 15u), cy);
  if (depth == 1u) return word(cx + int(word(base + (u >> 1), row) >> uint((u & 1) * 8) & 255u), cy);
  return word(base + u, row);
}

void main() {
  uint flags = how.x; vec3 c = color / 248.0; bool masked = (flags & SetMask) != 0u, semi = (flags & Semi) != 0u; ivec2 at = ivec2(floor(uv));
  if ((flags & Restore) != 0u) {
    uint t = word(at.x, at.y); masked = masked || t >> 15 != 0u; semi = false;
    if ((flags & Copy) != 0u) { ivec2 size = textureSize(before, 0); int scale = size.x / 1024; c = texelFetch(before, ivec2(floor(uv * float(scale))), 0).rgb; } else c = unpack(t) / 31.0;
  } else if ((flags & Textured) != 0u) {
    if (how.z != 0xff00ff00u) at = clamp(at, ivec2(int(how.z & 255u), int(how.z >> 16 & 255u)), ivec2(int(how.z >> 8 & 255u), int(how.z >> 24)));
    uint t = texel(at); if (t == 0u) discard;
    bool bit = t >> 15 != 0u; masked = masked || bit; semi = semi && bit;
    c = (flags & Raw) != 0u ? unpack(t) / 31.0 : unpack(t) * color / (128.0 * 31.0);
  }
  if ((flags & (semi ? OnlyOpaque : OnlySemi)) != 0u) discard;
  // Dithering and rounding down darken the original by half a step on average. The smooth colour keeps that brightness.
  if ((how.y & Dithered) != 0u) c -= 4.0 / 248.0;
  c = clamp(c, 0.0, 1.0);
  uint kind = flags >> 5 & 3u;
  result = !semi ? vec4(c, 0.0) : kind == 0u ? vec4(c * 0.5, 0.5) : kind == 3u ? vec4(c * 0.25, 1.0) : vec4(c, 1.0);
  gl_FragDepth = masked ? uintBitsToFloat(how.w) : 1.0;
}

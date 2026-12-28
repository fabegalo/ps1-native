#version 450
// One pixel of the enhanced picture. The blend unit computes colour + alpha * background.
// The depth buffer holds the console's mask bit: 1 is unmasked, a masked pixel holds the number of its primitive.
layout(set = 2, binding = 0) uniform usampler2D memory;    // the original video memory
layout(set = 2, binding = 1) uniform sampler2D before;    // enhanced picture before a copy
layout(location = 0) in vec3 color;
layout(location = 1) in vec2 uv;
layout(location = 2) flat in uvec4 how;                   // page, flags and clut; texture window, dithering, smoothing and samples of a pixel (1 for 2, 2 for 4); texture limits; mask number
layout(location = 3) in vec3 first;                       // for each side: texels from it, up to 1 where another picture goes on there, and the place in that picture
layout(location = 4) in vec3 second;
layout(location = 5) in vec3 third;
layout(location = 6) flat in uvec4 beside;                // page, flags and clut, and texture limits, of the pictures beside the first two sides
layout(location = 7) flat in uvec2 last;                  // and beside the third
layout(location = 0) out vec4 result;

const uint Textured = 1u << 9, Raw = 1u << 10, SetMask = 1u << 11, OnlyOpaque = 1u << 12, OnlySemi = 1u << 13, Restore = 1u << 14, Semi = 1u << 15, Copy = 1u << 31, Dithered = 1u << 20, Smooth = 1u << 21, Samples = 22u, Pattern = 1u << 24;

uint word(int x, int y) { return texelFetch(memory, ivec2(x & 1023, y & 511), 0).r; }
vec3 unpack(uint t) { return vec3(float(t & 31u), float(t >> 5 & 31u), float(t >> 10 & 31u)); }

uint texel(ivec2 at, uint page) {
  uint window = how.y;
  int mx = int(window & 31u) << 3, my = int(window >> 5 & 31u) << 3, ox = int(window >> 10 & 31u) << 3, oy = int(window >> 15 & 31u) << 3;
  int u = (at.x & 255 & ~mx) | (ox & mx), v = (at.y & 255 & ~my) | (oy & my);
  int row = int(page >> 4 & 1u) * 256 + v, base = int(page & 15u) * 64, cx = int(page >> 16 & 63u) * 16, cy = int(page >> 22 & 511u);
  uint depth = page >> 7 & 3u;
  if (depth == 0u) return word(cx + int(word(base + (u >> 2), row) >> uint((u & 3) * 4) & 15u), cy);
  if (depth == 1u) return word(cx + int(word(base + (u >> 1), row) >> uint((u & 1) * 8) & 255u), cy);
  return word(base + u, row);
}

uint limited(ivec2 at) {
  // Without limits a nearest texel may go around the page. A blend never does: the other side is another part of the picture.
  if (how.z != 0xff00ff00u || (how.y & Smooth) != 0u) at = clamp(at, ivec2(int(how.z & 255u), int(how.z >> 16 & 255u)), ivec2(int(how.z >> 8 & 255u), int(how.z >> 24)));
  return texel(at, how.x);
}

// Sums of weighted texels: colour, weight of the visible ones, and of those with the translucent bit.
vec3 total = vec3(0.0); float seen = 0.0, bits = 0.0;
void gather(ivec2 at, float weight) {
  uint t = limited(at); if (t == 0u) return;
  total += unpack(t) * weight; seen += weight; if (t >> 15 != 0u) bits += weight;
}
// Catmull-Rom: exact in the middle of each texel, so nothing gets softer than its neighbours require.
vec4 cubic(float f) { return vec4(((-0.5 * f + 1.0) * f - 0.5) * f, (1.5 * f - 2.5) * f * f + 1.0, ((-1.5 * f + 2.0) * f + 0.5) * f, (0.5 * f - 0.5) * f * f); }
void between(vec2 p) {
  vec2 q = floor(p - 0.5), f = p - 0.5 - q; ivec2 i = ivec2(q);
  vec4 x = cubic(f.x), y = cubic(f.y); for (int n = 0; n < 4; n++) for (int m = 0; m < 4; m++) gather(i + ivec2(m - 1, n - 1), x[m] * y[n]);
}

// The four texels around a point, for each of the points that a small pixel covers.
void around(vec2 p, float weight) {
  vec2 q = floor(p - 0.5), f = p - 0.5 - q; ivec2 i = ivec2(q);
  for (int n = 0; n < 4; n++) { ivec2 o = ivec2(n & 1, n >> 1); gather(i + o, weight * (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y)); }
}

// The picture beside this one, where the two meet.
vec4 joined = vec4(0.0);
void join(vec3 side, uint page, uint limits, float most) {
  float part = (1.0 - smoothstep(0.0, 1.0, side.x)) * most; if (part <= 0.0) return;
  vec2 q = floor(side.yz - 0.5), f = side.yz - 0.5 - q; ivec2 i = ivec2(q);
  for (int n = 0; n < 4; n++) {
    ivec2 o = ivec2(n & 1, n >> 1); uint t = texel(clamp(i + o, ivec2(int(limits & 255u), int(limits >> 16 & 255u)), ivec2(int(limits >> 8 & 255u), int(limits >> 24))), page);
    if (t != 0u) joined += vec4(unpack(t), 1.0) * (part * (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y));
  }
}

// The same between pixels of the original memory, inside the area that was written.
vec3 pixels(vec2 p) {
  vec2 q = floor(p - 0.5), f = p - 0.5 - q; ivec2 i = ivec2(q); ivec2 low = ivec2(how.y & 0xffffu, how.z & 0xffffu), high = ivec2(how.y >> 16, how.z >> 16); vec3 sum = vec3(0.0);
  vec4 x = cubic(f.x), y = cubic(f.y); for (int n = 0; n < 4; n++) for (int m = 0; m < 4; m++) { ivec2 at = clamp(i + ivec2(m - 1, n - 1), low, high); sum += unpack(word(at.x, at.y)) * x[m] * y[n]; }
  return sum;
}

void main() {
  gl_SampleMask[0] = -1;
  vec2 across = dFdx(uv), down = dFdy(uv);
  uint flags = how.x; vec3 c = color / 248.0; bool masked = (flags & SetMask) != 0u, semi = (flags & Semi) != 0u; ivec2 at = ivec2(floor(uv));
  if ((flags & Restore) != 0u) {
    uint t = word(at.x, at.y); masked = masked || t >> 15 != 0u; semi = false;
    if ((flags & Copy) != 0u) { ivec2 size = textureSize(before, 0); int scale = size.x / 1024; c = texelFetch(before, ivec2(floor(uv * float(scale))), 0).rgb; } else c = (how.y != 0u ? pixels(uv) : unpack(t)) / 31.0;
  } else if ((flags & Textured) != 0u) {
    vec3 found; bool bit;
    if ((how.y & Smooth) != 0u) {
      // Far surfaces show many texels in one pixel, and their average does not glitter. Near ones blend neighbours.
      // A slanted one is far in one direction only, and stays sharp in the other.
      int nx = int(clamp(ceil(length(across) - 0.01), 1.0, 8.0)), ny = int(clamp(ceil(length(down) - 0.01), 1.0, 8.0)); if (nx * ny > 16) { nx = min(nx, 4); ny = min(ny, 4); }
      if (nx * ny == 1) between(uv);
      else for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) around(uv + across * ((float(x) + 0.5) / float(nx) - 0.5) + down * ((float(y) + 0.5) / float(ny) - 0.5), 1.0 / float(nx * ny));
      // Transparent texels give no colour. The outline runs where half of the weight is visible, and covers a part of the samples there.
      // In a far surface the weight itself is the part of the pixel that is covered.
      uint samples = how.y >> Samples & 3u; float slope = clamp(fwidth(seen), 0.001, 1.0);
      if (samples == 0u) { if (seen < 0.5) discard; }
      else {
        int covered = int((nx * ny == 1 ? clamp((seen - 0.5) / slope + 0.5, 0.0, 1.0) : seen) * float(1u << samples) + 0.5); if (covered == 0) discard;
        gl_SampleMask[0] = (1 << covered) - 1;
      }
      // Scenery is made of many small pictures side by side. Each blends only its own texels, which would leave a line where two of them meet.
      if (min(first.x, min(second.x, third.x)) < 1.0) {
        float most = clamp(2.0 - max(length(across), length(down)), 0.0, 1.0);
        join(first, beside.x, beside.y, most); join(second, beside.z, beside.w, most); join(third, last.x, last.y, most);
      }
      found = (clamp(total / seen, 0.0, 31.0) + joined.rgb) / (1.0 + joined.a); bit = bits * 2.0 >= seen;
    } else { uint t = limited(at); if (t == 0u) discard; found = unpack(t); bit = t >> 15 != 0u; }
    masked = masked || bit; semi = semi && bit;
    c = (flags & Raw) != 0u ? found / 31.0 : found * color / (128.0 * 31.0);
  }
  if ((flags & (semi ? OnlyOpaque : OnlySemi)) != 0u) discard;
  // Dithering and rounding down darken the original by half a step on average. The smooth colour keeps that brightness.
  if ((flags & Restore) == 0u && (how.y & Dithered) != 0u) {
    if ((how.y & Pattern) == 0u) c -= 4.0 / 248.0;
    else {   // the original pattern, one dot for each of its pixels
      const int offsets[16] = int[16](-4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2); ivec2 dot_ = ivec2(gl_FragCoord.xy) / (textureSize(before, 0).x / 1024);
      c = floor((floor(clamp(c * 248.0, 0.0, 255.0) + 0.02) + float(offsets[(dot_.y & 3) * 4 + (dot_.x & 3)])) / 8.0) / 31.0;
    }
  }
  c = clamp(c, 0.0, 1.0);
  uint kind = flags >> 5 & 3u;
  result = !semi ? vec4(c, 0.0) : kind == 0u ? vec4(c * 0.5, 0.5) : kind == 3u ? vec4(c * 0.25, 1.0) : vec4(c, 1.0);
  gl_FragDepth = masked ? uintBitsToFloat(how.w) : 1.0;
}

#version 450
// Makes a picture larger than it was drawn, along the edges it finds. This is the EASU part of AMD FidelityFX Super Resolution 1.0
// (Copyright (c) 2021 Advanced Micro Devices, Inc., MIT licence, see THIRD_PARTY_NOTICES.md), written again without its macros.
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 3, binding = 0) uniform Upscale { vec4 info; };      // size of the picture inside its texture
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;

vec3 at(ivec2 p) { return texelFetch(picture, clamp(p, ivec2(0), ivec2(info.xy) - 1), 0).rgb; }
float luma(vec3 c) { return c.b * 0.5 + c.r * 0.5 + c.g; }

// Direction and length of an edge around one pixel c: a above, b left, d right, e below.
void edge(inout vec2 dir, inout float len, float w, float a, float b, float c, float d, float e) {
  vec2 along = vec2(d - b, e - a), most = max(max(abs(vec2(d, e) - c), abs(c - vec2(b, a))), vec2(1.0 / 32768.0)), part = clamp(abs(along) / most, 0.0, 1.0);
  dir += along * w; len += dot(part * part, vec2(w));
}
void tap(inout vec4 sum, vec2 off, vec2 dir, vec2 len, float lobe, float limit, vec3 c) {
  vec2 v = vec2(dot(off, dir), dot(off, vec2(-dir.y, dir.x))) * len; float d = min(dot(v, v), limit), base = 0.4 * d - 1.0, window = lobe * d - 1.0;
  float w = (25.0 / 16.0 * base * base - 9.0 / 16.0) * window * window; sum += vec4(c, 1.0) * w;
}

void main() {
  vec2 pp = uv * info.xy - 0.5, fp = floor(pp); pp -= fp; ivec2 o = ivec2(fp);
  vec3 b = at(o + ivec2(0, -1)), c = at(o + ivec2(1, -1)), e = at(o + ivec2(-1, 0)), f = at(o), g = at(o + ivec2(1, 0)), h = at(o + ivec2(2, 0));
  vec3 i = at(o + ivec2(-1, 1)), j = at(o + ivec2(0, 1)), k = at(o + ivec2(1, 1)), l = at(o + ivec2(2, 1)), n = at(o + ivec2(0, 2)), m = at(o + ivec2(1, 2));
  float bL = luma(b), cL = luma(c), eL = luma(e), fL = luma(f), gL = luma(g), hL = luma(h), iL = luma(i), jL = luma(j), kL = luma(k), lL = luma(l), nL = luma(n), mL = luma(m);
  vec2 dir = vec2(0.0); float len = 0.0;
  edge(dir, len, (1.0 - pp.x) * (1.0 - pp.y), bL, eL, fL, gL, jL); edge(dir, len, pp.x * (1.0 - pp.y), cL, fL, gL, hL, kL);
  edge(dir, len, (1.0 - pp.x) * pp.y, fL, iL, jL, kL, nL); edge(dir, len, pp.x * pp.y, gL, jL, kL, lL, mL);
  float size = dot(dir, dir); dir = size < 1.0 / 32768.0 ? vec2(1.0, 0.0) : dir / sqrt(size);
  len *= 0.5; len *= len; float stretch = 1.0 / max(abs(dir.x), abs(dir.y)); vec2 shape = vec2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len); float lobe = 0.5 - 0.29 * len, limit = 1.0 / lobe;
  vec4 sum = vec4(0.0);
  tap(sum, vec2(0.0, -1.0) - pp, dir, shape, lobe, limit, b); tap(sum, vec2(1.0, -1.0) - pp, dir, shape, lobe, limit, c); tap(sum, vec2(-1.0, 1.0) - pp, dir, shape, lobe, limit, i);
  tap(sum, vec2(0.0, 1.0) - pp, dir, shape, lobe, limit, j); tap(sum, -pp, dir, shape, lobe, limit, f); tap(sum, vec2(-1.0, 0.0) - pp, dir, shape, lobe, limit, e);
  tap(sum, vec2(1.0, 1.0) - pp, dir, shape, lobe, limit, k); tap(sum, vec2(2.0, 1.0) - pp, dir, shape, lobe, limit, l); tap(sum, vec2(2.0, 0.0) - pp, dir, shape, lobe, limit, h);
  tap(sum, vec2(1.0, 0.0) - pp, dir, shape, lobe, limit, g); tap(sum, vec2(1.0, 2.0) - pp, dir, shape, lobe, limit, m); tap(sum, vec2(0.0, 2.0) - pp, dir, shape, lobe, limit, n);
  result = vec4(clamp(sum.rgb / sum.a, min(min(f, g), min(j, k)), max(max(f, g), max(j, k))), 1.0);
}

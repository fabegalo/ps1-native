// The displayed area read from the original video memory. Expects memory, area and info.x: 1 for 15-bit colour, 2 for 24-bit.
uint word(int x, int y) { return texelFetch(memory, ivec2(x & 1023, y & 511), 0).r; }
uint octet(int at, int y) { return word(at >> 1, y) >> uint((at & 1) * 8) & 255u; }
vec3 original(ivec2 p) {
  p = clamp(p, ivec2(0), area.zw - 1); int y = area.y + p.y;
  if (info.x > 1.5) { int at = area.x * 2 + p.x * 3; return vec3(float(octet(at, y)), float(octet(at + 1, y)), float(octet(at + 2, y))) / 255.0; }
  uint t = word(area.x + p.x, y); return vec3(float(t & 31u), float(t >> 5 & 31u), float(t >> 10 & 31u)) / 31.0;
}

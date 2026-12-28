// Arithmetic adapted from ares (ISC), ares/ps1/cpu/interpreter-gte.cpp at 99a40a48. See THIRD_PARTY_NOTICES.md.
#include "gte.h"
#include <algorithm>
#include <array>
#include <bit>

namespace {
struct Vec { s32 x, y, z; };
struct Vec64 { s64 x, y, z; };
struct Mat { Vec a, b, c; };

constexpr auto Reciprocal = [] {
  std::array<u8, 257> t{};
  for (int n = 0; n < 256; n++) t[n] = (u8)std::max(0, (0x40000 / (n + 0x100) + 1) / 2 - 0x101);
  return t;
}();

s16 low(u32 v) { return (s16)v; }
s16 high(u32 v) { return (s16)(v >> 16); }
s64 wrap44(s64 v) { return (s64)((u64)v << 20) >> 20; }

struct Unit {
  Gte& g; u32 flag = 0; int sf; bool lm;
  Unit(Gte& gte, u32 command) : g(gte), sf(command >> 19 & 1 ? 12 : 0), lm(command >> 10 & 1) {}

  Vec vertex(u32 n) const { return {low(g.d[n * 2]), high(g.d[n * 2]), low(g.d[n * 2 + 1])}; }
  Vec ir() const { return {low(g.d[9]), low(g.d[10]), low(g.d[11])}; }
  Vec control(u32 n) const { return {(s32)g.c[n], (s32)g.c[n + 1], (s32)g.c[n + 2]}; }
  Mat matrix(u32 n) const {
    const u32* c = g.c + n;
    return {{low(c[0]), high(c[0]), low(c[1])}, {high(c[1]), low(c[2]), high(c[2])}, {low(c[3]), high(c[3]), low(c[4])}};
  }
  Vec color(u32 rgb) const { return {s32(rgb & 255) << 4, s32(rgb >> 8 & 255) << 4, s32(rgb >> 16 & 255) << 4}; }
  s32 ir0() const { return low(g.d[8]); }

  s64 check(u32 n, s64 v) {
    int bits = n ? 43 : 31;
    if (v >= s64(1) << bits) flag |= n ? 1u << (31 - n) : 1u << 16;
    if (v < -(s64(1) << bits)) flag |= n ? 1u << (28 - n) : 1u << 15;
    return v;
  }
  s64 extend(u32 n, s64 v) { return wrap44(check(n, v)); }
  s32 saturate(u32 n, s32 v, bool positive) {
    s32 lo = n == 0 || positive ? 0 : -0x8000, hi = n ? 0x7fff : 0x1000;
    if (v < lo || v > hi) flag |= n ? 1u << (25 - n) : 1u << 12;
    return std::clamp(v, lo, hi);
  }
  s64 mac(u32 n, s64 v) {
    check(n, v);
    if (n) v >>= sf;
    g.d[24 + n] = (u32)v;
    return v;
  }
  void setIr(u32 n, s32 v, bool positive) { g.d[8 + n] = (u32)saturate(n, v, positive); }
  void macIr(u32 n, s64 v, bool positive) { setIr(n, (s32)mac(n, v), positive); }
  void macIr(Vec64 v, bool positive) { macIr(1, v.x, positive); macIr(2, v.y, positive); macIr(3, v.z, positive); }

  s64 row(u32 n, s32 t, Vec m, Vec v) {
    return extend(n, extend(n, extend(n, (s64(t) * 4096) + m.x * v.x) + m.y * v.y) + s64(m.z) * v.z);
  }
  Vec64 multiply(const Mat& m, Vec v, Vec t) { return {row(1, t.x, m.a, v), row(2, t.y, m.b, v), row(3, t.z, m.c, v)}; }

  u32 divide(u32 h, u32 z) {
    if (z * 2 <= h) { flag |= 1u << 17; return 0x1ffff; }
    u32 shift = std::countl_zero((u16)z);
    u64 n = (u64)h << shift; u32 divisor = (z << shift) | 0x8000;
    s32 x = 0x101 + Reciprocal[((divisor & 0x7fff) + 0x40) >> 7];
    s32 e = (s32(divisor) * -x + 0x80) >> 8;
    u32 inverse = u32(x * (0x20000 + e) + 0x80) >> 8;
    return std::min<u32>(0x1ffff, u32((n * inverse + 0x8000) >> 16));
  }
  void pushColor() {
    u32 rgb = 0;
    for (u32 n = 0; n < 3; n++) {
      s32 v = (s32)g.d[25 + n] >> 4;
      if (v < 0 || v > 255) flag |= 1u << (21 - n);
      rgb |= u32(std::clamp(v, 0, 255)) << (8 * n);
    }
    g.d[20] = g.d[21]; g.d[21] = g.d[22]; g.d[22] = rgb | (g.d[6] & 0xff000000);
  }
  s32 screen(s64 v, u32 bit) {
    s32 s = (s32)(v >> 16);
    if (s < -1024 || s > 1023) flag |= 1u << bit;
    return std::clamp(s, -1024, 1023);
  }

  void perspective(Vec v, bool last) {
    const u32 earlier = flag; flag = 0;
    Vec64 p = multiply(matrix(0), v, control(5));
    macIr(1, p.x, lm); macIr(2, p.y, lm); mac(3, p.z);
    s32 z = (s32)(p.z >> 12);
    saturate(3, z, false);                         // the flag ignores sf and lm; the value does not
    g.d[11] = (u32)std::clamp((s32)g.d[27], lm ? 0 : -0x8000, 0x7fff);
    if (z < 0 || z > 0xffff) flag |= 1u << 18;
    g.d[16] = g.d[17]; g.d[17] = g.d[18]; g.d[18] = g.d[19]; g.d[19] = (u32)std::clamp(z, 0, 0xffff);
    s64 q = divide((u16)g.c[26], g.d[19]);
    s32 x = screen(check(0, (q * low(g.d[9]) * g.across >> 12) + (s32)g.c[24]), 14);
    s32 y = screen(check(0, q * low(g.d[10]) + (s32)g.c[25]), 13);
    g.d[12] = g.d[13]; g.d[13] = g.d[14]; g.d[14] = (u16)x | (u32)y << 16;
    if (g.precise && sf && z > 0 && z <= 0xffff && !(flag & (1u << 13 | 1u << 14 | 1u << 17 | 1u << 23 | 1u << 24))) {
      // The same projection without rounding, which also drops a part of the position before dividing.
      u32 seen = 0; for (u32 n = 0; n < 8; n++) seen = (seen ^ g.c[n]) * 0x9e3779b1u, seen ^= seen >> 15;
      seen = (seen & ~3u) | 1 | (g.across != 4096 ? Precise::Room : 0);
      double scale = double((u16)g.c[26]) / double(p.z), fx = (s32)g.c[24] / 65536.0 + double(p.x) * scale * g.across / 4096, fy = (s32)g.c[25] / 65536.0 + double(p.y) * scale;
      g.precise->add(g.d[14], std::clamp(float(fx), float(x) - 1, float(x) + 2), std::clamp(float(fy), float(y) - 1, float(y) + 2), float(double(p.z) / 4096), !(g.c[5] | g.c[6] | g.c[7]) && !((v.x | v.y | v.z) & 7), false, ((u32(u16(v.x)) | u32(u16(v.y)) << 16) * 0x9e3779b1u ^ u32(u16(v.z)) * 0x85ebca6bu) | 1, seen);
    }
    flag |= earlier;
    if (last) setIr(0, (s32)(mac(0, q * low(g.c[27]) + (s32)g.c[28]) >> 12), true);
  }
  // Blend a scaled base towards the far colour by IR0.
  void depth(Vec64 base) {
    Vec far = control(21);
    macIr({far.x * s64(4096) - base.x, far.y * s64(4096) - base.y, far.z * s64(4096) - base.z}, false);
    Vec i = ir(); s64 f = ir0();
    macIr({base.x + f * i.x, base.y + f * i.y, base.z + f * i.z}, lm);
    pushColor();
  }
  static Vec64 product(Vec a, Vec b) { return {s64(a.x) * b.x, s64(a.y) * b.y, s64(a.z) * b.z}; }
  static Vec64 widen(Vec a) { return {a.x * s64(4096), a.y * s64(4096), a.z * s64(4096)}; }
  void light() { macIr(multiply(matrix(16), ir(), control(13)), lm); }
  void normal(Vec v, int mode) {
    macIr(multiply(matrix(8), v, {0, 0, 0}), lm);
    light();
    if (mode == 2) return depth(product(color(g.d[6]), ir()));
    if (mode == 1) macIr(product(color(g.d[6]), ir()), lm);
    pushColor();
  }
  void transform(u32 command) {
    u32 t = command >> 13 & 3, v = command >> 15 & 3, m = command >> 17 & 3;
    Vec vec = v == 3 ? ir() : vertex(v), tr = t == 3 ? Vec{0, 0, 0} : control(t == 0 ? 5 : t == 1 ? 13 : 21);
    Mat mat;
    if (m < 3) mat = matrix(m * 8);
    else {
      s32 r = s32(g.d[6] & 255) << 4, a = low(g.c[1]), b = low(g.c[2]);
      mat = {{-r, r, ir0()}, {a, a, a}, {b, b, b}};
    }
    if (t != 2) return macIr(multiply(mat, vec, tr), lm);
    // Far colour translation: the first partial sum only affects flags.
    const Vec* rows[] = {&mat.a, &mat.b, &mat.c}; s32 far[] = {tr.x, tr.y, tr.z}; s64 out[3];
    for (u32 n = 0; n < 3; n++) {
      setIr(n + 1, (s32)(extend(n + 1, far[n] * s64(4096) + rows[n]->x * vec.x) >> sf), false);
      out[n] = extend(n + 1, extend(n + 1, rows[n]->y * vec.y) + s64(rows[n]->z) * vec.z);
    }
    macIr({out[0], out[1], out[2]}, lm);
  }
  void average(u32 first, s32 scale) {
    s64 sum = 0;
    for (u32 n = first; n < 20; n++) sum += g.d[n];
    s64 z = mac(0, scale * sum) >> 12;
    if (z < 0 || z > 0xffff) flag |= 1u << 18;
    g.d[7] = (u32)std::clamp<s64>(z, 0, 0xffff);
  }
};
}  // namespace

u32 Gte::readData(u32 n) const {
  if (n == 15) return d[14];
  if (n == 28 || n == 29) {
    u32 v = 0;
    for (u32 i = 0; i < 3; i++) v |= u32(std::clamp((s32)d[9 + i] / 0x80, 0, 31)) << (5 * i);
    return v;
  }
  return d[n];
}

void Gte::writeData(u32 n, u32 v) {
  switch (n) {
  case 1: case 3: case 5: case 8: case 9: case 10: case 11: d[n] = (u32)low(v); break;
  case 7: case 16: case 17: case 18: case 19: d[n] = (u16)v; break;
  case 15: d[12] = d[13]; d[13] = d[14]; d[14] = v; break;
  case 28: for (u32 i = 0; i < 3; i++) d[9 + i] = (v >> (5 * i) & 31) * 0x80; break;
  case 29: case 31: break;
  case 30: d[30] = v; d[31] = std::countl_zero(v >> 31 ? ~v : v); break;
  default: d[n] = v;
  }
}

void Gte::writeControl(u32 n, u32 v) {
  switch (n) {
  case 4: case 12: case 20: case 26: case 27: case 29: case 30: c[n] = (u32)low(v); break;
  case 31: c[31] = (v & 0x7ffff000) | (v & 0x7f87e000 ? 0x80000000 : 0); break;
  default: c[n] = v;
  }
}

void Gte::run(u32 command) {
  Unit u(*this, command);
  switch (command & 63) {
  case 0x01: u.perspective(u.vertex(0), true); break;
  case 0x30: for (u32 n = 0; n < 3; n++) u.perspective(u.vertex(n), n == 2); break;
  case 0x06: {
    s64 x0 = low(d[12]), y0 = high(d[12]), x1 = low(d[13]), y1 = high(d[13]), x2 = low(d[14]), y2 = high(d[14]);
    u.mac(0, x0 * y1 + x1 * y2 + x2 * y0 - x0 * y2 - x1 * y0 - x2 * y1); break;
  }
  case 0x0c: {
    Vec i = u.ir(); s64 a = low(c[0]), b = low(c[2]), e = low(c[4]);
    u.macIr({b * i.z - e * i.y, e * i.x - a * i.z, a * i.y - b * i.x}, u.lm); break;
  }
  case 0x10: u.depth(Unit::widen(u.color(d[6]))); break;
  case 0x11: u.depth(Unit::widen(u.ir())); break;
  case 0x12: u.transform(command); break;
  case 0x13: u.normal(u.vertex(0), 2); break;
  case 0x14: u.light(); u.depth(Unit::product(u.color(d[6]), u.ir())); break;
  case 0x16: for (u32 n = 0; n < 3; n++) u.normal(u.vertex(n), 2); break;
  case 0x1b: u.normal(u.vertex(0), 1); break;
  case 0x1c: u.light(); u.macIr(Unit::product(u.color(d[6]), u.ir()), u.lm); u.pushColor(); break;
  case 0x1e: u.normal(u.vertex(0), 0); break;
  case 0x20: for (u32 n = 0; n < 3; n++) u.normal(u.vertex(n), 0); break;
  case 0x28: u.macIr(Unit::product(u.ir(), u.ir()), u.lm); break;
  case 0x29: u.depth(Unit::product(u.color(d[6]), u.ir())); break;
  case 0x2a: for (u32 n = 0; n < 3; n++) u.depth(Unit::widen(u.color(d[20]))); break;
  case 0x2d: u.average(17, low(c[29])); break;
  case 0x2e: u.average(16, low(c[30])); break;
  case 0x3d: { Vec i = u.ir(); s64 f = u.ir0(); u.macIr({f * i.x, f * i.y, f * i.z}, u.lm); u.pushColor(); break; }
  case 0x3e: {
    Vec i = u.ir(); s64 f = u.ir0(), k = s64(1) << u.sf;
    u.macIr({(s32)d[25] * k + f * i.x, (s32)d[26] * k + f * i.y, (s32)d[27] * k + f * i.z}, u.lm); u.pushColor(); break;
  }
  case 0x3f: for (u32 n = 0; n < 3; n++) u.normal(u.vertex(n), 1); break;
  default: break;                                  // undefined encodings leave registers unchanged
  }
  c[31] = u.flag | (u.flag & 0x7f87e000 ? 0x80000000 : 0);
}

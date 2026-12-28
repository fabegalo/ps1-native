// Original GPU: software rasteriser on console VRAM.
// Edge walking and attribute gradients adapted from ares (ISC), ares/ps1/gpu/renderer.cpp at 99a40a48.
#include "gpu.h"
#include <algorithm>
#include <cstdlib>
#include <utility>

namespace {
s32 wrap11(s32 v) { return (s32)((u32)v << 21) >> 21; }
constexpr s32 Dither[4][4] = {{-4, 0, -3, 1}, {2, -2, 3, -1}, {-3, 1, -4, 0}, {3, -1, 2, -2}};
u16 pack(s32 r, s32 g, s32 b) {
  return u16(std::clamp(r, 0, 255) >> 3 | std::clamp(g, 0, 255) >> 3 << 5 | std::clamp(b, 0, 255) >> 3 << 10);
}
}  // namespace

u32 Gpu::length(u32 op) {
  switch (op >> 5) {
  case 1: { u32 n = op & 8 ? 4 : 3; return n * (op & 4 ? 2 : 1) + (op & 16 ? n : 1); }
  case 2: return op & 16 ? 4 : 3;
  case 3: return 2 + (op & 4 ? 1 : 0) + (op & 0x18 ? 0 : 1);
  case 4: return 4;
  case 5: case 6: return 3;
  default: return op == 2 ? 3 : 1;
  }
}

u32 Gpu::status(bool oddLine) const {
  return (page & 0x7ff) | maskBits << 11 | (interlaced() && oddField ? 0 : 1u << 13) | (page >> 11 & 1) << 15 |
         (mode >> 6 & 1) << 16 | (mode & 0x3f) << 17 | u32(displayOff) << 23 | u32(irq) << 24 |
         (dmaDirection ? 1u : 0) << 25 | 1u << 26 | u32(out.active) << 27 | 1u << 28 | dmaDirection << 29 | u32(oddLine) << 31;
}

void Gpu::gp1(u32 w) {
  switch (w >> 24 & 0x3f) {
  case 0: page = window = maskBits = 0; left = top = right = bottom = offsetX = offsetY = 0; displayOff = true;
          dmaDirection = start = mode = 0; rangeX = 0xc60260; rangeY = 0x3fc10; irq = false; [[fallthrough]];
  case 1: have = need = 0; polyline = false; if (in.active) received(); in.active = false; break;
  case 2: irq = false; break;
  case 3: displayOff = w & 1; break;
  case 4: dmaDirection = w & 3; break;
  case 5: start = w & 0x7ffff; break;
  case 6: rangeX = w & 0xffffff; break;
  case 7: rangeY = w & 0xfffff; break;
  case 8: mode = w & 0xff; break;
  default:
    if ((w >> 24 & 0x30) == 0x10) switch (w & 7) {
      case 2: latch = window & 0xfffff; break;
      case 3: latch = left | top << 10; break;
      case 4: latch = right | bottom << 10; break;
      case 5: latch = (offsetX & 0x7ff) | (offsetY & 0x7ff) << 11; break;
    }
  }
}

void Gpu::store(u16 value) {
  u16& p = vram[((in.y + in.cy) & 511) * 1024 + ((in.x + in.cx) & 1023)];
  if (!(maskBits & 2 && p & 0x8000)) p = value | (maskBits & 1) << 15;
  if (++in.cx == in.w) { in.cx = 0; if (++in.cy == in.h) { in.active = false; received(); } }
}
void Gpu::received() { if (u32 rows = std::min(in.h, in.cy + (in.cx ? 1 : 0)); follower && rows) follower->written(in.x, in.y, in.w, rows, maskBits); }

u32 Gpu::read() {
  if (!out.active) return latch;
  u32 v = 0;
  for (u32 half = 0; half < 2 && out.active; half++) {
    v |= u32(vram[((out.y + out.cy) & 511) * 1024 + ((out.x + out.cx) & 1023)]) << (16 * half);
    if (++out.cx == out.w) { out.cx = 0; if (++out.cy == out.h) out.active = false; }
  }
  return latch = v;
}

void Gpu::gp0(u32 w) {
  if (in.active) { store((u16)w); if (in.active) store((u16)(w >> 16)); return; }
  if (polyline) {
    if ((w & 0xf000f000) == 0x50005000) { polyline = false; return; }
    if (polyShaded && !polyHasColor) { polyColor = w; polyHasColor = true; return; }
    Vertex v{wrap11((s32)w), wrap11((s32)(w >> 16)), s32(polyColor & 255), s32(polyColor >> 8 & 255), s32(polyColor >> 16 & 255), 0, 0};
    line(polyLast, v, polyShaded, polySemi); polyLast = v; polyHasColor = false; return;
  }
  if (!have) need = length(w >> 24);
  fifo[have++] = w;
  if (have == need) { have = 0; execute(); }
}

void Gpu::execute() {
  u32 w = fifo[0], op = w >> 24;
  switch (op >> 5) {
  case 1: primitives++; return polygon();
  case 2: {
    primitives++;
    bool shaded = op & 16; u32 c1 = shaded ? fifo[2] : w, p1 = fifo[shaded ? 3 : 2];
    auto vertex = [](u32 c, u32 p) { return Vertex{wrap11((s32)p), wrap11((s32)(p >> 16)), s32(c & 255), s32(c >> 8 & 255), s32(c >> 16 & 255), 0, 0}; };
    Vertex a = vertex(w, fifo[1]), b = vertex(c1, p1);
    line(a, b, shaded, op & 2);
    if (op & 8) { polyline = true; polyShaded = shaded; polySemi = op & 2; polyLast = b; polyColor = w; polyHasColor = false; }
    return;
  }
  case 3: primitives++; return rectangle();
  case 4: return copy();
  case 5: case 6: {
    Transfer t{fifo[1] & 1023, fifo[1] >> 16 & 511, ((fifo[2] & 0xffff) - 1 & 1023) + 1, ((fifo[2] >> 16) - 1 & 511) + 1, 0, 0, true};
    (op >> 5 == 5 ? in : out) = t; return;
  }
  }
  switch (op) {
  case 0x02: return fill();
  case 0x1f: irq = true; return;
  case 0xe1: page = w & 0x3fff; return;
  case 0xe2: window = w & 0xfffff; return;
  case 0xe3: left = w & 1023; top = w >> 10 & 511; return;
  case 0xe4: right = w & 1023; bottom = w >> 10 & 511; return;
  case 0xe5: offsetX = wrap11((s32)w); offsetY = wrap11((s32)(w >> 11)); return;
  case 0xe6: maskBits = w & 3; return;
  }
}

void Gpu::fill() {
  u16 c = pack(fifo[0] & 255, fifo[0] >> 8 & 255, fifo[0] >> 16 & 255);
  u32 x = fifo[1] & 0x3f0, y = fifo[1] >> 16 & 511, w = ((fifo[2] & 1023) + 15) & ~15u, h = fifo[2] >> 16 & 511;
  if (follower && w && h) follower->fill(x, y, w, h, fifo[0] & 0xffffff);
  for (u32 j = 0; j < h; j++) if (!skipLine(y + j))
    for (u32 i = 0; i < w; i++) vram[((y + j) & 511) * 1024 + ((x + i) & 1023)] = c;
}

void Gpu::copy() {
  u32 sx = fifo[1] & 1023, sy = fifo[1] >> 16 & 511, dx = fifo[2] & 1023, dy = fifo[2] >> 16 & 511;
  u32 w = ((fifo[3] & 0xffff) - 1 & 1023) + 1, h = ((fifo[3] >> 16) - 1 & 511) + 1; u16 row[1024];
  bool smears = dy > sy && dy < sy + h && (dx - sx & 1023) < w | (sx - dx & 1023) < w;   // later rows read what earlier rows wrote
  if (follower && !smears) follower->copy(sx, sy, dx, dy, w, h, maskBits);
  for (u32 j = 0; j < h; j++) {
    for (u32 i = 0; i < w; i++) row[i] = vram[((sy + j) & 511) * 1024 + ((sx + i) & 1023)];
    for (u32 i = 0; i < w; i++) {
      u16& p = vram[((dy + j) & 511) * 1024 + ((dx + i) & 1023)];
      if (!(maskBits & 2 && p & 0x8000)) p = row[i] | (maskBits & 1) << 15;
    }
  }
  if (follower && smears) follower->written(dx, dy, w, h, maskBits);
}

u16 Gpu::blend(u16 back, u16 front, u32 kind) {
  s32 out = 0;
  for (int s = 0; s < 15; s += 5) {
    s32 b = back >> s & 31, f = front >> s & 31;
    s32 v = kind == 0 ? (b + f) >> 1 : kind == 1 ? b + f : kind == 2 ? b - f : b + (f >> 2);
    out |= std::clamp(v, 0, 31) << s;
  }
  return (u16)out;
}

inline u16 Gpu::texel(u32 u, u32 v) const {
  u32 mx = (window & 31) << 3, my = (window >> 5 & 31) << 3, ox = (window >> 10 & 31) << 3, oy = (window >> 15 & 31) << 3;
  u = (u & 255 & ~mx) | (ox & mx); v = (v & 255 & ~my) | (oy & my);
  const u16* row = &vram[(((page >> 4 & 1) * 256 + v) & 511) * 1024]; u32 base = (page & 15) * 64;
  const u16* pal_ = &vram[(clut >> 6 & 511) * 1024]; u32 cx = (clut & 63) * 16;
  switch (page >> 7 & 3) {
  case 0: return pal_[(cx + (row[(base + (u >> 2)) & 1023] >> ((u & 3) * 4) & 15)) & 1023];
  case 1: return pal_[(cx + (row[(base + (u >> 1)) & 1023] >> ((u & 1) * 8) & 255)) & 1023];
  default: return row[(base + u) & 1023];
  }
}

inline void Gpu::plot(s32 x, s32 y, u16 color, bool semi, bool masked) {
  u16& p = vram[y * 1024 + x];
  if (maskBits & 2 && p & 0x8000) return;
  if (semi) color = blend(p, color, page >> 5 & 3);
  p = (color & 0x7fff) | u16(masked || maskBits & 1) << 15;
}

template<bool Tex, bool Raw, bool Semi, bool Shade> void Gpu::triangle(Vertex v0, Vertex v1, Vertex v2) {
  auto area2 = [](const Vertex& a, const Vertex& b, const Vertex& c) { return (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y); };
  auto [x0, x1] = std::minmax({v0.x, v1.x, v2.x}); auto [y0, y1] = std::minmax({v0.y, v1.y, v2.y});
  if (x1 - x0 >= 1024 || y1 - y0 >= 512) return;
  s32 signedArea = area2(v0, v1, v2), area = std::abs(signedArea);
  if (!area) return;
  Vertex a = v0, b = v1, c = v2;
  if (signedArea < 0) std::swap(b, c);
  struct Delta { s64 x, y; };
  auto delta = [&](s32 p, s32 q, s32 r) {
    s64 x = s64(b.y - c.y) * p + s64(c.y - a.y) * q + s64(a.y - b.y) * r, y = s64(c.x - b.x) * p + s64(a.x - c.x) * q + s64(b.x - a.x) * r;
    return Delta{(x * 4096) / area, (y * 4096) / area};
  };
  Delta dr{}, dg{}, db{}, du{}, dv{};
  if constexpr (Shade) { dr = delta(a.r, b.r, c.r); dg = delta(a.g, b.g, c.g); db = delta(a.b, b.b, c.b); }
  if constexpr (Tex) { du = delta(a.u, b.u, c.u); dv = delta(a.v, b.v, c.v); }
  // The leftmost vertex anchors the attributes, with ties resolved as the hardware does.
  Vertex s0 = v0, s1 = v1, s2 = v2;
  if (s1.y < s0.y) std::swap(s0, s1);
  if (s2.y < s1.y) std::swap(s1, s2);
  if (s1.y < s0.y) std::swap(s0, s1);
  if (signedArea < 0) std::swap(s0, s2);
  if (s1.x < s0.x) std::swap(s0, s1);
  if (s2.x < s1.x) std::swap(s1, s2);
  if (s1.x < s0.x) std::swap(s0, s1);
  s32 baseX = wrap11(s0.x + offsetX), baseY = wrap11(s0.y + offsetY);

  struct Edge { s64 x = 0, step = 0; s32 y = 0; };
  auto edge = [](const Vertex& from, const Vertex& to) {
    Edge e; if (from.y == to.y) return e;
    e.y = from.y; e.x = s64(from.x) * (1 << 20) | ((1 << 20) - 1);
    e.step = s64(to.x - from.x) * (1 << 20) / std::abs(to.y - from.y);
    if (e.step < 0) e.step--;
    if (to.y < from.y) e.step = -e.step;
    return e;
  };
  auto span = [&](s32 y, s32 xa, s32 xb) {
    s32 sy = baseY + (y - s0.y); if (sy < top || sy > bottom || skipLine(sy)) return;
    s32 sx = wrap11(xa + offsetX), skip = std::max(0, left - sx), width = std::min(xb - xa - skip, right + 1 - (sx + skip));
    if (width <= 0) return;
    sx += skip; s64 ox = sx - baseX, oy = sy - baseY;
    auto at = [&](s32 base, Delta d) { return s64(base) * 4096 + 2048 + d.x * ox + d.y * oy; };
    s64 r = at(s0.r, dr), g = at(s0.g, dg), bl = at(s0.b, db), u = at(s0.u, du), v = at(s0.v, dv);
    const bool dither = (page & 0x200) && (Shade ? !(Tex && Raw) : Tex && !Raw);
    pixels += width;
    for (s32 i = 0; i < width; i++, sx++, r += dr.x, g += dg.x, bl += db.x, u += du.x, v += dv.x) {
      s32 cr = Shade ? std::clamp<s32>(s32(r >> 12), 0, 255) : v0.r, cg = Shade ? std::clamp<s32>(s32(g >> 12), 0, 255) : v0.g,
          cb = Shade ? std::clamp<s32>(s32(bl >> 12), 0, 255) : v0.b;
      u16 color; bool semi = Semi, masked = false;
      if constexpr (Tex) {
        u16 t = texel(u32(u >> 12), u32(v >> 12)); if (!t) continue;
        masked = t >> 15; semi = Semi && masked;
        if constexpr (Raw) { plot(sx, sy, t & 0x7fff, semi, masked); continue; }
        cr = std::min(255, cr * ((t & 31) << 3) >> 7); cg = std::min(255, cg * ((t >> 5 & 31) << 3) >> 7); cb = std::min(255, cb * ((t >> 10 & 31) << 3) >> 7);
      }
      if (dither) { s32 d = Dither[sy & 3][sx & 3]; color = pack(cr + d, cg + d, cb + d); } else color = pack(cr, cg, cb);
      plot(sx, sy, color, semi, masked);
    }
  };
  auto part = [&](s32 from, s32 to, const Edge& l, const Edge& r) {
    bool up = to < from;
    for (s32 row = from; row != to; row += up ? -1 : 1) {
      s32 y = row - up; s64 xa = l.x + l.step * (y - l.y), xb = r.x + r.step * (y - r.y);
      if (xa < xb) span(y, s32(xa >> 20), s32(xb >> 20));
    }
  };
  Vertex t0 = a, t1 = b, t2 = c;
  if (t1.y < t0.y) std::swap(t0, t1);
  if (t2.y < t1.y) std::swap(t1, t2);
  if (t1.y < t0.y) std::swap(t0, t1);
  bool minorLeft = area2(t0, t1, t2) < 0;
  auto half = [&](s32 from, s32 to, const Edge& minor, const Edge& major) { minorLeft ? part(from, to, minor, major) : part(from, to, major, minor); };
  if (s0.y == t0.y) { Edge m = edge(t0, t2); half(t0.y, t1.y, edge(t0, t1), m); half(t1.y, t2.y, edge(t1, t2), m); }
  else if (s0.y == t2.y) { Edge m = edge(t2, t0); half(t2.y, t1.y, edge(t2, t1), m); half(t1.y, t0.y, edge(t1, t0), m); }
  else { Edge m = edge(t0, t2); half(t1.y, t2.y, edge(t1, t2), m); half(t1.y, t0.y, edge(t1, t0), m); }
}

// Which of the outermost texels the console never shows, because the right and bottom edges are not drawn and small shapes skip some:
// 1 the lowest u, 2 the highest, 4 the lowest v, 8 the highest. There may be anything in them, such as a dark line between pictures.
static u8 hiddenTexels(const s32 (&x)[3], const s32 (&y)[3], const s32 (&u)[3], const s32 (&v)[3]) {
  const double area = double(x[1] - x[0]) * (y[2] - y[0]) - double(x[2] - x[0]) * (y[1] - y[0]); if (area == 0) return 0;
  auto slope = [&](const s32 (&a)[3], double& dx, double& dy) { dx = (double(a[1] - a[0]) * (y[2] - y[0]) - double(a[2] - a[0]) * (y[1] - y[0])) / area; dy = (double(x[1] - x[0]) * (a[2] - a[0]) - double(x[2] - x[0]) * (a[1] - a[0])) / area; };
  double ux, uy, vx, vy; slope(u, ux, uy); slope(v, vx, vy);
  const auto [u0, u1] = std::minmax({u[0], u[1], u[2]}); const auto [v0, v1] = std::minmax({v[0], v[1], v[2]}); const auto [top, bottom] = std::minmax({y[0], y[1], y[2]});
  u8 hidden = u8((u1 > u0 ? 3 : 0) | (v1 > v0 ? 12 : 0)); bool any = false;
  for (s32 row = top; row < bottom && (hidden || !any); row++) {
    double l = 1e9, r = -1e9;
    for (u32 i = 0; i < 3; i++) { const u32 j = (i + 1) % 3; if (y[i] == y[j] || row < std::min(y[i], y[j]) || row > std::max(y[i], y[j])) continue; const double at = x[i] + double(x[j] - x[i]) * (row - y[i]) / (y[j] - y[i]); l = std::min(l, at); r = std::max(r, at); }
    const s32 first = s32(std::ceil(l - 1e-6)), last = s32(std::ceil(r - 1e-6)) - 1; if (last < first) continue;
    any = true;
    for (s32 at : {first, last}) {
      const double a = u[0] + ux * (at - x[0]) + uy * (row - y[0]) + 0.5, b = v[0] + vx * (at - x[0]) + vy * (row - y[0]) + 0.5;
      if (a < u0 + 1) hidden &= u8(~1); if (a >= u1) hidden &= u8(~2); if (b < v0 + 1) hidden &= u8(~4); if (b >= v1) hidden &= u8(~8);
    }
  }
  return any ? hidden : u8(0);
}

void Gpu::drawTriangle(u32 op, Vertex a, Vertex b, Vertex c, const Precise::Point* const* exact, const float* depth, bool all) {
  using Fn = void (Gpu::*)(Vertex, Vertex, Vertex);
  #define ROW(T, R) &Gpu::triangle<T, R, false, false>, &Gpu::triangle<T, R, false, true>, &Gpu::triangle<T, R, true, false>, &Gpu::triangle<T, R, true, true>
  static constexpr Fn table[] = {ROW(false, false), ROW(false, false), ROW(true, false), ROW(true, true)};
  #undef ROW
  if (follower) {
    auto [x0, x1] = std::minmax({a.x, b.x, c.x}); auto [y0, y1] = std::minmax({a.y, b.y, c.y});
    if (x1 - x0 < 1024 && y1 - y0 < 512) {
      s32 mx = wrap11(x0 + offsetX) - x0, my = wrap11(y0 + offsetY) - y0; Follower::Vertex v[3]; const Vertex* from[] = {&a, &b, &c};
      for (int i = 0; i < 3; i++) { auto& p = *from[i]; auto& k = op & 16 ? p : a; v[i] = {float(p.x + mx), float(p.y + my), 1, float(k.r), float(k.g), float(k.b), float(p.u), float(p.v)}; if (exact && exact[i]) { v[i].x = exact[i]->x + float(mx); v[i].y = exact[i]->y + float(my); v[i].id = exact[i]->id; v[i].order = exact[i]->order; if (depth) v[i].w = depth[i]; } }
      auto d = drawing(op & 4, op & 1, op & 2, !(op & 16), op & 4 ? !(op & 1) : op & 16); d.placed = exact != nullptr; d.all = all; for (int i = 0; exact && i < 3; i++) d.room |= exact[i] && exact[i]->seen & Precise::Room; d.sure = all; for (int i = 0; exact && i < 3; i++) d.sure &= exact[i] && exact[i]->seen && !(exact[i]->seen & Precise::Room) == !d.room; if (op & 4) d.hidden = hiddenTexels({a.x, b.x, c.x}, {a.y, b.y, c.y}, {a.u, b.u, c.u}, {a.v, b.v, c.v}); follower->triangle(d, v);
    }
  }
  (this->*table[(op & 4 ? 8 : 0) | (op & 1 ? 4 : 0) | (op & 2) | (op >> 4 & 1)])(a, b, c);
}

void Gpu::polygon() {
  u32 op = fifo[0] >> 24, n = op & 8 ? 4 : 3, i = 0, color = fifo[0], at[4]; Vertex v[4]; const Precise::Point* exact[4]; bool known = false, straight = false, all = false; float depth[4];
  for (u32 k = 0; k < n; k++) {
    if (!k || op & 16) color = fifo[i++];
    u32 p = at[k] = fifo[i++]; v[k] = {wrap11((s32)p), wrap11((s32)(p >> 16)), s32(color & 255), s32(color >> 8 & 255), s32(color >> 16 & 255), 0, 0};
    if (op & 4) {
      u32 t = fifo[i++]; v[k].u = t & 255; v[k].v = t >> 8 & 255;
      if (k == 0) clut = t >> 16;
      if (k == 1) page = (page & ~0x9ffu) | (t >> 16 & 0x9ff);
    }
  }
  if (follower && precise) {
    // A game may cut a shape and calculate new corners itself. Those it kept stay where the neighbouring shapes have them.
    u32 found = precise->find(at, n, exact);
    if (n == 4 && found == 3 && op & 4) { s32 uv[4][2]; for (u32 k = 0; k < 4; k++) uv[k][0] = v[k].u, uv[k][1] = v[k].v; found += precise->fourth(at, uv, exact); }
    precise->picture(start); precise->join(exact, n);
    bool upright = n == 4 && v[0].y == v[1].y && v[2].y == v[3].y && v[0].x == v[2].x && v[1].x == v[3].x;
    all = found == n; known = all || (found && !upright); straight = all && Precise::depths(exact, n, depth);   // an upright rectangle is flat art that met the position by chance
  }
  drawTriangle(op, v[0], v[1], v[2], known ? exact : nullptr, straight ? depth : nullptr, all);
  if (n == 4) drawTriangle(op, v[1], v[2], v[3], known ? exact + 1 : nullptr, straight ? depth + 1 : nullptr, all);
}

void Gpu::rectangle() {
  u32 op = fifo[0] >> 24, i = 2, w, h; bool tex = op & 4, raw = op & 1, semi = op & 2; u32 u = 0, v = 0;
  if (tex) { u = fifo[i] & 255; v = fifo[i] >> 8 & 255; clut = fifo[i++] >> 16; }
  switch (op >> 3 & 3) { case 0: w = fifo[i] & 1023; h = fifo[i] >> 16 & 511; break; case 1: w = h = 1; break; case 2: w = h = 8; break; default: w = h = 16; }
  s32 x0 = wrap11(wrap11((s32)fifo[1]) + offsetX), y0 = wrap11(wrap11((s32)(fifo[1] >> 16)) + offsetY);
  s32 r = fifo[0] & 255, g = fifo[0] >> 8 & 255, b = fifo[0] >> 16 & 255; u16 flat = pack(r, g, b);
  bool flipX = page & 0x1000, flipY = page & 0x2000; if (flipX) u |= 1;
  if (follower && w && h) {
    float l = float(x0), t = float(y0), fw = float(w), fh = float(h), fr = float(r), fg = float(g), fb = float(b);
    float u0 = float(u) + (flipX ? 1 : 0), u1 = u0 + (flipX ? -fw : fw), v0 = float(v) + (flipY ? 1 : 0), v1 = v0 + (flipY ? -fh : fh);
    follower->quad(drawing(tex, raw, semi, true, false), {{l, t, 1, fr, fg, fb, u0, v0}, {l + fw, t, 1, fr, fg, fb, u1, v0}, {l, t + fh, 1, fr, fg, fb, u0, v1}, {l + fw, t + fh, 1, fr, fg, fb, u1, v1}});
  }
  for (s32 y = std::max(y0, top); y < std::min<s32>(y0 + (s32)h, bottom + 1); y++) {
    if (skipLine(y)) continue;
    u32 tv = flipY ? v - (y - y0) : v + (y - y0);
    for (s32 x = std::max(x0, left); x < std::min<s32>(x0 + (s32)w, right + 1); x++) {
      pixels++;
      if (!tex) { plot(x, y, flat, semi, false); continue; }
      u16 t = texel(flipX ? u - (x - x0) : u + (x - x0), tv); if (!t) continue;
      u16 c = raw ? t & 0x7fff : pack(r * ((t & 31) << 3) >> 7, g * ((t >> 5 & 31) << 3) >> 7, b * ((t >> 10 & 31) << 3) >> 7);
      plot(x, y, c, semi && t >> 15, t >> 15);
    }
  }
}

void Gpu::line(Vertex a, Vertex b, bool shaded, bool semi) {
  if (a.x > b.x || (a.x == b.x && a.y != b.y)) std::swap(a, b);
  s32 dx = b.x - a.x, dy = b.y - a.y, steps = std::max(std::abs(dx), std::abs(dy));
  if (std::abs(dx) >= 1024 || std::abs(dy) >= 512) return;
  if (follower) {
    // One pixel wide across the longer direction, from the start of the first pixel to the end of the last.
    float x0 = float(wrap11(a.x + offsetX)), y0 = float(wrap11(a.y + offsetY)), x1 = x0 + float(dx), y1 = y0 + float(dy), n = float(steps ? steps : 1); const Vertex& e = shaded ? b : a;
    u32 ids[2]{}; if (precise) { const u32 xy[] = {u32(a.x & 0x7ff) | u32(a.y & 0x7ff) << 16, u32(b.x & 0x7ff) | u32(b.y & 0x7ff) << 16}; const Precise::Point* p[2]; if (precise->find(xy, 2, p, false) == 2) ids[0] = p[0]->id, ids[1] = p[1]->id; }
    auto at = [&](float x, float y, const Vertex& c, u32 id) { return Follower::Vertex{x, y, 1, float(c.r), float(c.g), float(c.b), 0, 0, id}; };
    if (std::abs(dx) >= std::abs(dy)) { float s = float(dy) / n / 2; follower->quad(drawing(false, false, semi, !shaded, true), {at(x0, y0 - s, a, ids[0]), at(x1 + 1, y1 + s, e, ids[1]), at(x0, y0 - s + 1, a, ids[0]), at(x1 + 1, y1 + s + 1, e, ids[1])}); }
    else { float s = float(dx) / n / 2, up = dy < 0 ? 1.f : 0.f; follower->quad(drawing(false, false, semi, !shaded, true), {at(x0 - s, y0 + up, a, ids[0]), at(x0 - s + 1, y0 + up, a, ids[0]), at(x1 + s, y1 + 1 - up, e, ids[1]), at(x1 + s + 1, y1 + 1 - up, e, ids[1])}); }
  }
  auto step = [&](s32 d) -> s64 { if (!steps) return 0; s64 f = s64(d) * (s64(1) << 32); return f / steps + (f % steps ? (f > 0 ? 1 : -1) : 0); };
  s64 sx = step(dx), sy = step(dy), half = s64(1) << 31;
  s64 x = s64(a.x) * (s64(1) << 32) + half - 1024, y = s64(a.y) * (s64(1) << 32) + half - (sy < 0 ? 1024 : 0);
  for (s32 i = 0; i <= steps; i++, x += sx, y += sy) {
    s32 px = wrap11(s32(x >> 32) + offsetX), py = wrap11(s32(y >> 32) + offsetY);
    if (px < left || px > right || py < top || py > bottom || skipLine(py)) continue;
    s32 r = a.r, g = a.g, bl = a.b;
    if (shaded && steps) { r += (b.r - a.r) * i / steps; g += (b.g - a.g) * i / steps; bl += (b.b - a.b) * i / steps; }
    s32 d = page & 0x200 ? Dither[py & 3][px & 3] : 0;
    pixels++; plot(px, py, pack(r + d, g + d, bl + d), semi, false);
  }
}

Gpu::Display Gpu::display() const {
  u32 dot = dotClock(), x1 = rangeX & 0xfff, x2 = rangeX >> 12, y1 = rangeY & 0x3ff, y2 = rangeY >> 10;
  bool tall = (mode & 0x24) == 0x24;
  u32 w = x2 > x1 ? ((x2 - x1) / dot + 2) & ~3u : 0, h = (y2 > y1 ? y2 - y1 : 0) * (tall ? 2 : 1);
  return {start & 1023, start >> 10, std::min(w, 720u), std::min(h, 576u), displayOff, (mode & 0x10) != 0};
}

void Gpu::scanout(Frame& f) const {
  auto [sx, sy, width, height, off, deep] = display();
  f.width = width; f.height = height; f.pixels.assign(f.width * f.height, 0xff000000);
  if (off) return;
  for (u32 y = 0; y < f.height; y++) {
    const u16* row = &vram[((sy + y) & 511) * 1024]; u32* o = &f.pixels[y * f.width];
    for (u32 x = 0; x < f.width; x++) {
      if (deep) {
        u32 at = sx * 2 + x * 3; auto byte = [&](u32 n) { return u32(row[n >> 1 & 1023] >> (n & 1) * 8 & 255); };
        o[x] = 0xff000000 | byte(at) << 16 | byte(at + 1) << 8 | byte(at + 2);
      } else {
        u32 c = row[(sx + x) & 1023], r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
        o[x] = 0xff000000 | (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
      }
    }
  }
}

// Remembers where the geometry unit really placed each vertex. The console keeps whole pixels only and drops the
// depth, so shapes tremble and textures bend. Games pass the rounded position on in many ways, but the value
// itself reaches the GPU unchanged: that value finds the exact position again. Nothing the game reads changes.
#pragma once
#include "guest.h"
#include <stddef.h>
#include <vector>

struct Precise {
  struct Point { u32 key = ~0u, serial = 0, frame = 0; float x = 0, y = 0, w = 0; bool scaled = false, worked = false; };   // scaled: the game may have multiplied the vertex before projecting it; worked: see fourth()
  static constexpr u32 Ways = 4, Buckets = 1 << 15;
  std::vector<Point> points = std::vector<Point>(Ways * Buckets); u32 serial = 0, frame = 100;
  static constexpr u32 Reach = 4;                                        // frames before a position is forgotten, enough for games that draw every third frame
  u64 whole = 0, partial = 0, none = 0, completed = 0;                   // polygons by how many of their vertices were found; completed: whole after fourth()

  static u32 key(u32 xy) { return (xy & 0x7ff) | (xy >> 16 & 0x7ff) << 11; }
  Point* bucket(u32 k) { return &points[size_t(k * 0x9e3779b1u >> 17) * Ways]; }
  const Point* add(u32 xy, float x, float y, float w, bool scaled, bool worked = false) {
    u32 k = key(xy); Point* b = bucket(k); Point* to = b; serial++;
    for (u32 i = 0; i < Ways; i++) { if (b[i].key == k && b[i].x == x && b[i].y == y && b[i].w == w) { to = &b[i]; break; } if (serial - b[i].serial > serial - to->serial) to = &b[i]; }
    *to = {k, serial, frame, x, y, w, scaled, worked}; return to;
  }
  // Different vertices can share a pixel. Those of one polygon were calculated close together, so the closest group wins.
  u32 find(const u32* xy, u32 count, const Point** out) {
    const Point* found[4][Ways]; u32 n[4]{}, hits = 0;
    for (u32 v = 0; v < count; v++) {
      u32 k = key(xy[v]); const Point* b = bucket(k); out[v] = nullptr;
      for (u32 i = 0; i < Ways; i++) if (b[i].key == k && frame - b[i].frame <= (b[i].worked ? 0 : Reach)) found[v][n[v]++] = &b[i];
      hits += n[v] != 0;
    }
    u64 best = ~u64(0);
    for (u32 v = 0; v < count; v++) for (u32 i = 0; i < n[v]; i++) {
      const Point* pick[4]{}; u64 cost = 0;
      for (u32 o = 0; o < count; o++) { u32 least = ~0u; for (u32 j = 0; j < n[o]; j++) { u32 d = found[o][j]->serial - found[v][i]->serial; d = d >> 31 ? 0u - d : d; if (d < least) { least = d; pick[o] = found[o][j]; } } if (n[o]) cost += least; }
      if (cost < best) { best = cost; for (u32 o = 0; o < count; o++) out[o] = pick[o]; }
    }
    (hits == count ? whole : hits ? partial : none)++; return hits;
  }
  // Games split large surfaces to hide the bending of their textures, and calculate the point in the middle themselves,
  // often a little out of place. Where the texture is laid out as a parallelogram so is the surface, and three corners
  // give the fourth. It is remembered for this frame, so that the neighbouring shapes meet at the same point.
  bool fourth(const u32* xy, const s32 (*uv)[2], const Point** p) {
    u32 k = 0; while (k < 4 && p[k]) k++;
    if (k == 4) return false;
    const Point *a = p[k ^ 1], *b = p[k ^ 2], *c = p[3 - k]; if (!a || !b || !c || a->scaled || b->scaled || c->scaled) return false;
    for (u32 i = 0; i < 2; i++) { s32 off = uv[k ^ 1][i] + uv[k ^ 2][i] - uv[3 - k][i] - uv[k][i]; if (off < -1 || off > 1) return false; }
    if ((uv[k ^ 1][0] - uv[3 - k][0]) * (uv[k ^ 2][1] - uv[3 - k][1]) == (uv[k ^ 2][0] - uv[3 - k][0]) * (uv[k ^ 1][1] - uv[3 - k][1])) return false;   // the texture says nothing about the shape
    const float w = a->w + b->w - c->w; if (!(w > c->w / 8)) return false;
    const float x = (a->x * a->w + b->x * b->w - c->x * c->w) / w, y = (a->y * a->w + b->y * b->w - c->y * c->w) / w;
    const float dx = x - float(s32(xy[k] << 21) >> 21), dy = y - float(s32(xy[k] << 5) >> 21), all[4][2] = {{a->x, a->y}, {b->x, b->y}, {c->x, c->y}, {x, y}}; float size = 0;
    for (auto& q : all) for (auto& o : all) for (u32 i = 0; i < 2; i++) if (q[i] - o[i] > size) size = q[i] - o[i];
    const float reach = size * 0.75f + 1.5f; if (dx * dx + dy * dy > reach * reach) return false;      // bent on purpose, or another surface
    p[k] = add(xy[k], x, y, w, false, true); partial--; whole++; completed++; return true;
  }
  // Depths for a polygon whose corners were all found. Multiplying a vertex leaves its position alone and changes its
  // depth, and some games do that to near vertices only. The outline of a four-sided shape gives its depths as well.
  static bool depths(const Point* const* p, u32 count, float* w) {
    float least = p[0]->w; bool doubt = false;
    for (u32 i = 0; i < count; i++) { w[i] = p[i]->w; if (w[i] < least) least = w[i]; }
    for (u32 i = 0; i < count; i++) doubt |= p[i]->scaled && w[i] > least * 2.5f;
    if (!doubt) return true;
    if (count != 4) return false;
    auto cross = [&](u32 a, u32 b) { return (p[a]->x - p[3]->x) * (p[b]->y - p[3]->y) - (p[b]->x - p[3]->x) * (p[a]->y - p[3]->y); };
    float all = cross(1, 2); if (all > -1 && all < 1) return false;
    w[0] = 1; w[1] = cross(0, 2) / all; w[2] = cross(1, 0) / all; w[3] = w[1] + w[2] - 1;
    for (u32 i = 1; i < 4; i++) if (!(w[i] > 0.02f && w[i] < 50)) return false;
    for (u32 i = 0; i < 4; i++) w[i] *= p[0]->w;
    return true;
  }
};

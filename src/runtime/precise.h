// Remembers where the geometry unit really placed each vertex. The console keeps whole pixels only and drops the
// depth, so shapes tremble and textures bend. Games pass the rounded position on in many ways, but the value
// itself reaches the GPU unchanged: that value finds the exact position again. Nothing the game reads changes.
#pragma once
#include "guest.h"
#include <algorithm>
#include <cmath>
#include <stddef.h>
#include <utility>
#include <vector>

struct Precise {
  static constexpr u32 Room = 2;                                       // in seen: the unit made room for a wide picture
  struct Point { u32 key = ~0u, serial = 0, frame = 0; float x = 0, y = 0, w = 0; bool scaled = false, worked = false; u32 id = 0, order = 0, seen = 0; };   // scaled: the game may have multiplied the vertex before projecting it; worked: see fourth(); id: tells the point of the model it came from, 0 unknown; order: how many the unit had placed; seen: tells the position and direction from which the model was looked at
  static constexpr u32 Ways = 8, Buckets = 1 << 14;
  std::vector<Point> points = std::vector<Point>(Ways * Buckets); u32 serial = 0, frame = 100, placed = 0;
  static constexpr u32 Reach = 4;                                        // frames before a position is forgotten, enough for games that draw every third frame
  u64 whole = 0, partial = 0, none = 0, completed = 0;                   // polygons by how many of their vertices were found; completed: whole after fourth()

  static u32 key(u32 xy) { return (xy & 0x7ff) | (xy >> 16 & 0x7ff) << 11; }
  Point* bucket(u32 k) { return &points[size_t(k * 0x9e3779b1u >> 18) * Ways]; }
  const Point* add(u32 xy, float x, float y, float w, bool scaled, bool worked = false, u32 id = 0, u32 seen = 0) {
    u32 k = key(xy); Point* b = bucket(k); Point* to = b; serial++;
    for (u32 i = 0; i < Ways; i++) { if (b[i].key == k && b[i].x == x && b[i].y == y && b[i].w == w) { to = &b[i]; break; } if (serial - b[i].serial > serial - to->serial) to = &b[i]; }
    *to = {k, serial, frame, x, y, w, scaled, worked, id, worked ? 0 : ++placed, seen}; return to;
  }
  // Different vertices can share a pixel. Those of one polygon belong to one model, or were at least calculated close together: most
  // corners of the same model win, then the closest group. Another model's vertex would bring its depth and bend the texture for a moment.
  u32 find(const u32* xy, u32 count, const Point** out, bool polygon = true) {
    const Point* found[4][Ways]; u32 n[4]{}, hits = 0;
    for (u32 v = 0; v < count; v++) {
      u32 k = key(xy[v]); const Point* b = bucket(k); out[v] = nullptr;
      for (u32 i = 0; i < Ways; i++) if (b[i].key == k && frame - b[i].frame <= (b[i].worked ? 0 : Reach)) found[v][n[v]++] = &b[i];
      hits += n[v] != 0;
    }
    u64 best = ~u64(0);
    for (u32 v = 0; v < count; v++) for (u32 i = 0; i < n[v]; i++) {
      const Point* pick[4]{}; u64 cost = 0;
      for (u32 o = 0; o < count; o++) {
        u64 least = ~u64(0); for (u32 j = 0; j < n[o]; j++) { u32 d = found[o][j]->serial - found[v][i]->serial; d = d >> 31 ? 0u - d : d; const u64 c = d | u64(found[o][j]->seen != found[v][i]->seen) << 40; if (c < least) { least = c; pick[o] = found[o][j]; } }
        if (n[o]) cost += least;
      }
      if (cost < best) { best = cost; for (u32 o = 0; o < count; o++) out[o] = pick[o]; }
    }
    // A single corner of another model at quite another depth is a chance meeting: the right one was not calculated by the unit.
    if (hits > 2) for (u32 v = 0; v < count; v++) {
      if (!out[v]) continue;
      u32 same = 0, seen = 0; float low = 0, high = 0; bool one = true;
      for (u32 o = 0; o < count; o++) if (o != v && out[o]) { if (!same++) seen = out[o]->seen, low = high = out[o]->w; one &= out[o]->seen == seen; low = std::min(low, out[o]->w); high = std::max(high, out[o]->w); }
      if (one && out[v]->seen != seen && (out[v]->w > high * 1.5f || out[v]->w * 1.5f < low)) { out[v] = nullptr; hits--; break; }
    }
    if (polygon) (hits == count ? whole : hits ? partial : none)++;
    return hits;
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
    const float dx = x - float(s32(xy[k] << 21) >> 21), dy = y - float(s32(xy[k] << 5) >> 21); float all[4][2] = {{a->x, a->y}, {b->x, b->y}, {c->x, c->y}, {0, 0}}, size = 1e9f;
    for (auto& last : {std::pair{x, y}, {x - dx, y - dy}}) {              // the smaller one of what the console draws and of this: a corner far away must not make room for itself
      all[3][0] = last.first; all[3][1] = last.second; float side = 0; for (auto& q : all) for (auto& o : all) for (u32 i = 0; i < 2; i++) side = std::max(side, q[i] - o[i]);
      size = std::min(size, side);
    }
    const float reach = size * 0.75f + 1.5f; if (dx * dx + dy * dy > reach * reach) return false;      // bent on purpose, or another surface
    p[k] = add(xy[k], x, y, w, false, true, a->id && b->id && c->id ? ((a->id ^ b->id) * 0x9e3779b1u ^ c->id) | 1 : 0, a->seen == b->seen && a->seen == c->seen ? a->seen : 0); partial--; whole++; completed++; return true;
  }
  // Large scenery comes in pieces, each one with its own position. A corner that two of them share is calculated twice, and comes out
  // a part of a pixel apart. The console rounds that away; at a higher resolution the background shows through the gap. Within one
  // picture such corners go to where the first of them was. Points of the same piece are never joined: those are different ones.
  struct Joint { float x, y, w; u32 id, seen, next; };
  static constexpr u32 None = ~0u; std::vector<Joint> joints; std::vector<u32> cells = std::vector<u32>(1 << 14, None); u32 screen = 0, begun = 0, changed = 0; u64 joined = 0;
  // Called before a polygon: shown is the place of the memory that is on the screen, which changes with every picture of most games.
  void picture(u32 shown) {
    if (shown != screen) changed = frame; else if (frame == begun || frame - changed <= 8) return;
    screen = shown; begun = frame; if (!joints.empty()) joints.clear(), std::fill(cells.begin(), cells.end(), None);
  }
  static u32 cell(s32 x, s32 y) { return (u32(x) * 0x9e3779b1u ^ u32(y) * 0x85ebca6bu) >> 18; }
  void join(const Point** p, u32 count) {
    Point to[4]; bool any = false;
    for (u32 k = 0; k < count; k++) {
      if (!p[k]) continue;
      const Point& a = to[k] = *p[k]; const s32 cx = s32(std::floor(a.x)), cy = s32(std::floor(a.y)); u32 best = None;
      for (s32 j = -1; j <= 1; j++) for (s32 i = -1; i <= 1; i++) for (u32 n = cells[cell(cx + i, cy + j)]; n != None; n = joints[n].next) {
        const Joint& b = joints[n]; if (n >= best) continue;
        if (b.x == a.x && b.y == a.y && b.w == a.w) { best = n; continue; }
        if (b.seen == a.seen || !a.seen || !b.seen) continue;
        const float dx = std::abs(b.x - a.x), dy = std::abs(b.y - a.y), dw = std::abs(b.w - a.w); const float reach = b.id == a.id && a.id ? 1.f : 0.5f; if (dx < reach && dy < reach && dw < a.w * 0.01f) best = n;
      }
      if (best == None) { if (joints.size() < 60000) { u32& first = cells[cell(cx, cy)]; joints.push_back({a.x, a.y, a.w, a.id, a.seen, first}); first = u32(joints.size() - 1); } continue; }
      if (const Joint& b = joints[best]; b.x != a.x || b.y != a.y || b.w != a.w) to[k].x = b.x, to[k].y = b.y, to[k].w = b.w, any = true;
    }
    if (!any) return;
    for (u32 k = 0; k < count; k++) for (u32 o = 0; o < k; o++) if (p[k] && p[o] && to[k].x == to[o].x && to[k].y == to[o].y && (p[k]->x != p[o]->x || p[k]->y != p[o]->y)) return;    // a thin shape would vanish
    for (u32 k = 0; k < count; k++) if (p[k]) corners[k] = to[k], p[k] = &corners[k];
    joined++;
  }
  Point corners[4];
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

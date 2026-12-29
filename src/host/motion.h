// Pictures between the pictures of a game. Many games finish a new one only every second or third time the screen is drawn.
// Each shape of a new picture is looked for in the one before, and drawn again at places on the way from there to here.
// The game is not involved: it keeps its pace and everything it reads. What is seen comes a part of its picture later instead.
// The best sign of a shape is the point of the model that the geometry unit was given, which stays the same while the thing or the
// camera moves. Models that bend change their points, but not the order in which the unit gets them. What is left is found by its
// texture, close to where the things around it came from.
#pragma once
#include "gpu.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>

class Motion {
public:
  struct Moved { u32 at; float x, y, w, r, g, b; u32 steps; float x1, y1; };   // vertex of the drawing list: where it was, in the area of the new picture, its depth then, how much its colour differed, the parts its way is divided into, and its place now as the game gave it
  std::vector<Moved> moved;
  // Scenery that the game no longer draws because it has left the screen, and that is still seen on the way there. It goes under all the rest,
  // right before a vertex of the drawing list. points: what keep() gave for it; now: its places in the area of the new picture; its colour then, and how much of it is left now.
  struct Gone { u32 points, before, steps; float x[3], y[3], w[3], x1[3], y1[3], w1[3], fade; s32 left, top, right, bottom; };
  std::vector<Gone> gone;
  u32 rate = 0;                                                        // pictures wanted for each one of the console's screen; 0 is off
  u32 most = 0;                                                        // pictures in between that can be drawn
  bool check = false;                                                  // counts the tears, for reports and tests
  u32 apart = 1;                                                       // compares with the picture before, or for tests with the one before that
  u32 pictures = 0, cuts = 0, views = 0, every[9]{}; u64 shapes = 0, byModel = 0, byOrder = 0, byLook = 0, byPlace = 0, torn = 0; u32 worst = 0; std::vector<u32> tears, stretches;   // for reports; torn: corners that neighbours share now and did not then, all of them and in the worst picture

  void clear() { now.clear(); then.clear(); between.clear(); ends.clear(); moved.clear(); gone.clear(); under = false; start = done = 0; steps = next = showing = hold = holding = 1; age = last = before = since = turn = alternating = 0; pending = false; }

  // A shape of the picture being made. first and again are its vertices in the drawing list, or None: those that are drawn twice have both.
  static constexpr u32 None = ~0u;
  void shape(const Follower::Draw& d, const Follower::Vertex* v, u32 corners, u32 first, u32 again) {
    Shape s; s.first = first; s.again = again; s.corners = u8(corners); s.placed = d.placed; s.plain = d.placed && !d.semi && !(d.mask & 2) && corners == 3; s.room = d.room; s.textured = d.textured; s.left = s16(d.left); s.top = s16(d.top); s.right = s16(d.right); s.bottom = s16(d.bottom);
    u32 look = (d.textured ? (d.page & 0x1ff) | (d.clut & 0x7fff) << 9 : 0) ^ (u32(d.textured) << 24 | u32(d.semi) << 25 | u32(d.raw) << 26 | corners << 27), art = look, model = look, chain = look; bool known = true, ordered = corners == 3;
    for (u32 i = 0; i < corners; i++) { s.c[i] = {v[i].x - float(d.left), v[i].y - float(d.top), v[i].w, v[i].r, v[i].g, v[i].b, v[i].id}; known &= v[i].id != 0; ordered &= v[i].order != 0; chain = mix(chain, v[i].order - v[0].order); model = mix(model, v[i].id); art = mix(art, d.textured ? u32(v[i].u) | u32(v[i].v) << 9 : 0); }
    if (corners == 4) art = mix(art, u32(s32(v[3].x - v[0].x)) << 12 ^ u32(s32(v[3].y - v[0].y)));   // flat art of another size is something else
    s.placed |= known; s.model = known ? model | 1 : 0; s.art = art; s.look = look; s.chain = ordered ? mix(chain, d.textured ? art : 0) | 1 : 0; s.order = v[0].order; now.push_back(s);
  }
  // The console began to show another place of its memory, or a finished picture was copied to the shown place. True when a picture ended with it.
  bool shown(const Gpu::Display& d) {
    const u64 at = u64(d.x) << 32 | d.y; if (at == screen || d.off) return false;
    screen = at; return end([&](const Shape& s) { return s.left < s32(d.x + d.width) && s.right >= s32(d.x) && s.top < s32(d.y + d.height) && s.bottom >= s32(d.y); });
  }
  bool copied(u32 sx, u32 sy, u32 dx, u32 dy, u32 w, u32 h, const Gpu::Display& d) {
    if (d.off || dx > d.x + 8 || dy > d.y + 24 || dx + w + 8 < d.x + d.width || dy + h + 24 < d.y + d.height) return false;
    return end([&](const Shape& s) { return s.left < s32(sx + w) && s.right >= s32(sx) && s.top < s32(sy + h) && s.bottom >= s32(sy); });
  }
  // Once for each time the screen is drawn, before anything is shown.
  void field() { age++; if (++since > 8) { last = before = alternating = 0; next = 1; } }
  // Which picture goes to the screen now: 0 the game's own, or one of those in between. half: the second time for the same picture of the console.
  u32 choose() {
    if (pending) pending = false, turn = 0; else turn++;
    const u32 place = turn / hold + 1; return place < showing ? place : 0;
  }
  u32 needed() const { return steps - 1; }                             // of the picture being made

  // Before resolve(): f(first) keeps the three vertices of a shape near the sides of the screen for the next picture, and gives a number for them.
  template<class F> void keep(F f) {
    constexpr float Edge = 64; for (size_t i = done; i < now.size(); i++) if (auto& s = now[i]; s.plain && s.first != None) {
      const float w = float(s.right - s.left), h = float(s.bottom - s.top); bool near = false; for (u32 k = 0; k < 3; k++) near |= s.c[k].x < Edge || s.c[k].x > w - Edge || s.c[k].y < Edge || s.c[k].y > h - Edge; if (near) s.kept = f(s.first);
    }
  }
  u32 oldest() const { for (auto* v : {&then, &between, &now}) for (auto& s : *v) if (s.kept != None) return s.kept; return None; }   // of what keep() gave, the first that is still needed; after resolve()

  // Finds the way of every new shape. place(vertex) gives where the drawing list has a vertex now.
  void resolve() {
    moved.clear(); gone.clear(); size_t from = done;
    for (auto& e : ends) { match(from, e.at, e.steps); from = e.at; under = false; if (apart > 1) std::swap(then, between), between.assign(now.begin() + std::ptrdiff_t(start), now.begin() + std::ptrdiff_t(e.at)); else then.assign(now.begin() + std::ptrdiff_t(start), now.begin() + std::ptrdiff_t(e.at)); start = e.at; index(); }
    ends.clear(); match(from, now.size(), steps);
    if (start) now.erase(now.begin(), now.begin() + std::ptrdiff_t(start)), start = 0;
    for (auto& s : now) s.first = s.again = None;
    done = now.size(); if (done > Limit) now.clear(), done = 0;
  }

private:
  struct Corner { float x, y, w, r, g, b; u32 id; };
  struct Shape { Corner c[4]; u32 first, again, model, art, chain, order, look, kept = None; s16 left, top, right, bottom; u8 corners; bool placed, room, textured, plain, moves = false; u32 taken = None; };
  struct Final { u64 at; float x, y; }; std::vector<Final> finals;
  struct End { size_t at; u32 steps; };
  struct Way { float x, y; };
  static constexpr size_t Limit = 60000;
  static constexpr s32 Cell = 32, Across = 34, Down = 20;
  std::vector<Shape> now, then, between; std::vector<End> ends; size_t done = 0, start = 0; u64 screen = ~u64(0); bool under = false;   // the first scenery of this picture has come
  // Shapes by a key, in order: made once for a picture and then only read, which costs far less than a hash table.
  struct Table {
    std::vector<std::pair<u32, u32>> all; void add(u32 key, u32 value) { all.push_back({key, value}); } void ready() { std::sort(all.begin(), all.end()); }
    auto equal_range(u32 key) const { const auto a = std::lower_bound(all.begin(), all.end(), std::pair<u32, u32>{key, 0}); auto b = a; while (b != all.end() && b->first == key) ++b; return std::pair{a, b}; }
  } models, points, chains, arts, orders;
  float speeds[2]{}; u32 steps = 1, next = 1, age = 0, last = 0, before = 0, alternating = 0, since = 0, showing = 1, hold = 1, holding = 1, turn = 0; bool pending = false;

  static u32 mix(u32 h, u32 v) { h = (h ^ v) * 0x9e3779b1u; return h ^ h >> 15; }

  template<class F> bool end(F touches) {
    const size_t from = ends.empty() ? start : ends.back().at; bool any = false; for (size_t i = from; i < now.size() && !any; i++) any = touches(now[i]);
    if (!any) return false;
    ends.push_back({now.size(), steps}); pictures++; const u32 took = std::max(1u, age); every[std::min(took, 8u)]++; since = 0; age = 0;
    showing = steps; hold = holding; pending = true;
    // The picture we start now will be shown from the next flip until the one after that. With a steady
    // one-field, two-field rhythm this is exactly the duration we just saw. An occasional late flip is not a rhythm.
    alternating = took == before && took != last && took <= 2 && last <= 2 ? alternating + 1 : 0;
    before = last; last = took;
    const u32 wanted = (alternating >= 4 ? took : before ? std::min(last, before) : 1) * rate;
    holding = 1; while ((wanted + holding - 1) / holding > most + 1) holding++;
    steps = apart > 1 ? 2 : wanted <= 1 || wanted > 8 * rate ? 1 : (wanted + holding - 1) / holding; return true;
  }
  void index() {
    for (Table* t : {&models, &points, &chains, &arts, &orders}) t->all.clear();
    for (u32 i = 0; i < then.size(); i++) { auto& s = then[i]; s.taken = None; if (s.model) models.add(s.model, i); if (s.chain) chains.add(s.chain, i), orders.add(s.order, i); arts.add(s.art, i); for (u32 k = 0; k < s.corners; k++) if (s.c[k].id) points.add(s.c[k].id, i << 2 | k); }
    for (Table* t : {&models, &points, &chains, &arts, &orders}) t->ready();
  }

  // A small shape does not become a large one, or another, from one picture to the next. The same corners of two things that look alike would do that.
  // Neither would it be flat halfway because it is now seen from its other side: that is mostly the mirrored one, as with a shadow made of
  // two equal halves. Nor much larger halfway than at both ends, as when a thin wire takes the ends of another.
  static bool bends(const Shape& a, const Corner* c, float thin = 0) {
    Corner m[3]; for (u32 k = 0; k < 3; k++) m[k].x = (a.c[k].x + c[k].x) / 2, m[k].y = (a.c[k].y + c[k].y) / 2;
    auto area = [](const Corner* p) { return (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y); }; const float x = area(a.c), y = area(c);
    float long_ = 0; if (thin > 0) for (const Corner* p : {a.c, c}) for (u32 k = 0; k < 3; k++) long_ = std::max(long_, std::hypot(p[k].x - p[(k + 1) % 3].x, p[k].y - p[(k + 1) % 3].y));
    const float least = std::max(8.f, thin * long_); if ((x > least && y < -least) || (x < -least && y > least) || std::abs(area(m)) > 2 * std::max(std::abs(x), std::abs(y)) + 32) return true;
    float side = 0, apart_ = 0; for (u32 k = 0; k < a.corners; k++) for (u32 o = 0; o < k; o++) {
      const float ax = a.c[k].x - a.c[o].x, ay = a.c[k].y - a.c[o].y, bx = c[k].x - c[o].x, by = c[k].y - c[o].y;
      side = std::max(side, std::min(ax * ax + ay * ay, bx * bx + by * by)); apart_ = std::max(apart_, (ax - bx) * (ax - bx) + (ay - by) * (ay - by));
    }
    const float most_ = std::sqrt(side) * 0.5f + 3; return apart_ > most_ * most_;
  }
  // The same for a finished way. Only what stands still in the world may change that much, when the camera passes close to it, and a splinter
  // of a model that bends may turn over.
  template<class V> static bool wrong(const Shape& a, const Corner* c, const V& view) {
    if (!bends(a, c, 3)) return false; if (!view.known) return true;
    for (u32 k = 0; k < a.corners; k++) if (Corner o; a.c[k].w == 1 || !view.was(a.c[k], o) || std::abs(o.x - c[k].x) > 2 || std::abs(o.y - c[k].y) > 2) return true;
    return false;
  }
  // How the view moved. Seen from the camera, all that stands still in the world went through the same change from one picture to the next,
  // and points found in both give it: three rows that take a place now, with its depth, to the place then.
  struct View {
    bool known = false; double m[3][4]{};
    static void at(const Corner& c, double* p) { p[0] = double(c.x) * c.w; p[1] = double(c.y) * c.w; p[2] = c.w; p[3] = 1; }
    bool was(const Corner& c, Corner& out) const {
      double p[4], q[3]; at(c, p); for (u32 i = 0; i < 3; i++) q[i] = m[i][0] * p[0] + m[i][1] * p[1] + m[i][2] * p[2] + m[i][3];
      if (!(q[2] > c.w * 0.05)) return false;
      out = c; out.x = float(q[0] / q[2]); out.y = float(q[1] / q[2]); out.w = float(q[2]); return true;
    }
    // The way back: where a place of the picture before is now.
    bool back(View& o) const {
      const auto minor = [&](u32 r, u32 c) { const u32 a = (r + 1) % 3, b = (r + 2) % 3, d = (c + 1) % 3, e = (c + 2) % 3; return m[a][d] * m[b][e] - m[a][e] * m[b][d]; };
      const double all = m[0][0] * minor(0, 0) + m[0][1] * minor(0, 1) + m[0][2] * minor(0, 2); if (!known || std::abs(all) < 1e-6) return false;
      for (u32 r = 0; r < 3; r++) { for (u32 c = 0; c < 3; c++) o.m[r][c] = minor(c, r) / all; o.m[r][3] = -(o.m[r][0] * m[0][3] + o.m[r][1] * m[1][3] + o.m[r][2] * m[2][3]); } return o.known = true;
    }
    using Pairs = std::vector<std::pair<const Corner*, const Corner*>>;
    // The best answer for these pairs together. A little weight for "nothing moved" decides what they leave open.
    bool fit(const Pairs& pairs, const std::vector<u32>& use) {
      double size[4]{}, a[4][7]{}; for (u32 n : use) { double p[4]; at(*pairs[n].first, p); for (u32 i = 0; i < 4; i++) size[i] = std::max(size[i], std::abs(p[i])); } for (double s : size) if (!(s > 0)) return false;
      for (u32 n : use) {
        double p[4], q[4]; at(*pairs[n].first, p); at(*pairs[n].second, q); const double weight = 1 / (double(pairs[n].first->w) * pairs[n].first->w);     // an error counts as it is seen
        for (u32 i = 0; i < 4; i++) { for (u32 j = 0; j < 4; j++) a[i][j] += weight * p[i] / size[i] * p[j] / size[j]; for (u32 j = 0; j < 3; j++) a[i][4 + j] += weight * p[i] / size[i] * (q[j] - p[j]); }
      }
      double trace = 0; for (u32 i = 0; i < 4; i++) trace += a[i][i]; for (u32 i = 0; i < 4; i++) a[i][i] += trace * 1e-9;
      for (u32 i = 0; i < 4; i++) {
        u32 best = i; for (u32 j = i + 1; j < 4; j++) if (std::abs(a[j][i]) > std::abs(a[best][i])) best = j; if (std::abs(a[best][i]) < 1e-300) return false;
        std::swap(a[i], a[best]); for (u32 j = 0; j < 4; j++) if (j != i) { const double f = a[j][i] / a[i][i]; for (u32 k = i; k < 7; k++) a[j][k] -= f * a[i][k]; }
      }
      for (u32 r = 0; r < 3; r++) for (u32 i = 0; i < 4; i++) m[r][i] = a[i][4 + r] / a[i][i] / size[i] + (r == i ? 1 : 0); return true;
    }
    bool fits(const Pairs& pairs, u32 n) const { Corner o; const auto& [a, b] = pairs[n]; return was(*a, o) && std::abs(o.x - b->x) < 0.8f && std::abs(o.y - b->y) < 0.8f; }
    // A car that the camera follows can have more points than the street, but the street is seen in more places.
    void find(Pairs& pairs) {
      if (const size_t jump = pairs.size() / 1000 + 1; jump > 1) { size_t n = 0; for (size_t i = 0; i < pairs.size(); i += jump) pairs[n++] = pairs[i]; pairs.resize(n); }   // some of them say as much as all
      search(pairs); if (!known) return;
      Pairs rest; u32 mine[32]{}, theirs[32]{}; auto mark = [](u32* rows, const Corner& c) { rows[std::clamp(s32(c.y) / 24 + 8, 0, 31)] |= 1u << std::clamp(s32(c.x) / 24 + 6, 0, 31); };
      for (u32 i = 0; i < pairs.size(); i++) if (fits(pairs, i)) mark(mine, *pairs[i].first); else rest.push_back(pairs[i]);
      if (rest.size() * 5 < pairs.size()) return; View other; other.search(rest); if (!other.known) return;
      for (u32 i = 0; i < rest.size(); i++) if (other.fits(rest, i)) mark(theirs, *rest[i].first);
      u32 a = 0, b = 0; for (u32 i = 0; i < 32; i++) a += u32(std::popcount(mine[i])), b += u32(std::popcount(theirs[i])); if (b > a) *this = other;
    }
    void search(const Pairs& pairs) {
      known = false; if (pairs.size() < 24) return;
      const u32 count = u32(pairs.size()), jump = count / 200 + 1; u32 random = 12345, most_ = 0; View best; auto draw = [&] { random = random * 1664525u + 1013904223u; return (random >> 8) % count; };
      for (u32 n = 0; n < 80; n++) {
        View v; if (!v.fit(pairs, {draw(), draw(), draw(), draw(), draw()})) continue;
        u32 hits = 0, tried = 0; for (u32 i = n % jump; i < count; i += jump) hits += v.fits(pairs, i), tried++; if (hits > most_) most_ = hits, best = v; if (hits * 10 > tried * 9) break;
      }
      for (u32 round = 0; round < 3; round++) { std::vector<u32> use; for (u32 i = 0; i < count; i++) if (best.fits(pairs, i)) use.push_back(i); if (use.size() < 16 || use.size() * 4 < count || !best.fit(pairs, use)) return; }
      *this = best; known = true;
    }
  };
  static u64 spot(const Corner& c) { u32 x, y; memcpy(&x, &c.x, 4); memcpy(&y, &c.y, 4); return u64(x) << 32 | y; }
  // The last word on where everything was. Shapes that touch are one body, and a place where they meet has one way for all of them. A body
  // that would still come apart or be crushed was taken for something else, as when a game changes to another model: it moves in one piece.
  template<class Plans> void mend(Plans& plans, const View& view, float fade) {
    struct Joint { u64 at; u32 plan, k; }; std::vector<Joint> joints; joints.reserve(plans.size() * 4);
    for (u32 i = 0; i < plans.size(); i++) if (auto& a = now[plans[i].n]; a.placed) for (u32 k = 0; k < a.corners; k++) if (a.c[k].w != 1) joints.push_back({spot(a.c[k]), i, k});
    std::sort(joints.begin(), joints.end(), [](const Joint& a, const Joint& b) { return a.at != b.at ? a.at < b.at : a.plan != b.plan ? a.plan < b.plan : a.k < b.k; });
    std::vector<u32> root(plans.size()); for (u32 i = 0; i < root.size(); i++) root[i] = i; auto top = [&](u32 i) { while (root[i] != i) i = root[i] = root[root[i]]; return i; };
    for (size_t i = 1; i < joints.size(); i++) if (joints[i].at == joints[i - 1].at) root[top(joints[i].plan)] = top(joints[i - 1].plan);
    struct Body { u32 places = 0, open = 0, still = 0, shapes = 0, bent = 0, exact = 0, fresh = 0, lead = None, low = None, high = 0; float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f; bool whole = false, world = false, seen = false; std::vector<float> x, y; std::vector<u32> looks; Way w{0, 0}; }; std::vector<Body> bodies(plans.size());
    auto own = [&](const Joint& j) -> const Corner& { return now[plans[j.plan].n].c[j.k]; }; auto was = [&](const Joint& j) -> Corner& { return plans[j.plan].c[j.k]; };
    auto same = [](const Corner& a, const Corner& b, float d) { return std::abs(a.x - b.x) <= d && std::abs(a.y - b.y) <= d; };
    auto each = [&](auto f) { for (size_t i = 0, e = 0; i < joints.size(); i = e) { while (e < joints.size() && joints[e].at == joints[i].at) e++; f(i, e, bodies[top(joints[i].plan)]); } };
    // The same thing often stands in several places. What meets something that went as the view did, but came from elsewhere, was another one of its kind.
    if (view.known) for (u32 pass = 0; pass < 3; pass++) {
      std::vector<u32> wrong; each([&](size_t i, size_t e, Body&) { Corner o; if (e - i < 2 || !view.was(own(joints[i]), o)) return; bool some = false, all = true, sure_ = false; for (size_t j = i; j < e; j++) if (same(was(joints[j]), o, 1.5f)) some = true, sure_ |= plans[joints[j].plan].trust >= 4; else all = false; if (some && !all) for (size_t j = i; j < e; j++) if ((sure_ || plans[joints[j].plan].trust >= 4) && !same(was(joints[j]), o, 1.5f)) wrong.push_back(joints[j].plan); });
      if (wrong.empty()) break;
      for (u32 n : wrong) { auto& a = now[plans[n].n]; Corner c[4]; bool ok = true; for (u32 k = 0; k < a.corners; k++) ok = ok && a.c[k].w != 1 && view.was(a.c[k], c[k]); if (ok) for (u32 k = 0; k < a.corners; k++) plans[n].c[k].x = c[k].x, plans[n].c[k].y = c[k].y, plans[n].c[k].w = c[k].w; }
    }
    each([&](size_t i, size_t e, Body& b) { bool open = false; for (size_t j = i + 1; j < e; j++) open |= !same(was(joints[j]), was(joints[i]), 1.5f); Corner o; b.places++; b.open += open; b.still += view.known && view.was(own(joints[i]), o) && same(o, was(joints[i]), 1.5f); });
    for (u32 i = 0; i < plans.size(); i++) if (auto& a = now[plans[i].n]; a.placed) { auto& b = bodies[top(i)]; b.shapes++; b.exact += plans[i].trust >= 4; b.fresh += plans[i].fresh; b.bent += bends(a, plans[i].c); for (u32 k = 0; k < a.corners; k++) b.left = std::min(b.left, a.c[k].x), b.right = std::max(b.right, a.c[k].x), b.top = std::min(b.top, a.c[k].y), b.bottom = std::max(b.bottom, a.c[k].y); if (a.order) b.low = std::min(b.low, a.order), b.high = std::max(b.high, a.order); }
    for (auto& b : bodies) if (b.shapes) { b.world = b.still * 2 > b.places && b.fresh * 2 < b.shapes; b.whole = !b.world && b.right - b.left < 280 && b.bottom - b.top < 280 && (b.right - b.left) * (b.bottom - b.top) < 200 * 200 && ((b.open * 12 > b.places && b.exact * 2 < b.shapes) || b.bent * 6 > b.shapes || b.fresh * 2 > b.shapes); }
    // Hands, shoes and hair do not always touch the rest. What the geometry unit got together with a body that changed goes with it.
    constexpr u32 Near = 24; std::vector<u32> changed; for (u32 i = 0; i < bodies.size(); i++) if (bodies[i].whole) changed.push_back(i);
    std::sort(changed.begin(), changed.end(), [&](u32 a, u32 b) { return bodies[a].shapes != bodies[b].shapes ? bodies[a].shapes > bodies[b].shapes : a < b; });
    for (u32 i : changed) if (auto& l = bodies[i]; l.lead == None && l.shapes > 8 && l.high) for (u32 k = 0; k < bodies.size(); k++) if (auto& b = bodies[k]; k != i && b.high && b.lead == None && b.shapes <= l.shapes && b.exact * 2 < b.shapes && b.left > l.left - Near && b.right < l.right + Near && b.top > l.top - Near && b.bottom < l.bottom + Near && b.low + (b.world ? 0 : Near) >= l.low && b.high <= l.high + (b.world ? 0 : Near)) b.lead = i, b.whole = true;
    // What is all new goes with the larger body around it, also when that one did not change.
    for (u32 k : changed) if (auto& b = bodies[k]; b.lead == None && b.high && b.fresh * 2 > b.shapes) for (u32 i = 0; i < bodies.size(); i++) if (auto& l = bodies[i]; i != k && !l.whole && !l.world && l.shapes > 8 && l.shapes > b.shapes && l.still * 4 < l.places && b.left > l.left - Near && b.right < l.right + Near && b.top > l.top - Near && b.bottom < l.bottom + Near && b.low + Near >= l.low && b.high <= l.high + Near) { b.lead = i; break; }
    // It goes as the closest places of that body do: a head can be much faster than the feet.
    for (u32 k : changed) if (auto& b = bodies[k]; b.lead != None && !bodies[b.lead].whole) {
      float all = 0; Way w{0, 0}; each([&](size_t i, size_t, Body& l) { if (&l != &bodies[b.lead]) return; const Corner &o = own(joints[i]), &c = was(joints[i]); const float dx = std::max({b.left - o.x, o.x - b.right, 0.f}), dy = std::max({b.top - o.y, o.y - b.bottom, 0.f}), much = 1 / (1 + (dx * dx + dy * dy) * (dx * dx + dy * dy) / 4096); w.x += (c.x - o.x) * much; w.y += (c.y - o.y) * much; all += much; });
      if (all > 0) b.w = {w.x / all, w.y / all};
    }
    each([&](size_t i, size_t e, Body& b) { if (b.whole && b.lead == None) for (size_t j = i; j < e; j++) b.x.push_back(was(joints[j]).x - own(joints[j]).x), b.y.push_back(was(joints[j]).y - own(joints[j]).y); });
    auto middle = [](std::vector<float>& v) { const auto m = v.begin() + std::ptrdiff_t(v.size() / 2); std::nth_element(v.begin(), m, v.end()); return *m; };
    // Of the ways it can have gone, the one after which its corners lie best on corners of the picture before.
    std::vector<std::vector<Way>> marks(bodies.size()); std::vector<std::vector<Corner>> seen_(bodies.size()); each([&](size_t i, size_t, Body& b) { if (b.whole && b.lead == None) marks[size_t(&b - bodies.data())].push_back({own(joints[i]).x, own(joints[i]).y}), seen_[size_t(&b - bodies.data())].push_back(own(joints[i])); });
    std::vector<u32> owner; if (!changed.empty()) { owner.assign(now.size(), None); for (u32 i = 0; i < plans.size(); i++) if (!bodies[top(i)].whole) owner[plans[i].n] = 0; }   // and that did not become something else for sure
    for (u32 i = 0; i < plans.size(); i++) if (auto& b = bodies[top(i)]; b.whole && b.lead == None) b.looks.push_back(now[plans[i].n].look);   // only among what is drawn with the same texture
    std::vector<const Shape*> free; if (!changed.empty()) for (auto& s : then) if (s.placed && (s.taken == None || owner[s.taken] == None)) free.push_back(&s);
    for (u32 i : changed) if (auto& b = bodies[i]; b.lead == None && !b.x.empty()) {
      std::sort(b.looks.begin(), b.looks.end()); b.looks.erase(std::unique(b.looks.begin(), b.looks.end()), b.looks.end());
      auto& mine = marks[i]; float left = 1e9f, top_ = 1e9f, right = -1e9f, bottom = -1e9f, ax = 0, ay = 0; for (auto& m : mine) left = std::min(left, m.x), right = std::max(right, m.x), top_ = std::min(top_, m.y), bottom = std::max(bottom, m.y);
      for (float v : b.x) ax += v / float(b.x.size()); for (float v : b.y) ay += v / float(b.y.size());
      // What it can have been: each body of the picture before that is drawn the same way and stood around there.
      struct Mark { u64 at; u32 shape; float x, y; }; std::vector<Mark> old; std::vector<u32> up; auto over = [&](u32 k) { while (up[k] != k) k = up[k] = up[up[k]]; return k; };
      for (const Shape* o : free) if (auto& s = *o; std::binary_search(b.looks.begin(), b.looks.end(), s.look) && s.c[0].x > left - 64 && s.c[0].x < right + 64 && s.c[0].y > top_ - 64 && s.c[0].y < bottom + 64 && up.size() < 2000) { for (u32 k = 0; k < s.corners; k++) old.push_back({spot(s.c[k]), u32(up.size()), s.c[k].x, s.c[k].y}); up.push_back(u32(up.size())); }
      std::sort(old.begin(), old.end(), [](const Mark& a, const Mark& b) { return a.at != b.at ? a.at < b.at : a.shape < b.shape; }); for (size_t k = 1; k < old.size(); k++) if (old[k].at == old[k - 1].at) up[over(old[k].shape)] = over(old[k - 1].shape);
      old.erase(std::unique(old.begin(), old.end(), [](const Mark& a, const Mark& b) { return a.at == b.at; }), old.end()); for (auto& o : old) o.shape = over(o.shape); std::stable_sort(old.begin(), old.end(), [](const Mark& a, const Mark& b) { return a.shape < b.shape; });
      Way ways[] = {{0, 0}, {middle(b.x), middle(b.y)}, {ax, ay}, {0, 0}}, at{0, 0}; b.w = {0, 0}; for (auto& m : mine) at.x += m.x / float(mine.size()), at.y += m.y / float(mine.size());
      const float far_ = std::max(24.f, std::max(right - left, bottom - top_) * 0.4f); const size_t jump = mine.size() / 48 + 1; float best = 1e30f, off = 1e30f, rest_ = 1e30f;
      for (size_t k = 0, e = 0; k < old.size(); k = e) {
        Way c{0, 0}; float l = 1e9f, t = 1e9f, r = -1e9f, u = -1e9f; for (; e < old.size() && old[e].shape == old[k].shape; e++) { auto& o = old[e]; c.x += o.x; c.y += o.y; l = std::min(l, o.x); r = std::max(r, o.x); t = std::min(t, o.y); u = std::max(u, o.y); }
        if ((e - k) * 4 < mine.size()) continue; ways[0] = {c.x / float(e - k) - at.x, c.y / float(e - k) - at.y};
        const u32 tried = u32((mine.size() + jump - 1) / jump); const float few = std::min(1.f, 8 / float(mine.size()));   // of a few corners half can fit by chance
        for (Way w : ways) for (u32 turn_ = 0; turn_ < 5; turn_++) {
          const float extra = float(tried) * few * (((w.x - ways[0].x) * (w.x - ways[0].x) + (w.y - ways[0].y) * (w.y - ways[0].y)) / 2 + ((r - l - right + left) * (r - l - right + left) + (u - t - bottom + top_) * (u - t - bottom + top_)) / 4);
          float cost = extra; Way pull{0, 0}; u32 n = 0; for (size_t m = 0; m < mine.size(); m += jump) {
            float d = far_ * far_; Way to{0, 0}; for (size_t o = k; o < e; o++) { const float dx = old[o].x - mine[m].x - w.x, dy = old[o].y - mine[m].y - w.y; if (const float q = dx * dx + dy * dy; q < d) d = q, to = {dx, dy}; }
            cost += d; if (d < far_ * far_) pull.x += to.x, pull.y += to.y, n++;
          }
          if (!turn_ && !w.x && !w.y) rest_ = std::min(rest_, cost - extra); if (cost < best) best = cost, off = cost - extra, b.w = w;
          if (mine.size() < 12 || !n || cost > best * 3) break;
          w.x += pull.x / float(n); w.y += pull.y / float(n);      // and closer, step by step
        }
      }
      // Another pose is no movement. Who only bows still has the feet where they were, and what fits nowhere has not moved.
      u32 feet = 0, moved = 0; for (size_t m = 0; m < mine.size(); m++) {
        Corner o; if (!view.known || !view.was(seen_[i][m], o)) o = seen_[i][m]; bool there = false, follows = false;
        for (auto& p : old) there |= std::abs(p.x - o.x) < 1.5f && std::abs(p.y - o.y) < 1.5f, follows |= std::abs(p.x - mine[m].x - b.w.x) < 1.5f && std::abs(p.y - mine[m].y - b.w.y) < 1.5f; feet += there; moved += follows;
      }
      if (moved * 4 < mine.size() || (feet * 8 > mine.size() && feet * 3 > moved)) { b.w = {0, 0}; b.seen = view.known; continue; }
      if (rest_ < 1e29f && off * 5 > rest_) b.w = {0, 0}, off = rest_;
      // Or it is scenery after all, and moved as the view did.
      if (view.known && !old.empty()) {
        float cost = 0; for (size_t m = 0; m < mine.size() && cost <= off; m += jump) { Corner o; float d = far_ * far_; if (view.was(seen_[i][m], o)) for (auto& p : old) d = std::min(d, (p.x - o.x) * (p.x - o.x) + (p.y - o.y) * (p.y - o.y)); cost += d; }
        b.seen = cost <= off;
      }
    }
    for (auto& b : bodies) if (b.lead != None && bodies[b.lead].whole) b.w = bodies[b.lead].w, b.seen = bodies[b.lead].seen;
    for (u32 i = 0; i < plans.size(); i++) if (auto& a = now[plans[i].n]; a.placed && bodies[top(i)].whole) for (u32 k = 0; k < a.corners; k++) plans[i].c[k].r = std::min(a.c[k].r * fade, 255.f), plans[i].c[k].g = std::min(a.c[k].g * fade, 255.f), plans[i].c[k].b = std::min(a.c[k].b * fade, 255.f);
    each([&](size_t i, size_t e, Body& b) {
      Corner to = was(joints[i]); const Corner& at = own(joints[i]);
      if (Corner o; b.whole && b.seen && view.was(at, o)) to = o;
      else if (b.whole) { to = at; to.x += b.w.x; to.y += b.w.y; }
      else {
        bool open = false; for (size_t j = i + 1; j < e; j++) open |= !same(was(joints[j]), to, 0); if (!open) return;
        Corner o; if (b.world && view.was(at, o)) to = o;
        else { const bool seen = view.known && view.was(at, o); u32 most_ = 0; for (size_t j = i; j < e; j++) { u32 n = 0; for (size_t k = i; k < e; k++) if (same(was(joints[k]), was(joints[j]), 1.5f)) n += 1 + plans[joints[k].plan].trust * 2; if (seen && same(o, was(joints[j]), 1.5f)) n *= 4; if (n > most_) most_ = n, to = was(joints[j]); } }
      }
      for (size_t j = i; j < e; j++) { Corner& c = was(joints[j]); c.x = to.x; c.y = to.y; c.w = to.w; }
    });
    // Whatever was found, no shape may come out stretched. A place that would stretch one was taken for a place of something else, and goes
    // as the places around it do. Only when nothing helps the body moves in one piece.
    struct Knot { size_t i, e; Way w; bool bad; }; std::vector<Knot> knots; std::vector<u32> of(plans.size() * 4, None);
    each([&](size_t i, size_t e, Body&) { for (size_t j = i; j < e; j++) of[joints[j].plan * 4 + joints[j].k] = u32(knots.size()); knots.push_back({i, e, {was(joints[i]).x - own(joints[i]).x, was(joints[i]).y - own(joints[i]).y}, false}); });
    const auto put = [&](Knot& n) { Corner o; const Corner& at = own(joints[n.i]); const bool as = view.known && view.was(at, o) && std::abs(o.x - at.x - n.w.x) < 1 && std::abs(o.y - at.y - n.w.y) < 1; for (size_t j = n.i; j < n.e; j++) { Corner& c = was(joints[j]); c.x = at.x + n.w.x; c.y = at.y + n.w.y; c.w = as ? o.w : at.w; } };
    std::vector<u32> stretched, work(plans.size()); for (u32 i = 0; i < work.size(); i++) work[i] = i;
    const auto find = [&] { stretched.clear(); for (u32 i : work) if (now[plans[i].n].placed && of[i * 4] != None && wrong(now[plans[i].n], plans[i].c, view)) stretched.push_back(i); return !stretched.empty(); };
    std::vector<Way> sums(knots.size()); std::vector<u32> counts(knots.size()), patch(knots.size()), sizes(knots.size()); std::vector<bool> hurt;
    const auto harm = [&] { hurt.assign(plans.size(), false); for (u32 i : stretched) hurt[top(i)] = true; };
    const auto ends = [&](u32 i, auto f) { for (u32 k = 0; k < now[plans[i].n].corners; k++) if (const u32 n = of[i * 4 + k]; n != None) f(n); };
    if (find()) { harm(); std::erase_if(work, [&](u32 i) { return !hurt[top(i)]; }); }   // the other bodies stay as they are
    // Bad places get the average way of the good ones beside them, from the outside to the inside.
    const auto fill = [&] {
      for (u32 round = 0; round < 64; round++) {
        std::fill(sums.begin(), sums.end(), Way{0, 0}); std::fill(counts.begin(), counts.end(), 0); bool any = false;
        for (u32 i : work) if (hurt[top(i)]) ends(i, [&](u32 n) { if (knots[n].bad) ends(i, [&](u32 q) { if (!knots[q].bad) sums[n].x += knots[q].w.x, sums[n].y += knots[q].w.y, counts[n]++, any = true; }); });
        if (!any) break;
        for (u32 n = 0; n < knots.size(); n++) if (knots[n].bad && counts[n]) knots[n].w = {sums[n].x / float(counts[n]), sums[n].y / float(counts[n])}, knots[n].bad = false, put(knots[n]);
      }
      for (auto& n : knots) n.bad = false;
    };
    // Shapes that kept their form hold places together. Stretched ones part a body into patches: the largest is right, the others were taken for something else.
    const auto whose = [&](u32 n) { while (patch[n] != n) n = patch[n] = patch[patch[n]]; return n; };
    for (u32 pass = 0; pass < 3 && find(); pass++) {
      harm(); for (u32 n = 0; n < knots.size(); n++) patch[n] = n, sizes[n] = 1;
      std::vector<bool> is(plans.size()); for (u32 i : stretched) is[i] = true;
      for (u32 i : work) if (hurt[top(i)] && !is[i]) { u32 one = None; ends(i, [&](u32 n) { n = whose(n); if (one == None) one = n; else if (one != n) patch[n] = one, sizes[one] += sizes[n]; }); }
      std::vector<u32> largest(plans.size(), None); for (u32 n = 0; n < knots.size(); n++) if (patch[n] == n) { u32& l = largest[top(joints[knots[n].i].plan)]; if (l == None || sizes[n] > sizes[l]) l = n; }
      for (u32 n = 0; n < knots.size(); n++) if (const u32 b = top(joints[knots[n].i].plan); hurt[b]) knots[n].bad = whose(n) != largest[b];
      fill();
    }
    // What is left gets smoother around the place, each time a little farther.
    for (u32 pass = 0; pass < 8 && find(); pass++) {
      harm(); for (u32 i : stretched) ends(i, [&](u32 n) { knots[n].bad = true; });
      for (u32 ring = 0; ring < pass / 2; ring++) { std::vector<u32> more; for (u32 i : work) if (hurt[top(i)]) { bool near_ = false; ends(i, [&](u32 n) { near_ |= knots[n].bad; }); if (near_) ends(i, [&](u32 n) { more.push_back(n); }); } for (u32 n : more) knots[n].bad = true; }
      fill();
    }
    // Then the few shapes that still resist stay as they are and move in one piece, with those beside them that they stretch in turn.
    std::vector<bool> stiff(plans.size()); std::vector<u32> group;
    for (u32 pass = 0; pass < 16 && find(); pass++) {
      for (u32 i : stretched) stiff[i] = true;
      for (u32 n = 0; n < knots.size(); n++) patch[n] = n, sizes[n] = 0;
      for (u32 i : work) if (stiff[i]) { u32 one = None; ends(i, [&](u32 n) { sizes[n] = 1; n = whose(n); if (one == None) one = n; else if (one != n) patch[n] = one; }); }
      group.clear(); for (u32 n = 0; n < knots.size(); n++) if (sizes[n]) group.push_back(n);
      std::sort(group.begin(), group.end(), [&](u32 x, u32 y) { const u32 a = whose(x), b = whose(y); return a != b ? a < b : x < y; });
      for (size_t k = 0, e = 0; k < group.size(); k = e) { std::vector<float> x, y; for (; e < group.size() && whose(group[e]) == whose(group[k]); e++) x.push_back(knots[group[e]].w.x), y.push_back(knots[group[e]].w.y); const Way w{middle(x), middle(y)}; for (size_t o = k; o < e; o++) knots[group[o]].w = w, put(knots[group[o]]); }
    }
    if (find()) {
      harm(); std::vector<std::vector<u32>> parts(plans.size()); for (u32 n = 0; n < knots.size(); n++) if (const u32 b = top(joints[knots[n].i].plan); hurt[b]) parts[b].push_back(n);
      for (auto& part : parts) if (!part.empty()) { std::vector<float> x, y; for (u32 n : part) x.push_back(knots[n].w.x), y.push_back(knots[n].w.y); const Way w{middle(x), middle(y)}; for (u32 n : part) knots[n].w = w, put(knots[n]); }
    }
    // Loose parts, such as the wheels of a car, meet nothing that would tell which one they were, and the next car has the same. One that was not
    // found by its points for sure, and leaves what the geometry unit got at the same time and place, goes with it. Only what is larger or sure tells.
    std::vector<u32> line; for (u32 n = 0; n < knots.size(); n++) if (now[plans[joints[knots[n].i].plan].n].order) line.push_back(n);
    const auto order = [&](u32 n) { return now[plans[joints[knots[n].i].plan].n].order; }; std::sort(line.begin(), line.end(), [&](u32 a, u32 b) { return order(a) != order(b) ? order(a) < order(b) : a < b; });
    std::vector<std::pair<u32, u32>> members; for (u32 n = 0; n < knots.size(); n++) if (const u32 b = top(joints[knots[n].i].plan); bodies[b].shapes <= 8) members.push_back({b, n});
    std::sort(members.begin(), members.end());
    for (u32 at = 0; at < line.size(); at++) {
      const u32 body = top(joints[knots[line[at]].i].plan); auto& b = bodies[body]; if (b.shapes > 8 || b.exact * 2 >= b.shapes || !b.high || order(line[at]) != b.low || (at && order(line[at - 1]) == b.low)) continue;
      Way w{0, 0}; u32 mine = 0; std::vector<float> x, y; constexpr u32 Around = 96; const float room = 24;
      const auto from = std::lower_bound(line.begin(), line.end(), b.low > Around ? b.low - Around : 0, [&](u32 n, u32 v) { return order(n) < v; });
      for (auto n = from; n != line.end() && order(*n) <= b.high + Around; ++n) {
        const Knot& k = knots[*n]; const Corner& c = own(joints[k.i]); const u32 its = top(joints[k.i].plan); if (its == body) { w.x += k.w.x; w.y += k.w.y; mine++; continue; }
        if (bodies[its].shapes <= b.shapes && bodies[its].exact * 2 < bodies[its].shapes) continue;
        if (c.x > b.left - room && c.x < b.right + room && c.y > b.top - room && c.y < b.bottom + room) for (u32 t = 0; t < 1 + plans[joints[k.i].plan].trust; t++) x.push_back(k.w.x), y.push_back(k.w.y);
      }
      if (!mine || x.size() < 6) continue; w.x /= float(mine); w.y /= float(mine); const Way m{middle(x), middle(y)};
      if (std::hypot(w.x - m.x, w.y - m.y) > std::max(3.f, std::max(b.right - b.left, b.bottom - b.top) * 0.5f)) for (auto i = std::lower_bound(members.begin(), members.end(), std::pair<u32, u32>{body, 0}); i != members.end() && i->first == body; ++i) knots[i->second].w = m, put(knots[i->second]);
    }
    follow(plans);
    for (auto& q : plans) if (auto& a = now[q.n]; a.placed && a.c[0].w == 1 && wrong(a, q.c, view)) { Way w{0, 0}; for (u32 k = 0; k < a.corners; k++) w.x += (q.c[k].x - a.c[k].x) / float(a.corners), w.y += (q.c[k].y - a.c[k].y) / float(a.corners); for (u32 k = 0; k < a.corners; k++) q.c[k].x = a.c[k].x + w.x, q.c[k].y = a.c[k].y + w.y; }
    for (u32 i = 0; i < plans.size(); i++) { auto& b = bodies[top(i)]; now[plans[i].n].moves = b.still * 4 < b.places || !b.places; }
  }
  // Games cut what comes close to the screen's edge themselves. Those pieces have no depth and whole places only, so they meet nothing exactly.
  // One that would leave the things it touches goes with them, and a corner in the middle goes as the ones beside it.
  struct Ways {
    struct Place { u32 at; float x, y; }; std::vector<Place> places;
    static u32 pixel(float x, float y) { return u32(u16(s16(std::floor(x)))) << 16 | u16(s16(std::floor(y))); }
    static bool less(const Place& a, const Place& b) { return a.at < b.at; }
    void add(const Corner& c, float x, float y) { places.push_back({pixel(c.x, c.y), x, y}); }
    void ready() { std::stable_sort(places.begin(), places.end(), less); }
    bool look(const Corner& c, Way& w) const {
      for (float y : {0.f, 1.f, -1.f}) for (float x : {0.f, 1.f, -1.f}) { const u32 at = pixel(c.x + x, c.y + y); const auto i = std::lower_bound(places.begin(), places.end(), Place{at, 0, 0}, less); if (i != places.end() && i->at == at) { w = {i->x, i->y}; return true; } }
      return false;
    }
  };
  template<class Plans> void follow(Plans& plans) {
    Ways ways; std::vector<u32> cut;
    for (u32 i = 0; i < plans.size(); i++) if (auto& a = now[plans[i].n]; a.placed) { bool flat = true; for (u32 k = 0; k < a.corners; k++) flat &= a.c[k].w == 1; if (flat && plans[i].trust < 2) cut.push_back(i); }
    if (cut.empty()) return;
    for (auto& p : plans) if (auto& a = now[p.n]; a.placed) for (u32 k = 0; k < a.corners; k++) if (a.c[k].w != 1) ways.add(a.c[k], p.c[k].x - a.c[k].x, p.c[k].y - a.c[k].y);
    ways.ready();
    for (u32 pass = 0; pass < 4 && !cut.empty(); pass++) {
      std::vector<u32> rest; Ways more; for (u32 i : cut) {
        auto& p = plans[i]; auto& a = now[p.n]; Way w[4], all{0, 0}; bool has[4]{}; u32 n = 0; float off = 0;
        for (u32 k = 0; k < a.corners; k++) if ((has[k] = ways.look(a.c[k], w[k]))) all.x += w[k].x, all.y += w[k].y, n++, off = std::max(off, std::hypot(p.c[k].x - a.c[k].x - w[k].x, p.c[k].y - a.c[k].y - w[k].y));
        if (!n) { rest.push_back(i); continue; }
        if (off > 4) for (u32 k = 0; k < a.corners; k++) { if (!has[k]) w[k] = {all.x / float(n), all.y / float(n)}; p.c[k].x = a.c[k].x + w[k].x; p.c[k].y = a.c[k].y + w[k].y; }
        for (u32 k = 0; k < a.corners; k++) if (!has[k]) more.add(a.c[k], p.c[k].x - a.c[k].x, p.c[k].y - a.c[k].y);
      }
      if (more.places.empty()) break; more.ready(); auto& m = more.places; m.erase(std::unique(m.begin(), m.end(), [](const Ways::Place& a, const Ways::Place& b) { return a.at == b.at; }), m.end());
      ways.places.insert(ways.places.end(), m.begin(), m.end()); ways.ready(); cut.swap(rest);
    }
  }
  void match(size_t from, size_t to, u32 parts) {
    if (parts < 2 || from == to || then.empty()) return;
    // Nothing goes from a picture made for one shape of the screen to one made for the other.
    auto wide = [](const Shape* s, size_t n) { size_t made = 0, all = 0; for (; n--; s++) if (s->placed) all++, made += s->room; return !all ? 2 : made * 2 > all; };
    if (const int a = wide(&now[from], to - from), b = wide(then.data(), then.size()); a != b && a != 2 && b != 2) { cuts++; return; }
    struct Pair { u32 mine, theirs, trust; }; std::vector<Pair> found; std::vector<u32> rest, left, loose; u32 placed = 0, sure = 0;
    struct Sum { float x = 0, y = 0; u32 n = 0; }; Sum field[Down][Across], all;
    auto cell = [&](const Corner& c) -> Sum& { return field[std::clamp(s32(c.y) / Cell + 1, 0, Down - 1)][std::clamp(s32(c.x) / Cell + 1, 0, Across - 1)]; };
    auto note = [&](const Shape& a, const Shape& b) { for (u32 k = 0; k < a.corners; k++) { const float dx = b.c[k].x - a.c[k].x, dy = b.c[k].y - a.c[k].y; for (Sum* s : {&cell(a.c[k]), &all}) s->x += dx, s->y += dy, s->n++; } };
    // Where the things around a place came from.
    auto way = [&](const Corner& c) {
      const s32 x = std::clamp(s32(c.x) / Cell + 1, 0, Across - 1), y = std::clamp(s32(c.y) / Cell + 1, 0, Down - 1); const Sum* s = &field[y][x]; Sum near;
      if (!s->n) { for (s32 j = std::max(0, y - 1); j <= std::min(Down - 1, y + 1); j++) for (s32 i = std::max(0, x - 1); i <= std::min(Across - 1, x + 1); i++) near.x += field[j][i].x, near.y += field[j][i].y, near.n += field[j][i].n; s = near.n ? &near : &all; }
      return s->n ? Way{s->x / float(s->n), s->y / float(s->n)} : Way{0, 0};
    };
    // How far the old shape is from where the new one should have been: the worst corner.
    auto distance = [](const Shape& a, const Shape& b, Way w) { float worst = 0; for (u32 k = 0; k < a.corners; k++) { const float dx = b.c[k].x - a.c[k].x - w.x, dy = b.c[k].y - a.c[k].y - w.y; worst = std::max(worst, dx * dx + dy * dy); } return worst; };
    auto alike = [](const Shape& a, const Shape& b) { return a.right - a.left == b.right - b.left && a.bottom - a.top == b.bottom - b.top; };
    // First what is there only once. It tells how the view moves, and so which is which among things that look the same.
    std::vector<u32> several; for (size_t n = from; n < to; n++) { auto& a = now[n]; shapes++; placed += a.placed; if (!a.model) rest.push_back(u32(n)); else several.push_back(u32(n)); }
    Table mine; for (u32 n : several) mine.add(now[n].model, n); mine.ready();
    auto take = [&](u32 n, u32 pick) { then[pick].taken = n; found.push_back({n, pick, 4}); note(now[n], then[pick]); byModel++; sure++; };
    std::vector<u32> alikes; for (u32 n : several) {
      auto& a = now[n]; auto [i, e] = models.equal_range(a.model); if (i == e) { rest.push_back(n); continue; } if (auto [f, l] = mine.equal_range(a.model); l - f > 1 || std::next(i) != e) { alikes.push_back(n); continue; }
      const float reach = float(a.right - a.left + 1) * 0.4f; auto& b = then[i->second]; if (b.taken == None && alike(a, b) && distance(a, b, {0, 0}) < reach * reach) take(n, i->second); else rest.push_back(n);
    }
    // The closest pairs first, so that one that has just appeared does not take the place of another.
    View view; auto look = [&] { View::Pairs pairs; for (auto& p : found) for (u32 k = 0; k < now[p.mine].corners; k++) if (auto &a = now[p.mine].c[k], &b = then[p.theirs].c[k]; a.w != 1 && b.w != 1) pairs.push_back({&a, &b}); view.find(pairs); }; look();
    // The distance from where it should be: with the things around it, or as a part of the world.
    auto away = [&](const Shape& a, const Shape& b, Way w) {
      float d = distance(a, b, w), worst = 0; if (!view.known) return d;
      for (u32 k = 0; k < a.corners; k++) { Corner o; if (a.c[k].w == 1 || !view.was(a.c[k], o)) return d; const float dx = b.c[k].x - o.x, dy = b.c[k].y - o.y; worst = std::max(worst, dx * dx + dy * dy); } return std::min(d, worst);
    };
    struct Choice { float d; u32 n, pick; }; std::vector<Choice> choices; for (u32 n : alikes) {
      auto& a = now[n]; const Way w = way(a.c[0]); u32 tries = 0; auto [i, e] = models.equal_range(a.model); for (; i != e && tries < 64; ++i, tries++) { auto& b = then[i->second]; if (!alike(a, b)) continue; if (const float d = away(a, b, w); d < 24 * 24) choices.push_back({d, n, i->second}); }
    }
    std::sort(choices.begin(), choices.end(), [](const Choice& a, const Choice& b) { return a.d != b.d ? a.d < b.d : a.n != b.n ? a.n < b.n : a.pick < b.pick; });
    std::vector<bool> paired(to - from); for (auto& c : choices) if (!paired[c.n - from] && then[c.pick].taken == None) paired[c.n - from] = true, take(c.n, c.pick);
    for (u32 n : alikes) if (!paired[n - from]) rest.push_back(n);
    if (!choices.empty()) look(); views += view.known;                 // they may stand where the others did not, on something else than the same floor
    // Bent models. The geometry unit got their corners in the same order, only that order begins at another number: every thing has one shift
    // between the two pictures. One shape alone fits many others of its kind, so all of them decide together: the line of shifts with which they
    // keep their outlines, colours and places best. To change the shift costs something, and so does being new. A thing that has just appeared
    // is that, and does not push all the others on to the next one of their kind.
    constexpr u32 Part = 32, Most = 12; constexpr float Bad = 64, New = 28, Change = 24;
    std::sort(rest.begin(), rest.end(), [&](u32 a, u32 b) { return now[a].order < now[b].order; });
    std::vector<u32> bent; for (u32 n : rest) (now[n].chain ? bent : left).push_back(n);
    auto unlike = [&](const Shape& a, const Shape& b, Way w) {
      if (!alike(a, b)) return Bad;
      float bend = 0, paint = 0; for (u32 k = 0; k < 3; k++) { const u32 o = (k + 1) % 3; const float dx = b.c[k].x - b.c[o].x - a.c[k].x + a.c[o].x, dy = b.c[k].y - b.c[o].y - a.c[k].y + a.c[o].y; bend = std::max(bend, dx * dx + dy * dy); paint += std::abs(a.c[k].r - b.c[k].r) + std::abs(a.c[k].g - b.c[k].g) + std::abs(a.c[k].b - b.c[k].b); }
      const float far_ = std::hypot(b.c[0].x - a.c[0].x - w.x, b.c[0].y - a.c[0].y - w.y); if (far_ > 96) return Bad;
      if (bend > 8) bend = std::min(8 + (bend - 8) / 16, 16.f);                    // a limb that moves fast is not new
      paint /= 9; return std::min(Bad, bend + paint * paint / 16 + (far_ < 16 ? far_ * far_ * 0.4f / 16 : far_ * 0.4f));
    };
    // The shape of before with this shift. The same corners can be drawn twice, with another texture.
    auto partner = [&](const Shape& a, u32 shift) { u32 pick = None; auto [i, e] = orders.equal_range(a.order + shift); for (; i != e; ++i) if (auto& b = then[i->second]; b.chain == a.chain && (pick == None || (then[pick].taken != None && b.taken == None))) pick = i->second; return pick; };
    struct Try { float cost; u32 shift; }; const u32 count = u32(bent.size()), blocks = (count + Part - 1) / Part; std::vector<std::vector<Try>> offers(blocks); std::vector<Try> tries;
    for (u32 n = 0; n < count; n += 4) {
      auto& a = now[bent[n]]; const Way w = way(a.c[0]); tries.clear(); auto [i, e] = chains.equal_range(a.chain);
      for (; i != e; ++i) if (const float c = unlike(a, then[i->second], w); c < Bad) tries.push_back({c, then[i->second].order - a.order});
      const size_t keep = std::min<size_t>(tries.size(), 4); std::partial_sort(tries.begin(), tries.begin() + std::ptrdiff_t(keep), tries.end(), [](const Try& x, const Try& y) { return x.cost != y.cost ? x.cost < y.cost : x.shift < y.shift; });
      for (size_t k = 0; k < keep; k++) offers[n / Part].push_back({Bad - tries[k].cost, tries[k].shift});
    }
    // The shifts to try in a block come from the shapes in it and beside it, and from all. The first one, None, is to be new.
    struct Step { float cost = 0; u32 pick = None, back = 0; }; std::vector<std::vector<u32>> pools(blocks); std::vector<Step> line(size_t(count) * (Most + 1));
    const auto rank = [&] {                                              // the same shift adds up, the best one first
      std::sort(tries.begin(), tries.end(), [](const Try& x, const Try& y) { return x.shift != y.shift ? x.shift < y.shift : x.cost < y.cost; }); size_t all_ = 0; for (auto& t : tries) if (all_ && tries[all_ - 1].shift == t.shift) tries[all_ - 1].cost += t.cost; else tries[all_++] = t;
      tries.resize(all_); std::sort(tries.begin(), tries.end(), [](const Try& x, const Try& y) { return x.cost != y.cost ? x.cost > y.cost : x.shift < y.shift; });
    };
    tries.clear(); for (auto& o : offers) tries.insert(tries.end(), o.begin(), o.end()); rank(); std::vector<u32> common; for (size_t k = 0; k < tries.size() && k < 4; k++) common.push_back(tries[k].shift);
    for (u32 b = 0; b < blocks; b++) {
      tries.clear(); for (u32 k = b ? b - 1 : 0; k <= b + 1 && k < blocks; k++) tries.insert(tries.end(), offers[k].begin(), offers[k].end());
      rank(); auto& pool = pools[b]; pool.push_back(0); pool.insert(pool.end(), common.begin(), common.end()); for (size_t k = 0; k < tries.size() && pool.size() <= Most; k++) if (std::find(pool.begin() + 1, pool.end(), tries[k].shift) == pool.end()) pool.push_back(tries[k].shift);
    }
    // Corners that meet now met before too, however the model bent: whether they did with these two shapes of before, or 0 when they do not meet now.
    auto meets = [&](u32 x, u32 p, u32 y, u32 q) { s32 sum = 0; if (p == None || q == None) return sum; auto &a = now[bent[x]], &b = now[bent[y]]; for (u32 k = 0; k < 3; k++) for (u32 o = 0; o < 3; o++) if (a.c[k].x == b.c[o].x && a.c[k].y == b.c[o].y) sum += std::abs(then[p].c[k].x - then[q].c[o].x) < 1 && std::abs(then[p].c[k].y - then[q].c[o].y) < 1 ? 1 : -1000; return sum; };
    auto at = [&](u32 n, u32 k) -> Step& { return line[size_t(n) * (Most + 1) + k]; };
    for (u32 n = 0; n < count; n++) {
      auto& a = now[bent[n]]; const Way w = way(a.c[0]); const auto &pool = pools[n / Part], &old = pools[(n ? n - 1 : 0) / Part];
      u32 best = 0; if (n) for (u32 k = 1; k < old.size(); k++) if (at(n - 1, k).cost < at(n - 1, best).cost) best = k;
      for (u32 k = 0; k < pool.size(); k++) {
        auto& t = at(n, k); if (k) t.pick = partner(a, pool[k]); t.cost = !k ? New : t.pick == None ? New + 0.5f : unlike(a, then[t.pick], w); if (!n) continue;   // one side of a thing was hidden before
        const u32 same_ = &pool == &old ? k : !k ? 0 : u32(std::find(old.begin() + 1, old.end(), pool[k]) - old.begin()); t.back = best; float before__ = at(n - 1, best).cost + Change;
        if (same_ < old.size() && at(n - 1, same_).cost <= before__) t.back = same_, before__ = at(n - 1, same_).cost;
        if (k && t.back == same_) if (const s32 m = meets(n, t.pick, n - 1, at(n - 1, same_).pick); m < 0) t.cost += Bad * float((999 - m) / 1000);
        t.cost += before__;
      }
    }
    std::vector<u32> picks(count, None); for (u32 n = count, k = 0; n--;) {
      if (n == count - 1) for (u32 o = 1; o < pools[n / Part].size(); o++) if (at(n, o).cost < at(n, k).cost) k = o;
      if (k) picks[n] = at(n, k).pick; k = at(n, k).back;
    }
    // The end of a model that bends a lot is not new when it holds on to the rest.
    const auto join = [&](u32 n, u32 by) {
      if (picks[n] != None || picks[by] == None) return; auto& a = now[bent[n]]; const u32 p = partner(a, then[picks[by]].order - now[bent[by]].order);
      if (p != None && unlike(a, then[p], way(a.c[0])) < Bad && meets(n, p, by, picks[by]) > 0) picks[n] = p;
    };
    for (u32 n = 1; n < count; n++) join(n, n - 1);
    for (u32 n = count; n-- > 1;) join(n - 1, n);
    // A run of one shift is sure when its corners that meet others now met them before too. When they did not, it is another model that looks
    // alike, or another pose of it.
    struct Joint { u64 at; u32 n, k; }; std::vector<Joint> joints; struct Run { u32 shift = 0, held = 0, open = 0; }; std::vector<Run> runs; std::vector<u32> run(count, None);
    for (u32 n = 0; n < count; n++) if (picks[n] != None) {
      const u32 shift = then[picks[n]].order - now[bent[n]].order; if (runs.empty() || runs.back().shift != shift) runs.push_back({shift});
      run[n] = u32(runs.size()) - 1; for (u32 k = 0; k < 3; k++) joints.push_back({spot(now[bent[n]].c[k]), n, k});
    }
    std::sort(joints.begin(), joints.end(), [](const Joint& a, const Joint& b) { return a.at != b.at ? a.at < b.at : a.n < b.n; });
    for (size_t i = 1; i < joints.size(); i++) if (auto &x = joints[i - 1], &y = joints[i]; x.at == y.at) {
      const Corner &a = then[picks[x.n]].c[x.k], &b = then[picks[y.n]].c[y.k]; const bool meet = std::abs(a.x - b.x) < 1 && std::abs(a.y - b.y) < 1;
      for (u32 r : {run[x.n], run[y.n]}) { (meet ? runs[r].held : runs[r].open)++; if (run[x.n] == run[y.n]) break; }
    }
    for (u32 n = 0; n < count; n++) if (run[n] != None) if (auto& r = runs[run[n]]; r.held < r.open * 6 || (!r.held && bends(now[bent[n]], then[picks[n]].c))) picks[n] = None;
    for (u32 n = 0; n < count; n++) {
      auto& a = now[bent[n]]; const u32 pick = picks[n];
      if (pick == None || then[pick].taken != None || !alike(a, then[pick]) || distance(a, then[pick], way(a.c[0])) > 64 * 64) { if (a.placed && !a.textured) loose.push_back(bent[n]); else left.push_back(bent[n]); continue; }   // a plain colour says nothing about which one it was
      then[pick].taken = bent[n]; found.push_back({bent[n], pick, 2}); byOrder++; sure++;
    }
    std::sort(left.begin(), left.end()); u32 expected = 0;
    for (u32 n : left) {
      auto& a = now[n]; auto [from_, to_] = arts.equal_range(a.art); u32 pick = None;
      if (from_ != to_) {
        // Of the shapes with the same texture the closest one, first among those drawn at the same time.
        Way w{0, 0}; if (a.placed) { Corner middle{}; for (u32 k = 0; k < a.corners; k++) middle.x += a.c[k].x / float(a.corners), middle.y += a.c[k].y / float(a.corners); w = way(middle); }
        const auto near = std::lower_bound(from_, to_, std::pair<u32, u32>{a.art, expected}), low = near - from_ > 48 ? near - 48 : from_, high = to_ - near > 48 ? near + 48 : to_; const float reach = a.placed ? 40.f : 28.f; float best = reach * reach;
        for (auto j = low; j != high; ++j) { auto& b = then[j->second]; if (b.taken != None || b.placed != a.placed || !alike(a, b) || bends(a, b.c)) continue; if (float d = away(a, b, w); d < best) best = d, pick = j->second; }
      }
      if (pick == None) { if (a.placed) loose.push_back(n); continue; }
      then[pick].taken = n; expected = pick + 1; found.push_back({n, pick, 1}); byLook++; sure += a.placed;
    }
    // Another place, or a cut to another camera: nothing to go through on the way there.
    // A view that jumps much farther than it moved before has been cut too. If it goes on like that it was only fast.
    // Some games give the unit a street that is on its way already, and only what stays before the camera has points that last.
    u32 inOrder = 0; for (auto& p : found) inOrder += p.trust == 2; if (inOrder * 5 > found.size()) look();
    std::vector<float> lengths; for (auto& p : found) if (now[p.mine].placed) { auto &a = now[p.mine].c[0], &b = then[p.theirs].c[0]; lengths.push_back(std::hypot(b.x - a.x, b.y - a.y)); }
    float usual = 0; if (!lengths.empty()) std::nth_element(lengths.begin(), lengths.begin() + std::ptrdiff_t(lengths.size() / 2), lengths.end()), usual = lengths[lengths.size() / 2];
    const float before_ = speeds[apart > 1], allowed = 20 + 2 * before_; if (placed > 20) speeds[1] = speeds[0], speeds[0] = usual;
    const bool few = sure * 2 < placed && usual > 4 + 3 * before_;
    if (placed > 20 && (sure * 3 < placed || few || usual > allowed)) { cuts++; return; }
    // Shapes that meet in a corner stay together: where they disagree about where it was, what most of them say, the surest ones above all.
    struct Plan { u32 n, trust; bool fresh; Corner c[4]; }; std::vector<Plan> plans; plans.reserve(to - from); auto plan = [&](u32 n, const Corner* c, u32 trust, bool fresh = false) { Plan p; p.n = n; p.trust = trust; p.fresh = fresh; for (u32 k = 0; k < now[n].corners; k++) p.c[k] = c[k]; plans.push_back(p); };
    struct Vote { u64 at; const Corner* c; u32 trust; }; std::vector<Vote> votes; std::vector<const Corner*> dropped; votes.reserve(found.size() * 4);
    for (auto& p : found) if (now[p.mine].placed) for (u32 k = 0; k < now[p.mine].corners; k++) if (auto& own = now[p.mine].c[k]; own.w != 1) votes.push_back({spot(own), &then[p.theirs].c[k], p.trust});
    std::stable_sort(votes.begin(), votes.end(), [](const Vote& a, const Vote& b) { return a.at < b.at; });
    // A shape found only by its texture that disagrees with most of those it touches was another one.
    { std::vector<u8> bad(found.size()); auto near_ = [&](const Corner& own) { const u64 at = spot(own); return std::lower_bound(votes.begin(), votes.end(), at, [](const Vote& v, u64 key) { return v.at < key; }); };
      for (size_t n = 0; n < found.size(); n++) if (auto& p = found[n]; p.trust == 1 && now[p.mine].placed) {
        u32 yes = 0, no = 0; for (u32 k = 0; k < now[p.mine].corners; k++) if (auto &own = now[p.mine].c[k], &old = then[p.theirs].c[k]; own.w != 1) for (auto v = near_(own); v != votes.end() && v->at == spot(own); ++v) if (v->c != &old) (std::abs(v->c->x - old.x) < 1 && std::abs(v->c->y - old.y) < 1 ? yes : no) += v->trust;
        bad[n] = no > yes;
      }
      size_t good = 0; for (size_t n = 0; n < found.size(); n++) if (bad[n]) { loose.push_back(found[n].mine); then[found[n].theirs].taken = None; for (u32 k = 0; k < 4; k++) dropped.push_back(&then[found[n].theirs].c[k]); } else found[good++] = found[n];
      found.resize(good); std::sort(dropped.begin(), dropped.end()); std::erase_if(votes, [&](const Vote& v) { return std::binary_search(dropped.begin(), dropped.end(), v.c); }); }
    size_t kept = 0; for (size_t i = 0, first = 0; i < votes.size(); i++) {                  // those that agree become one
      const Vote v = votes[i]; if (!kept || votes[kept - 1].at != v.at) first = kept; size_t j = first; while (j < kept && !(std::abs(votes[j].c->x - v.c->x) < 1 && std::abs(votes[j].c->y - v.c->y) < 1)) j++;
      if (j < kept) votes[j].trust += v.trust; else votes[kept++] = v;
    }
    votes.resize(kept);
    auto chosen = [&](const Corner& own) -> const Corner* { if (own.w == 1) return nullptr; const u64 at = spot(own); auto s = std::lower_bound(votes.begin(), votes.end(), at, [](const Vote& v, u64 key) { return v.at < key; }); const Vote* best = nullptr; for (; s != votes.end() && s->at == at; ++s) if (!best || s->trust > best->trust) best = &*s; return best ? best->c : nullptr; };
    for (auto& p : found) {
      auto& a = now[p.mine]; Corner c[4], own[4]; for (u32 k = 0; k < a.corners; k++) { c[k] = own[k] = then[p.theirs].c[k]; if (a.placed) if (auto* b = chosen(a.c[k]); b && (std::abs(b->x - c[k].x) >= 1 || std::abs(b->y - c[k].y) >= 1)) c[k].x = b->x, c[k].y = b->y, c[k].w = b->w; }
      if (!bends(a, c)) plan(p.mine, c, p.trust); else if (p.trust > 1) plan(p.mine, own, p.trust); else loose.push_back(p.mine);
    }
    float bright = 0, was = 0; for (auto& p : found) if (now[p.mine].placed) for (u32 k = 0; k < now[p.mine].corners; k++) { auto &a = now[p.mine].c[k], &b = then[p.theirs].c[k]; bright += a.r + a.g + a.b; was += b.r + b.g + b.b; }
    const float fade = bright > 0 ? std::clamp(was / bright, 0.f, 2.f) : 1;   // the whole view gets darker or lighter, and new shapes with it
    // What is new to the picture, was cut in another way, or belongs to a model that the game changed for another one. Shapes that touch
    // are one thing, and each place has one way for all the shapes that meet there, so that nothing falls apart.
    struct Spot { u64 at; Corner own, was; bool known; }; std::vector<Spot> spots; for (u32 n : loose) for (u32 k = 0; k < now[n].corners; k++) spots.push_back({spot(now[n].c[k]), now[n].c[k], {}, false});
    std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.at < b.at; }); spots.erase(std::unique(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.at == b.at; }), spots.end());
    auto find = [&](const Corner& c) { return u32(std::lower_bound(spots.begin(), spots.end(), spot(c), [](const Spot& s, u64 key) { return s.at < key; }) - spots.begin()); };
    std::vector<u32> root(spots.size()), corner(loose.size() * 4); for (u32 i = 0; i < root.size(); i++) root[i] = i; auto top = [&](u32 i) { while (root[i] != i) i = root[i] = root[root[i]]; return i; };
    for (u32 n = 0; n < loose.size(); n++) for (u32 k = 0; k < now[loose[n]].corners; k++) { corner[n * 4 + k] = find(now[loose[n]].c[k]); if (k) root[top(corner[n * 4 + k])] = top(corner[n * 4]); }
    struct Thing { u32 known = 0, still = 0, places = 0, shapes = 0; float x = 0, y = 0, mx = 0, my = 0, left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f; bool world = false, whole = false; Way w{0, 0}; }; std::vector<Thing> things(spots.size());
    for (u32 i = 0; i < spots.size(); i++) {
      auto& s = spots[i]; auto& t = things[top(i)]; const Corner& own = s.own; Corner o; t.places++; t.mx += own.x; t.my += own.y; t.left = std::min(t.left, own.x); t.right = std::max(t.right, own.x); t.top = std::min(t.top, own.y); t.bottom = std::max(t.bottom, own.y);
      if (auto* b = chosen(own)) s.was = *b, s.known = true;
      else if (own.id) { const Way w = way(own); float best = 24 * 24; auto [k, e] = points.equal_range(own.id); for (; k != e; ++k) if (then[k->second >> 2].taken == None) { auto& b = then[k->second >> 2].c[k->second & 3]; const float dx = b.x - own.x - w.x, dy = b.y - own.y - w.y; if (dx * dx + dy * dy < best) best = dx * dx + dy * dy, s.was = b, s.known = true; } }
      if (s.known) { t.known++; t.x += s.was.x - own.x; t.y += s.was.y - own.y; if (view.known && own.w != 1 && view.was(own, o) && std::abs(o.x - s.was.x) < 1.5f && std::abs(o.y - s.was.y) < 1.5f) t.still++; }
    }
    for (u32 n = 0; n < loose.size(); n++) things[top(corner[n * 4])].shapes++;
    for (u32 i = 0; i < things.size(); i++) if (auto& t = things[i]; t.places) {
      const float mx = t.mx / float(t.places), my = t.my / float(t.places); t.world = view.known && t.known && t.still * 5 >= t.known * 4; t.w = t.known ? Way{t.x / float(t.known), t.y / float(t.known)} : way({mx, my, 1, 0, 0, 0, 0});
      if (t.world || t.known * 4 >= t.places) continue;
      // Hardly anything of it was there. It stays as the view has it until the whole picture is known, see mend.
      if (!t.known && view.known && t.shapes < 4) t.world = true; else t.whole = true, t.w = {0, 0};
    }
    for (u32 i = 0; i < spots.size(); i++) {
      auto& s = spots[i]; auto& t = things[top(i)]; Corner o; if (t.whole) s.known = false;
      if (t.world && !s.known && s.own.w != 1 && view.was(s.own, o)) s.was = o, s.known = true; if (t.whole) s.was = s.own, s.was.x += t.w.x, s.was.y += t.w.y, s.known = true;
    }
    std::vector<Sum> sums(spots.size()); for (u32 pass = 0; pass < 4; pass++) {      // the others go with their neighbours
      bool any = false; for (u32 n = 0; n < loose.size(); n++) for (u32 k = 0; k < now[loose[n]].corners; k++) if (!spots[corner[n * 4 + k]].known) for (u32 o = 0; o < now[loose[n]].corners; o++) if (auto& b = spots[corner[n * 4 + o]]; b.known) { auto& u = sums[corner[n * 4 + k]]; u.x += b.was.x - b.own.x; u.y += b.was.y - b.own.y; u.n++; any = true; }
      if (!any) break; for (u32 i = 0; i < spots.size(); i++) if (auto& s = spots[i]; !s.known && sums[i].n) s.was = s.own, s.was.x += sums[i].x / float(sums[i].n), s.was.y += sums[i].y / float(sums[i].n), s.known = true;
    }
    for (u32 n = 0; n < loose.size(); n++) {
      auto& a = now[loose[n]]; Corner c[4]; const auto& t = things[top(corner[n * 4])];
      for (u32 k = 0; k < a.corners; k++) { auto& s = spots[corner[n * 4 + k]]; if (s.known) c[k] = s.was; else c[k] = a.c[k], c[k].x += t.w.x, c[k].y += t.w.y; }
      if (!t.world && !t.whole && bends(a, c)) for (u32 k = 0; k < a.corners; k++) c[k] = a.c[k], c[k].x += t.w.x, c[k].y += t.w.y;
      for (u32 k = 0; k < a.corners; k++) c[k].r = std::min(a.c[k].r * fade, 255.f), c[k].g = std::min(a.c[k].g * fade, 255.f), c[k].b = std::min(a.c[k].b * fade, 255.f);
      byPlace++; plan(loose[n], c, 0, t.whole);
    }
    mend(plans, view, fade); for (auto& p : plans) {
      auto& a = now[p.n]; go(a, p.c, parts); if (!view.known) continue;
      for (u32 k = 0; k < a.corners && a.moves; k++) if (Corner o; a.c[k].w != 1 && view.was(a.c[k], o)) a.moves = std::hypot(o.x - p.c[k].x, o.y - p.c[k].y) > 2 + std::hypot(o.x - a.c[k].x, o.y - a.c[k].y) / 4;
    }
    // Under it, what has left the screen since. Without it the empty corners would show the colour behind everything.
    u32 first = None; if (!under) for (size_t n = from; n < to && first == None; n++) if (now[n].placed && now[n].first != None) first = u32(n);
    if (View back; first != None) {
      under = true; const bool known = view.back(back);
      const size_t old = gone.size();
      // The order in which things are drawn says what hides what, so each one goes among those that were drawn around it then.
      std::vector<u32> line; for (auto& s : then) if (s.placed && s.taken != None && s.taken >= from && s.taken < to && now[s.taken].first != None) line.push_back(now[s.taken].first);
      // A shape that was found, but lies beside the screen now, is not in the drawing list either. Its way is known. One that was only taken for another with the same texture is missing as well.
      std::vector<u32> of(to - from, None); for (u32 i = 0; i < plans.size(); i++) of[plans[i].n - from] = i;
      enum class Fate { Here, Beside, Missing }; auto fate = [&](const Shape& s) {
        if (s.taken == None || s.taken < from || s.taken >= to) return s.taken == None ? Fate::Missing : Fate::Here;
        const u32 i = of[s.taken - from]; if (i == None) return Fate::Here;
        for (u32 k = 0; k < s.corners; k++) if (std::abs(plans[i].c[k].x - s.c[k].x) > 4 || std::abs(plans[i].c[k].y - s.c[k].y) > 4) return plans[i].trust > 1 ? Fate::Here : Fate::Missing;
        return now[s.taken].first == None ? Fate::Beside : Fate::Here;
      };
      // A map or a mirror has an area of its own. Those of the picture before are now where the shapes found in them are.
      struct Area { const Shape *then, *now; }; std::vector<Area> areas; auto same = [](const Shape& a, const Shape& b) { return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom; };
      for (auto& s : then) if (s.placed && s.taken != None && s.taken >= from && s.taken < to && now[s.taken].right - now[s.taken].left == s.right - s.left && now[s.taken].bottom - now[s.taken].top == s.bottom - s.top && std::none_of(areas.begin(), areas.end(), [&](const Area& o) { return same(*o.then, s); })) areas.push_back({&s, &now[s.taken]});
      // One without a depth goes as what it touched.
      Ways ways; for (auto& s : then) if (s.placed && s.taken != None && s.taken >= from && s.taken < to) if (const u32 i = of[s.taken - from]; i != None && plans[i].trust > 1) for (u32 k = 0; k < s.corners; k++) if (s.c[k].w != 1) ways.add(s.c[k], now[s.taken].c[k].x - s.c[k].x, now[s.taken].c[k].y - s.c[k].y);
      ways.ready(); size_t come = 0; for (auto& s : then) {
        const bool listed = s.taken != None && s.placed && s.taken >= from && s.taken < to && now[s.taken].first != None; come += listed; if (s.kept == None) continue;
        const Fate f = fate(s); const bool flat = s.c[0].w == 1 || s.c[1].w == 1 || s.c[2].w == 1; if (f == Fate::Here || (f == Fate::Missing && !flat && (s.moves || !known))) continue;
        Way goes[3], mean{0, 0}; bool has[3]{}; if (flat) { u32 n = 0; for (u32 k = 0; k < 3; k++) if ((has[k] = ways.look(s.c[k], goes[k]))) mean.x += goes[k].x, mean.y += goes[k].y, n++; if (!n) continue; mean.x /= float(n); mean.y /= float(n); }
        const auto area = std::find_if(areas.begin(), areas.end(), [&](const Area& o) { return same(*o.then, s); }); if (area == areas.end()) continue;
        const Shape& a = *area->now; const float w = float(a.right - a.left + 1), h = float(a.bottom - a.top + 1);
        u32 around[8], many = 0; for (size_t k = come > 4 ? come - 4 : 0; k < std::min(come + 4, line.size()); k++) around[many++] = line[k]; std::sort(around, around + many);
        Gone g{s.kept, many ? around[many / 2] : now[first].first, parts, {}, {}, {}, {}, {}, {}, fade > 0.1f ? 1 / fade : 1, a.left, a.top, a.right, a.bottom}; bool all = true, out = f == Fate::Beside; Corner o;
        for (u32 k = 0; k < 3 && all; k++) {
          if (flat) o = s.c[k], o.w = 1, o.x += has[k] ? goes[k].x : mean.x, o.y += has[k] ? goes[k].y : mean.y; else if (f == Fate::Beside) o = now[s.taken].c[k], all = o.w != 1; else all = back.was(s.c[k], o);
          out |= o.x < 0 || o.y < 0 || o.x > w || o.y > h; g.x[k] = s.c[k].x + float(a.left); g.y[k] = s.c[k].y + float(a.top); g.w[k] = flat ? 1 : s.c[k].w; g.x1[k] = o.x + float(a.left); g.y1[k] = o.y + float(a.top); g.w1[k] = o.w;
        }
        if (all && out) gone.push_back(g);
      }
      std::stable_sort(gone.begin() + std::ptrdiff_t(old), gone.end(), [](const Gone& a, const Gone& b) { return a.before < b.before; });
    }
    if (!check) return;
    u32 stretched = 0; for (auto& p : plans) if (auto& a = now[p.n]; a.placed && wrong(a, p.c, view)) { stretched++; } stretches.push_back(stretched);
    std::sort(finals.begin(), finals.end(), [](const Final& a, const Final& b) { return a.at < b.at; }); u32 split = 0;
    for (size_t i = 0, j = 0; i < finals.size(); i = j) { bool open = false; for (j = i; j < finals.size() && finals[j].at == finals[i].at; j++) open |= std::abs(finals[j].x - finals[i].x) > 1.5f || std::abs(finals[j].y - finals[i].y) > 1.5f; split += open; }
    finals.clear(); torn += split; worst = std::max(worst, split); tears.push_back(split);
  }
  void go(const Shape& a, const Corner* c, u32 parts) {
    if (check && a.placed) for (u32 k = 0; k < a.corners; k++) if (a.c[k].w != 1) finals.push_back({spot(a.c[k]), c[k].x, c[k].y});
    bool any = false; for (u32 k = 0; k < a.corners; k++) any |= c[k].x != a.c[k].x || c[k].y != a.c[k].y || c[k].r != a.c[k].r || c[k].g != a.c[k].g || c[k].b != a.c[k].b;
    if (!any) return;
    static constexpr u8 Order[] = {0, 1, 2, 1, 2, 3}; const float l = a.left, t = a.top;
    for (u32 at : {a.first, a.again}) if (at != None) for (u32 i = 0; i < (a.corners == 4 ? 6u : 3u); i++) { const u32 k = Order[i]; moved.push_back({at + i, c[k].x + l, c[k].y + t, c[k].w, c[k].r - a.c[k].r, c[k].g - a.c[k].g, c[k].b - a.c[k].b, parts, a.c[k].x + l, a.c[k].y + t}); }
  }
};

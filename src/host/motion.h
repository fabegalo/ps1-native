// Pictures between the pictures of a game. Many games finish a new one only every second or third time the screen is drawn.
// Each shape of a new picture is looked for in the one before, and drawn again at places on the way from there to here.
// The game is not involved: it keeps its pace and everything it reads. What is seen comes a part of its picture later instead.
// The best sign of a shape is the point of the model that the geometry unit was given, which stays the same while the thing or the
// camera moves. Models that bend change their points, but not the order in which the unit gets them. What is left is found by its
// texture, close to where the things around it came from.
#pragma once
#include "gpu.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>

class Motion {
public:
  struct Moved { u32 at; float x, y, w, r, g, b; u32 steps; float x1, y1; };   // vertex of the drawing list: where it was, in the area of the new picture, its depth then, how much its colour differed, the parts its way is divided into, and its place now as the game gave it
  std::vector<Moved> moved;
  u32 rate = 0;                                                        // pictures wanted for each one of the console's screen; 0 is off
  u32 most = 0;                                                        // pictures in between that can be drawn
  u32 apart = 1;                                                       // compares with the picture before, or for tests with the one before that
  u32 pictures = 0, cuts = 0, views = 0, every[9]{}; u64 shapes = 0, byModel = 0, byOrder = 0, byLook = 0, byPlace = 0;   // for reports

  void clear() { now.clear(); then.clear(); between.clear(); ends.clear(); moved.clear(); done = 0; steps = next = 1; age = last = before = 0; pending = false; }

  // A shape of the picture being made. first and again are its vertices in the drawing list, or None: those that are drawn twice have both.
  static constexpr u32 None = ~0u;
  void shape(const Follower::Draw& d, const Follower::Vertex* v, u32 corners, u32 first, u32 again) {
    Shape s; s.first = first; s.again = again; s.corners = u8(corners); s.placed = d.placed; s.room = d.room; s.left = s16(d.left); s.top = s16(d.top); s.right = s16(d.right); s.bottom = s16(d.bottom);
    u32 look = (d.textured ? (d.page & 0x1ff) | (d.clut & 0x7fff) << 9 : 0) ^ (u32(d.textured) << 24 | u32(d.semi) << 25 | u32(d.raw) << 26 | corners << 27), art = look, model = look, chain = look; bool known = true, ordered = corners == 3;
    for (u32 i = 0; i < corners; i++) { s.c[i] = {v[i].x - float(d.left), v[i].y - float(d.top), v[i].w, v[i].r, v[i].g, v[i].b, v[i].id}; known &= v[i].id != 0; ordered &= v[i].order != 0; chain = mix(chain, v[i].order - v[0].order); model = mix(model, v[i].id); art = mix(art, d.textured ? u32(v[i].u) | u32(v[i].v) << 9 : 0); }
    if (corners == 4) art = mix(art, u32(s32(v[3].x - v[0].x)) << 12 ^ u32(s32(v[3].y - v[0].y)));   // flat art of another size is something else
    s.placed |= known; s.model = known ? model | 1 : 0; s.art = art; s.chain = ordered ? mix(chain, d.textured ? art : 0) | 1 : 0; s.order = v[0].order; now.push_back(s);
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
  void field() { age++; if (++since > 8) { last = before = 0; next = 1; } }
  // Which picture goes to the screen now: 0 the game's own, or one of those in between. half: the second time for the same picture of the console.
  u32 choose() {
    if (pending) pending = false, turn = 0; else turn++;
    const u32 place = turn / hold + 1; return place < showing ? place : 0;
  }
  u32 needed() const { return steps - 1; }                             // of the picture being made

  // Finds the way of every new shape. place(vertex) gives where the drawing list has a vertex now.
  void resolve() {
    moved.clear(); size_t from = done;
    for (auto& e : ends) { match(from, e.at, e.steps); from = e.at; if (apart > 1) std::swap(then, between), between.assign(now.begin() + std::ptrdiff_t(start), now.begin() + std::ptrdiff_t(e.at)); else then.assign(now.begin() + std::ptrdiff_t(start), now.begin() + std::ptrdiff_t(e.at)); start = e.at; index(); }
    ends.clear(); match(from, now.size(), steps);
    if (start) now.erase(now.begin(), now.begin() + std::ptrdiff_t(start)), start = 0;
    for (auto& s : now) s.first = s.again = None;
    done = now.size(); if (done > Limit) now.clear(), done = 0;
  }

private:
  struct Corner { float x, y, w, r, g, b; u32 id; };
  struct Shape { Corner c[4]; u32 first, again, model, art, chain, order; s16 left, top, right, bottom; u8 corners; bool placed, room; u32 taken = None; };
  struct End { size_t at; u32 steps; };
  struct Way { float x, y; };
  static constexpr size_t Limit = 60000;
  static constexpr s32 Cell = 32, Across = 34, Down = 20;
  std::vector<Shape> now, then, between; std::vector<End> ends; size_t done = 0, start = 0; u64 screen = ~u64(0);
  // Shapes by a key, in order: made once for a picture and then only read, which costs far less than a hash table.
  struct Table {
    std::vector<std::pair<u32, u32>> all; void add(u32 key, u32 value) { all.push_back({key, value}); } void ready() { std::sort(all.begin(), all.end()); }
    auto equal_range(u32 key) const { const auto a = std::lower_bound(all.begin(), all.end(), std::pair<u32, u32>{key, 0}); auto b = a; while (b != all.end() && b->first == key) ++b; return std::pair{a, b}; }
  } models, points, chains, arts;
  float speeds[2]{}; u32 steps = 1, next = 1, age = 0, last = 0, before = 0, since = 0, showing = 1, hold = 1, holding = 1, turn = 0; bool pending = false;

  static u32 mix(u32 h, u32 v) { h = (h ^ v) * 0x9e3779b1u; return h ^ h >> 15; }

  template<class F> bool end(F touches) {
    const size_t from = ends.empty() ? start : ends.back().at; bool any = false; for (size_t i = from; i < now.size() && !any; i++) any = touches(now[i]);
    if (!any) return false;
    ends.push_back({now.size(), steps}); pictures++; const u32 took = std::max(1u, age); every[std::min(took, 8u)]++; since = 0; age = 0;
    showing = steps; hold = holding; pending = true;
    // The next picture will probably take as long as the last ones. Of two different times the shorter one, so that it is finished in time.
    before = last; last = took; const u32 wanted = (before ? std::min(last, before) : 1) * rate;
    holding = 1; while ((wanted + holding - 1) / holding > most + 1) holding++;
    steps = apart > 1 ? 2 : wanted <= 1 || wanted > 8 * rate ? 1 : (wanted + holding - 1) / holding; return true;
  }
  void index() {
    for (Table* t : {&models, &points, &chains, &arts}) t->all.clear();
    for (u32 i = 0; i < then.size(); i++) { auto& s = then[i]; s.taken = None; if (s.model) models.add(s.model, i); if (s.chain) chains.add(s.chain, i); arts.add(s.art, i); for (u32 k = 0; k < s.corners; k++) if (s.c[k].id) points.add(s.c[k].id, i << 2 | k); }
    for (Table* t : {&models, &points, &chains, &arts}) t->ready();
  }

  // A small shape does not become a large one, or another, from one picture to the next. The same corners of two things that look alike would do that.
  static bool bends(const Shape& a, const Corner* c) {
    float side = 0, apart_ = 0; for (u32 k = 0; k < a.corners; k++) for (u32 o = 0; o < k; o++) {
      const float ax = a.c[k].x - a.c[o].x, ay = a.c[k].y - a.c[o].y, bx = c[k].x - c[o].x, by = c[k].y - c[o].y;
      side = std::max(side, std::min(ax * ax + ay * ay, bx * bx + by * by)); apart_ = std::max(apart_, (ax - bx) * (ax - bx) + (ay - by) * (ay - by));
    }
    const float most_ = std::sqrt(side) * 0.5f + 3; return apart_ > most_ * most_;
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
    void find(const Pairs& pairs) {
      known = false; if (pairs.size() < 24) return;
      auto fits = [&](const View& v, u32 n) { Corner o; const auto& [a, b] = pairs[n]; return v.was(*a, o) && std::abs(o.x - b->x) < 0.8f && std::abs(o.y - b->y) < 0.8f; };
      const u32 count = u32(pairs.size()), jump = count / 200 + 1; u32 random = 12345, most_ = 0; View best; auto draw = [&] { random = random * 1664525u + 1013904223u; return (random >> 8) % count; };
      for (u32 n = 0; n < 80; n++) {
        View v; if (!v.fit(pairs, {draw(), draw(), draw(), draw(), draw()})) continue;
        u32 hits = 0, tried = 0; for (u32 i = n % jump; i < count; i += jump) hits += fits(v, i), tried++; if (hits > most_) most_ = hits, best = v; if (hits * 10 > tried * 9) break;
      }
      for (u32 round = 0; round < 3; round++) { std::vector<u32> use; for (u32 i = 0; i < count; i++) if (fits(best, i)) use.push_back(i); if (use.size() < 16 || use.size() * 4 < count || !best.fit(pairs, use)) return; }
      *this = best; known = true;
    }
  };
  static u64 spot(const Corner& c) { u32 x, y; memcpy(&x, &c.x, 4); memcpy(&y, &c.y, 4); return u64(x) << 32 | y; }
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
    // Bent models: the way from one order to the other stays the same along a model, so the shape before tells it for the next one.
    std::sort(rest.begin(), rest.end(), [&](u32 a, u32 b) { return now[a].order < now[b].order; }); u32 shift = 0; Way last{0, 0}; bool led = false;
    for (u32 n : rest) {
      auto& a = now[n]; u32 pick = None; if (!a.chain) { left.push_back(n); continue; }
      const Way w = led ? last : way(a.c[0]); float best = 48 * 48; auto [i, e] = chains.equal_range(a.chain);
      for (; i != e; ++i) { auto& b = then[i->second]; if (b.taken != None || !alike(a, b) || bends(a, b.c)) continue; float d = distance(a, b, w); if (led && b.order - a.order != shift) d = d * 4 + 64; if (d < best) best = d, pick = i->second; }
      if (pick == None) { left.push_back(n); continue; }
      auto& b = then[pick]; b.taken = n; shift = b.order - a.order; last = {b.c[0].x - a.c[0].x, b.c[0].y - a.c[0].y}; led = true; found.push_back({n, pick, 2}); byOrder++; sure++;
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
    std::vector<float> lengths; for (auto& p : found) if (now[p.mine].placed) { auto &a = now[p.mine].c[0], &b = then[p.theirs].c[0]; lengths.push_back(std::hypot(b.x - a.x, b.y - a.y)); }
    float usual = 0; if (!lengths.empty()) std::nth_element(lengths.begin(), lengths.begin() + std::ptrdiff_t(lengths.size() / 2), lengths.end()), usual = lengths[lengths.size() / 2];
    const float allowed = 20 + 2 * speeds[apart > 1]; if (placed > 20) speeds[1] = speeds[0], speeds[0] = usual;
    if (placed > 20 && (sure * 3 < placed || usual > allowed)) { cuts++; return; }
    // Shapes that meet in a corner stay together: where they disagree about where it was, what most of them say, the surest ones above all.
    struct Vote { u64 at; const Corner* c; u32 trust; }; std::vector<Vote> votes; votes.reserve(found.size() * 4);
    for (auto& p : found) if (now[p.mine].placed) for (u32 k = 0; k < now[p.mine].corners; k++) if (auto& own = now[p.mine].c[k]; own.w != 1) votes.push_back({spot(own), &then[p.theirs].c[k], p.trust});
    std::stable_sort(votes.begin(), votes.end(), [](const Vote& a, const Vote& b) { return a.at < b.at; });
    size_t kept = 0; for (size_t i = 0, first = 0; i < votes.size(); i++) {                  // those that agree become one
      const Vote v = votes[i]; if (!kept || votes[kept - 1].at != v.at) first = kept; size_t j = first; while (j < kept && !(std::abs(votes[j].c->x - v.c->x) < 1 && std::abs(votes[j].c->y - v.c->y) < 1)) j++;
      if (j < kept) votes[j].trust += v.trust; else votes[kept++] = v;
    }
    votes.resize(kept);
    auto chosen = [&](const Corner& own) -> const Corner* { if (own.w == 1) return nullptr; const u64 at = spot(own); auto s = std::lower_bound(votes.begin(), votes.end(), at, [](const Vote& v, u64 key) { return v.at < key; }); const Vote* best = nullptr; for (; s != votes.end() && s->at == at; ++s) if (!best || s->trust > best->trust) best = &*s; return best ? best->c : nullptr; };
    for (auto& p : found) {
      auto& a = now[p.mine]; Corner c[4], own[4]; for (u32 k = 0; k < a.corners; k++) { c[k] = own[k] = then[p.theirs].c[k]; if (a.placed) if (auto* b = chosen(a.c[k]); b && (std::abs(b->x - c[k].x) >= 1 || std::abs(b->y - c[k].y) >= 1)) c[k].x = b->x, c[k].y = b->y, c[k].w = b->w; }
      go(a, bends(a, c) ? own : c, parts);
    }
    float bright = 0, was = 0; for (auto& p : found) if (now[p.mine].placed) for (u32 k = 0; k < now[p.mine].corners; k++) { auto &a = now[p.mine].c[k], &b = then[p.theirs].c[k]; bright += a.r + a.g + a.b; was += b.r + b.g + b.b; }
    const float fade = bright > 0 ? std::clamp(was / bright, 0.f, 2.f) : 1;   // the whole view gets darker or lighter, and new shapes with it
    // What is new to the picture, or was cut in another way: its corners go with the shapes that share them, or with what is around.
    for (u32 n : loose) {
      auto& a = now[n]; Corner c[4], still[4]; bool known[4]{}, world = view.known; u32 hits = 0; Way sum{0, 0}; for (u32 k = 0; k < a.corners; k++) world = world && a.c[k].w != 1 && view.was(a.c[k], still[k]);
      for (u32 k = 0; k < a.corners; k++) {
        const Corner& own = a.c[k];
        if (auto* b = chosen(own)) { c[k] = *b; known[k] = true; if (world && (std::abs(b->x - still[k].x) > 1.5f || std::abs(b->y - still[k].y) > 1.5f)) world = false; }     // it belongs to a thing that moves by itself
        else if (own.id) { const Way w = way(own); float best = 24 * 24; auto [i, e] = points.equal_range(own.id); for (; i != e; ++i) { auto& b = then[i->second >> 2].c[i->second & 3]; const float dx = b.x - own.x - w.x, dy = b.y - own.y - w.y; if (dx * dx + dy * dy < best) best = dx * dx + dy * dy, c[k] = b, known[k] = true; } }
        if (known[k]) hits++, sum.x += c[k].x - own.x, sum.y += c[k].y - own.y;
      }
      if (world) for (u32 k = 0; k < a.corners; k++) c[k] = still[k], known[k] = true;
      for (u32 k = 0; k < a.corners; k++) if (!known[k]) { const Way w = hits ? Way{sum.x / float(hits), sum.y / float(hits)} : way(a.c[k]); c[k] = a.c[k]; c[k].x += w.x; c[k].y += w.y; }
      for (u32 k = 0; k < a.corners; k++) c[k].r = std::min(a.c[k].r * fade, 255.f), c[k].g = std::min(a.c[k].g * fade, 255.f), c[k].b = std::min(a.c[k].b * fade, 255.f);
      if (!world && bends(a, c)) { Corner middle = a.c[0]; for (u32 k = 1; k < a.corners; k++) middle.x += a.c[k].x, middle.y += a.c[k].y; middle.x /= float(a.corners); middle.y /= float(a.corners); const Way w = way(middle); for (u32 k = 0; k < a.corners; k++) c[k] = a.c[k], c[k].x += w.x, c[k].y += w.y; }
      byPlace++; go(a, c, parts);
    }
  }
  void go(const Shape& a, const Corner* c, u32 parts) {
    bool any = false; for (u32 k = 0; k < a.corners; k++) any |= c[k].x != a.c[k].x || c[k].y != a.c[k].y || c[k].r != a.c[k].r || c[k].g != a.c[k].g || c[k].b != a.c[k].b;
    if (!any) return;
    static constexpr u8 Order[] = {0, 1, 2, 1, 2, 3}; const float l = a.left, t = a.top;
    for (u32 at : {a.first, a.again}) if (at != None) for (u32 i = 0; i < (a.corners == 4 ? 6u : 3u); i++) { const u32 k = Order[i]; moved.push_back({at + i, c[k].x + l, c[k].y + t, c[k].w, c[k].r - a.c[k].r, c[k].g - a.c[k].g, c[k].b - a.c[k].b, parts, a.c[k].x + l, a.c[k].y + t}); }
  }
};

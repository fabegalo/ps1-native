// Pictures in between: a small world seen by a moving camera, whose real places half of the way are known.
#include "motion.h"
#include <cstdio>
#include <string>

static int failed = 0;
#define CHECK(c) do { if (!(c)) { failed++; printf("%s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

namespace {
struct Place { float x, y, z; };
struct Camera { float x, y, z, turn; };
Follower::Vertex see(Place p, const Camera& c, u32 id, u32 order) {
  const float dx = p.x - c.x, dy = p.y - c.y, dz = p.z - c.z, s = std::sin(c.turn), k = std::cos(c.turn), z = dz * k + dx * s;
  return {160 + 256 * (dx * k - dz * s) / z, 120 + 256 * dy / z, z, 128, 128, 128, 0, 0, id, order};
}
// Halfway in space: what a picture in between has to show.
struct World {
  Motion m; u32 list = 0, order = 1, picture = 0; std::vector<std::pair<Follower::Vertex, Follower::Vertex>> wanted; Follower::Draw d{};
  void begin() { const bool odd = picture++ & 1; d = {}; d.left = 0; d.right = 319; d.top = odd ? 240 : 0; d.bottom = d.top + 239; d.placed = d.all = true; m.moved.clear(); wanted.clear(); list = 0; }
  void triangle(const Place* now, const Place* then, const Camera& a, const Camera& b, const u32* ids, bool listed = true) {
    Follower::Vertex v[3]; for (u32 i = 0; i < 3; i++) { v[i] = see(now[i], b, ids[i], ids[i] ? order++ : 0); auto o = see(then[i], a, ids[i], 0); Follower::Vertex half = v[i]; half.w = (v[i].w + o.w) / 2; half.x = (v[i].x * v[i].w + o.x * o.w) / 2 / half.w; half.y = (v[i].y * v[i].w + o.y * o.w) / 2 / half.w; wanted.push_back({v[i], half}); v[i].y += float(d.top); }
    if (!listed) { m.shape(d, v, 3, Motion::None, Motion::None); wanted.resize(list); return; }                // beside the screen: nothing to draw
    m.shape(d, v, 3, list, Motion::None); list += 3;
  }
  // The furthest that a corner is from where it should be.
  float finish() {
    m.resolve(); std::vector<Follower::Vertex> at; for (auto& w : wanted) at.push_back(w.first);
    for (auto& p : m.moved) if (p.steps == 2) { auto& v = at[p.at]; const float w = (v.w + p.w) / 2; if (v.w != 1 && p.w != 1) { v.x = (v.x * v.w + p.x * p.w) / 2 / w; v.y = (v.y * v.w + (p.y - float(d.top)) * p.w) / 2 / w; } else v.x = (v.x + p.x) / 2, v.y = (v.y + p.y - float(d.top)) / 2; }
    float worst = 0; for (size_t i = 0; i < at.size(); i++) worst = std::max({worst, std::abs(at[i].x - wanted[i].second.x), std::abs(at[i].y - wanted[i].second.y)}); return worst;
  }
  void show() { m.field(); m.shown({0, u32(d.top), 320, 240, false, false}); m.choose(); m.field(); m.choose(); }
};

void world() {
  World w; w.m.rate = 1; w.m.most = 3; auto camera = [](u32 n) { return Camera{float(n) * 12, 0, float(n) * 20, float(n) * 0.02f}; };
  for (u32 n = 0; n < 12; n++) {
    const Camera a = camera(n ? n - 1 : 0), b = n == 9 ? Camera{4000, 0, 3000, 0.4f} : camera(n); w.begin();
    // Tiles of a floor with points of their own, posts that are all the same model, a part of the floor that the game cuts in another way every time, and a model that bends.
    for (u32 j = 0; j < 6; j++) for (u32 i = 0; i < 8; i++) { const float x = float(i) * 200 - 700, z = float(j) * 200 + 700; const Place p[] = {{x, 150, z}, {x + 200, 150, z}, {x, 150, z + 200}}; const u32 k = (j * 8 + i) * 3 + 100, ids[] = {k, k + 1, k + 2}; w.triangle(p, p, a, b, ids); }
    for (u32 i = 0; i < 5; i++) { const float x = float(i) * 260 - 500; const Place p[] = {{x, -80, 1100}, {x + 20, -80, 1100}, {x, 100, 1100}}; const u32 ids[] = {7, 8, 9}; if (i || n % 3) w.triangle(p, p, a, b, ids); }
    { const float cut = float(n) * 9; const Place p[] = {{-100 + cut, 150, 900}, {40 + cut, 150, 900}, {-60, 150, 1040 + cut}}; const u32 ids[] = {0, 0, 0}; w.triangle(p, p, a, b, ids); }
    auto bent = [](u32 i, u32 n) { return Place{float(i % 5) * 30 + float(n) * 6, std::sin(float(i) + float(n) * 0.2f) * 40, 800 + float(i % 3) * 25}; };
    for (u32 i = 0; i < 10; i++) { const Place p[] = {bent(i, n), bent(i + 1, n), bent(i + 5, n)}, q[] = {bent(i, n ? n - 1 : 0), bent(i + 1, n ? n - 1 : 0), bent(i + 5, n ? n - 1 : 0)}; const u32 ids[] = {9000 + n * 64 + i, 9000 + n * 64 + i + 1, 9000 + n * 64 + i + 5}; w.triangle(p, q, a, b, ids); }
    const u32 cuts = w.m.cuts; const float worst = w.finish();
    if (n >= 3 && n < 9) { if (worst > 0.5f) printf("picture %u: a corner is %.2f pixels off\n", n, worst); CHECK(worst <= 0.5f); }
    if (n == 9) { CHECK(w.m.cuts == cuts + 1); CHECK(w.m.moved.empty()); }               // another camera: nothing in between
    w.show();
  }
  CHECK(w.m.views > 4);
}

// A game changes a model for another one, with other shapes in another pose. In between it is one of them in one piece, and stands on the same feet.
void swapped() {
  World w; w.m.rate = 1; w.m.most = 3; const Camera eye{0, 0, 0, 0};
  auto body = [](u32 i, u32 j, bool bowed) { const float a = float(i) * 0.7f, h = float(j) * 14, lean = bowed ? h * h / 160 : 0; return Place{std::cos(a) * (30 + float(j % 3) * 9) + (bowed ? 5 * std::sin(h) : 0), 100 - h * (bowed ? 0.72f : 1) , 700 - lean + std::sin(a) * 30}; };
  for (u32 n = 0; n < 9; n++) {
    const bool bowed = n >= 6; w.begin();
    for (u32 j = 0; j < 6; j++) for (u32 i = 0; i < 8; i++) { const float x = float(i) * 200 - 700, z = float(j) * 200 + 700; const Place p[] = {{x, 150, z}, {x + 200, 150, z}, {x, 150, z + 200}}; const u32 k = (j * 8 + i) * 3 + 100, ids[] = {k, k + 1, k + 2}; w.triangle(p, p, eye, eye, ids); }
    const u32 from = w.list; std::vector<Follower::Vertex> own; u32 id = 5000 + n * 1000; if (bowed) w.order += 37;
    for (u32 j = 0; j < 9; j++) for (u32 i = 0; i < 9; i++) for (u32 half = 0; half < 2; half++) {
      if (bowed && (i * 5 + j * 3 + half) % 7 == 0) continue;                                // seen from another side, some shapes are hidden
      const u32 a = bowed ? (i * 2) % 9 : i, b = bowed ? 8 - j : j; const u32 c[3][2] = {{a + half, b}, {a + 1, b + half}, {a, b + 1}}; Place p[3]; u32 ids[3]; for (u32 k = 0; k < 3; k++) p[k] = body(c[k][0] % 9, c[k][1], bowed), ids[k] = id + c[k][0] % 9 + c[k][1] * 9;
      w.triangle(p, p, eye, eye, ids);
    }
    auto shape = w.wanted; const float top = float(w.d.top); w.m.resolve();
    if (n == 6) {
      std::vector<Follower::Vertex> then; for (auto& v : shape) then.push_back(v.first); for (auto& p : w.m.moved) then[p.at].x = p.x, then[p.at].y = p.y - top;
      float worst = 0, away = 0; for (u32 i = from; i < w.list; i += 3) for (u32 k = 0; k < 3; k++) {
        const auto &a = shape[i + k].first, &b = shape[i + (k + 1) % 3].first, &c = then[i + k], &d = then[i + (k + 1) % 3];
        worst = std::max(worst, std::abs(std::hypot(a.x - b.x, a.y - b.y) - std::hypot(c.x - d.x, c.y - d.y))); away = std::max(away, std::hypot(a.x - c.x, a.y - c.y));
      }
      if (worst > 1 || away > 4) printf("another model: sides change by %.2f pixels, corners go %.2f\n", worst, away); CHECK(worst <= 1); CHECK(away <= 4);
    }
    w.show();
  }
}

// The game leaves out what is no longer on the screen. What was still seen on the way there comes back, at its place.
// So does what the game still gives, but that lies beside the screen now.
// A map drawn first, in a small area of its own, changes nothing.
void left(bool given, bool map) {
  World w; w.m.rate = 1; w.m.most = 3; std::vector<u32> tiles, kept; u32 gone = 0, seen = 0;
  for (u32 n = 0; n < 8; n++) {
    const Camera a{float(n ? n - 1 : 0) * 40, 0, 0, 0}, b{float(n) * 40, 0, 0, 0}; w.begin(); tiles.clear();
    if (map) { const Place p[] = {{-300, -200, 900}, {-200, -200, 900}, {-300, -100, 900}}; const u32 ids[] = {1, 2, 3}; const auto all = w.d; w.d.left = 240; w.d.right = 303; w.triangle(p, p, b, b, ids); w.d = all; tiles.push_back(999); }
    for (u32 j = 0; j < 5; j++) for (u32 i = 0; i < 16; i++) {
      const float x = float(i) * 100 - 700, z = float(j) * 100 + 600; const Place p[] = {{x, 150, z}, {x + 100, 150, z}, {x, 150, z + 100}}; const u32 k = (j * 16 + i) * 3 + 100, ids[] = {k, k + 1, k + 2};
      if (see(p[1], b, 0, 0).x > 0 && see(p[0], b, 0, 0).x < 320) tiles.push_back(j * 16 + i), w.triangle(p, p, a, b, ids); else if (given) w.triangle(p, p, a, b, ids, false);
    }
    const auto before = kept; const u32 base = u32(kept.size()); w.m.keep([&](u32 first) { kept.push_back(tiles[first / 3]); return u32(kept.size()) - 1; }); w.finish();
    if (n >= 3) for (auto& g : w.m.gone) {
      CHECK(g.points < base); const u32 t = kept[g.points]; gone++; CHECK(std::find(tiles.begin(), tiles.end(), t) == tiles.end());
      const float x = float(t % 16) * 100 - 700, z = float(t / 16) * 100 + 600; const Place p[] = {{x, 150, z}, {x + 100, 150, z}, {x, 150, z + 100}};
      for (u32 k = 0; k < 3; k++) { const auto now = see(p[k], b, 0, 0), then = see(p[k], a, 0, 0); CHECK(std::abs(g.x1[k] - now.x) < 0.5f); CHECK(std::abs(g.x[k] - then.x) < 0.5f); }
    }
    if (n >= 3) for (u32 t = 0; t < 80; t++) { const float x = float(t % 16) * 100 - 700, z = float(t / 16) * 100 + 600; seen += see({x + 100, 150, z}, a, 0, 0).x > 0 && see({x + 100, 150, z}, b, 0, 0).x <= 0; }
    w.show();
  }
  CHECK(seen > 3); CHECK(gone == seen);
}

// The same for a piece that the game cut itself. It has no depth and goes as the corners that it shared.
void cutoff() {
  World w; w.m.rate = 1; w.m.most = 3; Follower::Vertex old[3]{}, next[2]{}; u32 pieces = 0, last = 0;
  for (u32 n = 0; n < 8; n++) {
    const Camera a{float(n ? n - 1 : 0) * 40, 0, 0, 0}, b{float(n) * 40, 0, 0, 0}, c{float(n + 1) * 40, 0, 0, 0}; w.begin(); const bool had = pieces; pieces = 0;
    for (u32 j = 0; j < 5; j++) for (u32 i = 0; i < 16; i++) {
      const float x = float(i) * 100 - 700, z = float(j) * 100 + 600; const Place p[] = {{x, 150, z}, {x + 100, 150, z}, {x, 150, z + 100}}; const u32 k = (j * 16 + i) * 3 + 100, ids[] = {k, k + 1, k + 2}; w.triangle(p, p, a, b, ids);
      if (const auto e = see(p[0], b, 0, 0); j == 2 && !pieces && e.x > 0 && e.x < 60) {
        auto d = w.d; old[0] = e; old[1] = see(p[2], b, 0, 0); old[2] = e; old[2].x -= 40; next[0] = see(p[0], c, 0, 0); next[1] = see(p[2], c, 0, 0);
        Follower::Vertex v[3]; for (u32 q = 0; q < 3; q++) { old[q].x = std::floor(old[q].x); old[q].y = std::floor(old[q].y); old[q].w = 1; w.wanted.push_back({old[q], old[q]}); v[q] = old[q]; v[q].y += float(d.top); } d.textured = true; d.page = n; w.m.shape(d, v, 3, w.list, Motion::None); last = w.list; w.list += 3; pieces++;
      }
    }
    const auto were = std::pair{old[0], next[0]}; static std::pair<Follower::Vertex, Follower::Vertex> before; static u32 id = 0; const u32 base = n * 1000; w.m.keep([&](u32 first) { return base + first; }); w.finish();
    if (n >= 4 && had) { bool seen = false; for (auto& g : w.m.gone) if (g.points == id) { seen = true; CHECK(g.w[0] == 1 && g.w1[0] == 1); CHECK(std::abs(g.x[0] - before.first.x) < 0.01f); CHECK(std::abs(g.x1[0] - before.second.x) < 1.5f); CHECK(std::abs(g.x1[2] - g.x[2] - g.x1[0] + g.x[0]) < 8); } CHECK(seen); }
    before = were; id = base + last; w.show();
  }
}

// The view jumps a little, and most of what is seen is new: a cut. The same step with a world that stays is a movement.
void jump() {
  for (const bool cut : {false, true}) {
    World w; w.m.rate = 1; w.m.most = 3;
    for (u32 n = 0; n < 8; n++) {
      const Camera a{n > 6 ? 60.f : 0.f, 0, 0, 0}, b{n > 5 ? 60.f : 0.f, 0, 0, 0}; w.begin();
      for (u32 j = 0; j < 6; j++) for (u32 i = 0; i < 8; i++) { const float x = float(i) * 200 - 700, z = float(j) * 100 + 1000; const Place p[] = {{x, 150, z}, {x + 200, 150, z}, {x, 150, z + 100}}; const u32 k = (j * 8 + i) * 3 + 100 + (cut && n > 5 && (i + j) % 5 > 1 ? 5000 : 0), ids[] = {k, k + 1, k + 2}; w.d.textured = true; w.d.page = k > 5000; w.triangle(p, p, a, b, ids); }
      const u32 cuts = w.m.cuts; w.finish(); if (n == 6) { CHECK(w.m.cuts == cuts + cut); CHECK(w.m.moved.empty() == cut); } else if (n > 2) CHECK(w.m.cuts == cuts); w.show();
    }
  }
}

// At the edge of the screen a game cuts the shapes of a thing itself. The pieces have no depth and whole places, and stay with the thing.
void pieces() {
  World w; w.m.rate = 1; w.m.most = 3; const Camera eye{0, 0, 0, 0}; const float step = -33;
  for (u32 n = 0; n < 9; n++) {
    w.begin(); auto at = [&](u32 i, u32 j, float back) { return Place{float(i) * 30 + 60 + (float(n) - back) * step, float(j) * 30 - 60, 800 + float((i * 3 + j) % 4) * 5}; };
    for (u32 j = 0; j < 4; j++) for (u32 i = 0; i < 6; i++) { const Place p[] = {at(i, j, 0), at(i + 1, j, 0), at(i, j + 1, 0)}, q[] = {at(i, j, 1), at(i + 1, j, 1), at(i, j + 1, 1)}; const u32 k = (j * 6 + i) * 3 + 100, ids[] = {k, k + 1, k + 2}; w.triangle(p, q, eye, eye, ids); }
    const u32 from = w.list; std::vector<Follower::Vertex> own; for (u32 j = 0; j < 4; j++) {     // another cut each time
      const auto a = see(at(0, j, 0), eye, 0, 0), b = see(at(0, j + 1, 0), eye, 0, 0); const float part = 0.3f + 0.1f * float((n + j) % 5); Follower::Vertex v[3] = {a, b, {a.x + (b.x - a.x) * part - 9, a.y + (b.y - a.y) * part, 1, 128, 128, 128, 0, 0, 0, 0}};
      for (auto& c : v) { c.x = std::floor(c.x); c.y = std::floor(c.y); c.w = 1; w.wanted.push_back({c, c}); own.push_back(c); c.y += float(w.d.top); } auto d = w.d; d.textured = true; d.page = n * 4 + j; w.m.shape(d, v, 3, w.list, Motion::None); w.list += 3;
    }
    w.finish(); if (n >= 4) { std::vector<bool> has(w.list); for (auto& p : w.m.moved) if (p.at >= from) { has[p.at] = true; const float x = p.x - own[p.at - from].x; if (std::abs(x + step * 256 / 807) > 1.5f) printf("picture %u: a cut piece goes %.2f\n", n, x); CHECK(std::abs(x + step * 256 / 807) <= 1.5f); } for (u32 i = from; i < w.list; i++) CHECK(has[i]); }
    w.show();
  }
}

// A street with cars of one model. The unit gets other points for them in every picture, and one of them comes and goes, so a wheel fits several cars.
// No wheel may leave its car, and nothing may be drawn out from one car to the next.
void traffic() {
  World w; w.m.rate = 1; w.m.most = 3; w.m.check = true; float worst = 0;
  for (u32 n = 0; n < 14; n++) {
    const Camera a{0, 0, float(n ? n - 1 : 0) * 12, 0}, b{0, 0, float(n) * 12, 0}; w.begin();
    for (u32 j = 0; j < 6; j++) for (u32 i = 0; i < 8; i++) { const float x = float(i) * 200 - 700, z = float(j) * 200 + 700; const Place p[] = {{x, 150, z}, {x + 200, 150, z}, {x, 150, z + 200}}; const u32 k = (j * 8 + i) * 3 + 100, ids[] = {k, k + 1, k + 2}; w.triangle(p, p, a, b, ids); }
    std::vector<std::pair<u32, float>> goes; for (u32 car = 0; car < 4; car++) {
      if (car == 0 && n % 4 > 1) continue; auto at = [&](float x, float y, float z, u32 n_) { return Place{float(car) * 95 - 150 + x + float(n_) * (car & 1 ? 5.f : -4.f), 120 + y, 850 + z}; };
      const u32 from = w.list; auto part = [&](Place c0, Place c1, Place c2, u32 id) { const Place p[] = {at(c0.x, c0.y, c0.z, n), at(c1.x, c1.y, c1.z, n), at(c2.x, c2.y, c2.z, n)}; const u32 o = n ? n - 1 : 0; const Place q[] = {at(c0.x, c0.y, c0.z, o), at(c1.x, c1.y, c1.z, o), at(c2.x, c2.y, c2.z, o)}; const u32 ids[] = {id, id + 1, id + 2}; w.triangle(p, q, a, b, ids); };
      for (u32 k = 0; k < 8; k++) part({float(k % 4) * 18, float(k / 4) * -14, 0}, {float(k % 4) * 18 + 18, float(k / 4) * -14, 0}, {float(k % 4) * 18, float(k / 4) * -14 - 14, 0}, 20000 + n * 1000 + car * 100 + k * 3);
      for (u32 k = 0; k < 4; k++) part({float(k) * 20, 8, 2}, {float(k) * 20 + 8, 8, 2}, {float(k) * 20 + 4, 16, 2}, 20000 + n * 1000 + car * 100 + 50 + k * 3);
      goes.push_back({from, 0});
    }
    const float off = w.finish(); if (n > 3) worst = std::max(worst, off); w.show();
  }
  u32 stretched = 0; for (u32 s : w.m.stretches) stretched += s; if (stretched || worst > 6) printf("traffic: %u stretched, a corner is %.2f pixels off\n", stretched, worst); CHECK(!stretched); CHECK(worst <= 6);
}

// Which picture is shown each time, for games that take one, two or three times of the screen for theirs.
void pace() {
  auto run = [](u32 rate, u32 fields, u32 most) {
    Motion m; m.rate = rate; m.most = most; std::string seen; u32 y = 0; Follower::Draw d{}; d.right = 319; d.bottom = 511;
    for (u32 n = 0; n < fields * 12; n++) { if (n % fields == 0) { Follower::Vertex v[4]{}; m.shape(d, v, 4, 0, Motion::None); y ^= 240; } m.field(); m.shown({0, y, 320, 240, false, false}); for (u32 k = 0; k < rate; k++) seen += char('0' + m.choose()); m.resolve(); }
    return seen.substr(seen.size() - fields * rate * 2);
  };
  CHECK(run(1, 1, 3) == "00"); CHECK(run(1, 2, 3) == "1010"); CHECK(run(1, 3, 3) == "120120");
  CHECK(run(2, 1, 3) == "1010"); CHECK(run(2, 2, 3) == "12301230"); CHECK(run(2, 3, 5) == "123450123450");
  CHECK(run(2, 3, 3) == "112200112200"); CHECK(run(2, 2, 1) == "11001100");                // without memory for more, each one is shown twice
  // A regular alternation of one and two fields must not hold the second half of every long picture.
  // A late field on its own, or a gap long enough to lose the rhythm, must not predict another one.
  Motion m; m.rate = 2; m.most = 3; Follower::Draw d{}; d.right = 319; d.bottom = 511; u32 y = 0;
  auto flip = [&](u32 fields) {
    Follower::Vertex v[4]{}; m.shape(d, v, 4, 0, Motion::None); y ^= 240;
    for (u32 n = 0; n < fields; n++) m.field();
    m.shown({0, y, 320, 240, false, false}); m.resolve();
    std::string out; for (u32 n = 0; n < 4; n++) out += char('0' + m.choose());
    return out;
  };
  for (u32 n = 0; n < 6; n++) { auto a = flip(1), b = flip(2); if (n >= 3) { CHECK(a == "1230"); CHECK(b == "1000"); } }
  flip(10); flip(1); flip(2); CHECK(flip(1) == "1000");
}
}  // namespace

int main() { world(); swapped(); left(false, false); left(true, false); left(false, true); cutoff(); jump(); pieces(); traffic(); pace(); printf(failed ? "pictures in between: %d checks failed\n" : "pictures in between: all checks passed\n", failed); return failed != 0; }

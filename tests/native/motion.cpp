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
  void triangle(const Place* now, const Place* then, const Camera& a, const Camera& b, const u32* ids) {
    Follower::Vertex v[3]; for (u32 i = 0; i < 3; i++) { v[i] = see(now[i], b, ids[i], ids[i] ? order++ : 0); auto o = see(then[i], a, ids[i], 0); Follower::Vertex half = v[i]; half.w = (v[i].w + o.w) / 2; half.x = (v[i].x * v[i].w + o.x * o.w) / 2 / half.w; half.y = (v[i].y * v[i].w + o.y * o.w) / 2 / half.w; wanted.push_back({v[i], half}); v[i].y += float(d.top); }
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
}
}  // namespace

int main() { world(); pace(); printf(failed ? "pictures in between: %d checks failed\n" : "pictures in between: all checks passed\n", failed); return failed != 0; }

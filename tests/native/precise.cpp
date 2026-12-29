// Corners that games calculate themselves: the middle of a split surface is found again from the corners around it.
#include "precise.h"
#include <cmath>
#include <cstdio>

static int failed = 0;
#define CHECK(c) do { if (!(c)) { failed++; printf("%s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

struct Corner { float x, y, w; u32 key; };
// A tilted floor of 3 by 3 corners, seen in perspective.
static Corner corner(float u, float v) {
  float x = -200 + 400 * u + 60 * v, y = 150 - 20 * u, z = 900 - 500 * v + 80 * u; Corner c{160 + 300 * x / z, 120 + 300 * y / z, z, 0};
  c.key = (u16)(s16)std::floor(c.x) | (u32)(u16)(s16)std::floor(c.y) << 16; return c;
}

int main() {
  Precise p; Corner at[3][3]; const s32 texel[] = {0, 32, 63};
  auto project = [&](s32 dx, s32 dy) {     // the game keeps all but the middle, which it places by itself
    for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) { auto& c = at[j][i] = corner(float(i) / 2, float(j) / 2); if (i == 1 && j == 1) c.key = (u16)(u32(s32(std::floor(c.x)) + dx)) | u32(s32(std::floor(c.y)) + dy) << 16; else p.add(c.key, c.x, c.y, c.w, false); }
  };
  auto draw = [&](int i, int j, const Precise::Point** e, bool turned = false) {
    u32 key[4]; s32 uv[4][2]; for (int k = 0; k < 4; k++) { int x = i + (k & 1), y = j + (k >> 1); key[k] = at[y][x].key; uv[k][0] = texel[x]; uv[k][1] = texel[y]; }
    if (turned) uv[3][0] -= 20;
    u32 found = p.find(key, 4, e); return found == 3 ? p.fourth(key, uv, e) : found == 4;
  };
  const Precise::Point* e[4]; const Precise::Point* first = nullptr;
  project(9, 4); CHECK(!draw(0, 0, e, true) && !e[3]);                          // the texture is not a parallelogram
  for (int n = 0; n < 4; n++) {
    CHECK(draw(n & 1, n >> 1, e)); auto* m = e[3 - n]; if (!m) continue;
    CHECK(std::abs(m->x - at[1][1].x) < 0.05 && std::abs(m->y - at[1][1].y) < 0.05 && std::abs(m->w - at[1][1].w) < 0.5);
    if (!first) first = m; CHECK(m == first);                                  // the four shapes meet in one point
  }
  CHECK(p.completed == 1);
  p.frame++; project(9, 4); CHECK(draw(1, 1, e) && p.completed == 2);           // worked out again from the corners of this frame
  p.frame += 10; project(150, 60); CHECK(!draw(0, 0, e) && !e[3]);              // too far away to be the middle of this surface
  p.frame += 10; for (auto& c : {corner(0, 0), corner(0.5f, 0), corner(0, 0.5f)}) p.add(c.key, c.x, c.y, c.w, true);
  at[1][1] = corner(0.5f, 0.5f); CHECK(!draw(0, 0, e));                         // depths that the game may have changed say nothing
  // A neighbour of the same model takes the corner that was worked out, also when its own ones are much closer. Else the two shapes come apart.
  { Precise o; const Precise::Point* c[4]; const s32 uv[4][2] = {{0, 0}, {32, 0}, {0, 32}, {32, 32}}; auto at = [](s32 x, s32 y) { return u32(x & 0xffff) | u32(y) << 16; };
    const u32 key[] = {at(100, 100), at(200, 100), at(100, 200), at(230, 235)}; o.add(key[0], 100.5f, 100.5f, 300, false, false, 1, 5); o.add(key[1], 200.5f, 100.5f, 200, false, false, 2, 5); o.add(key[2], 100.5f, 200.5f, 200, false, false, 3, 5);
    CHECK(o.find(key, 4, c) == 3 && o.fourth(key, uv, c)); auto* corner = c[3]; o.add(at(500, 100), 500.5f, 100.5f, 400, false, false, 4, 5); o.add(at(500, 400), 500.5f, 400.5f, 400, false, false, 5, 5);
    const u32 beside[] = {at(500, 100), at(500, 400), key[3]}; CHECK(corner && o.find(beside, 3, c) == 3 && c[2] == corner);
    // A corner that comes out far outside of a small shape belongs to another surface, however large the shape would be with it.
    Precise t; const u32 small[] = {at(100, 100), at(140, 100), at(100, 140), at(135, 135)}; t.add(small[0], 100.5f, 100.5f, 400, false, false, 1, 5); t.add(small[1], 140.5f, 100.5f, 275, false, false, 2, 5); t.add(small[2], 100.5f, 140.5f, 275, false, false, 3, 5);
    CHECK(t.find(small, 4, c) == 3 && !t.fourth(small, uv, c)); }
  // Several vertices share a pixel. The one of the same model is right, even when another was calculated closer to the rest.
  { Precise o; const u32 key[] = {10 | 10 << 16, 90 | 10 << 16, 10 | 90 << 16}; const Precise::Point* c[4];
    o.add(key[2], 10.5f, 90.5f, 500, false, false, 3, 5); for (u32 i = 0; i < 40; i++) o.add(200 + i, float(200 + i), 0, 500, false, false, 50 + i, 5);
    o.add(key[2], 10.2f, 90.2f, 520, false, false, 4, 9); o.add(key[0], 10.5f, 10.5f, 500, false, false, 1, 5); o.add(key[1], 90.5f, 10.5f, 500, false, false, 2, 5);
    CHECK(o.find(key, 3, c) == 3 && c[2] && c[2]->id == 3); }
  // Only another model has a vertex there. At about the same depth it can be a part of the shape, but not at quite another one.
  for (const float w : {520.f, 1500.f}) { Precise o; const u32 key[] = {10 | 10 << 16, 90 | 10 << 16, 10 | 90 << 16}; const Precise::Point* c[4];
    o.add(key[0], 10.5f, 10.5f, 500, false, false, 1, 5); o.add(key[1], 90.5f, 10.5f, 500, false, false, 2, 5); o.add(key[2], 10.2f, 90.2f, w, false, false, 4, 9);
    CHECK(o.find(key, 3, c) == (w == 520 ? 3u : 2u) && !!c[2] == (w == 520) && c[0] && c[1]); }
  // Two pieces of scenery share a corner that comes out a part of a pixel apart. It has to be one place, for this picture only.
  Precise q; using Point = Precise::Point; const Point one{0, 0, 0, 50.9f, 60.2f, 800, false, false, 11, 1, 1}, two{0, 0, 0, 51.1f, 60.4f, 801, false, false, 12, 2, 3}, same{0, 0, 0, 51.6f, 60.2f, 802, false, false, 11, 3, 5}, far{0, 0, 0, 51.1f, 60.4f, 900, false, false, 12, 4, 7}, side{0, 0, 0, 51.2f, 60.2f, 800, false, false, 13, 5, 1};
  auto join = [&](const Point& a) { const Point* p[] = {&a}; q.join(p, 1); return *p[0]; }; q.picture(1);
  CHECK(join(one).x == 50.9f); auto to = join(two); CHECK(to.x == 50.9f && to.y == 60.2f && to.w == 800 && to.id == 12); CHECK(join(two).x == 50.9f);
  CHECK(join(same).x == 50.9f);                                                 // the same point of a model may be further apart
  CHECK(join(far).x == 51.1f); CHECK(join(side).x == 51.2f);                    // another depth, and another point of the same piece, are other places
  const Point* thin[] = {&one, &two}; q.join(thin, 2); CHECK(thin[0]->x != thin[1]->x);      // a shape keeps its width
  q.picture(2); CHECK(join(two).x == 51.1f && join(one).x == 51.1f);            // the next picture starts afresh
  printf(failed ? "%d checks failed\n" : "exact position checks passed\n", failed); return failed != 0;
}

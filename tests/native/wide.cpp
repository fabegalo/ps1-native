// Widescreen: what the geometry unit changes to make room, and which pictures are shown wide.
#include "gte.h"
#include "wide.h"
#include <cstdio>
#include <cstdlib>

static int failed = 0;
#define CHECK(c) do { if (!(c)) { failed++; printf("%s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

// The same vertices with and without room: only the distance to the middle of the screen changes.
static void geometry() {
  u32 seed = 1; auto next = [&](u32 n) { seed = seed * 1103515245 + 12345; return seed >> 8 & (n - 1); }; int inside = 0;
  for (int round = 0; round < 20000; round++) {
    Gte a; const u32 turn[] = {4096, 0, 4096, 0, 4096}; for (u32 i = 0; i < 5; i++) a.writeControl(i, turn[i]);
    a.writeControl(5, next(512) - 256); a.writeControl(6, next(512) - 256); a.writeControl(7, 512 + next(4096)); a.writeControl(24, 160 << 16); a.writeControl(25, 120 << 16); a.writeControl(26, 300);
    a.writeData(0, (next(1024) - 512 & 0xffff) | (next(1024) - 512) << 16); a.writeData(1, next(256)); Gte b = a, c = a; b.across = 4096; c.across = 3072;
    const u32 command = 0x4a180001; a.run(command); b.run(command); c.run(command);
    CHECK(!memcmp(a.d, b.d, sizeof a.d) && !memcmp(a.c, b.c, sizeof a.c));
    const s32 x = (s16)a.d[14], wide = (s16)c.d[14]; if (std::abs(x) > 1000) continue;
    inside++; CHECK(std::abs(wide - (160 + (x - 160) * 0.75)) <= 1.01); CHECK(a.d[14] >> 16 == c.d[14] >> 16 && a.d[19] == c.d[19] && !memcmp(&a.d[8], &c.d[8], 16));
  }
  CHECK(inside > 15000);
}

struct Screen {
  Wide w; Gpu::Display area{0, 0, 320, 240, false, false};
  Follower::Draw draw(bool placed, bool textured, bool semi) { Follower::Draw d{}; d.right = 319; d.bottom = 239; d.placed = placed; d.textured = textured; d.semi = semi; return d; }
  void box(float x0, float y0, float x1, float y1, bool placed, bool textured = true, bool semi = false) {
    auto v = [](float x, float y) { return Follower::Vertex{x, y, 1, 0, 0, 0, 0, 0}; }; auto d = draw(placed, textured, semi);
    if (!placed) return w.quad(d, {v(x0, y0), v(x1, y0), v(x0, y1), v(x1, y1)});
    w.triangle(d, {v(x0, y0), v(x1, y0), v(x0, y1)}); w.triangle(d, {v(x1, y0), v(x0, y1), v(x1, y1)});
  }
  void scene() { w.fill(0, 0, 320, 240); box(-50, 0, 370, 240, true); }
  float show(int times = 1) { while (times--) w.frame(area); return w.shape(); }
};
constexpr float Tall = 4.f / 3, Broad = 16.f / 9;

static void pictures() {
  { Screen s; s.scene(); CHECK(s.show(3) == Tall && s.w.across() == 4096); }                                    // nobody asked
  Screen s; s.w.aspect = Broad; CHECK(s.show() == Tall && s.w.across() == 4096);
  s.box(0, 0, 320, 240, false); CHECK(s.show() == Tall && s.w.across() == 4096);                                 // a menu
  s.scene(); CHECK(s.show() == Tall && s.w.across() == 3072);                                                   // the first picture of a scene was drawn without room
  s.scene(); CHECK(s.show() == Broad); s.box(0, 180, 320, 240, false); CHECK(s.show() == Broad);                 // a dialogue over it
  s.box(0, 0, 320, 240, false, false, true); CHECK(s.show() == Broad);                                          // a fade
  s.area.off = true; CHECK(s.show() == Broad); s.area.off = false;
  s.w.copy(0, 0, 0, 256, 320, 240); s.area.y = 256; CHECK(s.show() == Broad);                                    // a frozen picture copied to the other buffer
  s.w.flat(0, 256, 320, 240); CHECK(s.show() == Tall && s.w.across() == 4096); s.area.y = 0;                     // a loading picture
  s.scene(); s.show(); s.scene(); CHECK(s.show() == Broad); s.area.deep = true; CHECK(s.show() == Tall); s.area.deep = false;   // a film
  { Screen t; t.w.aspect = Broad; for (int i = 0; i < 9; i++) { t.w.fill(0, 0, 320, 240); t.box(120, 80, 200, 160, true); CHECK(t.show() == Tall); } }   // a small object over flat art
  { Screen t; t.w.aspect = 64.f / 27; t.scene(); t.show(); CHECK(t.w.across() == 2304); }
}

// A game that leaves the new sides empty goes back to 4:3, unless the person insists.
static void holes() {
  Screen s; s.w.aspect = Broad; auto narrow = [&] { s.w.fill(0, 0, 320, 240); s.box(40, 0, 280, 240, true); };
  narrow(); s.show(); narrow(); CHECK(s.show() == Broad); for (int i = 0; i < 10; i++) { narrow(); s.show(); }
  CHECK(s.w.refused && s.show() == Tall && s.w.across() == 4096); s.scene(); CHECK(s.show(5) == Tall);
  s.w.toggle(Broad); for (int i = 0; i < 20; i++) { narrow(); s.show(); } CHECK(s.show() == Broad && !s.w.refused);
  s.w.toggle(Broad); narrow(); CHECK(s.show() == Tall && s.w.across() == 4096); s.w.toggle(Broad); s.scene(); s.show(); s.scene(); CHECK(s.show() == Broad);
}

int main() { geometry(); pictures(); holes(); printf(failed ? "%d checks failed\n" : "widescreen: all checks passed\n", failed); return failed ? 1 : 0; }

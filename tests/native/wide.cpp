// Widescreen: what the geometry unit changes to make room, and which pictures are shown wide.
#include "gte.h"
#include "hud.h"
#include "wide.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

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
  Follower::Draw draw(bool placed, bool textured, bool semi) { Follower::Draw d{}; d.room = placed && w.scene; d.right = 319; d.bottom = 239; d.placed = placed; d.textured = textured; d.semi = semi; return d; }
  void box(float x0, float y0, float x1, float y1, bool placed, bool textured = true, bool semi = false) {
    auto v = [](float x, float y) { return Follower::Vertex{x, y, 1, 0, 0, 0, 0, 0}; }; auto d = draw(placed, textured, semi);
    if (!placed) return w.quad(d, {v(x0, y0), v(x1, y0), v(x0, y1), v(x1, y1)});
    w.triangle(d, {v(x0, y0), v(x1, y0), v(x0, y1)}); w.triangle(d, {v(x1, y0), v(x0, y1), v(x1, y1)});
  }
  void scene() { w.fill(0, 0, 320, 240); box(-50, 0, 370, 240, true); }
  float prove() { for (int i = 0; i < 8; i++) { CHECK(w.shape() == 4.f / 3); scene(); w.frame(area); } return w.shape(); }     // opens only after some pictures with full sides
  float show(int times = 1) { while (times--) w.frame(area); return w.shape(); }
};
constexpr float Tall = 4.f / 3, Broad = 16.f / 9;

static void pictures() {
  { Screen s; s.scene(); CHECK(s.show(3) == Tall && s.w.across() == 4096); }                                    // nobody asked
  Screen s; s.w.aspect = Broad; CHECK(s.show() == Tall && s.w.across() == 4096);
  s.box(0, 0, 320, 240, false); CHECK(s.show() == Tall && s.w.across() == 4096);                                 // a menu
  s.scene(); CHECK(s.show() == Tall && s.w.across() == 4096);                                                   // not in the middle of a picture
  CHECK(s.show(4) == Tall && s.w.across() == 3072);                                                             // the first picture of a scene was drawn without room
  { Screen t; t.w.aspect = Broad; t.scene(); t.show(); t.w.copy(0, 0, 0, 256, 320, 240); t.area.y = 256; CHECK(t.show() == Tall && t.w.across() == 3072); }   // the screen went to the next one
  s.scene(); CHECK(s.show() == Tall && s.w.shown && s.w.middle() == 0.75f); s.scene(); s.show(6); CHECK(s.w.middle() == 0.75f && s.show() == Broad && s.w.middle() == 1); s.box(0, 180, 320, 240, false); CHECK(s.show() == Broad);                 // a dialogue over it
  s.box(0, 0, 320, 240, false, false, true); CHECK(s.show() == Broad);                                          // a fade
  s.area.off = true; CHECK(s.show() == Broad); s.area.off = false;
  s.w.copy(0, 0, 0, 256, 320, 240); s.area.y = 256; CHECK(s.show() == Broad);                                    // a frozen picture copied to the other buffer
  s.w.flat(0, 256, 320, 240); CHECK(s.show() == Tall && s.w.across() == 4096); s.area.y = 0;                     // a loading picture
  s.scene(); s.show(5); CHECK(s.prove() == Broad); s.area.deep = true; CHECK(s.show() == Tall); s.area.deep = false;   // a film
  { Screen t; t.w.aspect = Broad; for (int i = 0; i < 9; i++) { t.w.fill(0, 0, 320, 240); t.box(120, 80, 200, 160, true); CHECK(t.show() == Tall); } }   // a small object over flat art
  { Screen t; t.w.aspect = Broad; for (int i = 0; i < 9; i++) { t.box(0, 0, 320, 240, false); t.box(50, 0, 270, 240, true); CHECK(t.show() == Tall && t.w.across() == 4096); }
    for (int i = 0; i < 30; i++) { t.scene(); CHECK(t.show() == Tall && t.w.across() == 4096); } for (int i = 0; i < 30; i++) t.scene(), t.show(); CHECK(t.show() == Broad); }   // a large one before a painted view, one that covers it, and a real scene
  { Screen t; t.w.aspect = Broad; for (int i = 0; i < 9; i++) { t.box(0, 0, 320, 100, false); t.box(0, 100, 320, 240, true); t.show(); } CHECK(t.w.shown); for (int i = 0; i < 9; i++) { t.box(0, 0, 320, 100, false); t.box(0, 100, 320, 240, true); t.show(); } CHECK(t.show() == Broad); }   // a scene under a painted sky
  { Screen t; t.w.aspect = 64.f / 27; t.scene(); t.show(5); CHECK(t.w.across() == 2304); }
}

// A game that leaves the new sides empty goes back to 4:3, unless the person insists.
static void holes() {
  Screen s; s.w.aspect = Broad; auto narrow = [&] { s.w.fill(0, 0, 320, 240); s.box(40, 0, 280, 240, true); };
  narrow(); s.show(5); narrow(); CHECK(s.show() == Tall && s.w.shown);                                           // nobody sees the attempt
  for (int i = 0; i < 8; i++) s.show(); CHECK(s.w.refused && s.show() == Tall && s.w.middle() == 0.75f);         // made with room, so it is its middle that is shown to the end
  for (int i = 0; i < 10; i++) { narrow(); s.show(); }
  CHECK(s.w.refused && s.w.across() == 4096 && s.show() == Tall); s.scene(); CHECK(s.show(5) == Tall);
  // Another scene gets another chance, until too many of them were like that.
  for (int n = 0; n < 5; n++) {
    s.box(0, 0, 320, 240, false); CHECK(s.show(6) == Tall && s.w.refused == (n >= 1)); narrow(); s.show(5); narrow(); CHECK(s.show() == Tall && s.w.shown == (n < 1)); for (int i = 0; i < 20; i++) narrow(), s.show();
    CHECK(s.w.refused && s.show() == Tall);
  }
  s.w.toggle(Broad); for (int i = 0; i < 20; i++) { narrow(); s.show(); } CHECK(s.show() == Broad && !s.w.refused);
  s.w.toggle(Broad); narrow(); CHECK(s.show() == Tall && s.w.across() == 4096); s.w.toggle(Broad); s.scene(); s.show(5); CHECK(s.prove() == Broad);
  // A game known for its full sides opens the next scene at once, but not one with empty sides.
  for (int i = 0; i < 240; i++) s.scene(), s.show(); s.box(0, 0, 320, 240, false); CHECK(s.show(6) == Tall); s.scene(); s.show(5); s.scene(); CHECK(s.show() == Broad);
  s.box(0, 0, 320, 240, false); CHECK(s.show(6) == Tall); narrow(); s.show(5); narrow(); CHECK(s.show() == Tall && s.w.shown);
}

// Which flat art over a scene keeps its proportions.
struct Over {
  Hud h; Gpu::Display area{0, 0, 320, 240, false, false}; u32 turn = 0, index = 0; std::vector<u32> moved;
  Follower::Draw draw(bool placed, bool all = false) { Follower::Draw d{}; d.right = 319; d.bottom = 239; d.placed = placed; d.all = all; d.textured = true; return d; }
  bool shape(float x, float y, bool all = true, bool room = true) { auto v = [](float x, float y) { return Follower::Vertex{x, y, 1, 0, 0, 0, 0, 0}; }; return h.scene(draw(true, all), {v(x, y), v(x + 9, y), v(x, y + 9)}, room); }
  void scene() { turn += 7; for (u32 i = 0; i < 50; i++) shape(float((turn + i * 13) % 300), float(i * 4)); }
  u32 flat(float x, float y, float w, float height, u32 page, bool letter = false, bool placed = false) { auto d = draw(placed); d.page = page; if (h.over()) h.flat(d, index, 1, 0, x, y, x + w, y + height, letter); return index++; }
  void end(bool over = true) { h.finish(over, [&](const Hud::Piece& p, float middle) { CHECK(middle == 160); moved.push_back(p.first); }); }
  bool has(u32 i) { return std::find(moved.begin(), moved.end(), i) != moved.end(); }
};
static void letters() {
  { Over o; o.scene(); u32 smoke = o.flat(50, 50, 40, 40, 1), box = o.flat(10, 180, 280, 50, 2), word = o.flat(20, 190, 8, 8, 3, true), fade = o.flat(0, 0, 320, 240, 4); o.end(); CHECK(!o.has(smoke) && o.has(box) && o.has(word) && !o.has(fade)); }
  { Over o; for (int i = 0; i < 12; i++) { o.moved.clear(); o.scene(); u32 smoke = o.flat(float(50 + i * 9), 50, 40, 40, 1), gauge = o.flat(10, 10, 60, 8, 2); o.end(); CHECK(!o.has(smoke) && o.has(gauge) == (i >= 5)); } }   // a gauge that is not letters
  { Over o; o.scene(); u32 word = o.flat(20, 190, 8, 8, 3, true); CHECK(o.shape(200, 200) && o.shape(210, 200, false)); u32 chance = o.flat(200, 200, 9, 9, 5, false, true), rest = o.flat(200, 180, 60, 50, 6); o.end(); CHECK(o.has(word) && o.has(chance) && o.has(rest)); }   // corners that meet the scene by chance
  { Over o; o.scene(); u32 sky = o.flat(20, 10, 64, 64, 3, true); o.scene(); u32 word = o.flat(20, 190, 8, 8, 4, true); o.end(); CHECK(!o.has(sky) && o.has(word)); }
  { Over o; o.scene(); u32 word = o.flat(20, 190, 8, 8, 3, true); o.end(false); u32 gauge = o.flat(10, 10, 60, 8, 2); o.end(); CHECK(o.has(word) && o.has(gauge)); }   // shown before it was complete
  { Over o; for (int i = 0; i < 12; i++) { o.moved.clear(); o.scene(); o.shape(5, 5, true, false); u32 word = o.flat(20, 190, 8, 8, 3, true); o.end(); CHECK(o.has(word)); } }   // the last shape alone was made without room
  { Over o; for (int i = 0; i < 12; i++) { o.moved.clear(); o.scene(); u32 smoke = o.flat(float(50 + i * 9), 50, 40, 40, 1), word = o.flat(20, 190, 8, 8, 3, true); for (int k = 0; i > 8 && k < 4; k++) o.shape(float(60 + k * 9), 90); o.end(); CHECK(o.has(word) && !o.has(smoke)); } }   // splinters fly in front of the letters
  { Over o; u32 word = 0; for (int i = 0; i < 12; i++) { o.moved.clear(); o.scene(); if (i > 8) o.end(); word = o.flat(20, 190, 8, 8, 3, true); o.end(); CHECK(o.has(word)); } }   // the letters come after the picture was shown
  { Over o; u32 word = o.flat(20, 190, 8, 8, 3, true); o.end(); CHECK(!o.has(word)); }                           // no scene
  { Over o; o.area.y = 256; CHECK(!o.h.complete(o.area)); o.scene(); CHECK(!o.h.complete(o.area)); o.area.y = 0; o.scene(); CHECK(o.h.complete(o.area)); CHECK(o.h.complete(o.area)); }
}

// Right after the unit changed, a game may still draw what was calculated before.
static void turns() {
  Screen s; s.w.aspect = Broad; CHECK(!s.w.turning()); s.scene(); int since = -1; bool ended = false;
  for (int i = 0; i < 40; i++) { s.show(); if (s.w.turning() && since < 0) since = i; if (since >= 0 && i >= since + 8) ended |= !s.w.turning(); s.scene(); }
  CHECK(since >= 0); CHECK(ended && !s.w.turning());
}

int main() { geometry(); pictures(); holes(); turns(); letters(); printf(failed ? "%d checks failed\n" : "widescreen: all checks passed\n", failed); return failed ? 1 : 0; }

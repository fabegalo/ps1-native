// Widescreen: how much more of a 3D scene a wide picture shows, and which pictures are wide.
// The geometry unit moves every vertex towards the middle, so the picture holds more of the scene to both sides, and showing
// it wider gives the shapes their proportions back. Games leave out what is off the screen by the same positions, so they
// draw the new parts themselves. This changes what the game reads, unlike everything else in Enhanced.
// Some games keep a list of what is visible from each place, made for 4:3. Their new sides stay empty, so they go back to 4:3.
// Menus and films have no such scene and stay 4:3, also when a thing in 3D stands before a painted view: that would only be stretched. For that, points 8 pixels apart remember what was last drawn over them.
#pragma once
#include "gpu.h"
#include <algorithm>
#include <cmath>

class Wide {
public:
  float aspect = 0;                                                    // of the wide picture, or 0 to keep every picture 4:3
  bool insist = false, refused = false;                                // stay wide with empty sides; the game went back to 4:3 because of them
  bool scene = false, shown = false;                                   // whether the geometry unit makes room, and whether the picture on the screen was drawn so
  u32 frames = 0, changes = 0; float part = 0, holes = 0, painted = 0;                         // for reports: wide pictures, changes of shape, the part of the picture that is a 3D scene, and the parts of its sides with nothing and with flat art

  bool turning() const { return since < 8; }                          // the unit changed a few frames ago: the game may still draw what it calculated before
  s32 across() const { return scene ? s32(4096 * 4 / (3 * aspect) + 0.5f) : 4096; }
  float shape() const { return shown && open ? aspect : 4.f / 3; }
  // The part of the picture's width to show. A picture made with room holds in its middle what the 4:3 one would be. Until the game has shown
  // that it fills the sides only that part is on the screen, so going back to 4:3 changes nothing that anybody sees.
  float middle() const { return shown && !open ? 4 / (3 * aspect) : 1; }

  // The key of the person: leaves the wide picture, or asks for it even from a game that does not fill it.
  void toggle(float wanted) { if (aspect && !refused) aspect = 0; else { aspect = wanted; insist = refused; refused = false; } empty = tries = 0; }

  void triangle(const Follower::Draw& d, const Follower::Vertex (&v)[3]) {
    if (!aspect || (!d.placed && d.semi)) return;                      // flat glass over a scene leaves it a scene
    auto [x0, x1] = std::minmax({v[0].x, v[1].x, v[2].x}); auto [y0, y1] = std::minmax({v[0].y, v[1].y, v[2].y});
    float area = side(v[0], v[1], v[2].x, v[2].y); if (area == 0) return;
    const u8 kind = !d.placed ? d.textured ? Flat : Bare : d.room ? Made : Solid;
    each(std::max(x0, float(d.left)), std::max(y0, float(d.top)), std::min(x1, float(d.right + 1)), std::min(y1, float(d.bottom + 1)), [&](u8& p, float x, float y) {
      float a = side(v[0], v[1], x, y) / area, b = side(v[1], v[2], x, y) / area, c = side(v[2], v[0], x, y) / area; if (a >= 0 && b >= 0 && c >= 0) p = kind;
    });
  }
  void quad(const Follower::Draw& d, const Follower::Vertex (&v)[4]) {
    if (aspect && !d.semi) each(std::max(v[0].x, float(d.left)), std::max(v[0].y, float(d.top)), std::min(v[3].x, float(d.right + 1)), std::min(v[3].y, float(d.bottom + 1)), [&](u8& p, float, float) { p = d.textured ? Flat : Bare; });
  }
  void flat(u32 x, u32 y, u32 w, u32 h) { if (aspect) each(float(x), float(y), float(x + w), float(y + h), [](u8& p, float, float) { p = Flat; }); }
  void fill(u32 x, u32 y, u32 w, u32 h) { if (aspect) each(float(x), float(y), float(x + w), float(y + h), [](u8& p, float, float) { p = Bare; }); }
  void copy(u32 sx, u32 sy, u32 dx, u32 dy, u32 w, u32 h) {
    if (!aspect) return;
    u8 was[Rows * Columns]; std::copy(points, points + Rows * Columns, was);
    each(float(dx), float(dy), float(dx + w), float(dy + h), [&](u8& p, float x, float y) { p = was[((u32(y) - dy + sy) & 511) / Step * Columns + ((u32(x) - dx + sx) & 1023) / Step]; });
  }
  // Once per frame, with the picture that goes to the screen.
  void frame(const Gpu::Display& d) {
    if (!aspect) { scene = shown = false; return; }
    const float was = shape(); if (d.off || !d.width || !d.height) { frames += shape() > 1.4f; return; }
    u32 all = 0, kinds[4]{}; if (!d.deep) each(float(d.x), float(d.y), float(d.x + d.width), float(d.y + d.height), [&](u8& p, float, float) { all++; kinds[p]++; });
    // The sides are the new parts. They are holes where the middle of the same line has a scene and nothing was drawn beside it.
    u32 lines = 0, bare = 0, edges = 0, flat_ = 0; const float room = (1 - 4 / (3 * aspect)) / 2;
    for (u32 y = Step / 2; !d.deep && y < d.height; y += Step) {
      u32 middle = 0, seen = 0, sides = 0, none = 0;
      each(float(d.x), float(d.y + y - Step / 2), float(d.x + d.width), float(d.y + y + Step / 2), [&](u8& p, float x, float) { float at = (x - float(d.x)) / float(d.width); if (at < room || at > 1 - room) sides++, none += p == Bare, flat_ += p == Flat; else middle++, seen += p >= Solid; });
      edges += sides; if (seen * 4 >= middle * 3) lines += sides, bare += none;
    }
    holes = lines ? float(bare) / float(lines) : 0;
    painted = edges ? float(flat_) / float(edges) : 0;
    part = all ? float(kinds[Solid] + kinds[Made]) / float(all) : 0;
    if (shown && holes > Holes && !insist) { filled = 0; if (++empty == Patience) refused = true, trust = false, tries++; } else if (shown) empty = 0;
    // A large thing that flies past covers a painted view for a moment only.
    if (part < 0.01f) behind = 0; else if (painted >= Painted) behind = Pause; else if (behind) behind--;
    const bool full = (scene || shown || !behind) && part >= (scene || shown ? Leave : Enter) && painted < (scene || shown ? Painted + 0.2f : Painted);
    // Another scene gets another chance: one page of a menu says nothing about the game. A game that leaves its sides empty again and again does not.
    if (shown && holes <= Holes && lines && ++filled >= Trusted) tries = 0, trust = true; if (!full && refused && tries < Tries) refused = false, empty = 0;
    // A new picture begins when the screen shows another place. The unit changes then, so that no picture is made half in one shape and half in the other.
    const u64 place = u64(d.x) << 32 | d.y; const bool turned = place != screen; screen = place; const bool wanted = !refused && full;
    since = std::min(since + 1, 100u); if (wanted == scene) waiting = 0; else if (turned || !part || ++waiting > 4) scene = wanted, waiting = since = 0;
    shown = full && kinds[Made] > 0 && kinds[Made] >= kinds[Solid];     // whatever comes next, a picture made with room has to be shown with it
    if (!shown) open = false, age = good = 0;
    else {
      good = holes <= Holes ? good + 1 : 0; if (age < Patience) age++, open &= good > 0;
      open |= insist || good >= Patience || (trust && good);
    }
    frames += shape() > 1.4f; changes += shape() != was;
  }

private:
  enum : u8 { Bare, Flat, Solid, Made };                               // one colour, flat art, a scene, and a scene drawn while the geometry unit made room
  static constexpr u32 Step = 8, Columns = 1024 / Step, Rows = 512 / Step; static constexpr float Enter = 0.4f, Leave = 0.1f, Holes = 0.1f, Painted = 0.6f;
  static constexpr u32 Patience = 8, Tries = 2, Trusted = 240, Pause = 45;         // pictures with empty sides before the game goes back to 4:3, how many scenes may do that, pictures with full sides that make up for it, and how long a painted view counts after it was seen. A scene opens to its sides after as many pictures with full ones, or at once in a game that is known for them
  u32 empty = 0, tries = 0, filled = 0, waiting = 0, since = 100, behind = 0, age = 0, good = 0; bool open = false, trust = false; u64 screen = ~u64(0);
  u8 points[Rows * Columns]{};

  static float side(const Follower::Vertex& a, const Follower::Vertex& b, float x, float y) { return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x); }
  template<class F> void each(float x0, float y0, float x1, float y1, F f) {
    const s32 l = s32(std::ceil((x0 - Step / 2) / Step)), t = s32(std::ceil((y0 - Step / 2) / Step));
    for (s32 j = t; float(j * s32(Step) + s32(Step) / 2) < y1; j++) for (s32 i = l; float(i * s32(Step) + s32(Step) / 2) < x1; i++)
      f(points[(u32(j) & (Rows - 1)) * Columns + (u32(i) & (Columns - 1))], float(i * s32(Step) + s32(Step) / 2), float(j * s32(Step) + s32(Step) / 2));
  }
};

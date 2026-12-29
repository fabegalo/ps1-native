// Letters, maps and gauges over a wide scene. A wide picture is stretched when it is shown and the geometry unit makes up for it in
// 3D shapes. Flat art that lies over the scene gets the same correction here, towards the middle, so that it keeps its proportions.
// Some flat art belongs to the scene, such as smoke and lights, and has its place already. So this is recognised by what games have in common:
// it is drawn after the last 3D shape of a picture, and either has one texel for each pixel, as letters do, or stays where it is
// on the screen while the view moves. Scenery is scaled by its distance. What is drawn later, and boxes around it, belong to it too.
#pragma once
#include "gpu.h"
#include <algorithm>
#include <unordered_map>
#include <unordered_set>

class Hud {
public:
  struct Piece { u32 first, count, batch; float x0, y0, x1, y1; u32 look; bool narrow, letter, doubt; };   // vertices and batch of the drawing list, area, texture page with palette, and whether it is cut by a smaller area than the scene, has one texel a pixel, or seems to be 3D
  u32 moved = 0;                                                       // for reports

  // A shape that the geometry unit placed. What was flat before it is scenery. The corners of a map can meet a place of the unit by chance,
  // so it takes more than one or two shapes. True when this one may belong to the flat art and has to be given to flat() too.
  bool scene(const Follower::Draw& d, const Follower::Vertex (&v)[3], bool room) {
    const bool maybe = (begun || !after.empty()) && (!d.all || ++fresh < 3); if (!maybe) recall(), after.clear(), begun = false, fresh = 0;
    if (!all) left = d.left, right = d.right, top = d.top, bottom = d.bottom;
    left = std::min(left, d.left); right = std::max(right, d.right); top = std::min(top, d.top); bottom = std::max(bottom, d.bottom); all++; roomy += room; made = roomy * 2 > all; idle = false;   // one splinter says nothing about the whole scene
    u32 h = 0; for (auto& p : v) h = (h ^ u32(s32(p.x) - left) ^ u32(s32(p.y) - top) << 12) * 0x9e3779b1u, h ^= h >> 15;
    u32& was = stamps[h & (Stamps - 1)]; same += was + 1 == picture; was = picture; return maybe;
  }
  bool over() const { return made; }                                   // also after its last picture was complete: a busy game shows it first and draws the letters then
  bool any() const { return all; }
  float middle() const { return float(left) + float(right - left + 1) / 2; }
  bool other(const Follower::Draw& d) const { return all && (d.left > right || d.right < left || d.top > bottom || d.bottom < top); }   // drawing went on to the next picture
  bool covers(u32 x, u32 y, u32 w, u32 h) const { return all && s32(x) <= left && s32(y) <= top && s32(x + w) > right && s32(y + h) > bottom; }
  // The screen is drawn at its own pace and may show the picture before while this one is half done. It is complete when it is shown, or when nothing more comes.
  bool complete(const Gpu::Display& d) {
    const u64 now = u64(d.x) << 32 | d.y; const bool turned = now != screen; screen = now;
    const bool on = s32(d.x) <= right && s32(d.x + d.width) > left && s32(d.y) <= bottom && s32(d.y + d.height) > top, still = idle; idle = true;
    waited++; return still || (turned && on) || waited > 8;
  }
  bool narrow(const Follower::Draw& d) const { return (d.right - d.left) * 10 < (right - left) * 9; }
  void flat(const Follower::Draw& d, u32 first, u32 count, u32 batch, float x0, float y0, float x1, float y1, bool letter) {
    idle = false; after.push_back({first, count, batch, x0 - float(left), y0 - float(top), x1 - float(left), y1 - float(top), d.textured ? (d.page & 0x1ff) | (d.clut & 0x7fff) << 9 : ~0u, narrow(d), letter, d.placed});
  }
  // Calls f(piece, middle) for the pieces that go towards the middle. When the picture is not over, what comes next goes on from here.
  template<class F> void finish(bool over, F f) {
    if (!all) recall(), after.clear();
    for (auto& p : early) moved++, f(p, float(left) + float(right - left + 1) / 2);
    early.clear(); if (!all || (after.empty() && !over)) return;
    const bool view = same * 2 < all; const float width = float(right - left + 1); u32 start = begun && !after.empty() ? 0 : ~0u;
    for (auto& p : after) if (!p.doubt) {
      auto& s = places[key(p)]; if (s.last == picture) continue;
      if (view) s.times = s.last + 1 == picture || s.times >= Enough ? u8(std::min(s.times + 1, 255)) : u8(1); else if (s.last + 1 != picture && s.times < Enough) s.times = 0;
      s.last = picture; if (s.times == Enough && p.look != ~0u) looks.insert(p.look);
    }
    auto whole = [&](const Piece& p) { return p.x1 - p.x0 >= width * 0.9f; };            // fades and bands cover the whole picture
    for (u32 i = 0; i < after.size() && start == ~0u; i++) if (!after[i].doubt) if (after[i].letter || (!whole(after[i]) && places[key(after[i])].times >= Enough) || (after[i].look != ~0u && looks.count(after[i].look))) start = i;
    begun |= start != ~0u;
    for (u32 was = ~0u; start != was && start != ~0u;) {
      was = start; const u32 end = u32(std::min<size_t>(after.size(), start + 512));
      for (u32 i = start > 256 ? start - 256 : 0; i < start; i++) { auto& b = after[i]; if (!whole(b) && !b.doubt) for (u32 j = was; j < end; j++) { const float x = (after[j].x0 + after[j].x1) / 2, y = (after[j].y0 + after[j].y1) / 2; if (x > b.x0 && x < b.x1 && y > b.y0 && y < b.y1) { start = i; break; } } }
      while (start && start != was && !after[start - 1].doubt && after[start - 1].look == after[start].look && !whole(after[start - 1])) start--;
    }
    for (u32 i = start; i < after.size(); i++) if (!whole(after[i])) moved++, f(after[i], float(left) + width / 2);
    if (places.size() > 4096) std::erase_if(places, [&](auto& p) { return picture - p.second.last > 600; });
    if (places.size() > 4096) places.clear();
    after.clear(); if (over) all = roomy = same = waited = fresh = 0, begun = false, picture++;
  }

private:
  struct Seen { u32 last = 0; u8 times = 0; };
  static constexpr u32 Stamps = 1 << 14; static constexpr u8 Enough = 6;   // pictures with a moving view in which it stayed in place
  static u32 key(const Piece& p) { return u32(s32(p.x0) + 1024) >> 2 | u32(s32(p.y0) + 1024) >> 2 << 10 | u32(p.look == ~0u) << 20; }
  // Sparks and splinters can fly in front of the letters. What lay over the scene for long is still known then, by its place and its texture.
  void recall() {
    if (!made) return; const float width = float(right - left + 1);
    for (auto& p : after) if (!p.doubt && p.x1 - p.x0 < width * 0.9f) if (const auto s = places.find(key(p)); s != places.end() && s->second.times >= Enough && (p.look == ~0u || looks.count(p.look))) early.push_back(p);
  }
  std::vector<Piece> after, early; std::unordered_map<u32, Seen> places; std::unordered_set<u32> looks; std::vector<u32> stamps = std::vector<u32>(Stamps);
  u32 picture = 2, all = 0, roomy = 0, same = 0, waited = 0, fresh = 0; u64 screen = 0; bool begun = false, idle = false; s32 left = 0, right = 0, top = 0, bottom = 0; bool made = false;
};

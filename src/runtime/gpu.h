#pragma once
#include "guest.h"
#include "precise.h"
#include <vector>

struct Frame { u32 width = 0, height = 0; std::vector<u32> pixels; };   // 0xAARRGGBB

// Draws a second picture from the same commands. It is told what the original GPU does and answers nothing,
// so video memory, timing and everything the game can read stay the original's.
struct Follower {
  struct Vertex { float x, y, w, r, g, b, u, v; u32 id = 0, order = 0; };   // video memory pixels, colour 0-255; id and order: see Precise, 0 unknown
  struct Draw { u32 page, window, clut, mask; s32 left, top, right, bottom; bool textured, raw, semi, flat, dithered, placed = false, all = false, room = false, sure = false; u8 hidden = 0; };   // placed: the geometry unit put it there, or all of its corners; room: it did so for a wide picture; sure: that is known for all corners; hidden: see Gpu::hiddenTexels
  virtual ~Follower() = default;
  virtual void triangle(const Draw&, const Vertex (&)[3]) = 0;           // before the original draws it
  virtual void quad(const Draw&, const Vertex (&)[4]) = 0;               // rectangles and lines: texels are exact, never stretched
  virtual void fill(u32 x, u32 y, u32 w, u32 h, u32 color) = 0;
  virtual void copy(u32 sx, u32 sy, u32 dx, u32 dy, u32 w, u32 h, u32 mask) = 0;
  virtual void written(u32 x, u32 y, u32 w, u32 h, u32 mask) = 0;        // after the CPU or DMA wrote pixels
};

struct Gpu {
  Follower* follower = nullptr;
  Precise* precise = nullptr;            // only read for the follower
  std::vector<u16> vram = std::vector<u16>(1024 * 512);
  bool pal = false, irq = false;
  u64 primitives = 0, pixels = 0;

  void gp0(u32 word);
  void gp1(u32 word);
  u32 read();
  u32 status(bool oddLine) const;
  bool interlaced() const { return mode & 0x20; }
  void field(bool odd) { oddField = odd; }
  bool shownLines() const { return !oddField; }                          // interlaced: whether the field on the screen has the odd lines; games draw the other one
  u32 firstLine() const { return rangeY & 0x3ff; }
  u32 lastLine() const { return rangeY >> 10; }
  u32 dotClock() const { constexpr u32 d[] = {10, 8, 5, 4}; return mode & 0x40 ? 7 : d[mode & 3]; }
  void scanout(Frame&) const;
  struct Display { u32 x, y, width, height; bool off, deep; };           // the part of video memory on the screen; deep is 24-bit colour
  Display display() const;

private:
  struct Vertex { s32 x, y, r, g, b, u, v; };
  struct Transfer { u32 x = 0, y = 0, w = 0, h = 0, cx = 0, cy = 0; bool active = false; };
  u32 fifo[16]{}, have = 0, need = 0;
  bool polyline = false, polyShaded = false, polySemi = false; Vertex polyLast{}; u32 polyColor = 0; bool polyHasColor = false;
  Transfer in, out; u32 latch = 0;
  u32 page = 0, window = 0, maskBits = 0;
  s32 left = 0, top = 0, right = 0, bottom = 0, offsetX = 0, offsetY = 0;
  u32 clut = 0;
  bool displayOff = true, oddField = false; u32 dmaDirection = 0, start = 0, rangeX = 0xc60260, rangeY = 0x3fc10, mode = 0;

  static u32 length(u32 op);
  void execute();
  void polygon();
  void rectangle();
  void line(Vertex a, Vertex b, bool shaded, bool semi);
  void fill();
  void copy();
  Follower::Draw drawing(bool textured, bool raw, bool semi, bool flat, bool dithered) const { return {page, window, clut, maskBits, left, top, right, bottom, textured, raw, semi, flat, dithered && page & 0x200}; }
  void received();                      // reports the rows a transfer wrote
  void store(u16 value);
  u16 texel(u32 u, u32 v) const;
  static u16 blend(u16 back, u16 front, u32 kind);
  bool skipLine(s32 y) const { return interlaced() && (mode & 4) && !(page & 0x400) && (u32(y) & 1) != u32(oddField); }
  void plot(s32 x, s32 y, u16 color, bool semi, bool masked);
  template<bool Tex, bool Raw, bool Semi, bool Shade> void triangle(Vertex a, Vertex b, Vertex c);
  void drawTriangle(u32 op, Vertex a, Vertex b, Vertex c, const Precise::Point* const* exact = nullptr, const float* depth = nullptr, bool all = false);
};

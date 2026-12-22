#pragma once
#include "guest.h"
#include <vector>

struct Frame { u32 width = 0, height = 0; std::vector<u32> pixels; };   // 0xAARRGGBB

struct Gpu {
  std::vector<u16> vram = std::vector<u16>(1024 * 512);
  bool pal = false, irq = false;
  u64 primitives = 0, pixels = 0;

  void gp0(u32 word);
  void gp1(u32 word);
  u32 read();
  u32 status(bool oddLine) const;
  bool interlaced() const { return mode & 0x20; }
  void field(bool odd) { oddField = odd; }
  u32 firstLine() const { return rangeY & 0x3ff; }
  u32 lastLine() const { return rangeY >> 10; }
  u32 dotClock() const { constexpr u32 d[] = {10, 8, 5, 4}; return mode & 0x40 ? 7 : d[mode & 3]; }
  void scanout(Frame&) const;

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
  void store(u16 value);
  u16 texel(u32 u, u32 v) const;
  static u16 blend(u16 back, u16 front, u32 kind);
  bool skipLine(s32 y) const { return interlaced() && (mode & 4) && !(page & 0x400) && (u32(y) & 1) != u32(oddField); }
  void plot(s32 x, s32 y, u16 color, bool semi, bool masked);
  template<bool Tex, bool Raw, bool Semi, bool Shade> void triangle(Vertex a, Vertex b, Vertex c);
  void drawTriangle(u32 op, Vertex a, Vertex b, Vertex c);
};

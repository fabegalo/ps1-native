// The enhanced picture against the original GPU, with random commands whose edges fall on whole pixels.
// Reduced to the original resolution both must agree, apart from the colour steps the original rounds away.
#include "enhanced.h"
#include <SDL3/SDL_main.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace {
// The television with pictures whose result is known. Light is compared in the middle of the tube, over whole lines and groups of stripes.
struct Light { double colour[3], columns[360], rows[216]; };
bool look(Gpu& gpu, Enhanced& e, Tv tv, Light& l) {
  Frame f; auto d = gpu.display(); if (!e.capture(f, d, 1440, 1080, true, tv)) return false; l = {};
  for (u32 y = 0; y < 216; y++) for (u32 x = 0; x < 360; x++) for (int k = 0; k < 3; k++) {
    double v = std::pow(double(f.pixels[(y + 432) * 1440 + x + 540] >> (16 - 8 * k) & 255) / 255, 2.2); l.colour[k] += v / (216 * 360); l.columns[x] += v / (3 * 216); l.rows[y] += v / (3 * 360);
  }
  return true;
}
double wave(const double* v, int n, double period) { double a = 0, b = 0; for (int i = 0; i < n; i++) { a += v[i] * std::cos(6.283185307 * i / period); b += v[i] * std::sin(6.283185307 * i / period); } return 2 * std::hypot(a, b) / n; }
u32 television(Gpu& gpu, Enhanced& e) {
  u32 bad = 0; Light l; auto check = [&](bool ok, const char* what, u32 color, double a, double b) { if (!ok) { bad++; printf("television: %s, colour %04x %s: %.3f, expected %.3f\n", what, color, gpu.pal ? "PAL" : "NTSC", a, b); } };
  for (bool pal : {false, true}) {
    gpu.gp1(0x00000000); gpu.gp1(0x03000000); gpu.gp1(0x05000000); gpu.gp1(0x08000001 | u32(pal) << 3); gpu.gp1(0x07000000 | 16 | 256 << 10); gpu.pal = pal;
    // Both cables have to bring every colour, with its brightness, to the screen.
    for (u32 c : {0x0000u, 0x7fffu, 0x4210u, 0x2108u, 0x001fu, 0x03e0u, 0x7c00u, 0x03ffu, 0x2a5fu}) for (Tv tv : {Tv::Composite, Tv::Rgb}) {
      std::fill(gpu.vram.begin(), gpu.vram.end(), u16(c)); e.written(0, 0, 1024, 512, 0); if (!look(gpu, e, tv, l)) return 1;
      for (int k = 0; k < 3; k++) { double want = std::pow(double(c >> 5 * k & 31) / 31, 2.4); check(std::abs(l.colour[k] - want) < 0.015 + want * 0.06, tv == Tv::Rgb ? "RGB cable" : "composite cable", c, l.colour[k], want); }
      if (c == 0x4210) { double depth = wave(l.rows, 216, 4.5) / (l.colour[1]); check(depth > 0.2, "dark lines between the lines", c, depth, 0.2); }
    }
    // Columns of single pixels: an RGB cable keeps them, and a composite one takes them for colour.
    for (u32 i = 0; i < 1024 * 512; i++) gpu.vram[i] = i & 1 ? 0x7fff : 0; e.written(0, 0, 1024, 512, 0); if (!look(gpu, e, Tv::Rgb, l)) return 1; double sharp = wave(l.columns, 360, 9);
    if (!look(gpu, e, Tv::Composite, l)) return 1; double blurred = wave(l.columns, 360, 9); check(sharp > 0.2, "fine columns through RGB", 0x7fff, sharp, 0.2); check(blurred < sharp / 2, "fine columns through composite", 0x7fff, blurred, sharp / 2);
  }
  return bad;
}
// A film with a step between its blocks and squares of colour, beside a real edge. The same pixels are no film when the decoder rests.
u32 films(Gpu& gpu, Enhanced& e) {
  u32 bad = 0; u64 decoded = 1; const bool was = e.blend; e.blend = true; e.decoded = &decoded;
  auto look = [&](bool working, u32 x0, u32 y0, Frame& f) {
    for (int n = 0; n < 12; n++) e.present(false, Tv::Off);            // what was decoded before is forgotten
    gpu.gp0(0xe3000000); gpu.gp0(0xe4000000 | 1023 | 511 << 10); gpu.gp0(0xe5000000); gpu.gp0(0xe6000000); gpu.gp0(0x60000000); gpu.gp0(x0 | y0 << 16); gpu.gp0(320 | 240 << 16);   // a shape, so that nothing of the last film is left
    if (working) decoded++;
    gpu.gp0(0xa0000000); gpu.gp0(x0 | y0 << 16); gpu.gp0(320 | 240 << 16); u32 word = 0;
    for (u32 y = 0; y < 240; y++) for (u32 x = 0; x < 320; x++) { u32 v = x >= 200 ? 28 : (x >> 3 & 1) + 12, c = v | v << 5 | v << 10; if (y >= 120 && x < 200) c = 16 | 16 << 5 | (16 + (x >> 1 & 1) * 2) << 10; word = word >> 16 | c << 16; if (x & 1) gpu.gp0(word); }
    return e.capture(f, {x0, y0, 320, 240, false, false}, 320, 240, false);
  };
  auto at = [](const Frame& f, u32 x, u32 y, int k) { return int(f.pixels[y * 320 + x] >> k & 255); };
  for (u32 x0 : {0u, 325u}) for (bool working : {true, false}) {
    Frame f; if (!look(working, x0, 5, f)) return 1; int step = 0, squares = 0;
    for (u32 x = 24; x < 160; x++) { step = std::max(step, std::abs(at(f, x + 1, 60, 8) - at(f, x, 60, 8))); squares = std::max(squares, std::abs(at(f, x + 1, 180, 0) - at(f, x, 180, 0))); }
    const int edge = at(f, 201, 60, 8) - at(f, 198, 60, 8); const bool ok = edge > 90 && (working ? step <= 4 && squares <= 10 : step >= 7 && squares >= 14);
    if (!ok) { bad++; printf("film %d at %u: step between blocks %d, between colours %d, real edge %d\n", working, x0, step, squares, edge); }
  }
  e.decoded = nullptr; e.blend = was; return bad;
}
// The last steps, each with a picture whose result is known: the pattern of dots, larger, sharper, with light around it, and for an HDR screen.
u32 finishing(Gpu& gpu, Enhanced& e) {
  u32 bad = 0; auto check = [&](bool ok, const char* what, double got) { if (!ok) { bad++; printf("finishing: %s: %.3f\n", what, got); } }; const bool was = e.blend; const Gpu::Display area{0, 0, 320, 240, false, false};
  auto fill = [&](u32 color, u32 x, u32 y, u32 w, u32 h) { gpu.gp0(0x60000000 | color); gpu.gp0(x | y << 16); gpu.gp0(w | h << 16); };
  auto clear = [&](u32 color) { gpu.gp0(0xe1000400); gpu.gp0(0xe3000000); gpu.gp0(0xe4000000 | 1023 | 511 << 10); gpu.gp0(0xe5000000); gpu.gp0(0xe6000000); fill(color, 0, 0, 320, 240); };
  auto at = [](const Frame& f, u32 x, u32 y) { return int(f.pixels[y * f.width + x] >> 8 & 255); }; Frame a, b; std::vector<float> light;
  e.dither = true; clear(0); gpu.gp0(0xe1000600); for (u32 i : {0x38856b47u, 0x40u << 16 | 0x10, 0x856b47u, 0x40u << 16 | 0x110, 0x856b47u, 0xc0u << 16 | 0x10, 0x856b47u, 0xc0u << 16 | 0x110}) gpu.gp0(i);
  bool ok = e.capture(a, area, 320, 240, false); e.dither = false;
  clear(0); gpu.gp0(0xe1000600); for (u32 i : {0x38856b47u, 0x40u << 16 | 0x10, 0x856b47u, 0x40u << 16 | 0x110, 0x856b47u, 0xc0u << 16 | 0x10, 0x856b47u, 0xc0u << 16 | 0x110}) gpu.gp0(i);
  ok &= e.capture(b, area, 320, 240, false); if (!ok) return 1; u32 far = 0, kinds = 0;
  for (u32 i = 0; i < 320 * 240; i++) for (int k = 0; k < 3; k++) far += std::abs(int(a.pixels[i] >> (16 - 8 * k) & 255) - int((gpu.vram[i / 320 * 1024 + i % 320] >> 5 * k & 31) * 255 / 31)) > 1;
  for (u32 x = 32; x < 256; x++) kinds += at(b, x, 100) != at(b, 40, 100); check(!far, "dots that differ from the original", far); check(!kinds, "a flat colour without the dots", kinds);
  // A slanted edge, shown four times as large as it was drawn.
  clear(0); gpu.gp0(0xe1000400); for (u32 i : {0x20c0c0c0u, 0u, 239u << 16, 239u << 16 | 160u}) gpu.gp0(i); const u32 w = 1280 * e.size(), h = 960 * e.size(); auto soft = [&](const Frame& f) { u32 n = 0; for (u32 x = 0; x < w; x++) { int v = at(f, x, h / 2); n += v > 20 && v < 170; } return n; };
  if (e.size() < 4) {
    e.upscale = false; ok = e.capture(a, area, w, h, false); e.upscale = true; ok &= e.capture(b, area, w, h, false); if (!ok) return 1; int top = 0; for (u32 x = 0; x < w; x++) top = std::max(top, at(b, x, h / 2));
    check(at(b, w / 8 - w / 16, h / 2) == at(a, w / 8 - w / 16, h / 2) && top <= at(a, w / 16, h / 2) + 1, "larger: a flat part keeps its colour", top); check(soft(b) && soft(b) <= soft(a), "larger: the edge is not softer", double(soft(b)) - soft(a));
  }
  // Sharpness makes a step steeper, adds no rings beyond black and white, and leaves flat parts alone.
  clear(0x404040); for (u32 i = 0; i < 8; i++) fill(0x404040 + i * 0x101010, 100 + i * 2, 0, 220 - i * 2, 240);
  ok = e.capture(a, area, 320, 240, false); e.sharp = 1; ok &= e.capture(b, area, 320, 240, false); e.sharp = 0; if (!ok) return 1; int most = 0, least = 255, before_ = 0; for (u32 x = 98; x < 118; x++) most = std::max(most, at(b, x + 1, 100) - at(b, x, 100)), before_ = std::max(before_, at(a, x + 1, 100) - at(a, x, 100)), least = std::min(least, at(b, x, 100));
  check(most > before_ && most < before_ * 3, "sharper steps", double(most) / before_); check(std::abs(at(a, 50, 100) - at(b, 50, 100)) <= 1 && std::abs(at(a, 200, 100) - at(b, 200, 100)) <= 1, "flat parts when sharper", at(b, 50, 100));
  // Light around a white square on black, and what an HDR screen gets.
  clear(0); fill(0xffffff, 150, 110, 20, 20); e.bloom = 1; ok = e.capture(b, area, 320, 240, false); e.bloom = 0; ok &= e.capture(a, area, 320, 240, false) && e.capture(a, area, 320, 240, false, Tv::Off, &light); if (!ok) return 1;
  check(at(b, 146, 120) > 20 && at(b, 146, 120) < 200, "light beside a bright square", at(b, 146, 120)); check(at(b, 20, 20) == 0, "far from it", at(b, 20, 20)); check(at(b, 160, 120) > 250, "the square itself", at(b, 160, 120));
  auto value = [&](u32 x, u32 y) { return light[(y * 320 + x) * 4 + 1]; }; check(value(160, 120) > 2 && value(160, 120) < 3.1, "highlight on an HDR screen", value(160, 120)); check(value(20, 20) == 0, "black on an HDR screen", value(20, 20));
  clear(0xffffff); ok = e.capture(a, area, 320, 240, false, Tv::Off, &light); if (!ok) return 1; check(std::abs(value(160, 120) - 1) < 0.02, "a white screen on an HDR screen", value(160, 120));
  gpu.gp0(0x02848484); gpu.gp0(0); gpu.gp0(320 | 240 << 16); ok = e.capture(a, area, 320, 240, true, Tv::Off, &light); if (!ok) return 1; check(std::abs(value(160, 120) - 0.2307) < 0.01, "original grey on an HDR screen", value(160, 120));
  e.blend = was; return bad;
}
}  // namespace

int main(int argc, char** argv) {
  SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
  if (!SDL_Init(SDL_INIT_VIDEO)) SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");      // a machine without a screen
  if (!SDL_Init(SDL_INIT_VIDEO)) { printf("skipped: %s\n", SDL_GetError()); return 77; }
  std::string driver = argc > 1 ? argv[1] : "", error; u32 rounds = argc > 2 ? (u32)atoi(argv[2]) : 60, scale = argc > 3 ? (u32)atoi(argv[3]) : 2, bad = 0; std::string what;
  // Smoothed textures are exact in the middle of each texel. An odd scale has a pixel there, and only that one is compared.
  const bool blend = scale & 1;
  Gpu gpu; auto e = Enhanced::create(gpu, nullptr, scale, driver, error); if (!e) { printf("skipped: %s\n", error.c_str()); return 77; }
  e->blend = blend;
  // Edges on whole pixels have nothing to smooth, so the comparison is the same. Every other time the way of drawing changes between rounds.
  const std::string edges = argc > 4 ? argv[4] : "original"; if (edges != "original" && !e->edges(true)) { printf("skipped: %s\n", SDL_GetError()); return 77; }
  for (u32 round = 0; round < rounds; round++) {
    if (edges == "changing" && round && !e->edges(!e->smoothEdges())) return 1;
    std::mt19937 engine(round); auto random = [&] { return u32(engine()); }; auto r = [&](u32 n) { return random() % n; }; char log[256]; std::vector<std::string> done;
    auto send = [&](std::initializer_list<u32> words) { std::string s; for (u32 w : words) { gpu.gp0(w); snprintf(log, sizeof log, "%08x ", w); s += log; } done.push_back(s); };
    auto upload = [&](u32 x, u32 y, u32 w, u32 h) { send({0xa0000000, x | y << 16, w | h << 16}); u32 a = random(); for (u32 i = 0; i < (w * h + 1) / 2; i++) { a = a * 69069 + 12345; u32 v = a ^ a >> 13; gpu.gp0(r(8) ? v : v & 0xffff0000); } };
    // One kind of state a round, so that a failure names its cause.
    send({0xe6000000}); for (u32 i = 0; i < 4; i++) upload(i * 256, 0, 256, 511);
    upload(0, 511, 512, 1); upload(512, 511, 512, 1);
    const bool masks = round & 1, blends = round & 2, windows = round & 4, copies = round & 8;
    for (u32 n = 0; n < 60; n++) {
      u32 x = r(1000), y = r(480), w = 1 + r(120), h = 1 + r(90), semi = blends && r(2) ? 2 : 0, color = random() & 0xffffff, uv = random() & 0xffff, clut = (r(64) | r(512) << 6) << 16, page = (r(16) | r(2) << 4 | r(4) << 5 | r(3) << 7);
      // A primitive that covers its own texture or palette reads back what it just drew. No game can rely on that.
      auto meets = [&](u32 px, u32 py, u32 pw, u32 ph) { for (u32 k = 0; k < 2; k++) if (int(x + w) > int(px) - int(k * 1024) && int(x) < int(px + pw) - int(k * 1024) && y < py + ph && y + h > py) return true; return false; };
      while (meets((page & 15) * 64, (page >> 4 & 1) * 256, 256, 256) || meets((clut >> 16 & 63) * 16, clut >> 22, 256, 1)) { page = r(16) | r(2) << 4 | r(4) << 5 | r(3) << 7; clut = (r(64) | r(512) << 6) << 16; }
      send({0xe1000400 | page}); send({0xe2000000 | (windows && r(2) ? random() & 0xfffff : 0)}); send({0xe6000000 | (masks ? r(4) : 0)});
      u32 l = r(200), t = r(100); send({0xe3000000 | l | t << 10}); send({0xe4000000 | (l + 300 + r(500)) | (t + 200 + r(200)) << 10}); send({0xe5000000});
      switch (r(copies ? 7 : 5)) {
      case 0: send({0x60000000 | semi << 24 | color, x | y << 16, w | h << 16}); break;
      case 1: case 2: send({0x64000000 | (semi | r(2)) << 24 | color, x | y << 16, uv | clut, w | h << 16}); break;
      case 3: {   // four corners, texture the right way round or mirrored
        w = std::min(w, 100u); h = std::min(h, 90u); u32 u0 = r(128), v0 = r(128), u1 = u0 + w, v1 = v0 + h; if (r(2)) std::swap(u0, u1); if (r(2)) std::swap(v0, v1);
        send({0x2c000000 | (semi | r(2)) << 24 | color, x | y << 16, u0 | v0 << 8 | clut, (x + w) | y << 16, u1 | v0 << 8 | page << 16, x | (y + h) << 16, u0 | v1 << 8, (x + w) | (y + h) << 16, u1 | v1 << 8}); break;
      }
      case 4: send({0x02000000 | color, (x & 0x3f0) | y << 16, w | h << 16}); break;
      case 5: { send({0x80000000, r(1024) | r(512) << 16, x | y << 16, w | h << 16}); break; }
      case 6: { u32 to[] = {r(1024), r(512), 1 + r(80), 1 + r(60)}; upload(to[0], to[1], to[2], to[3]); break; }   // in this order with every compiler
      }
    }
    const u32 k = blend ? scale : 1; Frame f; if (!e->capture(f, {0, 0, 1024, 512, false, false}, 1024 * k, 512 * k, false)) { printf("capture failed: %s\n", SDL_GetError()); return 1; }
    if (blend) for (u32 y = 0; y < 512; y++) for (u32 x = 0; x < 1024; x++) f.pixels[y * 1024 + x] = f.pixels[size_t(y * k + k / 2) * 1024 * k + x * k + k / 2];
    u32 wrong = 0, sx = 0, sy = 0, worst = 0;
    for (u32 i = 0; i < 1024 * 512; i++) { u32 c = gpu.vram[i], p = f.pixels[i]; int d = 0; for (int k = 0; k < 3; k++) d = std::max(d, std::abs(int(p >> (16 - 8 * k) & 255) - int((c >> 5 * k & 31) * 255 / 31))); if (d > 40) { if (!wrong++) sx = i % 1024, sy = i / 1024; } worst = std::max(worst, (u32)d); }
    // The original picture shown through the graphics card must be exact.
    Frame o; if (!e->capture(o, {0, 0, 1024, 512, false, false}, 1024, 512, true)) return 1;
    u32 inexact = 0, at = 0; for (u32 i = 0; i < 1024 * 512; i++) for (int k = 0; k < 3; k++) if (std::abs(int(o.pixels[i] >> (16 - 8 * k) & 255) - int((gpu.vram[i] >> 5 * k & 31) * 255 / 31)) > 1) { if (!inexact++) at = i; break; }
    if (wrong > 40 || inexact) { bad++; printf("round %u (masks %d blends %d windows %d copies %d): %u pixels differ, first %u,%u, worst %u\n", round, masks, blends, windows, copies, wrong, sx, sy, worst); }
    if (inexact) printf("  shown original: %u pixels differ, first %u,%u is %06x from %04x\n", inexact, at % 1024, at / 1024, o.pixels[at] & 0xffffff, gpu.vram[at]);
  }
  printf("%s, %s textures: %u of %u rounds differ\n", e->describe().c_str(), blend ? "smooth" : "original", bad, rounds);
  u32 wrong = television(gpu, *e); printf("television: %u differences\n", wrong); bad += wrong; wrong = films(gpu, *e); printf("films: %u differences\n", wrong); bad += wrong; wrong = finishing(gpu, *e); printf("finishing: %u differences\n", wrong); bad += wrong; e.reset(); SDL_Quit(); return bad ? 1 : 0;
}

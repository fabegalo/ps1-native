// The enhanced picture against the original GPU, with random commands whose edges fall on whole pixels.
// Reduced to the original resolution both must agree, apart from the colour steps the original rounds away.
#include "enhanced.h"
#include <SDL3/SDL_main.h>
#include <cstdio>
#include <cstdlib>
#include <random>

int main(int argc, char** argv) {
  SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
  if (!SDL_Init(SDL_INIT_VIDEO)) SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");      // a machine without a screen
  if (!SDL_Init(SDL_INIT_VIDEO)) { printf("skipped: %s\n", SDL_GetError()); return 77; }
  std::string driver = argc > 1 ? argv[1] : "", error; u32 rounds = argc > 2 ? (u32)atoi(argv[2]) : 60, scale = argc > 3 ? (u32)atoi(argv[3]) : 2, bad = 0; std::string what;
  Gpu gpu; auto e = Enhanced::create(gpu, nullptr, scale, driver, error); if (!e) { printf("skipped: %s\n", error.c_str()); return 77; }
  for (u32 round = 0; round < rounds; round++) {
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
      case 6: upload(r(1024), r(512), 1 + r(80), 1 + r(60)); break;
      }
    }
    Frame f; if (!e->capture(f, {0, 0, 1024, 512, false, false}, 1024, 512, false)) { printf("capture failed: %s\n", SDL_GetError()); return 1; }
    u32 wrong = 0, sx = 0, sy = 0, worst = 0;
    for (u32 i = 0; i < 1024 * 512; i++) { u32 c = gpu.vram[i], p = f.pixels[i]; int d = 0; for (int k = 0; k < 3; k++) d = std::max(d, std::abs(int(p >> (16 - 8 * k) & 255) - int((c >> 5 * k & 31) * 255 / 31))); if (d > 40) { if (!wrong++) sx = i % 1024, sy = i / 1024; } worst = std::max(worst, (u32)d); }
    // The original picture shown through the graphics card must be exact.
    Frame o; if (!e->capture(o, {0, 0, 1024, 512, false, false}, 1024, 512, true)) return 1;
    for (u32 i = 0; i < 1024 * 512; i++) for (int k = 0; k < 3; k++) if (std::abs(int(o.pixels[i] >> (16 - 8 * k) & 255) - int((gpu.vram[i] >> 5 * k & 31) * 255 / 31)) > 1) { wrong += 100; break; }
    if (wrong > 40) { bad++; printf("round %u (masks %d blends %d windows %d copies %d): %u pixels differ, first %u,%u, worst %u\n", round, masks, blends, windows, copies, wrong, sx, sy, worst); }
  }
  printf("%s: %u of %u rounds differ\n", e->describe().c_str(), bad, rounds); e.reset(); SDL_Quit(); return bad ? 1 : 0;
}

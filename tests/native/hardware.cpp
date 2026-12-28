// Device checks with expectations worked out by hand from psx-spx. No firmware or disc needed.
#include "machine.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
static int failures = 0;
#define CHECK(x) do { if (!(x)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while (0)

static void geometry() {
  Gte g;
  g.writeData(30, 0); CHECK(g.readData(31) == 32); g.writeData(30, 0xffff0000); CHECK(g.readData(31) == 16); g.writeData(30, 0x00010000); CHECK(g.readData(31) == 15);
  g.writeData(28, 0x7fff); CHECK(g.readData(9) == 0xf80 && g.readData(29) == 0x7fff);
  // Identity rotation, vertex (100, -50, 0) at depth 1000 with H = 500 projects to half size around (160, 120).
  for (u32 n : {0u, 2u, 4u}) g.writeControl(n, 0x1000);
  g.writeControl(7, 1000); g.writeControl(24, 160 << 16); g.writeControl(25, 120 << 16); g.writeControl(26, 500);
  g.writeData(0, u32(u16(-50)) << 16 | 100); g.writeData(1, 0); g.run(0x0180001);
  CHECK(g.readData(19) == 1000); s32 x = (s16)g.readData(14), y = (s16)(g.readData(14) >> 16); CHECK(x == 210 || x == 209); CHECK(y == 95 || y == 94); CHECK(g.readControl(31) == 0);
  g.writeControl(26, 2000); g.run(0x0180001); CHECK(g.readControl(31) & 1u << 17); CHECK(g.readControl(31) >> 31);     // H >= 2*SZ overflows the division
  g.writeData(12, 0); g.writeData(13, 10); g.writeData(14, 10u << 16); g.run(0x1400006); CHECK((s32)g.readData(24) == 100);
  g.writeData(17, 100); g.writeData(18, 200); g.writeData(19, 300); g.writeControl(29, 0x555); g.run(0x158002d); CHECK(g.readData(7) == 199);
}

static void graphics() {
  Gpu g; auto send = [&](std::initializer_list<u32> w) { for (u32 v : w) g.gp0(v); }; auto px = [&](u32 x, u32 y) { return g.vram[y * 1024 + x]; };
  send({0xe3000000, 0xe4000000 | 1023 | 511 << 10, 0xe5000000});
  send({0x020000ff, 0, 32u << 16 | 32}); CHECK(px(0, 0) == 31 && px(31, 31) == 31 && px(32, 0) == 0);
  send({0x2000ff00, 100u << 16 | 100, 100u << 16 | 110, 110u << 16 | 100}); u32 n = 0; for (u32 y = 95; y < 115; y++) for (u32 x = 95; x < 115; x++) n += px(x, y) == 31u << 5;
  CHECK(px(100, 100) == 31u << 5); CHECK(px(110, 100) == 0 && px(100, 110) == 0); CHECK(n == 55);                       // right and bottom edges are excluded
  send({0xa0000000, 200u << 16 | 200, 1u << 16 | 3, 0x22221111, 0x3333}); CHECK(px(200, 200) == 0x1111 && px(202, 200) == 0x3333);
  send({0xc0000000, 200u << 16 | 200, 1u << 16 | 3}); CHECK(g.read() == 0x22221111); CHECK((g.read() & 0xffff) == 0x3333);
  send({0xe6000001, 0x68ffffff, 210u << 16 | 210, 0xe6000002, 0x680000ff, 210u << 16 | 210}); CHECK(px(210, 210) == 0xffff);   // protected by the mask bit
  send({0xe6000000, 0x681f0000 | 0xffffff, 300, 0xe1000020, 0x6a0000ff, 300}); CHECK(px(300, 0) == 0x7fff);                    // additive blend saturates
}

static void system() {
  static Machine m; auto r = [&](u32 a) { return m.readBus(a, 4); }; auto w = [&](u32 a, u32 v, u32 size = 4) { m.writeBus(a, v, size); };
  auto wait = [&](u32 n) { m.cycles += n; m.boundary(0x80001000); };
  w(0x1f8010f0, 0x0fffffff); w(0x1f8010f4, 0x00c00000); w(0x1f801074, 8);
  w(0x1f8010e0, 0x100c); w(0x1f8010e4, 4); w(0x1f8010e8, 0x11000002); CHECK(r(0x100c) == 0x1008 && r(0x1004) == 0x1000 && r(0x1000) == 0xffffff);
  CHECK(r(0x1f8010e8) & 0x01000000); wait(100); CHECK(!(r(0x1f8010e8) & 0x01000000)); CHECK(r(0x1f801070) & 8); CHECK(r(0x1f8010f4) >> 31);
  w(0x1f801070, ~8u); CHECK(!(r(0x1f801070) & 8)); w(0x1f8010f4, 0x40c00000); CHECK(!(r(0x1f8010f4) >> 24));
  w(0x1f801128, 1000); w(0x1f801124, 0x0258); wait(7999); CHECK(r(0x1f801120) == 999); CHECK(!(r(0x1f801070) & 0x40)); wait(1); CHECK(r(0x1f801070) & 0x40); CHECK(r(0x1f801124) & 0x800);
  // A repeating timer keeps its period, also when time stops exactly on the target.
  for (u32 stride : {1u, 8u, 700u}) {
    w(0x1f801070, 0); w(0x1f801128, 1000); w(0x1f801124, 0x0258); u32 hits = 0;
    for (u32 done = 0; done < 1001 * 8 * 50 + 100; done += stride) { wait(stride); if (r(0x1f801070) & 0x40) { hits++; w(0x1f801070, ~0x40u); } }
    CHECK(hits == 50);
  }
  // Firmware ROM timing follows the values the firmware programs at power-on, then the ones it uses later.
  w(0x1f801010, 0x13243f); w(0x1f801020, 0x31125); CHECK(m.romCycles(1) == 7 && m.romCycles(2) == 13 && m.romCycles(4) == 25);
  w(0x1f801020, 0x132c); CHECK(m.romCycles(4) == 33);
  u32 before = m.frame; for (u32 i = 0; i < 33868800 / 100; i++) wait(100); CHECK(m.frame - before == 59 || m.frame - before == 60);
  CHECK(m.audio.size() / 2 > 44000 && m.audio.size() / 2 <= 44100);
  // Store into a page holding a verified block drops it.
  m.codePages[0x20] = 1; wr<u32>(m, 0x80002010, 1); CHECK(!m.codePages[0x20] && m.invalidations == 1);
}

static void card() {
  static Machine m; MemoryCard c; c.data.assign(0x20000, 0); m.serial.cards[0] = &c;
  auto wait = [&](u32 n) { m.cycles += n; m.boundary(0x80001000); };
  auto send = [&](u8 v) { m.writeBus(0x1f801040, v, 1); for (int i = 0; i < 40; i++) wait(50); return (u8)m.readBus(0x1f801040, 1); };
  auto select = [&] { m.writeBus(0x1f80104a, 0, 2); m.writeBus(0x1f80104e, 0x88, 2); m.writeBus(0x1f80104a, 0x1003, 2); };
  select(); m.serial.buttons[0] = 0xbff7; m.writeBus(0x1f801040, 1, 1); { bool seen = false, gone = false; for (int i = 0; i < 100; i++) { wait(20); bool on = m.readBus(0x1f801044, 2) & 0x80; seen |= on; gone = seen && !on; } CHECK(seen && gone && m.readBus(0x1f801044, 2) & 0x200); }   // a short pulse, while the interrupt stays
  m.readBus(0x1f801040, 1); CHECK(send(0x42) == 0x41); CHECK(send(0) == 0x5a); CHECK(send(0) == 0xf7); CHECK(send(0) == 0xbf);
  // The second port answers for itself, and not at all with nothing in it.
  auto second = [&] { m.writeBus(0x1f80104a, 0, 2); m.writeBus(0x1f80104a, 0x3013, 2); }; m.serial.buttons[1] = 0x7fef;
  second(); send(1); CHECK(!(m.readBus(0x1f801044, 2) & 0x200)); m.serial.connected[1] = true; second(); send(1); CHECK(m.readBus(0x1f801044, 2) & 0x200); CHECK(send(0x42) == 0x41); CHECK(send(0) == 0x5a); CHECK(send(0) == 0xef); CHECK(send(0) == 0x7f);
  // DualShock. Each exchange sends the bytes after the address and compares the answers.
  auto& pad = m.serial.pads[0]; m.serial.buttons[0] = 0xbff1; pad.sticks[0] = 1; pad.sticks[1] = 2; pad.sticks[2] = 3; pad.sticks[3] = 4;
  auto talk = [&](std::vector<u8> out, std::vector<u8> in) {
    select(); send(1); m.writeBus(0x1f80104a, 0x1013, 2); bool good = true; for (size_t i = 0; i < out.size(); i++) { const u8 v = send(out[i]); const bool more = m.readBus(0x1f801044, 2) & 0x200; m.writeBus(0x1f80104a, 0x1013, 2); if (v != in[i] || more != (i + 1 < out.size())) { good = false; printf("byte %zu: %02x, expected %02x, more %d\n", i, v, in[i], more); } }
    return good;
  };
  CHECK(talk({0x42, 0, 0, 0}, {0x41, 0x5a, 0xf7, 0xbf}));                                                      // digital: the sticks are no buttons
  CHECK(talk({0x42, 0, 0x40, 1}, {0x41, 0x5a, 0xf7, 0xbf}) && pad.small && !pad.large); CHECK(talk({0x42, 0, 0, 0}, {0x41, 0x5a, 0xf7, 0xbf}) && !pad.small);   // the older way, one motor
  pad.press(); CHECK(talk({0x42, 0, 0, 0, 0, 0, 0, 0}, {0x73, 0x5a, 0xf1, 0xbf, 1, 2, 3, 4})); pad.press();
  CHECK(talk({0x44}, {0x41}));                                                                                  // settings only after entering them
  CHECK(talk({0x43, 0, 1, 0}, {0x41, 0x5a, 0xf7, 0xbf}));
  CHECK(talk({0x42, 0, 0, 0, 0, 0, 0, 0}, {0xf3, 0x5a, 0xf1, 0xbf, 1, 2, 3, 4}));
  CHECK(talk({0x45, 0, 0, 0, 0, 0, 0, 0}, {0xf3, 0x5a, 1, 2, 0, 2, 1, 0})); CHECK(talk({0x44, 0, 1, 3, 0, 0, 0, 0}, {0xf3, 0x5a, 0, 0, 0, 0, 0, 0})); CHECK(talk({0x45, 0, 0, 0, 0, 0, 0, 0}, {0xf3, 0x5a, 1, 2, 1, 2, 1, 0}));
  CHECK(talk({0x46, 0, 0, 0, 0, 0, 0, 0}, {0xf3, 0x5a, 0, 0, 1, 2, 0, 10})); CHECK(talk({0x46, 0, 1, 0, 0, 0, 0, 0}, {0xf3, 0x5a, 0, 0, 1, 1, 1, 20})); CHECK(talk({0x47, 0, 0, 0, 0, 0, 0, 0}, {0xf3, 0x5a, 0, 0, 2, 0, 1, 0}));
  CHECK(talk({0x4c, 0, 0, 0, 0, 0, 0, 0}, {0xf3, 0x5a, 0, 0, 0, 4, 0, 0})); CHECK(talk({0x4c, 0, 1, 0, 0, 0, 0, 0}, {0xf3, 0x5a, 0, 0, 0, 7, 0, 0})); CHECK(talk({0x48, 0, 1, 0, 0, 0, 0, 0}, {0xf3, 0x5a, 0, 0, 0, 0, 1, 0}));
  CHECK(talk({0x4d, 0, 0, 1, 255, 255, 255, 255}, {0xf3, 0x5a, 255, 255, 255, 255, 255, 255})); CHECK(talk({0x4d, 0, 0, 1, 255, 255, 255, 255}, {0xf3, 0x5a, 0, 1, 255, 255, 255, 255}));
  CHECK(talk({0x43, 0, 0, 0, 0, 0, 0, 0}, {0xf3, 0x5a, 0, 0, 0, 0, 0, 0}));
  CHECK(talk({0x42, 0, 1, 0x90, 0, 0, 0, 0}, {0x73, 0x5a, 0xf1, 0xbf, 1, 2, 3, 4}) && pad.small == 1 && pad.large == 0x90);
  pad.press(); CHECK(pad.analog && pad.large);                                                                  // locked by the game
  for (int i = 0; i < 20; i++) { for (int n = 0; n < 2000; n++) wait(2000); CHECK(talk({0x42, 0, 1, 0x90, 0, 0, 0, 0}, {0x73, 0x5a, 0xf1, 0xbf, 1, 2, 3, 4})); }   // read often enough
  for (int n = 0; n < 43000; n++) wait(2000);                                                                  // and then left alone
  CHECK(!pad.analog && !pad.small && !pad.large); CHECK(talk({0x42, 0, 0x40, 1}, {0x41, 0x5a, 0xf7, 0xbf}) && !pad.small);
  pad.press(); CHECK(talk({0x42, 0, 0, 0, 0, 0, 0, 0}, {0x73, 0, 0xf1, 0xbf, 1, 2, 3, 4})); m.reset(); CHECK(pad.analog);     // the button after settings; the console's reset leaves the controller as it is
  pad.press(); pad.plain = true; pad.press(); CHECK(!pad.analog && talk({0x43}, {0x41})); pad.plain = false;
  select(); u8 sum = 0 ^ 5; for (u8 v : {0x81, 0x57, 0, 0, 0, 5}) send(v); for (u32 i = 0; i < 128; i++) { send((u8)i); sum ^= (u8)i; } send(sum); CHECK(send(0) == 0x5c); CHECK(send(0) == 0x5d); CHECK(send(0) == 'G');
  CHECK(c.writes == 1); CHECK(c.dirty && c.data[5 * 128 + 127] == 127 && c.data[4 * 128 + 127] == 0);
  select(); for (u8 v : {0x81, 0x52, 0, 0, 0, 5}) send(v); for (int i = 0; i < 4; i++) send(0); CHECK(send(0) == 0); CHECK(send(0) == 1);
}

struct Drive {
  Cdrom c;
  void wait(int n) { while (n-- > 0) c.advance(1000); }
  void out(u32 bank, u32 reg, u8 v) { c.write(0, (u8)bank); c.write(reg, v); }
  int kind() { c.write(0, 1); return c.read(3) & 7; }
  void clear() { out(1, 3, 7); }
  // Sends a command and returns its first status byte.
  u8 send(u8 command, std::vector<u8> parameters = {}) { for (u8 v : parameters) out(0, 2, v); out(0, 1, command); wait(50); CHECK(kind() == 3); u8 v = c.read(1); clear(); return v; }
  int complete() { int n = 0; while (!kind() && n < 100000) { wait(1); n++; } CHECK(kind() == 2); clear(); return n; }
};

static void drive() {
  Disc d; d.tracks.push_back({"", false, 0, 100, 0}); d.end = 100;
  { Drive a; CHECK(a.send(1) & 0x10); a.c.lid(&d); CHECK(a.send(1) & 0x10); CHECK(!(a.send(1) & 0x10));   // "was open" is reported once more
    a.send(6); a.c.lid(nullptr); CHECK(a.kind() == 5); a.clear(); CHECK(a.send(1) & 0x10); a.wait(2000); CHECK(a.kind() == 0); }
  // Init sent again while the first one is still running does not restart it.
  { Drive a; a.c.disc = &d; a.send(0x0a); int done = 0; for (int i = 0; i < 6 && !done; i++) { a.out(0, 1, 0x0a); a.wait(1000); done = a.kind() == 2; } CHECK(done); }
  // Changing the disc speed delays the next seek, an unchanged speed does not.
  { Drive a; a.c.disc = &d; a.send(0x0e, {0x80}); a.send(2, {0, 2, 0x20}); a.send(0x15); int first = a.complete();
    a.send(0x0e, {0x80}); a.send(2, {0, 2, 0x40}); a.send(0x15); int again = a.complete(); CHECK(first > 17000 && first < 21000); CHECK(again > 1500 && again < 3000); }
}

static void video() {
  static Machine m; auto r = [&](u32 a) { return m.readBus(a, 4); }; auto w = [&](u32 a, u32 v) { m.writeBus(a, v, 4); };
  auto wait = [&](u32 n) { for (u32 i = 0; i < n; i += 64) { m.cycles += 64; m.boundary(0x80001000); } };
  w(0x1f801824, 0x80000000); CHECK(r(0x1f801824) == 0x80040000); w(0x1f801824, 0x60000000);
  w(0x1f801820, 0x40000001); for (int i = 0; i < 32; i++) w(0x1f801820, 0x02020202);
  static const s16 base[8][8] = {{23170, 23170, 23170, 23170, 23170, 23170, 23170, 23170}, {32138, 27245, 18204, 6392, -6393, -18205, -27246, -32139}, {30273, 12539, -12540, -30274, -30274, -12540, 12539, 30273},
    {27245, -6393, -32139, -18205, 18204, 32138, 6392, -27246}, {23170, -23171, -23171, 23170, 23170, -23171, -23171, 23170}, {18204, -32139, 6392, 27245, -27246, -6393, 32138, -18205}, {12539, -30274, 30273, -12540, -12540, 30273, -30274, 12539}, {6392, -18205, 27245, -32139, 32138, -27246, 18204, -6393}};
  w(0x1f801820, 0x60000000); for (int i = 0; i < 32; i++) { u32 v; memcpy(&v, (const u8*)base + i * 4, 4); w(0x1f801820, v); } CHECK(!(r(0x1f801824) >> 29 & 1));
  // A flat 8-bit block: 100 * 2 / 8 = 25, unsigned 153.
  w(0x1f801820, 0x28000001); w(0x1f801820, 0xfe000000 | 1 << 10 | 100); wait(1000); for (int i = 0; i < 16; i++) CHECK(r(0x1f801820) == 0x99999999); CHECK(r(0x1f801824) >> 31); CHECK(!(r(0x1f801824) >> 29 & 1));
  // The first horizontal frequency is bright on the left and equal in all rows.
  w(0x1f801820, 0x2c000002); w(0x1f801820, 100u << 16 | 1 << 10); w(0x1f801820, 0xfe00fe00); wait(1000); u32 a = r(0x1f801820), b = r(0x1f801820); CHECK((s8)a > (s8)(a >> 24) && (s8)(a >> 24) > 0 && (s8)b < 0 && (s8)(b >> 24) < (s8)b); CHECK(r(0x1f801820) == a);
  w(0x1f801824, 0xe0000000);
  // Two colour macroblocks through both DMA channels: strong red, then its luma half on the right only.
  auto put = [&](u32 at, u16 v) { m.writeBus(0x80010000 + at * 2, v, 2); }; u32 n = 0;
  for (int k = 0; k < 2; k++) for (int c = 0; c < 6; c++) { put(n++, u16(1 << 10 | (c == 0 ? 200 : c == 1 ? 0 : k && !(c & 1) ? 0 : 200))); put(n++, 0xfe00); }
  while (n < 64) put(n++, 0xfe00);
  w(0x1f8010f0, 0x88); w(0x1f8010f4, 0x00830000); w(0x1f801074, 8); w(0x1f801820, 0x38000020);
  w(0x1f801080, 0x10000); w(0x1f801084, 1 << 16 | 32); w(0x1f801088, 0x01000201);
  w(0x1f801090, 0x20000); w(0x1f801094, 8 << 16 | 32); w(0x1f801098, 0x01000200); CHECK(r(0x1f801098) >> 24 & 1);
  wait(8000); CHECK(!(r(0x1f801098) >> 24 & 1)); CHECK(!(r(0x1f801088) >> 24 & 1)); CHECK((r(0x1f8010f4) >> 24 & 3) == 3); CHECK(r(0x1f801070) & 8);
  // Luma 50 and red difference 50: red 50 + 70, green 50 - 36, blue 50, all over 128.
  u32 red = u32(248 >> 3 | (142 >> 3) << 5 | (178 >> 3) << 10), dark = u32(198 >> 3 | (92 >> 3) << 5 | (128 >> 3) << 10);
  CHECK(r(0x80020000) == red * 0x10001); CHECK(r(0x800201fc) == red * 0x10001); CHECK(r(0x80020200) == dark * 0x10001); CHECK(r(0x80020210) == red * 0x10001);
}

// A disc with sectors of data, then of a film, for a drive that is faster than the console's.
static void hurry() {
  const auto path = std::filesystem::temp_directory_path() / "ps1-native-disc.bin", list = std::filesystem::temp_directory_path() / "ps1-native-disc.txt";
  { std::ofstream f(path, std::ios::binary), t(list); for (int n = 0; n < 200; n++) { char s[2352]{}; s[15] = 2; s[18] = n < 100 ? 8 : 0x48; s[24] = char(n); f.write(s, sizeof s); } t << "data 0 200 0 " << path.string() << "\n"; }
  {
    Disc d; std::string error; CHECK(d.load(list.string(), error)); constexpr int Turn = 33868800 / 150 / 1000;
    // Reads some sectors as a program does and returns the time between them. Slow programs take each one later.
    auto read = [&](s32 fast, u8 second, u8 frame, u8 mode, int late, bool film = false, u8 command = 6) {
      Drive a; a.c.disc = &d; a.c.fast = fast; a.c.film = film; a.send(0x0e, {mode}); a.wait(12000); a.send(2, {0, second, frame}); a.send(command); int time = 0, got = 0, last = -1; bool order = true;
      for (int n = 0; n < 400000 && got < 40; n++) { a.wait(1); if (got) time++; if (a.kind() != 1) continue; a.wait(late); time += got ? late : 0; a.c.read(1); a.clear(); a.out(0, 3, 0x80); int v = a.c.read(2); order &= last < 0 || v == last + 1; last = v; a.out(0, 3, 0); got++; }
      CHECK(got == 40 && order); return time / 39;
    };
    const int normal = read(1, 2, 0, 0x80, 0); CHECK(std::abs(normal - Turn) < 5);
    const int quick = read(8, 2, 0, 0x80, 0); CHECK(quick < Turn / 7 && quick > Turn / 10);
    CHECK(read(8, 2, 0, 0x80, 100) > 100 && read(8, 2, 0, 0x80, 100) < Turn);                                                    // waits for a slow program and loses nothing
    CHECK(read(8, 3, 0x30, 0x80, 0) == read(1, 3, 0x30, 0x80, 0) && read(8, 2, 0, 0xc0, 0) == normal && read(8, 2, 0, 0x80, 0, true) == normal && read(8, 2, 0, 0x80, 0, false, 0x1b) == normal);   // films and music keep their pace
  }
  std::filesystem::remove(path); std::filesystem::remove(list);
}

// Clear sound against the original for the same voice: it keeps high notes and the volume, drops the false ones, and nothing that programs can read changes.
static void sound() {
  auto play = [&](u32 period, u16 pitch, bool clear, std::vector<double>& heard, std::vector<u8>& ram, int volume = 0x1fff) {
    Spu s; s.clear = clear; auto w = [&](u32 r, u32 v) { s.write(r, (u16)v); }; w(0x1aa, 0xc000); w(0x180, 0x3fff); w(0x182, 0x3fff); w(0x1a6, 0x1000 / 8);
    for (u32 b = 0; b < 2; b++) { u8 block[16]{}; block[0] = 0; block[1] = b ? 3 : 4; for (u32 i = 0; i < 28; i++) { int v = int(std::lround(6 * std::sin(6.283185307 * (i + 0.5) / period))); block[2 + i / 2] |= u8((v & 15) << (i & 1) * 4); } for (int i = 0; i < 16; i += 2) s.push(u16(block[i] | block[i + 1] << 8)); }
    w(0, volume); w(2, volume); w(4, pitch); w(6, 0x1000 / 8); w(8, 0x000f); w(10, 0x1fc0); w(0x188, 1); s16 out[2]; u32 reads = 0; heard.clear();
    for (int i = 0; i < 6000; i++) { s.sample(0, 0, out); if (i >= 1088 && i < 1088 + 4704) heard.push_back(out[0]); reads = reads * 31 + s.read(12) + s.read(0x19c); } ram = s.ram; return reads;
  };
  auto level = [](const std::vector<double>& v, double f) { double a = 0, b = 0; for (size_t i = 0; i < v.size(); i++) { a += v[i] * std::cos(6.283185307 * f * double(i)); b += v[i] * std::sin(6.283185307 * f * double(i)); } return 2 * std::hypot(a, b) / double(v.size()); };
  std::vector<double> a, b; std::vector<u8> x, y;
  CHECK(play(28, 0x1000, false, a, x) == play(28, 0x1000, true, b, y) && x == y); const double low = level(a, 1. / 28), same = level(b, 1. / 28); CHECK(low > 1000 && same / low > 0.97 && same / low < 1.05);
  play(4, 0x0800, false, a, x); play(4, 0x0800, true, b, y); CHECK(x == y);
  CHECK(level(b, 1. / 8) > level(a, 1. / 8) * 1.15);                    // a high note is not dulled
  CHECK(level(b, 3. / 8) / level(b, 1. / 8) < 0.1);                     // and its mirror stays small
  play(28, 0x1000, true, b, y, 0x3fff); double most = 0; for (double v : b) most = std::max(most, std::abs(v)); CHECK(most <= 32767 && most > 5000);
}

// A faster processor takes less of the console's time for the same work.
static void processor() {
  static Machine m; static constexpr u32 words[1] = {0}; static const Block block{0x80001000, 100, words, [](Core& c) -> u32 { retire(c, 100); return 0x80001000; }};
  for (u32 speed : {100u, 150u, 400u}) { m.reset(); m.speed = speed; for (int i = 0; i < 300; i++) m.run(block); CHECK(m.cycles == 300 * 100 * CyclesPerInstruction * 100 / speed); CHECK(m.retired == 30000); }
  // A film keeps the console's own speed from its first block on: its program and the video decoder wait for each other.
  m.reset(); m.speed = 300; m.mdec.decoded++; for (int i = 0; i < 300; i++) m.run(block); CHECK(m.cycles == 300 * 100 * CyclesPerInstruction);
  m.speed = 100; m.reset();
}

int main() { geometry(); graphics(); system(); card(); drive(); hurry(); processor(); sound(); video(); printf(failures ? "%d checks failed\n" : "hardware checks passed\n", failures); return failures != 0; }

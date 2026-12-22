// Device checks with expectations worked out by hand from psx-spx. No firmware or disc needed.
#include "machine.h"
#include <cstdio>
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
  select(); m.serial.buttons[0] = 0xbff7; send(1); CHECK(send(0x42) == 0x41); CHECK(send(0) == 0x5a); CHECK(send(0) == 0xf7); CHECK(send(0) == 0xbf);
  select(); u8 sum = 0 ^ 5; for (u8 v : {0x81, 0x57, 0, 0, 0, 5}) send(v); for (u32 i = 0; i < 128; i++) { send((u8)i); sum ^= (u8)i; } send(sum); CHECK(send(0) == 0x5c); CHECK(send(0) == 0x5d); CHECK(send(0) == 'G');
  CHECK(c.dirty && c.data[5 * 128 + 127] == 127 && c.data[4 * 128 + 127] == 0);
  select(); for (u8 v : {0x81, 0x52, 0, 0, 0, 5}) send(v); for (int i = 0; i < 4; i++) send(0); CHECK(send(0) == 0); CHECK(send(0) == 1);
}

int main() { geometry(); graphics(); system(); card(); printf(failures ? "%d checks failed\n" : "hardware checks passed\n", failures); return failures != 0; }

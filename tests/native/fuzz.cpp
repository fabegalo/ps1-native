#include "control.h"
#include <cstdio>
#include <cstdlib>
extern const Block tests[]; extern const u32 testCount;
static u64 state;
static u32 rnd() { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return (u32)(state >> 16); }
static u32 value() { static const u32 edge[] = {0, 1, ~0u, 0x80000000u, 0x7fffffffu, 0xffff8000u, 0x80020001u, 0x80020002u}; return rnd() & 1 ? edge[rnd() & 7] : rnd(); }
int main(int, char** v) {
  state = strtoull(v[1], nullptr, 10) * 0x9E3779B97F4A7C15ull + 1; static Machine a; static Control k; Machine& b = k.m; u32 bad = 0, exceptions = 0, first = 0; u64 total = 0; constexpr u32 Rounds = 24;
  for (u32 i = 0; i < testCount; i++) for (u32 round = 0; round < Rounds; round++) {
    // Device registers stay out of reach: random bases that hit them would only test the shared bus.
    for (u32 n = 1; n < 32; n++) { u32 x; do x = value(); while ((x + 0x8000 & 0x1fffffff) >= 0x1f7f0000 && (x & 0x1fffffff) < 0x1f820000); a.r[n] = x; }
    a.r[7] = 0x80020000 + (rnd() & 0x7fc); a.hi = value(); a.lo = value(); a.epc = value(); a.badVaddr = a.cause = 0; a.sr = 0x40400000 | (rnd() & 0x3f); a.retired = a.cycles = 0; a.segment = (0xa0008000u << (rnd() % 3) * 8) & 0xe0000000;
    a.loadReg = rnd() & 3 ? 0 : rnd() & 31; a.loadValue = value(); for (u32 n = 0; n < 32; n++) { a.cop0[n] = 0; a.gte.writeData(n, value()); a.gte.writeControl(n, value()); }
    for (u32 x = 0; x < 0x1000; x += 4) { u32 q = rnd(); memcpy(a.ram + 0x20000 + x, &q, 4); }
    memcpy(a.ram + 0x30000, tests[i].words, tests[i].count * 4); memcpy(b.ram, a.ram, 0x40000);
    u8 *ram = b.ram, *pages = b.codePages; static_cast<Core&>(b) = a; b.ram = ram; b.codePages = pages; b.gte = a.gte; b.scratch = a.scratch; k.pc = tests[i].pc | a.segment; k.npc = k.pc + 4; k.slot = false;
    u32 next = tests[i].run(a); while (b.retired < a.retired) k.step(); total += a.retired; exceptions += (a.cause & 0x7c) != 0;
    bool same = next == k.pc && !memcmp(a.r, b.r, sizeof a.r) && a.hi == b.hi && a.lo == b.lo && a.sr == b.sr && a.cause == b.cause && a.epc == b.epc && a.badVaddr == b.badVaddr && a.loadReg == b.loadReg &&
                (!a.loadReg || a.loadValue == b.loadValue) && !memcmp(&a.gte, &b.gte, sizeof a.gte) && !memcmp(a.ram, b.ram, RamSize) && a.scratch == b.scratch;
    if (!same) { if (!bad++) first = i; memcpy(b.ram, a.ram, RamSize); }
  }
  printf("%u blocks, %u cases, %llu instructions, %u exceptions, %u mismatches", testCount, testCount * Rounds, (unsigned long long)total, exceptions, bad);
  if (bad) { printf("; first block:"); for (u32 n = 0; n < tests[first].count; n++) printf(" %08x", tests[first].words[n]); }
  puts(""); return bad != 0;
}

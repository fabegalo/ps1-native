// Runs prepared native code and the independent control side by side on two separate consoles.
#include "control.h"
#include "session.h"
#include <cstdio>
int main(int argc, char** argv) {
  Options o; std::string error; Script script; Content ca, cb; static Machine a; static Control k; Machine& b = k.m;
  if (!parse(argc, argv, o, error) || !script.parse(o.get("press"), error) || !ca.attach(a, o, error) || !cb.attach(b, o, error)) { fprintf(stderr, "%s\n", error.c_str()); return 2; }
  u32 frames = (u32)std::stoul(o.get("frames", "60")); u64 blocks = 0;
  auto differs = [&](const char* what) { printf("diverged: %s, native pc %08x control pc %08x frame %u instruction %llu\n", what, a.pc, k.pc, a.frame, (unsigned long long)a.retired); for (int i = 0; i < 32; i++) if (a.r[i] != b.r[i]) printf(" r%d %08x %08x\n", i, a.r[i], b.r[i]); return 5; };
  while (a.frame < frames) {
    script.press(a.serial, a.frame); script.press(b.serial, a.frame); const Block* block;
    if (a.dispatch(block) != Machine::Stop::Frame) { printf("missing %08x frame %u\n", a.pc, a.frame); return 3; }
    u32 next = a.run(*block); u64 cycles = b.cycles; while (b.retired < a.retired) k.step();
    b.cycles = cycles + (a.cycles - cycles);
    if (next != k.pc) return a.pc = next, differs("branch");
    u32 na = a.boundary(next), nb = b.boundary(k.pc); if (na != nb) return differs("interrupt"); a.pc = na;
    if (nb != k.pc) { k.pc = nb; k.npc = nb + 4; k.slot = false; }
    if (memcmp(a.r, b.r, sizeof a.r) || a.hi != b.hi || a.lo != b.lo || a.sr != b.sr || a.cause != b.cause || a.epc != b.epc || a.badVaddr != b.badVaddr || a.loadReg != b.loadReg || (a.loadReg && a.loadValue != b.loadValue)) return differs("registers");
    if (memcmp(a.gte.d, b.gte.d, sizeof a.gte.d) || memcmp(a.gte.c, b.gte.c, sizeof a.gte.c)) return differs("geometry registers");
    if (!(++blocks & 0x3ffff) && (memcmp(a.ram, b.ram, RamSize) || a.scratch != b.scratch)) return differs("memory");
  }
  if (memcmp(a.ram, b.ram, RamSize) || a.scratch != b.scratch) return differs("memory");
  if (a.gpu.vram != b.gpu.vram) return differs("video memory");
  if (a.spu.ram != b.spu.ram || a.audio != b.audio) return differs("sound");
  printf("lockstep: %u frames, %llu instructions, %llu blocks, no divergence\n", a.frame, (unsigned long long)a.retired, (unsigned long long)blocks); return 0;
}

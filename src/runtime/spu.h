#pragma once
#include "guest.h"
#include <cstring>
#include <vector>

struct Spu {
  std::vector<u8> ram = std::vector<u8>(0x80000);
  bool irqLine = false;
  bool clear = false;                   // what is heard is mixed again with a better filter and no hard limit; all that programs can read stays the original's
  u16 read(u32 reg) const;
  void write(u32 reg, u16 value);
  void push(u16 value);                 // manual or DMA transfer
  u16 pull();
  void sample(s32 cdLeft, s32 cdRight, s16 out[2]);

private:
  struct Envelope { u32 rate = 0; bool down = false, exponential = false, hold = false; };
  struct Sweep { s32 level = 0; Envelope e; bool active = false, negative = false; };
  enum Phase : u8 { Off, Attack, Decay, Sustain, Release };
  struct Voice {
    u32 address = 0, repeat = 0, counter = 0; bool decoded = false, keepRepeat = false; u8 flags = 0, delay = 0;
    s16 history[2]{}, previous[7]{}, samples[28]{};
    Phase phase = Off; s32 volume = 0, target = 0, last = 0; Envelope envelope; Sweep pan[2];
  };
  Voice voices[24]; Sweep master[2];
  u16 regs[0x200]{};
  u32 keyOn = 0, keyOff = 0, ended = 0, transfer = 0, capture = 0, clock = 0;
  s32 noise = 0; u32 noiseCount = 0;
  s16 down[2][128]{}, up[2][64]{}; u32 resample = 0, reverbAt = 0;

  u16 half(u32 a) const { u16 v; memcpy(&v, &ram[a & 0x7fffe], 2); return v; }
  void put(u32 a, u16 v) { memcpy(&ram[a & 0x7fffe], &v, 2); }
  void touch(u32 a) { if ((regs[0xd5] & 0x8040) == 0x8040 && (a & 0x7fff8) == u32(regs[0xd2]) * 8) irqLine = true; }
  s32 step(const Envelope&, s32 level, bool down, bool& due) const;
  void setSweep(Sweep&, u16 value);
  void tick(Sweep&);
  void enter(u32 n, Phase);
  void decode(u32 n);
  void voice(u32 n, s32 modulation, s32 out[2], float fine[2]);
  float exact(const Voice&, u32 pitch) const;
  void reverb(s16 left, s16 right, s32 out[2]);
  void reverbCore();
};

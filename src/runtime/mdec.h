#pragma once
#include "guest.h"
#include <stddef.h>
#include <deque>
#include <vector>

// The video decoder: compressed macroblocks in, pixels out.
struct Mdec {
  bool inEnabled = false, outEnabled = false;
  void write(u32 word);                 // a command or its parameters
  void control(u32 value);
  u32 read();                           // one 8x8 block after another
  u32 dma();                            // rows of the whole macroblock
  u32 status() const;
  bool wants() const { return left && (idle() || in.size() - inAt < 64); }
  u32 ready() const { return u32(out.size() - outAt); }
  bool advance(u32 cycles);             // true when a macroblock becomes available
  u64 decoded = 0;                      // blocks so far, for the host
  u32 next() const { return busy > 0 ? u32(busy) : ~0u; }
private:
  u32 command = 0, left = 0; u16 rest = 0; bool active = false; s32 busy = 0;
  std::vector<u16> in; size_t inAt = 0; std::vector<u32> out, made; size_t outAt = 0; std::deque<u32> later;
  u8 quant[2][64]{}; s16 scale[64]{};
  bool idle() const { return busy <= 0 && !ready(); }
  void start(u32 word);
  void finish();
  void pump();
  bool block(size_t& at, const u8* table, s32* pixels) const;
  bool macroblock();
};

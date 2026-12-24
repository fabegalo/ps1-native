// The only header translated code sees. Keep it small: it is parsed by every generated file.
#pragma once
#include <stdint.h>                     // from the compiler itself: preparing needs no system headers or libraries
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
using s8 = int8_t; using s16 = int16_t; using s32 = int32_t; using s64 = int64_t;

struct Core;
using BlockFn = u32 (*)(Core&);
// A block belongs to a physical address and runs in any of the segments that show it.
struct Block { u32 pc, count; const u32* words; BlockFn run; };

constexpr u32 CyclesPerInstruction = 2;
constexpr u32 RamSize = 0x200000, RomSize = 0x80000;

// A prepared module imports nothing from the host: everything slow goes through this table.
struct Services {
  u32 (*read)(Core&, u32 address, u32 size);
  void (*write)(Core&, u32 address, u32 value, u32 size);
  void (*invalidate)(Core&, u32 page);
  u32 (*raise)(Core&, u32 code, u32 epc, bool delaySlot);
  u32 (*raiseAddress)(Core&, u32 code, u32 epc, bool delaySlot, u32 address);
  u32 (*readCop0)(Core&, u32 index);
  void (*writeCop0)(Core&, u32 index, u32 value);
  u32 (*readGte)(Core&, u32 index);      // 0-31 data, 32-63 control
  void (*writeGte)(Core&, u32 index, u32 value);
  void (*runGte)(Core&, u32 command);
};

struct Core {
  u32 r[32]{}, hi = 0, lo = 0;
  u32 loadReg = 0, loadValue = 0;       // load whose delay slot is in the next block
  u32 sr = 0x00400000, cause = 0, epc = 0, badVaddr = 0, cop0[32]{};
  u64 cycles = 0, retired = 0;
  u8* ram = nullptr;
  u8* codePages = nullptr;              // 256-byte pages holding verified native blocks
  const Services* host = nullptr;
  u32 segment = 0;                      // top three address bits of the running block
};

constexpr u32 ModuleAbi = 2;
struct Module { u32 abi, coreSize; const Block* const* groups; const u32* sizes; u32 count; };

template<class T> inline u32 rd(Core& c, u32 a) {
  u32 p = a & 0x1fffffff;
  if (p < 0x800000) [[likely]] { T v; __builtin_memcpy(&v, c.ram + (p & (RamSize - 1)), sizeof v); return v; }
  return c.host->read(c, a, sizeof(T));
}
template<class T> inline void wr(Core& c, u32 a, u32 value) {
  u32 p = a & 0x1fffffff;
  if (p < 0x800000 && !(c.sr & 0x10000)) [[likely]] {
    p &= RamSize - 1;
    if (c.codePages[p >> 8]) [[unlikely]] c.host->invalidate(c, p >> 8);
    T v = (T)value; __builtin_memcpy(c.ram + p, &v, sizeof v); return;
  }
  c.host->write(c, a, value, sizeof(T));
}
inline void returnFromException(Core& c) { c.sr = (c.sr & ~15u) | (c.sr >> 2 & 15); }
inline void retire(Core& c, u32 n) { c.retired += n; c.cycles += n * CyclesPerInstruction; }

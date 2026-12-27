#pragma once
#include "devices.h"
#include "gpu.h"
#include "gte.h"
#include "guest.h"
#include "mdec.h"
#include "spu.h"
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct Machine : Core {
  enum class Stop { Frame, Missing, Unsupported };
  Gte gte; Gpu gpu; Mdec mdec; Spu spu; Cdrom cdrom; Serial serial;
  u32 pc = 0xbfc00000, frame = 0;
  u32 speed = 100;                      // of the processor, in percent; the devices keep the console's time
  std::vector<s16> audio;               // interleaved stereo at 44.1 kHz, drained by the host
  std::string* tty = nullptr;           // observes the firmware console output, never changes it
  std::string unsupported;
  u64 unmapped = 0, blocks = 0, invalidations = 0; u32 firstUnmapped = 0;

  Machine();
  Machine(const Machine&) = delete;
  bool loadFirmware(const std::string& path);
  bool addModule(const Module&);
  Stop runFrame();                      // until the next vertical blank
  Stop dispatch(const Block*& block);   // finds the native block at pc
  u32 run(const Block&);                // one block and the bus time it takes
  u32 romWait = 0;                      // ROM data reads of the running block
  u32 romCycles(u32 size) const;        // one read of the firmware ROM
  u32 boundary(u32 next);               // devices and interrupts between blocks
  void reset();

  u32 readBus(u32 address, u32 size);
  void writeBus(u32 address, u32 value, u32 size);
  void invalidate(u32 page);
  u32 raiseException(u32 code, u32 epc, bool delaySlot);
  u32 pending() const { return istat & imask; }
  const std::vector<u8>& firmware() const { return rom; }
  std::vector<u8> scratch = std::vector<u8>(1024);

private:
  struct Timer { u32 count = 0, target = 0, mode = 0; bool fired = false, waiting = false; u32 part = 0; };
  std::vector<u8> memory, rom, pages; std::vector<const Block*> table;
  std::unordered_map<u32, std::vector<const Block*>> index;
  Timer timers[3]; u32 istat = 0, imask = 0, control[16]{}, cacheControl = 0;
  u32 dma[7][3]{}, dpcr = 0x07654321, dicr = 0; u64 dmaDone[7]{}; u32 videoLeft[2]{};   // words the two video decoder channels still have to move
  u64 synced = 0, nextEvent = 0, linePhase = 0; u32 line = 0, samplePhase = 0, spare = 0, films = 0; u64 decoded = 0; bool vblank = false, odd = false, spuLine = false, gpuLine = false;

  void irq(u32 n) { istat |= 1u << n; }
  void sync();
  void schedule();
  void nextLine();
  void tick(u32 n, u32 ticks);
  void startDma(u32 channel);
  void finishDma(u32 channel);
  void moveVideo();
  void pollDma(bool before);
  u32 readRegister(u32 p, u32 size);
  void writeRegister(u32 p, u32 value, u32 size);
  u32 ramWord(u32 a) const { u32 v; memcpy(&v, &memory[a & 0x1ffffc], 4); return v; }
  void setRamWord(u32 a, u32 v) { a &= 0x1ffffc; if (pages[a >> 8]) invalidate(a >> 8); memcpy(&memory[a], &v, 4); }
};

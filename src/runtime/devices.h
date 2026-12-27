#pragma once
#include "guest.h"
#include <algorithm>
#include <deque>
#include <fstream>
#include <string>
#include <vector>

struct Track { std::string path; bool audio; u32 first, sectors; u64 offset; };   // first: LBA of index 1

struct Disc {
  std::vector<Track> tracks; u32 end = 0;
  bool load(const std::string& manifest, std::string& error);
  bool sector(u32 lba, u8 out[2352]);
  const Track* at(u32 lba) const;
  char region();                                                                  // 'A', 'E', 'I' or 0
private:
  std::vector<std::ifstream> files;
};

struct Cdrom {
  Disc* disc = nullptr; std::string* trace = nullptr; bool irqEdge = false;
  s32 fast = 1; bool film = false, busy = false;   // times faster than the console's drive, for data only; film: the video decoder is working, so the disc keeps its pace; busy: the program is still answering an interrupt
  u8 read(u32 reg);
  void write(u32 reg, u8 value);
  u32 dma();
  void lid(Disc* inside);                          // null opens the lid, a disc closes it with that disc inside
  void advance(u32 cycles);
  void audio(s32& left, s32& right);
private:
  u8 index = 0, enable = 0, flag = 0, command = 0, mode = 0x20, filterFile = 0, filterChannel = 0, response[16]{}, volume[4]{0x80, 0, 0x80, 0}, latch[4]{0x80, 0, 0x80, 0};
  std::deque<u8> params; u32 responseAt = 0, responseSize = 0;
  struct Reply { u8 kind; std::vector<u8> bytes; }; std::deque<Reply> waiting;
  s32 commandTimer = 0, secondTimer = 0, sectorTimer = 0, spinTimer = 0; u8 second = 0;
  bool motor = true, reading = false, playing = false, seeking = false, muted = false, error = false, idError = false, haveHeader = false, opened = false, live = false, stream = false;   // live: the last sector belongs to a film or music; stream: read with ReadS, which programs use for what has to arrive at the disc's own pace
  u32 target = 0, position = 0; bool targetSet = false; u8 raw[2352]{}, buffer[2352]{}; u32 bufferAt = 0, bufferEnd = 0, readySize = 0, readyFrom = 0; bool bufferReady = false;
  u8 header[8]{}; std::deque<s16> samples;          // 44.1 kHz stereo, played by the sound chip
  struct Xa { bool locked = false, silent = false; u8 file = 0, channel = 0; s32 last[2][2]{}; s16 ring[2][32]{}; u32 at = 0, phase = 6; } xa;
  void xaSector(const u8* sector);
  u8 status() const { return u8(error | motor << 1 | idError << 3 | (!disc || opened ? 0x10 : 0) | (reading && !playing && !seeking) << 5 | seeking << 6 | (playing && !seeking) << 7); }
  void reply(u8 kind, std::vector<u8> bytes);
  void deliver();
  void refresh(bool before);
  void execute();
  void finish();
  void start(bool play);
  bool hurry() const { return fast > 1 && !film && !playing && !live && !stream && !(mode & 0x40); }
  s32 seek();                                      // moves to the pending target and returns how long that takes
  void nextSector();
};

struct MemoryCard {
  std::vector<u8> data; bool dirty = false; u8 flags = 8; u32 writes = 0;
  u8 exchange(u32 step, u8 in, bool& ack);
private:
  u8 op = 0, checksum = 0, pending[128]{}; bool good = false; u32 sector = 0;
};

// The DualShock, or the first controller of the console, which has only buttons.
struct Controller {
  bool plain = false, analog = false;              // analog: the light is on and the sticks are read
  u8 sticks[4] = {0x80, 0x80, 0x80, 0x80};         // right x, right y, left x, left y
  u8 small = 0, large = 0;                         // the motors: on or off, and how fast
  u32 shaken = 0;                                  // times that a motor started
  void press();                                    // the Analog button
  void select() { if (watched) watch = Watch; }
  void advance(u32 cycles) { if (watch > 0 && (watch -= (s32)cycles) <= 0) { off(); unlocked = true; } }
  void off() { Controller c; c.plain = plain; c.shaken = shaken; std::copy_n(sticks, 4, c.sticks); *this = c; }
  u8 exchange(u32 step, u8 in, u16 buttons, bool& ack);
private:
  static constexpr s32 Watch = 33868800 / 2 * 5;   // once configured, it turns itself off after 2.5 seconds without being read
  bool config = false, unlocked = false, locked = false, watched = false; s32 watch = 0;   // unlocked: the motors follow the map; locked: the button does nothing
  u8 command = 0, ready = 0x5a, first = 0, map[6] = {255, 255, 255, 255, 255, 255}, reply[6]{}; u32 size = 0;
  void motor(u8 newSmall, u8 newLarge) { shaken += (newSmall && !small) || (newLarge && !large); small = newSmall; large = newLarge; }
};

struct Serial {
  u16 buttons[2] = {0xffff, 0xffff}; bool connected[2] = {true, false}; Controller pads[2]; MemoryCard* cards[2] = {};
  bool irqEdge = false;
  u32 read(u32 reg);
  void write(u32 reg, u32 value);
  void advance(u32 cycles);
  u32 next() const { return transferTimer > 0 ? transferTimer : ackTimer > 0 ? ackTimer : ackPulse > 0 ? ackPulse : ~0u; }
private:
  u16 mode = 0, control = 0, baud = 0x88; u8 tx = 0, rx = 0xff, device = 0; bool full = false, irq = false, ack = false; u32 step = 0; s32 transferTimer = 0, ackTimer = 0, ackPulse = 0;   // the device pulls the acknowledge line only briefly
  u8 exchange(u8 in, bool& more);
};

#include "machine.h"
#include <algorithm>
#include <fstream>

namespace {
Machine& M(Core& c) { return static_cast<Machine&>(c); }
const Services Table = {
  [](Core& c, u32 a, u32 s) { if ((a & 0x1ff80000) == 0x1fc00000) M(c).romWait += M(c).romCycles(s); return M(c).readBus(a, s); },
  [](Core& c, u32 a, u32 v, u32 s) { M(c).writeBus(a, v, s); },
  [](Core& c, u32 p) { M(c).invalidate(p); },
  [](Core& c, u32 code, u32 epc, bool slot) { return M(c).raiseException(code, epc, slot); },
  [](Core& c, u32 code, u32 epc, bool slot, u32 a) { c.badVaddr = a; return M(c).raiseException(code, epc, slot); },
  [](Core& c, u32 n) -> u32 {
    switch (n) {
    case 8: return c.badVaddr;
    case 12: return c.sr;
    case 13: return c.cause | (M(c).pending() ? 0x400 : 0);
    case 14: return c.epc;
    case 15: return 2;
    default: return c.cop0[n];
    }
  },
  [](Core& c, u32 n, u32 v) { if (n == 12) c.sr = v; else if (n == 13) c.cause = (c.cause & ~0x300u) | (v & 0x300); else c.cop0[n] = v; },
  [](Core& c, u32 n) { return n < 32 ? M(c).gte.readData(n) : M(c).gte.readControl(n - 32); },
  [](Core& c, u32 n, u32 v) { if (n < 32) M(c).gte.writeData(n, v); else M(c).gte.writeControl(n - 32, v); },
  [](Core& c, u32 w) { M(c).gte.run(w); },
};
constexpr u64 CpuClock = 33868800;
constexpr u32 SampleCycles = 768;
struct Video { u64 clock; u32 dots, lines; };
constexpr Video Ntsc{53693175, 3413, 263}, Pal{53203425, 3406, 314};
}  // namespace

Machine::Machine() : memory(RamSize), rom(RomSize), pages(RamSize >> 8), table(RamSize / 4 + RomSize / 4) {
  ram = memory.data(); codePages = pages.data(); host = &Table;
}

bool Machine::loadFirmware(const std::string& path) {
  std::ifstream f(path, std::ios::binary); f.read((char*)rom.data(), RomSize);
  return f.gcount() == RomSize && f.peek() == EOF;
}

bool Machine::addModule(const Module& m) {
  if (m.abi != ModuleAbi || m.coreSize != sizeof(Core)) return false;
  for (u32 g = 0; g < m.count; g++) for (u32 i = 0; i < m.sizes[g]; i++) index[m.groups[g][i].pc].push_back(&m.groups[g][i]);
  return true;
}

void Machine::reset() {
  static_cast<Core&>(*this) = Core{}; ram = memory.data(); codePages = pages.data(); host = &Table;
  std::fill(memory.begin(), memory.end(), 0); std::fill(scratch.begin(), scratch.end(), 0); std::fill(pages.begin(), pages.end(), 0); std::fill(table.begin(), table.end(), nullptr);
  const bool clear = spu.clear; gte = {}; gpu = {}; mdec = {}; spu = {}; spu.clear = clear; videoLeft[0] = videoLeft[1] = 0; Disc* disc = cdrom.disc; std::string* trace = cdrom.trace; const s32 fast = cdrom.fast; cdrom = {}; cdrom.disc = disc; cdrom.trace = trace; cdrom.fast = fast;
  Serial fresh; for (int i = 0; i < 2; i++) { fresh.cards[i] = serial.cards[i]; fresh.connected[i] = serial.connected[i]; fresh.pads[i] = serial.pads[i]; } serial = fresh;
  for (auto& t : timers) t = {};
  memset(control, 0, sizeof control); memset(dma, 0, sizeof dma); memset(dmaDone, 0, sizeof dmaDone);
  istat = imask = cacheControl = dicr = line = samplePhase = romWait = spare = films = 0; decoded = mdec.decoded; dpcr = 0x07654321; synced = nextEvent = linePhase = 0; vblank = odd = spuLine = gpuLine = false;
  pc = 0xbfc00000; audio.clear();
}

void Machine::invalidate(u32 page) {
  invalidations++; pages[page] = 0;
  // A block starting in the previous page may extend into this one.
  auto first = table.begin() + ((page ? page - 1 : 0) << 6), last = table.begin() + ((page + 1) << 6); std::fill(first, last, nullptr);
}

u32 Machine::raiseException(u32 code, u32 where, bool delaySlot) {
  if (loadReg) { r[loadReg] = loadValue; loadReg = 0; }
  sr = (sr & ~0x3fu) | (sr & 15) << 2;
  cause = (cause & ~0xc000007cu) | code << 2 | (delaySlot ? 0x80000000u : 0); epc = where;
  return sr & 0x400000 ? 0xbfc00180 : 0x80000080;
}

Machine::Stop Machine::dispatch(const Block*& block) {
  u32 p = pc & 0x1fffffff, slot; const u8* bytes;
  if (p < RamSize) { slot = p >> 2; bytes = &memory[p]; }
  else if (p >= 0x1fc00000 && p < 0x1fc00000 + RomSize) { slot = (RamSize + p - 0x1fc00000) >> 2; bytes = &rom[p - 0x1fc00000]; }
  else return Stop::Missing;
  if (pc & 3) return Stop::Missing;
  segment = pc & 0xe0000000; block = table[slot];
  if (block) [[likely]] return Stop::Frame;
  auto found = index.find(p); if (found == index.end()) return Stop::Missing;
  u32 room = p < RamSize ? RamSize - p : 0x1fc00000 + RomSize - p;
  for (const Block* b : found->second) if (b->count * 4 <= room && !memcmp(bytes, b->words, b->count * 4)) {
    if (p < RamSize) { pages[p >> 8] = 1; pages[(p + b->count * 4 - 1) >> 8] = 1; }
    table[slot] = block = b; return Stop::Frame;
  }
  return Stop::Missing;
}

Machine::Stop Machine::runFrame() {
  for (u32 current = frame; frame == current;) {
    const Block* b; if (dispatch(b) != Stop::Frame) return Stop::Missing;
    if (tty) { u32 p = pc & 0x1fffffff; if ((p == 0xa0 && r[9] == 0x3c) || (p == 0xb0 && r[9] == 0x3d)) tty->push_back((char)r[4]); }
    pc = boundary(run(*b)); blocks++;
    if (!unsupported.empty()) [[unlikely]] return Stop::Unsupported;
  }
  return Stop::Frame;
}

// psx-spx "Memory Control": the ROM has an 8-bit bus, so a word takes four accesses.
u32 Machine::romCycles(u32 size) const {
  u32 mode = control[4], common = control[8], first = 0, next = 0, least = 0;
  if (mode & 0x100) { first += (common & 15) - 1; next += (common & 15) - 1; }
  if (mode & 0x400) { first += common >> 8 & 15; next += common >> 8 & 15; }
  if (mode & 0x800) least = common >> 12 & 15;
  if (s32(first) < 6) first++;
  first = std::max(first + (mode >> 4 & 15) + 2, least + 6); next = std::max(next + (mode >> 4 & 15) + 2, least + 2);
  return first + next * ((mode & 0x1000 ? (size + 1) / 2 : size) - 1);
}

u32 Machine::run(const Block& b) {
  u64 before = retired, start = cycles; u32 next = b.run(*this);
  if (speed != 100 && !films && mdec.decoded == decoded) [[unlikely]] { const u64 parts = (cycles - start) * 100 + spare; cycles = start + parts / speed; spare = u32(parts % speed); }
  // Firmware code in the uncached segment waits for the ROM on every instruction.
  if (b.pc >= 0x1fc00000 && segment == 0xa0000000) cycles += (retired - before) * (romCycles(4) - CyclesPerInstruction);
  cycles += romWait; romWait = 0; return next;
}

u32 Machine::boundary(u32 next) {
  if (cycles >= nextEvent) { sync(); schedule(); }
  u32 lines = (pending() ? 0x400 : 0) | (cause & 0x300);
  // The hardware runs a GTE command even when interrupted on it, so take the interrupt afterwards.
  if ((sr & 1) && (sr & lines & 0x700)) { u32 w = next & 3 ? 0 : rd<u32>(*this, next); if (w >> 25 != 0x25) return raiseException(0, next, false); }
  return next;
}

// --- time

void Machine::tick(u32 n, u32 ticks) {
  Timer& t = timers[n]; if (t.waiting) return;
  while (ticks) {
    // The end value lasts one tick, possibly left over from the previous call, before the count restarts.
    if (t.count >= 0xffff || (t.mode & 8 && t.target && t.count == t.target)) { t.count = 0; ticks--; continue; }
    u32 step = std::min(ticks, (t.target > t.count ? t.target : 0xffffu) - t.count); bool hit = false;
    t.count += step; ticks -= step;
    if (t.count == t.target) { t.mode |= 0x800; hit |= bool(t.mode & 0x10); }
    if (t.count >= 0xffff) { t.mode |= 0x1000; hit |= bool(t.mode & 0x20); }
    if (hit && (t.mode & 0x40 || !t.fired)) {
      t.fired = true;
      if (t.mode & 0x80) { t.mode ^= 0x400; if (!(t.mode & 0x400)) irq(4 + n); } else irq(4 + n);
    }
  }
}

void Machine::nextLine() {
  const Video& v = gpu.pal ? Pal : Ntsc; u32 y1 = std::min(gpu.firstLine(), v.lines - 1), y2 = std::min(gpu.lastLine(), v.lines - 1);
  if (++line >= v.lines) line = 0;
  Timer& t0 = timers[0]; if (t0.mode & 1) { u32 m = t0.mode >> 1 & 3; if (m == 1 || m == 2) t0.count = 0; if (m == 3) t0.waiting = false; }
  if (timers[1].mode & 0x100) tick(1, 1);
  bool now = line < y1 || line >= y2;
  if (now == vblank) return;
  vblank = now; Timer& t1 = timers[1]; u32 m = t1.mode >> 1 & 3;
  if (t1.mode & 1) { if (now && (m == 1 || m == 2)) t1.count = 0; if (m == 0) t1.waiting = now; if (m == 2) t1.waiting = !now; if (m == 3 && now) t1.waiting = false; }
  if (now) { films = mdec.decoded != decoded ? 30 : films ? films - 1 : 0; decoded = mdec.decoded; cdrom.film = films; frame++; irq(0); odd = !odd; gpu.field(odd); }
}

void Machine::sync() {
  while (synced < cycles) {
    const Video& v = gpu.pal ? Pal : Ntsc; const u64 span = u64(v.dots) * CpuClock;
    u32 d = (u32)std::min<u64>({cycles - synced, SampleCycles - samplePhase, (span - linePhase + v.clock - 1) / v.clock}); synced += d;
    for (u32 n = 0; n < 3; n++) {
      Timer& t = timers[n]; u32 source = t.mode >> 8 & 3;
      if (n == 2) { if (t.mode & 1 && ((t.mode >> 1 & 3) == 0 || (t.mode >> 1 & 3) == 3)) continue; if (source & 2) { t.part += d; tick(2, t.part >> 3); t.part &= 7; } else tick(2, d); }
      else if (!(source & 1)) tick(n, d);
      else if (n == 0) { u32 dot = gpu.dotClock() * 7; t.part += d * 11; tick(0, t.part / dot); t.part %= dot; }
    }
    cdrom.busy = istat & 4 || !(sr & 1); cdrom.advance(d); if (cdrom.irqEdge) { cdrom.irqEdge = false; irq(2); }
    serial.advance(d); if (serial.irqEdge) { serial.irqEdge = false; irq(7); }
    if (mdec.advance(d)) moveVideo();
    if ((samplePhase += d) == SampleCycles) {
      samplePhase = 0; s32 l, r_; s16 out[2]; cdrom.audio(l, r_); spu.sample(l, r_, out);
      if (audio.size() < 44100 * 2) audio.insert(audio.end(), out, out + 2);
    }
    if ((linePhase += u64(d) * v.clock) >= span) { linePhase -= span; nextLine(); }
  }
  if (spu.irqLine && !spuLine) irq(9);
  spuLine = spu.irqLine;
  if (gpu.irq && !gpuLine) irq(1);
  gpuLine = gpu.irq;
  for (u32 n = 0; n < 7; n++) if (dmaDone[n] && dmaDone[n] <= cycles) finishDma(n);
}

void Machine::schedule() {
  const Video& v = gpu.pal ? Pal : Ntsc; const u64 span = u64(v.dots) * CpuClock;
  u64 d = std::min<u64>({SampleCycles - samplePhase, (span - linePhase + v.clock - 1) / v.clock, serial.next(), mdec.next()});
  for (u32 n = 0; n < 3; n++) {
    const Timer& t = timers[n]; u32 source = t.mode >> 8 & 3; if (!(t.mode & 0x30) || t.waiting || (n < 2 && source & 1)) continue;
    u64 left = 0x10000; if (t.mode & 0x10 && t.target > t.count) left = t.target - t.count; else if (t.mode & 0x18 && t.target && t.count == t.target) left = t.target + 1; if (t.mode & 0x20) left = std::min<u64>(left, 0xffff - std::min(t.count, 0xfffeu));
    d = std::min(d, n == 2 && source & 2 ? left * 8 - t.part : left);
  }
  nextEvent = cycles + std::max<u64>(d, 1);
  for (u64 done : dmaDone) if (done) nextEvent = std::min(nextEvent, done);
}

// --- DMA

void Machine::pollDma(bool before) {
  bool now = dicr & 0x8000 || (dicr & 0x800000 && dicr >> 24 & 0x7f & dicr >> 16);
  dicr = (dicr & 0x7fffffff) | u32(now) << 31; if (now && !before) irq(3);
}
void Machine::finishDma(u32 n) {
  dmaDone[n] = 0; dma[n][2] &= ~0x11000000u; bool before = dicr >> 31;
  if (dicr >> (16 + n) & 1) dicr |= 1u << (24 + n);
  pollDma(before);
}
// The decoder takes compressed data and gives pixels at its own pace, so both channels advance together.
void Machine::moveVideo() {
  for (bool moved = true; moved;) {
    moved = false;
    for (u32 n = 0; n < 2; n++) {
      if (!videoLeft[n] || (n ? !mdec.outEnabled || !mdec.ready() : !mdec.inEnabled || !mdec.wants())) continue;
      u32 a = dma[n][0] & 0xfffffc, step = dma[n][2] & 2 ? ~3u : 4, count = std::min(videoLeft[n], n ? mdec.ready() : 32u);
      for (u32 i = 0; i < count; i++, a += step) { if (n) setRamWord(a, mdec.dma()); else mdec.write(ramWord(a)); }
      dma[n][0] = a & 0xffffff; videoLeft[n] -= count; moved = true;
      if (u32 size = dma[n][1] & 0xffff; size && dma[n][2] >> 9 & 3) dma[n][1] = size | (videoLeft[n] + size - 1) / size << 16;
      if (!videoLeft[n]) dmaDone[n] = cycles + count;
    }
  }
  nextEvent = 0;
}
void Machine::startDma(u32 n) {
  u32 c = dma[n][2], mode = c >> 9 & 3; if (!(c & 0x01000000) || dmaDone[n] || !(dpcr >> (n * 4 + 3) & 1) || (mode == 0 && !(c & 0x10000000))) return;
  u32 a = dma[n][0] & 0xfffffc, size = dma[n][1] & 0xffff, blocks_ = dma[n][1] >> 16, step = c & 2 ? ~3u : 4; bool out = c & 1; u64 cost = 1;
  if (!size) size = 0x10000;
  if (!blocks_) blocks_ = 0x10000;
  u32 words = mode == 1 ? size * blocks_ : size;
  if (n < 2 && mode < 2 && out == !n) { if (!videoLeft[n]) { videoLeft[n] = words; dma[n][2] &= ~0x10000000u; moveVideo(); } return; }
  if (mode == 2) {
    if (n != 2 || !out) { unsupported = "linked-list DMA on channel " + std::to_string(n); return; }
    for (u32 nodes = 0;; nodes++) {
      if (nodes > 0x100000) { unsupported = "endless GPU display list"; return; }
      u32 h = ramWord(a), count = h >> 24; for (u32 i = 1; i <= count; i++) gpu.gp0(ramWord(a + i * 4));
      cost += count + 1; a = h & 0xffffff; if (a & 0x800000) break;
    }
    dma[n][0] = a;
  } else {
    static constexpr u32 rate[] = {1, 1, 1, 24, 4, 20, 1};
    switch (n) {
    case 2: for (u32 i = 0; i < words; i++, a += step) { if (out) gpu.gp0(ramWord(a)); else setRamWord(a, gpu.read()); } break;
    case 3: for (u32 i = 0; i < words; i++, a += step) setRamWord(a, cdrom.dma()); break;
    case 4: for (u32 i = 0; i < words; i++, a += step) { if (out) { u32 v = ramWord(a); spu.push((u16)v); spu.push((u16)(v >> 16)); } else { u32 v = spu.pull(); setRamWord(a, v | u32(spu.pull()) << 16); } } break;
    case 6: for (u32 i = 0; i < words; i++, a -= 4) setRamWord(a, i + 1 == words ? 0xffffff : (a - 4) & 0x1fffff); break;
    default: unsupported = "DMA on channel " + std::to_string(n); return;
    }
    cost = u64(words) * rate[n]; if (mode == 1) { dma[n][0] = a & 0xffffff; dma[n][1] &= 0xffff; }
  }
  dma[n][2] &= ~0x10000000u; dmaDone[n] = cycles + std::max<u64>(cost, 1); nextEvent = 0;
}

// --- bus

u32 Machine::readBus(u32 a, u32 size) {
  u32 p = a & 0x1fffffff, v = 0;
  if (p < 0x800000) { memcpy(&v, &memory[p & (RamSize - 1)], size); return v; }
  if (p >= 0x1fc00000 && p < 0x1fc00000 + RomSize) { memcpy(&v, &rom[p - 0x1fc00000], size); return v; }
  if (p >= 0x1f800000 && p < 0x1f800400) { memcpy(&v, &scratch[p & 0x3ff], size); return v; }
  if (p >= 0x1f801000 && p < 0x1f802000) return readRegister(p, size);
  if ((p >= 0x1f000000 && p < 0x1f800000) || (p >= 0x1f802000 && p < 0x1f804000)) return size == 4 ? ~0u : (1u << size * 8) - 1;   // empty expansion regions
  if (a == 0xfffe0130) return cacheControl;
  if (!unmapped++) firstUnmapped = a;
  return size == 4 ? ~0u : (1u << size * 8) - 1;
}

void Machine::writeBus(u32 a, u32 value, u32 size) {
  if (a == 0xfffe0130) { cacheControl = value; return; }
  if (sr & 0x10000) return;             // stores reach only the isolated cache
  u32 p = a & 0x1fffffff;
  if (p < 0x800000) { p &= RamSize - 1; if (pages[p >> 8]) invalidate(p >> 8); memcpy(&memory[p], &value, size); return; }
  if (p >= 0x1f800000 && p < 0x1f800400) { memcpy(&scratch[p & 0x3ff], &value, size); return; }
  if (p >= 0x1f801000 && p < 0x1f802000) { writeRegister(p, value, size); return; }
  if ((p >= 0x1f000000 && p < 0x1f800000) || (p >= 0x1f802000 && p < 0x1f804000) || (p >= 0x1fc00000 && p < 0x1fc00000 + RomSize)) return;
  if (!unmapped++) firstUnmapped = a;
}

u32 Machine::readRegister(u32 p, u32 size) {
  sync(); u32 o = p & 0xfff, v = 0, w = o & ~3u;
  if (o >= 0xc00) { v = spu.read(o & ~1u); if (size == 4) v |= u32(spu.read((o & ~1u) + 2)) << 16; else v >>= (o & 1) * 8; }
  else if (o >= 0x800 && o < 0x804) for (u32 i = 0; i < size; i++) v |= u32(cdrom.read((o & 3) == 2 ? 2 : o + i)) << (8 * i);
  else if (o >= 0x040 && o < 0x050) { v = serial.read(o & ~1u); if (size == 4 && (o & 15) == 8) v |= serial.read(10) << 16; v >>= (o & 1) * 8; }
  else {
    if (w >= 0x080 && w < 0x0f0) { u32 n = w >> 4 & 7, k = w >> 2 & 3; v = k < 3 ? dma[n][k] : dma[n][2]; }
    else if (w >= 0x100 && w < 0x130) { Timer& t = timers[w >> 4 & 3]; u32 k = w & 15; if (k == 0) v = t.count & 0xffff; else if (k == 4) { v = t.mode & 0x1fff; t.mode &= ~0x1800u; } else if (k == 8) v = t.target; }
    else switch (w) {
      case 0x054: v = 5; break;         // serial port: nothing attached
      case 0x070: v = istat; break;
      case 0x074: v = imask; break;
      case 0x0f0: v = dpcr; break;
      case 0x0f4: v = dicr; break;
      case 0x810: v = gpu.read(); break;
      case 0x814: v = gpu.status(vblank ? false : gpu.interlaced() ? odd : line & 1); break;
      case 0x820: v = mdec.read(); moveVideo(); break;
      case 0x824: v = mdec.status(); break;
      default: if (w < 0x040 || w == 0x060) v = control[w == 0x060 ? 15 : w >> 2 & 15]; else if (!unmapped++) firstUnmapped = p;
    }
    v >>= (o & 3) * 8;
  }
  return size == 4 ? v : v & ((1u << size * 8) - 1);
}

void Machine::writeRegister(u32 p, u32 value, u32 size) {
  sync(); nextEvent = 0; u32 o = p & 0xfff, w = o & ~3u, shift = (o & 3) * 8, mask = (size == 4 ? ~0u : (1u << size * 8) - 1) << shift, v = value << shift;
  auto merge = [&](u32 old) { return (old & ~mask) | (v & mask); };
  if (o >= 0xc00) { spu.write(o & ~1u, (u16)value); if (size == 4) spu.write((o & ~1u) + 2, (u16)(value >> 16)); return; }
  if (o >= 0x800 && o < 0x804) { cdrom.write(o, (u8)value); return; }
  if (o >= 0x040 && o < 0x050) { serial.write(o & ~1u, value & 0xffff); if (size == 4 && (o & 15) == 8) serial.write(10, value >> 16); return; }
  if (w >= 0x080 && w < 0x0f0) {
    u32 n = w >> 4 & 7, k = std::min(w >> 2 & 3, 2u); u32 x = merge(dma[n][k]);
    if (k == 0) x &= 0xffffff;
    if (k == 2) x = n == 6 ? (x & 0x51000000) | 2 : x & 0x71770703;
    dma[n][k] = x; if (k == 2) { if (!(x & 0x01000000)) { dmaDone[n] = 0; if (n < 2) videoLeft[n] = 0; } startDma(n); } return;
  }
  if (w >= 0x100 && w < 0x130) {
    u32 n = w >> 4 & 3, k = w & 15; Timer& t = timers[n];
    if (k == 0) t.count = value & 0xffff;
    else if (k == 8) t.target = value & 0xffff;
    else if (k == 4) { t.mode = (value & 0x3ff) | 0x400; t.count = t.part = 0; t.fired = false; u32 m = value >> 1 & 3; t.waiting = value & 1 && n < 2 && (m == 3 || (n == 1 && (m == 0 ? vblank : m == 2 && !vblank))); }
    return;
  }
  switch (w) {
  case 0x050: case 0x054: case 0x058: case 0x05c: return;
  case 0x070: istat &= v | ~mask; return;
  case 0x074: imask = merge(imask) & 0x7ff; return;
  case 0x0f0: dpcr = merge(dpcr); for (u32 n = 0; n < 7; n++) startDma(n); return;
  case 0x0f4: { bool before = dicr >> 31; u32 x = merge(dicr & 0xffffff); dicr = (x & 0xff803f) | (x & 0x7f0000) | (dicr & 0x7f000000 & ~(v & mask)) | (dicr & 0x80000000); pollDma(before); return; }
  case 0x810: gpu.gp0(value); return;
  case 0x814: gpu.gp1(value); gpu.pal = gpu.status(false) >> 20 & 1; return;
  case 0x820: mdec.write(value); moveVideo(); return;
  case 0x824: mdec.control(value); moveVideo(); return;
  }
  if (w < 0x040 || w == 0x060) { u32& c = control[w == 0x060 ? 15 : w >> 2 & 15]; c = merge(c); }
  else if (!unmapped++) firstUnmapped = p;
}

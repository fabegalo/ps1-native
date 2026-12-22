// CD-ROM command responses follow ares (ISC), ares/ps1/disc/command.cpp at 99a40a48, and psx-spx.
#include "devices.h"
#include <algorithm>
#include <sstream>

namespace {
u8 bcd(u32 v) { return u8(v / 10 << 4 | v % 10); }
u32 fromBcd(u8 v) { return (v >> 4) * 10 + (v & 15); }
bool validBcd(u8 v) { return (v & 15) < 10 && v >> 4 < 10; }
constexpr s32 Second = 33868800;
s16 clamp16(s32 v) { return (s16)std::clamp(v, -0x8000, 0x7fff); }
}  // namespace

// One line per track: kind first sectors offset path
bool Disc::load(const std::string& manifest, std::string& error) {
  std::ifstream in(manifest); std::string line;
  while (std::getline(in, line)) {
    std::istringstream s(line); std::string kind, path; Track t{};
    if (!(s >> kind >> t.first >> t.sectors >> t.offset) || !std::getline(s >> std::ws, path)) { error = "invalid disc manifest"; return false; }
    t.audio = kind == "audio"; t.path = path; files.emplace_back(path, std::ios::binary);
    if (!files.back()) { error = "cannot open track " + path; return false; }
    end = t.first + t.sectors; tracks.push_back(std::move(t));
  }
  if (tracks.empty()) error = "empty disc manifest";
  return !tracks.empty();
}
const Track* Disc::at(u32 lba) const { const Track* r = nullptr; for (auto& t : tracks) if (lba >= t.first) r = &t; return r && lba < end ? r : nullptr; }
bool Disc::sector(u32 lba, u8 out[2352]) {
  memset(out, 0, 2352); const Track* t = at(lba); if (!t || lba - t->first >= t->sectors) return t != nullptr;
  auto& f = files[size_t(t - tracks.data())]; f.clear(); f.seekg((std::streamoff)(t->offset + u64(lba - t->first) * 2352)); f.read((char*)out, 2352); return f.gcount() == 2352;
}
char Disc::region() {
  u8 s[2352]; if (tracks.empty() || tracks[0].audio || !sector(4, s)) return 0;
  std::string t((char*)s + 24, 2048); return t.find("Amer") != t.npos ? 'A' : t.find("Euro") != t.npos ? 'E' : t.find("Inc.") != t.npos ? 'I' : 0;
}

void Cdrom::refresh(bool before) { bool now = flag & enable & 7; if (now && !before) irqEdge = true; }
void Cdrom::deliver() {
  if (flag || waiting.empty()) return;
  Reply r = std::move(waiting.front()); waiting.pop_front(); bool before = flag & enable & 7;
  memset(response, 0, sizeof response); responseSize = (u32)std::min<size_t>(16, r.bytes.size()); std::copy_n(r.bytes.begin(), responseSize, response); responseAt = 0;
  if (r.kind == 1 && readySize) { bufferReady = true; }
  flag = r.kind; refresh(before);
}
void Cdrom::reply(u8 kind, std::vector<u8> bytes) {
  if (kind == 1) std::erase_if(waiting, [](const Reply& r) { return r.kind == 1; });   // a newer sector replaces an unread one
  waiting.push_back({kind, std::move(bytes)}); deliver();
}

u8 Cdrom::read(u32 reg) {
  switch (reg & 3) {
  case 0: return u8(index | params.empty() << 3 | (params.size() < 16) << 4 | (responseAt < responseSize) << 5 | (bufferAt < bufferEnd) << 6 | (commandTimer > 0) << 7);
  case 1: { u8 v = response[responseAt & 15]; responseAt++; return v; }
  case 2: return bufferAt < bufferEnd ? buffer[bufferAt++] : 0;
  default: return index & 1 ? 0xe0 | flag : 0xe0 | enable;
  }
}
u32 Cdrom::dma() { u32 v = 0; for (int i = 0; i < 4; i++) v |= u32(read(2)) << (8 * i); return v; }

void Cdrom::write(u32 reg, u8 v) {
  switch ((reg & 3) * 4 + index) {
  case 0: case 1: case 2: case 3: index = v & 3; break;
  case 4: command = v; commandTimer = 40000; break;
  case 7: latch[3] = v; break;                       // right CD to right SPU
  case 8: if (params.size() < 16) params.push_back(v); break;
  case 9: { bool b = flag & enable & 7; enable = v & 31; refresh(b); break; }
  case 10: latch[0] = v; break;
  case 11: latch[2] = v; break;                      // right CD to left SPU
  case 12:
    if (v & 0x80) { if (bufferReady && bufferAt >= bufferEnd) { memcpy(buffer, raw + readyFrom, readySize); bufferAt = 0; bufferEnd = readySize; bufferReady = false; } }
    else bufferAt = bufferEnd = 0;
    break;
  case 13: flag &= ~(v & 7); if (v & 0x40) params.clear(); if (!flag) deliver(); break;
  case 14: latch[1] = v; break;                      // left CD to right SPU
  case 15: if (v & 0x20) memcpy(volume, latch, 4); break;
  }
}

void Cdrom::start(bool play) {
  if (targetSet) { u32 far = position > target ? position - target : target - position; position = target; targetSet = false; seeking = true; sectorTimer = Second / 100 + s32(std::min<u64>(u64(far) * 40, Second / 2)); }
  else sectorTimer = Second / (mode & 0x80 ? 150 : 75);
  reading = true; playing = play; waiting.erase(std::remove_if(waiting.begin(), waiting.end(), [](const Reply& r) { return r.kind == 1; }), waiting.end()); samples.clear();
}

void Cdrom::execute() {
  auto fail = [&](u8 code) { reply(5, {u8(status() | 1), code}); }; auto ack = [&] { reply(3, {status()}); };
  auto expect = [&](size_t n) { if (params.size() == n) return true; fail(0x20); return false; };
  auto later = [&](s32 cycles) { second = command; secondTimer = cycles; };
  error = false; std::deque<u8> p = params;
  switch (command) {
  case 0x01: if (expect(0)) ack(); break;
  case 0x02: if (!expect(3)) break;
    if (!validBcd(p[0]) || !validBcd(p[1]) || !validBcd(p[2]) || fromBcd(p[1]) > 59 || fromBcd(p[2]) > 74) { fail(0x10); break; }
    target = (fromBcd(p[0]) * 60 + fromBcd(p[1])) * 75 + fromBcd(p[2]); target = target < 150 ? 0 : target - 150; targetSet = true; ack(); break;
  case 0x03:
    if (!disc) { fail(0x80); break; }
    if (!p.empty() && p[0]) { u32 n = fromBcd(p[0]); if (!n || n > disc->tracks.size()) { fail(0x10); break; } target = disc->tracks[n - 1].first; targetSet = true; }
    start(true); ack(); break;
  case 0x06: case 0x1b: if (!disc) { fail(0x80); break; } ack(); start(false); break;
  case 0x07: if (motor) fail(0x20); else { ack(); later(Second / 2); } break;
  case 0x08: ack(); reading = playing = seeking = false; later(motor ? Second * 2 / 5 : 50000); break;
  case 0x09: ack(); later(reading ? Second / (mode & 0x80 ? 30 : 15) : 7000); reading = playing = seeking = false; break;
  case 0x0a: ack(); mode = 0x20; reading = playing = seeking = false; motor = disc != nullptr; later(4000000); break;
  case 0x0b: muted = true; ack(); break;
  case 0x0c: muted = false; ack(); break;
  case 0x0d: if (!expect(2)) break; filterFile = p[0]; filterChannel = p[1]; ack(); break;
  case 0x0e: if (!expect(1)) break; mode = p[0]; ack(); break;
  case 0x0f: reply(3, {status(), mode, 0, filterFile, filterChannel}); break;
  case 0x10: if (!haveHeader || seeking) { fail(0x80); break; } reply(3, std::vector<u8>(raw + 12, raw + 20)); break;
  case 0x11: {
    const Track* t = disc ? disc->at(position) : nullptr; if (!t) { fail(0x80); break; }
    u32 rel = position - t->first, abs = position + 150;
    reply(3, {bcd(u32(t - disc->tracks.data()) + 1), 1, bcd(rel / 4500), bcd(rel / 75 % 60), bcd(rel % 75), bcd(abs / 4500), bcd(abs / 75 % 60), bcd(abs % 75)}); break;
  }
  case 0x12: if (!expect(1)) break; ack(); later(Second / 2); break;
  case 0x13: if (!expect(0)) break; if (!disc) { fail(0x80); break; } reply(3, {status(), 1, bcd((u32)disc->tracks.size())}); break;
  case 0x14: { if (!expect(1)) break; if (!disc) { fail(0x80); break; } u32 n = fromBcd(p[0]); if (!validBcd(p[0]) || n > disc->tracks.size()) { fail(0x10); break; }
    u32 a = (n ? disc->tracks[n - 1].first : disc->end) + 150; reply(3, {status(), bcd(a / 4500), bcd(a / 75 % 60)}); break; }
  case 0x15: case 0x16: if (!disc) { fail(0x80); break; } ack(); reading = playing = false; seeking = true;
    { u32 far = position > target ? position - target : target - position; later(Second / 100 + s32(std::min<u64>(u64(far) * 40, Second / 2))); position = target; targetSet = false; } break;
  case 0x19:
    if (p.empty()) { fail(0x20); break; }
    if (p[0] == 0x20) reply(3, {0x95, 0x05, 0x16, 0xc1}); else if (p[0] == 0x04) ack(); else if (p[0] == 0x05) reply(3, {0, 0}); else fail(0x10);
    break;
  case 0x1a: if (expect(0)) { ack(); later(50000); } break;
  case 0x1c: ack(); mode = 0x20; reading = playing = seeking = false; break;
  case 0x1e: if (!disc) { fail(0x80); break; } ack(); later(Second); break;
  default: fail(0x40);
  }
  params.clear();
}

void Cdrom::finish() {
  switch (second) {
  case 0x08: motor = false; break;
  case 0x07: motor = true; break;
  case 0x15: case 0x16: seeking = false; break;
  case 0x1a: {
    if (!disc) { idError = true; reply(5, {0x08, 0x40, 0, 0, 0, 0, 0, 0}); idError = false; return; }
    char r = disc->region();
    if (r) reply(2, {status(), 0, 0x20, 0, 'S', 'C', 'E', (u8)r}); else if (disc->tracks[0].audio) reply(5, {0x0a, 0x90, 0, 0, 0, 0, 0, 0}); else reply(5, {0x0a, 0x80, 0x20, 0, 0, 0, 0, 0});
    return;
  }
  }
  reply(2, {status()});
}

void Cdrom::nextSector() {
  seeking = false; u8 s[2352];
  if (!disc->at(position) || !disc->sector(position, s)) { reading = playing = false; reply(4, {status()}); return; }
  const Track* t = disc->at(position); u32 lba = position++;
  if (playing || (t->audio && mode & 1)) {
    if (!muted && t->audio && samples.size() < 44100) for (int i = 0; i < 2352; i += 2) samples.push_back(s16(s[i] | s[i + 1] << 8));
    if (mode & 4 && (lba % 10) == 0) { u32 rel = lba - t->first, a = lba + 150; bool r = lba / 10 & 1; u32 m = r ? rel : a; reply(1, {status(), bcd(u32(t - disc->tracks.data()) + 1), 1, bcd(m / 4500), u8(bcd(m / 75 % 60) | (r ? 0x80 : 0)), bcd(m % 75), 0, 0}); }
    return;
  }
  bool xa = !t->audio && s[15] == 2 && (s[18] & 0x44) == 0x44;
  if (mode & 0x40 && xa) { if (!(mode & 8) || (s[16] == filterFile && s[17] == filterChannel)) unsupportedAudio = true; return; }
  memcpy(raw, s, 2352); haveHeader = true; readyFrom = mode & 0x20 ? 12 : 24; readySize = mode & 0x20 ? 2340 : 2048;
  reply(1, {status()});
}

void Cdrom::advance(u32 cycles) {
  auto due = [&](s32& t) { if (t <= 0) return false; t -= (s32)cycles; return t <= 0; };
  if (due(commandTimer)) { if (flag) commandTimer = 1; else execute(); }
  if (due(secondTimer)) finish();
  if (reading && due(sectorTimer)) { sectorTimer += Second / (mode & 0x80 && !playing ? 150 : 75); nextSector(); }
}
void Cdrom::audio(s32& l, s32& r) {
  l = r = 0; if (samples.size() < 2) return;
  s32 a = samples[0], b = samples[1]; samples.erase(samples.begin(), samples.begin() + 2);
  l = clamp16((a * volume[0] + b * volume[2]) >> 7); r = clamp16((a * volume[1] + b * volume[3]) >> 7);
}

u8 MemoryCard::exchange(u32 n, u8 in, bool& ack) {
  ack = true; if (n == 0) return 0xff;
  if (n == 1) { op = in; if (op != 'R' && op != 'W' && op != 'S') ack = false; return flags; }
  if (n == 2) return 0x5a;
  if (n == 3) return 0x5d;
  if (op == 'S') { static constexpr u8 id[] = {0x5c, 0x5d, 4, 0, 0, 0x80}; ack = n < 9; return n < 10 ? id[n - 4] : 0xff; }
  if (n == 4) { sector = in << 8; checksum = in; return 0; }
  if (n == 5) { sector |= in; checksum ^= in; return u8(sector >> 8); }
  bool valid = sector < 1024;
  if (op == 'R') {
    if (n == 6) return 0x5c;
    if (n == 7) return 0x5d;
    if (n == 8) return valid ? u8(sector >> 8) : 0xff;
    if (n == 9) { ack = valid; return valid ? u8(sector) : 0xff; }
    if (n < 138) { u8 v = data[sector * 128 + n - 10]; checksum ^= v; return v; }
    if (n == 138) return checksum;
    ack = false; return 'G';
  }
  if (n < 134) { pending[n - 6] = in; checksum ^= in; return in; }
  if (n == 134) { good = in == checksum; return 0; }
  if (n == 135) return 0x5c;
  if (n == 136) return 0x5d;
  ack = false; if (!valid) return 0xff; if (!good) { flags |= 4; return 'N'; }
  flags &= ~0x0c; memcpy(&data[sector * 128], pending, 128); dirty = true; return 'G';
}

u8 Serial::exchange(u8 in, bool& more) {
  more = false; u32 port = control >> 13 & 1, n = step++;
  if (n == 0) { device = in; if (in == 0x01 && connected[port]) more = true; if (in == 0x81 && cards[port]) more = true; if (!more) device = 0; return 0xff; }
  if (device == 0x01) {
    more = n < 4; switch (n) { case 1: if (in != 0x42) { more = false; device = 0; } return 0x41; case 2: return 0x5a; case 3: return (u8)buttons[port]; case 4: return u8(buttons[port] >> 8); }
    return 0xff;
  }
  if (device == 0x81) return cards[port]->exchange(n, in, more);
  return 0xff;
}
u32 Serial::read(u32 reg) {
  switch (reg & 15) {
  case 0: { u8 v = full ? rx : 0xff; full = false; return v; }
  case 4: return 1u | u32(full) << 1 | u32(transferTimer <= 0) << 2 | u32(ack) << 7 | u32(irq) << 9;
  case 8: return mode;
  case 10: return control;
  case 14: return baud;
  }
  return 0;
}
void Serial::write(u32 reg, u32 v) {
  switch (reg & 15) {
  case 0: if ((control & 3) == 3) { tx = (u8)v; transferTimer = std::max(1, baud * 8); } break;
  case 8: mode = (u16)v; break;
  case 10:
    if (v & 0x40) { mode = 0; v = 0; full = irq = ack = false; transferTimer = ackTimer = 0; step = 0; }
    if (v & 0x10) irq = false;
    if (!(v & 2) || (v ^ control) & 0x2000) { step = 0; device = 0; ack = false; ackTimer = 0; }
    control = v & ~0x50; break;
  case 14: baud = (u16)v; break;
  }
}
void Serial::advance(u32 cycles) {
  if (ackTimer > 0 && (ackTimer -= (s32)cycles) <= 0) { ack = true; if (control & 0x1000 && !irq) { irq = true; irqEdge = true; } }
  if (transferTimer > 0 && (transferTimer -= (s32)cycles) <= 0) { bool more; ack = false; rx = exchange(tx, more); full = true; if (more) ackTimer = device == 0x81 ? 170 : 338; }
}

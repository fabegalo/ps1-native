// The DualShock follows ares, ares/ps1/peripheral/dualshock/dualshock.cpp at 99a40a48, and psx-spx.
// CD-ROM command responses, seek and spindle times and compressed audio follow ares (ISC), ares/ps1/disc/command.cpp, drive.cpp and cdxa.cpp at 99a40a48, and psx-spx.
#include "devices.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace {
u8 bcd(u32 v) { return u8(v / 10 << 4 | v % 10); }
u32 fromBcd(u8 v) { return (v >> 4) * 10 + (v & 15); }
bool validBcd(u8 v) { return (v & 15) < 10 && v >> 4 < 10; }
constexpr s32 Second = 33868800, Tick = Second / 75;     // one sector at single speed
s16 clamp16(s32 v) { return (s16)std::clamp(v, -0x8000, 0x7fff); }
// 37.8 kHz to 44.1 kHz: seven output samples for every six input samples.
constexpr s16 Resample[29][7] = {
  {0, 0, 0, 0, -1, 2, -5}, {0, 0, 0, -1, 3, -8, 17}, {0, 0, -1, 3, -8, 16, -35}, {0, -2, 3, -8, 17, -35, 70}, {0, 0, -2, 6, -16, 43, -23},
  {-2, 3, -5, 5, 10, 26, -68}, {10, -19, 31, -27, 107, -235, 347}, {-34, 60, -74, 166, -365, 635, -839}, {65, -75, 179, -424, 848, -1352, 2062},
  {-84, 162, -402, 882, -1571, 2810, -4681}, {52, -227, 689, -1471, 3021, -5882, 15367}, {9, 306, -926, 2488, -6016, 21472, 21472},
  {-266, -67, 1272, -4532, 26516, 15367, -5882}, {1024, -615, -1446, 29883, 9036, -4681, 2810}, {-2680, 3229, 31033, 3229, -2680, 2062, -1352},
  {9036, 29883, -1446, -615, 1024, -839, 635}, {26516, -4532, 1272, -67, -266, 347, -235}, {-6016, 2488, -926, 306, 9, -68, 26},
  {3021, -1471, 689, -227, 52, -23, 43}, {-1571, 882, -402, 162, -84, 70, -35}, {848, -424, 179, -75, 65, -35, 16},
  {-365, 166, -74, 60, -34, 17, -8}, {107, -27, 31, -19, 10, -5, 2}, {10, 5, -5, 3, -1, 0, 0}, {-16, 6, -2, 0, 0, 0, 0}, {17, -8, 3, -2, 1, 0, 0},
  {-8, 3, -1, 0, 0, 0, 0}, {3, -1, 0, 0, 0, 0, 0}, {-1, 0, 0, 0, 0, 0, 0}};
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
  if (trace) { char t[24]; snprintf(t, sizeof t, r.kind == 1 ? " .%u" : " ->%u", r.kind == 1 ? position : r.kind); *trace += t; for (u32 i = 0; r.kind != 1 && i < responseSize; i++) { snprintf(t, sizeof t, ",%02x", response[i]); *trace += t; } }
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
  case 15: xa.silent = v & 1; if (v & 0x20) memcpy(volume, latch, 4); break;
  }
}

void Cdrom::lid(Disc* inside) {
  bool busy = reading || secondTimer > 0; disc = inside; opened = true;                  // stays reported until the next status command
  if (disc) { motor = true; position = target = 0; spinTimer = 165 * Tick; return; }
  reading = playing = seeking = motor = haveHeader = bufferReady = false; secondTimer = 0; samples.clear();
  if (busy) reply(5, {u8(status() | 1), 0x80});
}

s32 Cdrom::seek() {
  u32 to = targetSet ? target : position; double far = std::abs(double(to) - double(position)), turn = std::abs(std::sqrt(to + 150.0) - std::sqrt(position + 150.0));
  double ticks = std::clamp((3 + turn * 0.2 + std::sqrt(turn) * 2.5 + far / 60000) / 2, 1.0, 150.0);
  position = to; targetSet = false; seeking = true;
  return (std::max(spinTimer, 3 * Tick) + s32(ticks) * Tick) / (hurry() ? fast : 1);      // the disc must first reach its speed
}

void Cdrom::start(bool play) {
  if (reading && !playing && !play && !targetSet) return;                                  // already reading from there
  if (!motor) { motor = true; spinTimer = 165 * Tick; }
  sectorTimer = seek() + (mode & 0x80 && !play ? Tick / 2 : Tick);
  live = false; bool silent = xa.silent; xa = {}; xa.silent = silent; reading = true; playing = play; waiting.erase(std::remove_if(waiting.begin(), waiting.end(), [](const Reply& r) { return r.kind == 1; }), waiting.end()); samples.clear();
}

void Cdrom::execute() {
  auto fail = [&](u8 code) { reply(5, {u8(status() | 1), code}); }; auto ack = [&] { reply(3, {status()}); };
  auto expect = [&](size_t n) { if (params.size() == n) return true; fail(0x20); return false; };
  auto later = [&](s32 cycles) { second = command; secondTimer = cycles; };
  error = false; std::deque<u8> p = params;
  if (trace) { char t[8]; snprintf(t, sizeof t, "\n%02x", command); *trace += t; for (u8 v : p) { snprintf(t, sizeof t, " %02x", v); *trace += t; } }
  switch (command) {
  case 0x01: if (expect(0)) { ack(); if (disc) opened = false; } break;
  case 0x02: if (!expect(3)) break;
    if (!validBcd(p[0]) || !validBcd(p[1]) || !validBcd(p[2]) || fromBcd(p[1]) > 59 || fromBcd(p[2]) > 74) { fail(0x10); break; }
    target = (fromBcd(p[0]) * 60 + fromBcd(p[1])) * 75 + fromBcd(p[2]); target = target < 150 ? 0 : target - 150; targetSet = true; ack(); break;
  case 0x03:
    if (!disc) { fail(0x80); break; }
    if (!p.empty() && p[0]) { u32 n = fromBcd(p[0]); if (!n || n > disc->tracks.size()) { fail(0x10); break; } target = disc->tracks[n - 1].first; targetSet = true; }
    start(true); ack(); break;
  case 0x06: case 0x1b: if (!disc) { fail(0x80); break; } ack(); stream = command == 0x1b; start(false); break;
  case 0x07: if (motor) fail(0x20); else { ack(); later(Second / 2); } break;
  case 0x08: ack(); reading = playing = seeking = false; later(motor ? Second * 2 / 5 : 50000); break;
  case 0x09: ack(); later(reading ? Second / (mode & 0x80 ? 30 : 15) : 7000); reading = playing = seeking = false; break;
  case 0x0a: if (second == 0x0a && secondTimer > 0) break;    // a repeated Init waits for the first one
    ack(); later(!motor ? 80000000 : mode & 0x80 ? 20000000 : 4000000); mode = 0x20; reading = playing = seeking = false; motor = disc != nullptr; position = 0; targetSet = false; spinTimer = 0; break;
  case 0x0b: muted = true; ack(); break;
  case 0x0c: muted = false; ack(); break;
  case 0x0d: if (!expect(2)) break; filterFile = p[0]; filterChannel = p[1]; ack(); break;
  case 0x0e: if (!expect(1)) break; if ((mode ^ p[0]) & 0x80) spinTimer = 80 * (p[0] & 0x80 ? Tick / 2 : Tick); mode = p[0]; ack(); break;
  case 0x0f: reply(3, {status(), mode, 0, filterFile, filterChannel}); break;
  case 0x10: if (!haveHeader || seeking) { fail(0x80); break; } reply(3, std::vector<u8>(header, header + 8)); break;
  case 0x11: {
    const Track* t = disc ? disc->at(position) : nullptr; if (!t) { fail(0x80); break; }
    u32 rel = position - t->first, abs = position + 150;
    reply(3, {bcd(u32(t - disc->tracks.data()) + 1), 1, bcd(rel / 4500), bcd(rel / 75 % 60), bcd(rel % 75), bcd(abs / 4500), bcd(abs / 75 % 60), bcd(abs % 75)}); break;
  }
  case 0x12: if (!expect(1)) break; ack(); later(Second / 2); break;
  case 0x13: if (!expect(0)) break; if (!disc) { fail(0x80); break; } reply(3, {status(), 1, bcd((u32)disc->tracks.size())}); break;
  case 0x14: { if (!expect(1)) break; if (!disc) { fail(0x80); break; } u32 n = fromBcd(p[0]); if (!validBcd(p[0]) || n > disc->tracks.size()) { fail(0x10); break; }
    u32 a = (n ? disc->tracks[n - 1].first : disc->end) + 150; reply(3, {status(), bcd(a / 4500), bcd(a / 75 % 60)}); break; }
  case 0x15: case 0x16: if (!disc) { fail(0x80); break; } ack(); reading = playing = false; later(seek()); break;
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
  memcpy(header, s + 12, 8); haveHeader = true; live = !t->audio && s[15] == 2 && s[18] & 0x46;   // real time, sound or video
  if (!t->audio && s[15] == 2 && (s[18] & 0x44) == 0x44) {        // real-time audio goes to the sound chip, not to the program
    if (mode & 8 && (s[16] != filterFile || s[17] != filterChannel)) return;
    if (mode & 0x40) xaSector(s);
    if (mode & 0x48) return;
  }
  memcpy(raw, s, 2352); readyFrom = mode & 0x20 ? 12 : 24; readySize = mode & 0x20 ? 2340 : 2048;
  reply(1, {status()});
}

void Cdrom::xaSector(const u8* s) {
  static constexpr s32 Positive[] = {0, 60, 115, 98}, Negative[] = {0, 0, -52, -55};
  // Without a filter the first file and channel found are followed.
  if (!xa.locked) { if (s[17] == 0xff && !(mode & 8 && filterChannel == 0xff)) return; xa.locked = true; xa.file = s[16]; xa.channel = s[17]; }
  else if (xa.file != s[16] || xa.channel != s[17]) return;
  if (s[18] & 0x80) xa.locked = false;
  bool stereo = s[19] & 1, slow = s[19] & 4, wide = s[19] & 16; u32 units = wide ? 4 : 8; s16 pcm[8][28];
  auto play = [&](s16 l, s16 r) {
    if (muted || xa.silent) l = r = 0;
    xa.ring[0][xa.at & 31] = l; xa.ring[1][xa.at & 31] = r; xa.at++; if (--xa.phase) return;
    xa.phase = 6; if (samples.size() >= 44100) return;
    for (int n = 0; n < 7; n++) for (auto& ring : xa.ring) { s32 sum = 0; for (u32 i = 0; i < 29; i++) sum += ring[(xa.at - 1 - i) & 31] * Resample[i][n] >> 15; samples.push_back(clamp16(sum)); }
  };
  for (int group = 0; group < 18; group++) {
    const u8* g = s + 24 + group * 128;
    for (u32 u = 0; u < units; u++) {
      u8 h = g[4 + u]; u32 shift = (h & 15) > 12 ? 9 : h & 15, filter = h >> 4 & 3; s32* last = xa.last[stereo ? u & 1 : 0];
      for (int i = 0; i < 28; i++) {
        const u8* w = g + 16 + i * 4; s32 v = wide ? s16(w[u] << 8) : s16((w[u / 2] >> (u & 1) * 4 & 15) << 12);
        v = clamp16((v >> shift) + (last[0] * Positive[filter] + last[1] * Negative[filter] + 32) / 64); last[1] = last[0]; last[0] = v; pcm[u][i] = (s16)v;
      }
    }
    for (u32 u = 0; u < units; u += stereo ? 2 : 1) for (int i = 0; i < 28; i++) for (int twice = 0; twice <= slow; twice++) play(pcm[u][i], pcm[stereo ? u + 1 : u][i]);
  }
}

void Cdrom::advance(u32 cycles) {
  auto due = [&](s32& t) { if (t <= 0) return false; t -= (s32)cycles; return t <= 0; };
  if (due(commandTimer)) { if (flag) commandTimer = 1; else execute(); }
  if (spinTimer > 0) spinTimer -= (s32)cycles;
  if (due(secondTimer)) finish();
  const s32 each = Second / (mode & 0x80 && !playing ? 150 : 75);
  // A faster drive gives a sector early only when the program has taken the one before, so nothing is lost and it is never slower.
  if (reading && !seeking && hurry() && sectorTimer <= each - each / fast && !busy && !flag && waiting.empty() && !bufferReady) sectorTimer = 1;
  if (reading && due(sectorTimer)) { sectorTimer += each; nextSector(); }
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
  flags &= ~0x0c; writes++; if (memcmp(&data[sector * 128], pending, 128)) { memcpy(&data[sector * 128], pending, 128); dirty = true; } return 'G';
}

void Controller::press() {
  if (plain || locked) return;
  if (unlocked) ready = 0;                         // tells the game that its settings are gone
  analog = !analog; config = false; std::fill_n(map, 6, u8(255)); motor(0, 0);
}
u8 Controller::exchange(u32 n, u8 in, u16 buttons, bool& ack) {
  if (n == 1) {
    command = in; ack = in == 0x42 || (!plain && (in == 0x43 || (config && in >> 4 == 4)));
    const bool all = config || analog; size = all ? 9 : 5; std::fill_n(reply, 6, u8(0));
    if (in == 0x42 || !config) { reply[0] = u8(buttons | (all ? 0 : 6)); reply[1] = u8(buttons >> 8); std::copy_n(sticks, 4, reply + 2); }   // the sticks are also buttons, only in analog mode
    else if (in == 0x45) { const u8 about[] = {1, 2, analog, 2, 1, 0}; std::copy_n(about, 6, reply); }
    else if (in == 0x47) { reply[2] = 2; reply[4] = 1; }
    else if (in == 0x4d) std::copy_n(map, 6, reply);
    return config ? 0xf3 : analog ? 0x73 : 0x41;
  }
  ack = n + 1 < size; if (n == 2) return ready;
  const u32 at = n - 3; if (at > 5) return 0xff;
  const u8 out = reply[at];                        // what is received only changes the bytes after it
  switch (command) {
  case 0x42:
    if (unlocked) { if (map[at] == 0) motor(in & 1, large); else if (map[at] == 1) motor(small, in); }
    else if (at == 0) first = in; else if (at == 1) motor(first >> 6 == 1 && in & 1, 0);           // the way of the older controllers with one motor
    break;
  case 0x43: if (at == 0 && in <= 1) { config = in; unlocked = true; if (in) { ready = 0x5a; watched = true; watch = Watch; } } break;
  case 0x44: if (at == 0 && in <= 1) analog = in; if (at == 1) locked = (in & 3) == 3; break;
  case 0x46: if (at == 0 && in <= 1) { const u8 use[2][4] = {{1, 2, 0, 10}, {1, 1, 1, 20}}; std::copy_n(use[in], 4, reply + 2); } break;
  case 0x48: if (at == 0) reply[4] = in <= 1; break;
  case 0x4c: if (at == 0) reply[3] = in == 0 ? 4 : in == 1 ? 7 : 0; break;
  case 0x4d: map[at] = in; if (at == 5) { auto has = [&](u8 m) { return std::find(map, map + 6, m) != map + 6; }; motor(has(0) ? small : 0, has(1) ? large : 0); } break;   // all 255 turns the motors off, as in psx-spx; ares takes it as a question
  }
  return out;
}

u8 Serial::exchange(u8 in, bool& more) {
  more = false; u32 port = control >> 13 & 1, n = step++;
  if (n == 0) { if (connected[port]) pads[port].select(); else pads[port].off(); device = in; if (in == 0x01 && connected[port]) more = true; if (in == 0x81 && cards[port]) more = true; if (!more) device = 0; return 0xff; }
  if (device == 0x01) {
    const u8 out = pads[port].exchange(n, in, buttons[port], more); if (!more) device = 0; return out;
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
    if (v & 0x40) { mode = 0; v = 0; full = irq = ack = false; transferTimer = ackTimer = ackPulse = 0; step = 0; }
    if (v & 0x10) irq = false;
    if (!(v & 2) || (v ^ control) & 0x2000) { step = 0; device = 0; ack = false; ackTimer = 0; }
    control = v & ~0x50; break;
  case 14: baud = (u16)v; break;
  }
}
void Serial::advance(u32 cycles) {
  for (auto& p : pads) p.advance(cycles);
  if (ackPulse > 0 && (ackPulse -= (s32)cycles) <= 0) ack = false;
  if (ackTimer > 0 && (ackTimer -= (s32)cycles) <= 0) { ack = true; ackPulse = 68; if (control & 0x1000 && !irq) { irq = true; irqEdge = true; } }
  if (transferTimer > 0 && (transferTimer -= (s32)cycles) <= 0) { bool more; ack = false; rx = exchange(tx, more); full = true; if (more) ackTimer = device == 0x81 ? 170 : 338; }
}

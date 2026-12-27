// Voice, envelope, interpolation and reverb behaviour adapted from ares (ISC), ares/ps1/spu at 99a40a48.
#include "spu.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace {
s32 amplify(s32 s, s32 v) { return s32(s64(s) * v >> 15); }
s16 clamp16(s32 v) { return (s16)std::clamp(v, -0x8000, 0x7fff); }
const std::array<s32, 512>& gaussian() {
  static const auto table = [] {
    constexpr double pi = 3.14159265358979323846; std::array<double, 512> t{}; std::array<s32, 512> out{}; double sum = 0;
    for (int n = 0; n < 512; n++) {
      double k = 0.5 + n, s = std::sin(pi * k * 2.048 / 1024);
      double a = (std::cos(pi * k * 2.0 / 1023) - 1) * 0.50, b = (std::cos(pi * k * 4.0 / 1023) - 1) * 0.08;
      sum += t[511 - n] = s * (a + b + 1.0) / k;
    }
    for (auto& v : t) v *= 0x7f80 * 128 / sum;
    for (int p = 0; p < 128; p++) {
      int at[] = {p, p + 256, 511 - p, 255 - p}; double d = -0x7f80;
      for (int i : at) d += t[i];
      for (int i : at) out[i] = (s32)std::nearbyint(t[i] - d / 4);
    }
    return out;
  }();
  return table;
}
// The console's filter keeps only four samples and dulls the high notes. This one keeps eight, for several speeds:
// a sample played faster than it was recorded loses what the output cannot hold.
constexpr u32 Taps = 8, Steps = 256, Kinds = 5;
struct Filters { float at[Kinds][Steps + 1][Taps]; };
const Filters& filters() {
  static const auto all = [] {
    auto f = std::make_unique<Filters>(); constexpr double pi = 3.14159265358979323846, cut[Kinds] = {0.94, 0.75, 0.5, 0.36, 0.25};
    for (u32 k = 0; k < Kinds; k++) for (u32 p = 0; p <= Steps; p++) {
      double sum = 0, w[Taps]; for (u32 i = 0; i < Taps; i++) { const double x = double(i) - 3 - double(p) / Steps, r = x / 4.001; w[i] = (x == 0 ? 1 : std::sin(pi * x * cut[k]) / (pi * x * cut[k])) * (0.42 + 0.5 * std::cos(pi * r) + 0.08 * std::cos(2 * pi * r)); sum += w[i]; }
      for (u32 i = 0; i < Taps; i++) f->at[k][p][i] = float(w[i] / sum);
    }
    return f;
  }();
  return *all;
}
constexpr s32 Fir[20] = {-1, 2, -10, 35, -103, 266, -616, 1332, -2960, 10246, 10246, -2960, 1332, -616, 266, -103, 35, -10, 2, -1};
}  // namespace

s32 Spu::step(const Envelope& e, s32 level, bool negative, bool& due) const {
  u32 group = e.rate >> 2; s32 base = negative ? -8 + s32(e.rate & 3) : 7 - s32(e.rate & 3);
  s32 value = e.rate < 48 ? base * (1 << (11 - group)) : base, increment = e.rate < 48 ? 0x8000 : std::max(1, 0x8000 >> (group - 11));
  if (e.exponential) {
    if (e.down) value = amplify(value, level);
    else if (level > 0x6000) { if (e.rate < 40) value >>= 2; else if (e.rate >= 44) increment >>= 2; else { value >>= 1; increment >>= 1; } }
  }
  due = increment >= 0x8000 || !(clock & (0x8000 / std::max(1, increment) - 1));
  return value;
}

void Spu::setSweep(Sweep& s, u16 v) {
  if (!(v & 0x8000)) { s.active = false; s.level = (s16)(v << 1); return; }
  s.e = {u32(v & 0x7f), bool(v & 0x2000), bool(v & 0x4000), false}; s.negative = v & 0x1000; s.active = (v & 0x7f) != 0x7f;
}
void Spu::tick(Sweep& s) {
  if (!s.active) return;
  bool due, sub = s.e.exponential && s.e.down ? true : s.e.down != s.negative; s32 d = step(s.e, s.level, sub, due);
  if (!due) return;
  s32 n = s.level + d;
  s.level = !s.e.down ? clamp16(n) : s.negative ? std::clamp(n, -0x8000, 0) : std::max(0, n);
  s.active = s.e.down ? s.level != 0 : s.level != (s.negative ? -0x8000 : 0x7fff);
}

void Spu::enter(u32 n, Phase p) {
  Voice& v = voices[n]; u32 lo = regs[n * 8 + 4], hi = regs[n * 8 + 5]; v.phase = p; v.target = 0;
  switch (p) {
  case Off: v.volume = 0; v.envelope = {}; return;
  case Attack: v.target = 0x7fff; v.envelope = {lo >> 8 & 127, false, bool(lo & 0x8000)}; break;
  case Decay: v.target = std::min<s32>(0x7fff, s32((lo & 15) + 1) << 11); v.envelope = {(lo >> 4 & 15) << 2, true, true}; break;
  case Sustain: v.envelope = {hi >> 6 & 127, bool(hi & 0x4000), bool(hi & 0x8000)}; break;
  case Release: v.envelope = {(hi & 31) << 2, true, bool(hi & 0x20)}; break;
  }
  v.envelope.hold = p == Release ? (hi & 31) == 31 : v.envelope.rate == 127;
}

void Spu::decode(u32 n) {
  static constexpr s32 A[] = {0, 60, 115, 98, 122}, B[] = {0, 0, -52, -55, -60};
  Voice& v = voices[n]; u16 head = half(v.address); u32 shift = head & 15, filter = std::min(4, head >> 4 & 7); if (shift > 12) shift = 9;
  v.flags = head >> 8 & 7; for (int i = 0; i < 7; i++) v.previous[i] = v.samples[21 + i];
  for (u32 i = 0; i < 28; i++) {
    s32 s = s16((half(v.address + 2 + (i >> 2) * 2) >> ((i & 3) * 4) & 15) << 12) >> shift;
    s += v.history[0] * A[filter] >> 6; s += v.history[1] * B[filter] >> 6;
    v.history[1] = v.history[0]; v.samples[i] = v.history[0] = clamp16(s);
  }
}

// The voice between its samples. It comes two samples later than the original, so that as many are known after it as before.
float Spu::exact(const Voice& v, u32 pitch) const {
  const u32 kind = pitch <= 0x1000 ? 0 : pitch <= 0x1555 ? 1 : pitch <= 0x2000 ? 2 : pitch <= 0x2d00 ? 3 : 4; const s32 i = v.counter >> 12; const u32 part = v.counter & 4095; const float between = float(part & 15) / 16;
  const float *a = filters().at[kind][part >> 4], *b = filters().at[kind][(part >> 4) + 1]; float sum = 0;
  for (s32 t = 0; t < s32(Taps); t++) { const s32 k = i - 7 + t; sum += float(k < 0 ? v.previous[k + 7] : v.samples[k]) * (a[t] + (b[t] - a[t]) * between); } return sum;
}

void Spu::voice(u32 n, s32 modulation, s32 out[2], float fine[2]) {
  Voice& v = voices[n]; out[0] = out[1] = 0; fine[0] = fine[1] = 0; u32 bit = 1u << n;
  if (v.delay) { if (v.delay == 4) ended &= ~bit; v.delay--; v.last = 0; return; }
  if (v.phase == Off) { v.last = 0; tick(v.pan[0]); tick(v.pan[1]); if (!(regs[0xd5] & 0x40)) return; }
  touch(v.address);
  if (!v.decoded) { decode(n); v.decoded = true; if (v.flags & 4 && !v.keepRepeat) v.repeat = v.address; }
  s32 s = 0, pitch = regs[n * 8 + 2]; float heard = 0;
  if (n && (regs[0xc8] | regs[0xc9] << 16) & bit) pitch = amplify((s16)pitch, clamp16(modulation) + 0x8000) & 0xffff;
  if (v.volume) {
    if ((regs[0xca] | regs[0xcb] << 16) & bit) s = (s16)noise;
    else {
      auto& g = gaussian(); u32 f = v.counter >> 4 & 255; s32 i = v.counter >> 12;
      auto at = [&](s32 k) { return s32(k < 0 ? v.previous[k + 7] : v.samples[k]); };
      s = (g[255 - f] * at(i - 3) >> 15) + (g[511 - f] * at(i - 2) >> 15) + (g[256 + f] * at(i - 1) >> 15) + (g[f] * at(i) >> 15);
    }
    if (clear) heard = ((regs[0xca] | regs[0xcb] << 16) & bit ? float(s) : exact(v, u32(std::min(pitch, 0x3fff)))) * float(v.volume) / 32768;
    s = amplify(s, v.volume);
  }
  v.last = s;
  if (v.phase != Off && !v.envelope.hold) {
    bool due; s32 d = step(v.envelope, v.volume, v.envelope.down, due); if (due) v.volume = std::clamp(v.volume + d, 0, 0x7fff);
    if (v.phase == Attack && v.volume >= v.target) enter(n, Decay);
    else if (v.phase == Decay && v.volume < v.target) enter(n, Sustain);
    else if (v.phase == Release && v.volume <= 0) enter(n, Off);
  }
  v.counter += std::min(pitch, 0x3fff);
  if (v.counter >> 12 >= 28) {
    v.counter -= 28 << 12; v.decoded = false; v.address = (v.address + 16) & 0x7ffff;
    if (v.flags & 1) { ended |= bit; v.address = v.repeat & 0x7fff0; if (!(v.flags & 2) && v.phase != Off) enter(n, Off); }
  }
  for (int c = 0; c < 2; c++) { out[c] = amplify(s, v.pan[c].level); fine[c] = heard * float(v.pan[c].level) / 32768; tick(v.pan[c]); }
}

void Spu::reverbCore() {
  const u16* R = &regs[0xe0]; u32 base = u32(regs[0xd1]) << 2;
  auto K = [&](u32 i) { return s32((s16)R[i]); };
  auto at = [&](u32 v) { u32 o = reverbAt + (v & 0x3ffff); if (o & 0x40000) o += base; return (o & 0x3ffff) * 2; };
  auto rdr = [&](u32 reg) { return s32((s16)half(at(u32(R[reg]) << 2))); };
  auto back = [&](u32 reg) { u32 i = at(u32(R[reg]) << 2) >> 1; return s32((s16)half((i <= base ? 0x3ffff : i - 1) << 1)); };
  auto put_ = [&](u32 reg, s32 v) { put(at(u32(R[reg]) << 2), (u16)(s16)v); };
  s32 in[2];
  for (int c = 0; c < 2; c++) {
    const s16* src = &down[c][(resample - 39) & 63]; s32 sum = 0x4000 * src[19];
    for (int i = 0; i < 20; i++) sum += Fir[i] * src[i * 2];
    in[c] = clamp16(sum >> 15);
  }
  enum { FBA, FBB, IIR, CA, CB, CC, CD_, COEF, ALPHA, FBX, DA0, DA1, SA0, SA1, SB0, SB1, IA0, IA1, DB0, DB1, SC0, SC1, SD0, SD1, IB1, IB0, MA0, MA1, MB0, MB1, INL, INR };
  if (regs[0xd5] & 0x80) {
    u32 srcA[] = {IA0, IA1}, srcB[] = {IB0, IB1}, dstA[] = {DA0, DA1}, dstB[] = {DB0, DB1}, inc[] = {INL, INR}; s32 a[2], b[2];
    auto iir = [&](s32 input, u32 dst) {
      s32 old = back(dst), k = K(IIR), rest = k == -32768 ? (old == -32768 ? 0 : old * -65536) : old * (32768 - k);
      return (s32)clamp16(((input * k >> 14) + (rest >> 14)) >> 1);
    };
    for (int c = 0; c < 2; c++) {
      a[c] = clamp16((rdr(srcA[c]) * K(COEF) >> 15) + (in[c] * K(inc[c]) >> 15)); b[c] = clamp16((rdr(srcB[c]) * K(COEF) >> 15) + (in[c] * K(inc[c]) >> 15));
      a[c] = iir(a[c], dstA[c]); b[c] = iir(b[c], dstB[c]);
    }
    for (int c = 0; c < 2; c++) { put_(dstA[c], a[c]); put_(dstB[c], b[c]); }
    s32 acc[2], fa[2], fb[2]; u32 mixA[] = {MA0, MA1}, mixB[] = {MB0, MB1};
    auto behind = [&](u32 reg, u32 off) { return s32((s16)half(at((u32(R[reg]) - u32(R[off])) << 2))); };
    for (u32 c = 0; c < 2; c++) {
      acc[c] = clamp16(((rdr(SA0 + c) * K(CA) >> 14) + (rdr(SB0 + c) * K(CB) >> 14) + (rdr(SC0 + c) * K(CC) >> 14) + (rdr(SD0 + c) * K(CD_) >> 14)) >> 1);
      fa[c] = behind(mixA[c], FBA); fb[c] = behind(mixB[c], FBB);
    }
    for (int c = 0; c < 2; c++) {
      put_(mixA[c], clamp16(acc[c] - (fa[c] * K(ALPHA) >> 15)));
      put_(mixB[c], clamp16((K(ALPHA) * acc[c] >> 15) - (fa[c] * s32((s16)(0x8000 ^ R[ALPHA])) >> 15) - (fb[c] * K(FBX) >> 15)));
    }
  }
  u32 slot = resample >> 1 & 31;
  up[0][slot] = up[0][slot + 32] = s16((rdr(MA0) + rdr(MB0)) >> 1); up[1][slot] = up[1][slot + 32] = s16((rdr(MA1) + rdr(MB1)) >> 1);
  if (++reverbAt >= 0x40000) reverbAt = base;
}

void Spu::reverb(s16 l, s16 r, s32 out[2]) {
  u32 p = resample & 63; s16 in[] = {l, r}; bool odd = resample & 1;
  for (int c = 0; c < 2; c++) down[c][p] = down[c][p + 64] = in[c];
  if (odd) reverbCore();
  for (int c = 0; c < 2; c++) {
    const s16* src = &up[c][((resample - 39) & 63) >> 1]; s32 v = 0;
    if (odd) v = src[9]; else { for (int i = 0; i < 20; i++) v += Fir[i] * src[i]; v = clamp16(v >> 14); }
    out[c] = amplify(v, (s16)regs[0xc2 + c]);
  }
  resample = (resample + 1) & 63;
}

void Spu::sample(s32 cdLeft, s32 cdRight, s16 out[2]) {
  u16 control = regs[0xd5]; s32 sum[2]{}, wet[2]{}, modulation = 0; float mix[2]{}; u32 echo = regs[0xcc] | regs[0xcd] << 16;
  for (u32 n = 0; n < 24; n++) {
    s32 v[2]; float fine[2]; voice(n, modulation, v, fine); modulation = voices[n].last;
    for (int c = 0; c < 2; c++) { sum[c] += v[c]; mix[c] += fine[c]; if (echo >> n & 1) wet[c] += v[c]; }
    if (keyOff >> n & 1 && voices[n].phase != Off && voices[n].phase != Release) enter(n, Release);
    if (keyOn >> n & 1) {
      Voice& k = voices[n]; k.address = (u32(regs[n * 8 + 3]) * 8) & 0x7fff0; k.counter = 0; k.decoded = k.keepRepeat = false; k.delay = 4; k.volume = 0;
      memset(k.history, 0, sizeof k.history); memset(k.previous, 0, sizeof k.previous); memset(k.samples, 0, sizeof k.samples); enter(n, Attack);
    }
  }
  keyOn = keyOff = 0;
  if ((control & 0xc000) != 0xc000) sum[0] = sum[1] = wet[0] = wet[1] = 0, mix[0] = mix[1] = 0;
  static constexpr u8 frequency[] = {0, 84, 140, 180}; u32 fs = control >> 8 & 3, limit = (0x8000u >> (control >> 10 & 15)) << 16;
  noiseCount += 0x10000 + frequency[fs]; if ((noiseCount & 0xffff) >= 210) noiseCount += 0x10000 - frequency[fs];
  if (limit && noiseCount >= limit) { noiseCount %= limit; u32 t = noise >> 10 & 63; noise = noise << 1 | s32((0x9696969669696969ull >> (63 - t)) & 1); }
  clock++;
  s16 cd[] = {clamp16(cdLeft), clamp16(cdRight)};
  put(capture, cd[0]); put(0x400 + capture, cd[1]); put(0x800 + capture, clamp16(voices[1].last)); put(0xc00 + capture, clamp16(voices[3].last));
  capture = (capture + 2) & 0x3ff;
  if (control & 1) for (int c = 0; c < 2; c++) { s32 v = amplify(cd[c], (s16)regs[0xd8 + c]); sum[c] += v; mix[c] += float(v); if (control & 4) wet[c] += v; }
  s32 back[2]; reverb(clamp16(wet[0]), clamp16(wet[1]), back);
  for (int c = 0; c < 2; c++) {
    out[c] = clamp16(amplify(clamp16(sum[c] + back[c]), master[c].level));
    if (clear) {   // loud moments bend towards the limit instead of being cut
      constexpr float Knee = 28000, Room = 32767 - Knee; float x = (mix[c] + float(back[c])) * float(master[c].level) / 32768, size = std::abs(x);
      if (size > Knee) x = std::copysign(Knee + Room * std::tanh((size - Knee) / Room), x); out[c] = (s16)std::lrint(x);
    }
    tick(master[c]);
  }
}

void Spu::push(u16 v) { touch(transfer); put(transfer, v); transfer = (transfer + 2) & 0x7ffff; }
u16 Spu::pull() { touch(transfer); u16 v = half(transfer); transfer = (transfer + 2) & 0x7ffff; return v; }

u16 Spu::read(u32 reg) const {
  u32 i = reg >> 1 & 0x1ff;
  if (i < 0xc0) { const Voice& v = voices[i >> 3]; if ((i & 7) == 6) return (u16)v.volume; if ((i & 7) == 7) return (u16)(v.repeat >> 3); return regs[i]; }
  switch (i) {
  case 0xce: return (u16)ended;
  case 0xcf: return (u16)(ended >> 16);
  case 0xd7: { u16 c = regs[0xd5]; return u16((c & 0x3f) | (irqLine ? 0x40 : 0) | (c & 0x20 ? 0x80 : 0) | ((c & 0x30) == 0x20 ? 0x100 : 0) | ((c & 0x30) == 0x30 ? 0x200 : 0) | (capture >= 0x200 ? 0x800 : 0)); }
  case 0xdc: return (u16)master[0].level;
  case 0xdd: return (u16)master[1].level;
  }
  if (i >= 0x100 && i < 0x130) return (u16)voices[(i - 0x100) >> 1].pan[i & 1].level;
  return regs[i];
}

void Spu::write(u32 reg, u16 value) {
  u32 i = reg >> 1 & 0x1ff; regs[i] = value;
  if (i < 0xc0) {
    Voice& v = voices[i >> 3];
    if ((i & 7) < 2) setSweep(v.pan[i & 1], value);
    else if ((i & 7) == 6) v.volume = (s16)value;
    else if ((i & 7) == 7) { v.repeat = u32(value) * 8; v.keepRepeat = true; }
    return;
  }
  switch (i) {
  case 0xc0: case 0xc1: setSweep(master[i & 1], value); break;
  case 0xc4: keyOn = (keyOn & ~0xffffu) | value; break;
  case 0xc5: keyOn = (keyOn & 0xffff) | u32(value & 255) << 16; break;
  case 0xc6: keyOff = (keyOff & ~0xffffu) | value; break;
  case 0xc7: keyOff = (keyOff & 0xffff) | u32(value & 255) << 16; break;
  case 0xd1: reverbAt = u32(value) << 2; break;
  case 0xd3: transfer = u32(value) * 8; break;
  case 0xd4: push(value); break;
  case 0xd5: if (!(value & 0x40)) irqLine = false; break;
  }
}

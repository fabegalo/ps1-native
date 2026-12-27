// Written from the "Macroblock Decoder" chapter of psx-spx.
#include "mdec.h"
#include <cstring>
#include <algorithm>

namespace {
constexpr u8 Natural[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
  35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
constexpr s32 BlockCycles = 448;        // the value ares uses; psx-spx gives no decoding time
s32 level(u16 v) { return s32(v << 22) >> 22; }
s32 pixel(s32 v) { return std::clamp(v, -128, 127); }
}  // namespace

void Mdec::control(u32 v) {
  if (v >> 31) { bool a = v >> 30 & 1, b = v >> 29 & 1; Mdec fresh; memcpy(fresh.quant, quant, sizeof quant); memcpy(fresh.scale, scale, sizeof scale); *this = std::move(fresh); inEnabled = a; outEnabled = b; return; }
  inEnabled = v >> 30 & 1; outEnabled = v >> 29 & 1;
}

u32 Mdec::status() const {
  bool working = active || busy > 0;
  return u32(!ready()) << 31 | u32(working && !wants()) << 30 | u32(working) << 29 | u32(inEnabled && (!working || wants())) << 28 | u32(outEnabled && ready()) << 27 |
         (command >> 25 & 15) << 23 | 4u << 16 | (working ? (left - 1) & 0xffff : rest);
}

void Mdec::start(u32 w) {
  command = w; rest = 0xffff; in.clear(); inAt = 0;
  switch (w >> 29) {
  case 1: left = w & 0xffff; break;
  case 2: left = w & 1 ? 32 : 16; break;
  case 3: left = 32; break;
  default: left = 0; rest = (u16)w;
  }
  active = left != 0;
}
void Mdec::write(u32 w) {
  if (!active && busy <= 0) { start(w); return; }
  if (!left) { later.push_back(w); return; }              // the next command waits for the current one
  in.push_back((u16)w); in.push_back((u16)(w >> 16)); left--;
  if (command >> 29 == 1) pump();
  else if (!left) {
    if (command >> 29 == 2) for (size_t i = 0; i < in.size() * 2; i++) quant[i >> 6][i & 63] = u8(in[i / 2] >> (i & 1) * 8);
    else for (int i = 0; i < 64; i++) scale[i] = (s16)in[i];
    finish();
  }
}
void Mdec::finish() {
  active = false; in.clear(); inAt = 0;
  while (!later.empty() && (!active || left)) { u32 w = later.front(); later.pop_front(); write(w); }
}
void Mdec::pump() {
  if (!active || !idle()) return;
  if (macroblock()) { decoded++; busy = BlockCycles * (command >> 28 & 1 ? 6 : 1); if (inAt > 4096) { in.erase(in.begin(), in.begin() + (std::ptrdiff_t)inAt); inAt = 0; } }
  else if (!left) finish();
}
bool Mdec::advance(u32 cycles) {
  if (busy <= 0 || (busy -= (s32)cycles) > 0) return false;
  out.swap(made); outAt = 0; return true;
}

u32 Mdec::dma() { if (!ready()) return 0; u32 v = out[outAt++]; if (!ready()) pump(); return v; }
u32 Mdec::read() {
  if (!ready()) return 0;
  u32 v, n = (u32)outAt, row = u32(out.size()) / 64;       // words in one row of an 8x8 colour block
  if (command >> 28 & 1) { u32 b = n / (row * 8), y = n / row % 8, x = n % row; v = out[((b >> 1) * 8 + y) * row * 2 + (b & 1) * row + x]; } else v = out[n];
  outAt++; if (!ready()) pump(); return v;
}

// Run-length decoding, dequantisation and the inverse transform of one block. False when the input ends inside it.
bool Mdec::block(size_t& at, const u8* table, s32* pixels) const {
  s32 c[64]{}, half[64]; u16 n;
  do { if (at >= in.size()) return false; n = in[at++]; } while (n == 0xfe00);
  u32 q = n >> 10, k = 0; s32 v = q ? level(n) * table[0] : level(n) * 2;
  for (;;) {
    c[q ? Natural[k] : k] = std::clamp(v, -0x400, 0x3ff);
    if (at >= in.size()) return false;
    n = in[at++]; if ((k += (n >> 10) + 1) > 63) break;
    v = q ? (level(n) * table[k] * s32(q) + 4) >> 3 : level(n) * 2;
  }
  // Two passes with the uploaded table, of which the decoder uses the upper 13 bits.
  for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) { s32 s = 0; for (int z = 0; z < 8; z++) s += c[y + z * 8] * (scale[x + z * 8] >> 3); half[x + y * 8] = s; }
  for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
    s64 s = 0; for (int z = 0; z < 8; z++) s += s64(half[y + z * 8]) * (scale[x + z * 8] >> 3);
    pixels[x + y * 8] = pixel(s32(u32((s + (1 << 25)) >> 26) << 23) >> 23);
  }
  return true;
}

bool Mdec::macroblock() {
  size_t at = inAt; u32 depth = command >> 27 & 3, flip = command >> 26 & 1 ? 0 : 0x80; s32 y[64];
  made.clear();
  if (depth < 2) {
    if (!block(at, quant[0], y)) return false;
    u32 bits = depth ? 8 : 4, word = 0, n = 0;
    for (s32 v : y) { u32 b = (u32(v) & 0xff) ^ flip; word |= (depth ? b : b >> 4) << n; if ((n += bits) == 32) { made.push_back(word); word = n = 0; } }
    inAt = at; return true;
  }
  s32 cr[64], cb[64]; u8 rgb[16][16][3];
  if (!block(at, quant[1], cr) || !block(at, quant[1], cb)) return false;
  for (int b = 0; b < 4; b++) {
    if (!block(at, quant[0], y)) return false;
    for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) {
      int px = i + (b & 1) * 8, py = j + (b >> 1) * 8, n = px / 2 + py / 2 * 8; s32 l = y[i + j * 8], r = cr[n], u = cb[n]; u8* o = rgb[py][px];
      o[0] = u8(pixel(l + ((359 * r + 128) >> 8)) ^ flip); o[1] = u8(pixel(l + ((-88 * u - 183 * r + 128) >> 8)) ^ flip); o[2] = u8(pixel(l + ((454 * u + 128) >> 8)) ^ flip);
    }
  }
  if (depth == 2) { made.resize(192); memcpy(made.data(), rgb, 768); }
  else {
    u32 top = command >> 25 & 1 ? 0x8000 : 0; const u8* p = rgb[0][0]; auto half = [&] { u32 v = p[0] >> 3 | (p[1] >> 3) << 5 | (p[2] >> 3) << 10 | top; p += 3; return v; };
    for (int i = 0; i < 128; i++) { u32 a = half(); made.push_back(a | half() << 16); }
  }
  inAt = at; return true;
}

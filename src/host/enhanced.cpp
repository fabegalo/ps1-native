#include "enhanced.h"
#include "shaders/compiled.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>

namespace {
constexpr u32 Textured = 1u << 9, Raw = 1u << 10, SetMask = 1u << 11, OnlyOpaque = 1u << 12, OnlySemi = 1u << 13, Restore = 1u << 14, Semi = 1u << 15, Copied = 1u << 31;
constexpr u32 Dithered = 1u << 20, Smooth = 1u << 21, Samples = 22, Pattern = 1u << 24, Grown = 1u << 25;     // beside the texture window
constexpr u32 Everywhere = 0xff00ff00, FirstNumber = 0x00800000, LastNumber = 0x3f7ffff0;   // the numbers are depths between 0 and 1
constexpr SDL_Rect All{0, 0, 1024, 512};

// A game may draw its own black bars inside the display. Look for a matching pair of completely black
// bands ending in two long edges. A bright object on a dark background must still have its glow.
u32 letterbox(const Gpu& gpu, const Gpu::Display& d) {
  if (d.deep || d.height < 64 || d.width < 64) return 0;
  auto lit = [&](u32 y) {
    const u16* row = &gpu.vram[((d.y + y) & 511) * 1024];
    u32 n = 0;
    for (u32 x = 0; x < d.width; x++) n += (row[(d.x + x) & 1023] & 0x7fff) != 0;
    return n;
  };
  for (u32 y = 0; y < d.height / 4; y++) {
    const u32 top = lit(y), bottom = lit(d.height - y - 1);
    if (top || bottom) return y >= 2 && std::min(top, bottom) * 3 >= d.width ? y : 0;
  }
  return 0;
}

u64 columns(u32 x, u32 w) { u64 m = 0; for (u32 i = x >> 4; i <= (x + w - 1) >> 4; i++) m |= u64(1) << (i & 63); return m; }
template<class F> void rows(u32 y, u32 h, F f) { for (u32 i = y >> 4; i <= (y + h - 1) >> 4; i++) f(i & 31); }
// Splits an area where it passes the edges of video memory.
template<class F> void pieces(u32 x, u32 y, u32 w, u32 h, F f) {
  for (u32 j = 0, n; j < h; j += n) { u32 py = (y + j) & 511; n = std::min(h - j, 512 - py);
    for (u32 i = 0, m; i < w; i += m) { u32 px = (x + i) & 1023; m = std::min(w - i, 1024 - px); f(px, py, m, n, i, j); } }
}
}  // namespace

std::unique_ptr<Enhanced> Enhanced::create(Gpu& gpu, SDL_Window* window, u32 scale, const std::string& driver, std::string& error) {
  std::unique_ptr<Enhanced> e(new Enhanced(gpu, window, std::clamp(scale, 1u, 16u)));
  if (!e->start(driver, error)) return nullptr;
  if (scale) gpu.follower = e.get(), gpu.precise = &e->exact; return e;
}

Enhanced::~Enhanced() {
  if (gpu.follower == this) gpu.follower = nullptr, gpu.precise = nullptr;
  if (!device) return;
  SDL_WaitForGPUIdle(device);
  for (auto* p : pipelines) SDL_ReleaseGPUGraphicsPipeline(device, p);
  for (auto* p : {toWindow, toMemory, tubeToWindow, tubeToMemory, sending, receiving, glowing, filming, toStage, tubeToStage, growing, blooming, finishToWindow, finishToMemory, finishToLight}) SDL_ReleaseGPUGraphicsPipeline(device, p);
  for (auto& w : worlds) release(w);
  for (auto* t : {memory, picture, finer, mask, before, leanBefore, signal, light, glow, frame, stage, small, halo[0], halo[1]}) SDL_ReleaseGPUTexture(device, t);
  for (auto* s : {drawPoint, drawPixel, corner, screenPixel, tubePixel, finishPixel}) SDL_ReleaseGPUShader(device, s);
  SDL_ReleaseGPUSampler(device, nearest); SDL_ReleaseGPUSampler(device, smooth);
  SDL_ReleaseGPUBuffer(device, points); SDL_ReleaseGPUTransferBuffer(device, pointsOut); SDL_ReleaseGPUTransferBuffer(device, pixelsOut);
  if (window) SDL_ReleaseWindowFromGPUDevice(device, window);
  SDL_DestroyGPUDevice(device);
}

bool Enhanced::start(const std::string& driver, std::string& error) {
  auto failed = [&](const char* what) { error = std::string(what) + ": " + SDL_GetError(); return false; };
  device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXBC | SDL_GPU_SHADERFORMAT_MSL, false, driver.empty() ? nullptr : driver.c_str());
  if (!device) return failed("no graphics card for the enhanced picture");
  if (window) {
    if (!SDL_ClaimWindowForGPUDevice(device, window)) { window = nullptr; return failed("the graphics card cannot show the window"); }
  }
  padded = SDL_strcmp(SDL_GetGPUDeviceDriver(device), "metal") != 0;
  auto formats = SDL_GetGPUShaderFormats(device);
  struct Code { const Uint8* data; size_t size; };
  auto shader = [&](Code spv, Code dxbc, Code metal, u32 textures, u32 uniforms) {
    SDL_GPUShaderCreateInfo i{}; Code c = formats & SDL_GPU_SHADERFORMAT_SPIRV ? spv : formats & SDL_GPU_SHADERFORMAT_DXBC ? dxbc : metal;
    i.code = c.data; i.code_size = c.size; i.format = formats & SDL_GPU_SHADERFORMAT_SPIRV ? SDL_GPU_SHADERFORMAT_SPIRV : formats & SDL_GPU_SHADERFORMAT_DXBC ? SDL_GPU_SHADERFORMAT_DXBC : SDL_GPU_SHADERFORMAT_MSL;
    i.entrypoint = i.format == SDL_GPU_SHADERFORMAT_MSL ? "main0" : "main"; i.stage = textures ? SDL_GPU_SHADERSTAGE_FRAGMENT : SDL_GPU_SHADERSTAGE_VERTEX;
    i.num_samplers = textures; i.num_uniform_buffers = uniforms; return SDL_CreateGPUShader(device, &i);
  };
  #define CODE(name) {name##_spv, sizeof name##_spv}, {name##_dxbc, sizeof name##_dxbc}, {name##_metal, sizeof name##_metal}
  drawPoint = shader(CODE(picture_vert), 0, 0); drawPixel = shader(CODE(picture_frag), 2, 0);
  corner = shader(CODE(screen_vert), 0, 0); screenPixel = shader(CODE(screen_frag), 2, 1); tubePixel = shader(CODE(tube_frag), 2, 1); finishPixel = shader(CODE(finish_frag), 2, 1);
  SDL_GPUShader *gf = shader(CODE(signal_frag), 2, 1), *rf = shader(CODE(receiver_frag), 1, 1), *lf = shader(CODE(glow_frag), 1, 1), *ff = shader(CODE(film_frag), 2, 1), *uf = shader(CODE(upscale_frag), 1, 1), *bf = shader(CODE(bloom_frag), 1, 1);
  #undef CODE
  bool ok = drawPoint && drawPixel && corner && screenPixel && tubePixel && finishPixel && gf && rf && lf && ff && uf && bf;
  constexpr auto Exact = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, Wide = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
  if (ok) ok = (toMemory = screenPipeline(screenPixel, Exact)) && (tubeToMemory = screenPipeline(tubePixel, Exact)) && (finishToMemory = screenPipeline(finishPixel, Exact))
    && (toStage = screenPipeline(screenPixel, Wide)) && (tubeToStage = screenPipeline(tubePixel, Wide)) && (growing = screenPipeline(uf, Wide)) && (blooming = screenPipeline(bf, Wide)) && (finishToLight = screenPipeline(finishPixel, Wide)) && (sending = screenPipeline(gf, Wide)) && (receiving = screenPipeline(rf, Wide)) && (glowing = screenPipeline(lf, Wide)) && (filming = screenPipeline(ff, Wide));
  if (ok && window) ok = windowPipelines(), output(false);
  for (auto* s : {gf, rf, lf, ff, uf, bf}) if (s) SDL_ReleaseGPUShader(device, s);
  if (!ok) return failed("cannot prepare the enhanced picture");

  auto texture = [&](SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, u32 w, u32 h) { SDL_GPUTextureCreateInfo i{}; i.format = format; i.usage = usage; i.width = w; i.height = h; i.layer_count_or_depth = i.num_levels = 1; return SDL_CreateGPUTexture(device, &i); };
  memory = texture(SDL_GPU_TEXTUREFORMAT_R16_UINT, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1024, 512);
  constexpr auto Both = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
  // A card that has no room for the size asked for gets the next smaller one.
  for (;; scale /= 2) {
    picture = texture(Exact, Both, 1024 * scale, 512 * scale); before = texture(Exact, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1024 * scale, 512 * scale);
    if ((picture && before && targets(1)) || scale == 1) break;
    for (auto** t : {&picture, &before}) { SDL_ReleaseGPUTexture(device, *t); *t = nullptr; }
  }
  signal = texture(Wide, Both, 1024, 576); light = texture(Wide, Both, 1024, 576); glow = texture(Wide, Both, 160, 120); frame = texture(Wide, Both, 1024, 576); for (auto*& t : halo) t = texture(Wide, Both, 160, 120);
  SDL_GPUSamplerCreateInfo s{}; nearest = SDL_CreateGPUSampler(device, &s); s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR; smooth = SDL_CreateGPUSampler(device, &s);
  if (!memory || !picture || !before || !mask || !signal || !light || !glow || !frame || !halo[0] || !halo[1] || !nearest || !smooth) return failed("not enough graphics memory for the enhanced picture");
  newStep(); return true;
}

SDL_GPUGraphicsPipeline* Enhanced::screenPipeline(SDL_GPUShader* fragment, SDL_GPUTextureFormat format) {
  SDL_GPUColorTargetDescription target{format, {}}; SDL_GPUGraphicsPipelineCreateInfo i{}; i.vertex_shader = corner; i.fragment_shader = fragment; i.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  i.target_info.color_target_descriptions = &target; i.target_info.num_color_targets = 1; return SDL_CreateGPUGraphicsPipeline(device, &i);
}

bool Enhanced::windowPipelines() {
  const auto format = SDL_GetGPUSwapchainTextureFormat(device, window); bool ok = true;
  struct { SDL_GPUGraphicsPipeline*& to; SDL_GPUShader* pixel; } all[] = {{toWindow, screenPixel}, {tubeToWindow, tubePixel}, {finishToWindow, finishPixel}};
  for (auto& p : all) { SDL_ReleaseGPUGraphicsPipeline(device, p.to); ok &= (p.to = screenPipeline(p.pixel, format)) != nullptr; } return ok;
}

bool Enhanced::output(bool hdr) {
  if (!window) return !hdr;
  const auto about = SDL_GetWindowProperties(window);
  const bool bright = hdr && SDL_GetBooleanProperty(about, SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN, false) && SDL_WindowSupportsGPUSwapchainComposition(device, window, SDL_GPU_SWAPCHAINCOMPOSITION_HDR_EXTENDED_LINEAR);
  white = bright ? std::max(SDL_GetFloatProperty(about, SDL_PROP_WINDOW_SDR_WHITE_LEVEL_FLOAT, 1), 0.1f) : 0; headroom = std::clamp(SDL_GetFloatProperty(about, SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1), 1.f, 3.f);
  const auto form = bright ? SDL_GPU_SWAPCHAINCOMPOSITION_HDR_EXTENDED_LINEAR : SDL_GPU_SWAPCHAINCOMPOSITION_SDR, was = SDL_GetGPUSwapchainTextureFormat(device, window) == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT ? SDL_GPU_SWAPCHAINCOMPOSITION_HDR_EXTENDED_LINEAR : SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
  // The session keeps the console's own pace, so showing a frame must not wait for the monitor. The newest picture is shown at the next scan and never in the middle of one:
  // many screens that can vary their rate have it turned off, and pictures handed over at once were then cut in two by a horizontal line.
  using Mode = SDL_GPUPresentMode;
  for (Mode mode : {SDL_GPU_PRESENTMODE_MAILBOX, SDL_GPU_PRESENTMODE_IMMEDIATE, SDL_GPU_PRESENTMODE_VSYNC}) if (SDL_WindowSupportsGPUPresentMode(device, window, mode) && SDL_SetGPUSwapchainParameters(device, window, form, mode)) break;
  if (form != was) { SDL_WaitForGPUIdle(device); if (!windowPipelines()) return false; }
  return bright == hdr;
}

SDL_GPUTexture* Enhanced::surface(SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, u32 count, u32 scale) {
  SDL_GPUTextureCreateInfo i{}; i.format = format; i.usage = usage; i.width = 1024 * scale; i.height = 512 * scale; i.layer_count_or_depth = i.num_levels = 1;
  i.sample_count = count >= 4 ? SDL_GPU_SAMPLECOUNT_4 : count == 2 ? SDL_GPU_SAMPLECOUNT_2 : SDL_GPU_SAMPLECOUNT_1; return SDL_CreateGPUTexture(device, &i);
}
void Enhanced::release(World& w) { for (auto* t : {w.picture, w.mask, w.finer}) SDL_ReleaseGPUTexture(device, t); w = {}; }

void Enhanced::smoothness(u32 rate) {
  if (gpu.follower != this) return;
  // The card gets a whole picture of the game and those before it at once, and little to do afterwards. With only two waiting for it the next ones were not shown at all.
  if (window && bool(rate) != bool(motion.rate)) SDL_SetGPUAllowedFramesInFlight(device, rate ? 3 : 2);
  // Each picture in between is drawn as often as the game's own. At 16 times that is far more than a screen can show, and three of them kept the
  // graphics card from being ready in time. They get what the screen shows. All of them together take up to 2 GB.
  if (const u32 is = fitting(); is != lean) { for (auto& w : worlds) release(w); worlds.clear(); SDL_ReleaseGPUTexture(device, leanBefore); leanBefore = nullptr; lean = is; }
  const u64 one = u64(1024 * lean) * (512 * lean) * (samples > 1 ? 4 + 8 * samples : 8);
  motion.clear(); motion.rate = rate; motion.most = rate ? u32(std::clamp<u64>((u64(2) << 30) / one, 1, 5)) : 0;
  if (batch.empty() && uploads.empty()) grow();
}

// The size of the pictures in between: at least one pixel for each one of the screen.
u32 Enhanced::fitting() const {
  if (scale <= 8) return scale;
  int w = 0, h = 0; return window && SDL_GetWindowSizeInPixels(window, &w, &h) && h > 240 * 8 ? std::min(scale, 12u) : 8;
}

// Makes room for the pictures in between, with nothing left to draw. A new one starts as the game's own picture.
void Enhanced::grow() {
  if (motion.rate && fitting() != lean) return smoothness(motion.rate);          // the window went to a larger or smaller screen
  // Most games finish a picture every second time. Room for that is made at once, because making it later is seen as a pause.
  const u32 need = motion.rate ? std::max(motion.needed(), std::min(motion.most, motion.rate * 2 - 1)) : 0; idle = need < worlds.size() ? idle + 1 : 0;
  if (idle > 300) { while (worlds.size() > need) release(worlds.back()), worlds.pop_back(); idle = 0; }
  bool fresh_ = false;
  while (worlds.size() < need) {
    World w; w.picture = surface(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, 1, lean); w.mask = surface(SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, samples, lean);
    if (samples > 1) w.finer = surface(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, samples, lean);
    if (lean != scale && !leanBefore) leanBefore = surface(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, 1, lean);
    if (!w.picture || !w.mask || (samples > 1 && !w.finer) || (lean != scale && !leanBefore)) { release(w); motion.most = u32(worlds.size()); break; }
    w.born = fresh_ = true; worlds.push_back(w);
  }
  if (fresh_) { sample(0, 0, 1024, 512); copies.push_back({0, 0, 1024, 512}); Tiles was; SDL_memcpy(was, dirty, sizeof was); whole(Restore | Copied, 0, 0, 1024, 512, 0, 0, 0, 0); SDL_memcpy(dirty, was, sizeof was); newStep(); }
}

// What the commands are drawn with and on. Everything stays as it was when the card cannot do it.
bool Enhanced::targets(u32 count) {
  const auto rate = count >= 4 ? SDL_GPU_SAMPLECOUNT_4 : count == 2 ? SDL_GPU_SAMPLECOUNT_2 : SDL_GPU_SAMPLECOUNT_1;
  SDL_GPUGraphicsPipeline* made[Pipelines]{}; SDL_GPUTexture *newMask = nullptr, *newFiner = nullptr;
  auto give = [&] { for (auto* p : made) SDL_ReleaseGPUGraphicsPipeline(device, p); SDL_ReleaseGPUTexture(device, newMask); SDL_ReleaseGPUTexture(device, newFiner); return false; };
  for (auto format : {SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREFORMAT_D32_FLOAT}) if (count > 1 && !SDL_GPUTextureSupportsSampleCount(device, format, rate)) return false;
  const SDL_GPUVertexBufferDescription buffer{0, sizeof(Point), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
  const SDL_GPUVertexAttribute inputs[] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Point, x)}, {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Point, r)},
    {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Point, u)}, {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT4, offsetof(Point, how)},
    {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Point, side)}, {5, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Point, side) + sizeof(Side)}, {6, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Point, side) + 2 * sizeof(Side)},
    {7, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT4, offsetof(Point, beside)}, {8, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT2, offsetof(Point, beside) + 4 * sizeof(u32)}};
  for (u32 n = 0; n < Pipelines; n++) {
    SDL_GPUColorTargetDescription target{SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, {}}; auto& b = target.blend_state; b.enable_blend = true;
    b.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE; b.dst_color_blendfactor = n & Subtract ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_SRC_ALPHA; b.color_blend_op = n & Subtract ? SDL_GPU_BLENDOP_REVERSE_SUBTRACT : SDL_GPU_BLENDOP_ADD;
    b.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE; b.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO; b.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    b.enable_color_write_mask = n == MaskOnly; b.color_write_mask = 0;
    SDL_GPUGraphicsPipelineCreateInfo i{}; i.vertex_shader = drawPoint; i.fragment_shader = drawPixel; i.vertex_input_state = {&buffer, 1, inputs, 9}; i.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    i.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL; i.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE; i.rasterizer_state.enable_depth_clip = true;
    i.depth_stencil_state.enable_depth_test = i.depth_stencil_state.enable_depth_write = true; i.depth_stencil_state.compare_op = n < MaskOnly && n & Checked ? SDL_GPU_COMPAREOP_LESS_OR_EQUAL : SDL_GPU_COMPAREOP_ALWAYS;
    i.target_info.color_target_descriptions = &target; i.target_info.num_color_targets = 1; i.target_info.has_depth_stencil_target = true; i.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    i.multisample_state.sample_count = rate; if (!(made[n] = SDL_CreateGPUGraphicsPipeline(device, &i))) return give();
  }
  if (!(newMask = surface(SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, count, scale)) || (count > 1 && !(newFiner = surface(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, count, scale)))) return give();
  for (u32 n = 0; n < Pipelines; n++) std::swap(made[n], pipelines[n]);
  std::swap(newMask, mask); std::swap(newFiner, finer); samples = count; give(); for (auto& w : worlds) release(w); worlds.clear(); if (motion.rate) { batch.clear(); uploads.clear(); smoothness(motion.rate); } return true;
}

bool Enhanced::edges(bool smooth) {
  // At 8 times the picture is made smaller to fit most screens, which already blends the edges, and four samples would need a gigabyte. At 16 no more are needed.
  if (gpu.follower != this || scale > 8 || smooth == (samples > 1)) return true;
  if (auto* commands = SDL_AcquireGPUCommandBuffer(device)) { run(commands); SDL_SubmitGPUCommandBuffer(commands); }
  bool ok = false; if (!smooth) ok = targets(1); else for (u32 n = scale > 4 ? 2 : 4; n > 1 && !ok; n /= 2) ok = targets(n);
  if (!ok) return false;
  // The new surfaces start with the picture of before, and with the mask bits of the original memory.
  fresh = true; sample(0, 0, 1024, 512); copies.push_back({0, 0, 1024, 512}); Tiles was; SDL_memcpy(was, dirty, sizeof was); whole(Restore | Copied, 0, 0, 1024, 512, 0, 0, 0, 0); SDL_memcpy(dirty, was, sizeof was); return true;
}

std::string Enhanced::describe() const {
  return (gpu.follower == this ? "enhanced " + std::to_string(scale) + (samples > 1 ? "x with " + std::to_string(samples) + " samples on " : "x on ") : std::string("original on ")) + SDL_GetGPUDeviceDriver(device);
}

void Enhanced::newStep() {
  if (step.empty() || !batch.empty() || !uploads.empty()) step.push_back({(u32)uploads.size(), (u32)copies.size(), (u32)batch.size()});
  for (u32 i = 0; i < 32; i++) sampled[i] = painted[i] = 0;
}

// Brings an area of the original memory to the graphics card before something reads it. What was drawn earlier must
// still see the older contents, so an area that was already read starts a new step.
void Enhanced::sample(u32 x, u32 y, u32 w, u32 h) {
  const u64 m = columns(x, w); const size_t begin = uploads.size(); bool again = false;
  rows(y, h, [&](u32 r) { again |= (dirty[r] & m & sampled[r]) != 0; });
  if (again) newStep();
  u32 last = 32; u64 run = 0; size_t from = begin;
  rows(y, h, [&](u32 r) {
    u64 need = dirty[r] & m; dirty[r] &= ~need; sampled[r] |= m; if (!need) return;
    if (need == run && r == last + 1) { for (size_t i = from; i < uploads.size(); i++) uploads[i].h += 16; } else {
      from = uploads.size();
      for (u32 c = 0; c < 64;) { if (!(need >> c & 1)) { c++; continue; } u32 e = c; while (e < 64 && need >> e & 1) e++; uploads.push_back({0, c * 16, r * 16, (e - c) * 16, 16}); c = e; }
    }
    run = need; last = r;
  });
  for (size_t i = begin; i < uploads.size(); i++) {
    auto& u = uploads[i]; const u32 pitch = rowLength(u.w); const size_t at = (pixels.size() + 255) & ~size_t(255);   // the alignment Direct3D copies without a detour
    pixels.resize(at + size_t(pitch) * u.h); u.offset = (u32)at;
    for (u32 j = 0; j < u.h; j++) memcpy(&pixels[at + size_t(j) * pitch], &gpu.vram[(u.y + j) * 1024 + u.x], u.w * 2);
    uploaded += u.w * u.h;
  }
}

void Enhanced::sampleTexture(const Draw& d, u32 u0, u32 v0, u32 u1, u32 v1) {
  u32 depth = std::min(d.page >> 7 & 3, 2u), shift = 2 - depth, base = (d.page & 15) * 64, top = (d.page >> 4 & 1) * 256;
  if (d.window & 0x3ff) { u0 = v0 = 0; u1 = v1 = 255; }
  // The palette first: when either starts a new step, both must be read in it.
  for (int pass = 0; pass < 2; pass++) {
    size_t was = step.size();
    if (depth < 2) sample((d.clut & 63) * 16, d.clut >> 6 & 511, depth ? 256 : 16, 1);
    sample(base + (u0 >> shift), top + v0, (u1 >> shift) - (u0 >> shift) + 1, v1 - v0 + 1);
    if (step.size() == was) break;
  }
}

// Notes that the original changes an area. False when nothing of it can be seen.
bool Enhanced::touch(const SDL_Rect& b) {
  if (b.w <= 0 || b.h <= 0) return false;
  const u64 m = columns((u32)b.x, (u32)b.w); rows((u32)b.y, (u32)b.h, [&](u32 r) { dirty[r] |= m; painted[r] |= m; }); return true;
}

void Enhanced::add(u32 pipeline, const SDL_Rect& clip, const Point* p, u32 count) {
  if (batch.size() == step.back().batches || batch.back().pipeline != pipeline || SDL_memcmp(&batch.back().clip, &clip, sizeof clip) || alone) batch.push_back({pipeline, clip, (u32)list.size(), 0});
  batch.back().count += count; list.insert(list.end(), p, p + count);
}

void Enhanced::emit(const Draw& d, const Vertex* corners, u32 many, Point* p, u32 count, u32 limits, u32 filter) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (u32 i = 0; i < count; i++) { x0 = std::min(x0, p[i].x); y0 = std::min(y0, p[i].y); x1 = std::max(x1, p[i].x); y1 = std::max(y1, p[i].y); }
  if (filter & Grown) x0 -= Reach * 2, y0 -= Reach * 2, x1 += Reach * 2, y1 += Reach * 2;
  s32 l = std::max(d.left, (s32)std::floor(x0)), t = std::max(d.top, (s32)std::floor(y0)), r = std::min(d.right + 1, (s32)std::ceil(x1)), b = std::min(d.bottom + 1, (s32)std::ceil(y1));
  if (motion.rate) motion.shown(gpu.display());
  if (r <= l || b <= t) { if (motion.rate) motion.shape(d, corners, many, Motion::None, Motion::None); return; }
  if (d.textured) sampleTexture(d, limits & 255, limits >> 16 & 255, limits >> 8 & 255, limits >> 24);
  touch({l, t, r - l, b - t}); drawn++; rows((u32)t, u32(b - t), [&](u32 n) { const u64 m = columns((u32)l, u32(r - l)); shapes[n] |= m; film[n] &= ~m; });
  if (d.mask & 2) number++;
  u32 first = Motion::None, twice = Motion::None;
  const u32 kind = d.page >> 5 & 3, check = d.mask & 2 ? Checked : 0;
  const u32 flags = (d.page & 0x1ff) | (d.textured ? Textured : 0) | (d.raw ? Raw : 0) | (d.mask & 1 ? SetMask : 0) | (d.semi ? Semi : 0) | (d.clut & 0x7fff) << 16;
  const SDL_Rect clip{d.left, d.top, d.right + 1 - d.left, d.bottom + 1 - d.top};
  if (wide.aspect && hud.other(d)) gather(true);
  const bool over = letters && (!d.placed || held) && hud.over(); alone = over && hud.narrow(d);     // its area may have to move with it
  // Small steps of a flat translucent colour do nothing on the original, and games repeat them on the same picture.
  for (u32 i = 0; i < count; i++) if (d.semi && d.flat && !d.textured) for (float* c : {&p[i].r, &p[i].g, &p[i].b}) *c = float(u32(*c) & 0xf8);
  auto put = [&](u32 pipeline, u32 extra) { for (u32 i = 0; i < count; i++) { p[i].how[0] = flags | extra; p[i].how[1] = d.window | (d.dithered ? Dithered : 0) | (dither ? Pattern : 0) | filter | (filter & Smooth && samples > 1 ? samples / 2 << Samples : 0); p[i].how[2] = limits; p[i].how[3] = number; } add(pipeline, clip, p, count); (first == Motion::None ? first : twice) = u32(list.size()) - count; if (over) hud.flat(d, u32(list.size()) - count, count, u32(batch.size()) - 1, std::max(x0, float(d.left)), y0, std::min(x1, float(d.right + 1)), y1, letter); };
  auto follow = [&] { if (motion.rate) motion.shape(d, corners, many, first, twice); };
  if (!d.semi || kind != 2) { put(check, 0); return follow(); }
  // Subtraction needs its own blending. Texels without the translucent bit are drawn first; the two never meet.
  if (d.textured) put(check, OnlyOpaque);
  put(check | Subtract, OnlySemi); follow();
}

void Enhanced::triangle(const Draw& drawn_, const Vertex (&given)[3]) {
  Draw d = drawn_; Vertex v[3] = {given[0], given[1], given[2]};
  if (d.placed && wide.aspect) {
    if (hud.other(d)) gather(true);
    // The unit may have changed between wide and 4:3 while the game was calculating this picture. All of it gets the shape of its first part.
    if (const auto kind = d.room ? Form::Made : Form::Plain; d.sure && wide.turning()) {
      if (form == Form::None) form = kind;
      if (form != kind && hud.any()) { const float part = 4 / (3 * wide.aspect), by = d.room ? 1 / part : part, middle = hud.middle(); for (auto& p : v) p.x = middle + (p.x - middle) * by; d.room = !d.room; }
    }
  }
  wide.triangle(d, v); held = d.placed && wide.aspect && hud.scene(d, v, d.room); letter = false;
  float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y); if (area == 0) return;
  Point p[3]; u32 limits = Everywhere; float su = 0, sv = 0; bool soft = false, fine = false;
  if (d.textured) {
    // The original reads the texel at the start of each pixel and adds half. This moves the coordinates so that a
    // larger pixel shows the same texel all over when texels and pixels have the same size, also in mirrored pictures.
    auto shift = [&](float a, float b, float c) {
      float dx = ((b - a) * (v[2].y - v[0].y) - (c - a) * (v[1].y - v[0].y)) / area, dy = ((v[1].x - v[0].x) * (c - a) - (v[2].x - v[0].x) * (b - a)) / area;
      return 0.5f - 0.5f * (std::clamp(dx, -1.f, 1.f) + std::clamp(dy, -1.f, 1.f));
    };
    for (auto& p : v) fine |= p.w != 1 || p.x != std::floor(p.x) || p.y != std::floor(p.y);
    if (blend || (wide.aspect && !d.placed)) {
      // Stretched, turned and 3D textures have the middle of a texel at each corner. Flat art has a texel for each pixel, and keeps its place.
      auto one = [&](float a, float b, float c) {
        float dx = std::abs(((b - a) * (v[2].y - v[0].y) - (c - a) * (v[1].y - v[0].y)) / area), dy = std::abs(((v[1].x - v[0].x) * (c - a) - (v[2].x - v[0].x) * (b - a)) / area);
        return std::abs(dx + dy - 1) < 0.03f && std::min(dx, dy) < 0.03f;
      };
      soft = fine || !one(v[0].u, v[1].u, v[2].u) || !one(v[0].v, v[1].v, v[2].v); letter = !soft; soft &= blend;
    }
    if (!soft && v[0].w == 1 && v[1].w == 1 && v[2].w == 1) { su = shift(v[0].u, v[1].u, v[2].u); sv = shift(v[0].v, v[1].v, v[2].v); } else su = sv = 0.5f;   // in perspective the step changes along the surface
    auto [u0, u1] = std::minmax({v[0].u, v[1].u, v[2].u}); auto [v0, v1] = std::minmax({v[0].v, v[1].v, v[2].v});
    // The right and bottom edges are not drawn, so flat art never shows the texel there. It belongs to another picture and may not be blended in.
    if (blend && !soft) {
      auto rises = [&](float a, float b, float c) { return ((b - a) * ((v[2].y - v[0].y) - (v[2].x - v[0].x)) + (c - a) * ((v[1].x - v[0].x) - (v[1].y - v[0].y))) / area > 0; };
      if (u1 > u0) (rises(v[0].u, v[1].u, v[2].u) ? u1 : u0) += rises(v[0].u, v[1].u, v[2].u) ? -1 : 1;
      if (v1 > v0) (rises(v[0].v, v[1].v, v[2].v) ? v1 : v0) += rises(v[0].v, v[1].v, v[2].v) ? -1 : 1;
    }
    else if (soft || fine) {   // the finer edge of a 3D shape would show a part of texels that the console leaves out
      if (d.hidden & 1 && u1 - u0 > 1) u0++; if (d.hidden & 2 && u1 - u0 > 1) u1--;
      if (d.hidden & 4 && v1 - v0 > 1) v0++; if (d.hidden & 8 && v1 - v0 > 1) v1--;
    }
    limits = u32(u0) | u32(u1) << 8 | u32(v0) << 16 | u32(v1) << 24;
  }
  for (int i = 0; i < 3; i++) p[i] = {v[i].x, v[i].y, v[i].w, v[i].r, v[i].g, v[i].b, v[i].u + su, v[i].v + sv, {}};
  emit(d, v, 3, p, 3, limits, (blend ? Smooth : 0) | (d.placed && !d.semi ? Grown : 0));
}

void Enhanced::quad(const Draw& d, const Vertex (&v)[4]) {
  wide.quad(d, v); letter = d.textured;
  Point p[6]; const int order[] = {0, 1, 2, 1, 2, 3};
  for (int i = 0; i < 6; i++) { auto& s = v[order[i]]; p[i] = {s.x, s.y, 1, s.r, s.g, s.b, s.u, s.v, {}}; }
  u32 limits = Everywhere, filter = 0;
  if (blend && d.textured && v[0].u < v[3].u && v[0].v < v[3].v && v[3].u <= 256 && v[3].v <= 256) { limits = u32(v[0].u) | (u32(v[3].u) - 1) << 8 | u32(v[0].v) << 16 | (u32(v[3].v) - 1) << 24; filter = Smooth; }
  emit(d, v, 4, p, 6, limits, filter);
}

// Notes areas that hold pixels written by the game itself, a film or not. Only tiles that are covered all over change.
void Enhanced::settled(u32 x, u32 y, u32 w, u32 h, bool isFilm) {
  pieces(x, y, w, h, [&](u32 px, u32 py, u32 pw, u32 ph, u32, u32) {
    const u32 l = (px + 15) >> 4, r = (px + pw) >> 4, t = (py + 15) >> 4, b = (py + ph) >> 4; if (l >= r || t >= b) return;
    const u64 m = columns(l * 16, (r - l) * 16); for (u32 n = t; n < b; n++) { shapes[n] &= ~m; film[n] = isFilm ? film[n] | m : film[n] & ~m; }
  });
}

// An upright rectangle taken from the original memory, from the picture before a copy, or of one colour.
void Enhanced::whole(u32 flags, u32 x, u32 y, u32 w, u32 h, u32 sx, u32 sy, u32 bits, u32 color, u32 pipeline) {
  touch({(s32)x, (s32)y, (s32)w, (s32)h}); if (bits & 2) number++;
  Point p[6]; const bool within = blend && flags == Restore && (w > 1 || h > 1);     // blended between its pixels
  for (int i = 0; i < 6; i++) { const int k = "\0\1\2\1\2\3"[i]; float a = k & 1 ? float(w) : 0, b = k & 2 ? float(h) : 0;
    p[i] = {float(x) + a, float(y) + b, 1, float(color & 255), float(color >> 8 & 255), float(color >> 16 & 255), float(sx) + a, float(sy) + b, {flags | (bits & 1 ? SetMask : 0), within ? sx | (sx + w - 1) << 16 : 0, within ? sy | (sy + h - 1) << 16 : Everywhere, number}}; }
  add(pipeline | (bits & 2 ? Checked : 0), All, p, 6);
}

void Enhanced::fill(u32 x, u32 y, u32 w, u32 h, u32 color) { wide.fill(x, y, w, h); if (hud.covers(x, y, w, h)) gather(true); settled(x, y, w, h, false); pieces(x, y, w, h, [&](u32 px, u32 py, u32 pw, u32 ph, u32, u32) { whole(0, px, py, pw, ph, 0, 0, 0, color); }); }

void Enhanced::written(u32 x, u32 y, u32 w, u32 h, u32 bits) {
  wide.flat(x, y, w, h);
  if (decoded && *decoded != lastDecoded) lastDecoded = *decoded, decodedAt = shown;
  const bool isFilm = shown - decodedAt < 8; settled(x, y, w, h, isFilm); if (isFilm && w >= 8 && h >= 8) gridX = (s32)x, gridY = (s32)y;
  pieces(x, y, w, h, [&](u32 px, u32 py, u32 pw, u32 ph, u32, u32) { rows(py, ph, [&](u32 r) { dirty[r] |= columns(px, pw); }); });
  pieces(x, y, w, h, [&](u32 px, u32 py, u32 pw, u32 ph, u32, u32) {
    sample(px, py, pw, ph); Tiles was; SDL_memcpy(was, dirty, sizeof was); whole(Restore, px, py, pw, ph, px, py, bits, 0);
    SDL_memcpy(dirty, was, sizeof was);      // the graphics card has these pixels already
  });
}

void Enhanced::copy(u32 sx, u32 sy, u32 dx, u32 dy, u32 w, u32 h, u32 bits) {
  wide.copy(sx, sy, dx, dy, w, h);
  const u32 row = (sy + h / 2 & 511) >> 4, column = (sx + w / 2 & 1023) >> 4;    // the copy is what the middle of its source is
  if (shapes[row] >> column & 1) pieces(dx, dy, w, h, [&](u32 x, u32 y, u32 pw, u32 ph, u32, u32) { rows(y, ph, [&](u32 r) { shapes[r] |= columns(x, pw); film[r] &= ~columns(x, pw); }); });
  else { const bool isFilm = film[row] >> column & 1; settled(dx, dy, w, h, isFilm); if (isFilm) gridX += s32(dx) - s32(sx), gridY += s32(dy) - s32(sy); }
  bool late = false; pieces(sx, sy, w, h, [&](u32 x, u32 y, u32 pw, u32 ph, u32, u32) { rows(y, ph, [&](u32 r) { late |= (painted[r] & columns(x, pw)) != 0; }); });
  if (late) newStep();                       // the copied picture must be finished first
  size_t was = step.size();
  for (int pass = 0; pass < 2; pass++) { pieces(sx, sy, w, h, [&](u32 x, u32 y, u32 pw, u32 ph, u32, u32) { sample(x, y, pw, ph); }); if (step.size() == was) break; was = step.size(); }
  pieces(sx, sy, w, h, [&](u32 x, u32 y, u32 pw, u32 ph, u32 i, u32 j) {
    copies.push_back({x, y, pw, ph});
    pieces(dx + i, dy + j, pw, ph, [&](u32 px, u32 py, u32 qw, u32 qh, u32 k, u32 l) { whole(Restore | Copied, px, py, qw, qh, x + k, y + l, bits, 0); });
  });
  if (motion.rate) motion.copied(sx, sy, dx, dy, w, h, gpu.display());
}

// Moves letters over a wide scene towards the middle once their picture is complete.
void Enhanced::gather(bool over) {
  const float part = wide.aspect ? 4 / (3 * wide.aspect) : 1; if (over) form = Form::None;
  hud.finish(over, [&](const Hud::Piece& p, float middle) {
    for (u32 i = 0; i < p.count; i++) { float& x = list[p.first + i].x; x = middle + (x - middle) * part; }
    if (p.narrow) { auto& c = batch[p.batch].clip; const s32 l = s32(std::floor(middle + (float(c.x) - middle) * part)), r = s32(std::ceil(middle + (float(c.x + c.w) - middle) * part)); c.x = l; c.w = r - l; }
  });
}

// Parts of a model that nearly touch, and corners in the middle of a neighbour's side, leave gaps much smaller than a pixel of the console,
// which hides them. More pixels show them. So solid 3D shapes reach a little farther out than their corners, with their colours and texture going on.
void Enhanced::grow(Point* p) {
  const float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y); if (std::abs(area) < 1e-3f) return;
  float nx[3], ny[3]; for (int i = 0; i < 3; i++) { const Point &a = p[i], &b = p[(i + 1) % 3]; const float dx = b.x - a.x, dy = b.y - a.y, n = std::copysign(std::max(std::hypot(dx, dy), 1e-6f), area); nx[i] = dy / n; ny[i] = -dx / n; }
  const Point was[3] = {p[0], p[1], p[2]};
  for (int i = 0; i < 3; i++) {
    const int o = (i + 2) % 3; float x = nx[i] + nx[o], y = ny[i] + ny[o]; const float long_ = std::hypot(x, y); if (long_ < 1e-6f) continue;
    const float far_ = Reach * std::min(2 / long_, 2.f) / long_; x *= far_; y *= far_;       // a sharp corner would go very far
    // How much of each corner there is in the new place. In a very small shape its colours would run away, so they go only a part of the way.
    float part[3]; for (int k = 0; k < 3; k++) { const Point &a = was[(k + 1) % 3], &b = was[(k + 2) % 3]; part[k] = ((b.x - a.x) * y - (b.y - a.y) * x) / area; }
    const float most = std::max({std::abs(part[0]), std::abs(part[1]), std::abs(part[2])}), less = most > 0.5f ? 0.5f / most : 1; float w = 0, high = 0;
    for (int k = 0; k < 3; k++) { part[k] = (part[k] * less + (k == i)) / was[k].w; w += part[k]; high = std::max(high, 1 / was[k].w); }
    p[i].x = was[i].x + x; p[i].y = was[i].y + y; if (!(w > high * 0.05f)) continue;
    auto at = [&](float Point::*m) { return (was[0].*m * part[0] + was[1].*m * part[1] + was[2].*m * part[2]) / w; };
    // Across a thin face, extending a steep gradient paints a dark or bright line. Fade to the range of the
    // original colours as the extension grows from one eighth to one quarter of the triangle. Keep ordinary gradients exact.
    const float limit = std::clamp(most * 8 - 1, 0.f, 1.f);
    auto light = [&](float Point::*m) {
      const float shade = at(m); if (!limit) return shade;
      const auto [low, top] = std::minmax({was[0].*m, was[1].*m, was[2].*m});
      return shade + limit * (std::clamp(shade, low, top) - shade);
    };
    p[i].w = 1 / w; p[i].r = light(&Point::r); p[i].g = light(&Point::g); p[i].b = light(&Point::b); p[i].u = at(&Point::u); p[i].v = at(&Point::v);
    for (int s = 0; s < 3; s++) for (float Side::*m : {&Side::away, &Side::u, &Side::v}) p[i].side[s].*m = (was[0].side[s].*m * part[0] + was[1].side[s].*m * part[1] + was[2].side[s].*m * part[2]) / w;
  }
}

// Finds the triangles that go on beside another one with another picture on it, so that the texels blend from one to the other.
// Only the same surface counts: both with the same colours at the two corners they share.
void Enhanced::meet() {
  if (!blend || batch.empty()) return;
  constexpr u32 None = ~0u, Same = Raw | Semi; const u32 count = u32(list.size()) / 3; chain.resize(size_t(count) * 3); heads.assign(std::bit_ceil(std::max(count * 4, 64u)), None);
  auto usable = [&](u32 t) { const Point& p = list[t * 3]; return p.how[0] & Textured && p.how[1] & Smooth && !(p.how[0] & Restore); };
  auto cross = [&](const Point& a, const Point& b, const Point& c) { return (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y); };
  auto slot = [&](const Point& a, const Point& b) { auto one = [](const Point& p) { return std::bit_cast<u32>(p.x + 0.f) * 0x9e3779b1u ^ std::rotl(std::bit_cast<u32>(p.y + 0.f) * 0x85ebca77u, 13); }; const u32 h = (one(a) + one(b)) * 0xc2b2ae3du; return (h ^ h >> 15) & u32(heads.size() - 1); };
  auto same = [](const Point& a, const Point& b) { return a.x == b.x && a.y == b.y && a.w == b.w; };
  auto alike = [](const Point& a, const Point& b) { return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b) < 24; };
  for (size_t n = 0; n < step.size(); n++) {      // textures may change from one step to the next
    const u32 from = step[n].batches, to = n + 1 < step.size() ? step[n + 1].batches : u32(batch.size()); if (from == to) continue;
    const u32 begin = batch[from].first / 3, end = (batch[to - 1].first + batch[to - 1].count) / 3; if (n) std::fill(heads.begin(), heads.end(), None);
    for (u32 t = begin; t < end; t++) if (usable(t)) for (u32 e = 0; e < 3; e++) { const u32 k = t * 3 + e; u32& head = heads[slot(list[k], list[t * 3 + (e + 1) % 3])]; chain[k] = head; head = k; }
    for (u32 t = begin; t < end; t++) if (usable(t)) for (u32 e = 0; e < 3; e++) {
      const Point &a = list[t * 3 + e], &b = list[t * 3 + (e + 1) % 3], &c = list[t * 3 + (e + 2) % 3]; const float turn = cross(a, b, c); if (turn == 0) continue;
      u32 best = None, gap = None, swapped = 0;
      for (u32 k = heads[slot(a, b)]; k != None; k = chain[k]) {
        const u32 o = k / 3; if (o == t) continue; const Point &p = list[k], &q = list[o * 3 + (k % 3 + 1) % 3], &r = list[o * 3 + (k % 3 + 2) % 3];
        const bool straight = same(a, p) && same(b, q), back = same(a, q) && same(b, p); if (!straight && !back) continue;
        if (cross(a, b, r) * turn >= 0 || (p.how[0] ^ a.how[0]) & Same || (p.how[1] ^ a.how[1]) & 0xfffff || !alike(a, back ? q : p) || !alike(b, back ? p : q)) continue;
        if (const u32 d = o > t ? o - t : t - o; d < gap) gap = d, best = k, swapped = back;
      }
      if (best == None) continue;
      const Point &p = list[best], &q = list[best / 3 * 3 + (best % 3 + 1) % 3], &na = swapped ? q : p, &nb = swapped ? p : q;
      if (na.how[0] == a.how[0] && na.how[2] == a.how[2] && na.u == a.u && na.v == a.v && nb.u == b.u && nb.v == b.v) continue;   // the same picture goes on
      const float eu = b.u - a.u, ev = b.v - a.v, ex = b.x - a.x, ey = b.y - a.y, length = std::hypot(eu, ev); if (length < 0.5f) continue;
      // Flat art ends between two texels, 3D shapes in the middle of one.
      const float high = std::abs(eu * (c.v - a.v) - ev * (c.u - a.u)) / length * (a.how[1] & Grown || a.w != 1 ? 1.f : 2.f), at = std::clamp(((c.x - a.x) * ex + (c.y - a.y) * ey) / (ex * ex + ey * ey), -1.f, 2.f); if (high < 0.5f) continue;
      Point* m = &list[t * 3]; m[e].side[e] = {0, na.u, na.v}; m[(e + 1) % 3].side[e] = {0, nb.u, nb.v}; m[(e + 2) % 3].side[e] = {high, na.u + (nb.u - na.u) * at, na.v + (nb.v - na.v) * at};
      for (u32 i = 0; i < 3; i++) m[i].beside[e * 2] = na.how[0], m[i].beside[e * 2 + 1] = na.how[2];
    }
  }
}

// Finds the way of the new shapes, and puts what has just left the screen under them in the pictures in between.
void Enhanced::scenery() {
  motion.keep([&](u32 first) { past.insert(past.end(), list.begin() + first, list.begin() + first + 3); return pastFirst + u32(past.size()) - 3; }); motion.resolve();
  for (size_t i = 0, e = 0; i < motion.gone.size(); i = e) {
    auto& g = motion.gone[i]; const Batch all{0, {g.left, g.top, g.right + 1 - g.left, g.bottom + 1 - g.top}, u32(list.size()), 0, true}; for (; e < motion.gone.size() && motion.gone[e].before == g.before; e++) {
      auto& s = motion.gone[e]; for (u32 k = 0; k < 3; k++) {
        Point p = past[s.points - pastFirst + k]; const float r = p.r, green = p.g, b = p.b; p.x = s.x1[k]; p.y = s.y1[k]; p.w = s.w1[k]; p.r = std::min(r * s.fade, 255.f); p.g = std::min(green * s.fade, 255.f); p.b = std::min(b * s.fade, 255.f);
        motion.moved.push_back({u32(list.size()), s.x[k], s.y[k], s.w[k], r - p.r, green - p.g, b - p.b, s.steps, p.x, p.y}); list.push_back(p);
      }
    }
    u32 at = 0; while (at < batch.size() && !(batch[at].first <= g.before && g.before < batch[at].first + batch[at].count)) at++; if (at == batch.size()) continue;
    Batch now = all, rest = batch[at]; now.count = u32(list.size()) - now.first; const u32 before = g.before - rest.first; rest.first += before; rest.count -= before; const u32 more = before ? 2 : 1;
    if (before) { batch[at].count = before; batch.insert(batch.begin() + at + 1, {now, rest}); } else batch.insert(batch.begin() + at, now);
    for (auto& s : step) if (s.batches > at) s.batches += more;
  }
  const u32 oldest = motion.oldest(); if (oldest == Motion::None) { pastFirst += u32(past.size()); past.clear(); } else if (const u32 old = oldest - pastFirst; old > past.size() / 2) { past.erase(past.begin(), past.begin() + old); pastFirst = oldest; }
}

bool Enhanced::run(SDL_GPUCommandBuffer* commands) {
  meet(); gather(hud.complete(gpu.display()));
  // The same list once more for each picture in between, with the shapes on their way. A place in perspective moves evenly in space, not on the screen.
  if (motion.rate) scenery(); else motion.moved.clear();
  const u32 own = u32(list.size());
  if (own) for (u32 n = 0; n < worlds.size(); n++) {
    const size_t base = list.size(); list.resize(base + own); std::copy_n(list.begin(), own, list.begin() + std::ptrdiff_t(base)); const float part = wide.aspect ? 4 / (3 * wide.aspect) : 1;
    for (auto& m : motion.moved) {
      if (n + 1 >= m.steps) continue;
      auto& p = list[base + m.at]; const float t = float(n + 1) / float(m.steps), back = 1 - t; float dx, dy; const float squeeze = p.x != m.x1 ? part : 1;   // letters over a wide scene have been moved together
      if (p.w != 1 && m.w != 1) { const float w = m.w * back + p.w * t; dx = (m.x * m.w * back + m.x1 * p.w * t) / w - m.x1; dy = (m.y * m.w * back + m.y1 * p.w * t) / w - m.y1; p.w = w; } else dx = (m.x - m.x1) * back, dy = (m.y - m.y1) * back;
      p.x += dx * squeeze; p.y += dy; p.r += m.r * back; p.g += m.g * back; p.b += m.b * back;
    }
  }
  for (size_t i = 0; i + 2 < list.size(); i += 3) if (list[i].how[1] & Grown && !(list[i].how[0] & Restore)) grow(&list[i]);
  step.push_back({(u32)uploads.size(), (u32)copies.size(), (u32)batch.size()});
  auto fit = [&](SDL_GPUTransferBuffer*& b, u32& size, size_t need) { if (need <= size) return; SDL_ReleaseGPUTransferBuffer(device, b); size = u32(need + need / 2); SDL_GPUTransferBufferCreateInfo i{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size, 0}; if (!(b = SDL_CreateGPUTransferBuffer(device, &i))) size = 0; };
  auto send = [&](SDL_GPUTransferBuffer* b, const void* data, size_t size) { void* to = b ? SDL_MapGPUTransferBuffer(device, b, true) : nullptr; if (!to) return false; SDL_memcpy(to, data, size); SDL_UnmapGPUTransferBuffer(device, b); return true; };
  bool ok = true;
  if (!pixels.empty()) { fit(pixelsOut, pixelsOutSize, pixels.size() * 2); ok &= send(pixelsOut, pixels.data(), pixels.size() * 2); }
  if (u32 size = u32(list.size() * sizeof(Point))) {
    fit(pointsOut, pointsOutSize, size); ok &= send(pointsOut, list.data(), size);
    if (size > pointsSize) { SDL_ReleaseGPUBuffer(device, points); pointsSize = std::max(pointsOutSize, size); SDL_GPUBufferCreateInfo i{SDL_GPU_BUFFERUSAGE_VERTEX, pointsSize, 0}; if (!(points = SDL_CreateGPUBuffer(device, &i))) pointsSize = 0, ok = false; }
  }
  for (size_t n = 0; ok && n + 1 < step.size(); n++) {
    const Step &from = step[n], &to = step[n + 1];
    if (from.uploads != to.uploads || from.copies != to.copies || (!n && !list.empty())) {
      auto* pass = SDL_BeginGPUCopyPass(commands);
      if (!n && !list.empty()) { SDL_GPUTransferBufferLocation s{pointsOut, 0}; SDL_GPUBufferRegion d{points, 0, u32(list.size() * sizeof(Point))}; SDL_UploadToGPUBuffer(pass, &s, &d, true); }
      for (u32 i = from.uploads; i < to.uploads; i++) { auto& u = uploads[i]; SDL_GPUTextureTransferInfo s{pixelsOut, u.offset * 2, rowLength(u.w), u.h}; SDL_GPUTextureRegion d{memory, 0, 0, u.x, u.y, 0, u.w, u.h, 1}; SDL_UploadToGPUTexture(pass, &s, &d, false); }
      SDL_EndGPUCopyPass(pass);
    }
    const bool wasFresh = fresh;
    for (u32 of = 0; of <= worlds.size(); of++) {
    World main{picture, mask, finer}; World& on = of ? worlds[of - 1] : main; fresh = of ? on.born : wasFresh; const u32 k = of ? lean : scale; auto* const under = k != scale ? leanBefore : before;
    if (from.copies != to.copies && on.born && k != scale) {      // it starts from the game's own, made smaller
      for (u32 i = from.copies; i < to.copies; i++) { auto& a = copies[i]; SDL_GPUBlitInfo b{}; b.source = {picture, 0, 0, a.x * scale, a.y * scale, a.w * scale, a.h * scale}; b.destination = {under, 0, 0, a.x * k, a.y * k, a.w * k, a.h * k}; b.load_op = SDL_GPU_LOADOP_LOAD; b.filter = SDL_GPU_FILTER_LINEAR; SDL_BlitGPUTexture(commands, &b); }
    } else if (from.copies != to.copies) {
      auto* pass = SDL_BeginGPUCopyPass(commands);
      for (u32 i = from.copies; i < to.copies; i++) { auto& a = copies[i]; SDL_GPUTextureLocation s{on.born ? picture : on.picture, 0, 0, a.x * k, a.y * k, 0}, d = s; d.texture = under; SDL_CopyGPUTextureToTexture(pass, &s, &d, a.w * k, a.h * k, 1, false); }
      SDL_EndGPUCopyPass(pass);
    }
    on.born = false;
    if (from.batches == to.batches && !fresh) continue;
    SDL_GPUColorTargetInfo color{}; color.texture = on.finer ? on.finer : on.picture; if (on.finer) color.resolve_texture = on.picture; color.load_op = fresh ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD; color.store_op = on.finer ? SDL_GPU_STOREOP_RESOLVE_AND_STORE : SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo depth{}; depth.texture = on.mask; depth.clear_depth = 1; depth.load_op = color.load_op; depth.store_op = SDL_GPU_STOREOP_STORE; depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE; depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    auto* pass = SDL_BeginGPURenderPass(commands, &color, 1, &depth); fresh = false; steps += !of;
    SDL_GPUViewport view{0, 0, float(1024 * k), float(512 * k), 0, 1}; SDL_SetGPUViewport(pass, &view);
    SDL_GPUBufferBinding b{points, 0}; if (points) SDL_BindGPUVertexBuffers(pass, 0, &b, 1);
    u32 bound = ~0u;
    for (u32 i = from.batches; i < to.batches; i++) {
      auto& d = batch[i]; if (d.made && !of) continue; batches += !of;
      if (bound != d.pipeline) { bool first = bound == ~0u; SDL_BindGPUGraphicsPipeline(pass, pipelines[bound = d.pipeline]); if (first) { SDL_GPUTextureSamplerBinding s[] = {{memory, nearest}, {under, nearest}}; SDL_BindGPUFragmentSamplers(pass, 0, s, 2); } }
      const int c = int(k); SDL_Rect clip{d.clip.x * c, d.clip.y * c, d.clip.w * c, d.clip.h * c}; SDL_SetGPUScissor(pass, &clip); SDL_DrawGPUPrimitives(pass, d.count, 1, d.first + of * own, 0);
    }
    SDL_EndGPURenderPass(pass);
    }
    fresh = false;
  }
  list.clear(); pixels.clear(); uploads.clear(); copies.clear(); batch.clear(); step.clear(); newStep();
  if (!ok) { std::fill(std::begin(dirty), std::end(dirty), ~u64(0)); fresh = true; sample(0, 0, 1024, 512); whole(Restore, 0, 0, 1024, 512, 0, 0, 0, 0); }   // no memory for it: the next time starts again from the console's own
  return ok;
}

// Whether the displayed area is a picture that the game wrote itself, with no shapes to draw again, and is best read from the original memory.
Enhanced::Still Enhanced::kindOf(const Gpu::Display& d) const {
  if (gpu.follower != this || !blend || d.width > 1024 || d.height > 576) return Still::No;
  u32 all = 0, drawnTiles = 0, films = 0; auto count = [](u64 v) { return (u32)std::popcount(v); };
  pieces(d.x, d.y, d.deep ? (d.width * 3 + 1) / 2 : d.width, d.height, [&](u32 x, u32 y, u32 w, u32 h, u32, u32) { const u64 m = columns(x, w); rows(y, h, [&](u32 n) { all += count(m); drawnTiles += count(m & shapes[n]); films += count(m & film[n]); }); });
  const bool isFilm = films * 3 > all && (d.deep || drawnTiles * 4 < all); return isFilm ? Still::Film : d.deep ? Still::Picture : Still::No;
}

// The original picture and films in 24-bit colour are read from the original memory.
void Enhanced::prepare(const Gpu::Display& d, bool original) {
  if (!d.width || !d.height || d.off) return;
  if (gpu.follower != this) for (u64& t : dirty) t = ~u64(0);          // nobody tells what changed, so all that is shown is sent again
  if (original || d.deep || kindOf(d) != Still::No) pieces(d.x, d.y, d.deep ? (d.width * 3 + 1) / 2 + 1 : d.width, d.height, [&](u32 x, u32 y, u32 w, u32 h, u32, u32) { sample(x, y, w, h); });
  if (number > LastNumber) { newStep(); number = FirstNumber; sample(0, 0, 1024, 512); Tiles was; SDL_memcpy(was, dirty, sizeof was); whole(Restore, 0, 0, 1024, 512, 0, 0, 0, 0, MaskOnly); SDL_memcpy(dirty, was, sizeof was); }
}

void Enhanced::screen(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* to, bool toScreen, const Gpu::Display& all_, u32 w, u32 h, bool original, Tv tv, bool asLight) {
  Gpu::Display d = all_; if (const float part = wide.middle(); part < 1) { d.width = u32(std::lround(float(all_.width) * part)); d.x += (all_.width - d.width) / 2; }
  const bool visible = d.width && d.height && !d.off; const float shape = wide.shape(), vw = std::min(float(w), float(h) * shape), vh = vw / shape; SDL_GPUViewport view{(float(w) - vw) / 2, (float(h) - vh) / 2, vw, vh, 0, 1}; if (!toScreen) view = {0, 0, float(w), float(h), 0, 1};
  auto draw = [&](SDL_GPUTexture* target, SDL_GPUGraphicsPipeline* pipeline, const SDL_GPUViewport& v, SDL_GPUTexture* first, SDL_GPUTexture* second, SDL_GPUSampler* sampler, const void* data, u32 size, u32 bars = 0) {
    SDL_GPUColorTargetInfo color{}; color.texture = target; color.clear_color = {0, 0, 0, 1}; color.load_op = SDL_GPU_LOADOP_CLEAR; color.store_op = SDL_GPU_STOREOP_STORE;
    auto* pass = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);
    if (visible) {
      SDL_BindGPUGraphicsPipeline(pass, pipeline); SDL_GPUTextureSamplerBinding t[] = {{first, smooth}, {second, sampler}}; SDL_BindGPUFragmentSamplers(pass, 0, t, second ? 2 : 1);
      SDL_PushGPUFragmentUniformData(commands, 0, data, size); SDL_SetGPUViewport(pass, &v);
      if (bars) {
        const float inset = v.h * float(bars) / float(d.height);
        const int top = int(std::lround(v.y + inset)), bottom = int(std::lround(v.y + v.h - inset));
        const SDL_Rect active{0, top, int(w), bottom - top};
        if (active.h > 0) SDL_SetGPUScissor(pass, &active);
      }
      SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    }
    SDL_EndGPURenderPass(pass);
  };
  SDL_GPUTexture* const picture = looking && looking <= worlds.size() ? worlds[looking - 1].picture : this->picture; const u32 scale = picture == this->picture ? this->scale : lean;
  float kind = d.deep ? 2.f : original ? 1.f : 0.f; SDL_GPUTexture* from = picture; const s32 area[4] = {(s32)d.x, (s32)d.y, (s32)d.width, (s32)d.height};
  if (const Still still = tv == Tv::Off && visible && !original ? kindOf(d) : Still::No; still != Still::No) {
    const s32 gx = d.deep ? (gridX - (s32)d.x) * 2 / 3 : gridX - (s32)d.x; struct { s32 area[4]; float info[4]; s32 grid[4]; } u{{area[0], area[1], area[2], area[3]}, {d.deep ? 2.f : 1.f, 0, 0, 0}, {gx, gridY - (s32)d.y, still == Still::Film, 0}};
    const SDL_GPUViewport own{0, 0, float(d.width), float(d.height), 0, 1}; draw(frame, filming, own, picture, memory, nearest, &u, sizeof u); kind = 3; from = frame;
  }
  // The last steps are drawn on a picture of the size of the screen first. Without them it goes to the screen at once.
  const bool grow = upscale && kind == 0 && tv == Tv::Off && view.w > float(d.width * scale) * 1.01f && view.h > float(d.height * scale) * 1.01f, shining = asLight || (toScreen && white > 0);
  const float sharpness = original || tv != Tv::Off ? 0 : sharp, spread = original || tv != Tv::Off ? 0 : bloom; const SDL_GPUViewport last = view; SDL_GPUTexture* const goal = to; const bool more = visible && (grow || shining || sharpness > 0 || spread > 0);
  if (more) {
    const u32 vw_ = std::max(1u, u32(std::lround(view.w))), vh_ = std::max(1u, u32(std::lround(view.h)));
    if (!stage || stageW != vw_ || stageH != vh_) { SDL_GPUTextureCreateInfo i{}; i.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT; i.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET; i.width = stageW = vw_; i.height = stageH = vh_; i.layer_count_or_depth = i.num_levels = 1; SDL_ReleaseGPUTexture(device, stage); stage = SDL_CreateGPUTexture(device, &i); }
    if (grow && !small) { SDL_GPUTextureCreateInfo i{}; i.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT; i.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET; i.width = 1024 * this->scale; i.height = 512 * this->scale; i.layer_count_or_depth = i.num_levels = 1; small = SDL_CreateGPUTexture(device, &i); }
  }
  const bool through = more && stage && (!grow || small);
  if (through) { to = stage; view = {0, 0, float(stageW), float(stageH), 0, 1}; }
  auto finish = [&] {
    if (!through) return;
    if (spread > 0 || shining) {
      const SDL_GPUViewport tiny{0, 0, 160, 120, 0, 1}; const float keep[4] = {0, 0, 0, 0}, blur[4] = {1, 4 / (3 * shape) / 160, 1.f / 120, 0};
      draw(halo[0], blooming, tiny, stage, nullptr, nullptr, keep, sizeof keep); draw(halo[1], blooming, tiny, halo[0], nullptr, nullptr, blur, sizeof blur);
    }
    const float u[4] = {sharpness, spread, !shining ? 0 : asLight ? 1 : white, original ? 1 : asLight ? 3 : headroom};
    draw(goal, asLight ? finishToLight : toScreen ? finishToWindow : finishToMemory, last, stage, halo[1], smooth, u, sizeof u, spread > 0 ? letterbox(gpu, d) : 0);
  };
  if (tv == Tv::Off || !visible) {
    struct { s32 area[4]; float info[4]; } u{{area[0], area[1], area[2], area[3]}, {kind == 0 && scale != this->scale ? 0.25f : kind, float(scale), view.w, view.h}};
    if (through && grow) {
      const SDL_GPUViewport own{0, 0, float(d.width * scale), float(d.height * scale), 0, 1}; u.info[2] = own.w; u.info[3] = own.h; const float size[4] = {own.w, own.h, 0, 0};
      draw(small, toStage, own, from, memory, nearest, &u, sizeof u); draw(stage, growing, view, small, nullptr, nullptr, size, sizeof size);
    } else draw(to, through ? toStage : toScreen ? toWindow : toMemory, view, from, memory, nearest, &u, sizeof u);
    finish(); return;
  }
  // The console makes the colour subcarrier from the clock of its pixels: 15 clocks a cycle in NTSC and 12 in PAL, with 3413 and 3406 clocks a line.
  // Softness follows the frequencies where each part has lost 3 dB: a Gaussian of deviation 0.1325 / f. A set passes about 4 MHz of brightness and 0.6 of colour.
  const bool composite = tv == Tv::Composite, pal = gpu.pal, tall = d.height > 288; const u32 cycle = pal ? 12 : 15, line = pal ? 3406 : 3413, frame = line * (pal ? 314 : 263);
  const float hz = pal ? 53.203425f : 53.693175f, clocks = float(d.width * gpu.dotClock()) / 1024, lines = tall ? 2.f : 1.f, cable = !composite ? 0.f : pal ? 2.f : 1.f;
  auto soft = [&](float mhz) { return 0.1325f / mhz * hz / clocks; }; const float bright = composite ? pal ? 4.8f : 4.0f : 6.0f, left = 0.1325f / bright * hz / float(cycle) * 6.2831853f;
  const float wave[4] = {clocks / float(cycle), float(line % cycle) / float(cycle), float(u64(shown) * frame % cycle) / float(cycle), soft(1.3f)};
  struct { s32 area[4]; float info[4], wave[4]; } sent{{area[0], area[1], area[2], area[3]}, {kind, float(scale), cable, lines}, {wave[0], wave[1], wave[2], wave[3]}};
  struct { float info[4], wave[4], soft[4]; } received{{float(d.height), 0, cable, lines}, {wave[0], wave[1], wave[2], wave[3]}, {soft(bright), soft(pal ? 1.0f : 0.6f), std::exp(-0.5f * left * left), 0}};
  // Groups of three stripes, close to the 550 across a living room set. Small windows only have room for two colours, or none.
  const float stripes = view.w < 480 ? 1.f : view.w < 1200 ? 2.f : std::max(3.f, std::round(view.w / 550));
  struct { float info[4], view[4]; } tube{{float(d.height), float(d.height) / lines, !gpu.interlaced() ? -1.f : gpu.shownLines() ? 1.f : 0.f, stripes}, {view.w, view.h, 0.06f, 0.022f}};
  const SDL_GPUViewport all{0, 0, 1024, float(d.height), 0, 1}, small{0, 0, 160, 120, 0, 1};
  draw(signal, sending, all, picture, memory, nearest, &sent, sizeof sent); draw(light, receiving, all, signal, nullptr, nullptr, &received, sizeof received);
  draw(glow, glowing, small, light, nullptr, nullptr, &tube, 16); draw(to, through ? tubeToStage : toScreen ? tubeToWindow : tubeToMemory, view, light, glow, smooth, &tube, sizeof tube); finish();
}

bool Enhanced::present(bool original, Tv tv) {
  original |= gpu.follower != this;
  const auto d = gpu.display(); if (motion.rate) { motion.field(); motion.shown(d); looking = last = motion.choose(); } prepare(d, original); auto* commands = SDL_AcquireGPUCommandBuffer(device); if (!commands) return false;
  bool ok = run(commands); SDL_GPUTexture* to = nullptr; u32 w = 0, h = 0;
  if (window && SDL_AcquireGPUSwapchainTexture(commands, window, &to, &w, &h) && to) screen(commands, to, true, d, w, h, original, tv);
  shown++; ok &= SDL_SubmitGPUCommandBuffer(commands); looking = 0; if (motion.rate || !worlds.empty()) grow(); return ok;
}

bool Enhanced::again(bool original, Tv tv) {
  if (motion.rate < 2 || gpu.follower != this || !window) return false;
  const u32 was = last; looking = last = motion.choose(); if (looking == was || original) { looking = 0; return false; }
  auto* commands = SDL_AcquireGPUCommandBuffer(device); SDL_GPUTexture* to = nullptr; u32 w = 0, h = 0; if (!commands) { looking = 0; return false; }
  if (SDL_AcquireGPUSwapchainTexture(commands, window, &to, &w, &h) && to) screen(commands, to, true, gpu.display(), w, h, false, tv);
  looking = 0; return SDL_SubmitGPUCommandBuffer(commands);
}

bool Enhanced::capture(Frame& f, const Gpu::Display& area, u32 width, u32 height, bool original, Tv tv, std::vector<float>* light_) {
  original |= gpu.follower != this; const u32 each = light_ ? 8 : 4;
  f.width = width; f.height = height; f.pixels.assign(size_t(width) * height, 0xff000000); if (!width || !height) return true;
  prepare(area, original); auto* commands = SDL_AcquireGPUCommandBuffer(device); if (!commands) return false;
  bool ok = run(commands);
  SDL_GPUTextureCreateInfo i{}; i.format = light_ ? SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM; i.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET; i.width = width; i.height = height; i.layer_count_or_depth = i.num_levels = 1;
  auto* to = SDL_CreateGPUTexture(device, &i); SDL_GPUTransferBufferCreateInfo b{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, width * height * each, 0}; auto* back = SDL_CreateGPUTransferBuffer(device, &b);
  if (!to || !back) { SDL_ReleaseGPUTexture(device, to); SDL_ReleaseGPUTransferBuffer(device, back); SDL_SubmitGPUCommandBuffer(commands); return false; }
  screen(commands, to, false, area, width, height, original, tv, light_ != nullptr);
  auto* pass = SDL_BeginGPUCopyPass(commands); SDL_GPUTextureRegion r{to, 0, 0, 0, 0, 0, width, height, 1}; SDL_GPUTextureTransferInfo d{back, 0, width, height}; SDL_DownloadFromGPUTexture(pass, &r, &d); SDL_EndGPUCopyPass(pass);
  auto* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands); ok &= fence && SDL_WaitForGPUFences(device, true, &fence, 1); SDL_ReleaseGPUFence(device, fence);
  if (const u16* p = ok && light_ ? (const u16*)SDL_MapGPUTransferBuffer(device, back, false) : nullptr) {
    light_->resize(size_t(width) * height * 4); for (float& v : *light_) { const u16 h = *p++; const u32 e = h >> 10 & 31, m = h & 1023; v = (e ? std::ldexp(float(1024 + m), int(e) - 25) : std::ldexp(float(m), -24)) * (h >> 15 ? -1.f : 1.f); } SDL_UnmapGPUTransferBuffer(device, back);
  } else if (const u32* p = ok ? (const u32*)SDL_MapGPUTransferBuffer(device, back, false) : nullptr) { for (u32& o : f.pixels) { u32 c = *p++; o = 0xff000000 | (c & 255) << 16 | (c & 0xff00) | (c >> 16 & 255); } SDL_UnmapGPUTransferBuffer(device, back); } else ok = false;
  SDL_ReleaseGPUTexture(device, to); SDL_ReleaseGPUTransferBuffer(device, back); return ok;
}

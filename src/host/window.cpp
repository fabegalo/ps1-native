// Windowed session: original picture, sound and controls through SDL3.
// --gpu enhanced draws the picture on the graphics card at --scale times the original resolution; F8 compares it with the original.
// --tv composite or rgb shows either picture as on a tube television with that cable; F7 changes between them and the plain picture.
// F11 fullscreen, F10 opens the lid or closes it with the disc inside, F9 changes to the next disc of the game, Esc leaves. Keyboard: arrows, Z cross, X circle, A square, S triangle, Q/W L1/R1, 1/2 L2/R2, Enter start, Backspace select.
#include "enhanced.h"
#include "session.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <fstream>

namespace {
struct Key { SDL_Scancode key; SDL_GamepadButton pad; int bit; };
constexpr Key Keys[] = {
  {SDL_SCANCODE_BACKSPACE, SDL_GAMEPAD_BUTTON_BACK, 0}, {SDL_SCANCODE_RETURN, SDL_GAMEPAD_BUTTON_START, 3}, {SDL_SCANCODE_UP, SDL_GAMEPAD_BUTTON_DPAD_UP, 4},
  {SDL_SCANCODE_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 5}, {SDL_SCANCODE_DOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN, 6}, {SDL_SCANCODE_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT, 7},
  {SDL_SCANCODE_1, SDL_GAMEPAD_BUTTON_INVALID, 8}, {SDL_SCANCODE_2, SDL_GAMEPAD_BUTTON_INVALID, 9}, {SDL_SCANCODE_Q, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 10},
  {SDL_SCANCODE_W, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 11}, {SDL_SCANCODE_S, SDL_GAMEPAD_BUTTON_NORTH, 12}, {SDL_SCANCODE_X, SDL_GAMEPAD_BUTTON_EAST, 13},
  {SDL_SCANCODE_Z, SDL_GAMEPAD_BUTTON_SOUTH, 14}, {SDL_SCANCODE_A, SDL_GAMEPAD_BUTTON_WEST, 15}};

u16 buttons(SDL_Gamepad* pad) {
  const bool* k = SDL_GetKeyboardState(nullptr); u16 v = 0xffff;
  for (auto& b : Keys) if (k[b.key] || (pad && b.pad != SDL_GAMEPAD_BUTTON_INVALID && SDL_GetGamepadButton(pad, b.pad))) v &= u16(~(1u << b.bit));
  if (pad) {
    auto axis = [&](SDL_GamepadAxis a) { return SDL_GetGamepadAxis(pad, a); };
    if (axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 12000) v &= u16(~0x100);
    if (axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 12000) v &= u16(~0x200);
    if (axis(SDL_GAMEPAD_AXIS_LEFTY) < -16000) v &= u16(~0x10);
    if (axis(SDL_GAMEPAD_AXIS_LEFTX) > 16000) v &= u16(~0x20);
    if (axis(SDL_GAMEPAD_AXIS_LEFTY) > 16000) v &= u16(~0x40);
    if (axis(SDL_GAMEPAD_AXIS_LEFTX) < -16000) v &= u16(~0x80);
  }
  return v;
}
// Counts the times the sound device asked for more than was queued, which is heard as a click.
struct Gaps { std::atomic<bool> playing{false}; std::atomic<u32> count{0}; };
void SDLCALL onNeed(void* data, SDL_AudioStream*, int missing, int) { auto& g = *(Gaps*)data; if (missing > 0 && g.playing) g.count++; }
// Every --every frames, writes both pictures of the same moment and prints how far apart they are.
void compare(Machine& m, Enhanced& e, const std::string& path, Tv tv) {
  Frame a, b, big; m.gpu.scanout(a); const auto d = m.gpu.display(); if (!a.width || !a.height || !e.capture(b, d, a.width, a.height, false) || !e.capture(big, d, 1440, 1080, false, tv)) return;
  double sum = 0; u32 far = 0; for (size_t i = 0; i < a.pixels.size(); i++) { int d = 0; for (int s = 0; s < 24; s += 8) d += std::abs(int(a.pixels[i] >> s & 255) - int(b.pixels[i] >> s & 255)); sum += d / 3.0; far += d > 96; }
  printf("frame %u: %ux%u mean difference %.2f, far pixels %.2f%%\n", m.frame, a.width, a.height, sum / double(a.pixels.size()), 100.0 * far / double(a.pixels.size()));
  std::string at = path + std::to_string(m.frame); writeImage(at + "-original.ppm", a); writeImage(at + "-enhanced.ppm", b); writeImage(at + "-large.ppm", big);
}
int fail(const std::string& text) { fprintf(stderr, "%s\n", text.c_str()); SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ps1-native", text.c_str(), nullptr); SDL_Quit(); return 1; }
}  // namespace

int main(int argc, char** argv) {
  Options o; std::string error; Content content; Script script; auto machine = std::make_unique<Machine>(); Machine& m = *machine;
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) return fail(SDL_GetError());
  if (!parse(argc, argv, o, error) || !script.parse(o.get("press"), error) || !content.attach(m, o, error)) return fail(error);
  const bool paced = o.get("pace") != "off"; const u32 every = (u32)std::stoul(o.get("every", "0"));
  u32 limit = (u32)std::stoul(o.get("frames", "0")); std::string report = o.get("report");
  SDL_Window* window = SDL_CreateWindow("ps1-native", 960, 720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (o.get("fullscreen") == "on" ? SDL_WINDOW_FULLSCREEN : 0) | (o.get("window") == "hidden" ? SDL_WINDOW_HIDDEN : 0)); if (!window) return fail(SDL_GetError());
  const std::string cable = o.get("tv", "off"); if (cable != "off" && cable != "composite" && cable != "rgb") return fail("--tv is off, composite or rgb");
  // The graphics card draws the enhanced picture, the television or both. Without them the original picture needs only SDL's renderer.
  std::unique_ptr<Enhanced> card; bool original = false; SDL_Renderer* renderer = nullptr; const bool enhanced = o.get("gpu") == "enhanced"; Tv tv = cable == "composite" ? Tv::Composite : cable == "rgb" ? Tv::Rgb : Tv::Off;
  if ((enhanced || tv != Tv::Off) && !(card = Enhanced::create(m.gpu, window, enhanced ? std::max(1u, (u32)std::stoul(o.get("scale", "4"))) : 0, o.get("driver"), error))) {
    fprintf(stderr, "%s\n", error.c_str()); SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "ps1-native", ((enhanced ? "The Enhanced picture is" : "The television effect is") + std::string(" not available on this computer. Starting with the original picture.\n\n") + error).c_str(), window); error.clear();
  }
  if (card && enhanced && o.get("vertices") != "original") m.gte.precise = &card->exact;
  if (!card && !(renderer = SDL_CreateRenderer(window, nullptr))) return fail(SDL_GetError());
  SDL_AudioSpec spec{SDL_AUDIO_S16, 2, 44100}; SDL_AudioStream* sound = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_HIGH);   // a late frame is heard, so busy programs must not delay it
  auto title = [&] { if (content.discCount > 1) SDL_SetWindowTitle(window, ("ps1-native - disc " + std::to_string(content.tray + 1) + " of " + std::to_string(content.discCount)).c_str()); }; title();
  Gaps gaps; float level = 0; int lowest = 1 << 30; std::vector<std::pair<u32, u32>> gapFrames; if (sound) { SDL_SetAudioStreamGetCallback(sound, onNeed, &gaps); if (o.get("sound") == "off") SDL_SetAudioStreamGain(sound, 0); }
  if (sound) SDL_ResumeAudioStreamDevice(sound); else fprintf(stderr, "no sound output: %s\n", SDL_GetError());
  SDL_Texture* texture = nullptr; SDL_Gamepad* pad = nullptr; Frame f; u32 tw = 0, th = 0; bool open = true; int code = 0;
  std::vector<double> work, interval; const u64 hz = SDL_GetPerformanceFrequency(); u64 next = SDL_GetPerformanceCounter(), last = next;
  while (open && (!limit || m.frame < limit)) {
    for (SDL_Event e; SDL_PollEvent(&e);) {
      if (e.type == SDL_EVENT_QUIT) open = false;
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) open = false;
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11 && !e.key.repeat) SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F8 && !e.key.repeat) original = !original;
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F7 && !e.key.repeat) {
        if (!card) {   // from here on the graphics card shows the original picture
          SDL_DestroyRenderer(renderer); renderer = nullptr; texture = nullptr; tw = th = 0;
          if (!(card = Enhanced::create(m.gpu, window, 0, o.get("driver"), error))) { fprintf(stderr, "%s\n", error.c_str()); error.clear(); if (!(renderer = SDL_CreateRenderer(window, nullptr))) return fail(SDL_GetError()); }
        }
        tv = !card || tv == Tv::Rgb ? Tv::Off : tv == Tv::Off ? Tv::Composite : Tv::Rgb;
      }
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F10 && !e.key.repeat) content.lid(m, m.cdrom.disc == nullptr);
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F9 && !e.key.repeat && content.discCount > 1) { content.change(m, (content.tray + 1) % content.discCount); title(); }
      if (e.type == SDL_EVENT_GAMEPAD_ADDED && !pad) pad = SDL_OpenGamepad(e.gdevice.which);
      if (e.type == SDL_EVENT_GAMEPAD_REMOVED && pad && SDL_GetGamepadID(pad) == e.gdevice.which) { SDL_CloseGamepad(pad); pad = nullptr; }
    }
    u64 begin = SDL_GetPerformanceCounter(); script.drive(m, content); if (paced) m.serial.buttons[0] &= buttons(pad);
    if (auto stop = m.runFrame(); stop != Machine::Stop::Frame) {
      char at[96]; snprintf(at, sizeof at, " at %08x, frame %u", m.pc, m.frame);
      error = (stop == Machine::Stop::Missing ? "Native code not prepared" : "Unsupported hardware use: " + m.unsupported) + at; code = stop == Machine::Stop::Missing ? 3 : 4;
      if (code == 3) { printf("missing %08x frame %u\n", m.pc, m.frame); if (auto p = o.get("snapshot"); !p.empty()) std::ofstream(p, std::ios::binary).write((const char*)m.ram, RamSize); }
      break;
    }
    if (sound) {
      // Keep about 50 ms ahead of the device. Speed changes of at most 0.5 % absorb the difference between the two clocks.
      constexpr int Reserve = 44100 * 4 / 20; int queued = SDL_GetAudioStreamQueued(sound);
      u32 missed = gaps.count.exchange(0); if (missed) gapFrames.push_back({m.frame, missed});
      if (!gaps.playing || (missed && queued < Reserve)) { static const std::vector<u8> silence(Reserve); SDL_PutAudioStreamData(sound, silence.data(), (Reserve - queued) & ~3); level = queued = Reserve; }   // one pause instead of a series of clicks
      gaps.playing = true;
      level += (queued - level) / 64; SDL_SetAudioStreamFrequencyRatio(sound, 1 + std::clamp((level - Reserve) / Reserve * 0.01f, -0.005f, 0.005f));
      if (queued < 44100) SDL_PutAudioStreamData(sound, m.audio.data(), int(m.audio.size() * 2));
      lowest = std::min(lowest, queued);
    }
    content.frame(m); m.audio.clear();
    if (!card) m.gpu.scanout(f);
    if (renderer && f.width && f.height) {
      if (tw != f.width || th != f.height) { if (texture) SDL_DestroyTexture(texture); texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, int(tw = f.width), int(th = f.height)); }
      if (texture) SDL_UpdateTexture(texture, nullptr, f.pixels.data(), int(f.width * 4));
    }
    if (card && every && m.frame % every == 0) compare(m, *card, o.get("images", "frame-"), tv);
    if (card) { card->present(original, tv); card->exact.frame++; }
    work.push_back(double(SDL_GetPerformanceCounter() - begin) * 1000 / double(hz));
    if (renderer) { int w, h; SDL_GetRenderOutputSize(renderer, &w, &h); float s = std::min(float(w) / 4, float(h) / 3); SDL_FRect r{(float(w) - s * 4) / 2, (float(h) - s * 3) / 2, s * 4, s * 3};
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255); SDL_RenderClear(renderer); if (texture) SDL_RenderTexture(renderer, texture, nullptr, &r); SDL_RenderPresent(renderer); }
    if (!paced) continue;
    next += u64(double(hz) / (m.gpu.pal ? 49.76 : 59.82)); u64 now = SDL_GetPerformanceCounter();
    if (now < next) SDL_DelayPrecise((next - now) * 1000000000 / hz); else if (now - next > hz / 10) next = now;    // never replay a long stall
    now = SDL_GetPerformanceCounter(); interval.push_back(double(now - last) * 1000 / double(hz)); last = now;
  }
  if (!report.empty()) if (FILE* out = fopen(report.c_str(), "w")) {
    auto line = [&](const char* name, std::vector<double> t) { if (t.size() < 2) return; std::sort(t.begin(), t.end()); double sum = 0; for (double v : t) sum += v; auto q = [&](double p) { return t[size_t(p * double(t.size() - 1))]; }; fprintf(out, "%s ms: mean %.2f median %.2f p99 %.2f max %.2f\n", name, sum / double(t.size()), q(.5), q(.99), q(1)); };
    fprintf(out, "frames %u, picture %s\n", m.frame, card ? card->describe().c_str() : "original");
    if (card && enhanced && m.frame) fprintf(out, "per frame: primitives %.0f passes %.1f batches %.0f pixels sent %.0f\n", double(card->drawn) / m.frame, double(card->steps) / m.frame, double(card->batches) / m.frame, double(card->uploaded) / m.frame);
    if (card && enhanced) { auto& x = card->exact; double all = double(std::max<u64>(1, x.whole + x.partial + x.none)); fprintf(out, "polygons with exact vertices: all %.1f%%, some %.1f%%, none %.1f%%\n", 100 * double(x.whole) / all, 100 * double(x.partial) / all, 100 * double(x.none) / all); } line("work", work); line("interval", interval); fprintf(out, "sound gaps %zu, at frames:", gapFrames.size()); for (auto& g : gapFrames) fprintf(out, " %u", g.first); fprintf(out, "\nsound reserve ms: average %.0f lowest %.0f\n", level / 176.4, lowest / 176.4); fclose(out);
  }
  m.gte.precise = nullptr; card.reset();
  std::string saving; if (!content.save(saving)) { error = saving; code = 2; }
  // With a snapshot path, the caller prepares the missing code and reports it.
  if (code == 3 && !o.get("snapshot").empty()) { SDL_Quit(); return code; }
  if (code) { fail(error); return code; }
  if (sound) SDL_DestroyAudioStream(sound);
  SDL_Quit(); return 0;
}

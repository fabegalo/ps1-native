// Windowed session: original picture, sound and controls through SDL3.
// --gpu enhanced draws the picture on the graphics card at --scale times the original resolution; F8 compares it with the original.
// Textures are smoothed there, or left in blocks with --textures original; F6 changes it.
// --aspect 16:9, 21:9 or 32:9 shows more of 3D scenes to both sides; F5 changes between that and 4:3. Letters keep their shape in the middle, or get wider with --letters wide.
// --upscale fsr or linear is how a picture smaller than the screen grows, --sharpness and --bloom go from 0 to 100, --dither original brings back the console's pattern of dots.
// --fps 60 or 120 draws pictures between those of the game, which come a part of its picture later. --between <frame> measures them: each picture made from its two neighbours against the real one; --tears on tells in which of them shapes that meet came apart.
// --hdr on uses the light of an HDR screen for bright things. --vrr on is for monitors that follow the pace of the picture (FreeSync, G-Sync); on others it tears.
// --cd 2 to 16 reads data faster than the console's drive and --cpu 101 to 400 speeds up its processor. Both change what games see, so they are off.
// --tv composite or rgb shows either picture as on a tube television with that cable; F7 changes between them and the plain picture.
// The controllers are DualShocks: F3 or the gamepad's middle button turns the sticks on or off, and games do it themselves. --rumble off keeps them still, --pads digital has buttons only.
// F11 fullscreen, F10 opens the lid or closes it with the disc inside, F9 changes to the next disc of the game, Esc leaves. Keyboard: arrows, Z cross, X circle, A square, S triangle, Q/W L1/R1, 1/2 L2/R2, Enter start, Backspace select.
#include "enhanced.h"
#include "pads.h"
#include "session.h"
#ifdef PS1_ACHIEVEMENTS
#include "achievements.h"
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <fstream>

namespace {
// Counts the times the sound device asked for more than was queued, which is heard as a click.
struct Gaps { std::atomic<bool> playing{false}; std::atomic<u32> count{0}; };
void SDLCALL onNeed(void* data, SDL_AudioStream*, int missing, int) { auto& g = *(Gaps*)data; if (missing > 0 && g.playing) g.count++; }
// Every --every frames, counting from --from, writes both pictures of the same moment and prints how far apart they are.
void compare(Machine& m, Enhanced& e, const std::string& path, Tv tv) {
  Frame a, b, big; m.gpu.scanout(a); const auto d = m.gpu.display(); if (!a.width || !a.height || !e.capture(b, d, a.width, a.height, false) || !e.capture(big, d, u32(1080 * e.wide.shape() + 0.5f), 1080, false, tv)) return;
  double sum = 0; u32 far = 0; for (size_t i = 0; i < a.pixels.size(); i++) { int d = 0; for (int s = 0; s < 24; s += 8) d += std::abs(int(a.pixels[i] >> s & 255) - int(b.pixels[i] >> s & 255)); sum += d / 3.0; far += d > 96; }
  printf("frame %u: %ux%u mean difference %.2f, far pixels %.2f%%\n", m.frame, a.width, a.height, sum / double(a.pixels.size()), 100.0 * far / double(a.pixels.size()));
  std::string at = path + std::to_string(m.frame); writeImage(at + "-original.ppm", a); writeImage(at + "-enhanced.ppm", b); writeImage(at + "-large.ppm", big);
}
// What goes to the screen at this moment, which may be a picture in between.
void screened(Machine& m, Enhanced& e, const std::string& path, const char* which, Tv tv) {
  Frame f; const auto d = m.gpu.display(); if (!d.width || !d.height) return;
  e.look(e.shownLast()); const bool ok = e.capture(f, d, u32(1080 * e.wide.shape() + 0.5f), 1080, false, tv); e.look(0); if (ok) writeImage(path + std::to_string(m.frame) + which, f);
}
// Pictures in between against real ones: every picture is made again from the one before and the one after it.
struct Between {
  Frame real, before; u32 at_ = 0, cuts = 0, count = 0, pictures = 0; double made = 0, held = 0, mixed = 0, worst = 0;
  void frame(Machine& m, Enhanced& e, u32 at, const std::string& path) {
    if (e.motion.pictures == pictures) return;
    pictures = e.motion.pictures; Frame now, half; const auto d = m.gpu.display(); if (d.deep || d.off || !e.capture(now, d, 640, 480, false)) return;
    e.look(1); const bool ok = e.between() && e.capture(half, d, 640, 480, false); e.look(0);
    if (ok && real.pixels.size() == now.pixels.size() && before.pixels.size() == now.pixels.size() && m.frame >= at && e.motion.cuts == cuts) {
      double a = 0, b = 0, c = 0; for (size_t i = 0; i < now.pixels.size(); i++) for (int s = 0; s < 24; s += 8) { auto v = [&](const Frame& f) { return int(f.pixels[i] >> s & 255); }; const int r = v(real); a += std::abs(v(half) - r); b += std::abs(v(now) - r); c += std::abs((v(now) + v(before)) / 2 - r); }
      const double n = 3.0 * double(now.pixels.size()); if (b / n > 0.5) { made += a / n; held += b / n; mixed += c / n; count++; }
      if (a - b * 0.3 > worst) { worst = a - b * 0.3; at_ = m.frame; const std::string p = path + "worst"; writeImage(p + "-real.ppm", real); writeImage(p + "-made.ppm", half); writeImage(p + "-now.ppm", now); }
    }
    if (e.motion.cuts != cuts) cuts = e.motion.cuts, before = {}, real = {};
    before = std::move(real); real = std::move(now);
  }
};
int fail(const std::string& text) { fprintf(stderr, "%s\n", text.c_str()); SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ps1-native", text.c_str(), nullptr); SDL_Quit(); return 1; }
}  // namespace

int main(int argc, char** argv) {
  Options o; std::string error; Content content; Script script; auto machine = std::make_unique<Machine>(); Machine& m = *machine;
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) return fail(SDL_GetError());
  if (!parse(argc, argv, o, error) || !script.parse(o.get("press"), error) || !content.attach(m, o, error)) return fail(error);
  const bool paced = o.get("pace") != "off"; const u32 every = (u32)std::stoul(o.get("every", "0")), from = (u32)std::stoul(o.get("from", "0"));
  u32 limit = (u32)std::stoul(o.get("frames", "0")); std::string report = o.get("report");
  SDL_Window* window = SDL_CreateWindow("ps1-native", o.get("gpu") == "enhanced" && o.get("aspect", "4:3") != "4:3" ? 1280 : 960, 720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (o.get("fullscreen") == "on" ? SDL_WINDOW_FULLSCREEN : 0) | (o.get("window") == "hidden" ? SDL_WINDOW_HIDDEN : 0)); if (!window) return fail(SDL_GetError());
  const std::string cable = o.get("tv", "off"); if (cable != "off" && cable != "composite" && cable != "rgb") return fail("--tv is off, composite or rgb");
  // The graphics card draws the enhanced picture, the television or both. Without them the original picture needs only SDL's renderer.
  std::unique_ptr<Enhanced> card; bool original = false; SDL_Renderer* renderer = nullptr; const bool enhanced = o.get("gpu") == "enhanced"; Tv tv = cable == "composite" ? Tv::Composite : cable == "rgb" ? Tv::Rgb : Tv::Off;
  if ((enhanced || tv != Tv::Off) && !(card = Enhanced::create(m.gpu, window, enhanced ? std::max(1u, (u32)std::stoul(o.get("scale", "4"))) : 0, o.get("driver"), error))) {
    fprintf(stderr, "%s\n", error.c_str()); SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "ps1-native", ((enhanced ? "The Enhanced picture is" : "The television effect is") + std::string(" not available on this computer. Starting with the original picture.\n\n") + error).c_str(), window); error.clear();
  }
  const std::string textures = o.get("textures", "smooth"); if (textures != "smooth" && textures != "original") return fail("--textures is smooth or original");
  if (card && enhanced) card->blend = textures == "smooth", card->decoded = &m.mdec.decoded;
  const std::string outlines = o.get("edges", "smooth"); if (outlines != "smooth" && outlines != "original") return fail("--edges is smooth or original");
  if (card && enhanced && outlines == "smooth" && !card->edges(true)) fprintf(stderr, "the graphics card cannot smooth the edges: %s\n", SDL_GetError());
  const std::string shape = o.get("aspect", "4:3"); if (shape != "4:3" && shape != "16:9" && shape != "21:9" && shape != "32:9") return fail("--aspect is 4:3, 16:9, 21:9 or 32:9");
  const float widest = shape == "16:9" ? 16.f / 9 : shape == "21:9" ? 64.f / 27 : shape == "32:9" ? 32.f / 9 : 0; if (card && enhanced) card->wide.aspect = widest, card->letters = o.get("letters") != "wide";
  if (card && enhanced && o.get("vertices") != "original") m.gte.precise = &card->exact;
  const std::string dots = o.get("dither", "smooth"), grow = o.get("upscale", "fsr"); if (dots != "smooth" && dots != "original") return fail("--dither is smooth or original"); if (grow != "fsr" && grow != "linear") return fail("--upscale is fsr or linear");
  if (card && enhanced) card->dither = dots == "original", card->upscale = grow == "fsr", card->sharp = std::clamp(std::stof(o.get("sharpness", "0")) / 100, 0.f, 1.f), card->bloom = std::clamp(std::stof(o.get("bloom", "0")) / 100, 0.f, 1.f);
  const std::string pace = o.get("fps", "original"); if (pace != "original" && pace != "60" && pace != "120") return fail("--fps is original, 60 or 120");
  const std::string between = o.get("between"); Between check; const bool tears = o.get("tears") == "on"; size_t told = 0; if (card && enhanced) { card->motion.check = tears; if (!between.empty()) card->motion.apart = 2; if (pace != "original" || !between.empty()) card->smoothness(pace == "120" ? 2 : 1); }
  // Only the graphics card can follow an adaptive monitor or fill an HDR screen, so it shows the original picture then too.
  const bool adaptive = o.get("vrr") == "on", hdr = o.get("hdr") == "on";
  if (!card && (adaptive || hdr) && !(card = Enhanced::create(m.gpu, window, 0, o.get("driver"), error))) { fprintf(stderr, "%s\n", error.c_str()); error.clear(); }
  if (card && !card->output(hdr) && hdr) fprintf(stderr, "HDR is off on this screen, so the picture is an ordinary one\n");
  if (!card && !(renderer = SDL_CreateRenderer(window, nullptr))) return fail(SDL_GetError());
  SDL_AudioSpec spec{SDL_AUDIO_S16, 2, 44100}; SDL_AudioStream* sound = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_HIGH);   // a late frame is heard, so busy programs must not delay it
  bool light = false; const bool rumble = o.get("rumble") != "off";
  auto title = [&] { SDL_SetWindowTitle(window, ("ps1-native" + (content.discCount > 1 ? " - disc " + std::to_string(content.tray + 1) + " of " + std::to_string(content.discCount) : "") + (light ? " - analog" : "")).c_str()); }; title();
  Gaps gaps; float level = 0; int lowest = 1 << 30; std::vector<std::pair<u32, u32>> gapFrames; if (sound) { SDL_SetAudioStreamGetCallback(sound, onNeed, &gaps); if (o.get("sound") == "off") SDL_SetAudioStreamGain(sound, 0); }
  if (sound) SDL_ResumeAudioStreamDevice(sound); else fprintf(stderr, "no sound output: %s\n", SDL_GetError());
  SDL_Texture* texture = nullptr; Pads pads; Frame f; u32 tw = 0, th = 0; bool open = true; int code = 0;
  double slack = 0; u64 shownAt = 0; std::vector<double> arrival, halves;
  std::vector<double> work, interval; const u64 hz = SDL_GetPerformanceFrequency(); u64 next = SDL_GetPerformanceCounter(), last = next;
#ifdef PS1_ACHIEVEMENTS
  Achievements<> achievements;
#endif
  while (open && (!limit || m.frame < limit)) {
    for (SDL_Event e; SDL_PollEvent(&e);) {
      if (e.type == SDL_EVENT_QUIT) open = false;
      if (hdr && card && (e.type == SDL_EVENT_WINDOW_HDR_STATE_CHANGED || e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED)) card->output(hdr);
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) open = false;
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11 && !e.key.repeat) SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F8 && !e.key.repeat) original = !original;
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F5 && !e.key.repeat && card && enhanced) card->wide.toggle(widest ? widest : 16.f / 9);
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F4 && !e.key.repeat && !(e.key.mod & SDL_KMOD_ALT) && card && enhanced) card->edges(!card->smoothEdges());
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F6 && !e.key.repeat && card) card->blend = !card->blend;
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F7 && !e.key.repeat) {
        if (!card) {   // from here on the graphics card shows the original picture
          SDL_DestroyRenderer(renderer); renderer = nullptr; texture = nullptr; tw = th = 0;
          if (!(card = Enhanced::create(m.gpu, window, 0, o.get("driver"), error))) { fprintf(stderr, "%s\n", error.c_str()); error.clear(); if (!(renderer = SDL_CreateRenderer(window, nullptr))) return fail(SDL_GetError()); }
        }
        tv = !card || tv == Tv::Rgb ? Tv::Off : tv == Tv::Off ? Tv::Composite : Tv::Rgb;
      }
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F10 && !e.key.repeat) content.lid(m, m.cdrom.disc == nullptr);
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F9 && !e.key.repeat && content.discCount > 1) { content.change(m, (content.tray + 1) % content.discCount); title(); }
      pads.event(e, m.serial);
    }
    u64 begin = SDL_GetPerformanceCounter(); script.drive(m, content); if (paced) pads.drive(m.serial);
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
    if (paced && rumble) pads.shake(m.serial);
    if (m.serial.pads[0].analog != light) { light = !light; title(); }
#ifdef PS1_ACHIEVEMENTS
    achievements.frame(m, content, o);  // one vertical blank, before lid changes or interpolated pictures
#endif
    content.frame(m); m.audio.clear();
    if (!card) m.gpu.scanout(f);
    if (renderer && f.width && f.height) {
      if (tw != f.width || th != f.height) { if (texture) SDL_DestroyTexture(texture); texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, int(tw = f.width), int(th = f.height)); }
      if (texture) SDL_UpdateTexture(texture, nullptr, f.pixels.data(), int(f.width * 4));
    }
    if (card) { card->wide.frame(m.gpu.display()); m.gte.across = card->wide.across(); }
    if (card && every && m.frame >= from && m.frame % every == 0) { if (widest) printf("scene %.0f%% holes %.0f%% painted %.0f%% ", 100 * card->wide.part, 100 * card->wide.holes, 100 * card->wide.painted); compare(m, *card, o.get("images", "frame-"), tv); }
    // An adaptive monitor shows each picture when it arrives, so they must arrive evenly, whatever the work of each one.
    u64 waited = 0;
    if (adaptive && paced && card) {
      const double took = double(SDL_GetPerformanceCounter() - begin) / double(hz); slack = std::min(std::max(slack * 0.995, took + 0.0005), 0.012);
      if (const u64 at = begin + u64(slack * double(hz)), now_ = SDL_GetPerformanceCounter(); now_ < at) SDL_DelayPrecise((at - now_) * 1000000000 / hz);
      const u64 now_ = SDL_GetPerformanceCounter(); if (shownAt) arrival.push_back(double(now_ - shownAt) * 1000 / double(hz)); shownAt = now_; waited = now_ - begin - u64(took * double(hz));
    }
    const u64 presented = SDL_GetPerformanceCounter(); if (card) { card->present(original, tv); card->exact.frame++; }
    if (card && !between.empty()) check.frame(m, *card, (u32)std::stoul(between), o.get("images", "between-"));
    work.push_back(double(SDL_GetPerformanceCounter() - begin - waited) * 1000 / double(hz));
    if (renderer) { int w, h; SDL_GetRenderOutputSize(renderer, &w, &h); float s = std::min(float(w) / 4, float(h) / 3); SDL_FRect r{(float(w) - s * 4) / 2, (float(h) - s * 3) / 2, s * 4, s * 3};
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255); SDL_RenderClear(renderer); if (texture) SDL_RenderTexture(renderer, texture, nullptr, &r); SDL_RenderPresent(renderer); }
    const bool kept = card && every && m.frame >= from && m.frame % every == 0 && card->motion.rate; if (kept) screened(m, *card, o.get("images", "frame-"), "-first.ppm", tv);
    if (tears && card) for (; told < card->motion.tears.size(); told++) if (const u32 n = card->motion.tears[told], b = card->motion.stretches[told]; n || b) printf("frame %llu torn %u stretched %u\n", (unsigned long long)m.frame, n, b);
    if (!paced) { if (card && card->motion.rate > 1 && !original) { card->again(original, tv); if (kept) screened(m, *card, o.get("images", "frame-"), "-second.ppm", tv); } continue; }
    // Twice for each picture of the console: the second one half of its time after the first.
    if (card && card->motion.rate > 1 && !original) {
      const u64 half = u64(double(hz) / (m.gpu.pal ? 49.76 : 59.82) / 2), at = std::min(presented + half, next + half * 2 - hz / 2000), now_ = SDL_GetPerformanceCounter();
      if (now_ < at) SDL_DelayPrecise((at - now_) * 1000000000 / hz);
      if (card->again(original, tv)) { const u64 shownNow = SDL_GetPerformanceCounter(); halves.push_back(double(shownNow - presented) * 1000 / double(hz)); }
    }
    next += u64(double(hz) / (m.gpu.pal ? 49.76 : 59.82)); u64 now = SDL_GetPerformanceCounter();
    if (now < next) SDL_DelayPrecise((next - now) * 1000000000 / hz); else if (now - next > hz / 10) next = now;    // never replay a long stall
    now = SDL_GetPerformanceCounter(); interval.push_back(double(now - last) * 1000 / double(hz)); last = now;
  }
  if (!report.empty()) if (FILE* out = fopen(report.c_str(), "w")) {
    auto line = [&](const char* name, std::vector<double> t) { if (t.size() < 2) return; std::sort(t.begin(), t.end()); double sum = 0; for (double v : t) sum += v; auto q = [&](double p) { return t[size_t(p * double(t.size() - 1))]; }; fprintf(out, "%s ms: mean %.2f median %.2f p99 %.2f max %.2f\n", name, sum / double(t.size()), q(.5), q(.99), q(1)); };
    fprintf(out, "frames %u, picture %s\n", m.frame, card ? card->describe().c_str() : "original");
    for (int i = 0; i < 2; i++) if (auto& p = m.serial.pads[i]; m.serial.connected[i]) fprintf(out, "controller %d: %s, motors started %u times\n", i + 1, p.plain ? "digital" : p.analog ? "DualShock, analog" : "DualShock, digital", p.shaken);
    if (card && enhanced && m.frame) fprintf(out, "per frame: primitives %.0f passes %.1f batches %.0f pixels sent %.0f\n", double(card->drawn) / m.frame, double(card->steps) / m.frame, double(card->batches) / m.frame, double(card->uploaded) / m.frame);
    if (card && card->wide.frames) fprintf(out, "wide pictures: %u, changes of shape: %u%s\n", card->wide.frames, card->wide.changes, card->wide.refused ? ", back to 4:3 because the sides stay empty" : "");
    if (card && enhanced) { auto& x = card->exact; double all = double(std::max<u64>(1, x.whole + x.partial + x.none)); fprintf(out, "polygons with exact vertices: all %.1f%% (%.1f%% worked out), some %.1f%%, none %.1f%%\n", 100 * double(x.whole) / all, 100 * double(x.completed) / all, 100 * double(x.partial) / all, 100 * double(x.none) / all); } if (card && card->motion.pictures) { auto& x = card->motion; const double all = double(std::max<u64>(1, x.shapes)) / 100; fprintf(out, "pictures of the game %u, shown for 1 to 8 screens:", x.pictures); for (u32 i = 1; i < 9; i++) fprintf(out, " %u", x.every[i]); fprintf(out, "\nshapes found by model %.1f%%, by order %.1f%%, by texture %.1f%%, by neighbours %.1f%%; cuts %u, movements of the view %u, pictures in between %u\n", double(x.byModel) / all, double(x.byOrder) / all, double(x.byLook) / all, double(x.byPlace) / all, x.cuts, x.views, card->between()); if (x.check) fprintf(out, "torn corners: %.2f a picture, most %u\n", double(x.torn) / double(std::max<size_t>(1, x.tears.size())), x.worst); }
    if (check.count) fprintf(out, "made pictures against %u real ones: difference %.2f, held picture %.2f, mix of both %.2f; worst at frame %u\n", check.count, check.made / check.count, check.held / check.count, check.mixed / check.count, check.at_);
    line("work", work); line("interval", interval); line("arrival", arrival); line("second picture after", halves); fprintf(out, "sound gaps %zu, at frames:", gapFrames.size()); for (auto& g : gapFrames) fprintf(out, " %u", g.first); fprintf(out, "\nsound reserve ms: average %.0f lowest %.0f\n", level / 176.4, lowest / 176.4); fclose(out);
  }
  m.gte.precise = nullptr; card.reset();
  std::string saving; if (!content.save(saving)) { error = saving; code = 2; }
  // With a snapshot path, the caller prepares the missing code and reports it.
  if (code == 3 && !o.get("snapshot").empty()) { SDL_Quit(); return code; }
  if (code) { fail(error); return code; }
  if (sound) SDL_DestroyAudioStream(sound);
  SDL_Quit(); return 0;
}

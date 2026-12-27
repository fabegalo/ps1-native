// Headless console: runs prepared code for a number of frames and reports what happened.
// Exit codes: 0 finished, 2 bad input, 3 code not prepared, 4 unsupported hardware use.
#include "session.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>

int main(int argc, char** argv) {
  Options o; std::string error; Script script; Content content; auto machine = std::make_unique<Machine>(); Machine& m = *machine;
  if (!parse(argc, argv, o, error) || !script.parse(o.get("press"), error) || !content.attach(m, o, error)) { fprintf(stderr, "%s\n", error.c_str()); return 2; }
  std::string tty, trace; m.tty = &tty; if (!o.get("disc-trace").empty()) m.cdrom.trace = &trace; u32 frames = (u32)std::stoul(o.get("frames", "600")), every = (u32)std::stoul(o.get("every", "0")); int code = 0;
  std::vector<double> times; Frame shot; std::string images = o.get("images"); std::ofstream heard; if (auto p = o.get("audio"); !p.empty()) heard.open(p, std::ios::binary);   // 16-bit stereo at 44.1 kHz
  while (m.frame < frames) {
    script.drive(m, content); auto t0 = std::chrono::steady_clock::now(); auto stop = m.runFrame();
    if (stop == Machine::Stop::Missing) {
      printf("missing %08x frame %u\n", m.pc, m.frame); std::ofstream f(o.get("snapshot", "missing.ram"), std::ios::binary); f.write((const char*)m.ram, RamSize); code = 3; break;
    }
    if (stop == Machine::Stop::Unsupported) { printf("unsupported %s at %08x frame %u\n", m.unsupported.c_str(), m.pc, m.frame); code = 4; break; }
    m.gpu.scanout(shot); times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count()); if (heard.is_open()) heard.write((const char*)m.audio.data(), std::streamsize(m.audio.size() * 2)); m.audio.clear(); content.frame(m);
    if (every && !images.empty() && m.frame % every == 0) writeImage(images + std::to_string(m.frame) + ".ppm", shot);
  }
  if (!images.empty()) { m.gpu.scanout(shot); writeImage(images + "last.ppm", shot); }
  if (auto p = o.get("tty"); !p.empty()) std::ofstream(p, std::ios::binary) << tty;
  if (auto p = o.get("disc-trace"); !p.empty()) std::ofstream(p, std::ios::binary) << trace;
  double sum = 0; for (double t : times) sum += t;
  std::sort(times.begin(), times.end()); auto q = [&](double f) { return times.empty() ? 0 : times[size_t(f * double(times.size() - 1))]; };
  printf("frames %u, frame time ms: mean %.2f median %.2f p99 %.2f max %.2f; instructions %llu; primitives %llu; pixels %llu; display %ux%u; unmapped %llu (first %08x)\n", m.frame, times.empty() ? 0 : sum / double(times.size()), q(.5), q(.99), q(1),
         (unsigned long long)m.retired, (unsigned long long)m.gpu.primitives, (unsigned long long)m.gpu.pixels, shot.width, shot.height, (unsigned long long)m.unmapped, m.firstUnmapped);
  if (!content.save(error)) { fprintf(stderr, "%s\n", error.c_str()); return 2; }
  return code;
}

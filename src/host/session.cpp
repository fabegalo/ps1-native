#include "session.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {
const Module* load(const std::string& path) {
#ifdef _WIN32
  HMODULE m = LoadLibraryW(std::filesystem::path(path).wstring().c_str());
  return m ? (const Module*)(void*)GetProcAddress(m, "ps1_module") : nullptr;
#else
  void* m = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  return m ? (const Module*)dlsym(m, "ps1_module") : nullptr;
#endif
}
}  // namespace

bool parse(int argc, char** argv, Options& o, std::string& error) {
  for (int i = 1; i < argc; i += 2) {
    std::string k = argv[i]; if (k.rfind("--", 0) || i + 1 >= argc) { error = "expected --option value, found " + k; return false; }
    o.values[k.substr(2)] = argv[i + 1];
  }
  return true;
}

bool Content::attach(Machine& m, const Options& o, std::string& error) {
  if (!m.loadFirmware(o.get("bios"))) { error = "firmware must be an original 512 KiB image"; return false; }
  for (const char* name : {"module", "game"}) {
    std::string path = o.get(name); if (path.empty() && name[0] == 'g') continue;
    const Module* module = load(path); if (!module) { error = "cannot load native module " + path; return false; }
    if (!m.addModule(*module)) { error = "native module was prepared for another runtime version: " + path; return false; }
  }
  // The discs of one game: --disc, --disc2 and so on. --tray names the one inside.
  for (; discCount < MaxDiscs; discCount++) { auto d = o.get(discCount ? "disc" + std::to_string(discCount + 1) : "disc"); if (d.empty()) break; if (!discs[discCount].load(d, error)) return false; }
  if (discCount) {
    tray = (u32)std::stoul(o.get("tray", "1")) - 1; if (tray >= discCount) { error = "no such disc: " + o.get("tray"); return false; }
    if (o.get("lid") != "open") m.cdrom.disc = &discs[tray];
  }
  // Both change the timing that games see, so they stay as on the console unless asked for.
  m.cdrom.fast = std::stoi(o.get("cd", "1")); m.speed = (u32)std::stoul(o.get("cpu", "100"));
  if (m.cdrom.fast < 1 || m.cdrom.fast > 16) { error = "--cd is how many times faster the disc is, from 1 to 16"; return false; }
  if (m.speed < 100 || m.speed > 400) { error = "--cpu is the speed of the processor in percent, from 100 to 400"; return false; }
  const std::string voices = o.get("voices", "original"); if (voices != "original" && voices != "clear") { error = "--voices is original or clear"; return false; }
  m.spu.clear = voices == "clear";
  const std::string kind = o.get("pads", "dualshock"); if (kind != "dualshock" && kind != "digital") { error = "--pads is dualshock or digital"; return false; }
  for (auto& p : m.serial.pads) p.plain = kind == "digital";
  for (int i = 0; i < 2; i++) {
    cardPaths[i] = o.get("card" + std::to_string(i + 1)); if (cardPaths[i].empty()) continue;
    auto& data = cards[i].data; std::ifstream f(cardPaths[i], std::ios::binary);
    if (f) { data.assign(std::istreambuf_iterator<char>(f), {}); if (data.size() != 0x20000) { error = "memory card must be 128 KiB: " + cardPaths[i]; return false; } }
    else data.assign(0x20000, 0);         // blank card: the original menu formats it
    m.serial.cards[i] = &cards[i];
  }
  return true;
}

bool Content::save(std::string& error) {
  for (int i = 0; i < 2; i++) if (cards[i].dirty) {
    std::string part = cardPaths[i] + ".part"; { std::ofstream f(part, std::ios::binary); f.write((const char*)cards[i].data.data(), (std::streamsize)cards[i].data.size()); if (!f.flush()) { error = "cannot write " + part; return false; } }
    std::error_code e; std::filesystem::rename(part, cardPaths[i], e); if (e) { error = "cannot replace " + cardPaths[i]; return false; }
    cards[i].dirty = false;
  }
  return true;
}

void Content::frame(Machine& m) {
  if (closing && !--closing) lid(m, true);
  bool now = false;
  for (int i = 0; i < 2; i++) { if (cardWrites[i] != cards[i].writes) { cardWrites[i] = cards[i].writes; cardQuiet[i] = 0; } else if (cards[i].dirty && ++cardQuiet[i] == 30) now = true; }
  std::string later; if (now) save(later);   // a failure is tried again and reported when the session ends
}

bool Script::parse(const std::string& s, std::string& error) {
  static const std::map<std::string, int> names = {{"select", 0}, {"l3", 1}, {"r3", 2}, {"start", 3}, {"up", 4}, {"right", 5}, {"down", 6}, {"left", 7}, {"l2", 8}, {"r2", 9}, {"l1", 10}, {"r1", 11}, {"triangle", 12}, {"circle", 13}, {"cross", 14}, {"square", 15}};
  std::stringstream in(s); std::string item;
  static const std::map<std::string, int> axes = {{"rx", 0}, {"ry", 1}, {"lx", 2}, {"ly", 3}};
  while (std::getline(in, item, ',')) {
    auto colon = item.find(':'); std::string what = colon == item.npos ? "" : item.substr(colon + 1);
    if (what == "insert" || what == "eject") { lids.push_back({(u32)std::stoul(item), 0, what == "insert"}); continue; }
    if (what.size() == 5 && !what.compare(0, 4, "disc") && what[4] > '0' && what[4] <= '9') { lids.push_back({(u32)std::stoul(item), u32(what[4] - '0'), true}); continue; }
    if (what == "plug" || what == "unplug") { plugs.push_back({(u32)std::stoul(item), what == "plug"}); continue; }
    const bool two = what.size() > 2 && !what.compare(what.size() - 2, 2, "@2"); if (two) { what.resize(what.size() - 2); second = true; }
    if (what == "analog") { presses.push_back({(u32)std::stoul(item), 0, int(two)}); continue; }
    if (what.size() > 3 && what[2] == '=' && axes.count(what.substr(0, 2))) { sticks.push_back({(u32)std::stoul(item), int(two), axes.at(what.substr(0, 2)), (u8)std::stoul(what.substr(3))}); continue; }
    auto b = names.find(what);
    if (b == names.end()) { error = "invalid input " + item; return false; }
    presses.push_back({(u32)std::stoul(item), u16(1u << b->second), int(two)});
  }
  if (!plugs.empty()) second = !plugs.front().in;
  return true;
}
void Script::drive(Machine& m, Content& c) const { press(m.serial, m.frame); for (auto& l : lids) if (l.frame == m.frame) { if (l.disc) c.change(m, l.disc - 1); else c.lid(m, l.close); } }
u16 Script::at(u32 f, int port) const { u16 v = 0xffff; for (auto& p : presses) if (p.port == port && f >= p.frame && f < p.frame + 8) v &= u16(~p.mask); return v; }
void Script::press(Serial& s, u32 f) const { bool in = second; for (auto& p : plugs) if (f >= p.frame) in = p.in; s.connected[1] = in; for (int i = 0; i < 2; i++) { s.buttons[i] = at(f, i); std::fill_n(s.pads[i].sticks, 4, u8(0x80)); }
  for (auto& p : presses) if (!p.mask && p.frame == f) s.pads[p.port].press();
  for (auto& p : sticks) if (f >= p.frame) s.pads[p.port].sticks[p.axis] = p.at;
}

bool writeImage(const std::string& path, const Frame& f) {
  FILE* o = fopen(path.c_str(), "wb"); if (!o) return false;
  fprintf(o, "P6 %u %u 255\n", f.width, f.height); for (u32 p : f.pixels) { u8 b[] = {u8(p >> 16), u8(p >> 8), u8(p)}; fwrite(b, 1, 3, o); }
  return fclose(o) == 0;
}

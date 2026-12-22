#include "session.h"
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
  const Module* module = load(o.get("module")); if (!module) { error = "cannot load native module " + o.get("module"); return false; }
  if (!m.addModule(*module)) { error = "native module was prepared for another runtime version"; return false; }
  if (auto d = o.get("disc"); !d.empty()) { if (!disc.load(d, error)) return false; m.cdrom.disc = &disc; }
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

bool Script::parse(const std::string& s, std::string& error) {
  static const std::map<std::string, int> names = {{"select", 0}, {"start", 3}, {"up", 4}, {"right", 5}, {"down", 6}, {"left", 7}, {"l2", 8}, {"r2", 9}, {"l1", 10}, {"r1", 11}, {"triangle", 12}, {"circle", 13}, {"cross", 14}, {"square", 15}};
  std::stringstream in(s); std::string item;
  while (std::getline(in, item, ',')) {
    auto colon = item.find(':'); auto b = colon == item.npos ? names.end() : names.find(item.substr(colon + 1));
    if (b == names.end()) { error = "invalid input " + item; return false; }
    presses.push_back({(u32)std::stoul(item), u16(1u << b->second)});
  }
  return true;
}
u16 Script::at(u32 f) const { u16 v = 0xffff; for (auto& p : presses) if (f >= p.frame && f < p.frame + 8) v &= u16(~p.mask); return v; }

bool writeImage(const std::string& path, const Frame& f) {
  FILE* o = fopen(path.c_str(), "wb"); if (!o) return false;
  fprintf(o, "P6 %u %u 255\n", f.width, f.height); for (u32 p : f.pixels) { u8 b[] = {u8(p >> 16), u8(p >> 8), u8(p)}; fwrite(b, 1, 3, o); }
  return fclose(o) == 0;
}

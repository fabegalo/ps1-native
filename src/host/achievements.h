#pragma once
#include "session.h"
#include <native_achievements.hpp>

// A session follows the disc in the closed tray. The CUE identifies the
// original game; prepared track lists and native modules are not disc images.
template<class Client = native_ra::Session>
struct Achievements {
  Client client;
  const Disc* current = nullptr;
  void frame(const Machine& m, const Content& content, const Options& options) {
    if (current != m.cdrom.disc) {
      if (current) client.stop();
      current = m.cdrom.disc;
      if (current) {
        auto cue = options.get(content.tray ? "cue" + std::to_string(content.tray + 1) : "cue");
        if (!cue.empty()) client.start(native_ra::Console::PlayStation, cue.c_str());
      }
    }
    // rc_memory_regions_playstation places the 1 KiB scratchpad after RAM.
    if (current) client.frame({m.ram, RamSize, m.scratch.data(), static_cast<u32>(m.scratch.size())});
  }
};

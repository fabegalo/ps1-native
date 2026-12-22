// Options and content loading shared by the windowed session and the headless console.
#pragma once
#include "machine.h"
#include <map>
#include <string>
#include <vector>

struct Options { std::map<std::string, std::string> values; std::string get(const std::string& k, const std::string& d = "") const { auto i = values.find(k); return i == values.end() ? d : i->second; } };
bool parse(int argc, char** argv, Options&, std::string& error);

constexpr u32 MaxDiscs = 9;
struct Content {
  Disc discs[MaxDiscs]; u32 discCount = 0, tray = 0, closing = 0; MemoryCard cards[2]; std::string cardPaths[2]; u32 cardWrites[2]{}, cardQuiet[2]{};
  bool attach(Machine&, const Options&, std::string& error);
  void lid(Machine& m, bool close) { closing = 0; if (discCount && close != (m.cdrom.disc != nullptr)) m.cdrom.lid(close ? &discs[tray] : nullptr); }
  void change(Machine& m, u32 disc) { if (disc >= discCount) return; lid(m, false); tray = disc; closing = 120; }   // opens the lid and closes it two seconds later
  bool save(std::string& error);        // writes changed memory cards
  void frame(Machine&);                 // once per frame: closes the lid, and writes cards half a second after the console stops writing
};
// frame:button, for scripted input: "600:down,640:circle" presses each button for eight frames
struct Script { struct Press { u32 frame; u16 mask; };
  struct Lid { u32 frame, disc; bool close; }; std::vector<Lid> lids; void drive(Machine&, Content&) const;   // "900:insert", "2000:eject" and "2500:disc2"
  std::vector<Press> presses; bool parse(const std::string&, std::string& error); u16 at(u32 frame) const; };
bool writeImage(const std::string& path, const Frame&);

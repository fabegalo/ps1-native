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
// frame:button, for scripted input: "600:down,640:circle" presses each button for eight frames.
// "600:analog" presses the Analog button and "600:lx=0" holds a stick there, from 0 to 255 with 128 in the middle, until the next one.
// "600:down@2" is controller 2, which "2000:plug" plugs in and "3000:unplug" takes out. Without either it is there from the start if a button of it is used.
struct Script { struct Press { u32 frame; u16 mask; int port; }; struct Plug { u32 frame; bool in; };
  struct Lid { u32 frame, disc; bool close; }; std::vector<Lid> lids; struct Stick { u32 frame; int port, axis; u8 at; }; std::vector<Stick> sticks; void drive(Machine&, Content&) const;   // "900:insert", "2000:eject" and "2500:disc2"
  std::vector<Press> presses; std::vector<Plug> plugs; bool second = false; bool parse(const std::string&, std::string& error); u16 at(u32 frame, int port) const; void press(Serial&, u32 frame) const; };
bool writeImage(const std::string& path, const Frame&);

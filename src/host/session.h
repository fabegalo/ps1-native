// Options and content loading shared by the windowed session and the headless console.
#pragma once
#include "machine.h"
#include <map>
#include <string>
#include <vector>

struct Options { std::map<std::string, std::string> values; std::string get(const std::string& k, const std::string& d = "") const { auto i = values.find(k); return i == values.end() ? d : i->second; } };
bool parse(int argc, char** argv, Options&, std::string& error);

struct Content {
  Disc disc; MemoryCard cards[2]; std::string cardPaths[2];
  bool attach(Machine&, const Options&, std::string& error);
  bool save(std::string& error);        // writes changed memory cards
};
// name=button, for scripted input: "600:down,640:circle" presses each button for eight frames
struct Script { struct Press { u32 frame; u16 mask; }; std::vector<Press> presses; bool parse(const std::string&, std::string& error); u16 at(u32 frame) const; };
bool writeImage(const std::string& path, const Frame&);

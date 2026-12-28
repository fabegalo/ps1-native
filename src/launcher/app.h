// State and work of the management launcher. It lists content, prepares it and starts sessions through the project's own scripts.
#pragma once
#include <SDL3/SDL.h>
#include <atomic>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

struct Firmware { std::string path, id, version, region; bool ready = false; };
struct Game { std::string path, title, serial, region, problem, id, picture; std::vector<int> discs; double bytes = 0; bool added = false; std::set<std::string> ready; };
struct Save { std::string title; int blocks = 0; };
struct Card { std::string path; bool formatted = false; std::vector<Save> saves; int used() const { int n = 0; for (auto& s : saves) n += s.blocks; return n; } };
struct Library { bool built = false; std::string compiler; std::vector<Firmware> firmware; std::vector<Game> games; Card cards[2]; };

enum class Page { Home, Library, Cards, Settings };
enum class Tone { Neutral, Ok, Warn, Err, Info };
// List: read the content. Change: add to the library or remove from it. Prepare: translate. Play: prepare if needed and open the console.
enum class Kind { List, Change, Prepare, Play };
struct Job { Kind kind; std::vector<std::string> arguments; std::string title{}, game{}; };      // game: its path, or empty for the console

struct App {
  std::string root, base; bool english = false, fullscreen = false; std::string firmware;     // empty: chosen for each game
  int wide = 0;                                                                              // Enhanced shows more to both sides of 3D scenes: 0 4:3, 1 16:9, 2 21:9, 3 32:9
  bool soft = true, outlines = true;                                                         // Enhanced smooths textures, and the edges of polygons
  bool rumble = true;                                                                        // gamepads vibrate
  int cd = 1, cpu = 100;                                                                     // speed of the disc drive, and of the processor in percent
  int sharp = 0, bloom = 0;                                                                  // Enhanced: sharper picture and light around bright places, in percent
  int fps = 0;                                                                               // Enhanced draws pictures between those of the game: 0 no, or 60 or 120 a second
  bool dots = false, hdr = false, vrr = false, clear = false;                                // original dots between colours, HDR screen, variable refresh rate, clearer sound
  int tv = 0;                                                                                // television effect: 0 off, 1 composite cable, 2 RGB cable
  int scale = 0;                                                                             // Enhanced resolution; 0 is Fidelity, the original picture
  Library library; bool loaded = false; std::string blocked;                                 // why nothing can run at all
  Page page = Page::Home; std::string selected, query;
  // Work in progress and the result of the last one.
  bool busy = false, cancelled = false; Job job; std::string what, stage; int done = 0, total = 0; Uint64 since = 0;
  struct { Tone tone = Tone::Neutral; std::string title, text, log; Job again; } result; bool details = false;
  std::deque<Job> queue; std::vector<std::string> extra;                // extra: more session options, for reviews

  ~App();
  void open(Uint32 wakeEvent);
  void start(Job);                       // now, or after the work in progress
  void cancel();
  bool pump();                           // applies what the worker reported; true when something changed
  bool session() const { return busy && job.kind == Kind::Play && stage == "play"; }

  const Firmware* firmwareFor(const Game*) const;
  bool ready(const Game&) const;
  const Game* game(const std::string& path) const { for (auto& g : library.games) if (g.path == path) return &g; return nullptr; }
  void play(const Game*, bool menu); void prepare(const Game*); void add(const std::string& path); void remove(const Game&);
  void save() const;
  const char* tr(const char* pt, const char* en) const { return english ? en : pt; }

 private:
  struct Report { std::vector<std::string> lines; bool ended = false; int code = 0; };
  void work(Job); void list(const std::vector<std::string>&); void finish(int code); std::string preferences() const { return root + ".local/launcher.txt"; }
  std::thread worker; std::mutex lock; Report report; std::vector<std::string> lines; std::atomic<bool> stop{false}; std::string python; Uint32 wake = 0;
};
std::vector<std::string> split(const std::string&, char);

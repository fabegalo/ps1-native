#include "achievements.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

using namespace native_ra;
using namespace std::chrono_literals;
#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #test); std::exit(1); } } while (0)

// Exercise the same client and memory callback as the game without a saved account or a network.
struct Offline {
  std::string cue;
  int starts = 0, stops = 0, frames = 0;
  std::atomic<int> awards{};
  std::unique_ptr<Client> consumer;
  Response post(std::string_view data) {
    if (data.starts_with("r=login2&")) return {200, R"({"Success":true,"User":"Tester","Token":"local","Score":1,"Messages":0})"};
    if (data.starts_with("r=achievementsets&")) return {200, R"({
      "Success":true,"GameId":7,"Title":"Fixture","ConsoleId":12,"ImageIconUrl":"https://example.invalid/test",
      "RichPresenceGameId":7,"RichPresencePatch":"","Sets":[{"AchievementSetId":8,"GameId":7,"Title":null,
      "Type":"core","ImageIconUrl":"https://example.invalid/test","Achievements":[
      {"ID":9,"Title":"Scratch","Description":"PS1 memory","Points":1,"Flags":3,"Author":"Test",
       "MemAddr":"0xH1fffff=1_0xH2003ff=2","BadgeName":"00001","Created":1600000000,"Modified":1600000000}],"Leaderboards":[]}]})"};
    CHECK(data.find("&h=0") != data.npos);
    if (data.starts_with("r=startsession&")) return {200, R"({"Success":true,"Unlocks":[],"HardcoreUnlocks":[]})"};
    CHECK(data.starts_with("r=awardachievement&"));
    ++awards;
    return {200, R"({"Success":true,"AchievementID":9,"Score":2,"SoftcoreScore":2})"};
  }
  void start(Console id, const char* path) {
    CHECK(static_cast<unsigned>(id) == 12);
    cue = path; ++starts;
    consumer = std::make_unique<Client>(id, [this](auto, auto body, auto) { return post(body); }, [](auto) {});
    consumer->load({"Tester","local"}, "1234567890abcdef1234567890abcdef");
  }
  void stop() { ++stops; consumer.reset(); }
  void frame(Memory memory) {
    CHECK(consumer && memory.size == 0x200000 && memory.extra_size == 0x400);
    uint8_t b = 0; CHECK(!memory.read(0x200400, &b, 1));
    ++frames;
    consumer->frame(memory);
  }
};

int main(int argc, char** argv) {
  if (argc > 1) {
    auto hash = identify(Console::PlayStation, argv[1]);
    if (argc == 3) CHECK(hash == argv[2]);
    else CHECK(!hash.empty());
    return 0;
  }
  auto machine = std::make_unique<Machine>();
  Machine& m = *machine;
  Content content;
  content.discCount = 2;
  Options options;
  options.values = {{"disc", "tracks.txt"}, {"cue", "First.cue"}, {"cue2", "Second.cue"}};
  Achievements<Offline> session;
  auto& c = session.client;
  auto frame = [&] { session.frame(m, content, options); content.frame(m); };
  frame();
  CHECK(!c.starts && !c.frames);
  content.lid(m, true);
  frame();
  CHECK(c.cue == "First.cue" && c.frames == 1 && c.starts == 1);
  for (int i = 0; i < 1000 && !c.consumer->active(); ++i) { frame(); std::this_thread::sleep_for(1ms); }
  CHECK(c.consumer->active());
  m.ram[0x1fffff] = 1;
  for (int i = 0; i < 10; ++i) frame();
  CHECK(!c.awards);
  m.scratch[0x3ff] = 2;
  for (int i = 0; i < 1000 && !c.awards; ++i) { frame(); std::this_thread::sleep_for(1ms); }
  CHECK(c.awards == 1 && c.starts == 1);
  content.change(m, 1);
  const int before = c.frames;
  for (int i = 0; i < 120; ++i) frame();
  CHECK(c.stops == 1 && c.frames == before);
  frame();
  CHECK(c.cue == "Second.cue" && c.starts == 2 && c.frames == before + 1);
  content.lid(m, false);
  frame();
  CHECK(c.stops == 2 && !c.consumer);
}

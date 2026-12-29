// The one window of the launcher, drawn from the shared state.
#pragma once
#include "app.h"
#include "theme.h"
#include <functional>
#ifdef PS1_ACHIEVEMENTS
#include <future>
#endif

struct Interface {
  App& app; SDL_Renderer* renderer; Interface(App& a, SDL_Renderer* r) : app(a), renderer(r) {}
  std::function<void()> choose;                          // asks for a file to add
  struct Placed { std::string label; ImRect rect; bool enabled; }; std::vector<Placed> placed;   // controls of this frame, for the review script
  void draw();
  ~Interface();
  bool accountBusy() const {
#ifdef PS1_ACHIEVEMENTS
    return accountTask.valid();
#else
    return false;
#endif
  }

 private:
#ifdef PS1_ACHIEVEMENTS
  struct AccountResult { std::string name; bool ok; };
  std::future<AccountResult> accountTask;
  std::string account;
  bool accountError = false;
  char username[128]{}, password[512]{};
  void achievements(const ImRect&);
#endif
  struct Picture { SDL_Texture* texture = nullptr; float width = 0, height = 0; }; std::map<std::string, Picture> pictures;
  ImDrawList* dl = nullptr; std::vector<std::function<void()>> later; bool find = false;
  enum class Style { Primary, Secondary, Ghost, Nav };
  bool button(const char* id, Style, const ImRect&, const std::string& label, const char* glyph = nullptr, bool enabled = true, bool selected = false);
  void toggle(const char* id, const ImRect&, const std::string& label, bool& value);
  void picture(const Game&, const ImRect&, float radius, ImDrawList*);
  void state(const Game&, float x, float y, float right, ImDrawList*);
  void primary(const Game&, const ImRect&, const char* id);
  void home(ImRect); void console(const ImRect&); void library(ImRect); void details(const Game&, const ImRect&); void cards(ImRect); void settings(ImRect); float banner(const ImRect&);
  const char* tr(const char* pt, const char* en) const { return app.tr(pt, en); }
};

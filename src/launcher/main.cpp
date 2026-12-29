// Management launcher: one SDL3 and Dear ImGui window for Windows, Linux and macOS.
// To review it without a person, --try "Biblioteca,Tetris Plus,Jogar" presses those controls in turn, "@5" waits five seconds during work,
// "+path" adds content, --capture <prefix> saves a picture before each step and --session "--frames 600" goes to the console.
#include "pages.h"
#include <SDL3/SDL_main.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <cstdlib>

namespace {
Uint32 wake = 0, chosen = 0;
void SDLCALL picked(void*, const char* const* files, int) { if (!files || !files[0]) return; SDL_Event e{}; e.type = chosen; e.user.data1 = SDL_strdup(files[0]); SDL_PushEvent(&e); }
float scaleOf(SDL_Window* w) { float density = SDL_GetWindowPixelDensity(w), display = SDL_GetWindowDisplayScale(w); return density > 0 && display > 0 ? display / density : 1; }
int fail(const char* text) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ps1-native", text, nullptr); SDL_Quit(); return 1; }
}  // namespace

int main(int argc, char** argv) {
  App app; std::vector<std::string> steps; std::string capture; int width = 1220, height = 800; float forced = 0;
  for (int i = 1; i + 1 < argc; i += 2) {
    std::string k = argv[i], v = argv[i + 1];
    if (k == "--root") { app.root = v; if (!app.root.empty() && app.root.back() != '/' && app.root.back() != '\\') app.root += '/'; } else if (k == "--try") steps = split(v, ','); else if (k == "--capture") capture = v; else if (k == "--session") app.extra = split(v, ' ');
    else if (k == "--size") SDL_sscanf(v.c_str(), "%dx%d", &width, &height); else if (k == "--scale") forced = float(atof(v.c_str()));
  }
  SDL_setenv_unsafe("PYTHONUTF8", "1", 1);
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return fail(SDL_GetError());
  wake = SDL_RegisterEvents(2); chosen = wake + 1; float scale = forced > 0 ? forced : SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()); if (scale <= 0) scale = 1;
#ifdef _WIN32
  SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
#endif
  SDL_Window* window = SDL_CreateWindow("ps1-native", int(float(width) * scale), int(float(height) * scale), SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY); if (!window) return fail(SDL_GetError());
  SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr); if (!renderer) return fail(SDL_GetError());
  SDL_SetRenderVSync(renderer, 1); ImGui::CreateContext(); auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.LogFilename = nullptr; io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
  if (!ui::LoadFonts(io, std::string(SDL_GetBasePath() ? SDL_GetBasePath() : "") + "fonts/")) return fail("fonts/ is missing beside the launcher. Build the project again.");
  auto rescale = [&] { scale = forced > 0 ? forced : scaleOf(window); ui::ApplyStyle(scale); SDL_SetWindowMinimumSize(window, int(1000 * scale), int(700 * scale)); }; rescale();
  ImGui_ImplSDL3_InitForSDLRenderer(window, renderer); ImGui_ImplSDLRenderer3_Init(renderer); int code = 0;
  {
    Interface face(app, renderer); const bool review = !steps.empty();
    face.choose = [&] { static const SDL_DialogFileFilter kinds[] = {{"CUE, BIN, ROM", "cue;bin;rom"}, {"*", "*"}}; SDL_ShowOpenFileDialog(picked, nullptr, window, kinds, 2, nullptr, false); };
    app.open(wake); bool open = true, pad = true, session = false; int settle = 3; size_t step = 0; int wait = 0, press = 0; Uint64 since = SDL_GetTicks(), limit = SDL_GetTicks() + 300000;
    while (open) {
      SDL_Event e; const bool working = (app.busy && !app.session()) || face.accountBusy();
      for (bool more = settle || review ? SDL_PollEvent(&e) : working ? SDL_WaitEventTimeout(&e, 33) : SDL_WaitEvent(&e); more; more = SDL_PollEvent(&e)) {
        settle = 3; if (e.type == wake) continue;
        if (e.type == chosen) { app.add((char*)e.user.data1); SDL_free(e.user.data1); continue; }
        if (!review) ImGui_ImplSDL3_ProcessEvent(&e);
        if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) open = false;
        if (e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) rescale();
        if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) app.add(e.drop.data);
        if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED && !app.busy && app.loaded && app.blocked.empty()) app.start({Kind::List, {"scripts/library.py", "list"}, ""});   // files may have been added meanwhile
      }
      if (settle) settle--;
      if (app.pump()) settle = 3;
      if (session && !app.session()) SDL_RaiseWindow(window);
      session = app.session();
      // The controller belongs to the game while one runs.
      if (const bool mine = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) && !app.busy; mine != pad) { pad = mine; ImGui_ImplSDL3_SetGamepadMode(pad ? ImGui_ImplSDL3_GamepadMode_AutoFirst : ImGui_ImplSDL3_GamepadMode_Manual, nullptr, 0); }
      ImGui_ImplSDLRenderer3_NewFrame(); ImGui_ImplSDL3_NewFrame();
      if (review && press) { io.AddMouseButtonEvent(0, press == 2); press--; }
      ImGui::NewFrame(); face.draw(); ImGui::Render(); SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y); SDL_SetRenderDrawColor(renderer, 13, 15, 18, 255); SDL_RenderClear(renderer); ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
      if (review && !press && ++wait > 12 && app.loaded) {
        const std::string& name = steps[std::min(step, steps.size() - 1)]; const bool last = step >= steps.size(), pause = !last && name[0] == '@';
        if (pause ? SDL_GetTicks() - since >= Uint64(atoi(name.c_str() + 1)) * 1000 : !app.busy || (step && !last && steps[step - 1][0] == '@')) {
          if (!capture.empty()) if (SDL_Surface* shot = SDL_RenderReadPixels(renderer, nullptr)) { SDL_SavePNG(shot, (capture + std::to_string(step) + ".png").c_str()); SDL_DestroySurface(shot); }
          since = SDL_GetTicks(); wait = 0; step++;
          if (last) open = false;
          else if (name[0] == '+') app.add(name.substr(1));
          else if (!pause) {
            const Interface::Placed* found = nullptr; for (auto& p : face.placed) if (p.label == name && p.enabled) { found = &p; break; }
            if (!found) { SDL_Log("no enabled control named %s", name.c_str()); code = 1; open = false; } else { io.AddMousePosEvent(found->rect.GetCenter().x, found->rect.GetCenter().y); press = 2; }
          }
        }
        if (SDL_GetTicks() > limit) { SDL_Log("review took too long at %s", name.c_str()); code = 1; open = false; }
      }
      SDL_RenderPresent(renderer);
    }
    if (review && app.result.tone == Tone::Err) { SDL_Log("%s: %s\n%s", app.result.title.c_str(), app.result.text.c_str(), app.result.log.c_str()); code = 1; }
  }
  ImGui_ImplSDLRenderer3_Shutdown(); ImGui_ImplSDL3_Shutdown(); ImGui::DestroyContext(); SDL_DestroyRenderer(renderer); SDL_DestroyWindow(window); SDL_Quit(); return code;
}

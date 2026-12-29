#include "app.h"
#include <algorithm>
#include <cstdlib>

std::vector<std::string> split(const std::string& s, char by) {
  std::vector<std::string> out; size_t at = 0;
  for (size_t next; (next = s.find(by, at)) != s.npos; at = next + 1) out.push_back(s.substr(at, next - at));
  out.push_back(s.substr(at)); return out;
}

static const char* const Shapes[] = {"4:3", "16:9", "21:9", "32:9"};
void App::open(Uint32 wakeEvent) {
  wake = wakeEvent; base = SDL_GetBasePath() ? SDL_GetBasePath() : "";
  if (root.empty()) for (std::string at = base; !at.empty();) {
    if (SDL_GetPathInfo((at + "scripts/library.py").c_str(), nullptr)) { root = at; break; }
    at.pop_back(); auto up = at.find_last_of("/\\"); if (up == at.npos) break; at.resize(up + 1);
  }
  int count = 0; if (SDL_Locale** l = SDL_GetPreferredLocales(&count)) { english = !count || std::string(l[0]->language) != "pt"; SDL_free(l); }
  size_t size = 0; std::string kept; if (void* data = SDL_LoadFile(preferences().c_str(), &size)) { kept.assign((char*)data, size); SDL_free(data); }
  auto one = [](const std::string& value, std::initializer_list<int> known) { for (int n : known) if (value == std::to_string(n)) return n; return *known.begin(); };
  for (auto& line : split(kept, '\n')) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    auto eq = line.find('='); if (eq == line.npos) continue; std::string key = line.substr(0, eq), value = line.substr(eq + 1);
    if (key == "language") english = value == "en"; else if (key == "fullscreen") fullscreen = value == "1"; else if (key == "enhanced") scale = value == "2" || value == "4" || value == "8" || value == "16" ? std::stoi(value) : 0; else if (key == "textures") soft = value != "original"; else if (key == "edges") outlines = value != "original"; else if (key == "aspect") wide = value == "16:9" ? 1 : value == "21:9" ? 2 : value == "32:9" ? 3 : 0; else if (key == "rumble") rumble = value != "0"; else if (key == "cd") cd = one(value, {1, 2, 4, 8}); else if (key == "cpu") cpu = one(value, {100, 150, 200, 300}); else if (key == "sharpness") sharp = one(value, {0, 30, 60, 100}); else if (key == "bloom") bloom = one(value, {0, 30, 60, 100}); else if (key == "fps") fps = one(value, {0, 60, 120});
    else if (key == "dither") dots = value == "original"; else if (key == "hdr") hdr = value == "1"; else if (key == "vrr") vrr = value == "1"; else if (key == "voices") clear = value == "clear"; else if (key == "tv") tv = value == "composite" ? 1 : value == "rgb" ? 2 : 0; else if (key == "firmware") firmware = value; else if (key == "game") selected = value;
  }
  if (root.empty()) { loaded = true; blocked = tr("O launcher precisa ficar dentro da pasta do ps1-native.", "The launcher has to stay inside the ps1-native folder."); return; }
  start({Kind::List, {"scripts/library.py", "list"}, ""});
}
App::~App() { stop = true; if (worker.joinable()) worker.join(); }
void App::save() const {
  SDL_CreateDirectory((root + ".local").c_str());
  std::string text = std::string("language=") + (english ? "en" : "pt") + "\nfullscreen=" + (fullscreen ? "1" : "0") + "\nenhanced=" + std::to_string(scale) + "\ntextures=" + (soft ? "smooth" : "original") + "\nedges=" + (outlines ? "smooth" : "original") + "\naspect=" + Shapes[wide] + "\ntv=" + (tv == 1 ? "composite" : tv ? "rgb" : "off") + "\ncd=" + std::to_string(cd) + "\ncpu=" + std::to_string(cpu) + "\nsharpness=" + std::to_string(sharp) + "\nbloom=" + std::to_string(bloom) + "\nfps=" + (fps ? std::to_string(fps) : "original") + "\ndither=" + (dots ? "original" : "smooth") + "\nhdr=" + (hdr ? "1" : "0") + "\nvrr=" + (vrr ? "1" : "0") + "\nvoices=" + (clear ? "clear" : "original") + "\nrumble=" + (rumble ? "1" : "0") + "\nfirmware=" + firmware + "\ngame=" + selected + "\n";
  SDL_SaveFile(preferences().c_str(), text.data(), text.size());
}

void App::start(Job next) {
  if (busy) { queue.push_back(std::move(next)); return; }
  if (worker.joinable()) worker.join();
  if (next.kind != Kind::List) { result = {}; details = false; }
  job = next; busy = true; cancelled = false; stop = false; what = stage = ""; done = total = 0; since = SDL_GetTicks(); lines.clear(); report = {};
  worker = std::thread([this, next] { work(next); });
}
void App::cancel() { if (!busy || session()) return; cancelled = true; queue.clear(); stop = true; }

// Runs one script and passes on its lines. Closing its input asks it to end with everything it started.
void App::work(Job next) {
  auto send = [&](std::string line, bool ended = false, int code = 0) {
    { std::lock_guard g(lock); if (!ended) report.lines.push_back(std::move(line)); report.ended = ended; report.code = code; }
    SDL_Event e{}; e.type = wake; SDL_PushEvent(&e);
  };
  std::vector<std::string> names{python};
  if (python.empty()) {
#ifdef _WIN32
    names = {"python", "py", "python3"};
#else
    names = {"python3", "/opt/homebrew/bin/python3", "/usr/local/bin/python3", "python"};
#endif
#ifdef _WIN32
    const std::string own = root + "tools/python/python.exe";
#else
    const std::string own = root + "tools/python/bin/python3";
#endif
    if (SDL_GetPathInfo(own.c_str(), nullptr)) names.insert(names.begin(), own);      // the one in a package
    if (const char* chosen = std::getenv("PS1_NATIVE_PYTHON")) names.insert(names.begin(), chosen);
  }
  int code = 1;                            // every script ends by stating its result
  for (auto& name : names) {
    std::vector<const char*> args{name.c_str(), "-X", "utf8", "-u"}; for (auto& a : next.arguments) args.push_back(a.c_str()); args.push_back(nullptr);
    SDL_PropertiesID p = SDL_CreateProperties(); SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)args.data());
    SDL_SetStringProperty(p, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, root.c_str()); SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, SDL_strcmp(SDL_GetPlatform(), "Windows") == 0);   // no console window there
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP); SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(p); SDL_DestroyProperties(p); if (!process) continue;
    SDL_IOStream *in = SDL_GetProcessInput(process), *out = SDL_GetProcessOutput(process); std::string text; bool any = false, playing = false; char buffer[4096];
    for (bool exited = false;;) {
      size_t n = SDL_ReadIO(out, buffer, sizeof buffer); text.append(buffer, n);
      for (size_t end; (end = text.find('\n')) != text.npos; text.erase(0, end + 1)) {
        std::string line = text.substr(0, end); if (!line.empty() && line.back() == '\r') line.pop_back();
        any = any || line.rfind("ps1-native", 0) == 0; playing = playing || line.rfind("@ game play", 0) == 0 || line.rfind("@ console play", 0) == 0;
        if (line.rfind("@ - exit ", 0) == 0) code = atoi(line.c_str() + 9); else send(line);
      }
      if (n) continue;
      if (exited) break;
      if (stop && in) { if (playing) break; SDL_CloseIO(in); in = nullptr; }      // a console already open is left to the player
      if (!(exited = SDL_WaitProcess(process, false, nullptr))) SDL_Delay(playing ? 100 : 15);
    }
    if (!text.empty()) send(text);
    SDL_DestroyProcess(process);
    if (!python.empty() || any || stop) { if (any) python = name; break; }        // the first list also finds a working Python
    code = 1;
  }
  send("", true, code);
}

bool App::pump() {
  Report now; { std::lock_guard g(lock); std::swap(now, report); }
  for (auto& line : now.lines) {
    if (line.rfind("@ ", 0) == 0) { auto f = split(line, ' '); if (f.size() == 5) { what = f[1]; stage = f[2]; done = atoi(f[3].c_str()); total = atoi(f[4].c_str()); } }
    else lines.push_back(line);
  }
  if (now.ended) finish(now.code);
  return now.ended || !now.lines.empty();
}

void App::list(const std::vector<std::string>& found) {
  library = {}; Game* g = nullptr;
  for (auto& line : found) {
    auto f = split(line, '\t'); auto n = [&](size_t i) { return atoi(f[i].c_str()); };
    if (f[0] == "built") library.built = n(1);
    else if (f[0] == "compiler") library.compiler = f[1];
    else if (f[0] == "firmware" && f.size() == 6) library.firmware.push_back({f[1], f[2], f[3], f[4], n(5) != 0});
    else if (f[0] == "game" && f.size() == 10) {
      g = &library.games.emplace_back(); g->path = f[1]; g->title = f[2]; g->serial = f[3]; g->region = f[4]; for (auto& d : split(f[5], ',')) g->discs.push_back(atoi(d.c_str()));
      g->bytes = atof(f[6].c_str()); g->problem = f[7]; g->id = f[8]; g->added = n(9);
    } else if (f[0] == "ready" && g) g->ready.insert(f[2]);
    else if (f[0] == "picture" && g) g->picture = f[2];
    else if (f[0] == "card") { auto& c = library.cards[n(1) == 2]; c.path = f[2]; c.formatted = n(3); }
    else if (f[0] == "save") library.cards[n(1) == 2].saves.push_back({f[2], n(3)});
  }
  std::sort(library.games.begin(), library.games.end(), [](auto& a, auto& b) { return SDL_strcasecmp(a.title.c_str(), b.title.c_str()) < 0; });
  if (!game(selected)) selected = library.games.empty() ? "" : library.games[0].path;
  if (std::none_of(library.firmware.begin(), library.firmware.end(), [&](auto& x) { return x.path == firmware; })) firmware.clear();
}

void App::finish(int code) {
  busy = false; loaded = true; Job ended = job; std::string log, last;
  for (auto& l : lines) { log += l + "\n"; if (!l.empty()) last = l; }
  if (ended.kind == Kind::List) {
    if (code == 0) { blocked.clear(); list(lines); }
    else { blocked = tr("Não encontrei o Python 3.10 ou mais novo, que faz a preparação. Instale-o e abra o launcher de novo.", "Python 3.10 or later, which does the preparation, was not found. Install it and open the launcher again."); result = {Tone::Err, tr("O launcher não conseguiu ler o conteúdo", "The launcher could not read the content"), blocked, log, ended}; }
  } else {
    if (cancelled) result = {Tone::Neutral, tr("Preparação cancelada", "Preparation cancelled"), tr("Nada foi perdido. Você pode preparar de novo quando quiser.", "Nothing was lost. You can prepare it again at any time."), "", ended};
    else if (ended.kind == Kind::Change) {
      auto f = split(last, '\t');
      if (code == 0 && f[0] == "added") result = {Tone::Ok, tr("Biblioteca atualizada", "Library updated"), tr("Os arquivos continuam onde estão; nada foi copiado.", "The files stay where they are; nothing was copied."), "", {}};
      else if (f[0] == "nothing" || f[0] == "problem") result = {Tone::Warn, tr("Não deu para adicionar", "This could not be added"), f[0] == "problem" ? f[1] : tr("Escolha a folha CUE de um jogo, uma BIOS de 512 KiB ou uma pasta com esses arquivos.", "Choose the CUE sheet of a game, a 512 KiB BIOS, or a folder with them."), "", {}};
      else if (code) result = {Tone::Err, tr("Não deu para mudar a biblioteca", "The library could not be changed"), last, log, ended};
    } else if (code == 0) {
      if (ended.kind == Kind::Prepare) result = {Tone::Ok, ended.title, tr("Tudo pronto. Agora abre direto, sem esperar.", "All set. It now opens right away."), "", {}};
    } else if (code == 3 && last.rfind("Prepared", 0) == 0) result = {Tone::Warn, ended.title, tr("O jogo montou na memória um código que não estava no disco, e o console parou. Esse código já foi preparado: é só abrir de novo.", "The game built code in memory that is not on the disc, and the console stopped. That code is now prepared: open it again."), log, ended};
    else result = {Tone::Err, ended.title, code == 4 ? tr("O jogo usou uma parte do console que ainda não é suportada.", "The game used a part of the console that is not supported yet.") : tr("Não terminou. Veja os detalhes para saber o motivo.", "It did not finish. The details show why."), log, ended};
    queue.push_front({Kind::List, {"scripts/library.py", "list"}, ""});      // saves, pictures and states may have changed
  }
  if (!queue.empty()) { Job next = queue.front(); queue.pop_front(); start(next); }
}

const Firmware* App::firmwareFor(const Game* g) const {
  const Firmware* best = nullptr; auto rank = [&](const Firmware& f) { return (g && f.region == g->region ? 4 : 0) + (g && g->ready.count(f.id) ? 2 : 0) + (f.ready ? 1 : 0); };
  for (auto& f : library.firmware) { if (f.path == firmware) return &f; if (!best || rank(f) > rank(*best) || (rank(f) == rank(*best) && f.version > best->version)) best = &f; }
  return best;
}
bool App::ready(const Game& g) const { auto* f = firmwareFor(&g); return f && f->ready && g.ready.count(f->id); }
void App::prepare(const Game* g) {
  auto* f = firmwareFor(g); if (!f) return; Job j{Kind::Prepare, {"scripts/play.py", f->path}, g ? g->title : tr("Console", "Console"), g ? g->path : ""};
  if (g) { j.arguments.push_back("--disc"); j.arguments.push_back(g->path); }
  j.arguments.push_back("--prepare"); j.arguments.push_back("--launcher"); start(j);
}
void App::play(const Game* g, bool menu) {
  auto* f = firmwareFor(g); if (!f || busy) return; Job j{Kind::Play, {"scripts/play.py", f->path}, g ? g->title : tr("Console", "Console"), g ? g->path : ""}; auto more = [&](std::initializer_list<const char*> a) { for (auto* x : a) j.arguments.push_back(x); };
  if (g) more({"--disc", g->path.c_str()});
  more({"--launcher", "--"}); if (g && menu) more({"--lid", "open"}); if (fullscreen) more({"--fullscreen", "on"}); if (scale) more({"--gpu", "enhanced", "--scale", std::to_string(scale).c_str()}); if (scale && !soft) more({"--textures", "original"}); if (scale && !outlines) more({"--edges", "original"}); if (scale && wide) more({"--aspect", Shapes[wide]});
  if (scale && sharp) more({"--sharpness", std::to_string(sharp).c_str()}); if (scale && bloom) more({"--bloom", std::to_string(bloom).c_str()}); if (scale && fps) more({"--fps", std::to_string(fps).c_str()}); if (scale && dots) more({"--dither", "original"}); if (hdr) more({"--hdr", "on"}); if (vrr) more({"--vrr", "on"});
  if (cd > 1) more({"--cd", std::to_string(cd).c_str()}); if (cpu > 100) more({"--cpu", std::to_string(cpu).c_str()}); if (clear) more({"--voices", "clear"});
  if (!rumble) more({"--rumble", "off"}); if (tv) more({"--tv", tv == 1 ? "composite" : "rgb"}); j.arguments.insert(j.arguments.end(), extra.begin(), extra.end()); start(j);
}
void App::add(const std::string& path) { start({Kind::Change, {"scripts/library.py", "add", path}, path}); }
void App::remove(const Game& g) { start({Kind::Change, {"scripts/library.py", "remove", g.path}, g.title}); }

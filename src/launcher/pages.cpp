#include "pages.h"
#ifdef PS1_ACHIEVEMENTS
#include <native_achievements.hpp>
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
using namespace ui;

namespace {
bool canPrepare(const App& app) { return !app.library.compiler.empty() || SDL_strcmp(SDL_GetPlatform(), "macOS") == 0; }
float s(float v) { return T().S(v); }
ImRect box(float x, float y, float w, float h) { return ImRect(x, y, x + w, y + h); }
Color toneColor(Tone t) { return t == Tone::Ok ? P.ok : t == Tone::Warn ? P.warn : t == Tone::Err ? P.err : t == Tone::Info ? P.info : P.muted; }
float chipWidth(const std::string& text) { return TextWidth(Font::Caption, text) + s(34); }
float chip(ImDrawList* dl, float x, float y, const std::string& text, Tone tone) {
  float h = s(26), w = chipWidth(text); auto c = toneColor(tone); auto r = box(x, y, w, h);
  Round(dl, r, h / 2, Mix(P.surface, c, 16), Mix(P.surface, c, 38)); Circle(dl, box(x + s(11), y + h / 2 - s(3), s(6), s(6)), c); Text(dl, Font::Caption, text, ImRect(x + s(24), y, r.Max.x, r.Max.y), c); return w;
}
void card(ImDrawList* dl, const ImRect& r) { Round(dl, r, s(14), P.surface, P.border); }
void heading(ImDrawList* dl, const ImRect& r, const char* glyph, const std::string& text) {
  Icon(dl, glyph, box(r.Min.x + s(20), r.Min.y + s(16), s(24), s(28)), P.accent_text); Text(dl, Font::Bold, text, ImRect(r.Min.x + s(54), r.Min.y + s(16), r.Max.x - s(20), r.Min.y + s(44)), P.text);
}
std::string gigabytes(double bytes) { char t[32]; snprintf(t, sizeof t, bytes < 1e9 ? "%.0f MB" : "%.2f GB", bytes / (bytes < 1e9 ? 1e6 : 1e9)); return t; }
std::string clock(Uint64 ms) { char t[16]; snprintf(t, sizeof t, "%u:%02u", unsigned(ms / 60000), unsigned(ms / 1000 % 60)); return t; }

// The console seen from above and slightly in front, drawn from plain shapes.
void drawConsole(ImDrawList* dl, ImVec2 c, float width) {
  const float u = width / 260; auto at = [&](float x, float y) { return c + ImVec2(x, y) * u; };
  auto plate = [&](float x0, float y0, float x1, float y1, float r, Color top, Color bottom) {
    int first = dl->VtxBuffer.Size; dl->AddRectFilled(at(x0, y0), at(x1, y1), top, r * u); ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, first, dl->VtxBuffer.Size, at(0, y0), at(0, y1), top, bottom); };
  auto disc = [&](float x, float y, float r, Color fill) { dl->AddCircleFilled(at(x, y), r * u, fill, 72); };
  auto ring = [&](float x, float y, float r, Color ink, float t) { dl->AddCircle(at(x, y), r * u, ink, 72, t * u); };
  plate(-128, -78, 128, 98, 12, Rgb(0, 0, 0, 90), Rgb(0, 0, 0, 0));
  plate(-125, 52, 125, 88, 8, Rgb(150, 153, 164), Rgb(108, 111, 124));         // front with the ports
  plate(-125, -88, 125, 66, 10, Rgb(214, 216, 224), Rgb(178, 181, 192));       // top
  disc(0, -14, 71, Rgb(150, 153, 166)); disc(0, -15, 69, Rgb(204, 206, 215)); ring(0, -15, 62, Rgb(168, 171, 183), 1.5f);
  disc(0, -15, 17, Rgb(186, 189, 200)); ring(0, -15, 17, Rgb(156, 159, 172), 1.5f);
  for (float side : {-1.f, 1.f}) {
    disc(side * 97, 40, 15, Rgb(146, 149, 162)); disc(side * 97, 39, 13, Rgb(196, 199, 209));
    for (int i = 0; i < 5; i++) dl->AddLine(at(side * 88, -72 + 6.f * i), at(side * 112, -72 + 6.f * i), Rgb(154, 157, 170), 2 * u);
    plate(side * 62 - 38, 70, side * 62 + 38, 83, 3, Rgb(44, 47, 58), Rgb(30, 32, 41)); plate(side * 62 - 30, 59, side * 62 + 30, 65, 2, Rgb(70, 73, 86), Rgb(48, 51, 62));
  }
  disc(-97, 24 - 6, 2.5f, P.ok);
}
}  // namespace

Interface::~Interface() { for (auto& [path, p] : pictures) if (p.texture) SDL_DestroyTexture(p.texture); }

bool Interface::button(const char* id, Style style, const ImRect& r, const std::string& label, const char* glyph, bool enabled, bool selected) {
  const ImGuiID gid = ImGui::GetID(id); auto* d = ImGui::GetWindowDrawList();
  ImGui::SetCursorScreenPos(r.Min); ImGui::ItemSize(r); ImGui::PushItemFlag(ImGuiItemFlags_Disabled, !enabled); const bool visible = ImGui::ItemAdd(r, gid); ImGui::PopItemFlag();
  if (!visible) return false;
  placed.push_back({label, r, enabled}); bool hot = false, held = false; const bool clicked = enabled && ImGui::ButtonBehavior(r, gid, &hot, &held);
  const bool focus = ImGui::GetFocusID() == gid && GImGui->NavCursorVisible; auto white = [&](int n) { return Mix(P.surface2, Rgb(255, 255, 255), n); }; Color ink = enabled ? P.text : P.faint;
  if (style == Style::Primary) { Round(d, r, s(10), !enabled ? P.surface2 : held ? P.accent_press : hot ? P.accent_hover : P.accent); if (enabled) ink = P.on_accent; }
  if (style == Style::Secondary) Round(d, r, s(10), held ? white(14) : hot ? white(9) : P.surface2, P.border);
  if (style == Style::Ghost) { if (hot) Round(d, r, s(10), white(8)); if (enabled && !hot) ink = P.muted; }
  if (style == Style::Nav) {
    if (selected) { Round(d, r, s(10), Mix(P.sidebar, P.accent_text, 14)); Round(d, box(r.Min.x, r.GetCenter().y - s(10), s(4), s(20)), s(2), P.accent_text); } else { if (hot) Round(d, r, s(10), Mix(P.sidebar, Rgb(255, 255, 255), 6)); ink = P.muted; }
    Icon(d, glyph, ImRect(r.Min.x + s(14), r.Min.y, r.Min.x + s(42), r.Max.y), selected ? P.accent_text : ink); Text(d, selected ? Font::Bold : Font::Body, label, ImRect(r.Min.x + s(50), r.Min.y, r.Max.x - s(8), r.Max.y), ink);
  } else if (glyph && r.GetWidth() <= r.GetHeight() * 1.2f) { Icon(d, glyph, r, ink); if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", label.c_str()); }
  else {
    const float icon = glyph ? s(30) : 0, tw = std::min(TextWidth(Font::Bold, label), r.GetWidth() - icon - s(16)), x = r.Min.x + (r.GetWidth() - icon - tw) / 2;
    if (glyph) Icon(d, glyph, ImRect(x, r.Min.y, x + s(22), r.Max.y), ink);
    Text(d, Font::Bold, label, ImRect(x + icon, r.Min.y, x + icon + tw + 1, r.Max.y), ink);
  }
  if (focus) Round(d, r, s(10), 0, P.accent_text, 2);
  return clicked;
}

void Interface::toggle(const char* id, const ImRect& r, const std::string& label, bool& value) {
  if (button(id, Style::Ghost, r, "", nullptr)) { value = !value; app.save(); }
  placed.back().label = label; auto* d = ImGui::GetWindowDrawList(); const float w = s(40), h = s(22), y = r.GetCenter().y - h / 2, x = r.Max.x - w - s(12), knob = h - s(8);
  Text(d, Font::Body, label, ImRect(r.Min.x + s(12), r.Min.y, x - s(12), r.Max.y), P.text);
  Round(d, box(x, y, w, h), h / 2, value ? P.accent : P.surface2, value ? P.accent : P.faint); Circle(d, box(value ? x + w - s(4) - knob : x + s(4), y + s(4), knob, knob), value ? P.on_accent : P.muted);
}

// A picture of the game itself, kept from the check that ends its preparation.
void Interface::picture(const Game& g, const ImRect& r, float radius, ImDrawList* d) {
  auto found = pictures.find(g.picture);
  if (found == pictures.end() && !g.picture.empty()) {
    Picture p; size_t size = 0; if (auto* data = (unsigned char*)SDL_LoadFile(g.picture.c_str(), &size)) {
      int w = 0, h = 0, at = 0; if (sscanf((char*)data, "P6 %d %d 255%n", &w, &h, &at) == 2 && at && w > 0 && h > 0 && w <= 1024 && h <= 1024 && size >= size_t(at) + 1 + size_t(w) * size_t(h) * 3) {
        SDL_Surface* image = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGB24, data + at + 1, w * 3); p = {SDL_CreateTextureFromSurface(renderer, image), float(w), float(h)}; SDL_DestroySurface(image); }
      SDL_free(data); }
    found = pictures.emplace(g.picture, p).first;
  }
  if (found != pictures.end() && found->second.texture) {
    const float want = r.GetWidth() / r.GetHeight(), have = 4.f / 3; ImVec2 a(0, 0), b(1, 1);       // the console's pixels are not square: every picture fills a 4:3 screen
    if (want < have) { a.x = (1 - want / have) / 2; b.x = 1 - a.x; } else { a.y = (1 - have / want) / 2; b.y = 1 - a.y; }
    const auto flags = d->Flags; d->Flags &= ~ImDrawListFlags_AntiAliasedFill;                      // the soft edge would show the white of the tint; the outline smooths it instead
    d->AddImageRounded((ImTextureID)(intptr_t)found->second.texture, r.Min, r.Max, a, b, IM_COL32_WHITE, radius); d->Flags = flags; Round(d, r, radius, 0, P.border, 1.5f); return;
  }
  const int first = d->VtxBuffer.Size; Round(d, r, radius, P.surface); ImGui::ShadeVertsLinearColorGradientKeepAlpha(d, first, d->VtxBuffer.Size, r.Min, r.Max, Mix(P.surface, P.accent_text, 34), Mix(P.sidebar, P.accent_text, 10));
  Icon(d, "disc", r, Mix(P.accent_text, P.text, 30), std::min(r.GetWidth(), r.GetHeight()) * .5f / T().scale);
}

void Interface::state(const Game& g, float x, float y, float right, ImDrawList* d) {
  const bool now = app.busy && app.job.game == g.path, waits = std::any_of(app.queue.begin(), app.queue.end(), [&](auto& j) { return j.game == g.path; });
  std::string text = !g.problem.empty() ? tr("Não suportado", "Not supported") : now ? app.session() ? tr("Jogando", "Playing") : tr("Preparando", "Preparing") : waits ? tr("Na fila", "Waiting") : app.ready(g) ? tr("Pronto", "Ready") : tr("Falta preparar", "Not prepared");
  x += chip(d, x, y, text, !g.problem.empty() ? Tone::Warn : now || waits ? Tone::Info : app.ready(g) ? Tone::Ok : Tone::Neutral) + s(10);
  if (g.discs.size() > 1) text = std::to_string(g.discs.size()) + tr(" discos", " discs"); else text = g.region;
  Text(d, Font::Caption, text, ImRect(x, y, right, y + s(26)), P.muted);
}

void Interface::primary(const Game& g, const ImRect& r, const char* id) {
  const bool ready = app.ready(g), can = g.problem.empty() && app.firmwareFor(&g) && app.library.built && !app.session() && (ready ? !app.busy : canPrepare(app));
  if (button(id, Style::Primary, r, ready ? tr("Jogar", "Play") : tr("Preparar", "Prepare"), ready ? "play" : "tools", can)) later.push_back([this, path = g.path, ready] { auto* g = app.game(path); if (!g) return; app.selected = path; app.save(); if (ready) app.play(g, false); else app.prepare(g); });
}

void Interface::console(const ImRect& r) {
  const int first = dl->VtxBuffer.Size; Round(dl, r, s(18), P.surface); ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, first, dl->VtxBuffer.Size, r.Min, r.Max, Rgb(22, 25, 42), Rgb(58, 66, 142));
  const float art = std::min(r.GetWidth() * .38f, s(440)), x = r.Min.x + s(28), text = r.GetWidth() - art - s(48); const ImVec2 c(r.Max.x - art / 2 - s(10), r.GetCenter().y);
  dl->PushClipRect(r.Min + ImVec2(1, 1), r.Max - ImVec2(1, 1), true); for (int i = 0; i < 9; i++) dl->AddCircle(c, art * (.42f + .045f * i), Rgb(157, 170, 255, 62 - i * 6), 96, s(1));
  drawConsole(dl, c, std::min(art * .8f, r.GetHeight() * 1.12f)); dl->PopClipRect(); Round(dl, r, s(18), 0, Rgb(62, 70, 130));
  auto* f = app.firmwareFor(nullptr); const bool ready = f && f->ready; std::string label, say; Tone tone = Tone::Warn;
  if (!app.blocked.empty()) label = tr("Atenção", "Attention"), say = app.blocked, tone = Tone::Err;
  else if (!app.loaded) label = tr("Lendo o conteúdo", "Reading the content"), tone = Tone::Info;
  else if (!app.library.built) label = tr("Falta compilar", "Not built"), say = tr("Os programas do console ainda não foram compilados. O README mostra os dois comandos.", "The console programs have not been built yet. The README shows the two commands.");
  else if (!f) label = tr("Falta a BIOS", "BIOS missing"), say = tr("Adicione a BIOS original do seu console: um arquivo de 512 KiB.", "Add the original BIOS of your console: a 512 KiB file.");
  else if (app.session()) label = tr("Ligado", "On"), tone = Tone::Info, say = tr("O console está aberto em outra janela. F10 abre a tampa, F9 troca de disco e F11 usa a tela toda.", "The console is open in another window. F10 opens the lid, F9 changes discs and F11 fills the screen.");
  else if (!ready && app.library.compiler.empty()) label = tr("Falta o compilador", "Compiler missing"), say = SDL_strcmp(SDL_GetPlatform(), "macOS") ? tr("A preparação usa o LLVM. O README mostra como instalar.", "The preparation uses LLVM. The README shows how to install it.")
    : tr("Ao preparar, confirme a instalação das ferramentas da Apple. A preparação continua automaticamente.", "Confirm Apple's tools when prompted during preparation. Preparation resumes automatically.");
  else if (!ready) label = tr("Falta preparar", "Not prepared"), tone = Tone::Neutral, say = tr("Na primeira vez, o código da BIOS é traduzido para este computador. Leva cerca de um minuto.", "The first time, the BIOS code is translated for this computer. It takes about a minute.");
  else label = tr("Pronto", "Ready"), tone = Tone::Ok, say = tr("Ligue no menu original, com os cartões de memória e o tocador de CD.", "Start in the original menu, with the memory cards and the CD player.");
  const float cw = chip(dl, x, r.Min.y + s(24), label, tone); if (f) Text(dl, Font::Caption, "BIOS " + f->version + "  ·  " + f->region, ImRect(x + cw + s(12), r.Min.y + s(24), x + text, r.Min.y + s(50)), P.muted);
  Text(dl, Font::Headline, "PlayStation", box(x, r.Min.y + s(60), text, s(44)), P.text); Wrapped(dl, Font::Body, say, box(x, r.Min.y + s(112), text, s(80)), P.text);
  const ImRect b = box(x, r.Max.y - s(72), s(230), s(48));
  if (app.loaded && app.blocked.empty() && app.library.built && !f) { if (button("bios", Style::Primary, b, tr("Adicionar BIOS", "Add BIOS"), "add", !app.busy)) choose(); }
  else if (button("power", Style::Primary, b, ready ? tr("Ligar o console", "Turn on the console") : tr("Preparar o console", "Prepare the console"), ready ? "play" : "tools", f && app.library.built && !app.busy && (ready || canPrepare(app))))
    later.push_back([this, ready] { if (ready) app.play(nullptr, false); else app.prepare(nullptr); });
}

void Interface::home(ImRect r) {
  const ImRect top = box(r.Min.x, r.Min.y, r.GetWidth(), s(262)); console(top); float y = top.Max.y + s(22); auto& games = app.library.games;
  if (games.empty()) {
    if (!app.loaded || !app.blocked.empty() || r.Max.y - y < s(220)) return;
    const ImRect c = ImRect(r.Min.x, y, r.Max.x, std::min(r.Max.y, y + s(230))); card(dl, c); Text(dl, Font::Big, tr("Sua biblioteca começa aqui", "Your library starts here"), box(c.Min.x, c.Min.y + s(30), c.GetWidth(), s(36)), P.text, Center);
    Wrapped(dl, Font::Body, tr("Solte aqui a folha CUE de um jogo ou a pasta onde ele está.", "Drop the CUE sheet of a game here, or the folder it is in."), box(c.Min.x + s(40), c.Min.y + s(76), c.GetWidth() - s(80), s(50)), P.muted, Center);
    if (button("first", Style::Secondary, box(c.GetCenter().x - s(110), c.Max.y - s(78), s(220), s(46)), tr("Adicionar jogo", "Add game"), "add", !app.busy)) choose();
    return;
  }
  const auto ready = std::count_if(games.begin(), games.end(), [&](auto& g) { return app.ready(g); }); const std::string title = tr("Seus jogos", "Your games"); const float tw = TextWidth(Font::Big, title) + s(16);
  Text(dl, Font::Big, title, box(r.Min.x, y, tw, s(40)), P.text); Text(dl, Font::Caption, std::to_string(ready) + tr(" de ", " of ") + std::to_string(games.size()) + tr(" prontos", " ready"), box(r.Min.x + tw, y, s(300), s(40)), P.muted);
  if (button("all", Style::Ghost, ImRect(r.Max.x - s(170), y, r.Max.x, y + s(40)), tr("Ver biblioteca", "See library"), "library")) app.page = Page::Library;
  y += s(50); const int columns = r.GetWidth() > s(1150) ? 3 : 2; const float gap = s(12), w = (r.GetWidth() - gap * float(columns - 1)) / float(columns), h = s(108); int n = 0;
  std::vector<const Game*> order; for (auto& g : games) order.push_back(&g); std::stable_partition(order.begin(), order.end(), [&](auto* g) { return g->path == app.selected; });
  for (auto* g : order) {
    const ImRect t = box(r.Min.x + float(n % columns) * (w + gap), y + float(n / columns) * (h + gap), w, h); if (t.Max.y > r.Max.y) break; n++;
    ImGui::PushID(g->path.c_str()); ImGui::SetCursorScreenPos(t.Min); ImGui::SetNextItemAllowOverlap(); if (ImGui::InvisibleButton("tile", t.GetSize(), ImGuiButtonFlags_EnableNav)) { app.selected = g->path; app.page = Page::Library; app.query.clear(); }
    const bool focus = ImGui::IsItemFocused() && GImGui->NavCursorVisible, hot = ImGui::IsItemHovered() || focus; Round(dl, t, s(14), hot ? P.surface2 : P.surface, hot ? P.accent_text : P.border, focus ? 2.f : 1.f);
    const float ph = h - s(24), x = t.Min.x + s(12) + ph * 4 / 3 + s(14), right = t.Max.x - s(66); picture(*g, box(t.Min.x + s(12), t.Min.y + s(12), ph * 4 / 3, ph), s(8), dl);
    Text(dl, Font::Bold, g->title, ImRect(x, t.Min.y + s(22), right, t.Min.y + s(50)), P.text); state(*g, x, t.Min.y + s(58), right, dl); primary(*g, box(t.Max.x - s(58), t.GetCenter().y - s(22), s(44), s(44)), "go"); ImGui::PopID();
  }
}

void Interface::library(ImRect r) {
  auto& games = app.library.games; const float side = std::clamp(r.GetWidth() * .42f, s(330), s(480)), gap = s(16); const ImRect left(r.Min.x, r.Min.y, r.Max.x - side - gap, r.Max.y);
  const ImRect search = box(left.Min.x, left.Min.y, left.GetWidth(), s(42)); Round(dl, search, s(10), P.surface2, P.border); Icon(dl, "search", box(search.Min.x + s(12), search.Min.y, s(22), s(42)), P.muted);
  char text[128]; snprintf(text, sizeof text, "%s", app.query.c_str()); Push(Font::Body); ImGui::SetCursorScreenPos(search.Min + ImVec2(s(42), (s(42) - ImGui::GetFrameHeight()) / 2)); ImGui::SetNextItemWidth(search.GetWidth() - s(52)); ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
  if (find) { ImGui::SetKeyboardFocusHere(); find = false; }
  if (ImGui::InputTextWithHint("##search", tr("Buscar jogos    Ctrl+F", "Search games    Ctrl+F"), text, sizeof text)) app.query = text;
  ImGui::PopStyleColor(); Pop();
  std::vector<const Game*> shown; for (auto& g : games) if (app.query.empty() || SDL_strcasestr(g.title.c_str(), app.query.c_str()) || SDL_strcasestr(g.serial.c_str(), app.query.c_str())) shown.push_back(&g);
  const ImRect list(left.Min.x, search.Max.y + s(12), left.Max.x, left.Max.y);
  ImGui::SetCursorScreenPos(list.Min); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0)); ImGui::BeginChild("games", list.GetSize(), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground); auto* d = ImGui::GetWindowDrawList(); const ImVec2 o = ImGui::GetCursorScreenPos(); const float w = ImGui::GetContentRegionAvail().x, h = s(92);
  for (size_t i = 0; i < shown.size(); i++) {
    auto& g = *shown[i]; const ImRect t = box(o.x, o.y + float(i) * (h + s(8)), w, h); const bool chosen = g.path == app.selected; ImGui::PushID(g.path.c_str()); ImGui::SetCursorScreenPos(t.Min);
    if (ImGui::InvisibleButton("game", t.GetSize(), ImGuiButtonFlags_EnableNav) || (ImGui::IsItemFocused() && GImGui->NavJustMovedToId == ImGui::GetItemID())) app.selected = g.path;
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0) && app.ready(g) && !app.busy) later.push_back([this, path = g.path] { app.play(app.game(path), false); });
    placed.push_back({g.title, t, true}); const bool hot = ImGui::IsItemHovered(); Round(d, t, s(12), chosen ? Mix(P.surface, P.accent, 26) : hot ? P.surface2 : P.surface, chosen ? P.accent_text : P.border, chosen && GImGui->NavCursorVisible ? 2.f : 1.f);
    const float ph = h - s(20), x = t.Min.x + s(10) + ph * 4 / 3 + s(14); picture(g, box(t.Min.x + s(10), t.Min.y + s(10), ph * 4 / 3, ph), s(7), d); Text(d, Font::Bold, g.title, ImRect(x, t.Min.y + s(16), t.Max.x - s(14), t.Min.y + s(42)), P.text); state(g, x, t.Min.y + s(50), t.Max.x - s(10), d); ImGui::PopID();
  }
  if (shown.empty() && app.loaded) Wrapped(d, Font::Body, games.empty() ? tr("Nenhum jogo ainda. Solte aqui uma folha CUE ou a pasta de um jogo.", "No games yet. Drop a CUE sheet or the folder of a game here.") : tr("Nenhum jogo corresponde à busca.", "No game matches the search."), box(o.x + s(16), o.y + s(24), w - s(32), s(80)), P.muted, Center);
  ImGui::EndChild(); ImGui::PopStyleVar(); if (auto* g = app.game(app.selected)) details(*g, ImRect(left.Max.x + gap, r.Min.y, r.Max.x, r.Max.y));
}

void Interface::details(const Game& g, const ImRect& r) {
  card(dl, r); const float pad = s(18), x = r.Min.x + pad, w = r.GetWidth() - 2 * pad; const bool ready = app.ready(g); auto* f = app.firmwareFor(&g);
  const float actions = s(48) + (ready ? s(54) : 0) + s(52) + pad, ph = std::min(w * 3 / 4, r.GetHeight() - actions - s(200)); float y = r.Min.y + pad;
  if (ph > s(90)) { picture(g, box(x, y, w, ph), s(10), dl); y += ph + s(14); }
  Text(dl, Font::Big, g.title, box(x, y, w, s(34)), P.text); state(g, x, y + s(42), x + w, dl); y += s(82);
  auto line = [&](const char* name, const std::string& value) { Text(dl, Font::Caption, name, box(x, y, s(96), s(24)), P.muted); Text(dl, Font::Caption, value, ImRect(x + s(96), y, x + w, y + s(24)), P.text); y += s(25); };
  if (!g.problem.empty()) Wrapped(dl, Font::Caption, g.problem, box(x, y, w, s(70)), P.warn);
  else {
    line(tr("Código", "Code"), g.serial.empty() ? "—" : g.serial); std::string discs; for (int n : g.discs) discs += (discs.empty() ? "" : ", ") + std::to_string(n); line(tr("Discos", "Discs"), discs + "  ·  " + gigabytes(g.bytes));
    line("BIOS", !f ? tr("falta adicionar", "not added") : f->version + "  ·  " + f->region + (!g.region.empty() && f->region != g.region ? tr("  (outra região)", "  (another region)") : ""));
  }
  y = r.Max.y - actions; primary(g, box(x, y, w, s(48)), "main"); y += s(54);
  if (ready) { if (button("menu", Style::Secondary, box(x, y, w, s(44)), tr("Abrir no menu original", "Open in the original menu"), "disc", !app.busy)) later.push_back([this, path = g.path] { app.save(); app.play(app.game(path), true); }); if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", tr("O console liga com a tampa aberta. No menu, F10 coloca o disco.", "The console starts with the lid open. In the menu, F10 inserts the disc.")); y += s(54); }
  const float half = g.added ? (w - s(8)) / 2 : w; if (button("folder", Style::Ghost, box(x, y, half, s(42)), tr("Abrir pasta", "Open folder"), "folder")) { auto folder = g.path.substr(0, g.path.find_last_of("/\\")); SDL_OpenURL(("file:///" + folder).c_str()); }
  if (g.added && button("remove", Style::Ghost, box(x + half + s(8), y, half, s(42)), tr("Tirar da lista", "Take off the list"), "remove", !app.busy)) later.push_back([this, path = g.path] { if (auto* g = app.game(path)) app.remove(*g); });
}

void Interface::cards(ImRect r) {
  const float gap = s(16), w = (r.GetWidth() - gap) / 2;
  for (int n = 0; n < 2; n++) {
    auto& c = app.library.cards[n]; const ImRect t = box(r.Min.x + float(n) * (w + gap), r.Min.y, w, r.GetHeight() - s(62)); card(dl, t); heading(dl, t, "save", std::string(tr("Cartão ", "Card ")) + (n ? "2" : "1")); const float x = t.Min.x + s(20), right = t.Max.x - s(20); float y = t.Min.y + s(56);
    if (!c.formatted) { Wrapped(dl, Font::Body, tr("Cartão em branco. O jogo ou o menu original pergunta se quer formatar no primeiro uso.", "Blank card. The game or the original menu offers to format it on first use."), ImRect(x, y, right, t.Max.y), P.muted); continue; }
    const float cell = (right - x - s(4) * 14) / 15; for (int i = 0; i < 15; i++) Round(dl, box(x + float(i) * (cell + s(4)), y, cell, s(14)), s(3), i < c.used() ? P.accent_text : P.surface2, i < c.used() ? 0 : P.border);
    Text(dl, Font::Caption, std::to_string(c.used()) + tr(" de 15 blocos usados", " of 15 blocks used"), box(x, y + s(22), right - x, s(24)), P.muted); y += s(62);
    if (c.saves.empty()) Text(dl, Font::Body, tr("Nenhum save ainda.", "No saves yet."), box(x, y, right - x, s(30)), P.muted);
    for (auto& v : c.saves) { if (y + s(44) > t.Max.y) break; Round(dl, box(x, y, right - x, s(40)), s(8), P.surface2); Text(dl, Font::Body, v.title, box(x + s(14), y, right - x - s(120), s(40)), P.text); Text(dl, Font::Caption, std::to_string(v.blocks) + (v.blocks == 1 ? tr(" bloco", " block") : tr(" blocos", " blocks")), ImRect(x, y, right - s(14), y + s(40)), P.muted, Right); y += s(46); }
  }
  if (button("open", Style::Secondary, box(r.Min.x, r.Max.y - s(46), s(240), s(46)), tr("Abrir pasta dos cartões", "Open the card folder"), "folder")) SDL_OpenURL(("file:///" + app.root + ".local/cards").c_str());
  Text(dl, Font::Caption, tr("Os dois cartões valem para o menu original e para todos os jogos.", "Both cards serve the original menu and every game."), ImRect(r.Min.x + s(256), r.Max.y - s(46), r.Max.x, r.Max.y), P.muted);
}

#ifdef PS1_ACHIEVEMENTS
namespace {
constexpr auto ps1 = native_ra::Console::PlayStation;
void wipe(char* bytes, size_t n) {
  auto* p = static_cast<volatile char*>(bytes);
  while (n--) *p++ = 0;
}
}

void Interface::achievements(const ImRect& row) {
  if (button("account", Style::Secondary, row, "RetroAchievements", nullptr, !app.busy)) {
    accountError = false;
    accountTask = std::async(std::launch::async, [] { return AccountResult{native_ra::account_name(ps1), true}; });
    ImGui::OpenPopup("##achievements");
  }
  if (accountBusy() && accountTask.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    auto result = accountTask.get();
    accountError = !result.ok;
    if (!accountError) account = std::move(result.name);
  }
  const bool busy = accountBusy(), loggedIn = !account.empty();
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(s(448), s(loggedIn ? 246 : 382)));
  if (!ImGui::BeginPopupModal("##achievements", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings)) return;
  auto* d = ImGui::GetWindowDrawList();
  auto at = ImGui::GetWindowPos() + ImVec2(s(24), s(20));
  const float x = at.x, y = at.y, w = s(400);
  Text(d, Font::Bold, "RetroAchievements", box(x, y, w, s(28)), P.text);
  Text(d, Font::Caption, tr("PlayStation  ·  Modo casual", "PlayStation  ·  Casual mode"),
       box(x, y+s(27), w, s(22)), P.accent_text);
  float end = y + s(166);
  bool enter = false;
  if (loggedIn) {
    Text(d, Font::Body, account, box(x, y+s(65), w, s(28)), P.text);
  } else {
    Push(Font::Body);
    ImGui::BeginDisabled(busy);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(s(10), s(9)));
    auto field = [&](float dy, const char* label, const char* id, auto& value, ImGuiInputTextFlags flags) {
      Text(d, Font::Caption, label, box(x, y+s(dy), w, s(22)), P.muted);
      ImGui::SetCursorScreenPos({x, y+s(dy+24)});
      ImGui::SetNextItemWidth(w);
      return ImGui::InputText(id, value, sizeof value, flags);
    };
    field(62, tr("Usuário", "Username"), "##raUser", username, 0);
    enter = field(138, tr("Senha", "Password"), "##raPassword", password,
                  ImGuiInputTextFlags_Password | ImGuiInputTextFlags_NoUndoRedo | ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::PopStyleVar();
    ImGui::EndDisabled();
    Pop();
    end = y + s(298);
  }
  auto message = busy ? tr("Aguarde…", "Please wait…")
    : accountError ? tr("Confira sua conta e o acesso ao armazenamento seguro.", "Check your account and access to secure storage.")
    : loggedIn ? tr("Sair desativa as conquistas nos próximos jogos.", "Sign out to turn off achievements for future games.")
    : tr("Jogos compatíveis usam a internet. Somente o token da sessão fica salvo, nunca a senha.",
         "Supported games use the internet. Only the session token is saved, never the password.");
  Wrapped(d, Font::Caption, message, box(x, end-s(64), w, s(56)), accountError ? P.warn : P.muted);
  const bool ready = !busy && (loggedIn || (*username && *password));
  if (button("close", Style::Ghost, box(x, end, s(190), s(42)), tr("Fechar", "Close"), nullptr, !busy) ||
      (!busy && ImGui::IsKeyPressed(ImGuiKey_Escape))) {
    wipe(password, sizeof password);
    ImGui::CloseCurrentPopup();
  } else if (button("authenticate", Style::Primary, box(x+s(206), end, s(194), s(42)),
                    loggedIn ? tr("Sair da conta", "Sign out") : tr("Entrar", "Sign in"), nullptr, ready) || (enter && ready)) {
    accountError = false;
    if (loggedIn) {
      accountTask = std::async(std::launch::async, [] { return AccountResult{{}, native_ra::sign_out(ps1)}; });
    } else {
      accountTask = std::async(std::launch::async, [user = std::string(username), secret = std::string(password)]() mutable {
        const bool ok = native_ra::sign_in(ps1, user, secret);
        wipe(secret.data(), secret.size());
        return AccountResult{ok ? native_ra::account_name(ps1) : std::string{}, ok};
      });
      wipe(password, sizeof password);
    }
  }
  ImGui::EndPopup();
}
#endif

void Interface::settings(ImRect r) {
  const float gap = s(16), w = (r.GetWidth() - gap) / 2; const ImRect a = box(r.Min.x, r.Min.y, w, s(594)), b = box(a.Max.x + gap, r.Min.y, w, s(594)); card(dl, a); float x = a.Min.x + s(20), y = a.Min.y + s(16), iw = w - s(40);
  const float half = (iw - s(12)) / 2, left = x, all = iw; static bool pictures = false;
  if (button("console", pictures ? Style::Ghost : Style::Secondary, box(x, y, half, s(40)), "Console", "settings", true, !pictures)) pictures = false; if (button("pictures", pictures ? Style::Secondary : Style::Ghost, box(x + half + s(12), y, half, s(40)), tr("Imagem", "Picture"), "play", true, pictures)) pictures = true; y += s(56);
  auto label = [&](const char* text) { Text(dl, Font::Caption, text, box(x, y, iw, s(24)), P.muted); };
  auto combo = [&](const char* id, const std::string& now, auto items) { ImGui::SetCursorScreenPos(ImVec2(x, y + s(26))); ImGui::SetNextItemWidth(iw); Push(Font::Body); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(s(12), s(9))); if (ImGui::BeginCombo(id, now.c_str(), ImGuiComboFlags_HeightLarge)) { items(); ImGui::EndCombo(); } placed.push_back({now, ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()), true}); ImGui::PopStyleVar(); Pop(); };
  auto choice = [&](const char* id, const char* title, int& value, std::initializer_list<int> known, auto name) { label(title); combo(id, name(value), [&] { for (int n : known) { if (ImGui::Selectable(name(n).c_str(), value == n)) { value = n; app.save(); } placed.push_back({name(n), ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()), true}); } }); };
  auto first = [&] { x = left; iw = half; }; auto second = [&] { x = left + half + s(12); }; auto whole = [&] { x = left; iw = all; };
  auto option = [&](const char* id, const char* text, bool& value) { toggle(id, box(x - s(12), y, iw + s(24), s(42)), text, value); y += s(40); };
  if (!pictures) {
    label("BIOS"); auto name = [&](const Firmware& f) { return f.version + "  ·  " + f.region + (f.ready ? tr("  ·  pronta", "  ·  ready") : ""); }; const std::string automatic = tr("Automática: a mesma região do jogo", "Automatic: the same region as the game"); std::string now = automatic; for (auto& f : app.library.firmware) if (f.path == app.firmware) now = name(f);
    combo("##bios", now, [&] { if (ImGui::Selectable(automatic.c_str(), app.firmware.empty())) { app.firmware.clear(); app.save(); } for (auto& f : app.library.firmware) { ImGui::PushID(f.id.c_str()); if (ImGui::Selectable(name(f).c_str(), f.path == app.firmware)) { app.firmware = f.path; app.save(); } ImGui::PopID(); } });
    y += s(80); label(tr("Idioma", "Language")); combo("##language", app.english ? "English" : "Português", [&] { for (bool en : {false, true}) if (ImGui::Selectable(en ? "English" : "Português", app.english == en)) { app.english = en; app.save(); } });
    y += s(80); int sound = app.clear; choice("##sound", tr("Som", "Sound"), sound, {0, 1}, [&](int n) { return std::string(n ? tr("Nítido  ·  agudos sem abafar", "Clear  ·  high notes stay bright") : tr("Original do console", "The console's original")); }); if (bool(sound) != app.clear) { app.clear = sound; app.save(); }
    y += s(80); first(); choice("##cd", tr("Leitor de CD", "Disc drive"), app.cd, {1, 2, 4, 8}, [&](int n) { return n == 1 ? std::string("CD original") : "CD " + std::to_string(n) + "×"; });
    second(); choice("##cpu", tr("Processador", "Processor"), app.cpu, {100, 150, 200, 300}, [&](int n) { return n == 100 ? std::string("CPU original") : "CPU " + std::to_string(n) + "%"; }); whole(); y += s(80);
    Wrapped(dl, Font::Caption, app.cd > 1 || app.cpu > 100 ? tr("CD rápido encurta os carregamentos. CPU rápida evita lentidão. Um jogo pode estranhar; volte ao original se algo falhar.", "A fast disc shortens loading. A fast processor avoids slowdown. A game may misbehave; go back to original if something fails.") : tr("No original, o tempo de tudo é o do console.", "With original, everything takes the time it took on the console."), box(x, y, iw, s(48)), P.muted); y += s(52);
    option("full", tr("Abrir os jogos em tela cheia", "Open games in full screen"), app.fullscreen); option("vrr", tr("Tela com taxa variável (VRR)", "Variable refresh rate screen (VRR)"), app.vrr);
#ifdef PS1_ACHIEVEMENTS
    achievements(box(x, y + s(12), iw, s(40)));
#endif
  } else {
    choice("##picture", tr("Imagem", "Picture"), app.scale, {0, 2, 4, 8, 16}, [&](int n) { return n ? "Enhanced  ·  " + std::to_string(n) + tr("× a resolução original", "× the original resolution") : std::string(tr("Fidelity  ·  a imagem original do console", "Fidelity  ·  the console's original picture")); }); y += s(76);
    Wrapped(dl, Font::Caption, app.scale && app.fps ? tr("Os quadros a mais são desenhados entre os do jogo. A imagem chega um pouco depois.", "The extra pictures are drawn between those of the game. What you see comes a little later.") : app.scale && app.wide ? tr("As cenas 3D mostram mais dos dois lados. Um jogo pode deixar de desenhar algo nas bordas.", "3D scenes show more to both sides. A game may leave something out near the edges.") : app.scale ? tr("Formas firmes e imagem limpa, com a placa de vídeo. O jogo não muda.", "Steady shapes and a clean picture, on the graphics card. The game stays the same.") : tr("O Enhanced melhora só a imagem, usando a placa de vídeo. O jogo e a velocidade são os mesmos.", "Enhanced improves only the picture, using the graphics card. The game and its speed stay the same."), box(x, y, iw, s(44)), P.muted); y += s(48);
    if (app.scale) first();
    choice("##screen", tr("Efeito de tela", "Screen effect"), app.tv, {0, 1, 2}, [&](int n) { return std::string(n == 1 ? tr("Tubo  ·  AV", "Tube  ·  AV") : n ? tr("Tubo  ·  RGB", "Tube  ·  RGB") : tr("Nenhum", "None")); });
    if (app.scale) {
      auto amount = [&](const char* what) { return [this, what](int n) { return what + std::string(n == 0 ? tr("desligado", "off") : n == 30 ? tr("leve", "light") : n == 60 ? tr("médio", "medium") : tr("forte", "strong")); }; };
      second(); choice("##shape", tr("Formato das cenas 3D", "Shape of 3D scenes"), app.wide, {0, 1, 2, 3}, [&](int n) { return std::string(n == 1 ? "16:9" : n == 2 ? "21:9" : n ? "32:9" : "4:3"); }); y += s(80);
      first(); choice("##sharp", tr("Reforço de nitidez", "Sharpness"), app.sharp, {0, 30, 60, 100}, amount(tr("Nitidez  ·  ", "Sharpness  ·  "))); second(); choice("##bloom", tr("Luz em volta do que brilha", "Light around bright places"), app.bloom, {0, 30, 60, 100}, amount(tr("Brilho  ·  ", "Glow  ·  "))); y += s(80);
      whole(); choice("##fps", tr("Fluidez", "Smoothness"), app.fps, {0, 60, 120}, [&](int n) { return n ? std::to_string(n) + tr(" FPS  ·  movimento mais liso em qualquer jogo", " FPS  ·  smoother movement in any game") : std::string(tr("Original  ·  os quadros que o jogo faz", "Original  ·  the pictures the game makes")); });
    }
    whole(); y += s(80);
    if (app.scale) {
      const float row = y; first(); option("soft", tr("Texturas suaves", "Smooth textures"), app.soft); option("dots", tr("Pontilhado original", "Original dots"), app.dots);
      y = row; second(); option("edges", tr("Contornos suaves", "Smooth edges"), app.outlines); option("hdr", tr("HDR do monitor", "Screen's HDR"), app.hdr); whole();
    } else option("hdr", tr("Usar o HDR do monitor", "Use the screen's HDR"), app.hdr);
  }
  card(dl, b); heading(dl, b, "gamepad", tr("Teclas", "Keys")); x = b.Min.x + s(20); y = b.Min.y + s(56);
  const char* keys[][2] = {{tr("Direções", "Directions"), tr("Setas", "Arrows")}, {tr("X, bolinha", "Cross, circle"), "Z, X"}, {tr("Quadrado, triângulo", "Square, triangle"), "A, S"}, {"L1, R1", "Q, W"}, {"L2, R2", "1, 2"}, {"Start, Select", "Enter, Backspace"}, {tr("Trocar de disco", "Change disc"), "F9"}, {tr("Abrir ou fechar a tampa", "Open or close the lid"), "F10"}, {tr("Efeito de TV de tubo", "Tube TV effect"), "F7"}, {tr("Tela larga", "Widescreen"), "F5"}, {tr("Suavizar texturas", "Smooth textures"), "F6"}, {tr("Suavizar contornos", "Smooth edges"), "F4"}, {tr("Comparar Enhanced e original", "Compare Enhanced and original"), "F8"}, {tr("Ligar os analógicos", "Turn on the sticks"), "F3"}, {tr("Tela cheia", "Full screen"), "F11"}, {tr("Sair do jogo", "Leave the game"), "Esc"}};
  for (auto& k : keys) { Text(dl, Font::Body, k[0], box(x, y, iw, s(28)), P.muted); Text(dl, Font::Bold, k[1], box(x, y, iw, s(28)), P.text, Right); y += s(28); }
  y += s(4); toggle("rumble", box(x - s(12), y, iw + s(24), s(42)), tr("Vibração do controle", "Gamepad vibration"), app.rumble); y += s(38);
  Text(dl, Font::Caption, tr("Controle 1 junto com o teclado; o 2 é o jogador 2.", "Gamepad 1 joins the keyboard; 2 is player 2."), box(x, y, iw, s(26)), P.muted);
}

// What is being done, or how it ended.
float Interface::banner(const ImRect& r) {
  const bool busy = app.busy && (app.job.kind == Kind::Prepare || app.job.kind == Kind::Play) && !app.session(); auto& e = app.result; if (!busy && e.title.empty()) return 0;
  const float x = r.Min.x + s(72), right = r.Max.x - s(18), tw = right - x; std::string title, text; float part = -1;
  if (busy) {
    title = app.tr("Preparando ", "Preparing ") + std::string(app.what == "console" ? app.tr("o console", "the console") : app.job.title); if (!app.queue.empty()) title += "  (+" + std::to_string(app.queue.size()) + ")";
    if (app.cancelled) text = tr("Cancelando...", "Cancelling..."); else if (app.stage == "translate") { text = tr("Traduzindo o código para este computador", "Translating the code for this computer"); part = app.total ? float(app.done) / float(app.total) : 0; if (app.total) text += "  ·  " + std::to_string(int(part * 100)) + "%"; }
    else if (app.stage == "tools") text = tr("Aguardando a instalação da Apple. Se desistir, cancele também a preparação.", "Waiting for Apple setup. If you decline, cancel preparation too.");
    else text = app.stage == "check" ? tr("Conferindo com o console ligado, sem abrir a janela", "Checking with the console running, without opening its window") : app.stage == "find" ? app.what == "console" ? tr("Procurando todo o código da BIOS", "Finding all the code of the BIOS") : tr("Procurando todo o código do jogo nos discos", "Finding all the code of the game on its discs") : tr("Começando", "Starting");
  } else { title = e.title; text = e.text; }
  const float th = std::max(s(26), WrappedHeight(Font::Body, text, tw)), lh = app.details && !busy ? s(170) : 0, h = s(48) + th + (busy ? s(26) : s(16)) + lh; const ImRect b = box(r.Min.x, r.Min.y, r.GetWidth(), h); const Color c = busy ? P.accent_text : toneColor(e.tone); Round(dl, b, s(14), P.surface, busy ? P.border : Mix(P.surface, c, 45));
  const ImRect dot = box(b.Min.x + s(18), b.Min.y + s(16), s(40), s(40)); Circle(dl, dot, Mix(P.surface, c, 20)); Icon(dl, busy ? "tools" : e.tone == Tone::Ok ? "check" : e.tone == Tone::Neutral ? "cancel" : "warning", dot, c); float end = right;
  if (busy) { if (button("cancel", Style::Secondary, ImRect(end - s(130), b.Min.y + s(12), end, b.Min.y + s(48)), tr("Cancelar", "Cancel"), "cancel", !app.cancelled)) app.cancel(); end -= s(142); Text(dl, Font::Caption, clock(SDL_GetTicks() - app.since), ImRect(end - s(70), b.Min.y + s(12), end, b.Min.y + s(48)), P.muted, Right); end -= s(80); }
  else {
    if (button("close", Style::Ghost, ImRect(end - s(36), b.Min.y + s(10), end, b.Min.y + s(46)), tr("Fechar", "Close"), "cancel")) later.push_back([this] { app.result = {}; }); end -= s(44);
    if (!e.log.empty()) { if (button("details", Style::Ghost, ImRect(end - s(120), b.Min.y + s(10), end, b.Min.y + s(46)), tr("Detalhes", "Details"))) app.details = !app.details; end -= s(128); }
    if (!e.again.arguments.empty() && e.tone != Tone::Neutral) { if (button("again", Style::Secondary, ImRect(end - s(170), b.Min.y + s(10), end, b.Min.y + s(46)), e.tone == Tone::Warn ? tr("Abrir de novo", "Open again") : tr("Tentar de novo", "Try again"), "refresh", !app.busy)) later.push_back([this, j = e.again] { app.start(j); }); end -= s(178); }
  }
  Text(dl, Font::Bold, title, ImRect(x, b.Min.y + s(14), end, b.Min.y + s(42)), P.text); Wrapped(dl, Font::Body, text, box(x, b.Min.y + s(44), tw, th), P.muted);
  if (busy) {
    const ImRect bar = box(x, b.Max.y - s(18), tw, s(6)); Round(dl, bar, s(3), P.surface2);
    if (part >= 0) { if (part > 0) Round(dl, box(bar.Min.x, bar.Min.y, tw * part, s(6)), s(3), P.accent_text); }
    else { const float sweep = tw / 4, at = float(std::fmod(ImGui::GetTime(), 1.6) / 1.6) * (tw + sweep) - sweep, a0 = std::max(0.f, at), a1 = std::min(tw, at + sweep); if (a1 > a0) Round(dl, ImRect(bar.Min.x + a0, bar.Min.y, bar.Min.x + a1, bar.Max.y), s(3), P.accent_text); }
  } else if (lh > 0) { ImGui::SetCursorScreenPos(ImVec2(x, b.Max.y - lh)); Push(Font::Caption); ImGui::InputTextMultiline("##log", e.log.data(), e.log.size() + 1, ImVec2(tw, lh - s(14)), ImGuiInputTextFlags_ReadOnly); Pop(); }
  return h + s(16);
}

void Interface::draw() {
  placed.clear(); auto* view = ImGui::GetMainViewport(); const ImVec2 size = view->Size; ImGui::SetNextWindowPos(ImVec2(0, 0)); ImGui::SetNextWindowSize(size); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::Begin("launcher", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse); ImGui::PopStyleVar(); dl = ImGui::GetWindowDrawList();
  if (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false)) { app.page = Page::Library; find = true; }
  const float side = s(240), pad = s(28); dl->AddRectFilled(ImVec2(0, 0), ImVec2(side, size.y), P.sidebar); dl->AddLine(ImVec2(side, 0), ImVec2(side, size.y), P.border);
  const ImVec2 mark(s(41), s(47));
  drawConsole(dl, mark, s(40));
  // Simplified lid emblem for the small sidebar mark.
  const auto point = [&](float x, float y) { return mark + ImVec2(s(x), s(y)); };
  dl->AddLine(point(-7, 0), point(-2, -2), Rgb(228, 159, 0), s(2));
  dl->AddLine(point(-7, 0), point(-2, 1), Rgb(0, 156, 139), s(2));
  dl->AddLine(point(0, 2), point(7, -0.5f), Rgb(0, 112, 196), s(2));
  dl->AddLine(point(-0.5f, -8), point(-0.5f, 3), Rgb(230, 27, 52), s(3));
  dl->AddLine(point(0, -7), point(4, -5), Rgb(230, 27, 52), s(3));
  Text(dl, Font::Bold, "ps1-native", ImRect(s(72), s(28), side - s(8), s(66)), P.text);
  struct { Page page; const char *glyph, *name; } pages[] = {{Page::Home, "home", tr("Início", "Home")}, {Page::Library, "library", tr("Biblioteca", "Library")}, {Page::Cards, "save", tr("Cartões de memória", "Memory cards")}, {Page::Settings, "settings", tr("Configurações", "Settings")}};
  for (int i = 0; i < 4; i++) { const float y = i < 3 ? s(96) + s(50) * float(i) : size.y - s(66); if (button(pages[i].glyph, Style::Nav, box(s(12), y, side - s(24), s(46)), pages[i].name, pages[i].glyph, true, app.page == pages[i].page)) later.push_back([this, p = pages[i].page] { app.page = p; }); }
  ImRect r(side + pad, s(28), size.x - pad, size.y - pad); Text(dl, Font::Headline, pages[int(app.page)].name, ImRect(r.Min.x, r.Min.y, r.Max.x - s(420), r.Min.y + s(44)), P.text);
  if (app.page == Page::Home || app.page == Page::Library) {
    if (button("add", Style::Secondary, ImRect(r.Max.x - s(190), r.Min.y, r.Max.x, r.Min.y + s(44)), tr("Adicionar jogo", "Add game"), "add", !app.busy && app.blocked.empty())) choose();
    std::vector<std::string> left; for (auto& g : app.library.games) if (g.problem.empty() && !app.ready(g)) left.push_back(g.path);
    if (app.page == Page::Library && left.size() > 1 && button("rest", Style::Secondary, ImRect(r.Max.x - s(400), r.Min.y, r.Max.x - s(202), r.Min.y + s(44)), tr("Preparar todos", "Prepare all"), "tools", !app.busy && app.library.built && canPrepare(app) && !app.library.firmware.empty())) later.push_back([this, left] { for (auto& p : left) if (auto* g = app.game(p)) app.prepare(g); });
  }
  r.Min.y += s(66); r.Min.y += banner(r); ImGui::PushID(int(app.page)); if (app.page == Page::Home) home(r); else if (app.page == Page::Library) library(r); else if (app.page == Page::Cards) cards(r); else settings(r); ImGui::PopID();
  ImGui::End(); auto run = std::move(later); later.clear(); for (auto& f : run) f();
}

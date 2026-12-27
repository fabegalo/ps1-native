// Keyboard and gamepads of the person, as the console's two controllers.
// The keyboard and the first gamepad are controller 1. A second gamepad is controller 2, which is unplugged without one.
#pragma once
#include "machine.h"
#include <SDL3/SDL.h>
#include <algorithm>

class Pads {   // SDL closes what is still open when it ends
public:
  // A gamepad takes the first free place and keeps it, so losing one never changes who the other belongs to.
  // F3, the button with the maker's sign and the touch pad press the Analog button.
  void event(const SDL_Event& e, Serial& s) {
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F3 && !e.key.repeat) s.pads[0].press();
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && (e.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE || e.gbutton.button == SDL_GAMEPAD_BUTTON_TOUCHPAD)) for (int i = 0; i < 2; i++) if (pads[i] && SDL_GetGamepadID(pads[i]) == e.gbutton.which) s.pads[i].press();
    if (e.type == SDL_EVENT_GAMEPAD_ADDED) { for (auto* p : pads) if (p && SDL_GetGamepadID(p) == e.gdevice.which) return; for (auto*& p : pads) if (!p) { p = SDL_OpenGamepad(e.gdevice.which); return; } }
    if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
      for (auto*& p : pads) if (p && SDL_GetGamepadID(p) == e.gdevice.which) { SDL_CloseGamepad(p); p = nullptr; }
      int count = 0; SDL_JoystickID* ids = SDL_GetGamepads(&count);      // one that was left over moves up
      for (int i = 0; i < count; i++) { SDL_Event next{}; next.type = SDL_EVENT_GAMEPAD_ADDED; next.gdevice.which = ids[i]; if (ids[i] != e.gdevice.which) event(next, s); }
      SDL_free(ids);
    }
  }
  // Adds to what a script presses or plugs in.
  void drive(Serial& s) const {
    s.buttons[0] &= u16(keyboard() & buttons(pads[0], s.pads[0].analog)); s.buttons[1] &= buttons(pads[1], s.pads[1].analog); s.connected[1] |= pads[1] != nullptr;
    constexpr SDL_GamepadAxis Axes[] = {SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY};
    for (int i = 0; i < 2; i++) if (pads[i]) for (int a = 0; a < 4; a++) s.pads[i].sticks[a] = stick(SDL_GetGamepadAxis(pads[i], Axes[a]));
  }
  // Passes the motors on. SDL stops them by itself when this is no longer called.
  void shake(const Serial& s) {
    for (int i = 0; i < 2; i++) {
      const u16 slow = u16(s.pads[i].large * 257), fast = s.pads[i].small ? 0xffff : 0; const bool on = slow || fast;
      if (pads[i] && (on || shaking[i])) SDL_RumbleGamepad(pads[i], slow, fast, on ? 250 : 0);
      shaking[i] = pads[i] && on;
    }
  }
  // The sticks of the original reach about a quarter further than what the console sees (psx-spx, analog joypad range), so that the corners are reached too.
  static u8 stick(int v) { return u8(std::clamp((v * 5 / 4 + 0x8000) >> 8, 0, 255)); }

private:
  struct Key { SDL_Scancode key; SDL_GamepadButton pad; int bit; };
  static constexpr Key Keys[] = {
    {SDL_SCANCODE_BACKSPACE, SDL_GAMEPAD_BUTTON_BACK, 0}, {SDL_SCANCODE_RETURN, SDL_GAMEPAD_BUTTON_START, 3}, {SDL_SCANCODE_UP, SDL_GAMEPAD_BUTTON_DPAD_UP, 4},
    {SDL_SCANCODE_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 5}, {SDL_SCANCODE_DOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN, 6}, {SDL_SCANCODE_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT, 7},
    {SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_LEFT_STICK, 1}, {SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_RIGHT_STICK, 2},
    {SDL_SCANCODE_1, SDL_GAMEPAD_BUTTON_INVALID, 8}, {SDL_SCANCODE_2, SDL_GAMEPAD_BUTTON_INVALID, 9}, {SDL_SCANCODE_Q, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 10},
    {SDL_SCANCODE_W, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 11}, {SDL_SCANCODE_S, SDL_GAMEPAD_BUTTON_NORTH, 12}, {SDL_SCANCODE_X, SDL_GAMEPAD_BUTTON_EAST, 13},
    {SDL_SCANCODE_Z, SDL_GAMEPAD_BUTTON_SOUTH, 14}, {SDL_SCANCODE_A, SDL_GAMEPAD_BUTTON_WEST, 15}};
  SDL_Gamepad* pads[2]{}; bool shaking[2]{};

  static u16 keyboard() { const bool* k = SDL_GetKeyboardState(nullptr); u16 v = 0xffff; for (auto& b : Keys) if (k[b.key]) v &= u16(~(1u << b.bit)); return v; }
  // Without the light the left stick moves like the directions.
  static u16 buttons(SDL_Gamepad* pad, bool analog) {
    u16 v = 0xffff; if (!pad) return v;
    for (auto& b : Keys) if (b.pad != SDL_GAMEPAD_BUTTON_INVALID && SDL_GetGamepadButton(pad, b.pad)) v &= u16(~(1u << b.bit));
    auto axis = [&](SDL_GamepadAxis a) { return SDL_GetGamepadAxis(pad, a); };
    if (axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 12000) v &= u16(~0x100);
    if (axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 12000) v &= u16(~0x200);
    if (analog) return v;
    if (axis(SDL_GAMEPAD_AXIS_LEFTY) < -16000) v &= u16(~0x10);
    if (axis(SDL_GAMEPAD_AXIS_LEFTX) > 16000) v &= u16(~0x20);
    if (axis(SDL_GAMEPAD_AXIS_LEFTY) > 16000) v &= u16(~0x40);
    if (axis(SDL_GAMEPAD_AXIS_LEFTX) < -16000) v &= u16(~0x80);
    return v;
  }
};

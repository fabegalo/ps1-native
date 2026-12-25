// Gamepads as the console's two controllers, with virtual ones that are plugged in, pressed and unplugged.
#include "pads.h"
#include <SDL3/SDL_main.h>
#include <cstdio>

int main(int, char**) {
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy"); SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  for (auto* real : {SDL_HINT_JOYSTICK_HIDAPI, SDL_HINT_XINPUT_ENABLED, SDL_HINT_JOYSTICK_RAWINPUT, SDL_HINT_JOYSTICK_WGI, SDL_HINT_JOYSTICK_DIRECTINPUT, SDL_HINT_JOYSTICK_GAMEINPUT}) SDL_SetHint(real, "0");   // the person's own gamepads stay out
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) { printf("skipped: %s\n", SDL_GetError()); return 77; }
  int already = 0; SDL_free(SDL_GetGamepads(&already)); if (already) { printf("skipped: a gamepad is plugged in\n"); return 77; }
  Pads pads; Serial s; int bad = 0;
  auto plug = [&] { SDL_VirtualJoystickDesc d; SDL_INIT_INTERFACE(&d); d.type = SDL_JOYSTICK_TYPE_GAMEPAD; d.naxes = SDL_GAMEPAD_AXIS_COUNT; d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT; d.name = "Test"; return SDL_AttachVirtualJoystick(&d); };
  auto press = [](SDL_JoystickID id, int button, bool down) { auto* j = SDL_OpenJoystick(id); SDL_SetJoystickVirtualButton(j, button, down); SDL_UpdateJoysticks(); SDL_CloseJoystick(j); };
  auto expect = [&](const char* what, bool second, u16 one, u16 two) {
    for (SDL_Event e; SDL_PollEvent(&e);) pads.event(e);
    s.buttons[0] = s.buttons[1] = 0xffff; s.connected[1] = false; pads.drive(s);
    if (!s.connected[0] || s.connected[1] != second || s.buttons[0] != one || s.buttons[1] != two) { bad++; printf("%s: controller 2 %s, %04x %04x, expected %s, %04x %04x\n", what, s.connected[1] ? "in" : "out", s.buttons[0], s.buttons[1], second ? "in" : "out", one, two); }
  };
  constexpr u16 None = 0xffff, Cross = 0xbfff, Left = 0xff7f;
  expect("no gamepad", false, None, None);
  auto a = plug(); if (!a) { printf("skipped: %s\n", SDL_GetError()); return 77; }
  expect("one gamepad", false, None, None); press(a, SDL_GAMEPAD_BUTTON_SOUTH, true); expect("one gamepad pressed", false, Cross, None);
  auto b = plug(); press(b, SDL_GAMEPAD_BUTTON_DPAD_LEFT, true); expect("two gamepads", true, Cross, None);
  press(b, SDL_GAMEPAD_BUTTON_DPAD_LEFT, false); press(b, SDL_GAMEPAD_BUTTON_DPAD_LEFT, true); expect("second gamepad pressed", true, Cross, Left);
  auto c = plug(); press(c, SDL_GAMEPAD_BUTTON_START, true); expect("a third one waits", true, Cross, Left);
  SDL_DetachVirtualJoystick(c); expect("the third one leaves", true, Cross, Left);
  SDL_DetachVirtualJoystick(a); expect("the first one leaves", true, None, Left);
  a = plug(); expect("the first one returns", true, None, Left); press(a, SDL_GAMEPAD_BUTTON_SOUTH, true); expect("and is controller 1 again", true, Cross, Left);
  SDL_DetachVirtualJoystick(b); expect("the second one leaves", false, Cross, None);
  printf("gamepads: %d differences\n", bad); return bad ? 1 : 0;
}

# Architecture

## From firmware to native code

`scripts/prepare.py` finds the code without running it, compiles it into one shared library, and then runs the headless console from power-on as a check.

1. `scripts/programs.py` reads every file of the discs and the firmware image, and finds the programs in them. An executable states its address. Other code does not, so its address is worked out from the calls inside it: only the right address makes them land on the starts of functions. Code whose address cannot be told is reported.
2. `scripts/discover.py` finds the R3000A blocks of each program, including those reached only through pointers and tables.
3. `scripts/r3000.py` writes each block as a C++ function.
4. The check run adds what exists only in memory, such as the changes that game libraries make to the firmware's kernel when they start. Its most colourful picture is kept for the launcher.

The PlayStation decompresses and loads programs into RAM while it runs, so an address alone does not identify code. A block is identified by its physical address **and** its exact bytes, and runs in any of the three segments that show that address. The runtime compares the bytes with RAM before the first use. Writing to a 256-byte page that holds a verified block discards the check for that page.

The firmware and each game have separate modules, and the discs of one game share one. A game module holds only the blocks its firmware module lacks. Changes to the kernel are kept with the firmware, because games make much the same ones.

Generated code uses no header or library of the system, so the compiler and linker alone can prepare a game.

There is no interpreter in the console or the session. Code that was not prepared stops the run with its address and a RAM snapshot for the next preparation.

## Pieces

| Path | Role |
| --- | --- |
| `src/runtime/guest.h` | The only header generated code includes. Slow operations go through a function table, so a module needs nothing from the program that loads it. |
| `src/runtime/machine.*` | Memory map, interrupts, timers, DMA, video timing and block dispatch |
| `src/runtime/gte.*`, `gpu.*`, `spu.*`, `mdec.*`, `devices.*` | Geometry unit, original GPU, sound, video decoder, CD-ROM, controllers and memory cards |
| `src/host/console.cpp` | Headless console used for preparation and measurement |
| `src/host/pads.h` | The person's gamepads and keyboard as the console's two controllers, through SDL 3 on every system. It passes the sticks on and the motors back. |
| `src/launcher` | Management launcher: SDL 3 and Dear ImGui. It runs `scripts/library.py` to list content and `scripts/play.py --launcher` to prepare and start it, and never touches the console itself. |
| `scripts/library.py` | Content catalog: firmware, games with all their discs, memory cards and what is prepared. Content kept elsewhere is only listed in `.local/library.txt`. |
| `src/host/window.cpp` | Session with picture, sound and controls, through SDL 3 |
| `src/host/enhanced.*`, `src/host/shaders` | Enhanced picture, through the graphics interface of SDL 3 |
| `src/runtime/precise.h` | Exact vertex positions for the enhanced picture |
| `scripts/package.py` | Packs a build with its own Python and compiler. `tests/package_check.py` then uses it as a new user would, on systems without development tools. |
| `tests/native/control.h` | Independent interpreter used only to check the translator |

## Original and enhanced picture

The original GPU draws every command into its own video memory in both modes. That memory is the only one the game can read, so the mode cannot change what a game does. Widescreen, described below, is the one exception.

In Enhanced, the GPU also reports each command to a follower (`Follower` in `gpu.h`), which answers nothing. `src/host/enhanced.cpp` draws the same shapes, fills, copies and transfers into a larger picture of the whole video memory:

- Textures and palettes are read from a copy of the original video memory. Changed parts are sent before something reads them, and earlier commands still see the older contents.
- Edges are smoothed with 4 samples a pixel, or 2 at 8 times. All drawing goes to the surface with the samples, and each pass leaves their average in the picture, where copies and the screen read it. Changing the option carries the picture over and takes the mask bits from the original memory.
- Pictures that a game writes itself are blended in the same way, inside each area written.
- What is written within 8 frames of the video decoder making a block is a film. When films cover more than a third of the screen and shapes less than a quarter, `film.frag` reads the original memory instead. It joins small steps on the 8 by 8 edges between blocks, and blends the colour kept for every 2 by 2 pixels with its neighbours of the same brightness. Pictures in 24-bit colour are read from there as well. With the television effect, films are shown as they are.
- Textures are blended over 4 by 4 texels with a Catmull-Rom curve, which is exact in the middle of each one. Transparent texels give no colour, and the outline runs where half of the weight is visible. The blend stays inside the part of the texture that the shape uses, because its neighbours are other pictures. Surfaces with several texels in a pixel show their average, taken along the direction in which they are far, up to 8 texels. With smooth edges, the outline inside a texture covers a part of the samples of its pixels.
- The depth buffer holds the console's mask bit. Three of the four blending formulas share one blend state. Subtraction has its own, so textured shapes that subtract are drawn in two parts.
- Interlaced modes draw all lines.
- Colours keep the average brightness of the original's dithering.

The geometry unit rounds positions to whole pixels and drops the depth. `Precise` remembers the exact values under the rounded position, which reaches the GPU unchanged however the game moves it. A polygon whose corners are all found is drawn in perspective. Corners a game calculates by itself stay on whole pixels, with one exception. Games split large surfaces and calculate the point in the middle on the CPU, often out of place. Where three corners are known and the texture is laid out as a parallelogram, so is the surface, and the fourth corner follows from the others. It replaces the game's when it lies within three quarters of the shape's size, and the neighbouring shapes of the same frame use it as well. Some games multiply near vertices before projecting them, which falsifies their depth. The depths of a four-sided shape then come from its outline.

For widescreen (`src/host/wide.h`), the geometry unit moves every projected vertex towards the middle of the screen: to 3/4 of its distance for 16:9, 9/16 for 21:9 and 3/8 for 32:9. The picture then holds more of the scene, and showing it wider gives the shapes their proportions back. Games leave out what is off the screen by the same positions, so most draw the new parts themselves. Positions and overflow flags that the game reads change with it. Nothing else does.

Points 8 pixels apart in video memory remember what was last drawn over them: one colour, flat art, or a scene placed by the geometry unit, with or without room. Room is made while at least 40 % of the shown picture is a scene, until less than 10 % is. A picture is shown wide if it was drawn with room, so menus, films and pictures being changed keep their shape. If the new sides stay empty beside a scene in 8 pictures, the game goes back to 4:3.

Letters, maps and other flat art over such a scene are found by `src/host/hud.h`: they come after the last scene shape and use one texel per pixel, or stay in place while the view moves. They are held until the picture is complete, then drawn narrower and moved to the nearest side. Pieces as wide as the screen stay.

The last steps work on the shown picture only, and only when one of them is on: enlarging with FSR 1 (`upscale.frag`), light around bright places (`bloom.frag`), then sharpness and the values for an HDR screen (`finish.frag`). HDR gives white the level the system asks for, and more only to places brighter than their surroundings. Without any of them the picture goes to the window as before.

Effects that read the picture back as a texture use the original resolution. The shaders are written once in GLSL. `scripts/shaders.py` compiles them for Vulkan, Direct3D 12 and Metal into `compiled.h`, which is kept in the repository so that building needs no shader tools.

`tests/native/enhanced.cpp` sends random commands to both and compares the whole video memory. With an odd scale it does so with smoothed textures, in the middle of each texel, and with smooth edges turned on and off between rounds. `tests/native/precise.cpp` checks the corners that are worked out. Films are tested with blocks of known steps, which must go, beside a real edge, which must stay. The last steps are tested with pictures whose result is known, HDR included.

## Speed and sound options

`--cpu` scales only the cycles that instructions take. Devices and timers keep the console's time. `--cd` shortens the wait for the next sector, seeks and starts. A sector comes early only for data that the game reads with retries (ReadN), once the one before was acknowledged and taken and the processor is not busy with an interrupt. Music, voices, films and other real-time sectors keep their pace.

`--voices clear` calculates a second mix beside the original one. Each voice goes through a filter of eight samples in place of the console's four, and loud moments bend towards the limit in place of being cut. Echo, envelopes and everything a game can read come from the original mix.

`--vrr on` presents without waiting for the screen, after a short delay that evens the time between pictures.

## Portability

Only two places depend on the operating system: loading a module in `src/host/session.cpp` and SDL in `src/host/window.cpp`. Generated C++ has no processor-specific code. It assumes a little-endian host, which covers x64 and ARM64.

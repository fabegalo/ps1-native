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
| `src/launcher` | Management launcher: SDL 3 and Dear ImGui. It runs `scripts/library.py` to list content and `scripts/play.py --launcher` to prepare and start it, and never touches the console itself. |
| `scripts/library.py` | Content catalog: firmware, games with all their discs, memory cards and what is prepared. Content kept elsewhere is only listed in `.local/library.txt`. |
| `src/host/window.cpp` | Session with picture, sound and controls, through SDL 3 |
| `src/host/enhanced.*`, `src/host/shaders` | Enhanced picture, through the graphics interface of SDL 3 |
| `src/runtime/precise.h` | Exact vertex positions for the enhanced picture |
| `scripts/package.py` | Packs a build with its own Python and compiler. `tests/package_check.py` then uses it as a new user would, on systems without development tools. |
| `tests/native/control.h` | Independent interpreter used only to check the translator |

## Original and enhanced picture

The original GPU draws every command into its own video memory in both modes. That memory is the only one the game can read, so the mode cannot change what a game does.

In Enhanced, the GPU also reports each command to a follower (`Follower` in `gpu.h`), which answers nothing. `src/host/enhanced.cpp` draws the same shapes, fills, copies and transfers into a larger picture of the whole video memory:

- Textures and palettes are read from a copy of the original video memory. Changed parts are sent before something reads them, and earlier commands still see the older contents.
- Textures are blended over 4 by 4 texels with a Catmull-Rom curve, which is exact in the middle of each one. Transparent texels give no colour, and the outline runs where half of the weight is visible. The blend stays inside the part of the texture that the shape uses, because its neighbours are other pictures. Surfaces with several texels in a pixel show their average.
- The depth buffer holds the console's mask bit. Three of the four blending formulas share one blend state. Subtraction has its own, so textured shapes that subtract are drawn in two parts.
- Interlaced modes draw all lines.
- Colours keep the average brightness of the original's dithering.

The geometry unit rounds positions to whole pixels and drops the depth. `Precise` remembers the exact values under the rounded position, which reaches the GPU unchanged however the game moves it. A polygon whose corners are all found is drawn in perspective. Corners a game calculates by itself stay on whole pixels. Some games multiply near vertices before projecting them, which falsifies their depth. The depths of a four-sided shape then come from its outline.

Effects that read the picture back as a texture use the original resolution. The shaders are written once in GLSL. `scripts/shaders.py` compiles them for Vulkan, Direct3D 12 and Metal into `compiled.h`, which is kept in the repository so that building needs no shader tools.

`tests/native/enhanced.cpp` sends random commands to both and compares the whole video memory. With an odd scale it does so with smoothed textures, in the middle of each texel.

## Portability

Only two places depend on the operating system: loading a module in `src/host/session.cpp` and SDL in `src/host/window.cpp`. Generated C++ has no processor-specific code. It assumes a little-endian host, which covers x64 and ARM64.

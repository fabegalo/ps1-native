# Architecture

## From firmware to native code

`scripts/prepare.py` finds the code without running it, compiles it into one shared library, and then runs the headless console from power-on as a check.

1. `scripts/programs.py` reads every file of the discs and the firmware image, and finds the programs in them. An executable states its address. Other code does not, so its address is worked out from the calls inside it: only the right address makes them land on the starts of functions. Code whose address cannot be told is reported.
2. `scripts/discover.py` finds the R3000A blocks of each program, including those reached only through pointers and tables.
3. `scripts/r3000.py` writes each block as a C++ function.
4. The check run adds what exists only in memory, such as the changes that game libraries make to the firmware's kernel when they start.

The PlayStation decompresses and loads programs into RAM while it runs, so an address alone does not identify code. A block is identified by its physical address **and** its exact bytes, and runs in any of the three segments that show that address. The runtime compares the bytes with RAM before the first use. Writing to a 256-byte page that holds a verified block discards the check for that page.

The firmware and each game have separate modules, and the discs of one game share one. A game module holds only the blocks its firmware module lacks. Changes to the kernel are kept with the firmware, because games make much the same ones.

There is no interpreter in the console or the session. Code that was not prepared stops the run with its address and a RAM snapshot for the next preparation.

## Pieces

| Path | Role |
| --- | --- |
| `src/runtime/guest.h` | The only header generated code includes. Slow operations go through a function table, so a module needs nothing from the program that loads it. |
| `src/runtime/machine.*` | Memory map, interrupts, timers, DMA, video timing and block dispatch |
| `src/runtime/gte.*`, `gpu.*`, `spu.*`, `mdec.*`, `devices.*` | Geometry unit, original GPU, sound, video decoder, CD-ROM, controllers and memory cards |
| `src/host/console.cpp` | Headless console used for preparation and measurement |
| `src/host/window.cpp` | Session with picture, sound and controls, through SDL 3 |
| `tests/native/control.h` | Independent interpreter used only to check the translator |

## Portability

Only two places depend on the operating system: loading a module in `src/host/session.cpp` and SDL in `src/host/window.cpp`. Generated C++ has no processor-specific code. It assumes a little-endian host, which covers x64 and ARM64.

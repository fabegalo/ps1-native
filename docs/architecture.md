# Architecture

## From firmware to native code

`scripts/r3000.py` finds R3000A code in a memory image and writes each block as a C++ function. `scripts/prepare.py` compiles those functions into one shared library, runs the headless console from power-on, and adds any block that was missing. It repeats until the run completes.

The PlayStation decompresses and loads programs into RAM while it runs, so an address alone does not identify code. A block is identified by its address **and** its exact bytes. The runtime compares the bytes with RAM before the first use. Writing to a 256-byte page that holds a verified block discards the check for that page.

There is no interpreter in the console or the session. Code that was not prepared stops the run with its address and a RAM snapshot for the next preparation.

## Pieces

| Path | Role |
| --- | --- |
| `src/runtime/guest.h` | The only header generated code includes. Slow operations go through a function table, so a module needs nothing from the program that loads it. |
| `src/runtime/machine.*` | Memory map, interrupts, timers, DMA, video timing and block dispatch |
| `src/runtime/gte.*`, `gpu.*`, `spu.*`, `devices.*` | Geometry unit, original GPU, sound, CD-ROM, controllers and memory cards |
| `src/host/console.cpp` | Headless console used for preparation and measurement |
| `src/host/window.cpp` | Session with picture, sound and controls, through SDL 3 |
| `tests/native/control.h` | Independent interpreter used only to check the translator |

## Portability

Only two places depend on the operating system: loading a module in `src/host/session.cpp` and SDL in `src/host/window.cpp`. Generated C++ has no processor-specific code. It assumes a little-endian host, which covers x64 and ARM64.

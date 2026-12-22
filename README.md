# ps1-native

A PlayStation project for native, offline recompilation. **The original console menu runs, and four games start from it: Crash Bandicoot, Tetris Plus, Stuart Little 2 and Driver 2.** Only their first parts have been tried, as [the status page](STATUS.md) lists. Everything has been played on Windows x64 only. The console core also builds and passes its tests on Linux x64, Linux ARM64 and macOS, but the window has not been tried there.

You provide your own console firmware and games. Nothing from them is included or uploaded.

## Run

You need Python 3.10 or later, CMake 3.25, Ninja and LLVM 23.1.7. Put `clang++` on `PATH` or set `PS1_NATIVE_CLANG` to it. On Windows, `python scripts/toolchain.py` downloads that LLVM (900 MB) into `.local/toolchains/llvm-23.1.7/bin`, and you also need the Visual Studio C++ build tools.

1. Copy your 512 KiB firmware image into **bios/**.
2. Build the programs once:

   ```
   cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang++
   cmake --build build
   ```

3. Start the menu:

   ```
   python scripts/play.py bios/your-firmware.bin
   ```

4. To play a disc, add its CUE sheet:

   ```
   python scripts/play.py bios/your-firmware.bin --disc "games/Disc/Disc.cue"
   ```

   The disc is inside at power-on, so the console starts it. To begin in the original menu instead, append `-- --lid open` and press F10 to insert the disc. The first start of a game translates all the code found on its discs, which takes one to two minutes. The disc needs raw 2352-byte sectors.

   For a game with several discs, start any of them. Images whose names differ only in "(Disc 1)", "(Disc 2)" and so on are found by themselves, in the same folder or in neighbouring ones. When the game asks for another disc, press F9.

The first start translates the firmware to native code, which takes about a minute. Later starts skip this. Add `--prepare` to do this work without opening the window.

Code that a game builds or decompresses in memory is not on the disc in a readable form. A check run at the end of the preparation covers what appears as the game starts. If you still reach code that was not prepared, the session stops, prepares it and tells you to start again.

| Console | Keyboard |
| --- | --- |
| Directions | Arrow keys |
| Cross, circle, square, triangle | Z, X, A, S |
| L1, R1, L2, R2 | Q, W, 1, 2 |
| Start, select | Enter, Backspace |
| Open lid, or close it with the disc inside | F10 |
| Change to the next disc of the game | F9 |
| Fullscreen, quit | F11, Esc |

Gamepads work too. Memory cards are kept in `.local/cards`.

## Inspect discs

`python scripts/ps1.py scan` reads the images in **games/** and updates `.local/catalog.json`. Keep a CUE sheet and all its BIN tracks together in one folder per disc. Uncompressed 2048-byte ISO images are also accepted. To inspect one image without writing a catalog, use `python scripts/ps1.py inspect "games/Disc/Disc.cue"`.

## Tests

```
python -B -m unittest discover -s tests
ctest --test-dir build
python tests/fuzz_blocks.py 1 500
```

[Current evidence and next test](STATUS.md) · [How it works](docs/architecture.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

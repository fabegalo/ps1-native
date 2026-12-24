# ps1-native

A PlayStation project for native, offline recompilation. **The original console menu runs, and four games start from it: Crash Bandicoot, Tetris Plus, Stuart Little 2 and Driver 2.** Only their first parts have been tried, as [the status page](STATUS.md) lists. They have been played on Windows x64. On Linux x64 only the start of Crash Bandicoot has been tried, from the launcher. The console core also builds and passes its tests on Linux ARM64 and macOS.

You provide your own console firmware and games. Nothing from them is included or uploaded.

## Run

You need Python 3.10 or later, CMake 3.25, Ninja and LLVM 23.1.7. Put `clang++` on `PATH` or set `PS1_NATIVE_CLANG` to it. On Windows, `python scripts/toolchain.py` downloads that LLVM (900 MB) into `.local/toolchains/llvm-23.1.7/bin`, and you also need the Visual Studio C++ build tools.

On Ubuntu or Debian, the window and the sound need these packages:

```
sudo apt install pkg-config libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxss-dev libxfixes-dev libxkbcommon-dev libwayland-dev libegl-dev libdecor-0-dev libasound2-dev libpulse-dev libudev-dev libdbus-1-dev
```

1. Copy your 512 KiB firmware image into **bios/**.
2. Build the programs once:

   ```
   cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang++
   cmake --build build
   ```

3. Open the launcher, `build/ps1-launcher`. It lists the firmware in **bios/** and the games in **games/**, prepares them and starts them, either directly or in the original menu. You can also drop a CUE sheet, a firmware image or a folder on its window. Files stay where they are. It also shows the saves on the memory cards. It speaks Portuguese and English.

The launcher needs Python too. It looks for it on `PATH`, or uses the one in `PS1_NATIVE_PYTHON`.

### Without the launcher

1. Start the menu:

   ```
   python scripts/play.py bios/your-firmware.bin
   ```

2. To play a disc, add its CUE sheet:

   ```
   python scripts/play.py bios/your-firmware.bin --disc "games/Disc/Disc.cue"
   ```

   The disc is inside at power-on, so the console starts it. To begin in the original menu instead, append `-- --lid open` and press F10 to insert the disc. The first start of a game translates all the code found on its discs, which takes one to two minutes. The disc needs raw 2352-byte sectors.

   For a game with several discs, start any of them. Images whose names differ only in "(Disc 1)", "(Disc 2)" and so on are found by themselves, in the same folder or in neighbouring ones. When the game asks for another disc, press F9.

The first start translates the firmware to native code, which takes about a minute. Later starts skip this. Add `--prepare` to do this work without opening the window.

Code that a game builds or decompresses in memory is not on the disc in a readable form. A check run at the end of the preparation covers what appears as the game starts, up to its title screen. If you still reach code that was not prepared, the session stops, prepares it and tells you to start again.

| Console | Keyboard |
| --- | --- |
| Directions | Arrow keys |
| Cross, circle, square, triangle | Z, X, A, S |
| L1, R1, L2, R2 | Q, W, 1, 2 |
| Start, select | Enter, Backspace |
| Open lid, or close it with the disc inside | F10 |
| Change to the next disc of the game | F9 |
| Fullscreen, quit | F11, Esc |
| Tube television: composite cable, RGB cable, off | F7 |
| Compare Enhanced with the original picture | F8 |

Gamepads work too. Memory cards are kept in `.local/cards`.

## Picture

- **Fidelity** is the original picture and the default.
- **Enhanced** draws the game's own commands again on your graphics card, at 2, 4 or 8 times the original resolution and in 24-bit colour without dots. Shapes no longer tremble and textures no longer bend in perspective. Films and flat art keep their original detail. The game, its speed and its saves are the same in both.

Choose it under **Settings** in the launcher, or append `-- --gpu enhanced --scale 4`. The picture stays 4:3. If the graphics card cannot be used, the game says so and starts with the original picture.

**Tube television** shows either picture as an old set did. It rebuilds the signal of the cable, then the lines, the coloured stripes, the glow and the curve of the tube. A composite cable (yellow plug) blends the console's dots and leaves colour fringes on small letters, and an RGB cable is sharper. Choose it under **Settings**, press F7 while playing, or append `-- --tv composite` or `-- --tv rgb`. It needs a graphics card and looks best in full screen, because small windows have no room for the lines and stripes.

## Inspect discs

`python scripts/ps1.py scan` reads the images in **games/** and updates `.local/catalog.json`. Keep a CUE sheet and all its BIN tracks together in one folder per disc. Uncompressed 2048-byte ISO images are also accepted. To inspect one image without writing a catalog, use `python scripts/ps1.py inspect "games/Disc/Disc.cue"`.

## Tests

```
python -B -m unittest discover -s tests
ctest --test-dir build
python tests/fuzz_blocks.py 1 500
```

[Current evidence and next test](STATUS.md) · [How it works](docs/architecture.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

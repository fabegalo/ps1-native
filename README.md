# ps1-native

![ps1-native](docs/assets/ps1-native-banner.png)

A PlayStation project for native, offline recompilation. **The original console menu runs, and four games start from it: Crash Bandicoot, Tetris Plus, Stuart Little 2 and Driver 2.** Only their first parts have been tried, as [the status page](STATUS.md) lists. They have been played on Windows x64. On Linux x64 only the start of Crash Bandicoot has been tried, from the launcher. The console core also builds and passes its tests on Linux ARM64 and macOS.

You provide your own console firmware and games. They stay on your computer.

<p align="center">
  <img src="docs/assets/driver-2.png" width="800" alt="Four moments from the opening drive through Chicago in Driver 2" />
  <br />
  <sub>Driver 2 in Enhanced mode with 16:9 widescreen.</sub>
</p>

## Install

Download the file for your system from [Releases](https://github.com/fabegalo/ps1-native/releases) and extract all of it to a folder of your own.

| System | File |
| --- | --- |
| Windows 10 or 11, x64 | `windows-x64.zip` |
| Linux x64 or ARM64, glibc 2.35 or later | `linux-x64.tar.gz`, `linux-arm64.tar.gz` |
| macOS 13.3 or later, Apple silicon | `macos-arm64.tar.gz` |

1. Open `ps1-native` in that folder.
2. Choose **Add BIOS** and pick the original firmware of your console, a 512 KiB file. Then **Prepare the console**, which takes about a minute, once.
3. Choose **Add game** and pick its CUE sheet, or drop the folder of the game on the window. **Prepare** it once, which takes one to two minutes, then **Play**.

The Windows and Linux packages include Python and the compiler, so you can prepare and play games offline. The launcher speaks Portuguese and English, and also shows the saves on the memory cards. Your files stay where they are.

For optional casual achievements, open **Settings → RetroAchievements** and sign in. Supported games use the internet to send a disc identifier and report progress. The system stores the session token securely. Sign out here to disable achievements.

- **Windows:** the programs are not signed. SmartScreen may ask before the first start. Windows 11 computers with Smart App Control turned on block them, with no way to allow a single program.
- **macOS:** the programs are not notarized. Follow macOS security prompts for software you trust. If Apple's Command Line Tools are missing, the launcher requests them during the first preparation. Confirm the installation in macOS. The launcher checks the tools and resumes automatically.
- **New version:** extract it over the old folder, or move `.local` (saves and preparations), `bios` and `games` to the new one. Games may be prepared again once.

## Build from source

You need Python 3.12 or later, Ninja and LLVM 23.1.7. The build commands below download Kitware CMake 4.5.2, verify its SHA-256 against `deps.lock.json` and keep CMake and CTest in `.local/toolchains/`. For offline builds, place the official CMake archive there before configuring. The installed console uses Clang directly for game preparation. `python scripts/toolchain.py` downloads that LLVM into `.local/toolchains/llvm-23.1.7/bin` on Windows (900 MB, and you also need the Visual Studio C++ build tools) and on Linux (1.9 GB). Set `PS1_NATIVE_CLANG` to its `clang++`. On macOS, Apple's own compiler does.

On Ubuntu or Debian, install the build dependencies for video, audio and achievements. Use `-DPS1_ACHIEVEMENTS=OFF` for a build without the account panel and client.

```
sudo apt install pkg-config libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxss-dev libxfixes-dev libxkbcommon-dev libwayland-dev libegl-dev libdecor-0-dev libasound2-dev libpulse-dev libudev-dev libdbus-1-dev libsecret-1-dev libcurl4-openssl-dev libglib2.0-dev
```

```
python scripts/bootstrap_cmake.py cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang++
python scripts/bootstrap_cmake.py cmake --build build
```

Then open `build/ps1-launcher`. It lists the firmware in **bios/** and the games in **games/**, and anything you add. It looks for Python on `PATH`, or uses the one in `PS1_NATIVE_PYTHON`.

`python scripts/package.py 0.1.0` packs the build as in the releases, and `python tests/package_check.py <archive>` uses that package as a new user would.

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
| Analog button: sticks on or off | F3 |
| Open lid, or close it with the disc inside | F10 |
| Change to the next disc of the game | F9 |
| Fullscreen, quit | F11, Esc |
| Tube television: composite cable, RGB cable, off | F7 |
| Widescreen in Enhanced | F5 |
| Smooth textures in Enhanced | F6 |
| Smooth edges in Enhanced | F4 |
| Compare Enhanced with the original picture | F8 |

The first gamepad is controller 1, together with the keyboard. A second gamepad is controller 2, and can be plugged in or out while playing. Both are DualShocks, with sticks and vibration, in Fidelity and in Enhanced. As on the original, the sticks start off: many games turn them on by themselves, and for the others press F3 or the button in the middle of the gamepad (the maker's sign or the touch pad). While they are off, the left stick works as the directions. Vibration can be turned off in **Settings**, or with `-- --rumble off`. `-- --pads digital` gives the first controller of the console, which had only buttons.

Memory cards are kept in `.local/cards`.

## Picture

- **Fidelity** is the original picture and the default.
- **Enhanced** draws the game's own commands again on your graphics card, at 2, 4, 8 or 16 times the original resolution and in 24-bit colour without dots. Shapes no longer tremble and textures no longer bend in perspective. Textures, letters and drawings are smoothed instead of showing as blocks; that can be turned off with F6 or in **Settings**. The edges of shapes, and of leaves, fences and letters inside a texture, are smoothed too, with F4 to turn it off, which also saves graphics memory. Films lose the blocks and coloured squares of their compression, but keep the console's resolution. The game, its speed and its saves are the same in both.

Choose it under **Settings** in the launcher, or append `-- --gpu enhanced --scale 4`, with `--textures original` to keep the blocks and `--edges original` to keep the stairs along edges. If the graphics card cannot be used, the game says so and starts with the original picture.

**Widescreen** shows more to both sides of 3D scenes in Enhanced, in 16:9, 21:9 or 32:9. Choose it under **Settings**, press F5 while playing, or append `--aspect 16:9` to the Enhanced options. Menus, films, flat games and painted views stay 4:3. Letters, maps and other flat art over a scene keep their proportions and move to the sides; `--letters wide` stretches them instead. Some games, such as Crash Bandicoot, only draw what a 4:3 screen shows; they go back to 4:3 by themselves, and F5 insists. This is the only option that changes what a game calculates, so it is off until you choose it.

**60 or 120 FPS** makes movement smoother in any game. Many games finish a new picture only every second time the screen is drawn. Enhanced then draws more pictures between those, with every shape on its way from one to the next. The game keeps its speed and its rules, but you see it a little later: one sixtieth of a second for a 30 FPS game at 60. Films keep their pace, and a cut to another camera stays a cut. Choose it under **Settings** or append `--fps 60` or `--fps 120`; 120 needs a screen that is faster than 60 Hz.

**Tube television** shows either picture as an old set did. It rebuilds the signal of the cable, then the lines, the coloured stripes, the glow and the curve of the tube. A composite cable (yellow plug) blends the console's dots and leaves colour fringes on small letters, and an RGB cable is sharper. Choose it under **Settings**, press F7 while playing, or append `-- --tv composite` or `-- --tv rgb`. It needs a graphics card and looks best in full screen, because small windows have no room for the lines and stripes.

More options of Enhanced, all in **Settings** and off until you choose them:

- **Sharpness** (`--sharpness 0` to `100`) and **glow** around bright places (`--bloom 0` to `100`).
- **Original dots** (`--dither original`) brings back the console's pattern between colours.
- **HDR** (`--hdr on`) lets bright places shine more on a screen with HDR turned on in the system. It also works with Fidelity.

Where the picture is smaller than the window, it is enlarged with AMD's FSR 1. `--upscale linear` turns that off.

## Speed and sound

Everything takes the time it took on the console until you choose otherwise in **Settings**, or after `--`:

- **Disc drive** (`--cd 1` to `16`) shortens loading. Films, music and voices from the disc keep their pace.
- **Processor** (`--cpu 100` to `400`, in percent) avoids slowdown in heavy scenes. The game's own clock stays right, and films play at the original speed.
- **Clear sound** (`--voices clear`) keeps high notes that the console's sound chip dulls. The game cannot tell.
- **Variable refresh rate** (`--vrr on`) shows each picture when it is ready, on screens with G-Sync, FreeSync or the like.

A faster drive or processor changes when things happen, so a game may misbehave with them. Go back to the original if something fails.

## Inspect discs

`python scripts/ps1.py scan` reads the images in **games/** and updates `.local/catalog.json`. Keep a CUE sheet and all its BIN tracks together in one folder per disc. Uncompressed 2048-byte ISO images are also accepted. To inspect one image without writing a catalog, use `python scripts/ps1.py inspect "games/Disc/Disc.cue"`.

## Tests

```
python -B -m unittest discover -s tests
python scripts/bootstrap_cmake.py ctest --test-dir build
python tests/fuzz_blocks.py 1 500
```

[Current evidence and next test](STATUS.md) · [How it works](docs/architecture.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

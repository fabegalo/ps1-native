# ps1-native

A PlayStation project for native, offline recompilation. **The original console menu runs today. Discs do not boot yet.** Windows x64 is the only system tested so far. Linux and macOS, on x64 and ARM64, are targets but have not been built yet.

You provide your own console firmware and games. Nothing from them is included or uploaded.

## Run the original menu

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

The first start translates the firmware to native code, which takes about a minute. Later starts are immediate. If you reach a screen whose code was not prepared, the session stops, prepares it and tells you to start again.

| Console | Keyboard |
| --- | --- |
| Directions | Arrow keys |
| Cross, circle, square, triangle | Z, X, A, S |
| L1, R1, L2, R2 | Q, W, 1, 2 |
| Start, select | Enter, Backspace |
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

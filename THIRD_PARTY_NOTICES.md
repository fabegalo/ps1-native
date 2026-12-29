# Third-party notices

## RetroAchievements

The optional account panel and game session use [NativeAchievements](https://github.com/fabegalo/native-achievements) (BSD-3-Clause) and [rcheevos](https://github.com/RetroAchievements/rcheevos) (MIT). The revisions are pinned in `deps.lock.json`. Packages include both licenses in `licenses/native_achievements.txt` and `licenses/rcheevos.txt`.

## ares

Parts of `src/runtime` (`gte.cpp`, `gpu.cpp`, `spu.cpp` and `devices.cpp`) are adapted from [ares](https://github.com/ares-emulator/ares) at commit `99a40a48677075c4b6b120ef69c656fe48fbed98`, directory `ares/ps1`. They were rewritten for this runtime, so report defects here and not to ares.

```text
Copyright (c) 2004-2025 ares team, Near et al

Permission to use, copy, modify, and/or distribute this software for any
purpose with or without fee is hereby granted, provided that the above
copyright notice and this permission notice appear in all copies.

THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
```

## AMD FidelityFX

`src/host/shaders/upscale.frag` and `src/host/shaders/finish.frag` are written after FidelityFX Super Resolution 1 and Contrast Adaptive Sharpening. Report defects here and not to AMD.

```text
Copyright (c) 2017-2019 Advanced Micro Devices, Inc. All rights reserved.
Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

## Launcher

The launcher links [Dear ImGui](https://github.com/ocornut/imgui) 1.92.5 (MIT, Copyright (c) 2014-2025 Omar Cornut) and loads two unmodified [Noto Sans CJK JP](https://github.com/notofonts/noto-cjk) fonts (SIL Open Font License 1.1, Copyright 2014-2021 Adobe). The build fetches both at the versions in `deps.lock.json`; their licences must accompany binary packages.

`src/launcher/theme.*` and `src/launcher/icons.cpp` are adapted from the x360-native launcher (BSD 3-Clause, Copyright (c) 2026, x360-native).

## SDL

The windowed session links [SDL 3](https://github.com/libsdl-org/SDL) statically under the Zlib licence. The exact source is pinned in `deps.lock.json` and its `LICENSE.txt` must accompany binary packages.

## Tools in packages

Release packages include parts of these unmodified programs, at the versions in `deps.lock.json`, to prepare content on the user's computer:

- [LLVM](https://llvm.org) `clang` and `lld` with the compiler's own headers, on Windows and Linux (Apache License 2.0 with LLVM exceptions, `licenses/llvm.txt`).
- [Python](https://www.python.org), from python.org on Windows and from [python-build-standalone](https://github.com/astral-sh/python-build-standalone) elsewhere (PSF License 2.0, `licenses/python.txt`).

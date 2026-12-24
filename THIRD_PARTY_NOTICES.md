# Third-party notices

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

## Launcher

The launcher links [Dear ImGui](https://github.com/ocornut/imgui) 1.92.5 (MIT, Copyright (c) 2014-2025 Omar Cornut) and loads two unmodified [Noto Sans CJK JP](https://github.com/notofonts/noto-cjk) fonts (SIL Open Font License 1.1, Copyright 2014-2021 Adobe). The build fetches both at the versions in `deps.lock.json`; their licences must accompany binary packages.

`src/launcher/theme.*` and `src/launcher/icons.cpp` are adapted from the x360-native launcher (BSD 3-Clause, Copyright (c) 2026, x360-native).

## SDL

The windowed session links [SDL 3](https://github.com/libsdl-org/SDL) statically under the Zlib licence. The exact source is pinned in `deps.lock.json` and its `LICENSE.txt` must accompany binary packages.

## Tools in packages

Release packages include parts of these unmodified programs, at the versions in `deps.lock.json`, to prepare content on the user's computer:

- [LLVM](https://llvm.org) `clang` and `lld` with the compiler's own headers, on Windows and Linux (Apache License 2.0 with LLVM exceptions, `licenses/llvm.txt`).
- [Python](https://www.python.org), from python.org on Windows and from [python-build-standalone](https://github.com/astral-sh/python-build-standalone) elsewhere (PSF License 2.0, `licenses/python.txt`).

# Compatibility

The initial Windows host inspection identified Stuart Little 2 (US) and Tetris Plus (US) from original Mode 2 CUE/BIN images. The second disc has 51 audio tracks and a volume descriptor spanning the disc. The inspector bounds file reads to the data track. A PS2 image with BOOT2 was rejected.

## Original menu · 2026-12-22

The project now has its own translator and runtime. Original firmware is translated offline to C++, compiled into a native module and run with no interpreter in the product. Windows x64 is the only host tested so far.

- Firmware 3.0 A (US), 4.1 E (Europe) and 1.0 J (Japan) show the original boot logo and main menu. In 3.0 A, scripted controller input opened the Memory Card screen, formatted a blank card, returned to the menu and opened the CD Player. Firmware 4.5 A (PSone) shows its own different menu.
- `scripts/play.py` opened 3.0 A in a window and keyboard input opened the CD Player. Over 1,500 frames, each frame took 2.5 ms of work on average and 5.4 ms at worst. The display interval averaged 16.8 ms against the 16.7 ms of the console. The first frame waited 145 ms while the window opened.
- Opening a screen that was never prepared stopped the session, prepared the code and worked on the next start (4.1 E, Memory Card).
- Preparing one firmware up to the menu takes about 55 to 60 s, nearly all in the compiler.
- A separate test-only interpreter ran 3.0 A side by side for 1,400 frames, from power-on through the Memory Card and CD Player screens, and 4.1 E for 700 frames. Registers matched after every block, and memory, video memory and sound memory matched at the end, over 629 million instructions. It shares the device code with the runtime, so this validates the translator and not the devices.
- 36,000 random block cases matched across three seeds, and all five defects planted in the translator were detected.
- Not done: booting a disc, XA-ADPCM, MDEC, analog controllers and GPU drawing time. Unsupported hardware use stops with an explicit message. Every instruction costs a fixed two cycles, so firmware timing is approximate.
- Discs carry code outside the boot executable. A sampled scan found it in 13 other files of Tetris Plus and 15 of Stuart Little 2. No game code has run.

## Backend candidates

- [PS1Recomp](https://github.com/PS1Recomp/ps1-recomp) is GPLv3, which conflicts with distributing this project under BSD-3-Clause. It replaces the BIOS with HLE and documents one validated game.
- [PSXRecomp](https://github.com/RetroPortingToolKit/psxrecomp/blob/master/docs/EXECUTION_MODEL.md) runs original firmware but is PolyForm Noncommercial and falls back to interpretation for code loaded during play.
- [RecompOne](https://github.com/BlackLabelHQ/RecompOne) is MIT and C#. Its runtime simulates BIOS functions.
- [ares](https://github.com/ares-emulator/ares/tree/99a40a48677075c4b6b120ef69c656fe48fbed98/ares/ps1) is an emulator under ISC with GPU, SPU, CD-ROM and MDEC sources. Parts were adapted here with notice.
- [ps1-tests](https://github.com/JaCzekanski/ps1-tests) is MIT and covers CPU, GTE, GPU, DMA, MDEC, SPU and timers. It has not been run here.

No third-party backend has been adopted. The system has one console state for original firmware, disc changes, memory cards, graphics, audio, controllers and reset. The original menu and games must execute in that state.

# Compatibility

The initial Windows host inspection identified Stuart Little 2 (US) and Tetris Plus (US) from original Mode 2 CUE/BIN images. The second disc has 51 audio tracks and a volume descriptor spanning the disc. The inspector bounds file reads to the data track. A PS2 image with BOOT2 was rejected.

## Catalog · 2026-12-22

The four games in the catalog start from the original 3.0 A menu, with the disc inserted there, and run from native code only.

| Game | Reached with scripted input | Not checked |
| --- | --- | --- |
| Crash Bandicoot | N. Sanity Beach | Saving |
| Tetris Plus | Title and its demonstration, Classic mode to game over, first Puzzle stage, Edit and Option modes, saving | VS mode past its level choice |
| Stuart Little 2 | First training level and its dialogue | Saving, later levels |
| Driver 2 (v1.1, two discs) | Driving in Chicago, first mission on foot, changing discs | Later missions, saving, cities on disc 2 |

- MDEC video and XA-ADPCM sound now work. The opening videos of the three new games show.
- The sound of the opening video of Driver 2 was compared with a separate decode of the same disc sectors: correlation 0.999 to 1.000 in each of its six seconds, with no drift and no gaps in the queue. The recorded sound of the other two games had no clipping. None of the three has been judged by ear.
- Saving inside a game: Tetris Plus saved its options with sound set to mono. After a restart it came back in mono, where the default is stereo.
- All the code of these games is now found on their discs before the first start. It is stored uncompressed, and every program that runs at an unstated address was placed at the address seen in real runs. Of the 9,500 to 15,800 blocks each game ran, the search alone missed 8 to 20: kernel code changed in memory and one routine built in memory, all within the first 2,720 frames. The check run of the preparation adds them.
- With only that preparation, 12 scripted runs of 6,600 to 16,000 frames finished without stopping, including the first mission of Driver 2, which had never been opened. A game that compresses its code has not been tried.
- Preparing from nothing took 52 s for the firmware, 34 s for Crash Bandicoot, 52 s for Driver 2, 99 s for Tetris Plus and 106 s for Stuart Little 2.
- Changing discs: with disc 2 inside, Driver 2 did not load Chicago, which is on disc 1. After changing back it loaded and drove. Las Vegas and Rio stay greyed in its menu with either disc. The point where the story asks for disc 2 has not been reached.
- Stuart Little 2 reported a missing controller until the controller acknowledge became a pulse of 68 cycles, the length ares uses.
- Native code and the test control matched in all four games: 4,600 frames of Crash Bandicoot, 5,200 of Tetris Plus, 5,600 of Stuart Little 2 and 8,400 of Driver 2, into Chicago. That is over 6 billion instructions.
- In the window, over 2,100 frames from power-on, average work per frame was 2.6 to 3.2 ms in the three new games, with no sound gaps. One frame of Stuart Little 2 took 33.9 ms. Driving in Chicago was only timed without a window: 99% of frames took under 5.8 ms, with single frames of 21 to 43 ms.

## First game · 2026-12-22

Crash Bandicoot (USA) starts from the original 3.0 A menu and is playable in N. Sanity Beach, from native code only.

- Path tested in the window with keyboard input: power on with the lid open, reach the original menu, insert the disc, pass the logos and the title menu, enter the level, run, jump and use the spin. Starting with the disc already inside also works. The rest of the game has not been played.
- Over 5,100 frames in the window, each frame took 2.1 ms of work on average and 7.3 ms at worst. The display interval averaged 16.72 ms, the rate of the console.
- The test-only interpreter matched the native code for 5,000 frames from power-on into the level, over 1.4 billion instructions.
- Preparing the disc took about 30 s after the firmware was ready.
- Root counters that stopped exactly on their target ran on to 65535, so the game's own clock ran eight times slow. A regression test covers it.
- A repeated CD-ROM Init no longer restarts the one in progress. The original boot depends on this.
- The disc drive now takes the time to change speed, restart and seek that ares models. Discs had loaded too early, which cut the firmware's boot sound while it still played: at the moment of the cut its peak fell from about 2,400 to 700 or less, out of 32,767. The game's first screen now appears about 5.6 s later. These times have not been compared with a real console.
- The window now keeps 50 ms of sound ahead of the device. Without it, six gaps were counted in 1,500 frames, heard as clicks in the boot sound. With it, a run of 2,700 frames had none.
- Code run from the firmware ROM now takes the bus time given by the ROM and common delay registers, 25 to 33 cycles per word instead of a fixed two. Before, the game took over 260 frames too early and cut the boot sound while its echo was still loud. The game turns off echo writes there, and psx-spx documents that the chip keeps playing its buffer. The echo left repeating fell from about 260 to 55 RMS, against 4,500 at the loudest part of the logo. It has not been compared with a real console.
- With this timing, native code and the test control matched for 1,700 frames across the handover. The path from the menu to the first level ran 6,600 frames, and the menus of the four firmwares still open.
- Memory cards: the original card manager of 3.0 A copied a two-block save between cards with identical data, and it was still there after a restart. Crash Bandicoot reads the card on its load screen. Changed cards are written to disk half a second after the last write, so ending the session abruptly keeps the save.

## Original menu · 2026-12-22

The project now has its own translator and runtime. Original firmware is translated offline to C++, compiled into a native module and run with no interpreter in the product. Firmware has been run on Windows x64 only. The console core builds and passes its hardware and translator tests in CI on Windows x64, Linux x64, Linux ARM64 and macOS.

- Firmware 3.0 A (US), 4.1 E (Europe) and 1.0 J (Japan) show the original boot logo and main menu. In 3.0 A, scripted controller input opened the Memory Card screen, formatted a blank card, returned to the menu and opened the CD Player. Firmware 4.5 A (PSone) shows its own different menu.
- `scripts/play.py` opened 3.0 A in a window and keyboard input opened the CD Player. Over 1,500 frames, each frame took 2.5 ms of work on average and 5.4 ms at worst. The display interval averaged 16.8 ms against the 16.7 ms of the console. The first frame waited 145 ms while the window opened.
- Opening a screen that was never prepared stopped the session, prepared the code and worked on the next start (4.1 E, Memory Card).
- Preparing one firmware up to the menu takes about 55 to 60 s, nearly all in the compiler.
- A separate test-only interpreter ran 3.0 A side by side for 1,400 frames, from power-on through the Memory Card and CD Player screens, and 4.1 E for 700 frames. Registers matched after every block, and memory, video memory and sound memory matched at the end, over 629 million instructions. It shares the device code with the runtime, so this validates the translator and not the devices.
- 36,000 random block cases matched across three seeds, and all five defects planted in the translator were detected.
- Not done: analog controllers and GPU drawing time. Unsupported hardware use stops with an explicit message. Instructions outside the firmware ROM cost a fixed two cycles, so timing is approximate.

## Backend candidates

- [PS1Recomp](https://github.com/PS1Recomp/ps1-recomp) is GPLv3, which conflicts with distributing this project under BSD-3-Clause. It replaces the BIOS with HLE and documents one validated game.
- [PSXRecomp](https://github.com/RetroPortingToolKit/psxrecomp/blob/master/docs/EXECUTION_MODEL.md) runs original firmware but is PolyForm Noncommercial and falls back to interpretation for code loaded during play.
- [RecompOne](https://github.com/BlackLabelHQ/RecompOne) is MIT and C#. Its runtime simulates BIOS functions.
- [ares](https://github.com/ares-emulator/ares/tree/99a40a48677075c4b6b120ef69c656fe48fbed98/ares/ps1) is an emulator under ISC with GPU, SPU, CD-ROM and MDEC sources. Parts were adapted here with notice.
- [ps1-tests](https://github.com/JaCzekanski/ps1-tests) is MIT and covers CPU, GTE, GPU, DMA, MDEC, SPU and timers. It has not been run here.

No third-party backend has been adopted. The system has one console state for original firmware, disc changes, memory cards, graphics, audio, controllers and reset. The original menu and games must execute in that state.

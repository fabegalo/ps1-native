# Compatibility

The initial Windows host inspection identified Stuart Little 2 (US) and Tetris Plus (US) from original Mode 2 CUE/BIN images. The second disc has 51 audio tracks and a volume descriptor spanning the disc. The inspector bounds file reads to the data track. A PS2 image with BOOT2 was rejected.

## RetroAchievements

On Windows x64 the launcher opens the account panel in both languages and the SDK identified ten original CUE sheets, including multi-disc sets. The package passed an offline launch with a synthetic BIOS. Synthetic memory and server responses verified one casual unlock across main RAM and scratchpad, and stopping and resuming with the lid and disc controls. Signing in to a real account and submitting a live unlock remain untested.

## 60 and 120 FPS · 2026-12-27

An option of Enhanced for every game alike, off by default. It draws pictures between those of the game. Tried in scripted runs on Windows x64 with an RTX 4070.

- Crash Bandicoot, the 3D scenes of Stuart Little 2 and Driver 2 finish 30 pictures a second. Tetris Plus finishes 60, so only 120 adds anything there.
- Each picture in between was made from the one before and the one after a real one, twice the distance of normal use, and compared with it. Mean difference per colour value, out of 255:

| Game | Pictures | Made | Last picture held | Both mixed |
| --- | --- | --- | --- | --- |
| Crash Bandicoot | 266 | 1.24 | 2.78 | 2.20 |
| Stuart Little 2 | 273 | 1.76 | 9.07 | 7.74 |
| Driver 2, scenes and on foot | 331 | 2.91 | 6.45 | 4.83 |
| Driver 2, driving in 16:9 | 143 | 3.40 | 11.89 | 9.48 |

- At 120 in a window, the second picture came 8.75 ms after the first on average, and the console kept 16.72 ms. Crash Bandicoot at 8 times took 3.5 ms of work a frame, 2.2 without the option, and 15.4 ms in the slowest hundredth.
- With the option on, original pictures and memory cards of Crash Bandicoot and Stuart Little 2 are the same. With it off, 82 pictures and cards of the four games were identical to the version before, and the work per frame was too. That was before the change to thin lines below.
- Not tried: other graphics cards, films at 120 seen by a person, Linux and macOS with a window. The matching itself passes its test on Linux x64.

### Broken pictures in between · 2026-12-28

- Comparing each picture in between with the real ones, tried the same day, is out again: it cost too much time of the graphics card. Small holes that only a made picture has can be seen again, such as a blue triangle beside a trunk in Crash Bandicoot, 309 points of 960x540 for one picture.
- No shape comes out stretched any more. `--tears on` now counts them too: before, 9,131 in three played scenes of Driver 2 and Crash Bandicoot and one of Stuart Little 2, seen as long streaks between cars and wheels beside them, and now none. A car that appears no longer pushes the others on to the next one of the same model. A test with a street of equal cars was 36.8 pixels off and is within its limit of 6 now.
- Against real pictures at twice the distance: Driver 2 went from 2.32 to 2.29, Crash Bandicoot from 1.80 to 1.81 and Stuart Little 2 from 1.70 to 1.72. Single pictures changed more, 12 for the better and 18 for the worse by over 0.3: a limb that moves very fast can stay stiff for a picture.
- In Driver 2, "Damage" and "Felony" jumped to the side while splinters flew, in 6 of 120 pictures. Now in none of 115.
- With **Variable refresh rate** on and the driver's own support off, pictures could be shown cut in two. The option no longer allows that. Concluded from the driver's state and the presentation code, not seen by a person on a screen.
- At 16 times, 16:9 and 120 pictures, many of them never reached the screen, because the graphics card was not ready. Measured at the console's pace on an RTX 4070 with sharpness and glow, in a window that was not visible: Crash Bandicoot went from 59 pictures a second to 117 and Driver 2 from 60 to 119. Version 7b99f63 had 83 in Crash Bandicoot. 3 of about 1,080 pictures and 6 of about 880 are still left out. The pictures in between are now drawn at 8 times, or 12 on screens with more than 1,920 lines, and the game's own still at 16. Both are equally sharp on a screen of 1080 lines.
- About a sixth of the frames of the console still take longer than 18 ms there, a fifth in Driver 2. The next one makes up for it. That is work of the processor: the console itself and the search for the way of each shape.
- Open: when Crash dies, his figure is cut at a straight line for a single picture. The original picture shows the same, also in 4:3. The cause is not known.
- Floor corners that Stuart Little 2 calculates itself were sometimes ignored by a neighbour, which left two sides up to 197 pixels apart. They now count as part of the same model. None is left in the five measured scenes.
- Enhanced closed itself when the graphics card had no memory left for the drawing list. It now keeps running and restores the picture. Tried by refusing memory from 52 different points on; after a passing failure the picture is identical to one without it.
- 56 original pictures and the memory cards of the four games are identical to version 7b99f63.
- When a game changed a character for another model, as Crash does in most poses, the picture in between showed him in pieces. What meets now also met before, in every picture: of the corners that shapes share, 7.0 a picture came apart in the tested scenes of Crash Bandicoot, 2.7 of Driver 2 and 0.6 of Stuart Little 2, and now none (`--tears on`). A model without a counterpart moves in one piece, or stays where it stands.
- While running, corners of the screen flashed in the colour behind the scene, because the game no longer draws what has just left the screen. The pictures in between now draw it again from the picture before.
- The movement of the scenery is taken from what covers most of the screen. A car that the camera follows was taken for it before.
- Points of a made picture that look like nothing near them in the picture before or after fell from 22 to 7 a picture in Crash Bandicoot, from 10 to 4 in Stuart Little 2 and from 7 to 2 in Driver 2, of 172,800.
- Against real pictures at twice the distance the result is about as before (2.02 after 1.98 in Crash Bandicoot, 2.95 in Stuart Little 2 both times, 1.92 after 1.94 in Driver 2). A new pose cannot be half made, so it appears at once.
- 40 original pictures and the memory cards of the four games are identical to version e4254b4. At 16 times, 16:9 and 120 pictures, Crash Bandicoot kept its pace with a median of 2.1 ms of work a frame and 16.4 ms at p99, no more than before.
- Pieces of floor near the camera turned black for one picture while the view moved: the game still gave them, but beside the screen, so they were not drawn on their way out. In the bedroom of Stuart Little 2, bad points went from 19 to 5 a picture. Pieces that the game cut itself are filled in as well. In Driver 2 nothing was filled in, because the area of the map was taken for the whole screen: one street there went from 7.7 to 4.6.
- A camera that jumps a short way, with most of the scene new, now counts as a cut. A character that the game cuts at the side of the screen keeps its shape: the cut pieces go with what they touch.
- In the game's own pictures, a texture could bend or a fire escape turn into a thick frame for a moment, when a corner took its depth from another object at the same pixel. Corners of the same model now come first, and a lone corner of another one at quite another depth is dropped.
- When 16:9 turned on, the first picture could mix shapes made for both formats, as at the map of Crash Bandicoot. They now share one.
- Against real pictures at twice the distance, at 2 times and 16:9, a played stretch of Stuart Little 2 went from 2.20 to 1.92. Crash Bandicoot has 2.43 after 2.36. Driver 2 did not change. 56 original pictures and the memory cards of the four games are identical, and the work per frame at 16 times is about the same as in the published version.
- Known limits in 16:9: menu text that slides in is cut at the old 4:3 edge for about three pictures, and the new sides can show the background where the game draws no scenery.

## Thin lines in scenery · 2026-12-27

- Enhanced showed dark dotted lines across the sand at the start of Crash Bandicoot, at any resolution. A third of the corners there are the same point of the scenery, calculated twice and up to a pixel apart. They are now joined, for every game alike. The lines are gone in the pictures compared at 2 and 8 times, as are white dots between buildings in Driver 2. Stuart Little 2 looks the same as before. The work per frame did not grow.
- Other lines came from gaps smaller than a console pixel inside models, and from rows of texels that the console never shows. Solid 3D shapes now reach 0.3 of a pixel farther out and hidden texels stay hidden. This closed the lines on the car and the driver in Driver 2, most of the gap between arm and body of Crash, and the black line across his options page.
- In 16:9, entering that options page showed squeezed pictures for a moment, and its empty sides turned 16:9 off for the rest of the session. The change is clean now, and a scene that fails is tried once more. The painted title view stays 4:3 instead of being stretched. The levels still go back to 4:3, because the game does not draw their sides. Driver 2 and Stuart Little 2 stay wide.
- 47 original pictures and memory cards of the four games are identical to the version before. At 16 times, 16:9 and 120 pictures, Crash Bandicoot kept a 16.7 ms pace on an RTX 4070, with a median of 3.2 ms of work a frame and 17.7 ms at p99.
- Fine lines were left where two pieces of scenery meet, stronger with sharpness on. Each piece blended only its own texture. Neighbours with the same light now blend into each other. Across the sand the step between two pixels fell from 22 to about the slope around it.
- The light around bright letters ended in a visible box. It now fades to nothing.
- A page of a menu no longer shows wide for a moment before it goes back to 4:3: until the sides are known to be full, only the 4:3 middle is on the screen.
- With `--cpu 300` the opening film of Stuart Little 2 was cut and shifted, also in the original picture. Films now keep the processor's own speed.
- After these four changes, 40 original pictures and the memory cards of the four games are identical to version e4254b4, and the work per frame at 16 times is the same (three alternating runs, median 1.7 to 3.2 ms in both). The pictures between the game's own at 120 FPS were looked at as well.

## Picture, speed and sound options · 2026-12-27

All are off by default, except FSR where the picture is smaller than the window. They apply to every game alike. Tried in scripted runs on Windows x64 with an RTX 4070.

- With the options off, the four games gave the same original frames and memory cards as the version before. The enlarged pictures are the same too with `--upscale linear`. Driver 2 at 8 times took 2.08 ms of work a frame in its best run of five, and 2.11 before.
- In widescreen, letters, maps and dialogue keep their proportions in Driver 2 (16:9 and 32:9) and Stuart Little 2 (16:9).
- With `--cd 8 --cpu 200` the four games reach the same places as before: the first level, the training, the game board and driving in Chicago. Driver 2 did so at 1, 2, 4, 8 and 16. It hung at first, because sectors came while it still handled the last one. Longer play is untested.
- The clear sound leaves pictures and memory cards of Crash Bandicoot, Stuart Little 2 and Tetris Plus identical. Its volume is within 2 % of the original, and between 5 and 8 kHz it is 0.2 to 3 dB stronger. Nobody has compared them by ear.
- 16 times, FSR, sharpness, glow, the original dots and the HDR values pass their tests on Direct3D 12 and Vulkan.
- Not tried: an HDR screen that is turned on, a variable refresh rate screen seen by a person, a weaker graphics card, Linux and macOS.

## DualShock · 2026-12-27

- Both controllers are DualShocks by default, with sticks, vibration and the Analog button. The answers follow psx-spx and ares, and are checked byte by byte in the hardware test.
- Stuart Little 2 turns the sticks on by itself. Stuart walks with the left stick, and slower when it is held halfway. Vibration was not seen in it, up to the first training level.
- Driver 2 keeps the sticks off until the Analog button is pressed. Then the stick walks and steers, with a wider curve when it is held halfway. The motors start when the car crashes, with the sticks on or off.
- Crash Bandicoot, Tetris Plus and the original menu (3.0 A) do not use it, and gave the same frames as with the digital controller.
- With `--pads digital`, 28 original frames of the four games and their memory cards are identical to those of the version before.
- These were scripted runs on Windows x64. Virtual gamepads cover the sticks, the button and the motors through SDL. A real gamepad has not been tried, and neither have Linux and macOS.
- Games that listen to the motors in other bytes than the first two while the sticks are off are not covered.

## Films · 2026-12-25

- In Enhanced, the edges between compressed blocks and the squares of colour are gone from the opening film of Driver 2 and the logos of Stuart Little 2, seen in pictures on Windows x64. Films keep the console's resolution. The treatment starts by itself when the video decoder works and changes with the smooth textures (F6).
- Pictures that a game writes to the screen are smoothed as textures are.
- The game is not affected: 171 original frames of the four games are identical to those of the version before, and so were three memory cards.
- At 8 times without pacing, Crash Bandicoot took 1.68 and 1.93 ms of work a frame, and 1.61 and 1.85 before. Stuart Little 2 with its logos took 2.11 and 2.33, and 2.05 and 2.56 before.

## Straight floors and smooth edges · 2026-12-25

- Stuart Little 2 splits its floors and calculates the middle points itself, so they bent and trembled in Enhanced. Those points are now worked out from their neighbours. In a run of 6,010 frames, polygons with only some exact corners went from 4.5 % to 0.1 %. In Driver 2 they went from 1.2 % to 0.8 %.
- The polygons without any exact corner, 5.7 % in both, are flat art where they were looked at: menus, sky, the map and shadows.
- Edges of polygons are smoothed in Enhanced, on by default. It changes with F4 or in the launcher. Seen in pictures of the four games on Windows x64 with one NVIDIA card. Flat pictures of Tetris Plus are identical with and without it.
- The outlines inside textures are smoothed as well. Seen in the leaves of Crash Bandicoot and the fire escapes and numbers of Driver 2.
- The random commands agree with the original GPU as before, on Direct3D 12 and Vulkan, also when it is turned on and off between rounds.
- The game is not affected: 34 original frames of Crash Bandicoot, Stuart Little 2 and Tetris Plus and their memory cards are identical to those of the version before.
- Without pacing, two runs each of Crash Bandicoot on an RTX 4070 took 1.44 to 1.48 ms of work a frame with smooth edges and 1.43 to 1.47 without, at 4 and 8 times. A slower graphics card has not been tried.

## Widescreen · 2026-12-25

- An option of Enhanced, off by default, for 16:9 and 21:9. In Stuart Little 2 and Driver 2, seen in pictures on Windows x64, the games draw the scene on the new sides themselves, up to the first training level and the first mission on foot. Their menus and films stay 4:3. Driving in Chicago fills both sides as well.
- Tetris Plus stays 4:3 throughout.
- Crash Bandicoot has its visible polygons listed for 4:3. In N. Sanity Beach, 12 to 71 % of the points on the new sides were empty, against 0 % in the other two (one picture of 5 % at 21:9). It goes back to 4:3 after 8 pictures.
- Letters, maps and other flat art over a scene get a third wider at 16:9.
- With the option off, 51 original frames of Crash Bandicoot, Stuart Little 2 and Tetris Plus and their memory cards are identical to those before Enhanced had smooth textures.
- At 8 times without pacing, Driver 2 took 1.98 and 2.03 ms of work a frame at 16:9, and 1.94 and 1.99 at 4:3.

## Second controller · 2026-12-25

- A second gamepad is the console's controller 2. The keyboard and the first gamepad are controller 1. Without a second gamepad the port is empty, as before.
- Tetris Plus, with scripted input for both ports: player 2 joins Classic mode with Start, and a VS match runs with each player moving their own pieces. With port 2 empty, VS mode stays at the level choice of player 2. Unplugged during a match, controller 2 stops moving its pieces, and moves them again once plugged back in.
- Virtual gamepads cover plugging in, pressing and unplugging in any order. Two real gamepads have not been tried.
- With one player, 26 original frames of Crash Bandicoot and Stuart Little 2 and their memory cards are identical to those of the version before.

## Smooth textures · 2026-12-25

- In Enhanced, textures, letters and flat art are blended instead of shown as blocks. It is on by default and changes with F6 or in the launcher. Seen in pictures of the four games on Windows x64 with one NVIDIA card, at 8 times.
- With random commands, the middle of every texel agrees with the original GPU over all of video memory, on Direct3D 12 and Vulkan. The GitHub systems with Linux and macOS (Metal) agree too. A copy that reads a tenth of a texel to the side fails this test.
- The game is not affected: 51 original frames of Crash Bandicoot, Stuart Little 2 and Tetris Plus were identical to those of the version before, and so were the memory cards.
- At 8 times without pacing, Crash Bandicoot took 2.16 ms of work a frame with it and 2.07 to 2.11 without. Driver 2 took 2.57 and 2.36.
- A slower graphics card has not been tried.

## Packages · 2026-12-24

- A package holds the programs, Python and, on Windows and Linux, the compiler. GitHub builds each one, extracts it to a folder with spaces, an accent and Japanese letters, and uses the launcher to add a small test firmware, prepare it and turn it on. The picture had the expected colour.
- This passed on a bare Windows Server 2022 without Python, a compiler or Microsoft's C++ runtime, and on a bare Debian 12 on x64 and ARM64, all without network.
- On Windows 11 x64, firmware 3.0 A was prepared in 20 s and Crash Bandicoot in 46 s from the launcher of the package, in such a folder and with none of the computer's tools reachable. The game then ran 1,900 frames with the enhanced picture.
- On Ubuntu 26.04 x64 (in WSL), the package took 25 s and 28 s for the same preparations. The game ran 1,200 frames from the launcher, and 2,600 frames gave the same counts as on Windows.
- The packages of v0.1.0-alpha.2 did the same with firmware 3.0 A and Crash Bandicoot on Windows 11 x64 and Ubuntu 26.04 x64 (in WSL). The game ran 1,200 frames from the launcher with smooth and with original textures, and 2,600 frames gave the same counts on both systems.
- Generated code no longer uses the system's headers or libraries. Three runs of 2,600 frames of Crash Bandicoot with it and three without gave the same counts, and took 2.59 to 2.64 ms and 2.58 to 2.70 ms a frame.
- The programs are not signed. In a new Windows Sandbox, an application control policy of Windows refused to start them. That protection was not turned off.

## Every firmware in the collection · 2026-12-24

- All 13 firmware images were prepared from nothing and run cold: 1.0, 1.1, 2.1, 2.2, 3.0 and 4.0 J, 2.2, 3.0, 4.1 and 4.5 A, 2.0, 3.0 and 4.1 E. Each shows its boot logo, menu, memory card screen and CD player, seen in pictures. Native code and the test control matched for 1,300 frames in each.
- Crash Bandicoot (US) starts and reaches its first level's map on the four US and three European ones and on 1.0 J. Native code and the control matched for 2,600 frames in all 13.
- Firmware 1.1 J and later Japanese ones stay in their menu with it. They check the license text of the disc themselves: with only that text changed on a small test disc, they go on to its files.
- The disc drive accepts discs of every region, unlike the original one. No European or Japanese game was tried, and saving, sound and the window were not checked on the other firmwares.

## Tube television · 2026-12-24

- Off, composite cable or RGB cable, on Fidelity or Enhanced, chosen in the launcher or with F7. Tried on Windows x64 with one NVIDIA card, on Direct3D 12 and Vulkan.
- The colour subcarrier follows the console's clock, 15 clocks a cycle and 3413 a line in NTSC, 12 and 3406 in PAL, so its fringes move as the timing says. The bandwidths, beam width, stripes, glow and curve are typical values, not measurements of one set. No photograph of a real one was compared.
- Nine flat colours arrive with their own light within 6 % through both cables, in NTSC and PAL. Columns of single pixels survive RGB and blur in composite. A copy with a wrong subcarrier phase fails this test.
- The original frames of Crash Bandicoot were identical with either cable. Interlaced screens were seen in the console's opening only, and no PAL game was tried.
- The first F7 in a session started in plain Fidelity prepares the graphics card, which paused the game for 0.9 seconds.

## Linux · 2026-12-23

- The session, the launcher and the enhanced picture build and pass every test on Ubuntu 26.04 x64 (in WSL) with its own clang 21.
- In the launcher there, the folder of Crash Bandicoot was added, the firmware and the game were prepared from nothing in about a minute and a half, and the game opened with the enhanced picture for 1,500 frames.
- 47 original frames of Crash Bandicoot, up to its first level, were identical on Linux and Windows.
- Fidelity kept the console's pace, with one sound gap at the start. That system has only a software Vulkan driver, and Enhanced at 4 times was too slow on it: 55 sound gaps. A graphics card on Linux has not been tried.
- Preparation needed LLVM's linker, which Linux packs separately. It now uses the system's linker when that one is missing.

## Enhanced picture · 2026-12-22

- Resolution of 2, 4 or 8 times, 24-bit colour, steady shapes and straight textures, chosen in the launcher. Tried on Windows x64 with one NVIDIA card, on Direct3D 12 and Vulkan. The test with random commands also passes on GitHub's machines with Linux and macOS (Metal), where no game has been tried with it.
- The game is not affected: 147 original frames of Crash Bandicoot, Stuart Little 2 and Driver 2 were identical with and without it, and so were the memory cards. Fidelity itself gave the same 169 frames as the version before.
- Random rectangles, mirrored textures, fills, copies and transfers, with every blending, mask and texture window setting, agree with the original GPU over all of video memory at 1, 2, 3, 4 and 8 times. Slanted shapes, shading and lines were compared by eye in the games only.
- Exact positions were found for all corners of 99.8 % of the polygons in Crash Bandicoot, 92 % in Stuart Little 2 and 92 % in Driver 2.
- N. Sanity Beach in a window at 4 times: 5,400 frames at the console's pace, 2.7 ms of work a frame, no sound gaps. Without pacing, a frame took 3.0 ms in Fidelity, 3.0 at 4 times and 3.1 at 8 times.
- Without a usable graphics card the session warns and starts in Fidelity.

## Launcher · 2026-12-22

- `build/ps1-launcher` lists firmware, games with all their discs and memory card saves, prepares with real progress, and starts the console with or without a disc, or in the original menu with the lid open. Tried on Windows x64 and Linux x64.
- Its own buttons were pressed by script. Firmware 4.1 A was prepared from nothing after a cancelled attempt, Crash Bandicoot was prepared on it and played for 900 frames, and Tetris Plus opened in the original menu from a folder outside the project. In a real window with the sound muted, Tetris Plus and then the console ran 480 frames each. The console run had no sound gaps.
- A preparation started by the launcher hung on Windows because its child processes shared the pipe it was waiting on. They now get an empty input.
- The check run now presses Start and Circle after 3,000 frames and ends at 5,400. All four games reach a title or menu screen without code missing.
- Tetris Plus writes a wrong mark in its save header, the addresses of the letters "S" and "C" instead of the letters. This is in the game's own code.

## Catalog · 2026-12-22

The four games in the catalog start from the original 3.0 A menu, with the disc inserted there, and run from native code only.

| Game | Reached with scripted input | Not checked |
| --- | --- | --- |
| Crash Bandicoot | N. Sanity Beach | Saving |
| Tetris Plus | Title and its demonstration, Classic mode to game over, first Puzzle stage, Edit and Option modes, saving, the start of a VS match | A VS match to its end |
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
- Not done: GPU drawing time. Unsupported hardware use stops with an explicit message. Instructions outside the firmware ROM cost a fixed two cycles, so timing is approximate.

## Backend candidates

- [PS1Recomp](https://github.com/PS1Recomp/ps1-recomp) is GPLv3, which conflicts with distributing this project under BSD-3-Clause. It replaces the BIOS with HLE and documents one validated game.
- [PSXRecomp](https://github.com/RetroPortingToolKit/psxrecomp/blob/master/docs/EXECUTION_MODEL.md) runs original firmware but is PolyForm Noncommercial and falls back to interpretation for code loaded during play.
- [RecompOne](https://github.com/BlackLabelHQ/RecompOne) is MIT and C#. Its runtime simulates BIOS functions.
- [ares](https://github.com/ares-emulator/ares/tree/99a40a48677075c4b6b120ef69c656fe48fbed98/ares/ps1) is an emulator under ISC with GPU, SPU, CD-ROM and MDEC sources. Parts were adapted here with notice.
- [ps1-tests](https://github.com/JaCzekanski/ps1-tests) is MIT and covers CPU, GTE, GPU, DMA, MDEC, SPU and timers. It has not been run here.

No third-party backend has been adopted. The system has one console state for original firmware, disc changes, memory cards, graphics, audio, controllers and reset. The original menu and games must execute in that state.

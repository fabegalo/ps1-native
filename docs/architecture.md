# Architecture

## From firmware to native code

`scripts/prepare.py` finds the code without running it, compiles it into one shared library, and then runs the headless console from power-on as a check.

1. `scripts/programs.py` reads every file of the discs and the firmware image, and finds the programs in them. An executable states its address. Other code does not, so its address is worked out from the calls inside it: only the right address makes them land on the starts of functions. Code whose address cannot be told is reported.
2. `scripts/discover.py` finds the R3000A blocks of each program, including those reached only through pointers and tables.
3. `scripts/r3000.py` writes each block as a C++ function.
4. The check run adds what exists only in memory, such as the changes that game libraries make to the firmware's kernel when they start. Its most colourful picture is kept for the launcher.

The PlayStation decompresses and loads programs into RAM while it runs, so an address alone does not identify code. A block is identified by its physical address **and** its exact bytes, and runs in any of the three segments that show that address. The runtime compares the bytes with RAM before the first use. Writing to a 256-byte page that holds a verified block discards the check for that page.

The firmware and each game have separate modules, and the discs of one game share one. A game module holds only the blocks its firmware module lacks. Changes to the kernel are kept with the firmware, because games make much the same ones.

Generated code uses no header or library of the system, so the compiler and linker alone can prepare a game.

There is no interpreter in the console or the session. Code that was not prepared stops the run with its address and a RAM snapshot for the next preparation.

## Pieces

| Path | Role |
| --- | --- |
| `src/runtime/guest.h` | The only header generated code includes. Slow operations go through a function table, so a module needs nothing from the program that loads it. |
| `src/runtime/machine.*` | Memory map, interrupts, timers, DMA, video timing and block dispatch |
| `src/runtime/gte.*`, `gpu.*`, `spu.*`, `mdec.*`, `devices.*` | Geometry unit, original GPU, sound, video decoder, CD-ROM, controllers and memory cards |
| `src/host/console.cpp` | Headless console used for preparation and measurement |
| `src/host/pads.h` | The person's gamepads and keyboard as the console's two controllers, through SDL 3 on every system. It passes the sticks on and the motors back. |
| `src/launcher` | Management launcher: SDL 3 and Dear ImGui. It runs `scripts/library.py` to list content and `scripts/play.py --launcher` to prepare and start it, and never touches the console itself. |
| `scripts/library.py` | Content catalog: firmware, games with all their discs, memory cards and what is prepared. Content kept elsewhere is only listed in `.local/library.txt`. |
| `src/host/window.cpp` | Session with picture, sound and controls, through SDL 3 |
| `src/host/enhanced.*`, `src/host/shaders` | Enhanced picture, through the graphics interface of SDL 3 |
| `src/runtime/precise.h` | Exact vertex positions for the enhanced picture |
| `scripts/package.py` | Packs a build with its own Python and compiler. `tests/package_check.py` then uses it as a new user would, on systems without development tools. |
| `tests/native/control.h` | Independent interpreter used only to check the translator |

## Original and enhanced picture

The original GPU draws every command into its own video memory in both modes. That memory is the only one the game can read, so the mode cannot change what a game does. Widescreen, described below, is the one exception.

In Enhanced, the GPU also reports each command to a follower (`Follower` in `gpu.h`), which answers nothing. `src/host/enhanced.cpp` draws the same shapes, fills, copies and transfers into a larger picture of the whole video memory:

- Textures and palettes are read from a copy of the original video memory. Changed parts are sent before something reads them, and earlier commands still see the older contents.
- Edges are smoothed with 4 samples a pixel, or 2 at 8 times. All drawing goes to the surface with the samples, and each pass leaves their average in the picture, where copies and the screen read it. Changing the option carries the picture over and takes the mask bits from the original memory.
- Pictures that a game writes itself are blended in the same way, inside each area written.
- What is written within 8 frames of the video decoder making a block is a film. When films cover more than a third of the screen and shapes less than a quarter, `film.frag` reads the original memory instead. It joins small steps on the 8 by 8 edges between blocks, and blends the colour kept for every 2 by 2 pixels with its neighbours of the same brightness. Pictures in 24-bit colour are read from there as well. With the television effect, films are shown as they are.
- Textures are blended over 4 by 4 texels with a Catmull-Rom curve, which is exact in the middle of each one. Transparent texels give no colour, and the outline runs where half of the weight is visible. The blend stays inside the part of the texture that the shape uses, because its neighbours are other pictures. Surfaces with several texels in a pixel show their average, taken along the direction in which they are far, up to 8 texels. With smooth edges, the outline inside a texture covers a part of the samples of its pixels.
- The depth buffer holds the console's mask bit. Three of the four blending formulas share one blend state. Subtraction has its own, so textured shapes that subtract are drawn in two parts.
- Interlaced modes draw all lines.
- Colours keep the average brightness of the original's dithering.

The geometry unit rounds positions to whole pixels and drops the depth. `Precise` remembers the exact values under the rounded position, which reaches the GPU unchanged however the game moves it. A polygon whose corners are all found is drawn in perspective. Corners a game calculates by itself stay on whole pixels, with one exception. Games split large surfaces and calculate the point in the middle on the CPU, often out of place. Where three corners are known and the texture is laid out as a parallelogram, so is the surface, and the fourth corner follows from the others. It replaces the game's when it lies within three quarters of the shape's size, and the neighbouring shapes of the same frame use it as well. Some games multiply near vertices before projecting them, which falsifies their depth. The depths of a four-sided shape then come from its outline.

For widescreen (`src/host/wide.h`), the geometry unit moves every projected vertex towards the middle of the screen: to 3/4 of its distance for 16:9, 9/16 for 21:9 and 3/8 for 32:9. The picture then holds more of the scene, and showing it wider gives the shapes their proportions back. Games leave out what is off the screen by the same positions, so most draw the new parts themselves. Positions and overflow flags that the game reads change with it. Nothing else does.

Points 8 pixels apart in video memory remember what was last drawn over them: one colour, flat art, or a scene placed by the geometry unit, with or without room. Room is made while at least 40 % of the shown picture is a scene, until less than 10 % is. A picture is shown wide if it was drawn with room, so menus, films and pictures being changed keep their shape. Whether there was room is noted when a corner is calculated, since many games draw it one picture later. If the new sides stay empty beside a scene in 8 pictures, the scene goes back to 4:3; the next one gets another chance, and after a second failure the game stays there. A 3D thing before a painted view, which shows as flat art over 60 % of the sides, stays 4:3 too. Until then nobody sees the attempt: the middle of a picture made with room is the 4:3 picture, and only that part is shown until eight pictures had full sides. A game that kept them full for 240 frames opens its next scenes at once.

Letters, maps and other flat art over such a scene are found by `src/host/hud.h`: they come after the last scene shape and use one texel per pixel, or stay in place while the view moves. They are held until the picture is complete, then drawn narrower and moved to the nearest side. Pieces as wide as the screen stay.

Large scenery comes in pieces, each with its own position, so a corner that two of them share is calculated twice and comes out a part of a pixel apart. The console rounds that away. In Enhanced the first place of such a corner in a picture counts for all of them, or the background would show through as thin lines. Two points of the same piece are never joined, and a shape never loses its width.

Other gaps are in the models themselves: parts that nearly touch, or a corner in the middle of a neighbour's side. The console hides what is smaller than its pixels. Solid shapes placed by the geometry unit therefore reach 0.3 of a console pixel farther out, with colour and texture going on, also in the pictures in between. Flat art and translucent shapes do not. The console also never draws the right and bottom edges, so some textures end in a row of texels that nobody was meant to see. Where the original picture skips the outermost texels of a triangle, Enhanced leaves them out too.

Scenery is a mosaic of small textures, and a blend that stops at the end of each one leaves a line there. `Enhanced::meet` finds triangles that share a side with another texture and nearly the same colours at both corners. Each then gets the texture and coordinates of its neighbour along that side, and `picture.frag` blends the two over the last texel. Sides with different light, such as the edge of a box, stay sharp.

`--fps 60` and `--fps 120` draw pictures between those of the game (`src/host/motion.h`). A picture ends when the console shows another part of its memory, or when a finished one is copied there. Each shape is then looked for in the picture before:

1. by the points of its model, which the geometry unit was given and which stay the same while a thing or the camera moves;
2. by the order in which the unit got its points, for models that bend;
3. by texture, near to where the things around it came from.

For models that bend, all shapes decide together. A thing has one shift between the orders of the two pictures, so a line of shifts is looked for that fits best from the first shape to the last. Changing the shift costs something, and so does being new or having been hidden. A run of shapes with one shift is only believed when its corners that meet others met them before too.

Points found in both pictures also give the movement of the camera. It tells apart things that look the same, and where shapes that are new to the picture would have been. The camera is what covers most of the screen, not what has most points, because it may follow a car. If few shapes are found, or the view jumps, it was a cut and nothing goes in between.

`Motion::mend` then has the last word. Shapes that touch are one body, and a place where they meet has one way for all of them. A body that would still come apart or be crushed was matched with something else, as when a game changes to another model. It moves in one piece to where its corners lie best on corners of the picture before, and stays where it is if enough of them never moved. `Motion::follow` ties pieces to what they touch when the game cut them itself, because those have no depth and whole places only.

Then no shape may come out stretched, whatever was found, except where the camera explains it. Shapes that kept their form hold places together, and the stretched ones part a body into patches: the largest is right, and the others go as what is around them. The few that resist move in one piece. Loose parts, such as wheels, that would leave what the geometry unit got at the same time and place go with it. `--tears on` counts what still comes apart or is stretched.

A game does not draw what has left the screen, but halfway there it was still visible. `Enhanced::scenery` keeps the shapes near the sides of a picture. Those that are missing in the next one are drawn in the pictures in between, moved as the camera did and among the shapes that were drawn around them. So are those that the game still gives beside the screen, with their own way.

The whole video memory exists once more on the graphics card for each picture in between. They get the same drawing commands with the corners on their way, so textures, masks and effects that read the picture work there too. A game with 30 pictures a second needs one more memory for 60 and three for 120. They may take 2 GB together. Above 8 times they are drawn smaller than the game's own, but never with fewer lines than the screen has, because drawing three more pictures at 16 times left the graphics card behind. The console never sees any of it.

The last steps work on the shown picture only, and only when one of them is on: enlarging with FSR 1 (`upscale.frag`), light around bright places (`bloom.frag`), then sharpness and the values for an HDR screen (`finish.frag`). HDR gives white the level the system asks for, and more only to places brighter than their surroundings. Without any of them the picture goes to the window as before.

Effects that read the picture back as a texture use the original resolution. The shaders are written once in GLSL. `scripts/shaders.py` compiles them for Vulkan, Direct3D 12 and Metal into `compiled.h`, which is kept in the repository so that building needs no shader tools.

`tests/native/enhanced.cpp` sends random commands to both and compares the whole video memory. With an odd scale it does so with smoothed textures, in the middle of each texel, and with smooth edges turned on and off between rounds. `tests/native/precise.cpp` checks the corners that are worked out. Films are tested with blocks of known steps, which must go, beside a real edge, which must stay. The last steps are tested with pictures whose result is known, HDR included. `tests/native/motion.cpp` moves a camera through a small world where the right place half of the way is known. `--between <frame>` measures real games: it makes each picture from the one before and the one after, and compares it with the picture the game drew.

## Speed and sound options

`--cpu` scales only the cycles that instructions take. Devices and timers keep the console's time. While the video decoder works, the processor keeps its own speed too, because film players rely on how long each block takes. `--cd` shortens the wait for the next sector, seeks and starts. A sector comes early only for data that the game reads with retries (ReadN), once the one before was acknowledged and taken and the processor is not busy with an interrupt. Music, voices, films and other real-time sectors keep their pace.

`--voices clear` calculates a second mix beside the original one. Each voice goes through a filter of eight samples in place of the console's four, and loud moments bend towards the limit in place of being cut. Echo, envelopes and everything a game can read come from the original mix.

`--vrr on` presents without waiting for the screen, after a short delay that evens the time between pictures.

## Portability

Only two places depend on the operating system: loading a module in `src/host/session.cpp` and SDL in `src/host/window.cpp`. Generated C++ has no processor-specific code. It assumes a little-endian host, which covers x64 and ARM64.

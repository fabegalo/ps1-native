// Enhanced picture: draws the game's commands again on the graphics card, at a higher resolution and in 24-bit colour.
// The original GPU keeps running and owns video memory, so the game sees the same console in both modes.
// Either picture can be shown as an old television would: the signal of a cable, the lines, the coloured stripes and the glass of a tube.
#pragma once
#include "gpu.h"
#include "hud.h"
#include "motion.h"
#include "wide.h"
#include <SDL3/SDL.h>
#include <memory>
#include <string>
#include <vector>

enum class Tv { Off, Composite, Rgb };                                 // the cable between the console and the television

class Enhanced final : public Follower {
public:
  static std::unique_ptr<Enhanced> create(Gpu&, SDL_Window*, u32 scale, const std::string& driver, std::string& error);   // scale 0 only shows the original picture
  ~Enhanced() override;
  void triangle(const Draw&, const Vertex (&)[3]) override;
  void quad(const Draw&, const Vertex (&)[4]) override;
  void fill(u32 x, u32 y, u32 w, u32 h, u32 color) override;
  void copy(u32 sx, u32 sy, u32 dx, u32 dy, u32 w, u32 h, u32 mask) override;
  void written(u32 x, u32 y, u32 w, u32 h, u32 mask) override;

  bool blend = true;                                                 // textures blend their texels instead of showing them as blocks
  bool dither = false;                                               // the pattern of dots with which the console hides its few colours
  float sharp = 0, bloom = 0;                                        // from 0 to 1
  bool upscale = true;                                               // a picture drawn smaller than the screen grows along its edges (FSR)
  bool output(bool hdr);                              // false when it was asked for and the screen does not have it on
  bool edges(bool smooth);                                           // the outlines of polygons are blended with what is behind them; can change at any time
  u32 size() const { return scale; }                                 // may be less than asked for when the card has no room
  bool smoothEdges() const { return samples > 1; }
  const u64* decoded = nullptr;                                      // counts the blocks of the video decoder; what is written while it works is a film
  Wide wide;                                                         // pictures wider than 4:3
  Hud hud; bool letters = true;                                      // flat art over a wide scene keeps its proportions
  Precise exact;                                                     // connect the geometry unit to it for steady shapes and straight textures
  Motion motion;                                                     // pictures between those of the game
  void smoothness(u32 rate);                                         // pictures wanted for each one of the console's screen: 1 for 60 a second, 2 for 120; 0 shows the game's own only
  bool again(bool original, Tv);                                     // the next picture in between, when half of the time to the next present() is over; false when there is none
  u32 shownLast() const { return last; }                               // which of them went to the screen
  void look(u32 at) { looking = at; }                                // for captures: 0 the game's own picture, or one of those in between
  u32 between() const { return u32(worlds.size()); }
  bool present(bool original, Tv);                                  // draws the recorded commands and shows the displayed area; original shows the Fidelity picture
  bool capture(Frame&, const Gpu::Display& area, u32 width, u32 height, bool original, Tv = Tv::Off, std::vector<float>* light = nullptr);   // the same for any area, into memory; light: as for an HDR screen, four values a pixel
  std::string describe() const;
  u64 drawn = 0, steps = 0, batches = 0, uploaded = 0;

private:
  struct Side { float away = 2, u = 0, v = 0; };                      // texels from a side of the triangle, and the place in the picture beside it
  struct Point { float x, y, w, r, g, b, u, v; u32 how[4]; Side side[3]{}; u32 beside[6]{}; };
  struct Upload { u32 offset, x, y, w, h; };
  struct Area { u32 x, y, w, h; };
  struct World { SDL_GPUTexture *picture = nullptr, *mask = nullptr, *finer = nullptr; bool born = false; };   // a picture in between: all of video memory with the shapes on their way; born: it still has to start from the game's own
  struct Batch { u32 pipeline; SDL_Rect clip; u32 first, count; bool made = false; };   // made: only in the pictures in between
  struct Step { u32 uploads, copies, batches; };                     // where each list of the step ends; uploads and copies come before the drawing
  enum : u32 { Checked = 1, Subtract = 2, MaskOnly = 4, Pipelines = 5 };
  using Tiles = u64[32];                                             // 16x16 pixel tiles of video memory

  Gpu& gpu; SDL_Window* window; SDL_GPUDevice* device = nullptr; u32 scale;
  SDL_GPUGraphicsPipeline* pipelines[Pipelines]{}; SDL_GPUGraphicsPipeline *toWindow = nullptr, *toMemory = nullptr, *tubeToWindow = nullptr, *tubeToMemory = nullptr, *sending = nullptr, *receiving = nullptr, *glowing = nullptr, *filming = nullptr;
  SDL_GPUGraphicsPipeline *toStage = nullptr, *tubeToStage = nullptr, *growing = nullptr, *blooming = nullptr, *finishToWindow = nullptr, *finishToMemory = nullptr, *finishToLight = nullptr;   // the last steps
  SDL_GPUShader *corner = nullptr, *screenPixel = nullptr, *tubePixel = nullptr, *finishPixel = nullptr; SDL_GPUTexture *stage = nullptr, *small = nullptr, *halo[2] = {}; u32 stageW = 0, stageH = 0; float white = 0, headroom = 1;
  SDL_GPUTexture *memory = nullptr, *picture = nullptr, *mask = nullptr, *before = nullptr; SDL_GPUSampler *nearest = nullptr, *smooth = nullptr;
  SDL_GPUShader *drawPoint = nullptr, *drawPixel = nullptr; SDL_GPUTexture* finer = nullptr; u32 samples = 1;   // with smooth edges the drawing goes to finer, which keeps several samples a pixel, and picture gets their average
  SDL_GPUTexture *signal = nullptr, *light = nullptr, *glow = nullptr, *frame = nullptr; u32 shown = 0;      // the television
  SDL_GPUBuffer* points = nullptr; SDL_GPUTransferBuffer *pointsOut = nullptr, *pixelsOut = nullptr; u32 pointsSize = 0, pointsOutSize = 0, pixelsOutSize = 0;
  std::vector<Point> list; std::vector<u16> pixels; std::vector<Upload> uploads; std::vector<Area> copies; std::vector<Batch> batch; std::vector<Step> step;
  std::vector<World> worlds; std::vector<Point> past; u32 pastFirst = 0; std::vector<u32> chain, heads; u32 looking = 0, last = 0, idle = 0;
  u32 lean = 0; SDL_GPUTexture* leanBefore = nullptr;                // the size of the pictures in between, and what before is for them when it is another one
  Tiles dirty, sampled{}, painted{};
  Tiles shapes{}, film{}; s32 gridX = 0, gridY = 0; u64 lastDecoded = 0; u32 decodedAt = ~0u - 100;   // tiles with shapes, tiles of a film and where its blocks start
  u32 number = 0x00800000; bool fresh = true, alone = false, letter = false, held = false; enum class Form : u8 { None, Made, Plain } form = Form::None;   // how the first sure 3D shape of the picture was calculated: with room for a wide one, or without
  bool padded = true;                                                // Direct3D copies aligned rows without a detour; SDL ignores pixels_per_row on Metal and needs them packed

  Enhanced(Gpu& g, SDL_Window* w, u32 s) : gpu(g), window(w), scale(s) { for (u64& t : dirty) t = ~u64(0); }
  bool start(const std::string& driver, std::string& error);
  bool targets(u32 count);
  SDL_GPUTexture* surface(SDL_GPUTextureFormat, SDL_GPUTextureUsageFlags, u32 count, u32 scale); u32 fitting() const;
  void release(World&);
  void grow();
  SDL_GPUGraphicsPipeline* screenPipeline(SDL_GPUShader* fragment, SDL_GPUTextureFormat);
  bool windowPipelines();
  void newStep();
  u32 rowLength(u32 w) const { return padded ? (w + 127) & ~127u : w; }
  void sample(u32 x, u32 y, u32 w, u32 h);
  void sampleTexture(const Draw&, u32 u0, u32 v0, u32 u1, u32 v1);
  enum class Still { No, Picture, Film };
  Still kindOf(const Gpu::Display&) const;
  void gather(bool over);
  bool touch(const SDL_Rect& box);
  void settled(u32 x, u32 y, u32 w, u32 h, bool isFilm);
  void add(u32 pipeline, const SDL_Rect& clip, const Point* p, u32 count);
  void emit(const Draw&, const Vertex* corners, u32 many, Point* p, u32 count, u32 limits, u32 filter);
  void whole(u32 flags, u32 x, u32 y, u32 w, u32 h, u32 sx, u32 sy, u32 bits, u32 color, u32 pipeline = 0);
  static constexpr float Reach = 0.3f;                                 // how far solid 3D shapes reach out, in pixels of the console
  static void grow(Point* corners);
  void meet();
  void scenery();
  bool run(SDL_GPUCommandBuffer*);
  void screen(SDL_GPUCommandBuffer*, SDL_GPUTexture*, bool toScreen, const Gpu::Display& d, u32 w, u32 h, bool original, Tv, bool asLight = false);
  void prepare(const Gpu::Display&, bool original);
};

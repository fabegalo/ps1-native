// Enhanced picture: draws the game's commands again on the graphics card, at a higher resolution and in 24-bit colour.
// The original GPU keeps running and owns video memory, so the game sees the same console in both modes.
// Either picture can be shown as an old television would: the signal of a cable, the lines, the coloured stripes and the glass of a tube.
#pragma once
#include "gpu.h"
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
  Precise exact;                                                     // connect the geometry unit to it for steady shapes and straight textures
  bool present(bool original, Tv);                                  // draws the recorded commands and shows the displayed area; original shows the Fidelity picture
  bool capture(Frame&, const Gpu::Display& area, u32 width, u32 height, bool original, Tv = Tv::Off);   // the same for any area, into memory
  std::string describe() const;
  u64 drawn = 0, steps = 0, batches = 0, uploaded = 0;

private:
  struct Point { float x, y, w, r, g, b, u, v; u32 how[4]; };
  struct Upload { u32 offset, x, y, w, h; };
  struct Area { u32 x, y, w, h; };
  struct Batch { u32 pipeline; SDL_Rect clip; u32 first, count; };
  struct Step { u32 uploads, copies, batches; };                     // where each list of the step ends; uploads and copies come before the drawing
  enum : u32 { Checked = 1, Subtract = 2, MaskOnly = 4, Pipelines = 5 };
  using Tiles = u64[32];                                             // 16x16 pixel tiles of video memory

  Gpu& gpu; SDL_Window* window; SDL_GPUDevice* device = nullptr; u32 scale;
  SDL_GPUGraphicsPipeline* pipelines[Pipelines]{}; SDL_GPUGraphicsPipeline *toWindow = nullptr, *toMemory = nullptr, *tubeToWindow = nullptr, *tubeToMemory = nullptr, *sending = nullptr, *receiving = nullptr, *glowing = nullptr;
  SDL_GPUTexture *memory = nullptr, *picture = nullptr, *mask = nullptr, *before = nullptr; SDL_GPUSampler *nearest = nullptr, *smooth = nullptr;
  SDL_GPUTexture *signal = nullptr, *light = nullptr, *glow = nullptr; u32 shown = 0;      // the television
  SDL_GPUBuffer* points = nullptr; SDL_GPUTransferBuffer *pointsOut = nullptr, *pixelsOut = nullptr; u32 pointsSize = 0, pointsOutSize = 0, pixelsOutSize = 0;
  std::vector<Point> list; std::vector<u16> pixels; std::vector<Upload> uploads; std::vector<Area> copies; std::vector<Batch> batch; std::vector<Step> step;
  Tiles dirty, sampled{}, painted{}; u32 number = 0x00800000; bool fresh = true;
  bool padded = true;                                                // Direct3D copies aligned rows without a detour; SDL ignores pixels_per_row on Metal and needs them packed

  Enhanced(Gpu& g, SDL_Window* w, u32 s) : gpu(g), window(w), scale(s) { for (u64& t : dirty) t = ~u64(0); }
  bool start(const std::string& driver, std::string& error);
  void newStep();
  u32 rowLength(u32 w) const { return padded ? (w + 127) & ~127u : w; }
  void sample(u32 x, u32 y, u32 w, u32 h);
  void sampleTexture(const Draw&, u32 u0, u32 v0, u32 u1, u32 v1);
  bool touch(const SDL_Rect& box);
  void add(u32 pipeline, const SDL_Rect& clip, const Point* p, u32 count);
  void emit(const Draw&, Point* p, u32 count, u32 limits, u32 filter);
  void whole(u32 flags, u32 x, u32 y, u32 w, u32 h, u32 sx, u32 sy, u32 bits, u32 color, u32 pipeline = 0);
  bool run(SDL_GPUCommandBuffer*);
  void screen(SDL_GPUCommandBuffer*, SDL_GPUTexture*, bool toScreen, const Gpu::Display& d, u32 w, u32 h, bool original, Tv);
  void prepare(const Gpu::Display&, bool original);
};

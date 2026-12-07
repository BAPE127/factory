// Scene + HUD renderer. Reads (never mutates) the simulation; all animation is derived from
// sim tick (belts/machines) or wall-clock dt (particles, camera, cursor pulse).
#pragma once
#include <SDL.h>
#include <unordered_map>
#include <vector>
#include "game/art.h"
#include "sim/world.h"

namespace ff {

constexpr int TILE_PX = 32;
constexpr int SCREEN_W = 1280, SCREEN_H = 720;

struct View {
  int curX = 0, curY = 0;
  int sel = 0, rot = 0;
  float zoom = 1.0f;
  float fps = 0;
  bool snapCamera = false;
};

struct Hotbar { EntityKind kind; const char* name; };
extern const Hotbar kHotbar[];
extern const int kHotbarCount;
bool canPlace(const World& w, EntityKind k, int x, int y);

class Renderer {
 public:
  explicit Renderer(SDL_Renderer* rd);
  ~Renderer();
  void frame(const World& w, const View& v, double dt);
 private:
  struct Chunk { SDL_Texture* tex = nullptr; uint64_t used = 0; };
  struct Particle { float x, y, vx, vy, age, life, size; };

  SDL_Renderer* rd_;
  Art art_;
  std::unordered_map<int, Chunk> chunks_;
  std::vector<Particle> parts_;
  SDL_Texture* mini_ = nullptr;
  std::vector<uint32_t> miniPx_;
  uint64_t frameNo_ = 0;
  float camX_ = 0, camY_ = 0;
  double time_ = 0;
  uint32_t rng_ = 12345;

  void bakeChunk(const World& w, int cx, int cy, Chunk& c);
  void drawTerrain(const World& w, int x0, int y0, int x1, int y1, int camX, int camY);
  void drawBelts(const World& w, int x0, int y0, int x1, int y1, int camX, int camY);
  void drawEntity(const World& w, const Entity& e, int ox, int oy, float alpha, bool ghost);
  void drawProps(const World& w, int x0, int y0, int x1, int y1, int camX, int camY, const View& v);
  void updateParticles(double dt, const World& w, int x0, int y0, int x1, int y1, int camX, int camY);
  void drawHud(const World& w, const View& v, int camX, int camY);
  void drawMinimap(const World& w, const View& v, int camX, int camY, int x, int y);
  void drawInspect(const World& w, const View& v, int x, int y, int ww, int hh);

  // text / UI primitives
  void text(int x, int y, const char* s, int scale, SDL_Color c, bool shadow = true);
  int textW(const char* s, int scale) const;
  void panel(int x, int y, int w, int h);
  void fill(int x, int y, int w, int h, SDL_Color c);
  void blit(SDL_Texture* t, int x, int y, double angle = 0, SDL_RendererFlip f = SDL_FLIP_NONE);
  float rnd() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return (rng_ & 0xFFFFFF) / 16777216.0f; }
};

}  // namespace ff

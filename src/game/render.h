// Scene + HUD renderer. Reads (never mutates) the simulation; all animation is derived from
// sim tick (belts/machines) or wall-clock dt (particles, camera, cursor pulse).
#pragma once
#include <string>
#include <vector>
#include <SDL.h>
#include <unordered_map>
#include <vector>
#include "game/art.h"
#include "sim/world.h"

namespace ff {

constexpr int TILE_PX = 32;
constexpr int SCREEN_W = 1280, SCREEN_H = 720;

int researchMove(int sel, int ddx, int ddy);   // tech tree cursor navigation (render_research.cpp)
enum UiMode { UI_NONE = 0, UI_INVENTORY, UI_CRAFT, UI_MAP, UI_RESEARCH, UI_VICTORY };
enum CamMode { CAM_FOLLOW = 0, CAM_FREE };

struct View {
  int curX = 0, curY = 0;            // build/interact cursor tile
  int sel = 0, rot = 0;              // hotbar slot, build rotation
  float zoom = 1.0f;
  float fps = 0;
  bool snapCamera = false;
  float camTX = 0, camTY = 0;        // camera target (world px, view centre)
  int camMode = CAM_FOLLOW;
  int ui = UI_NONE;                  // open overlay
  int techSel = 0;                   // research screen cursor (tech index)
  int mapX = 0, mapY = 0;            // full-screen map cursor (tile)
  int uiSel = 0;                     // selection index inside the overlay
  bool noHud = false;                // title screen: scenery only
};

struct Hotbar { EntityKind kind; };   // display name comes from proto(kind).label
extern const Hotbar kHotbar[];
extern const int kHotbarCount;
extern const int kHotbarPage;   // slots shown at once; L1/R1 move through all and the page follows

// A press of A on this tile interacts (open / fuel / cycle) rather than builds. Bare rails are a build surface for cars.
inline bool cursorInteracts(const World& w, int x, int y) { const Entity* e = w.entityAt(x, y); return w.carAt(x, y) || (e && e->kind != E_RAIL); }

struct MenuRow { std::string label, value; bool enabled = true; };   // value shown right-aligned (volume etc.)

class Renderer {
 public:
  explicit Renderer(SDL_Renderer* rd);
  ~Renderer();
  void frame(const World& w, const View& v, double dt);
  // Pause / title menu drawn over whatever frame() just rendered. `big` = title-screen styling with the game logo.
  void versionTag(const char* v);   // small version label, bottom right of the title screen
  void menu(const char* heading, const std::vector<MenuRow>& rows, int sel, const std::string& status, bool big);
 private:
  struct Chunk { SDL_Texture* tex = nullptr; uint64_t used = 0; };
  struct Particle { float x, y, vx, vy, age, life, size; };
  struct Spark { float x, y, vx, vy, age, life; uint8_t r, g, b; };
  struct Floater { float x, y, age; char text[40]; SDL_Color col; };

  SDL_Renderer* rd_;
  Art art_;
  std::unordered_map<int, Chunk> chunks_;
  std::vector<Particle> parts_;
  SDL_Texture* mini_ = nullptr, *big_ = nullptr; std::vector<uint32_t> bigPx_;
  float zoomCur_ = 0; float shake_ = 0; int lastDeaths_ = 0; float corpseX_ = 0, corpseY_ = 0; double corpseAge_ = 99; double spawnAge_ = 99;
  std::vector<uint32_t> miniPx_;
  uint64_t frameNo_ = 0;
  float camX_ = 0, camY_ = 0;
  double time_ = 0;
  uint32_t rng_ = 12345;
  std::vector<Spark> sparks_;
  std::vector<Floater> floaters_;
  int prevCount_[I_COUNT] = {};
  bool havePrev_ = false;
  World::PlaceStatus ghostStatus_ = World::PLACE_OK;
  bool ghostOnEntity_ = false;
  int ghostX_ = 0, ghostY_ = 0;

  void bakeChunk(const World& w, int cx, int cy, Chunk& c);
  void drawTerrain(const World& w, int x0, int y0, int x1, int y1, int camX, int camY);
  void beltOverlay(EntityKind k, Dir d, int ug, int sx, int sy, Uint8 alpha);
  void drawBelts(const World& w, int x0, int y0, int x1, int y1, int camX, int camY);
  // sc = art scale (0 = the footprint width, so machines fill their whole footprint; 1 = fit one tile, for icons)
  void drawEntity(const World& w, const Entity& e, int ox, int oy, float alpha, bool ghost, float sc = 0);
  void drawFluidEntity(const World& w, const Entity& e, int ox, int oy, float alpha, bool ghost, float S);
  void drawFluidPorts(const World& w, const Entity& e, int ox, int oy, float alpha, bool ghost, float S);
  void drawCombat(const World& w, int camX, int camY);
  void drawTrains(const World& w, int camX, int camY);
  void drawProps(const World& w, int x0, int y0, int x1, int y1, int camX, int camY, const View& v);
  void updateParticles(double dt, const World& w, int x0, int y0, int x1, int y1, int camX, int camY);
  void drawHud(const World& w, const View& v, int camX, int camY);
  void drawPlayer(const World& w, int camX, int camY);
  void drawMiningFx(const World& w, double dt, int camX, int camY);
  void drawInventory(const World& w, const View& v);
  void drawCraft(const World& w, const View& v);
  void drawToasts(const World& w);
  static uint32_t mapColour(const World& w, int x, int y);
  void drawCorpse(const World& w, int camX, int camY);
  SDL_FRect mapView_{0, 0, 40, 22};
  void drawMap(const World& w, const View& v);
  void drawResearch(const World& w, const View& v);
  void drawResearchHud(const World& w);
  void drawLaunchHud(const World& w);
  void drawVictory(const World& w, const View& v);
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

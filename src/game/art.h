// Procedural pixel-art generator. All artwork is original and created in code at start-up
// (no external assets, no third-party sprites). Textures are built once from software canvases.
#pragma once
#include <SDL.h>
#include "sim/world.h"

namespace ff {

struct Art {
  SDL_Texture* ground[G_COUNT][4] = {};   // water has 4 animation frames, others 4 variants
  SDL_Texture* edge[G_COUNT] = {};        // organic blend strip (N side) for land types
  SDL_Texture* shore = nullptr;           // foam strip (N side) drawn on water next to land
  SDL_Texture* ore[4][3][6] = {};         // [iron,copper,coal,stone][density][variant]
  SDL_Texture* tree[3] = {};
  SDL_Texture* bush = nullptr;
  SDL_Texture* boulder = nullptr;
  SDL_Texture* oil = nullptr;             // crude-oil spot on the ground
  SDL_Texture* flowers[2] = {};
  SDL_Texture* rail[16] = {};             // by neighbour mask (bit d = rail toward Dir d)
  SDL_Texture* nest = nullptr, *crawler[2][4] = {}, *turretBase = nullptr, *turretGun = nullptr, *wall = nullptr, *artilleryBase = nullptr, *artilleryGun = nullptr;   // Phase 7
  SDL_Texture* trainStop = nullptr, *locoCar = nullptr, *wagonCar = nullptr;   // cars are 64x32, facing east
  SDL_Texture* beltStraight[16] = {};     // scroll phase 0..15 (px), flow towards +x
  SDL_Texture* beltCurve[16] = {};        // enters W edge, exits S edge
  SDL_Texture* drillBody = nullptr, *drillHead = nullptr, *drillChute = nullptr;
  SDL_Texture* furnace[4] = {};           // idle, fire0..2
  SDL_Texture* assembler = nullptr, *gear = nullptr, *lab = nullptr, *beacon = nullptr, *silo = nullptr, *siloDoorTex = nullptr, *rocketTex = nullptr;   // lab / beacon: Phase 8
  SDL_Texture* chest = nullptr, *pole = nullptr, *generator = nullptr, *solar = nullptr, *accumulator = nullptr;
  SDL_Texture* inserterBase = nullptr, *inserterArm = nullptr;
  SDL_Texture* itemWorld[I_COUNT] = {};   // 10x10
  SDL_Texture* itemUI[I_COUNT] = {};      // 20x20
  SDL_Texture* player[8][4] = {};         // [facing 0=E,1=SE,2=S..7=NE][walk frame]
  SDL_Texture* smoke = nullptr, *glow = nullptr, *vignette = nullptr, *shadow = nullptr;
  SDL_Texture* font = nullptr;            // 16x4 grid of 6x8 glyphs, ASCII 32..95

  void build(SDL_Renderer* rd);
  void destroy();
};

int texW(SDL_Texture* t);
int texH(SDL_Texture* t);

}  // namespace ff

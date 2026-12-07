// Factory Frontier - SDL2 front end (Phase 1/3 vertical slice).
// Renders the deterministic sim at a fixed 60 Hz tick, independent of frame rate.
// Controls (gamepad): left stick move cursor, A place, B remove, Y cycle building,
// L1/R1 rotate, X fuel/seed-coal cheat for testing, Start quit.
// Keyboard fallback: arrows, Z place, X remove, C cycle, R rotate, Esc quit.
#include <SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "sim/world.h"

using namespace ff;

static const int TILE = 32;
static const int SCREEN_W = 1280, SCREEN_H = 720;

static void rect(SDL_Renderer* r, int x, int y, int w, int h, Uint8 R, Uint8 G, Uint8 B) {
  SDL_SetRenderDrawColor(r, R, G, B, 255);
  SDL_Rect q{x, y, w, h};
  SDL_RenderFillRect(r, &q);
}

static void itemColor(ItemId it, Uint8& r, Uint8& g, Uint8& b) {
  switch (it) {
    case I_IRON_ORE: r = 120; g = 130; b = 160; break;
    case I_COPPER_ORE: r = 200; g = 120; b = 70; break;
    case I_COAL: r = 30; g = 30; b = 30; break;
    case I_STONE: r = 160; g = 150; b = 120; break;
    case I_IRON_PLATE: r = 190; g = 200; b = 220; break;
    case I_COPPER_PLATE: r = 230; g = 150; b = 100; break;
    default: r = 255; g = 255; b = 255;
  }
}

static void drawWorld(SDL_Renderer* rd, const World& w, int camX, int camY) {
  int x0 = std::max(0, camX / TILE), y0 = std::max(0, camY / TILE);
  int x1 = std::min(w.width() - 1, (camX + SCREEN_W) / TILE), y1 = std::min(w.height() - 1, (camY + SCREEN_H) / TILE);
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      int sx = x * TILE - camX, sy = y * TILE - camY;
      const Tile& t = w.tile(x, y);
      rect(rd, sx, sy, TILE, TILE, 54 + ((x + y) & 1) * 4, 92, 52);
      if (t.ore != I_NONE) { Uint8 r, g, b; itemColor(t.ore, r, g, b); rect(rd, sx + 6, sy + 6, TILE - 12, TILE - 12, r, g, b); }
    }
  for (const Entity& e : w.entities()) {
    if (!e.alive || e.x < x0 || e.x > x1 || e.y < y0 || e.y > y1) continue;
    int sx = e.x * TILE - camX, sy = e.y * TILE - camY;
    switch (e.kind) {
      case E_BELT: {
        rect(rd, sx, sy, TILE, TILE, 70, 70, 76);
        // direction chevron
        int cx = sx + TILE / 2 + dx(e.dir) * 8, cy = sy + TILE / 2 + dy(e.dir) * 8;
        rect(rd, cx - 2, cy - 2, 4, 4, 220, 200, 60);
        for (int i = 0; i < e.beltN; i++) {
          float f = e.belt[i].pos / (float)BELT_LEN;
          int ix = sx + (int)((dx(e.dir) > 0 ? f : dx(e.dir) < 0 ? 1 - f : 0.5f) * TILE);
          int iy = sy + (int)((dy(e.dir) > 0 ? f : dy(e.dir) < 0 ? 1 - f : 0.5f) * TILE);
          Uint8 r, g, b; itemColor(e.belt[i].item, r, g, b); rect(rd, ix - 3, iy - 3, 6, 6, r, g, b);
        }
      } break;
      case E_BURNER_DRILL: rect(rd, sx + 2, sy + 2, TILE - 4, TILE - 4, e.working ? 200 : 110, 90, 40); break;
      case E_FURNACE: rect(rd, sx + 1, sy + 1, TILE - 2, TILE - 2, e.working ? 230 : 120, e.working ? 110 : 90, 60); break;
      case E_ASSEMBLER: rect(rd, sx + 1, sy + 1, TILE - 2, TILE - 2, 60, e.working ? 190 : 110, 200); break;
      case E_CHEST: rect(rd, sx + 4, sy + 4, TILE - 8, TILE - 8, 140, 100, 50); break;
      case E_INSERTER: {
        rect(rd, sx + 10, sy + 10, 12, 12, 220, 180, 40);
        if (e.hand != I_NONE) { Uint8 r, g, b; itemColor(e.hand, r, g, b); rect(rd, sx + 13, sy + 13, 6, 6, r, g, b); }
      } break;
      default: break;
    }
  }
}

int main(int argc, char** argv) {
  bool demo = false; const char* shotPath = nullptr;
  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--demo")) demo = true;
    else if (!std::strcmp(argv[i], "--shot") && i + 1 < argc) { shotPath = argv[++i]; demo = true; }
  }
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
    std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
    return 1;
  }
  SDL_Window* win = SDL_CreateWindow("Factory Frontier", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                     SCREEN_W, SCREEN_H, SDL_WINDOW_SHOWN);
  if (!win) { std::fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
  // Software renderer is the compatibility baseline; do not assume GL/GLES.
  SDL_Renderer* rd = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
  if (!rd) rd = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
  if (!rd) { std::fprintf(stderr, "renderer: %s\n", SDL_GetError()); return 1; }

  SDL_GameController* pad = nullptr;
  for (int i = 0; i < SDL_NumJoysticks(); i++)
    if (SDL_IsGameController(i)) { pad = SDL_GameControllerOpen(i); break; }

  World world(128, 128, 1234);
  // Demo ore patches so the slice is playable before procedural generation lands.
  for (int y = 10; y < 16; y++) for (int x = 10; x < 16; x++) { world.tile(x, y).ore = I_IRON_ORE; world.tile(x, y).oreAmount = 500; }
  for (int y = 10; y < 14; y++) for (int x = 20; x < 24; x++) { world.tile(x, y).ore = I_COAL; world.tile(x, y).oreAmount = 500; }

  if (demo) {  // pre-built mining -> smelting line so the slice shows something
    for (int y = 12; y <= 13; y++) {
      int d = world.place(E_BURNER_DRILL, 12, y, D_E); world.entities()[d].inv[0] = {I_COAL, 5};
      world.place(E_BELT, 13, y, D_E); world.place(E_BELT, 14, y, D_E);
      world.place(E_INSERTER, 15, y, D_E);
      int f = world.place(E_FURNACE, 16, y, D_E); world.entities()[f].inv[2] = {I_COAL, 5};
      world.place(E_INSERTER, 17, y, D_E); world.place(E_CHEST, 18, y, D_E);
    }
  }
  int frames = 0;
  int curX = 12, curY = 12, sel = 0, rot = 0;
  const EntityKind kinds[] = {E_BURNER_DRILL, E_BELT, E_INSERTER, E_FURNACE, E_CHEST, E_ASSEMBLER};
  const int nKinds = 6;
  bool quit = false;
  Uint64 freq = SDL_GetPerformanceFrequency(), last = SDL_GetPerformanceCounter();
  double acc = 0; int moveCool = 0;
  const double dt = 1.0 / TICKS_PER_SEC;

  auto doPlace = [&] { world.place(kinds[sel], curX, curY, (Dir)rot); };
  auto doRemove = [&] { world.remove(curX, curY); };
  auto doFuel = [&] {
    Entity* e = world.entityAt(curX, curY);
    if (!e) return;
    if (e->kind == E_BURNER_DRILL) World::insertInto(*e, I_COAL, 5);
    if (e->kind == E_FURNACE) { e->inv[2] = {I_COAL, 5}; }
    if (e->kind == E_ASSEMBLER) e->recipe = recipeByName("iron-gear");
  };

  while (!quit) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) quit = true;
      if (ev.type == SDL_KEYDOWN) {
        switch (ev.key.keysym.sym) {
          case SDLK_ESCAPE: quit = true; break;
          case SDLK_LEFT: curX--; break; case SDLK_RIGHT: curX++; break;
          case SDLK_UP: curY--; break; case SDLK_DOWN: curY++; break;
          case SDLK_z: doPlace(); break; case SDLK_x: doRemove(); break;
          case SDLK_c: sel = (sel + 1) % nKinds; break; case SDLK_r: rot = (rot + 1) & 3; break;
          case SDLK_f: doFuel(); break;
        }
      }
      if (ev.type == SDL_CONTROLLERBUTTONDOWN) {
        switch (ev.cbutton.button) {
          case SDL_CONTROLLER_BUTTON_A: doPlace(); break;
          case SDL_CONTROLLER_BUTTON_B: doRemove(); break;
          case SDL_CONTROLLER_BUTTON_Y: sel = (sel + 1) % nKinds; break;
          case SDL_CONTROLLER_BUTTON_X: doFuel(); break;
          case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: rot = (rot + 3) & 3; break;
          case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: rot = (rot + 1) & 3; break;
          case SDL_CONTROLLER_BUTTON_DPAD_LEFT: curX--; break; case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: curX++; break;
          case SDL_CONTROLLER_BUTTON_DPAD_UP: curY--; break; case SDL_CONTROLLER_BUTTON_DPAD_DOWN: curY++; break;
          case SDL_CONTROLLER_BUTTON_START: quit = true; break;
        }
      }
    }
    if (pad && moveCool-- <= 0) {
      int ax = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX), ay = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
      if (std::abs(ax) > 12000) { curX += ax > 0 ? 1 : -1; moveCool = 6; }
      if (std::abs(ay) > 12000) { curY += ay > 0 ? 1 : -1; moveCool = 6; }
    }
    curX = std::clamp(curX, 0, world.width() - 1); curY = std::clamp(curY, 0, world.height() - 1);

    // Fixed-step simulation, decoupled from render rate; clamp to avoid spiral of death.
    Uint64 now = SDL_GetPerformanceCounter();
    acc += (double)(now - last) / freq; last = now;
    if (acc > 0.25) acc = 0.25;
    while (acc >= dt) { world.step(); acc -= dt; }

    int camX = curX * TILE - SCREEN_W / 2, camY = curY * TILE - SCREEN_H / 2;
    camX = std::clamp(camX, 0, std::max(0, world.width() * TILE - SCREEN_W));
    camY = std::clamp(camY, 0, std::max(0, world.height() * TILE - SCREEN_H));
    rect(rd, 0, 0, SCREEN_W, SCREEN_H, 20, 24, 20);
    drawWorld(rd, world, camX, camY);
    // cursor + ghost
    int sx = curX * TILE - camX, sy = curY * TILE - camY;
    SDL_SetRenderDrawColor(rd, 255, 255, 255, 255);
    SDL_Rect c{sx, sy, TILE, TILE}; SDL_RenderDrawRect(rd, &c);
    rect(rd, sx + TILE / 2 + dx((Dir)rot) * 12 - 2, sy + TILE / 2 + dy((Dir)rot) * 12 - 2, 4, 4, 255, 60, 60);
    // HUD: selected building swatch
    rect(rd, 8, 8, 40 + sel * 0, 24, 30, 30, 36);
    rect(rd, 12, 12, 16, 16, 60 + sel * 30, 120, 220 - sel * 25);
    if (shotPath && ++frames == 1200) {  // ~20 s of sim time, then capture and exit
      SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormat(0, SCREEN_W, SCREEN_H, 32, SDL_PIXELFORMAT_ARGB8888);
      SDL_RenderReadPixels(rd, nullptr, SDL_PIXELFORMAT_ARGB8888, sf->pixels, sf->pitch);
      SDL_SaveBMP(sf, shotPath); SDL_FreeSurface(sf); quit = true;
    }
    SDL_RenderPresent(rd);
    SDL_Delay(1);
  }
  if (pad) SDL_GameControllerClose(pad);
  SDL_DestroyRenderer(rd); SDL_DestroyWindow(win); SDL_Quit();
  return 0;
}

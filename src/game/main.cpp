// Factory Frontier - SDL2 front end (vertical slice).
// The simulation advances in fixed 60 Hz ticks, independent of render frame rate.
// Gamepad: left stick/D-pad move cursor, A place, B remove, Y next building, L1/R1 rotate,
// X fuel/recipe, Select zoom, Start quit.  Keyboard: arrows, Z place, X remove, C next,
// 1-6 select, Q/E rotate, F fuel, Tab zoom, Esc quit.
#include <SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "game/render.h"
#include "sim/world.h"

using namespace ff;

static void buildDemo(World& world, int icx, int icy) {
  // Two mining -> smelting lines on the iron patch next to the spawn point.
  int x0 = icx - 14;
  for (int row = 0; row < 3; row++) {
    int y = icy - 7 + row * 2;
    int d = world.place(E_BURNER_DRILL, x0, y, D_E);
    if (d >= 0) world.entities()[d].inv[0] = {I_COAL, 10};
    world.place(E_BELT, x0 + 1, y, D_E); world.place(E_BELT, x0 + 2, y, D_E);
    world.place(E_INSERTER, x0 + 3, y, D_E);
    int f = world.place(E_FURNACE, x0 + 4, y, D_E);
    if (f >= 0) world.entities()[f].inv[2] = {I_COAL, 20};
    world.place(E_INSERTER, x0 + 5, y, D_E);
    world.place(E_BELT, x0 + 6, y, D_E); world.place(E_BELT, x0 + 7, y, D_S);
    world.place(E_BELT, x0 + 7, y + 1, D_S);
  }
  // collector belt running south into a chest
  for (int y = icy - 5; y < icy + 3; y++) world.place(E_BELT, x0 + 7, y, D_S);
  world.place(E_CHEST, x0 + 7, icy + 3, D_S);
  // assembler cell: chest -> inserter -> assembler (iron gears) -> inserter -> chest
  {
    int y = icy + 6, ax = x0 + 2;
    int c0 = world.place(E_CHEST, ax, y, D_E); if (c0 >= 0) world.entities()[c0].inv[0] = {I_IRON_PLATE, 80};
    world.place(E_INSERTER, ax + 1, y, D_E);
    int a = world.place(E_ASSEMBLER, ax + 2, y, D_E); if (a >= 0) world.entities()[a].recipe = recipeByName("iron-gear");
    world.place(E_INSERTER, ax + 3, y, D_E);
    world.place(E_CHEST, ax + 4, y, D_E);
  }
  // a belt that turns a corner, for show
  for (int x = x0 + 8; x < x0 + 12; x++) world.place(E_BELT, x, icy - 7, D_E);
}

int main(int argc, char** argv) {
  bool demo = false; const char* shotPath = nullptr; double warm = 0; int atX = -1, atY = -1; float zoom = 1.0f; unsigned long seed = 1337; int shotFrames = 90;
  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--demo")) demo = true;
    else if (!std::strcmp(argv[i], "--shot") && i + 1 < argc) { shotPath = argv[++i]; demo = true; }
    else if (!std::strcmp(argv[i], "--warm") && i + 1 < argc) warm = std::atof(argv[++i]);
    else if (!std::strcmp(argv[i], "--at") && i + 2 < argc) { atX = std::atoi(argv[++i]); atY = std::atoi(argv[++i]); }
    else if (!std::strcmp(argv[i], "--zoom") && i + 1 < argc) zoom = (float)std::atof(argv[++i]);
    else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = std::strtoul(argv[++i], nullptr, 10);
    else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) shotFrames = std::atoi(argv[++i]);
  }
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
    std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
    return 1;
  }
  SDL_Window* win = SDL_CreateWindow("Factory Frontier", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, SCREEN_W, SCREEN_H, SDL_WINDOW_SHOWN);
  if (!win) { std::fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
  // Hardware renderer if available (target textures required), else software baseline.
  SDL_Renderer* rd = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE);
  if (!rd) rd = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
  if (!rd) { std::fprintf(stderr, "renderer: %s\n", SDL_GetError()); return 1; }
  SDL_RendererInfo info; SDL_GetRendererInfo(rd, &info);
  std::fprintf(stderr, "renderer: %s\n", info.name);
  SDL_ShowCursor(SDL_DISABLE);

  SDL_GameController* pad = nullptr;
  for (int i = 0; i < SDL_NumJoysticks(); i++)
    if (SDL_IsGameController(i)) { pad = SDL_GameControllerOpen(i); break; }

  World world(160, 160, seed);
  world.generate();
  const int icx = world.width() / 2, icy = world.height() / 2;
  if (demo) buildDemo(world, icx, icy);
  if (warm > 0) world.run((uint64_t)(warm * TICKS_PER_SEC));

  View view;
  view.curX = atX >= 0 ? atX : icx - 8; view.curY = atY >= 0 ? atY : icy - 3; view.zoom = zoom;
  Renderer renderer(rd);
  bool quit = false;
  Uint64 freq = SDL_GetPerformanceFrequency(), last = SDL_GetPerformanceCounter();
  double acc = 0, fpsAcc = 0; int fpsFrames = 0, moveCool = 0, frames = 0;
  const double dt = 1.0 / TICKS_PER_SEC;

  auto move = [&](int ddx, int ddy) {
    view.curX = std::clamp(view.curX + ddx, 0, world.width() - 1); view.curY = std::clamp(view.curY + ddy, 0, world.height() - 1);
  };
  auto doPlace = [&] {
    EntityKind k = kHotbar[view.sel].kind;
    if (canPlace(world, k, view.curX, view.curY)) world.place(k, view.curX, view.curY, (Dir)view.rot);
  };
  auto doRemove = [&] { world.remove(view.curX, view.curY); };
  auto doFuel = [&] {
    Entity* e = world.entityAt(view.curX, view.curY);
    if (!e) return;
    if (e->kind == E_BURNER_DRILL) World::insertInto(*e, I_COAL, 5);
    if (e->kind == E_FURNACE) e->inv[2] = {I_COAL, (uint16_t)std::min(50, e->inv[2].n + 10)};
    if (e->kind == E_ASSEMBLER) e->recipe = recipeByName(e->recipe && !std::strcmp(e->recipe->name, "iron-gear") ? "copper-cable" : "iron-gear");
  };
  auto rotate = [&](int d) { view.rot = (view.rot + d + 4) & 3; };
  auto zoomToggle = [&] { view.zoom = view.zoom > 0.75f ? 0.5f : 1.0f; };

  while (!quit) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) quit = true;
      if (ev.type == SDL_KEYDOWN) {
        SDL_Keycode k = ev.key.keysym.sym;
        if (k == SDLK_ESCAPE) quit = true;
        else if (k == SDLK_LEFT) move(-1, 0); else if (k == SDLK_RIGHT) move(1, 0);
        else if (k == SDLK_UP) move(0, -1); else if (k == SDLK_DOWN) move(0, 1);
        else if (ev.key.repeat) { if (k == SDLK_z) doPlace(); }
        else if (k == SDLK_z) doPlace(); else if (k == SDLK_x) doRemove();
        else if (k == SDLK_c) view.sel = (view.sel + 1) % kHotbarCount;
        else if (k >= SDLK_1 && k < SDLK_1 + kHotbarCount) view.sel = k - SDLK_1;
        else if (k == SDLK_q) rotate(-1); else if (k == SDLK_e || k == SDLK_r) rotate(1);
        else if (k == SDLK_f) doFuel(); else if (k == SDLK_TAB) zoomToggle();
      }
      if (ev.type == SDL_CONTROLLERBUTTONDOWN) {
        switch (ev.cbutton.button) {
          case SDL_CONTROLLER_BUTTON_A: doPlace(); break;
          case SDL_CONTROLLER_BUTTON_B: doRemove(); break;
          case SDL_CONTROLLER_BUTTON_Y: view.sel = (view.sel + 1) % kHotbarCount; break;
          case SDL_CONTROLLER_BUTTON_X: doFuel(); break;
          case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: rotate(-1); break;
          case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: rotate(1); break;
          case SDL_CONTROLLER_BUTTON_BACK: case SDL_CONTROLLER_BUTTON_RIGHTSTICK: zoomToggle(); break;
          case SDL_CONTROLLER_BUTTON_DPAD_LEFT: move(-1, 0); break; case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: move(1, 0); break;
          case SDL_CONTROLLER_BUTTON_DPAD_UP: move(0, -1); break; case SDL_CONTROLLER_BUTTON_DPAD_DOWN: move(0, 1); break;
          case SDL_CONTROLLER_BUTTON_START: quit = true; break;
          default: break;
        }
      }
    }
    if (pad && moveCool-- <= 0) {
      int ax = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX), ay = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
      if (std::abs(ax) > 12000 || std::abs(ay) > 12000) { move(std::abs(ax) > 12000 ? (ax > 0 ? 1 : -1) : 0, std::abs(ay) > 12000 ? (ay > 0 ? 1 : -1) : 0); moveCool = 5; }
      if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000 && moveCool <= 0) { doPlace(); moveCool = 6; }
    }

    // Fixed-step simulation; clamp the accumulator to avoid a spiral of death on slow frames.
    Uint64 now = SDL_GetPerformanceCounter();
    double frameDt = (double)(now - last) / freq; last = now;
    acc += frameDt; if (acc > 0.25) acc = 0.25;
    while (acc >= dt) { world.step(); acc -= dt; }

    fpsAcc += frameDt; fpsFrames++;
    if (fpsAcc >= 0.5) { view.fps = (float)(fpsFrames / fpsAcc); fpsAcc = 0; fpsFrames = 0; }
    view.snapCamera = frames == 0;
    renderer.frame(world, view, std::min(frameDt, 0.1));
    if (shotPath && ++frames == shotFrames) {
      SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormat(0, SCREEN_W, SCREEN_H, 32, SDL_PIXELFORMAT_ARGB8888);
      SDL_RenderReadPixels(rd, nullptr, SDL_PIXELFORMAT_ARGB8888, sf->pixels, sf->pitch);
      SDL_SaveBMP(sf, shotPath); SDL_FreeSurface(sf); quit = true;
    }
    if (!shotPath) frames = 1;
    SDL_RenderPresent(rd);
    SDL_Delay(1);
  }
  if (pad) SDL_GameControllerClose(pad);
  SDL_DestroyRenderer(rd); SDL_DestroyWindow(win); SDL_Quit();
  return 0;
}

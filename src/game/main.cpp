// Factory Frontier - SDL2 front end (vertical slice).
// The simulation advances in fixed 60 Hz ticks, independent of render frame rate.
//
// Gamepad:  Left stick move engineer | Right stick move build cursor (or pan in free camera)
//   A build / interact   B remove    X hold to mine    Y crafting menu   Select inventory
//   L1/R1 previous/next building   L2 rotate   R2 hold for quick build   L3 camera mode   R3 zoom   Start quit
// Keyboard: WASD move | arrows cursor | Z build/interact | X remove | C hold mine | T craft | I inventory
//   Q/E or 1-6 building | R rotate | V camera mode | Tab zoom | Esc quit
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include "game/render.h"
#include "sim/world.h"

using namespace ff;

static void buildBeltShowcase(World& world, int cx, int cy);
static void buildOilSite(World& world, int fx, int fy);
// Phase 8 demo corner: a small powered research bay (two labs, a beacon and a module-boosted assembler) north-east of the base.
static void clearNests(World& world, int x0, int y0, int x1, int y1);
// Nearest clear patch of dry land: tiles [x-3, x+w-3) x [y-4, y+h-4) free of entities, water, ore and oil (the demo's oil site and ore lines are in the way near the base).
static void findClear(World& world, int cx, int cy, int w, int h, int& bx, int& by) {
  bx = cx; by = cy; int best = 1 << 30;
  for (int y = 8; y < world.height() - h - 8; y += 2) for (int x = 8; x < world.width() - w - 8; x += 2) {
    const int d = (x - cx) * (x - cx) + (y - cy) * (y - cy); if (d >= best) continue;
    bool ok = true;
    for (int j = -4; j < h - 4 && ok; j++) for (int i = -3; i < w - 3 && ok; i++) { const Tile& t = world.tile(x + i, y + j); if (t.ent >= 0 || t.ground == G_WATER || t.ore != I_NONE || t.oil) ok = false; }
    if (ok) { best = d; bx = x; by = y; }
  }
}
static int gSiloX = -1, gSiloY = -1;
// Phase 9 demo corner: a rocket silo with 100 parts and a satellite loaded, five coal generators on their own poles.
static void buildSilo(World& world, int cx, int cy) {
  int bx, by; findClear(world, cx, cy, 16, 16, bx, by);
  clearNests(world, bx - 40, by - 40, bx + 50, by + 50);   // a polluting bay must not sit next to a nest in the demo
  for (int y = by - 3; y <= by + 12; y++) for (int x = bx - 2; x <= bx + 11; x++) { Tile& t = world.tile(x, y); if (t.ent < 0) { t.deco = DECO_NONE; t.ore = I_NONE; t.oreAmount = 0; if (t.ground == G_WATER || t.ground == G_ROCK) t.ground = G_GRASS; } }
  for (int i = 0; i < 5; i++) { int g = world.place(E_GENERATOR, bx, by + i * 2, D_E); if (g >= 0) world.entities()[g].inv[0] = {I_COAL, 50}; }
  for (int py : {by + 1, by + 5, by + 9}) world.place(E_POLE, bx + 2, py, D_E);
  int s = world.place(E_SILO, bx + 4, by + 2, D_E);
  if (s >= 0) { World::insertInto(world.entities()[s], I_ROCKET_PART, ROCKET_PARTS_NEEDED); World::insertInto(world.entities()[s], I_SATELLITE, 1); gSiloX = bx + 6; gSiloY = by + 4; }
}
static void buildLabs(World& world, int cx, int cy) {
  int bx, by; findClear(world, cx, cy, 19, 18, bx, by);
  clearNests(world, bx - 40, by - 40, bx + 50, by + 50);
  for (int y = by - 3; y <= by + 12; y++) for (int x = bx - 2; x <= bx + 14; x++) { Tile& t = world.tile(x, y); if (t.ent < 0) { t.deco = DECO_NONE; t.ore = I_NONE; t.oreAmount = 0; if (t.ground == G_WATER || t.ground == G_ROCK) t.ground = G_GRASS; } }
  int g = world.place(E_GENERATOR, bx, by + 3, D_E); if (g >= 0) world.entities()[g].inv[0] = {I_COAL, 50};
  world.place(E_POLE, bx + 3, by + 1, D_E); world.place(E_POLE, bx + 7, by + 3, D_E);
  for (int lx : {bx + 4, bx + 8}) { int l = world.place(E_LAB, lx, by - 2 + (lx == bx + 4 ? 0 : 0), D_E); if (l >= 0) { world.entities()[l].inv[0] = {I_RED_SCIENCE, 10}; world.entities()[l].inv[1] = {I_GREEN_SCIENCE, 10}; } }
  int b = world.place(E_BEACON, bx + 4, by + 5, D_E);
  if (b >= 0) { World::insertInto(world.entities()[b], I_SPEED_MODULE, 2); }
  int a = world.place(E_ASSEMBLER, bx + 8, by + 5, D_E);
  if (a >= 0) { world.setRecipe(world.entities()[a], recipeByName("iron-gear")); world.entities()[a].inv[0] = {I_IRON_PLATE, 100}; World::insertInto(world.entities()[a], I_PROD_MODULE, 1); World::insertInto(world.entities()[a], I_SPEED_MODULE, 1); }
}

static void clearNests(World& world, int x0, int y0, int x1, int y1);
static void buildSkirmish(World& world, int icx, int icy);
static void buildTrainSite(World& world, int rx0, int ry0);
static void buildDemo(World& world, int icx, int icy) {
  // Three mining -> smelting lines on the iron patch next to the spawn point (2x2 drills and furnaces).
  int x0 = icx - 14;
  for (int row = 0; row < 3; row++) {
    int y = icy - 8 + row * 3;
    for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) {   // demo only: make sure the drill has iron under it
      Tile& t = world.tile(x0 + i, y + j); if (t.ore == I_NONE || t.oreAmount < 500) { t.ore = I_IRON_ORE; t.oreAmount = 3000; }
    }
    int d = world.place(E_BURNER_DRILL, x0, y, D_E);              // covers x0..x0+1, drops on (x0+2, y)
    if (d >= 0) world.entities()[d].inv[0] = {I_COAL, 10};
    world.place(E_BELT, x0 + 2, y, D_E); world.place(E_BELT, x0 + 3, y, D_E);
    world.place(E_INSERTER, x0 + 4, y, D_E);
    int f = world.place(E_FURNACE, x0 + 5, y, D_E);               // covers x0+5..x0+6
    if (f >= 0) world.entities()[f].inv[2] = {I_COAL, 20};
    world.place(E_INSERTER, x0 + 7, y, D_E);
    world.place(E_BELT, x0 + 8, y, D_E);
  }
  for (int y = icy - 8; y < icy + 3; y++) world.place(E_FAST_BELT, x0 + 9, y, D_S);   // fast collector belt (side-loaded onto its west lane)
  world.place(E_CHEST, x0 + 9, icy + 3, D_S);
  buildBeltShowcase(world, icx - 14, icy + 10);
  clearNests(world, icx + 12, icy - 44, icx + 46, icy - 14);   // demo sites must stay buildable whatever world generation did
  buildOilSite(world, icx + 18, icy - 34);
  buildTrainSite(world, icx + 8, icy + 8);
  {  // the real electric grid that runs every inserter and the assembler: two fuelled generators and a pole chain
    for (int r = 0; r < 3; r++) { int y = icy - 8 + r * 3; world.place(E_POLE, x0 + 4, y + 1, D_E); world.place(E_POLE, x0 + 7, y + 1, D_E); }
    world.place(E_POLE, x0 + 10, icy - 7, D_E);
    for (int gy : {icy - 8, icy - 6}) { int g = world.place(E_GENERATOR, x0 + 11, gy, D_E); if (g >= 0) world.entities()[g].inv[0] = {I_COAL, 40}; }
    world.place(E_SOLAR, x0 + 11, icy - 2, D_E); world.place(E_ACCUMULATOR, x0 + 11, icy - 4, D_E);   // pole at (x0+10, icy-7) is too far: tie them in
    world.place(E_POLE, x0 + 10, icy - 3, D_E);
    // electric line: drill -> electric furnace -> inserter -> chest, on a medium pole
    for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) { Tile& t = world.tile(x0 + 15 + i, icy - 8 + j); t.ore = I_IRON_ORE; t.oreAmount = 4000; t.deco = DECO_NONE; }
    world.place(E_ELECTRIC_DRILL, x0 + 15, icy - 8, D_E);
    world.place(E_ELECTRIC_FURNACE, x0 + 18, icy - 8, D_E);
    world.place(E_MEDIUM_POLE, x0 + 17, icy - 5, D_E); world.place(E_POLE, x0 + 21, icy - 6, D_E);
    world.place(E_INSERTER, x0 + 21, icy - 7, D_E); world.place(E_CHEST, x0 + 22, icy - 7, D_E);
    world.place(E_POLE, x0 + 4, icy + 3, D_E); world.place(E_POLE, x0 + 3, icy + 7, D_E);
    world.place(E_POLE, x0 + 7, icy + 7, D_E); world.place(E_POLE, x0 + 2, icy + 9, D_E);
  }
  {  // assembler cell: chest -> inserter -> assembler (iron gears, 3x3) -> inserter -> chest
    int y = icy + 6, ax = x0 + 2;
    int c0 = world.place(E_CHEST, ax, y, D_E); if (c0 >= 0) world.entities()[c0].inv[0] = {I_IRON_PLATE, 80};
    world.place(E_INSERTER, ax + 1, y, D_E);
    int a = world.place(E_ASSEMBLER, ax + 2, y - 1, D_E); if (a >= 0) world.entities()[a].recipe = recipeByName("iron-gear");
    world.place(E_INSERTER, ax + 5, y, D_E);
    world.place(E_CHEST, ax + 6, y, D_E);
  }
}

// Phase 5 showcase, built in the demo only: three pumpjacks on oil spots -> pipes -> refinery (basic oil processing)
// -> petroleum -> chemical plant (plastic from coal + petroleum) -> chest, powered by offshore pump -> boiler -> two
// steam engines. The demo terraforms the site (flat grass, a small pond, three oil spots); a real game finds fields via worldgen.

// A rail loop with a loading station (chests -> inserters -> wagons) on the top edge and an unloading station (wagons
// -> inserters -> chests) on the bottom edge. The train runs clockwise on a timed schedule. Each station has its own generator.
static void buildTrainSite(World& world, int rx0, int ry0) {
  const int W = 30, H = 12, rx1 = rx0 + W, ry1 = ry0 + H;
  for (int y = ry0 - 8; y <= ry1 + 6; y++) for (int x = rx0 - 3; x <= rx1 + 3; x++) {   // demo only: level the site
    if (x < 0 || y < 0 || x >= world.width() || y >= world.height()) continue;
    Tile& t = world.tile(x, y); if (t.ent >= 0) continue;
    t.deco = 0; t.ore = I_NONE; t.oreAmount = 0; t.oil = 0; if (t.ground == G_WATER || t.ground == G_ROCK) t.ground = G_GRASS;
  }
  for (int x = rx0; x <= rx1; x++) { world.place(E_RAIL, x, ry0, D_E); world.place(E_RAIL, x, ry1, D_E); }
  for (int y = ry0 + 1; y < ry1; y++) { world.place(E_RAIL, rx0, y, D_E); world.place(E_RAIL, rx1, y, D_E); }
  const int s1 = rx0 + 20, s2 = rx0 + 6;
  world.remove(s1, ry0); world.remove(s2, ry1);   // a stop replaces the rail tile it sits on
  int a = world.place(E_TRAIN_STOP, s1, ry0, D_E), b = world.place(E_TRAIN_STOP, s2, ry1, D_E);
  if (a >= 0) world.entities()[a].station = 1;
  if (b >= 0) world.entities()[b].station = 2;
  // loading: wagon 1 sits under x = s1-3 and wagon 2 under s1-5 while the locomotive is docked on the stop
  for (int wx : {s1 - 3, s1 - 5}) {
    int c = world.place(E_CHEST, wx, ry0 - 2, D_S); if (c >= 0) world.entities()[c].inv[0] = {I_IRON_PLATE, 100};
    world.place(E_INSERTER, wx, ry0 - 1, D_S);
  }
  world.place(E_POLE, s1 - 4, ry0 - 1, D_E);
  { int g = world.place(E_GENERATOR, s1 - 8, ry0 - 3, D_E); if (g >= 0) world.entities()[g].inv[0] = {I_COAL, 50}; world.place(E_POLE, s1 - 6, ry0 - 2, D_E); }
  // unloading: heading west, the wagons trail to the east of the stop (wagon 1 under s2+3, wagon 2 under s2+5)
  for (int wx : {s2 + 3, s2 + 5}) { world.place(E_INSERTER, wx, ry1 + 1, D_S); world.place(E_CHEST, wx, ry1 + 2, D_S); }
  world.place(E_POLE, s2 + 4, ry1 + 1, D_E);
  { int g = world.place(E_GENERATOR, s2 + 8, ry1 + 2, D_E); if (g >= 0) world.entities()[g].inv[0] = {I_COAL, 50}; world.place(E_POLE, s2 + 7, ry1 + 1, D_E); }
  world.placeCar(E_LOCOMOTIVE, rx0 + 10, ry0, D_E);
  world.placeCar(E_CARGO_WAGON, rx0 + 10, ry0, D_E); world.placeCar(E_CARGO_WAGON, rx0 + 10, ry0, D_E);
  if (!world.trains().empty()) { Train& tr = world.trains().back(); tr.cars[0].inv[0] = {I_COAL, 50}; tr.cars[0].inv[1] = {I_COAL, 50}; world.setTrainMode(tr, TM_TIME); }
}

// Debug scene (--skirmish): a nest to the west of the iron lines, a raiding party already on its way and a turret post that meets it.
static void buildSkirmish(World& world, int icx, int icy) {
  const int nx = icx - 42, ny = icy - 10;
  for (int y = ny - 4; y <= ny + 8; y++) for (int x = nx - 6; x <= nx + 6; x++) { Tile& t = world.tile(x, y); if (t.ent < 0) { t.deco = DECO_NONE; if (t.ground == G_WATER) t.ground = G_GRASS; } }
  int nest = world.place(E_NEST, nx, ny, D_E);
  for (int i = 0; i < 9; i++) {
    Enemy& e = world.spawnEnemy(nx + 2 + (i % 3) * 0.8f, ny + 1 + (i / 3) * 0.8f, i == 4 ? 1 : 0, nest);
    e.state = 1; e.target = world.tile(icx - 14, icy - 8).ent;
  }
  for (int y = icy - 14; y <= icy + 4; y++) if (y % 6 != 0) world.place(E_WALL, icx - 19, y, D_E);
  { int a = world.place(E_ARTILLERY, icx - 9, icy + 8, D_E); if (a >= 0) world.entities()[a].inv[0] = {I_SHELL, 10}; }
  for (int ty : {icy - 11, icy - 5}) { int t = world.place(E_GUN_TURRET, icx - 17, ty, D_E); if (t >= 0) world.entities()[t].inv[0] = {I_AMMO, 20}; }
}

static void clearNests(World& world, int x0, int y0, int x1, int y1) {
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) if (world.inBounds(x, y)) { const Entity* e = world.entityAt(x, y); if (e && e->kind == E_NEST) world.remove(x, y); }
}

static void buildOilSite(World& world, int fx, int fy) {
  for (int y = fy - 9; y <= fy + 17; y++) for (int x = fx - 4; x <= fx + 24; x++) {
    if (!world.inBounds(x, y)) continue;
    Tile& t = world.tile(x, y); t.ground = G_GRASS; t.deco = DECO_NONE; t.ore = I_NONE; t.oreAmount = 0; t.oil = 0;
  }
  for (int y = fy - 6; y <= fy - 4; y++) for (int x = fx + 4; x <= fx + 6; x++) world.tile(x, y).ground = G_WATER;   // pond for the pump
  const int yields[3] = {220, 150, 100};
  for (int k = 0; k < 3; k++) {
    world.tile(fx, fy + k * 5).oil = (uint16_t)yields[k];
    world.place(E_PUMPJACK, fx - 1, fy + k * 5 - 1, D_E);
  }
  for (int y = fy; y <= fy + 10; y++) world.place(E_PIPE, fx + 2, y, D_E);                       // collector column beside the three outlets
  for (int x = fx + 3; x <= fx + 7; x++) world.place(E_PIPE, x, fy + 8, D_E);                    // trunk to the refinery's crude input
  int rf = world.place(E_REFINERY, fx + 8, fy + 8, D_E);
  if (rf >= 0) world.setRecipe(world.entities()[rf], recipeByName("basic-oil-processing"));
  for (int x = fx + 11; x <= fx + 13; x++) world.place(E_PIPE, x, fy + 10, D_E);                 // petroleum gas -> plant
  int cp = world.place(E_CHEM_PLANT, fx + 14, fy + 10, D_E);
  if (cp >= 0) world.setRecipe(world.entities()[cp], recipeByName("plastic-bar"));
  int cc = world.place(E_CHEST, fx + 14, fy + 14, D_E); if (cc >= 0) world.entities()[cc].inv[0] = {I_COAL, 100};
  world.place(E_INSERTER, fx + 14, fy + 13, D_N);
  world.place(E_INSERTER, fx + 16, fy + 13, D_S); world.place(E_CHEST, fx + 16, fy + 14, D_E);
  // power: pump -> boiler -> two engines (1.8 MW boiler, 2 x 0.9 MW engines)
  world.place(E_OFFSHORE_PUMP, fx + 7, fy - 5, D_E);
  world.place(E_PIPE, fx + 8, fy - 5, D_E); world.place(E_PIPE, fx + 9, fy - 5, D_E);
  int bo = world.place(E_BOILER, fx + 9, fy - 4, D_E); if (bo >= 0) world.entities()[bo].inv[0] = {I_COAL, 50};
  world.place(E_PIPE, fx + 11, fy - 4, D_E);
  world.place(E_STEAM_ENGINE, fx + 12, fy - 5, D_E); world.place(E_STEAM_ENGINE, fx + 15, fy - 5, D_E);
  for (auto pr : {std::pair<int, int>{fx + 4, fy + 2}, {fx + 4, fy + 9}, {fx + 9, fy + 7}, {fx + 13, fy + 12}, {fx + 13, fy - 2}, {fx + 9, fy + 1}})
    world.place(E_MEDIUM_POLE, pr.first, pr.second, D_E);
}

static void buildBeltShowcase(World& world, int cx, int cy) {
  // underground hop and a splitter on a short belt run, fed by a chest of plates via inserters
  int y = cy;
  int c = world.place(E_CHEST, cx, y, D_E); if (c >= 0) World::insertInto(world.entities()[c], I_IRON_PLATE, 200);
  world.place(E_LONG_INSERTER, cx + 2, y, D_E);   // reaches over the empty tile onto the underground entrance
  world.place(E_BELT, cx + 3, y - 1, D_E);
  world.place(E_UNDERGROUND, cx + 4, y, D_E); world.place(E_UNDERGROUND, cx + 8, y, D_E);
  world.place(E_BELT, cx + 9, y, D_E);
  world.place(E_SPLITTER, cx + 10, y, D_E);
  for (int x = cx + 11; x < cx + 16; x++) { world.place(E_BELT, x, y, D_E); world.place(E_BELT, x, y + 1, D_E); }
}

static float deadzone(int raw) {
  float v = raw / 32767.0f;
  if (std::fabs(v) < 0.18f) return 0;
  return (v - (v > 0 ? 0.18f : -0.18f)) / 0.82f;
}

int main(int argc, char** argv) {
  bool demo = false; const char* shotPath = nullptr; double warm = 0; float zoom = 1.0f; unsigned long seed = 1337; int shotFrames = 90;
  float optSpawnX = -1, optSpawnY = -1; int optUi = 0, optSel = 0, optUiSel = 0; bool optLaunch = false, optWon = false; int optResearch = -1; int optTechSel = -1; bool optMine = false, optFree = false, optSkirmish = false, optStats = false; float optCurX = 3, optCurY = 0, optWalkX = 0, optWalkY = 0;
  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--demo")) demo = true;
    else if (!std::strcmp(argv[i], "--shot") && i + 1 < argc) { shotPath = argv[++i]; demo = true; }
    else if (!std::strcmp(argv[i], "--warm") && i + 1 < argc) warm = std::atof(argv[++i]);
    else if (!std::strcmp(argv[i], "--zoom") && i + 1 < argc) zoom = (float)std::atof(argv[++i]);
    else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = std::strtoul(argv[++i], nullptr, 10);
    else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) shotFrames = std::atoi(argv[++i]);
    else if (!std::strcmp(argv[i], "--ui") && i + 1 < argc) optUi = std::atoi(argv[++i]);
    else if (!std::strcmp(argv[i], "--spawn") && i + 2 < argc) { optSpawnX = (float)std::atof(argv[++i]); optSpawnY = (float)std::atof(argv[++i]); }
    else if (!std::strcmp(argv[i], "--mine")) optMine = true;
    else if (!std::strcmp(argv[i], "--launch")) optLaunch = true;   // debug: start the demo silo's launch sequence at once
    else if (!std::strcmp(argv[i], "--won")) optWon = true;   // debug: pretend a satellite has already been launched
    else if (!std::strcmp(argv[i], "--research") && i + 1 < argc) optResearch = std::atoi(argv[++i]);   // debug: research on, first N techs done
    else if (!std::strcmp(argv[i], "--techsel") && i + 1 < argc) optTechSel = std::atoi(argv[++i]);   // debug: preselect a tech
    else if (!std::strcmp(argv[i], "--stats")) optStats = true;   // debug: print combat / pollution totals after --warm
    else if (!std::strcmp(argv[i], "--skirmish")) optSkirmish = true;   // debug: a nest and a raiding party next to the demo base
    else if (!std::strcmp(argv[i], "--uisel") && i + 1 < argc) optUiSel = std::atoi(argv[++i]);   // debug: preselect a menu row
    else if (!std::strcmp(argv[i], "--sel") && i + 1 < argc) optSel = std::atoi(argv[++i]);   // debug: preselect a hotbar entry
    else if (!std::strcmp(argv[i], "--free")) optFree = true;
    else if (!std::strcmp(argv[i], "--cursor") && i + 2 < argc) { optCurX = (float)std::atof(argv[++i]); optCurY = (float)std::atof(argv[++i]); }
    else if (!std::strcmp(argv[i], "--walk") && i + 2 < argc) { optWalkX = (float)std::atof(argv[++i]); optWalkY = (float)std::atof(argv[++i]); }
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
  if (demo) { buildDemo(world, icx, icy); world.setPlayerPos(icx - 3.5f, icy - 1.5f); }
  if (demo) buildLabs(world, icx + 10, icy - 30);
  if (demo) buildSilo(world, icx + 30, icy - 10);
  if (demo && optSkirmish) buildSkirmish(world, icx, icy);
  else world.setPlayerPos(icx + 0.5f, icy + 0.5f);
  if (optSpawnX >= 0) world.setPlayerPos(optSpawnX, optSpawnY);
  world.player.giveStarterKit(demo);
  world.researchOn = !demo || optResearch >= 0;                       // a real game starts with the tree locked; demo scenes have everything
  for (int i = 0; i < optResearch && i < (int)techs().size(); i++) world.completeTech(i);
  world.lastTechDone = -1;
  if (demo && world.researchOn) for (int i = 0; i < (int)techs().size(); i++) if (world.techAvailable(i)) { world.startResearch(i); break; }
  if (optLaunch && gSiloX >= 0) world.startLaunch(gSiloX, gSiloY);
  if (warm > 0) world.run((uint64_t)(warm * TICKS_PER_SEC));
  if (optWon) { world.won = true; world.winTick = world.tick(); world.rocketsLaunched = 1; world.satellitesLaunched = 1; }
  if (optStats) std::fprintf(stderr, "stats: kills %llu structures lost %llu crawlers %zu nests destroyed %llu evolution %.3f pollution %.0f\n", (unsigned long long)world.kills, (unsigned long long)world.structuresLost, world.enemies().size(), (unsigned long long)world.nestsDestroyed, world.evolution, world.pollutionTotal());

  if (shotPath && optMine) {  // debug: aim the cursor at the nearest mineable tile (ore or tree) within reach
    float best = 1e9f; int bx = -1, by = -1;
    for (int y = (int)world.player.y - 3; y <= (int)world.player.y + 3; y++)
      for (int x = (int)world.player.x - 3; x <= (int)world.player.x + 3; x++) {
        if (!world.inBounds(x, y)) continue;
        const Tile& t = world.tile(x, y);
        bool ok = t.ent < 0 && ((t.ore != I_NONE && t.oreAmount) || (t.deco >= DECO_TREE_A && t.deco <= DECO_TREE_C) || t.deco == DECO_BOULDER);
        float d = std::hypot(x + 0.5f - world.player.x, y + 0.5f - world.player.y);
        if (ok && d < best && d < MINE_REACH - 0.2f) { best = d; bx = x; by = y; }
      }
    if (bx >= 0) { optCurX = bx + 0.5f - world.player.x; optCurY = by + 0.5f - world.player.y; }
  }
  View view; view.sel = std::clamp(optSel, 0, kHotbarCount - 1);
  view.zoom = zoom; view.ui = optUi; view.uiSel = optUiSel; view.techSel = std::max(0, optTechSel); view.camMode = optFree ? CAM_FREE : CAM_FOLLOW;
  bool victoryShown = false;
  float curOffX = optCurX, curOffY = optCurY;           // cursor offset from the engineer (follow mode)
  float freeX = world.player.x * TILE_PX, freeY = world.player.y * TILE_PX;  // free-camera centre (px)
  if (optFree) { freeX += optCurX * TILE_PX; freeY += optCurY * TILE_PX; }
  auto rendererPtr = std::make_unique<Renderer>(rd);
  Renderer& renderer = *rendererPtr;
  bool quit = false;
  Uint64 freq = SDL_GetPerformanceFrequency(), last = SDL_GetPerformanceCounter();
  double acc = 0, fpsAcc = 0; int fpsFrames = 0, frames = 0, quickCool = 0;
  bool prevL2 = false;
  const double dt = 1.0 / TICKS_PER_SEC;
  const int nRecipes = (int)handRecipes().size();
  static const float kZoom[3] = {1.0f, 0.5f, 2.0f};

  auto clampCursor = [&] {
    float l = std::hypot(curOffX, curOffY), maxL = BUILD_REACH + 0.5f;
    if (l > maxL) { curOffX *= maxL / l; curOffY *= maxL / l; }
  };
  auto cursorTile = [&](int& tx, int& ty) {
    if (view.camMode == CAM_FREE) { tx = (int)std::floor(freeX / TILE_PX); ty = (int)std::floor(freeY / TILE_PX); }
    else { tx = (int)std::floor(world.player.x + curOffX); ty = (int)std::floor(world.player.y + curOffY); }
    tx = std::clamp(tx, 0, world.width() - 1); ty = std::clamp(ty, 0, world.height() - 1);
  };
  auto nudge = [&](int ddx, int ddy) {
    if (view.camMode == CAM_FREE) { freeX += ddx * TILE_PX; freeY += ddy * TILE_PX; }
    else { curOffX += ddx; curOffY += ddy; clampCursor(); }
  };
  auto setSel = [&](int s) { view.sel = (s % kHotbarCount + kHotbarCount) % kHotbarCount; };
  auto actA = [&] {
    if (view.ui == UI_INVENTORY) {
      const Stack& st = world.player.inv.s[std::clamp(view.uiSel, 0, Inventory::SLOTS - 1)];
      for (int i = 0; i < kHotbarCount; i++) if (st.n && itemForEntity(kHotbar[i].kind) == st.item) { view.sel = i; view.ui = UI_NONE; }
      return;
    }
    if (view.ui == UI_MAP) {   // look at the spot: free camera there
      view.camMode = CAM_FREE; freeX = (view.mapX + 0.5f) * TILE_PX; freeY = (view.mapY + 0.5f) * TILE_PX; view.snapCamera = false; view.ui = UI_NONE; return;
    }
    if (view.ui == UI_VICTORY) { view.ui = UI_NONE; return; }
    if (view.ui == UI_RESEARCH) { world.startResearch(view.techSel); return; }
    if (view.ui == UI_CRAFT) { world.playerCraft(*handRecipes()[std::clamp(view.uiSel, 0, nRecipes - 1)]); return; }
    if (cursorInteracts(world, view.curX, view.curY)) world.playerInteract(view.curX, view.curY);
    else world.playerPlace(kHotbar[view.sel].kind, view.curX, view.curY, (Dir)view.rot);
  };
  auto actB = [&] {
    if (view.ui != UI_NONE) { view.ui = UI_NONE; return; }
    world.playerRemove(view.curX, view.curY);
  };
  auto toggleUi = [&](int mode) { view.ui = view.ui == mode ? UI_NONE : mode; view.uiSel = 0; if (view.ui == UI_MAP) { view.mapX = (int)world.player.x; view.mapY = (int)world.player.y; }
    if (view.ui == UI_RESEARCH) { view.techSel = world.curTech >= 0 ? world.curTech : view.techSel; if (world.curTech < 0) for (int i = 0; i < (int)techs().size(); i++) if (world.techAvailable(i)) { view.techSel = i; break; } } };
  auto toggleCam = [&] {
    if (view.camMode == CAM_FOLLOW) { view.camMode = CAM_FREE; freeX = world.player.x * TILE_PX + curOffX * TILE_PX; freeY = world.player.y * TILE_PX + curOffY * TILE_PX; }
    else { view.camMode = CAM_FOLLOW; curOffX = 0; curOffY = 0; }
  };
  auto cycleZoom = [&] { int i = 0; for (int k = 0; k < 3; k++) if (kZoom[k] == view.zoom) i = k; view.zoom = kZoom[(i + 1) % 3]; };
  auto menuMove = [&](int ddx, int ddy) {
    if (view.ui == UI_INVENTORY) view.uiSel = std::clamp(view.uiSel + ddx + ddy * 10, 0, Inventory::SLOTS - 1);
    else if (view.ui == UI_CRAFT) view.uiSel = std::clamp(view.uiSel + ddy, 0, nRecipes - 1);
    else if (view.ui == UI_RESEARCH) view.techSel = researchMove(view.techSel, ddx, ddy);
    else if (view.ui == UI_MAP) { const int st = (SDL_GetModState() & KMOD_SHIFT) ? 8 : 2; view.mapX = std::clamp(view.mapX + ddx * st, 0, world.width() - 1); view.mapY = std::clamp(view.mapY + ddy * st, 0, world.height() - 1); }
  };

  while (!quit) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) quit = true;
      if (ev.type == SDL_KEYDOWN) {
        SDL_Keycode k = ev.key.keysym.sym;
        bool arrows = k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_UP || k == SDLK_DOWN;
        if (arrows) {
          int ddx = k == SDLK_LEFT ? -1 : k == SDLK_RIGHT ? 1 : 0, ddy = k == SDLK_UP ? -1 : k == SDLK_DOWN ? 1 : 0;
          if (view.ui != UI_NONE) menuMove(ddx, ddy); else nudge(ddx, ddy);
        } else if (k == SDLK_ESCAPE) { if (view.ui != UI_NONE) view.ui = UI_NONE; else quit = true; }
        else if (ev.key.repeat) continue;
        else if (k == SDLK_z || k == SDLK_RETURN) actA(); else if (k == SDLK_x) actB();
        else if (k == SDLK_m) toggleUi(UI_MAP);
        else if (k == SDLK_g) toggleUi(UI_RESEARCH);
        else if (k == SDLK_f && view.ui == UI_NONE) world.playerFitModule(view.curX, view.curY);
        else if (k == SDLK_i) toggleUi(UI_INVENTORY); else if (k == SDLK_t) toggleUi(UI_CRAFT);
        else if (k >= SDLK_1 && k <= SDLK_9 && (view.sel / kHotbarPage) * kHotbarPage + (k - SDLK_1) < kHotbarCount) setSel((view.sel / kHotbarPage) * kHotbarPage + (k - SDLK_1));
        else if (k == SDLK_0 && (view.sel / kHotbarPage) * kHotbarPage + 9 < kHotbarCount) setSel((view.sel / kHotbarPage) * kHotbarPage + 9);
        else if (k == SDLK_q) setSel(view.sel - 1); else if (k == SDLK_e) setSel(view.sel + 1);
        else if (k == SDLK_r) view.rot = (view.rot + 1) & 3;
        else if (k == SDLK_v) toggleCam(); else if (k == SDLK_TAB) cycleZoom();
      }
      if (ev.type == SDL_CONTROLLERBUTTONDOWN) {
        switch (ev.cbutton.button) {
          case SDL_CONTROLLER_BUTTON_A: actA(); break;
          case SDL_CONTROLLER_BUTTON_B: actB(); break;
          case SDL_CONTROLLER_BUTTON_Y: toggleUi(UI_CRAFT); break;
          case SDL_CONTROLLER_BUTTON_X:   // in the craft menu X opens research; in the world it fits a module into the machine under the cursor
            if (view.ui == UI_CRAFT) { view.ui = UI_NONE; toggleUi(UI_RESEARCH); } else if (view.ui == UI_RESEARCH) view.ui = UI_NONE; else if (view.ui == UI_NONE) { const Entity* ce = world.entityAt(view.curX, view.curY); if (ce && moduleBase(ce->kind) >= 0) world.playerFitModule(view.curX, view.curY); } break;
          case SDL_CONTROLLER_BUTTON_BACK: toggleUi(UI_INVENTORY); break;
          case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:   // both shoulders together open the full-screen map (the first press already moved the hotbar: undo it)
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) { setSel(view.sel - 1); toggleUi(UI_MAP); } else setSel(view.sel - 1); break;
          case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) { setSel(view.sel + 1); toggleUi(UI_MAP); } else setSel(view.sel + 1); break;
          case SDL_CONTROLLER_BUTTON_LEFTSTICK: toggleCam(); break;
          case SDL_CONTROLLER_BUTTON_RIGHTSTICK: cycleZoom(); break;
          case SDL_CONTROLLER_BUTTON_DPAD_LEFT: if (view.ui) menuMove(-1, 0); else nudge(-1, 0); break;
          case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: if (view.ui) menuMove(1, 0); else nudge(1, 0); break;
          case SDL_CONTROLLER_BUTTON_DPAD_UP: if (view.ui) menuMove(0, -1); else nudge(0, -1); break;
          case SDL_CONTROLLER_BUTTON_DPAD_DOWN: if (view.ui) menuMove(0, 1); else nudge(0, 1); break;
          case SDL_CONTROLLER_BUTTON_START: quit = true; break;
          default: break;
        }
      }
    }

    // ---- continuous input -> simulation input for this frame
    const Uint8* ks = SDL_GetKeyboardState(nullptr);
    float mvx = 0, mvy = 0, rx = 0, ry = 0; bool mineHeld = ks[SDL_SCANCODE_C], quickHeld = false, l2 = false;
    if (ks[SDL_SCANCODE_A]) mvx -= 1;
    if (ks[SDL_SCANCODE_D]) mvx += 1;
    if (ks[SDL_SCANCODE_W]) mvy -= 1;
    if (ks[SDL_SCANCODE_S]) mvy += 1;
    bool runHeld = ks[SDL_SCANCODE_LSHIFT] || ks[SDL_SCANCODE_RSHIFT];
    if (pad) {
      float lx = deadzone(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX)), ly = deadzone(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY));
      if (lx != 0 || ly != 0) { mvx = lx; mvy = ly; const float m = std::hypot(lx, ly); if (m >= 0.93f) runHeld = true; else { mvx /= 0.93f; mvy /= 0.93f; } }   // full deflection runs, anything less walks proportionally
      rx = deadzone(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX)); ry = deadzone(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTY));
      mineHeld = mineHeld || SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_X);
      quickHeld = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000;
      l2 = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000;
    }
    if (l2 && !prevL2) view.rot = (view.rot + 1) & 3;
    prevL2 = l2;
    double frameDt = 0;
    Uint64 now = SDL_GetPerformanceCounter();
    frameDt = (double)(now - last) / freq; last = now;
    float fdt = (float)std::min(frameDt, 0.1);
    if (view.camMode == CAM_FREE) { freeX += rx * 22 * TILE_PX * fdt; freeY += ry * 22 * TILE_PX * fdt; }
    else { curOffX += rx * 13 * fdt; curOffY += ry * 13 * fdt; clampCursor(); }
    freeX = std::clamp(freeX, 0.0f, world.width() * (float)TILE_PX); freeY = std::clamp(freeY, 0.0f, world.height() * (float)TILE_PX);

    float walkX = mvx, walkY = mvy;
    if (shotPath && (optWalkX != 0 || optWalkY != 0)) { walkX = optWalkX; walkY = optWalkY; }
    bool menu = view.ui != UI_NONE;
    world.input.mx = menu ? 0 : walkX; world.input.my = menu ? 0 : walkY; world.input.run = runHeld;
    cursorTile(view.curX, view.curY);
    bool wantMine = (mineHeld || (shotPath && optMine)) && !menu;
    world.input.mine = wantMine; world.input.mineX = view.curX; world.input.mineY = view.curY;
    if (quickHeld && !menu && quickCool-- <= 0) { if (!cursorInteracts(world, view.curX, view.curY)) world.playerPlace(kHotbar[view.sel].kind, view.curX, view.curY, (Dir)view.rot); quickCool = 5; }

    // Fixed-step simulation; clamp the accumulator to avoid a spiral of death on slow frames.
    acc += frameDt; if (acc > 0.25) acc = 0.25;
    while (acc >= dt) { world.step(); acc -= dt; }
    if (world.won && !victoryShown) { victoryShown = true; view.ui = UI_VICTORY; }

    fpsAcc += frameDt; fpsFrames++;
    if (fpsAcc >= 0.5) { view.fps = (float)(fpsFrames / fpsAcc); fpsAcc = 0; fpsFrames = 0; }
    cursorTile(view.curX, view.curY);
    if (view.camMode == CAM_FREE) { view.camTX = freeX; view.camTY = freeY; }
    else { view.camTX = world.player.x * TILE_PX + curOffX * TILE_PX * 0.35f; view.camTY = world.player.y * TILE_PX + curOffY * TILE_PX * 0.35f; }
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
  rendererPtr.reset();   // free textures while the SDL renderer is still alive
  if (pad) SDL_GameControllerClose(pad);
  SDL_DestroyRenderer(rd); SDL_DestroyWindow(win); SDL_Quit();
  return 0;
}

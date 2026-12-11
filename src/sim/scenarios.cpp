// Scene builders shared by the game (--demo and debug flags) and the tests: the demo base, research bay, rocket silo and skirmish.
#include "sim/scenarios.h"
#include "sim/world.h"
#include <cstdio>

namespace ff {

static void buildBeltShowcase(World& world, int cx, int cy);
static void buildOilSite(World& world, int fx, int fy);
// Phase 8 demo corner: a small powered research bay (two labs, a beacon and a module-boosted assembler) north-east of the base.
void clearNests(World& world, int x0, int y0, int x1, int y1);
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
int g_demoSiloX = -1, g_demoSiloY = -1;
// Phase 9 demo corner: a rocket silo with 100 parts and a satellite loaded, five coal generators on their own poles.
void buildSilo(World& world, int cx, int cy) {
  int bx, by; findClear(world, cx, cy, 16, 16, bx, by);
  clearNests(world, bx - 40, by - 40, bx + 50, by + 50);   // a polluting bay must not sit next to a nest in the demo
  for (int y = by - 3; y <= by + 12; y++) for (int x = bx - 2; x <= bx + 11; x++) { Tile& t = world.tile(x, y); if (t.ent < 0) { t.deco = DECO_NONE; t.ore = I_NONE; t.oreAmount = 0; if (t.ground == G_WATER || t.ground == G_ROCK) t.ground = G_GRASS; } }
  for (int i = 0; i < 5; i++) { int g = world.place(E_GENERATOR, bx, by + i * 2, D_E); if (g >= 0) world.entities()[g].inv[0] = {I_COAL, 50}; }
  for (int py : {by + 1, by + 5, by + 9}) world.place(E_POLE, bx + 2, py, D_E);
  int s = world.place(E_SILO, bx + 4, by + 2, D_E);
  if (s >= 0) { World::insertInto(world.entities()[s], I_ROCKET_PART, ROCKET_PARTS_NEEDED); World::insertInto(world.entities()[s], I_SATELLITE, 1); g_demoSiloX = bx + 6; g_demoSiloY = by + 4; }
}
void buildLabs(World& world, int cx, int cy) {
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

void clearNests(World& world, int x0, int y0, int x1, int y1);
void buildSkirmish(World& world, int icx, int icy);
static void buildTrainSite(World& world, int rx0, int ry0);
void buildDemo(World& world, int icx, int icy) {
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
void buildSkirmish(World& world, int icx, int icy) {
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

void clearNests(World& world, int x0, int y0, int x1, int y1) {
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

void buildFullDemo(World& world) {
  const int icx = world.width() / 2, icy = world.height() / 2;
  buildDemo(world, icx, icy); world.setPlayerPos(icx - 3.5f, icy - 1.5f);
  buildLabs(world, icx + 10, icy - 30);
  buildSilo(world, icx + 30, icy - 10);
}

}  // namespace ff

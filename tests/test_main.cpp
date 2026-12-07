#include "sim/world.h"
#include <cstdio>
using namespace ff;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void buildLine(World& w) {
  w.tile(0, 0).ore = I_IRON_ORE; w.tile(0, 0).oreAmount = 1000;
  int d = w.place(E_BURNER_DRILL, 0, 0, D_E); World::insertInto(w.entities()[d], I_COAL, 5);
  w.place(E_BELT, 1, 0, D_E); w.place(E_BELT, 2, 0, D_E);
  w.place(E_INSERTER, 3, 0, D_E);
  int f = w.place(E_FURNACE, 4, 0, D_E); w.entities()[f].inv[2] = {I_COAL, 5};
  w.place(E_INSERTER, 5, 0, D_E);
  w.place(E_CHEST, 6, 0, D_E);
}

int main() {
  { // mine -> belt -> inserter -> furnace -> inserter -> chest
    World w(16, 4, 1); buildLine(w);
    w.run(60 * 120);
    int plates = World::count(*w.entityAt(6, 0), I_IRON_PLATE);
    printf("plates after 120s: %d, ore left %u\n", plates, w.tile(0, 0).oreAmount);
    CHECK(plates >= 10 && plates <= 31);   // furnace-limited: 120s / 3.2s = 37 max, drill 0.25/s=30
    CHECK(w.tile(0, 0).oreAmount < 1000);
  }
  { // determinism
    World a(16, 4, 1), b(16, 4, 1); buildLine(a); buildLine(b);
    a.run(5000); b.run(5000);
    CHECK(a.checksum() == b.checksum());
  }
  { // belt conserves items and respects spacing/throughput
    World w(40, 2, 1);
    for (int x = 0; x < 30; x++) w.place(E_BELT, x, 0, D_E);
    w.place(E_CHEST, 30, 0, D_E);
    w.place(E_CHEST, 0, 1, D_E);
    int ins = 0;
    for (int t = 0; t < 600; t++) { if (w.entityAt(0, 0)->beltN < 1 && w.entityAt(0,0)->beltN < BELT_MAX) { Entity* b = w.entityAt(0, 0); int16_t lastpos = b->beltN ? b->belt[b->beltN-1].pos : 9999; if (lastpos >= BELT_SPACING) { b->belt[b->beltN++] = {I_IRON_PLATE, 0}; ins++; } } w.step(); }
    int onBelts = 0; for (auto& e : w.entities()) if (e.kind == E_BELT) onBelts += e.beltN;
    printf("inserted %d, on belts %d\n", ins, onBelts);
    CHECK(onBelts == ins);   // nothing created or lost (end of belt blocks)
  }
  { // depletion stops mining
    World w(4, 1, 1);
    w.tile(0, 0).ore = I_COAL; w.tile(0, 0).oreAmount = 3;
    int d = w.place(E_BURNER_DRILL, 0, 0, D_E); World::insertInto(w.entities()[d], I_COAL, 5);
    w.place(E_CHEST, 1, 0, D_E);
    w.run(60 * 60);
    CHECK(World::count(*w.entityAt(1, 0), I_COAL) == 3);
    CHECK(w.tile(0, 0).ore == I_NONE);
  }
  { // procedural world: deterministic, spawn on land, starter ores exist, no building on water
    World a(160, 160, 1337), b(160, 160, 1337), c(160, 160, 99);
    a.generate(); b.generate(); c.generate();
    bool same = true, differs = false; int water = 0; uint64_t ore[I_COUNT] = {};
    for (int y = 0; y < 160; y++) for (int x = 0; x < 160; x++) {
      const Tile &p = a.tile(x, y), &q = b.tile(x, y);
      if (p.ground != q.ground || p.deco != q.deco || p.ore != q.ore || p.oreAmount != q.oreAmount) same = false;
      if (p.ground != c.tile(x, y).ground) differs = true;
      if (p.ground == G_WATER) water++;
      if (p.ore != I_NONE) ore[p.ore] += p.oreAmount;
    }
    CHECK(same); CHECK(differs);
    CHECK(a.tile(80, 80).ground != G_WATER);
    CHECK(water > 160 * 160 * 0.25 && water < 160 * 160 * 0.65);
    CHECK(ore[I_IRON_ORE] > 0 && ore[I_COPPER_ORE] > 0 && ore[I_COAL] > 0 && ore[I_STONE] > 0);
    int wx = -1, wy = -1; for (int y = 0; y < 160 && wx < 0; y++) for (int x = 0; x < 160; x++) if (a.tile(x, y).ground == G_WATER) { wx = x; wy = y; break; }
    CHECK(a.place(E_CHEST, wx, wy, D_E) == -1);
    printf("worldgen: %d water tiles, iron %llu copper %llu coal %llu stone %llu\n", water, (unsigned long long)ore[I_IRON_ORE], (unsigned long long)ore[I_COPPER_ORE], (unsigned long long)ore[I_COAL], (unsigned long long)ore[I_STONE]);
  }
  printf(fails ? "TESTS FAILED\n" : "ALL TESTS PASSED\n");
  return fails;
}

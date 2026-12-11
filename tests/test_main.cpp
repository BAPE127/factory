#include <array>
#include "audio/synth.h"
#include "sim/scenarios.h"
#include <memory>
#include "sim/world.h"
#include <cstdio>
#include <vector>
#include <cmath>
#include <string>
using namespace ff;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void buildLine(World& w) {
  w.tile(0, 0).ore = I_IRON_ORE; w.tile(0, 0).oreAmount = 1000;
  int d = w.place(E_BURNER_DRILL, 0, 0, D_E); World::insertInto(w.entities()[d], I_COAL, 5);
  // 2x2 drill at (0,0) drops on (2,0); 2x2 furnace at (5,0)
  w.place(E_BELT, 2, 0, D_E); w.place(E_BELT, 3, 0, D_E);
  w.place(E_INSERTER, 4, 0, D_E);
  int f = w.place(E_FURNACE, 5, 0, D_E); w.entities()[f].inv[2] = {I_COAL, 5};
  w.place(E_INSERTER, 7, 0, D_E);
  w.place(E_CHEST, 8, 0, D_E);
}

int main() {
  { // mine -> belt -> inserter -> furnace -> inserter -> chest
    World w(16, 4, 1); w.testOnlyFreePower(true); buildLine(w);
    w.run(60 * 120);
    int plates = World::count(*w.entityAt(8, 0), I_IRON_PLATE);
    printf("plates after 120s: %d, ore left %u\n", plates, w.tile(0, 0).oreAmount);
    CHECK(plates >= 10 && plates <= 31);   // furnace-limited: 120s / 3.2s = 37 max, drill 0.25/s=30
    CHECK(w.tile(0, 0).oreAmount < 1000);
  }
  { // determinism
    World a(16, 4, 1), b(16, 4, 1); a.testOnlyFreePower(true); b.testOnlyFreePower(true); buildLine(a); buildLine(b);
    a.run(5000); b.run(5000);
    CHECK(a.checksum() == b.checksum());
  }
  { // belt conserves items and respects spacing/throughput
    World w(40, 2, 1); w.testOnlyFreePower(true);
    for (int x = 0; x < 30; x++) w.place(E_BELT, x, 0, D_E);
    w.place(E_CHEST, 30, 0, D_E);
    w.place(E_CHEST, 0, 1, D_E);
    int ins = 0;
    for (int t = 0; t < 600; t++) { { Entity* b = w.entityAt(0, 0); int16_t lastpos = b->beltN[0] ? b->belt[0][b->beltN[0]-1].pos : 9999; if (lastpos >= BELT_SPACING) { b->belt[0][b->beltN[0]++] = {I_IRON_PLATE, 0}; ins++; } } w.step(); }
    int onBelts = 0; for (auto& e : w.entities()) if (e.kind == E_BELT) onBelts += e.beltCount();
    printf("inserted %d, on belts %d\n", ins, onBelts);
    CHECK(onBelts == ins);   // nothing created or lost (end of belt blocks)
  }
  { // belt throughput per tier, both lanes, independent of entity creation order
    const EntityKind kinds[3] = {E_BELT, E_FAST_BELT, E_EXPRESS_BELT};
    for (int ki = 0; ki < 3; ki++) {
      int delivered[2];
      const int sp = beltSpeed(kinds[ki]);
      for (int rev = 0; rev < 2; rev++) {
        World w(64, 2, 1); w.testOnlyFreePower(true);
        const int N = 40;
        for (int k = 0; k < N; k++) { int x = rev ? N - 1 - k : k; w.place(kinds[ki], x, 0, D_E); }
        int got = 0;
        const int warm = N * BELT_LEN / sp + 16;
        for (int t = 0; t < 60 * 60 + warm; t++) {
          if (t == warm) got = 0;
          Entity* head = w.entityAt(0, 0);
          for (int l = 0; l < 2; l++)
            if (head->beltN[l] < BELT_MAX && (head->beltN[l] == 0 || head->belt[l][head->beltN[l] - 1].pos >= BELT_SPACING)) head->belt[l][head->beltN[l]++] = {I_IRON_PLATE, 0};
          w.step();
          Entity* last = w.entityAt(N - 1, 0);   // sink at the end
          for (int l = 0; l < 2; l++)
            if (last->beltN[l] && last->belt[l][0].pos >= BELT_LEN - sp) { last->beltN[l]--; for (int i = 0; i < last->beltN[l]; i++) last->belt[l][i] = last->belt[l][i + 1]; got++; }
        }
        delivered[rev] = got;
      }
      int ideal = 2 * 60 * 60 * sp / BELT_SPACING;
      printf("tier %d delivered/min: fwd %d rev %d (ideal %d)\n", ki, delivered[0], delivered[1], ideal);
      CHECK(delivered[0] == delivered[1]);
      CHECK(std::abs(delivered[0] - ideal) <= 2);
    }
  }
  { // curve keeps lanes; side-load goes onto the lane nearest the feeder; inserter drops on the far lane
    World w(12, 12, 1); w.testOnlyFreePower(true);
    // east belt (0..2,5) turns into a south belt at (3,5)->(3,8)
    for (int x = 0; x < 3; x++) w.place(E_BELT, x, 5, D_E);
    for (int y = 5; y < 9; y++) w.place(E_BELT, 3, y, D_S);
    CHECK(w.beltGeometry(*w.entityAt(3, 5)).curve);
    w.entityAt(0, 5)->belt[0][w.entityAt(0, 5)->beltN[0]++] = {I_IRON_PLATE, 0};    // left lane (north side)
    w.entityAt(0, 5)->belt[1][w.entityAt(0, 5)->beltN[1]++] = {I_COPPER_PLATE, 0};  // right lane
    w.run(60 * 4);
    int l0 = 0, l1 = 0; bool laneOk = true;
    for (int y = 5; y < 9; y++) { Entity* e = w.entityAt(3, y);
      for (int i = 0; i < e->beltN[0]; i++) { l0++; laneOk &= e->belt[0][i].item == I_IRON_PLATE; }
      for (int i = 0; i < e->beltN[1]; i++) { l1++; laneOk &= e->belt[1][i].item == I_COPPER_PLATE; } }
    CHECK(l0 == 1 && l1 == 1 && laneOk);   // lanes preserved around the curve

    // side-load: belt (8,2) east, feeder from the north (8,1) south-facing and from the south (8,3) north-facing
    World s(12, 12, 1); s.testOnlyFreePower(true);
    for (int x = 6; x < 11; x++) s.place(E_BELT, x, 2, D_E);
    s.place(E_BELT, 8, 1, D_S); s.place(E_BELT, 8, 3, D_N);
    CHECK(!s.beltGeometry(*s.entityAt(8, 2)).curve);   // a belt feeding from behind: both feeders are side-loads
    s.entityAt(8, 1)->belt[0][s.entityAt(8, 1)->beltN[0]++] = {I_IRON_PLATE, 128};
    s.entityAt(8, 3)->belt[0][s.entityAt(8, 3)->beltN[0]++] = {I_COPPER_PLATE, 128};
    s.run(60);
    bool northOnLeft = false, southOnRight = false;
    for (int x = 6; x < 11; x++) { Entity* e = s.entityAt(x, 2);
      for (int i = 0; i < e->beltN[0]; i++) if (e->belt[0][i].item == I_IRON_PLATE) northOnLeft = true;
      for (int i = 0; i < e->beltN[1]; i++) if (e->belt[1][i].item == I_COPPER_PLATE) southOnRight = true; }
    CHECK(northOnLeft);    // east-bound: north side is the left lane
    CHECK(southOnRight);

    // inserter from the north drops on the far (south = right = lane 1) lane
    World ins(12, 12, 1); ins.testOnlyFreePower(true);
    for (int x = 4; x < 9; x++) ins.place(E_BELT, x, 5, D_E);
    ins.place(E_INSERTER, 6, 4, D_S);
    int c = ins.place(E_CHEST, 6, 3, D_S); World::insertInto(ins.entities()[c], I_IRON_PLATE, 3);
    ins.run(60 * 3);
    int near = 0, far = 0;
    for (int x = 4; x < 9; x++) { Entity* e = ins.entityAt(x, 5); near += e->beltN[0]; far += e->beltN[1]; }
    CHECK(near == 0 && far >= 1);
  }
  { // underground belts: pairing, max distance, removal stops flow, conservation
    auto sinkRun = [](World& w, int row, int x0, int xEnd, int ticks, int& fed, int& got, bool feedBoth) {
      fed = got = 0;
      for (int t = 0; t < ticks; t++) {
        Entity* head = w.entityAt(x0, row);
        for (int l = 0; l < (feedBoth ? 2 : 1); l++)
          if (head->beltN[l] < BELT_MAX && (head->beltN[l] == 0 || head->belt[l][head->beltN[l] - 1].pos >= BELT_SPACING)) { head->belt[l][head->beltN[l]++] = {I_IRON_PLATE, 0}; fed++; }
        w.step();
        Entity* last = w.entityAt(xEnd, row);
        for (int l = 0; l < 2; l++)
          if (last->beltN[l] && last->belt[l][0].pos >= BELT_LEN - BELT_SPEED) { last->beltN[l]--; for (int i = 0; i < last->beltN[l]; i++) last->belt[l][i] = last->belt[l][i + 1]; got++; }
      }
    };
    for (int gap = 1; gap <= 7; gap++) {
      World w(40, 8, 1); w.testOnlyFreePower(true);
      w.place(E_BELT, 0, 3, D_E); w.place(E_BELT, 1, 3, D_E);
      int a = w.place(E_UNDERGROUND, 2, 3, D_E), b = w.place(E_UNDERGROUND, 2 + gap, 3, D_E);
      for (int x = 3 + gap; x < 12 + gap; x++) w.place(E_BELT, x, 3, D_E);
      // something in the tunnel path must not interfere: a perpendicular belt above the gap
      if (gap > 1) w.place(E_BELT, 3, 3, D_S);
      bool paired = w.linkOf(w.entities()[a]) == b && w.linkOf(w.entities()[b]) == a;
      int fed, got;
      sinkRun(w, 3, 0, 11 + gap, 900, fed, got, true);
      bool expectOk = gap <= UG_MAX_DIST;
      printf("underground gap %d paired=%d delivered %d of %d fed\n", gap, (int)paired, got, fed);
      CHECK(paired == expectOk);
      CHECK(expectOk ? got > 20 : got == 0);
      if (gap == 3 && expectOk) {
        // conservation: nothing lost between entrance and exit
        int onB = 0; for (auto& e : w.entities()) if (e.alive && isBelt(e.kind)) onB += e.beltCount();
        CHECK(onB + got == fed);
        w.remove(2 + gap, 3);   // remove the exit -> flow stops
        int f2, g2; sinkRun(w, 3, 0, 11 + gap, 600, f2, g2, true);   // first drains what was already past the exit
        sinkRun(w, 3, 0, 11 + gap, 600, f2, g2, true);
        CHECK(g2 == 0);
      }
    }
  }
  { // splitter: atomic place/remove, 50/50 split, blocked output sends everything to the free one
    World w(24, 12, 1); w.testOnlyFreePower(true);
    int id = w.place(E_SPLITTER, 8, 5, D_E);
    CHECK(id >= 0 && w.entityAt(8, 5) && w.entityAt(8, 6) && w.entityAt(8, 5)->kind == E_SPLITTER && w.entityAt(8, 6)->kind == E_SPLITTER);
    CHECK(w.place(E_BELT, 8, 6, D_E) < 0);                 // partner tile occupied
    CHECK(w.remove(8, 6) && !w.entityAt(8, 5) && !w.entityAt(8, 6));   // removing either half removes both
    CHECK(w.place(E_SPLITTER, 8, 11, D_E) < 0);            // partner would be out of the map
    for (int pass = 0; pass < 2; pass++) {
      World s(30, 12, 1); s.testOnlyFreePower(true);
      for (int x = 0; x < 8; x++) s.place(E_BELT, x, 5, D_E);
      s.place(E_SPLITTER, 8, 5, D_E);
      for (int x = 9; x < 20; x++) { s.place(E_BELT, x, 5, D_E); if (!(pass == 1 && x == 9)) s.place(E_BELT, x, 6, D_E); }   // pass 1: lower output blocked
      int gotTop = 0, gotBot = 0, fed = 0;
      for (int t = 0; t < 1500; t++) {
        Entity* head = s.entityAt(0, 5);
        for (int l = 0; l < 2; l++) if (head->beltN[l] < BELT_MAX && (head->beltN[l] == 0 || head->belt[l][head->beltN[l] - 1].pos >= BELT_SPACING)) { head->belt[l][head->beltN[l]++] = {I_IRON_PLATE, 0}; fed++; }
        s.step();
        for (int row = 5; row <= 6; row++) { Entity* last = s.entityAt(19, row); if (!last || !isBelt(last->kind)) continue;
          for (int l = 0; l < 2; l++) if (last->beltN[l] && last->belt[l][0].pos >= BELT_LEN - BELT_SPEED) { last->beltN[l]--; for (int i = 0; i < last->beltN[l]; i++) last->belt[l][i] = last->belt[l][i + 1]; (row == 5 ? gotTop : gotBot)++; } }
      }
      printf("splitter pass %d: top %d bottom %d fed %d\n", pass, gotTop, gotBot, fed);
      if (pass == 0) { CHECK(std::abs(gotTop - gotBot) <= 2); CHECK(gotTop + gotBot > 100); }
      else { CHECK(gotBot == 0); CHECK(gotTop > 100); }
    }
  }
  { // player placing a splitter consumes exactly one item and refunds one
    World w(20, 20, 1); w.testOnlyFreePower(true);
    w.player.inv.add(I_ITEM_SPLITTER, 1); w.setPlayerPos(5.5f, 5.5f);
    CHECK(w.playerPlace(E_SPLITTER, 8, 8, D_E) && w.player.inv.count(I_ITEM_SPLITTER) == 0);
    CHECK(w.playerRemove(8, 9) && w.player.inv.count(I_ITEM_SPLITTER) == 1 && !w.entityAt(8, 8));
  }
  { // inserter variants: long reach, fast swing, filter
    auto moved = [](EntityKind k, int gap, ItemId filter, bool mixed, ItemId& firstSeen, int& wrong) {
      World w(20, 4, 1); w.testOnlyFreePower(true);
      int reach = inserterReach(k);
      int c0 = w.place(E_CHEST, 2, 1, D_E);
      World::insertInto(w.entities()[c0], I_IRON_PLATE, 150);
      if (mixed) World::insertInto(w.entities()[c0], I_COPPER_PLATE, 150);
      int ix = 2 + gap;
      int in = w.place(k, ix, 1, D_E);
      w.entities()[in].filter = filter;
      int c1 = w.place(E_CHEST, ix + reach, 1, D_E);
      w.run(60 * 30);
      firstSeen = I_NONE; wrong = 0;
      const Entity& dstc = w.entities()[c1];
      int total = 0;
      for (int i = 0; i < dstc.nInv; i++) if (dstc.inv[i].n) { total += dstc.inv[i].n; if (filter != I_NONE && dstc.inv[i].item != filter) wrong += dstc.inv[i].n; if (firstSeen == I_NONE) firstSeen = dstc.inv[i].item; }
      return total;
    };
    ItemId fs; int wrong;
    int basic = moved(E_INSERTER, 1, I_NONE, false, fs, wrong);
    int fast = moved(E_FAST_INSERTER, 1, I_NONE, false, fs, wrong);
    int lng = moved(E_LONG_INSERTER, 2, I_NONE, false, fs, wrong);
    printf("inserters moved in 30s: basic %d fast %d long %d\n", basic, fast, lng);
    CHECK(basic >= 15 && basic <= 26);
    CHECK(fast >= basic * 2);
    CHECK(lng > basic && lng >= 20);
    // basic inserter cannot bridge a 2-tile gap; long one bridges it
    { World w(20, 4, 1); w.testOnlyFreePower(true); int c0 = w.place(E_CHEST, 2, 1, D_E); World::insertInto(w.entities()[c0], I_IRON_PLATE, 10);
      w.place(E_INSERTER, 4, 1, D_E); int c1 = w.place(E_CHEST, 6, 1, D_E); w.run(600); CHECK(World::count(w.entities()[c1], I_IRON_PLATE) == 0); }
    // filter
    int none = moved(E_FILTER_INSERTER, 1, I_NONE, true, fs, wrong);
    int cu = moved(E_FILTER_INSERTER, 1, I_COPPER_PLATE, true, fs, wrong);
    CHECK(none == 0);
    CHECK(cu > 20 && wrong == 0 && fs == I_COPPER_PLATE);
    // interact cycles the filter through the plain items and back to none
    World w(8, 8, 1); w.testOnlyFreePower(true); w.place(E_FILTER_INSERTER, 3, 3, D_E); w.setPlayerPos(3.5f, 5.5f);
    Entity* f = w.entityAt(3, 3);
    CHECK(f->filter == I_NONE);
    w.playerInteract(3, 3); CHECK(f->filter == I_IRON_ORE);
    for (int i = 0; i < (int)I_ITEM_DRILL - 1; i++) w.playerInteract(3, 3);
    CHECK(f->filter == I_NONE);
  }
  { // ---- multi-tile footprints
    World w(30, 20, 1); w.testOnlyFreePower(true);
    int f = w.place(E_FURNACE, 4, 4, D_E);
    CHECK(f >= 0);
    CHECK(w.entityAt(4, 4) == w.entityAt(5, 5) && w.entityAt(5, 4) == w.entityAt(4, 5) && w.entityAt(6, 4) == nullptr && w.entityAt(4, 6) == nullptr);
    CHECK(w.place(E_CHEST, 5, 5, D_E) < 0);              // overlaps one corner of the footprint
    CHECK(w.place(E_ASSEMBLER, 5, 3, D_E) < 0);          // 3x3 overlapping the furnace
    CHECK(w.place(E_ASSEMBLER, 28, 10, D_E) < 0);        // runs off the map
    CHECK(w.remove(5, 5) && w.entityAt(4, 4) == nullptr && w.entityAt(5, 4) == nullptr && w.entityAt(4, 5) == nullptr);
    CHECK(w.place(E_ASSEMBLER, 4, 4, D_E) >= 0 && w.entityAt(6, 6) == w.entityAt(4, 4));   // freed tiles reusable
    // water anywhere in the footprint blocks it
    World wt(20, 20, 1); wt.testOnlyFreePower(true); wt.tile(11, 11).ground = G_WATER;
    CHECK(wt.place(E_ASSEMBLER, 10, 10, D_E) < 0 && wt.place(E_ASSEMBLER, 9, 9, D_E) < 0);
    // cursor anchoring: 3x3 centres on the cursor, 2x2 takes it as the top-left
    int ax, ay; World::anchorFor(E_ASSEMBLER, 10, 10, ax, ay); CHECK(ax == 9 && ay == 9);
    World::anchorFor(E_FURNACE, 10, 10, ax, ay); CHECK(ax == 10 && ay == 10);
    // player placement: reach, the engineer standing anywhere inside the footprint, one item
    World p(30, 20, 1); p.testOnlyFreePower(true); p.setPlayerPos(10.5f, 10.5f);
    p.player.inv.add(I_ITEM_ASSEMBLER, 2);
    CHECK(p.placeStatus(E_ASSEMBLER, 11, 11) == World::PLACE_BY_PLAYER);   // covers (10..12,10..12): the engineer's tile
    CHECK(p.placeStatus(E_ASSEMBLER, 15, 10) == World::PLACE_OK);
    CHECK(p.playerPlace(E_ASSEMBLER, 15, 10, D_E) && p.entityAt(14, 9) && p.entityAt(16, 11) && p.player.inv.count(I_ITEM_ASSEMBLER) == 1);
    CHECK(p.playerRemove(16, 11) && p.entityAt(14, 9) == nullptr && p.player.inv.count(I_ITEM_ASSEMBLER) == 2);
    // a drill needs ore under at least one footprint tile, mines every ore tile in turn, drops in front
    World d(20, 10, 1); d.testOnlyFreePower(true);
    d.tile(3, 3).ore = I_IRON_ORE; d.tile(3, 3).oreAmount = 5;
    d.tile(4, 4).ore = I_COPPER_ORE; d.tile(4, 4).oreAmount = 5;
    d.player.inv.add(I_ITEM_DRILL, 2); d.setPlayerPos(8.5f, 6.5f);
    CHECK(d.placeStatus(E_BURNER_DRILL, 6, 6) == World::PLACE_NEEDS_ORE);
    CHECK(d.placeStatus(E_BURNER_DRILL, 3, 3) == World::PLACE_OK);   // ore on one tile of the 2x2 is enough
    int dr = d.place(E_BURNER_DRILL, 3, 3, D_E); World::insertInto(d.entities()[dr], I_COAL, 5);
    int ch = d.place(E_CHEST, 5, 3, D_E);        // E output tile = (x+2, y) = (5,3)
    d.run(60 * 60);
    const Entity& cc = d.entities()[ch];
    CHECK(World::count(cc, I_IRON_ORE) == 5 && World::count(cc, I_COPPER_ORE) == 5);   // both tiles depleted, both ore types out
    // output tile rotates with the drill
    Entity de; de.kind = E_BURNER_DRILL; de.x = 10; de.y = 10;
    int ox, oy;
    de.dir = D_E; World::drillOutput(de, ox, oy); CHECK(ox == 12 && oy == 10);
    de.dir = D_S; World::drillOutput(de, ox, oy); CHECK(ox == 11 && oy == 12);
    de.dir = D_W; World::drillOutput(de, ox, oy); CHECK(ox == 9 && oy == 11);
    de.dir = D_N; World::drillOutput(de, ox, oy); CHECK(ox == 10 && oy == 9);
    // an inserter beside any tile of a 3x3 assembler feeds / empties it
    World a(20, 10, 1); a.testOnlyFreePower(true);
    int ai = a.place(E_ASSEMBLER, 5, 3, D_E); a.entities()[ai].recipe = recipeByName("iron-gear");
    int src = a.place(E_CHEST, 3, 5, D_E); World::insertInto(a.entities()[src], I_IRON_PLATE, 20);
    a.place(E_INSERTER, 4, 5, D_E);              // feeds the middle-left tile (5,5)
    a.place(E_INSERTER, 8, 3, D_E);              // takes from the top-right tile (7,3)
    int dst = a.place(E_CHEST, 9, 3, D_E);
    a.run(60 * 30);
    CHECK(World::count(a.entities()[dst], I_IRON_GEAR) >= 2);
  }
  { // ---- machine status, consumption stats, steel and red science
    World w(30, 10, 1); w.testOnlyFreePower(true);
    int f = w.place(E_FURNACE, 2, 2, D_E);
    w.step(); CHECK(w.entities()[f].status == MS_NO_INPUT);
    World::insertInto(w.entities()[f], I_IRON_ORE, 5); w.step();
    CHECK(w.entities()[f].status == MS_NO_FUEL);
    w.entities()[f].inv[2] = {I_COAL, 5}; w.step();
    CHECK(w.entities()[f].status == MS_WORKING && w.entities()[f].working);
    w.run(60 * 20);
    CHECK(w.produced[I_IRON_PLATE] >= 5 && w.consumed[I_IRON_ORE] >= 5 && w.consumed[I_IRON_ORE] <= 6 && w.consumed[I_COAL] >= 1);
    w.entities()[f].inv[1] = {I_IRON_PLATE, 100}; w.entities()[f].inv[0] = {I_IRON_ORE, 3};   // full output stack
    w.run(5); CHECK(w.entities()[f].status == MS_OUTPUT_FULL);
    // drill statuses
    World d(10, 10, 1); d.testOnlyFreePower(true);
    int dr = d.place(E_BURNER_DRILL, 2, 2, D_E);
    d.step(); CHECK(d.entities()[dr].status == MS_NO_ORE);
    d.tile(2, 2).ore = I_COAL; d.tile(2, 2).oreAmount = 50; d.step(); CHECK(d.entities()[dr].status == MS_NO_FUEL);
    World::insertInto(d.entities()[dr], I_COAL, 3); d.step(); CHECK(d.entities()[dr].status == MS_WORKING);
    d.run(60 * 8);   // nothing in front to receive: ore piles up blocked
    CHECK(d.entities()[dr].status == MS_OUTPUT_FULL);
    // assembler statuses
    World a(10, 10, 1); a.testOnlyFreePower(true);
    int as = a.place(E_ASSEMBLER, 2, 2, D_E);
    a.step(); CHECK(a.entities()[as].status == MS_NO_RECIPE);
    a.entities()[as].recipe = recipeByName("iron-gear"); a.step(); CHECK(a.entities()[as].status == MS_NO_INPUT);
    // steel: 5 plates -> 1 steel in a furnace (16 s)
    World st(20, 6, 1); st.testOnlyFreePower(true);
    int sf = st.place(E_FURNACE, 2, 2, D_E); st.entities()[sf].inv[0] = {I_IRON_PLATE, 10}; st.entities()[sf].inv[2] = {I_COAL, 5};
    st.run(60 * 17); CHECK(st.entities()[sf].inv[1].item == I_STEEL_PLATE && st.entities()[sf].inv[1].n == 1);
    st.run(60 * 16); CHECK(st.entities()[sf].inv[1].n == 2 && st.entities()[sf].inv[0].n == 0);
    CHECK(st.consumed[I_IRON_PLATE] == 10 && st.produced[I_STEEL_PLATE] == 2);
    // steel furnace waits (NO_INPUT) with fewer than 5 plates
    World st2(20, 6, 1); st2.testOnlyFreePower(true);
    int sf2 = st2.place(E_FURNACE, 2, 2, D_E); st2.entities()[sf2].inv[0] = {I_IRON_PLATE, 4}; st2.entities()[sf2].inv[2] = {I_COAL, 5};
    st2.run(60 * 30); CHECK(st2.entities()[sf2].inv[1].n == 0 && st2.entities()[sf2].status == MS_NO_INPUT);
    // red science from an assembler: 1 copper plate + 1 gear -> 1 pack in 5 s (assembler speed 0.5)
    World rs(20, 6, 1); rs.testOnlyFreePower(true);
    int ra = rs.place(E_ASSEMBLER, 2, 2, D_E); rs.entities()[ra].recipe = recipeByName("automation-science-pack");
    CHECK(rs.entities()[ra].recipe != nullptr);
    rs.entities()[ra].inv[0] = {I_COPPER_PLATE, 3}; rs.entities()[ra].inv[1] = {I_IRON_GEAR, 3};
    rs.run(60 * 32);
    CHECK(rs.entities()[ra].inv[3].item == I_RED_SCIENCE && rs.entities()[ra].inv[3].n == 3 && rs.consumed[I_IRON_GEAR] == 3);
  }
  { // ---- electricity (real grids: no free power)
    // bootstrap: generator and pole must be hand-craftable from minable / smeltable inputs
    {
      auto handCraftable = [](const Recipe& r) {
        for (int i = 0; i < r.nIn; i++) {
          ItemId it = r.in[i].item;
          if (it == I_IRON_PLATE || it == I_COPPER_PLATE || it == I_STONE || it == I_WOOD || it == I_STONE_BRICK || it == I_COAL) continue;
          bool ok = false;
          for (const Recipe* h : handRecipes()) if (h->out[0].item == it && h != &r) { for (int j = 0; j < h->nIn; j++) { ItemId q = h->in[j].item; if (q != I_IRON_PLATE && q != I_COPPER_PLATE && q != I_STONE && q != I_WOOD && q != I_IRON_GEAR && q != I_COPPER_CABLE) ok = false; else ok = true; } }
          if (!ok) return false;
        }
        return true;
      };
      CHECK(handCraftable(*recipeByName("steam-generator")));
      CHECK(handCraftable(*recipeByName("small-electric-pole")));
      World w(20, 20, 1); w.setPlayerPos(10.5f, 10.5f);   // fresh game, plain starter kit, real power rules
      w.player.giveStarterKit(false);
      w.player.inv.add(I_IRON_PLATE, 40); w.player.inv.add(I_STONE, 10); w.player.inv.add(I_WOOD, 2); w.player.inv.add(I_COPPER_PLATE, 2);
      // gear x8 (16 plates), cable x1, furnace, then the generator and a pole
      for (int i = 0; i < 8; i++) CHECK(w.player.enqueueCraft(*recipeByName("iron-gear")));
      w.run(60 * 8);
      CHECK(w.player.enqueueCraft(*recipeByName("stone-furnace")));
      w.run(60 * 4);
      CHECK(w.player.enqueueCraft(*recipeByName("steam-generator")));
      CHECK(w.player.enqueueCraft(*recipeByName("copper-cable")));
      w.run(60 * 6);
      CHECK(w.player.enqueueCraft(*recipeByName("small-electric-pole")));
      w.run(60 * 3);
      CHECK(w.player.inv.count(I_ITEM_GENERATOR) == 1 && w.player.inv.count(I_ITEM_POLE) >= 2);
    }
    auto chestLine = [](World& w, int y, bool power, bool fuel, int* dstOut) {   // chest -> inserter -> chest, optional grid
      int c0 = w.place(E_CHEST, 2, y, D_E); World::insertInto(w.entities()[c0], I_IRON_PLATE, 50);
      w.place(E_INSERTER, 3, y, D_E);
      *dstOut = w.place(E_CHEST, 4, y, D_E);
      if (power) {
        w.place(E_POLE, 3, y + 1, D_E);
        int g = w.place(E_GENERATOR, 3, y + 3, D_E);
        if (fuel) World::insertInto(w.entities()[g], I_COAL, 5);
      }
    };
    { // supply but zero demand lets an idle inserter start; no supply does not; unfuelled generator is no supply
      World a(20, 10, 1), b(20, 10, 1), c(20, 10, 1); int da, db, dc;
      chestLine(a, 1, true, true, &da); chestLine(b, 1, false, false, &db); chestLine(c, 1, true, false, &dc);
      a.run(60 * 20); b.run(60 * 20); c.run(60 * 20);
      CHECK(World::count(a.entities()[da], I_IRON_PLATE) >= 10);
      CHECK(World::count(b.entities()[db], I_IRON_PLATE) == 0);
      CHECK(World::count(c.entities()[dc], I_IRON_PLATE) == 0);
      // an unconnected inserter reports NO POWER
      CHECK(b.entityAt(3, 1)->status == MS_NO_POWER && c.entityAt(3, 1)->status == MS_NO_POWER);
    }
    { // fuel burned follows energy delivered; an idle grid burns nothing
      World w(20, 10, 1); int d; chestLine(w, 1, true, true, &d);
      w.run(60 * 60);
      double burnedKJ = (double)w.consumed[I_COAL] * itemDef(I_COAL).fuelMJ * 1000.0;
      CHECK(w.energyGeneratedKJ > 100);
      CHECK(burnedKJ >= w.energyGeneratedKJ - 1 && burnedKJ - w.energyGeneratedKJ <= itemDef(I_COAL).fuelMJ * 1000.0 + 1);
      World idle(20, 10, 1);   // pole + fuelled generator, nothing to power
      idle.place(E_POLE, 3, 3, D_E); int g = idle.place(E_GENERATOR, 3, 5, D_E); World::insertInto(idle.entities()[g], I_COAL, 5);
      idle.run(60 * 120);
      CHECK(idle.energyGeneratedKJ == 0 && idle.consumed[I_COAL] == 0 && idle.entities()[g].inv[0].n == 5);
    }
    { // topology
      World w(60, 10, 1);
      int p0 = w.place(E_POLE, 2, 2, D_E), p1 = w.place(E_POLE, 9, 2, D_E), p2 = w.place(E_POLE, 17, 2, D_E), p3 = w.place(E_POLE, 20, 2, D_E);
      w.step();
      CHECK(w.entities()[p0].net == w.entities()[p1].net);              // 7 tiles <= reach 7.5
      CHECK(w.entities()[p1].net != w.entities()[p2].net);              // 8 tiles apart
      CHECK(w.entities()[p2].net == w.entities()[p3].net);
      int bridge = w.place(E_POLE, 13, 2, D_E); (void)bridge; w.step();
      CHECK(w.entities()[p0].net == w.entities()[p3].net);              // bridge joins both halves
      CHECK(w.remove(13, 2)); w.step();
      CHECK(w.entities()[p0].net != w.entities()[p3].net);              // removing the middle pole splits the network
      // supply area: small pole covers 5x5; any footprint tile counts
      World a(30, 12, 1);
      a.place(E_POLE, 10, 5, D_E);
      int in = a.place(E_ASSEMBLER, 12, 4, D_E);   // tiles x12..14: x12 is 2 tiles from the pole (inside the 5x5)
      int out = a.place(E_ASSEMBLER, 13, 7, D_E);  // x13..15 y7..9: nearest tile (13,7) is 3 away in x -> outside
      int far = a.place(E_ASSEMBLER, 20, 4, D_E);
      a.step();
      CHECK(a.entities()[in].net >= 0 && a.entities()[out].net < 0 && a.entities()[far].net < 0);
      a.entities()[far].recipe = recipeByName("iron-gear"); a.entities()[far].inv[0] = {I_IRON_PLATE, 10}; a.step();
      CHECK(a.entities()[far].status == MS_NO_POWER);
    }
    { // solar alone runs an inserter; accumulators charge from surplus and cover deficits within their limits
      World w(20, 12, 1); int d; chestLine(w, 1, false, false, &d);
      w.place(E_POLE, 3, 2, D_E); w.place(E_SOLAR, 5, 2, D_E);   // solar 5..7 x 2..4, inside the pole's area (x1..5)
      w.run(60 * 20); CHECK(World::count(w.entities()[d], I_IRON_PLATE) >= 10);
      World a(20, 12, 1);   // pole + generator + accumulator, no load: charges at <= 300 kW up to 5 MJ, then stops burning
      a.place(E_POLE, 3, 3, D_E); int g = a.place(E_GENERATOR, 1, 5, D_E); World::insertInto(a.entities()[g], I_COAL, 10);
      int acc = a.place(E_ACCUMULATOR, 5, 3, D_E);
      a.run(60 * 5);
      CHECK(a.entities()[acc].charge > 1400 && a.entities()[acc].charge <= 1501);     // 300 kW * 5 s
      a.run(60 * 30);
      CHECK(a.entities()[acc].charge >= 4999 && a.entities()[acc].charge <= 5001);    // capacity 5 MJ
      uint64_t coal = a.consumed[I_COAL]; a.run(60 * 30);
      CHECK(a.consumed[I_COAL] == coal);                                              // full: nothing more burned
      CHECK(a.netOf(a.entities()[acc]) && a.netOf(a.entities()[acc])->storedMJ > 4.9f);
      // deficit: solar 42 kW + accumulator vs an assembler asking 75 kW -> satisfied from the battery, then throttled
      World b(30, 12, 1);
      b.place(E_POLE, 3, 3, D_E); b.place(E_SOLAR, 0, 5, D_E);
      int bacc = b.place(E_ACCUMULATOR, 5, 3, D_E); b.entities()[bacc].charge = 600;
      int ba = b.place(E_ASSEMBLER, 2, 0, D_E); b.entities()[ba].recipe = recipeByName("iron-gear"); b.entities()[ba].inv[0] = {I_IRON_PLATE, 100};
      b.run(60 * 10);
      CHECK(b.entities()[ba].sat > 0.99f && b.entities()[bacc].charge < 600 && b.entities()[bacc].charge > 0);   // battery covering the 33 kW gap
      b.run(60 * 40);
      CHECK(b.entities()[bacc].charge < 1.0f);                                                                 // drained
      CHECK(b.entities()[ba].sat > 0.5f && b.entities()[ba].sat < 0.6f);                                       // 42/75 = 0.56
    }
    { // electric drill, electric furnace, medium pole
      Entity de; de.kind = E_ELECTRIC_DRILL; de.x = 10; de.y = 10; int ox, oy;
      de.dir = D_E; World::drillOutput(de, ox, oy); CHECK(ox == 13 && oy == 11);
      de.dir = D_S; World::drillOutput(de, ox, oy); CHECK(ox == 11 && oy == 13);
      de.dir = D_W; World::drillOutput(de, ox, oy); CHECK(ox == 9 && oy == 11);
      de.dir = D_N; World::drillOutput(de, ox, oy); CHECK(ox == 11 && oy == 9);
      World w(40, 20, 1);
      for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) { w.tile(5 + i, 5 + j).ore = I_IRON_ORE; w.tile(5 + i, 5 + j).oreAmount = 1000; }
      w.player.inv.add(I_ITEM_ELECTRIC_DRILL, 1); w.setPlayerPos(12.5f, 10.5f);
      CHECK(w.placeStatus(E_ELECTRIC_DRILL, 15, 5) == World::PLACE_NEEDS_ORE);
      CHECK(w.placeStatus(E_ELECTRIC_DRILL, 6, 6) == World::PLACE_OK);              // 3x3 centred on the cursor
      int dr = w.place(E_ELECTRIC_DRILL, 5, 5, D_E);                                // drops on (8,6)
      int ch = w.place(E_CHEST, 8, 6, D_E);
      w.place(E_POLE, 4, 9, D_E); w.place(E_POLE, 8, 9, D_E);
      int g = w.place(E_GENERATOR, 9, 8, D_E); World::insertInto(w.entities()[g], I_COAL, 5);
      w.run(60 * 60);
      int got = World::count(w.entities()[ch], I_IRON_ORE);
      printf("electric drill: %d ore in 60 s (nominal 30)\n", got);
      CHECK(got >= 28 && got <= 31);
      CHECK(w.entities()[dr].status == MS_WORKING);
      // unpowered drill does nothing
      World u(20, 20, 1); for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) { u.tile(5 + i, 5 + j).ore = I_COAL; u.tile(5 + i, 5 + j).oreAmount = 100; }
      int ud = u.place(E_ELECTRIC_DRILL, 5, 5, D_E); int uc = u.place(E_CHEST, 8, 6, D_E); u.run(60 * 20);
      CHECK(World::count(u.entities()[uc], I_COAL) == 0 && u.entities()[ud].status == MS_NO_POWER);
      // electric furnace: twice the speed, takes no fuel, powered only
      World f(40, 20, 1);
      int ef = f.place(E_ELECTRIC_FURNACE, 5, 5, D_E); f.entities()[ef].inv[0] = {I_IRON_ORE, 20};
      f.step(); CHECK(f.entities()[ef].status == MS_NO_POWER);
      f.run(60 * 20); CHECK(f.entities()[ef].inv[1].n == 0);                        // no grid: nothing smelted
      f.place(E_POLE, 4, 4, D_E); int fg = f.place(E_GENERATOR, 3, 2, D_E); World::insertInto(f.entities()[fg], I_COAL, 5);
      f.run(60 * 16);   // 3.2 s recipe at speed 2 = 1.6 s each -> about 10 plates
      int plates = f.entities()[ef].inv[1].n;
      printf("electric furnace: %d plates in 16 s (nominal 10)\n", plates);
      CHECK(plates >= 9 && plates <= 10);
      CHECK(f.entities()[ef].fuelMJ == 0);
      { // an inserter will not push fuel into an electric furnace (it would into a stone furnace)
        World x(30, 12, 1); int cc = x.place(E_CHEST, 2, 5, D_E); World::insertInto(x.entities()[cc], I_COAL, 10);
        x.place(E_INSERTER, 3, 5, D_E); int ex = x.place(E_ELECTRIC_FURNACE, 4, 4, D_E);
        x.place(E_POLE, 3, 6, D_E); int xg = x.place(E_GENERATOR, 1, 7, D_E); World::insertInto(x.entities()[xg], I_COAL, 5);
        x.run(60 * 20); CHECK(World::count(x.entities()[ex], I_COAL) == 0 && World::count(x.entities()[cc], I_COAL) == 10);
        World y(30, 12, 1); int cy = y.place(E_CHEST, 2, 5, D_E); World::insertInto(y.entities()[cy], I_COAL, 10);
        y.place(E_INSERTER, 3, 5, D_E); int sy = y.place(E_FURNACE, 4, 4, D_E);
        y.place(E_POLE, 3, 6, D_E); int yg = y.place(E_GENERATOR, 1, 7, D_E); World::insertInto(y.entities()[yg], I_COAL, 5);
        y.run(60 * 20); CHECK(World::count(y.entities()[sy], I_COAL) >= 1);
      }
      // medium pole: reach 9 between two mediums, but min(7.5, 9) = 7.5 against a small pole; supply area 7x7
      World m(60, 12, 1);
      int a1 = m.place(E_MEDIUM_POLE, 2, 2, D_E), a2 = m.place(E_MEDIUM_POLE, 11, 2, D_E), s1 = m.place(E_POLE, 19, 2, D_E), s2 = m.place(E_POLE, 28, 2, D_E);
      m.step();
      CHECK(m.entities()[a1].net == m.entities()[a2].net);          // 9 tiles apart
      CHECK(m.entities()[a2].net != m.entities()[s1].net);          // 8 tiles from a small pole: out of its 7.5
      CHECK(m.entities()[s1].net != m.entities()[s2].net);
      int far = m.place(E_ASSEMBLER, 14, 4, D_E);                   // tile (14,4): 3 from the medium pole at (11,2): inside 7x7, outside a small pole's 5x5
      m.step(); CHECK(m.entities()[far].net == m.entities()[a2].net);
    }
    { // underpowering halves throughput; the result does not depend on entity creation order
      auto run = [](int n, bool reverse, uint64_t& gears) {
        World w(100, 12, 1);
        std::vector<int> idx; for (int i = 0; i < n; i++) idx.push_back(reverse ? n - 1 - i : i);
        for (int i : idx) {
          int a = w.place(E_ASSEMBLER, 3 * i, 2, D_E);
          w.entities()[a].recipe = recipeByName("iron-gear"); w.entities()[a].inv[0] = {I_IRON_PLATE, 100};
          w.place(E_POLE, 3 * i + 1, 5, D_E);
        }
        int g = w.place(E_GENERATOR, 0, 6, D_E); World::insertInto(w.entities()[g], I_COAL, 10);
        w.run(60 * 30);
        gears = w.produced[I_IRON_GEAR];
      };
      uint64_t full, half, halfRev;
      run(12, false, full); run(24, false, half); run(24, true, halfRev);
      printf("gears in 30s: 12 assemblers (supply = demand) %llu, 24 assemblers (supply = half) %llu\n", (unsigned long long)full, (unsigned long long)half);
      CHECK(full >= 12 * 25);
      double ratio = (double)half / (2.0 * full);   // per-assembler rate with half the power
      CHECK(ratio > 0.4 && ratio < 0.6);
      CHECK(half == halfRev);
    }
  }
  { // depletion stops mining
    World w(6, 2, 1); w.testOnlyFreePower(true);
    w.tile(0, 0).ore = I_COAL; w.tile(0, 0).oreAmount = 3;
    int d = w.place(E_BURNER_DRILL, 0, 0, D_E); World::insertInto(w.entities()[d], I_COAL, 5);
    w.place(E_CHEST, 2, 0, D_E);
    w.run(60 * 60);
    CHECK(World::count(*w.entityAt(2, 0), I_COAL) == 3);
    CHECK(w.tile(0, 0).ore == I_NONE);
  }
  { // procedural world: deterministic, spawn on land, starter ores exist, no building on water
    World a(160, 160, 1337), b(160, 160, 1337), c(160, 160, 99); a.testOnlyFreePower(true); b.testOnlyFreePower(true); c.testOnlyFreePower(true);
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
  { // ---- player: movement + collision
    World w(20, 6, 1); w.testOnlyFreePower(true);
    w.tile(10, 2).ground = G_WATER;
    w.tile(5, 1).deco = DECO_TREE_A;
    w.setPlayerPos(2.5f, 2.5f);
    w.input.mx = 1; w.run(60);
    CHECK(w.player.x > 7.0f && w.player.x < 10.0f - PLAYER_HALF);   // ~8.9 tiles/s, but stopped by water at x=10
    w.run(120);
    CHECK(w.player.x <= 10.0f - PLAYER_HALF + 0.001f && w.player.x > 9.5f);  // blocked, not past it
    CHECK(w.player.facing > -0.1f && w.player.facing < 0.1f);
    World t(20, 6, 1); t.testOnlyFreePower(true); t.tile(5, 1).deco = DECO_TREE_A; t.setPlayerPos(2.5f, 1.5f);
    t.input.mx = 1; t.run(120);
    CHECK(t.player.x < 5.0f - PLAYER_HALF + 0.001f);               // trees block
    World e(20, 6, 1); e.testOnlyFreePower(true); e.setPlayerPos(2.5f, 2.5f); e.place(E_CHEST, 5, 2, D_E); e.place(E_BELT, 3, 2, D_E);
    e.input.mx = 1; e.run(120);
    CHECK(e.player.x < 5.0f - PLAYER_HALF + 0.001f && e.player.x > 4.0f);   // chest blocks, belt is walkable
    World g(20, 6, 1); g.testOnlyFreePower(true); g.setPlayerPos(2.5f, 2.5f); g.input.mx = 1; g.input.my = 1; g.run(30);   // diagonal speed is normalized
    CHECK(std::hypot(g.player.x - 2.5f, g.player.y - 2.5f) < 5.0f);
  }
  { // ---- player: manual mining
    World w(20, 6, 1); w.testOnlyFreePower(true); w.setPlayerPos(2.5f, 2.5f);
    w.tile(3, 2).ore = I_IRON_ORE; w.tile(3, 2).oreAmount = 5;
    w.tile(4, 3).deco = DECO_TREE_B;
    w.input.mine = true; w.input.mineX = 3; w.input.mineY = 2;
    w.run(65); CHECK(w.player.inv.count(I_IRON_ORE) == 1 && w.tile(3, 2).oreAmount == 4);
    w.run(60); CHECK(w.player.inv.count(I_IRON_ORE) == 2);
    w.input.mineX = 4; w.input.mineY = 3; w.run(40);
    CHECK(w.player.inv.count(I_WOOD) == 4 && w.tile(4, 3).deco == DECO_NONE);
    w.input.mineX = 15; w.input.mineY = 2; w.run(200);
    CHECK(w.player.msg == M_OUT_OF_REACH && w.player.inv.count(I_IRON_ORE) == 2);   // beyond mining reach
    w.input.mine = false;
    // a building on the ore blocks manual mining of it
    World b(20, 6, 1); b.testOnlyFreePower(true); b.setPlayerPos(2.5f, 2.5f); b.tile(3, 2).ore = I_COAL; b.tile(3, 2).oreAmount = 5; b.place(E_CHEST, 3, 2, D_E);
    b.input.mine = true; b.input.mineX = 3; b.input.mineY = 2; b.run(130);
    CHECK(b.player.inv.count(I_COAL) == 0);
    // full inventory refuses to mine
    World f(20, 6, 1); f.testOnlyFreePower(true); f.setPlayerPos(2.5f, 2.5f); f.tile(3, 2).ore = I_COAL; f.tile(3, 2).oreAmount = 5;
    for (auto& st : f.player.inv.s) st = {I_ITEM_BELT, 100};
    f.input.mine = true; f.input.mineX = 3; f.input.mineY = 2; f.run(130);
    CHECK(f.player.inv.count(I_COAL) == 0 && f.player.msg == M_INV_FULL);
  }
  { // ---- player: hand crafting
    World w(8, 4, 1); w.testOnlyFreePower(true);
    w.player.inv.add(I_IRON_PLATE, 3);
    const Recipe* gear = recipeByName("iron-gear");
    CHECK(w.player.enqueueCraft(*gear));
    CHECK(w.player.inv.count(I_IRON_PLATE) == 1);           // ingredients consumed up-front
    CHECK(!w.player.enqueueCraft(*gear));                   // only 1 plate left
    w.run(20); CHECK(w.player.inv.count(I_IRON_GEAR) == 0);
    w.run(15); CHECK(w.player.inv.count(I_IRON_GEAR) == 1 && w.player.queueN == 0);
    // chained crafting: belts need a gear and a plate
    w.player.inv.add(I_IRON_PLATE, 4);
    CHECK(w.player.enqueueCraft(*recipeByName("iron-gear")));
    w.run(40);
    CHECK(w.player.enqueueCraft(*recipeByName("transport-belt")));
    w.run(40); CHECK(w.player.inv.count(I_ITEM_BELT) == 2);
    CHECK(handRecipes().size() >= 9);
  }
  { // ---- player: place / remove / interact with reach + inventory rules
    World w(40, 6, 1); w.testOnlyFreePower(true); w.setPlayerPos(2.5f, 2.5f);
    w.player.inv.add(I_ITEM_FURNACE, 2); w.player.inv.add(I_ITEM_DRILL, 1); w.player.inv.add(I_COAL, 20); w.player.inv.add(I_IRON_ORE, 30);
    w.tile(8, 2).ore = I_IRON_ORE; w.tile(8, 2).oreAmount = 100;
    CHECK(w.placeStatus(E_FURNACE, 6, 2) == World::PLACE_OK);
    CHECK(w.placeStatus(E_FURNACE, 20, 2) == World::PLACE_OUT_OF_REACH);
    CHECK(w.placeStatus(E_FURNACE, 2, 2) == World::PLACE_BY_PLAYER);
    CHECK(w.placeStatus(E_BURNER_DRILL, 6, 2) == World::PLACE_NEEDS_ORE);
    CHECK(w.placeStatus(E_CHEST, 6, 2) == World::PLACE_NO_ITEM);
    CHECK(w.playerPlace(E_FURNACE, 6, 2, D_E) && w.player.inv.count(I_ITEM_FURNACE) == 1);
    CHECK(!w.playerPlace(E_FURNACE, 6, 2, D_E));            // occupied
    CHECK(w.playerPlace(E_BURNER_DRILL, 8, 2, D_E));
    CHECK(!w.playerPlace(E_FURNACE, 25, 2, D_E) && w.player.msg == M_OUT_OF_REACH);
    // interact: fuel + ore into the furnace, fuel into the drill
    CHECK(w.playerInteract(6, 2));
    Entity* f = w.entityAt(6, 2);
    CHECK(f->inv[2].n == 5 && f->inv[2].item == I_COAL && f->inv[0].n == 20 && w.player.inv.count(I_IRON_ORE) == 10);
    CHECK(w.playerInteract(8, 2) && w.entityAt(8, 2)->inv[0].n == 5);
    CHECK(w.player.inv.count(I_COAL) == 10);
    // deconstruct returns the building and everything inside
    CHECK(w.playerRemove(6, 2));
    CHECK(w.player.inv.count(I_ITEM_FURNACE) == 2 && w.player.inv.count(I_COAL) == 15 && w.player.inv.count(I_IRON_ORE) == 30);
    CHECK(w.entityAt(6, 2) == nullptr);
    // chest looting
    w.player.inv.add(I_ITEM_CHEST, 1); CHECK(w.playerPlace(E_CHEST, 5, 3, D_E));
    World::insertInto(*w.entityAt(5, 3), I_IRON_PLATE, 30);
    CHECK(w.playerInteract(5, 3) && w.player.inv.count(I_IRON_PLATE) == 30 && World::count(*w.entityAt(5, 3), I_IRON_PLATE) == 0);
    // assembler recipe cycling
    w.player.inv.add(I_ITEM_ASSEMBLER, 1); CHECK(w.playerPlace(E_ASSEMBLER, 11, 4, D_E));
    CHECK(w.playerInteract(11, 4) && w.entityAt(11, 4)->recipe == handRecipes()[0]);
    CHECK(w.playerInteract(10, 3) && w.entityAt(12, 5)->recipe == handRecipes()[1]);   // any covered tile addresses the machine
  }
  { // ---- player: simulation stays deterministic with a scripted input stream
    auto run = [](uint64_t& sum) {
      World w(48, 48, 7); w.testOnlyFreePower(true); w.generate(); w.setPlayerPos(24.5f, 24.5f);
      w.player.giveStarterKit(true);
      for (int t = 0; t < 600; t++) {
        w.input.mx = (t / 100) % 2 ? 1.0f : -0.6f; w.input.my = (t / 150) % 2 ? 0.3f : -0.8f;
        w.input.mine = (t % 200) > 120; w.input.mineX = 24 + (t % 3); w.input.mineY = 24;
        if (t == 50) w.playerPlace(E_CHEST, 25, 25, D_E);
        w.step();
      }
      sum = w.checksum();
    };
    uint64_t a = 0, b = 0; run(a); run(b); CHECK(a == b);
  }

  // ================================================================ Phase 5: fluids and oil
  auto totalFluid = [](const World& w, FluidId f) { long long s = 0; for (auto& e : w.entities()) if (e.alive) for (int b = 0; b < 5; b++) if (e.ft[b] == f) s += e.fl[b]; return s; };
  { // pump -> pipes -> tank: fluid arrives, nothing is created or lost
    World w(40, 6, 1); w.testOnlyFreePower(true);
    w.tile(0, 1).ground = G_WATER;
    w.place(E_OFFSHORE_PUMP, 1, 1, D_E);
    for (int x = 2; x < 12; x++) w.place(E_PIPE, x, 1, D_E);
    int tk = w.place(E_TANK, 12, 0, D_E);
    CHECK(w.fluidLinks().size() == 11);   // pump-pipe, 9 pipe-pipe, pipe-tank
    long long maxDrift = 0;
    for (int t = 0; t < 900; t++) { w.step(); maxDrift = std::max<long long>(maxDrift, std::llabs(totalFluid(w, F_WATER) - (long long)w.fluidProduced[F_WATER])); }
    CHECK(maxDrift == 0);
    CHECK(w.entities()[tk].ft[0] == F_WATER && w.entities()[tk].fl[0] > 1000 * 1000);
    CHECK(w.pipeMask(*w.entityAt(5, 1)) == ((1u << D_E) | (1u << D_W)));     // straight pipe
    CHECK(w.pipeMask(*w.entityAt(11, 1)) == ((1u << D_E) | (1u << D_W)));    // pipe into the tank port
  }
  { // fill time grows with pipe length (qualitative, not Factorio's numbers); undergrounds shorten the path
    long long secs[4]; int lens[3] = {4, 30, 80};
    for (int c = 0; c < 4; c++) {
      World w(200, 6, 1); w.tile(0, 1).ground = G_WATER; w.place(E_OFFSHORE_PUMP, 1, 1, D_E);
      int x = 2, tk = -1;
      if (c < 3) { for (int i = 0; i < lens[c]; i++) w.place(E_PIPE, x++, 1, D_E); }
      else for (int i = 0; i < 8; i++) { w.place(E_PIPE_UG, x, 1, D_W); w.place(E_PIPE_UG, x + 10, 1, D_E); x += 11; }   // 8 tunnels of 10 = same 88 tiles
      tk = w.place(E_TANK, x, 0, D_E);
      int t = 0; while (t < 60 * 300 && w.entities()[tk].fl[0] < 2000 * 1000) { w.step(); t++; }
      secs[c] = t / 60;
    }
    printf("seconds to deliver 2000 units: %d pipes %llds, %d pipes %llds, %d pipes %llds, 88 tiles of undergrounds %llds\n", lens[0], secs[0], lens[1], secs[1], lens[2], secs[2], secs[3]);
    CHECK(secs[0] < secs[1] && secs[1] < secs[2] && secs[2] < 300 && secs[3] < secs[1]);
  }
  { // different fluids never mix; empty pipes take the first fluid offered
    World w(20, 4, 1);
    int a = w.place(E_PIPE, 3, 1, D_E), b = w.place(E_PIPE, 4, 1, D_E), c = w.place(E_PIPE, 5, 1, D_E);
    w.entities()[a].fl[0] = 80000; w.entities()[a].ft[0] = F_WATER;
    w.entities()[c].fl[0] = 80000; w.entities()[c].ft[0] = F_CRUDE;
    w.run(300);
    CHECK(w.entities()[a].ft[0] == F_WATER && w.entities()[c].ft[0] == F_CRUDE);   // b took the first fluid, the other side is blocked
    CHECK(w.entities()[b].ft[0] == F_WATER || w.entities()[b].ft[0] == F_CRUDE);
    CHECK(w.entities()[a].fl[0] + w.entities()[b].fl[0] + w.entities()[c].fl[0] == 160000);
    int other = w.entities()[b].ft[0] == F_WATER ? c : a;
    CHECK(w.entities()[other].fl[0] == 80000);    // the blocked side loses nothing and gains nothing
    const int win = other == a ? c : a; (void)win;
  }
  { // underground pipe: pairs under other buildings, carries fluid, and the max distance is enforced
    World w(40, 6, 1); w.tile(0, 2).ground = G_WATER; w.place(E_OFFSHORE_PUMP, 1, 2, D_E);
    w.place(E_PIPE, 2, 2, D_E);
    int u1 = w.place(E_PIPE_UG, 3, 2, D_W), u2 = w.place(E_PIPE_UG, 8, 2, D_E);   // open ends face away from the tunnel
    w.place(E_CHEST, 5, 2, D_E); w.place(E_PIPE, 6, 1, D_E);                       // things in the way
    w.place(E_PIPE, 9, 2, D_E); int tk = w.place(E_TANK, 10, 1, D_E);
    bool tunnel = false; for (auto& l : w.fluidLinks()) if ((l.a == u1 && l.b == u2) || (l.a == u2 && l.b == u1)) tunnel = true;
    CHECK(tunnel);
    w.run(600); CHECK(w.entities()[tk].fl[0] > 100 * 1000);
    World far(40, 6, 1); int f1 = far.place(E_PIPE_UG, 3, 2, D_W), f2 = far.place(E_PIPE_UG, 20, 2, D_E);
    bool t2 = false; for (auto& l : far.fluidLinks()) if ((l.a == f1 && l.b == f2) || (l.a == f2 && l.b == f1)) t2 = true;
    CHECK(!t2);
  }
  { // boiler + steam engine: water -> steam -> electricity, with real fuel and water accounting
    World w(40, 8, 1);
    w.tile(0, 2).ground = G_WATER; w.place(E_OFFSHORE_PUMP, 1, 2, D_E);
    for (int x = 2; x <= 10; x++) w.place(E_PIPE, x, 2, D_E);
    int bo = w.place(E_BOILER, 10, 3, D_E);                                        // water ports north (10,2) and south (11,5)
    w.place(E_PIPE, 12, 3, D_E);                                                   // steam port: east of (11,3)
    int en = w.place(E_STEAM_ENGINE, 13, 2, D_E);                                  // west port inner (13,3), outer (12,3)
    w.place(E_POLE, 17, 3, D_E); int acc = w.place(E_ACCUMULATOR, 17, 5, D_E);
    w.entities()[bo].inv[0] = {I_COAL, 20};
    w.run(60 * 30);
    const Entity& B = w.entities()[bo]; const Entity& E = w.entities()[en]; const Entity& A = w.entities()[acc];
    printf("boiler: status %s, steam made %lld, water used %lld, engine energy %.0f kJ, accumulator %.0f kJ, coal used %llu\n",
           statusName(B.status), (long long)w.fluidProduced[F_STEAM] / 1000, (long long)w.fluidConsumed[F_WATER] / 1000, w.energyGeneratedKJ, A.charge, (unsigned long long)w.consumed[I_COAL]);
    CHECK(A.charge > 4000 && A.charge <= 5000.5f);                                  // charged to full (5 MJ)
    CHECK(std::fabs(w.energyGeneratedKJ - (A.charge)) < 20);                        // everything generated ended up stored
    double steamUsed = (double)w.fluidConsumed[F_STEAM] / 1000.0;
    CHECK(std::fabs(steamUsed * 30.0 - w.energyGeneratedKJ) < 0.02 * w.energyGeneratedKJ + 5);   // 1 steam = 30 kJ
    CHECK(std::fabs((double)w.fluidProduced[F_STEAM] / 10.0 - (double)w.fluidConsumed[F_WATER]) < 2000);   // 10 steam per water
    // boiler burns exactly what the steam is worth: 30 kJ of heat per steam unit (coal is 4 MJ) -- minus what is still stored as steam
    double heatMJ = (double)w.fluidProduced[F_STEAM] / 1000.0 * 0.03;
    CHECK(w.consumed[I_COAL] * 4.0 + 0.001 >= heatMJ && w.consumed[I_COAL] * 4.0 - heatMJ <= 4.001 + 0.001);
    // full accumulator + no demand: the boiler backs up and stops burning
    unsigned long long c0 = w.consumed[I_COAL]; double e0 = w.energyGeneratedKJ; w.run(60 * 20);
    CHECK(w.consumed[I_COAL] - c0 == 0 && w.energyGeneratedKJ - e0 < 1);
    CHECK(B.status == MS_OUTPUT_FULL);
    CHECK(E.status == MS_IDLE && !E.working && E.fl[0] > 0 && E.ft[0] == F_STEAM);   // engine has steam but nothing to power
    // no water: cut the feed and drain the boiler -> it reports NO INPUT and burns nothing
    w.remove(10, 2); w.entities()[bo].fl[0] = 0; w.entities()[bo].ft[0] = F_NONE; w.entities()[acc].charge = 0; unsigned long long c1 = w.consumed[I_COAL];
    w.run(60 * 10);
    CHECK(B.status == MS_NO_INPUT && w.consumed[I_COAL] == c1);
  }
  { // boiler without fuel
    World w(20, 6, 1); w.tile(0, 2).ground = G_WATER; w.place(E_OFFSHORE_PUMP, 1, 2, D_E);
    for (int x = 2; x <= 5; x++) w.place(E_PIPE, x, 2, D_E);
    int bo = w.place(E_BOILER, 5, 3, D_E); w.run(300);
    CHECK(w.entities()[bo].status == MS_NO_FUEL && w.fluidProduced[F_STEAM] == 0);
  }
  { // pumpjack: needs an oil spot and power, yield sets the rate, the field slowly depletes
    World w(40, 8, 1); w.testOnlyFreePower(true);
    w.player.inv.add(I_ITEM_PUMPJACK, 1); w.setPlayerPos(2.5f, 6.5f);
    CHECK(w.placeStatus(E_PUMPJACK, 5, 3) == World::PLACE_NEEDS_OIL);
    w.tile(5, 3).oil = 200;
    CHECK(w.placeStatus(E_PUMPJACK, 5, 3) == World::PLACE_OK);
    int pj = w.place(E_PUMPJACK, 4, 2, D_E);                                       // centre tile (5,3)
    for (int x = 7; x < 9; x++) w.place(E_PIPE, x, 3, D_E);
    int tk = w.place(E_TANK, 9, 2, D_E);
    w.run(60 * 10);
    long long crude = w.entities()[tk].fl[0] / 1000 + w.entities()[pj].fl[0] / 1000;
    printf("pumpjack at 200%%: %lld crude in 10 s (nominal 200)\n", crude);
    CHECK(crude >= 190 && crude <= 205);
    CHECK(w.tile(5, 3).oil == 200);
    w.run(60 * 160);                                                              // > 3000 units pumped -> -1 %
    CHECK(w.tile(5, 3).oil == 199);
    w.tile(5, 3).oil = 20; w.entities()[pj].pumped = 2999999; w.run(600); CHECK(w.tile(5, 3).oil == 20);   // never below 20 %
    World d(10, 6, 1); int pj2 = d.place(E_PUMPJACK, 4, 2, D_E); d.run(10); CHECK(d.entities()[pj2].status == MS_NO_ORE);
    World np(10, 6, 1); np.tile(5, 3).oil = 100; int pj3 = np.place(E_PUMPJACK, 4, 2, D_E); np.run(10); CHECK(np.entities()[pj3].status == MS_NO_POWER);
  }
  { // offshore pump needs water behind it
    World w(20, 6, 1); w.setPlayerPos(2.5f, 5.5f); w.player.inv.add(I_ITEM_OFFSHORE_PUMP, 2);
    w.tile(3, 2).ground = G_WATER;
    CHECK(w.placeStatus(E_OFFSHORE_PUMP, 4, 2, D_E) == World::PLACE_OK);           // water behind (west)
    CHECK(w.placeStatus(E_OFFSHORE_PUMP, 4, 2, D_W) == World::PLACE_NEEDS_WATER);
  }
  { // port rotation: a refinery facing south takes its inputs on the north side
    World w(20, 20, 1); int r = w.place(E_REFINERY, 5, 5, D_S);
    World::PortPos pp[8]; int n = w.portsOf(w.entities()[r], pp);
    CHECK(n == 5);
    CHECK(pp[0].box == 0 && pp[0].ix == 7 && pp[0].iy == 5 && pp[0].ox == 7 && pp[0].oy == 4);
    CHECK(pp[2].box == 2 && pp[2].ix == 7 && pp[2].iy == 7 && pp[2].ox == 7 && pp[2].oy == 8);
    int r2 = w.place(E_REFINERY, 12, 12, D_E); n = w.portsOf(w.entities()[r2], pp);
    CHECK(pp[0].ox == 11 && pp[0].oy == 12 && pp[4].ox == 15 && pp[4].oy == 14);
    int r3 = w.place(E_REFINERY, 1, 12, D_W); n = w.portsOf(w.entities()[r3], pp);
    CHECK(pp[0].ix == 3 && pp[0].iy == 14 && pp[0].ox == 4 && pp[0].oy == 14);        // west -> east
  }
  { // refinery: basic oil processing, exact conversion and conservation
    World w(40, 10, 1); w.testOnlyFreePower(true);
    int src = w.place(E_TANK, 0, 0, D_E);
    w.entities()[src].fl[0] = 20000 * 1000; w.entities()[src].ft[0] = F_CRUDE;      // 20000 units (80 %: a nearly empty tank gives too little pressure to fill a 1000-unit input box)
    w.place(E_PIPE, 3, 1, D_E); w.place(E_PIPE, 4, 1, D_E); w.place(E_PIPE, 4, 0, D_E); w.place(E_PIPE, 5, 0, D_E);   // tank east port -> refinery box 0
    int rf = w.place(E_REFINERY, 6, 0, D_E);
    w.place(E_PIPE, 9, 2, D_E); w.place(E_PIPE, 10, 2, D_E);                         // petroleum out: box 4 inner (8,2) outer (9,2)
    int out = w.place(E_TANK, 11, 1, D_E);
    CHECK(w.entities()[rf].recipe == nullptr && w.fluidCap(w.entities()[rf], 0) == 0);   // no recipe: ports closed
    w.setRecipe(w.entities()[rf], recipeByName("basic-oil-processing"));
    CHECK(w.fluidCap(w.entities()[rf], 0) > 0 && w.fluidCap(w.entities()[rf], 1) == 0 && w.fluidCap(w.entities()[rf], 4) > 0);
    w.run(60 * 60);
    const Entity& R = w.entities()[rf];
    long long cyc = (long long)R.produced;
    printf("refinery: %lld cycles in 60 s, petroleum made %lld, crude used %lld\n", cyc, (long long)w.fluidProduced[F_PETROLEUM] / 1000, (long long)w.fluidConsumed[F_CRUDE] / 1000);
    CHECK(cyc >= 10 && cyc <= 12);
    CHECK(w.fluidProduced[F_PETROLEUM] == (uint64_t)cyc * 45000 && w.fluidConsumed[F_CRUDE] >= (uint64_t)cyc * 100000);
    CHECK(totalFluid(w, F_CRUDE) + (long long)w.fluidConsumed[F_CRUDE] == 20000000LL);       // crude conserved
    CHECK(totalFluid(w, F_PETROLEUM) == (long long)w.fluidProduced[F_PETROLEUM]);
    CHECK(w.entities()[out].ft[0] == F_PETROLEUM && w.entities()[out].fl[0] > 0);
    // recipe change discards fluid inside the machine and re-gates the ports
    w.setRecipe(w.entities()[rf], recipeByName("advanced-oil-processing"));
    CHECK(w.entities()[rf].fl[0] == 0 && w.fluidCap(w.entities()[rf], 1) > 0 && w.fluidCap(w.entities()[rf], 2) > 0);
    w.run(600);
    CHECK(w.entities()[rf].status == MS_NO_INPUT);                                   // no water -> cannot run
  }
  { // advanced oil processing: three outputs, with water
    World w(40, 10, 1); w.testOnlyFreePower(true);
    int rf = w.place(E_REFINERY, 6, 3, D_E); w.setRecipe(w.entities()[rf], recipeByName("advanced-oil-processing"));
    Entity& R = w.entities()[rf]; R.fl[0] = 100000; R.ft[0] = F_CRUDE; R.fl[1] = 50000; R.ft[1] = F_WATER;
    w.run(60 * 6);
    CHECK(R.produced == 1 && R.fl[2] == 25000 && R.ft[2] == F_HEAVY && R.fl[3] == 45000 && R.ft[3] == F_LIGHT && R.fl[4] == 55000 && R.ft[4] == F_PETROLEUM);
    CHECK(R.fl[0] == 0 && R.fl[1] == 0);
  }
  { // chemical plant: plastic from coal + petroleum, an inserter-compatible item output
    World w(30, 8, 1); w.testOnlyFreePower(true);
    int cp = w.place(E_CHEM_PLANT, 8, 2, D_E); Entity& P = w.entities()[cp];
    w.setRecipe(P, recipeByName("plastic-bar"));
    P.inv[0] = {I_COAL, 10}; P.fl[0] = 200000; P.ft[0] = F_PETROLEUM;
    w.run(60 * 10);
    printf("chemical plant: plastic %d after 10 s, coal left %d\n", World::count(P, I_PLASTIC), World::count(P, I_COAL));
    CHECK(World::count(P, I_PLASTIC) == 20 && World::count(P, I_COAL) == 0 && P.fl[0] == 0 && P.produced == 10);   // 10 coal + 200 petroleum -> 20 plastic
    CHECK(w.consumed[I_COAL] == 10 && w.produced[I_PLASTIC] == 20);
    P.inv[3] = Stack(); w.setRecipe(P, recipeByName("sulfur")); P.fl[0] = 60000; P.ft[0] = F_WATER; P.fl[1] = 60000; P.ft[1] = F_PETROLEUM;
    w.run(60 * 3); CHECK(World::count(P, I_SULFUR) == 4 && P.fl[0] == 0);
    w.setRecipe(P, recipeByName("lubricant")); P.fl[0] = 30000; P.ft[0] = F_HEAVY; w.run(60 * 4);
    CHECK(P.ft[2] == F_LUBRICANT && P.fl[2] == 30000 && P.fl[0] == 0);
    P.inv[3] = Stack(); w.setRecipe(P, recipeByName("solid-fuel-from-petroleum-gas")); P.fl[0] = 40000; P.ft[0] = F_PETROLEUM; w.run(60 * 5);
    CHECK(World::count(P, I_SOLID_FUEL) == 2);
    CHECK(itemDef(I_SOLID_FUEL).fuelMJ == 12);
  }
  { // fluid recipe in an assembler: express belt needs lubricant through the assembler's port
    World w(30, 8, 1); w.testOnlyFreePower(true);
    int as = w.place(E_ASSEMBLER, 8, 2, D_E); Entity& A = w.entities()[as];
    w.setRecipe(A, recipeByName("express-transport-belt"));
    A.inv[0] = {I_IRON_GEAR, 30}; A.inv[1] = {I_ITEM_FAST_BELT, 3};
    w.run(300); CHECK(World::count(A, I_ITEM_EXPRESS_BELT) == 0 && A.status == MS_NO_INPUT);   // no lubricant yet
    A.fl[0] = 100000; A.ft[0] = F_LUBRICANT; w.run(60 * 8);
    CHECK(World::count(A, I_ITEM_EXPRESS_BELT) == 3 && A.fl[0] == 40000);
    bool hand = false; for (auto* r : handRecipes()) if (r == recipeByName("express-transport-belt") || r->nFin) hand = true;
    CHECK(!hand);                                                                    // fluid recipes are not hand-craftable
    CHECK(handRecipes().size() > 20);
    // an assembler with a plain recipe has closed fluid ports
    w.setRecipe(A, recipeByName("iron-gear")); CHECK(w.fluidCap(A, 0) == 0);
  }
  { // a pipe touching a machine only connects at a real port
    World w(30, 10, 1); int rf = w.place(E_REFINERY, 6, 3, D_E); w.setRecipe(w.entities()[rf], recipeByName("basic-oil-processing"));
    int p1 = w.place(E_PIPE, 5, 3, D_E);   // box 0 port
    int p2 = w.place(E_PIPE, 5, 5, D_E);   // box 1 port outer tile, but box 1 is closed in this recipe
    int p3 = w.place(E_PIPE, 5, 4, D_E);   // beside the machine but not on a port
    bool l1 = false, l2 = false;
    for (auto& l : w.fluidLinks()) { if ((l.a == rf && l.b == p1) || (l.b == rf && l.a == p1)) l1 = true; if ((l.a == rf && l.b == p2) || (l.b == rf && l.a == p2)) l2 = true; }
    CHECK(l1 && l2);   // a link exists to the port tile ...
    CHECK(w.fluidCap(w.entities()[rf], 1) == 0 && !(w.pipeMask(w.entities()[p2]) & (1u << D_E)));   // ... but a closed port is not drawn/used
    CHECK(!(w.pipeMask(w.entities()[p3]) & (1u << D_E)) && (w.pipeMask(w.entities()[p1]) & (1u << D_E)));
  }
  { // interact: refinery / chem plant cycle only their own recipes; boiler takes fuel
    World w(30, 10, 1); w.setPlayerPos(12.5f, 8.5f); w.player.giveStarterKit(false); w.player.inv.add(I_COAL, 20);
    int rf = w.place(E_REFINERY, 6, 3, D_E), cp = w.place(E_CHEM_PLANT, 12, 3, D_E), bo = w.place(E_BOILER, 18, 3, D_E);
    CHECK(w.playerInteract(6, 3) && w.entities()[rf].recipe && w.entities()[rf].recipe->cat == RC_REFINE);
    CHECK(w.playerInteract(6, 3) && std::string(w.entities()[rf].recipe->name) == "advanced-oil-processing");
    CHECK(w.playerInteract(6, 3) && std::string(w.entities()[rf].recipe->name) == "basic-oil-processing");
    CHECK(w.playerInteract(12, 3) && w.entities()[cp].recipe && w.entities()[cp].recipe->cat == RC_CHEM);
    CHECK(w.playerInteract(18, 3) && w.entities()[bo].inv[0].n == 5);
  }
  { // determinism with a live fluid system
    auto build = [](World& w) {
      w.testOnlyFreePower(true); w.tile(0, 2).ground = G_WATER; w.place(E_OFFSHORE_PUMP, 1, 2, D_E);
      for (int x = 2; x < 9; x++) w.place(E_PIPE, x, 2, D_E);
      int tk = w.place(E_TANK, 9, 1, D_E); (void)tk;
      w.tile(14, 3).oil = 150; w.place(E_PUMPJACK, 13, 2, D_E);
      int cp = w.place(E_CHEM_PLANT, 20, 1, D_E); w.setRecipe(w.entities()[cp], recipeByName("sulfur"));
    };
    World a(40, 8, 3), b(40, 8, 3); build(a); build(b); a.run(5000); b.run(5000);
    CHECK(a.checksum() == b.checksum());
  }
  { // worldgen: oil fields exist, sit on dry land, one is near spawn
    World w(256, 256, 11); w.generate();
    int total = 0, near = 0; bool bad = false;
    for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {
      const Tile& t = w.tile(x, y);
      if (!t.oil) continue;
      total++; if (t.ground == G_WATER || t.ore != I_NONE || t.oil < 100 || t.oil > 300) bad = true;
      if (std::hypot(x - 128.0, y - 128.0) < 40) near++;
    }
    printf("oil spots: %d total, %d within 40 tiles of spawn\n", total, near);
    CHECK(total >= 6 && near >= 3 && !bad);
    World w2(256, 256, 11); w2.generate(); CHECK(w.checksum() == w2.checksum());
  }

  // ================================================================ Phase 6: trains
  auto railLine = [](World& w, int x0, int y0, int x1, int y1) {
    for (int y = std::min(y0, y1); y <= std::max(y0, y1); y++) for (int x = std::min(x0, x1); x <= std::max(x0, x1); x++) if (!w.entityAt(x, y)) w.place(E_RAIL, x, y, D_E);
  };
  auto railLoop = [&](World& w, int x0, int y0, int x1, int y1) { railLine(w, x0, y0, x1, y0); railLine(w, x0, y1, x1, y1); railLine(w, x0, y0, x0, y1); railLine(w, x1, y0, x1, y1); };
  auto stopAt = [](World& w, int x, int y, int id) { w.remove(x, y); int s = w.place(E_TRAIN_STOP, x, y, D_E); w.entities()[s].station = (uint8_t)id; return s; };
  auto makeTrain = [](World& w, int x, int y, Dir d, int wagons, uint8_t mode, int coal) {
    w.placeCar(E_LOCOMOTIVE, x, y, d);
    for (int i = 0; i < wagons; i++) w.placeCar(E_CARGO_WAGON, x, y, d);
    Train& t = w.trains().back(); t.cars[0].inv[0] = {I_COAL, (uint16_t)coal};
    w.setTrainMode(t, mode); return (int)w.trains().size() - 1;
  };
  { // rail graph basics + a train that visits two stations in order, stopping exactly on the stop tile
    World w(30, 10, 1); w.testOnlyFreePower(true); railLoop(w, 1, 1, 21, 8);
    stopAt(w, 11, 1, 1); stopAt(w, 11, 8, 2);
    CHECK(w.railMask(5, 1) == ((1u << D_E) | (1u << D_W)) && w.railMask(1, 1) == ((1u << D_E) | (1u << D_S)));
    makeTrain(w, 6, 1, D_E, 2, TM_TIME, 5);
    std::vector<int> seq; int prevState = -1; float vmax = 0; int dockTicks = 0; bool exact = true; std::vector<int> docks;
    for (int tk = 0; tk < 60 * 120; tk++) {
      w.step(); const Train& t = w.trains()[0]; vmax = std::max(vmax, t.speed);
      if (t.state == TS_DOCKED) dockTicks++;
      if (t.state == TS_DOCKED && prevState != TS_DOCKED) {
        seq.push_back(t.lastStation);
        const Entity* se = w.entityAt(t.trail[0].x, t.trail[0].y);
        if (!se || se->kind != E_TRAIN_STOP || se->station != t.lastStation || std::fabs(t.headOff - 0.5f) > 1e-3f || t.speed != 0) exact = false;
      }
      if (prevState == TS_DOCKED && t.state != TS_DOCKED) docks.push_back(dockTicks), dockTicks = 0;
      prevState = t.state;
    }
    printf("train loop: stations visited in 120 s:"); for (int s : seq) printf(" %d", s); printf("  vmax %.1f tiles/s, fuel burned %.1f MJ\n", vmax * 60, w.trainFuelMJ);
    CHECK(seq.size() >= 4 && seq[0] == 1 && seq[1] == 2 && seq[2] == 1 && seq[3] == 2);
    CHECK(exact);
    CHECK(vmax <= 0.2f + 1e-6f && vmax > 0.1f);   // 20-tile hops: it never reaches the 12 tiles/s cap, but must not exceed it
    for (int d : docks) CHECK(d >= 300);                                            // waited the full 5 s
    CHECK(w.trainOverlaps == 0);
    CHECK(w.consumed[I_COAL] >= 1 && w.trainFuelMJ > 1 && w.trainFuelMJ <= w.consumed[I_COAL] * 4.0 + 0.01);   // burned fuel was consumed fuel
  }
  { // cargo: chest -> inserter -> wagon at station 1, wagon -> inserter -> chest at station 2; everything is conserved
    World w(30, 12, 1); w.testOnlyFreePower(true); railLoop(w, 1, 3, 21, 8);
    stopAt(w, 11, 3, 1); stopAt(w, 11, 8, 2);
    int c1 = w.place(E_CHEST, 7, 1, D_E); w.entities()[c1].inv[0] = {I_IRON_PLATE, 40};
    w.place(E_INSERTER, 7, 2, D_S);                                                 // chest (7,1) -> wagon on (7,3)
    int c2 = w.place(E_CHEST, 14, 10, D_E);
    w.place(E_INSERTER, 14, 9, D_S);                                                // wagon on (14,8) -> chest (14,10)
    makeTrain(w, 6, 3, D_E, 2, TM_IDLE, 5);
    w.run(60 * 300);
    int plates = World::count(w.entities()[c2], I_IRON_PLATE);
    int inWagons = 0; for (auto& c : w.trains()[0].cars) inWagons += World::count(c, I_IRON_PLATE);
    int hands = 0; for (auto& e : w.entities()) if (e.alive && isInserter(e.kind) && e.hand == I_IRON_PLATE) hands++;
    printf("cargo run: %d plates delivered, %d still in wagons, %d in chest 1, %d in hands\n", plates, inWagons, World::count(w.entities()[c1], I_IRON_PLATE), hands);
    CHECK(plates == 40 && World::count(w.entities()[c1], I_IRON_PLATE) == 0 && inWagons == 0 && hands == 0);
    CHECK(w.trainOverlaps == 0);
  }
  { // no fuel -> no movement; fuel it and it goes (burns exactly what it uses)
    World w(30, 10, 1); railLoop(w, 1, 1, 21, 8); stopAt(w, 11, 1, 1);
    int ti = makeTrain(w, 6, 1, D_E, 1, TM_TIME, 0);
    w.run(600); CHECK(w.trains()[ti].speed == 0 && w.trains()[ti].headOff == 0.5f && w.trains()[ti].state == TS_NO_FUEL);
    w.trains()[ti].cars[0].inv[0] = {I_COAL, 3}; w.run(60 * 20);
    CHECK(w.trains()[ti].lastStation == 1 && w.trains()[ti].state == TS_DOCKED);
    CHECK(w.consumed[I_COAL] >= 1);
  }
  { // two trains on one loop never share a tile; the one behind waits at the station
    World w(30, 10, 1); w.testOnlyFreePower(true); railLoop(w, 1, 1, 25, 8); stopAt(w, 13, 1, 1); stopAt(w, 13, 8, 2);
    makeTrain(w, 8, 1, D_E, 1, TM_TIME, 5);
    // second train further back on the same loop (placed on the bottom run heading west)
    makeTrain(w, 20, 8, D_W, 1, TM_TIME, 5);
    int docked[2] = {0, 0}; int blocked = 0;
    for (int tk = 0; tk < 60 * 180; tk++) { w.step(); for (int i = 0; i < 2; i++) { if (w.trains()[i].state == TS_DOCKED) docked[i]++; if (w.trains()[i].state == TS_BLOCKED) blocked++; } }
    printf("two trains: docked ticks %d / %d, blocked ticks %d, overlaps %llu\n", docked[0], docked[1], blocked, (unsigned long long)w.trainOverlaps);
    CHECK(w.trainOverlaps == 0 && docked[0] > 0 && docked[1] > 0);
  }
  { // dead ends: the train reverses to reach a station behind it, and shuttles
    World w(40, 4, 1); w.testOnlyFreePower(true); railLine(w, 1, 1, 34, 1); stopAt(w, 4, 1, 1); stopAt(w, 30, 1, 2);
    makeTrain(w, 12, 1, D_E, 2, TM_TIME, 5);
    std::vector<int> seq; int prev = -1; bool exact = true;
    for (int tk = 0; tk < 60 * 150; tk++) {
      w.step(); const Train& t = w.trains()[0];
      if (t.state == TS_DOCKED && prev != TS_DOCKED) { seq.push_back(t.lastStation); const Entity* se = w.entityAt(t.trail[0].x, t.trail[0].y); if (!se || se->kind != E_TRAIN_STOP || se->station != t.lastStation || std::fabs(t.headOff - 0.5f) > 1e-3f) exact = false; }
      prev = t.state;
    }
    printf("shuttle on a dead-end line:"); for (int s : seq) printf(" %d", s); printf("\n");
    CHECK(seq.size() >= 4 && seq[0] == 1 && seq[1] == 2 && seq[2] == 1 && seq[3] == 2 && exact);
  }
  { // junction routing: a Y chooses the branch that leads to the target station
    World w(40, 12, 1); w.testOnlyFreePower(true);
    railLine(w, 1, 8, 10, 8); railLine(w, 10, 2, 10, 8); railLine(w, 10, 2, 22, 2); railLine(w, 11, 8, 22, 8);
    stopAt(w, 20, 2, 1); stopAt(w, 20, 8, 2);
    makeTrain(w, 6, 8, D_E, 1, TM_TIME, 5);
    std::vector<int> seq; int prev = -1;
    for (int tk = 0; tk < 60 * 120; tk++) { w.step(); const Train& t = w.trains()[0]; if (t.state == TS_DOCKED && prev != TS_DOCKED) seq.push_back(t.lastStation); prev = t.state; }
    printf("Y junction:"); for (int s : seq) printf(" %d", s); printf("\n");
    CHECK(seq.size() >= 4 && seq[0] == 1 && seq[1] == 2 && seq[2] == 1 && seq[3] == 2);
  }
  { // player rules: placement, coupling, removal, interaction
    World w(40, 8, 1); w.setPlayerPos(14.5f, 5.5f); railLine(w, 5, 2, 30, 2); stopAt(w, 20, 2, 1);
    w.player.inv.add(I_ITEM_LOCOMOTIVE, 2); w.player.inv.add(I_ITEM_WAGON, 3); w.player.inv.add(I_COAL, 20); w.player.inv.add(I_ITEM_RAIL, 5);
    CHECK(w.placeStatus(E_LOCOMOTIVE, 14, 4, D_E) == World::PLACE_NEEDS_TRACK);                 // no rail there
    CHECK(w.placeStatus(E_LOCOMOTIVE, 6, 2, D_E) == World::PLACE_NEEDS_TRACK);                  // not enough track behind
    CHECK(w.placeStatus(E_CARGO_WAGON, 14, 2, D_E) == World::PLACE_NEEDS_TRACK);                // no train to join
    CHECK(w.placeStatus(E_LOCOMOTIVE, 14, 2, D_E) == World::PLACE_OK && w.playerPlace(E_LOCOMOTIVE, 14, 2, D_E));
    CHECK(w.trains().size() == 1 && w.player.inv.count(I_ITEM_LOCOMOTIVE) == 1);
    CHECK(w.placeStatus(E_LOCOMOTIVE, 14, 2, D_E) == World::PLACE_NEEDS_TRACK);                 // occupied by the first train
    CHECK(w.playerPlace(E_CARGO_WAGON, 14, 2, D_E) && w.trains()[0].cars.size() == 2 && w.trains()[0].cars[1].kind == E_CARGO_WAGON);
    CHECK(w.playerPlace(E_CARGO_WAGON, 14, 2, D_E) && w.trains()[0].cars.size() == 3);
    CHECK(!w.playerRemove(14, 2) && w.player.msg == M_TRAIN_TAIL);                               // rail under a train
    const CarPose p0 = w.carPose(w.trains()[0], 0);
    CHECK(std::fabs(p0.x - 13.5f) < 0.05f && std::fabs(p0.y - 2.5f) < 0.05f);                  // lead car centred 1 tile behind the head
    // fuel the locomotive, then cycle its mode
    CHECK(w.playerInteract(13, 2) && w.trains()[0].cars[0].inv[0].n == 5 && w.trains()[0].mode == TM_MANUAL);
    CHECK(w.playerInteract(13, 2) && w.trains()[0].mode == TM_TIME);                              // full: A cycles the mode
    w.setTrainMode(w.trains()[0], TM_MANUAL);
    // wagon contents can be looted; a middle car cannot be removed, the tail can
    World::insertInto(w.trains()[0].cars[2], I_IRON_PLATE, 30);
    CHECK(!w.playerRemove(w.carPose(w.trains()[0], 1).x, w.carPose(w.trains()[0], 1).y));
    int tx = (int)w.carPose(w.trains()[0], 2).x, ty = (int)w.carPose(w.trains()[0], 2).y;
    CHECK(w.playerRemove(tx, ty) && w.trains()[0].cars.size() == 2 && w.player.inv.count(I_IRON_PLATE) == 30 && w.player.inv.count(I_ITEM_WAGON) == 2);
    { World v(20, 6, 1); v.setPlayerPos(5.5f, 3.5f); railLine(v, 2, 2, 12, 2); v.player.inv.add(I_ITEM_TRAIN_STOP, 1);
      CHECK(v.placeStatus(E_TRAIN_STOP, 6, 2, D_E) == World::PLACE_OK && v.playerPlace(E_TRAIN_STOP, 6, 2, D_E) && v.entityAt(6, 2)->kind == E_TRAIN_STOP && v.player.inv.count(I_ITEM_RAIL) == 1); }
    // train stop number cycles; rails can be removed once the train is gone
    CHECK(w.playerInteract(20, 2) && w.entityAt(20, 2)->station == 2);
    CHECK(w.playerRemove((int)w.carPose(w.trains()[0], 1).x, (int)w.carPose(w.trains()[0], 1).y) && w.playerRemove((int)w.carPose(w.trains()[0], 0).x, (int)w.carPose(w.trains()[0], 0).y) && w.trains().empty());
    CHECK(w.playerRemove(14, 2) && w.entityAt(14, 2) == nullptr);
  }
  { // trains are deterministic
    auto build = [&](World& w) { w.testOnlyFreePower(true); railLoop(w, 1, 1, 21, 8); stopAt(w, 11, 1, 1); stopAt(w, 11, 8, 2); makeTrain(w, 6, 1, D_E, 2, TM_TIME, 5); makeTrain(w, 16, 8, D_W, 1, TM_TIME, 5); };
    World a(30, 10, 5), b(30, 10, 5); build(a); build(b); a.run(20000); b.run(20000);
    CHECK(a.checksum() == b.checksum() && a.trains()[0].headOff == b.trains()[0].headOff);
  }
  { // ---- Phase 7: pollution
    World w(64, 64, 1); w.testOnlyFreePower(true);
    for (int k = 0; k < 5; k++) {
      for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) { Tile& tl = w.tile(4 + k * 3 + i, 4 + j); tl.ore = I_IRON_ORE; tl.oreAmount = 5000; }
      int d = w.place(E_BURNER_DRILL, 4 + k * 3, 4, D_S); w.entities()[d].inv[0] = {I_COAL, 50};
    }
    w.run(60 * 60);
    CHECK(w.pollutionMade > 40 && w.pollutionMade < 70);                         // 5 drills * 12/min for ~1 min
    CHECK(w.pollutionAt(5, 5) > 0);
    World d(64, 64, 1); d.addPollution(8, 8, 2000);
    d.run(60 * 30);
    CHECK(d.pollutionAt(8, 8) > 0 && d.pollutionAt(24, 8) > 0 && d.pollutionAt(8, 24) > 0);   // diffused to neighbouring chunks
    CHECK(d.pollutionTotal() < 2000 && d.pollutionTotal() > 1000);                  // forests / grass absorb slowly, nothing is created
    float prev = d.pollutionTotal(); d.run(60 * 600); CHECK(d.pollutionTotal() < prev);
    World e(64, 64, 1); e.run(600); CHECK(e.pollutionTotal() == 0.0f);                // nothing working -> no pollution
  }
  { // ---- nests, crawlers, turrets
    int wallHurt = 0;
    auto raid = [&](bool defended, bool walls, int* kills, int* ammoLeft, bool* targetAlive, int* lost) {
      World w(80, 40, 3); w.testOnlyFreePower(true);
      for (auto& tl : w.entities()) (void)tl;
      int nest = w.place(E_NEST, 8, 18, D_E); CHECK(nest >= 0);
      int drill = w.place(E_BURNER_DRILL, 60, 18, D_E); CHECK(drill >= 0);
      int turrets[2] = {-1, -1};
      if (defended) { turrets[0] = w.place(E_GUN_TURRET, 55, 16, D_E); turrets[1] = w.place(E_GUN_TURRET, 55, 21, D_E); for (int tI : turrets) w.entities()[tI].inv[0] = {I_AMMO, 20}; }
      if (walls) for (int y = 14; y < 26; y++) w.place(E_WALL, 52, y, D_E);
      for (int s = 0; s < 40; s++) { w.addPollution(8, 18, 300); w.run(60); }
      w.run(60 * 60);
      *kills = (int)w.kills; *targetAlive = w.entities()[drill].alive && w.entities()[drill].kind == E_BURNER_DRILL;
      *ammoLeft = 0; if (defended) for (int tI : turrets) *ammoLeft += w.entities()[tI].inv[0].n;
      *lost = (int)w.structuresLost;
      wallHurt = 0; if (walls) for (int y = 14; y < 26; y++) { const Entity* we = w.entityAt(52, y); if (!we || we->hp < 350.0f) wallHurt++; }
    };
    int k0, a0, l0; bool alive0; raid(false, false, &k0, &a0, &alive0, &l0);
    printf("raid undefended: %d kills, drill %s, %d structures lost\n", k0, alive0 ? "alive" : "destroyed", l0);
    CHECK(!alive0 && k0 == 0);                                                      // nobody shoots back: the polluter is eaten
    int k1, a1, l1; bool alive1; raid(true, false, &k1, &a1, &alive1, &l1);
    printf("raid defended by 2 turrets: %d kills, drill %s, ammo left %d/40, %d structures lost\n", k1, alive1 ? "alive" : "destroyed", a1, l1);
    CHECK(alive1 && k1 >= 10 && a1 < 40 && l1 == 0);
    int k2, a2, l2; bool alive2; raid(true, true, &k2, &a2, &alive2, &l2);
    printf("raid with wall + turrets: %d kills, drill %s, %d structures lost\n", k2, alive2 ? "alive" : "destroyed", l2);
    CHECK(alive2 && k2 >= 10);
    int k3, a3, l3; bool alive3; raid(false, true, &k3, &a3, &alive3, &l3);
    printf("raid against a wall, no turrets: drill %s, %d wall tiles damaged or lost, %d structures lost\n", alive3 ? "alive" : "destroyed", wallHurt, l3);
    CHECK(!alive3 && wallHurt >= 1);                                                // they chew into the wall on the way to the polluter
  }
  { // ---- engineer: pistol, damage, death
    World w(60, 40, 1); w.setPlayerPos(30.5f, 20.5f);
    Enemy& a = w.spawnEnemy(34, 20.5f, 0, -1); a.state = 2;
    w.run(120);
    CHECK(w.player.health < 250 && w.kills == 0);                                   // no ammo: the crawler bites
    w.player.inv.add(I_AMMO, 3); w.run(240);
    CHECK(w.kills == 1 && w.enemies().empty() && w.player.inv.count(I_AMMO) == 2 && w.player.bullets < 10);   // one magazine loaded, three shots fired
    World d(60, 40, 1); d.setPlayerPos(30.5f, 20.5f); d.player.health = 5;
    for (int i = 0; i < 3; i++) { Enemy& m = d.spawnEnemy(31.0f, 20.5f + i * 0.2f, 1, -1); m.state = 2; }
    d.run(120);
    CHECK(d.player.deaths == 1 && d.player.health > 0 && d.player.invuln > 0 && std::fabs(d.player.x - 30.0f) < 0.01f && d.player.msg == M_DIED);
    CHECK(std::fabs(d.player.deathX - 30.5f) < 0.6f && std::fabs(d.player.deathY - 20.5f) < 0.6f && d.player.deathTick > 0);   // the corpse position is recorded for the renderer
    { World v(60, 40, 1); v.testOnlyFreePower(true); v.place(E_FURNACE, 29, 19, D_E); v.place(E_CHEST, 31, 20, D_E);   // the centre tile (30,20) is inside a furnace
      v.setPlayerPos(10.5f, 10.5f); v.player.health = 1; Enemy& m = v.spawnEnemy(10.7f, 10.5f, 1, -1); m.state = 2; v.run(60);
      CHECK(v.player.deaths == 1 && !v.boxBlocked(v.player.x, v.player.y)); v.input.mx = 1; v.run(30); CHECK(v.player.x > 30.3f || v.player.y != 20.0f); }
    World h(60, 40, 1); h.setPlayerPos(30.5f, 20.5f); h.player.health = 100; h.run(60 * 12);
    CHECK(h.player.health > 100);                                                   // slow regeneration when nothing hurts
  }
  { // ---- turret feeding and player rules
    World w(40, 20, 1); w.testOnlyFreePower(true); w.setPlayerPos(10.5f, 10.5f);
    w.player.inv.add(I_ITEM_TURRET, 2); w.player.inv.add(I_AMMO, 30); w.player.inv.add(I_ITEM_WALL, 3);
    CHECK(w.playerPlace(E_GUN_TURRET, 12, 10, D_E) && w.playerPlace(E_WALL, 15, 10, D_E));
    CHECK(w.entityAt(12, 10)->hp == 400.0f && w.entityAt(15, 10)->hp == 350.0f);
    CHECK(w.playerInteract(12, 10) && w.entityAt(12, 10)->inv[0].n == 20 && w.player.inv.count(I_AMMO) == 10);
    int c = w.place(E_CHEST, 4, 4, D_E); w.entities()[c].inv[0] = {I_AMMO, 40};
    w.place(E_INSERTER, 5, 4, D_E); int t2 = w.place(E_GUN_TURRET, 6, 4, D_E);
    w.run(60 * 30); CHECK(w.entities()[t2].inv[0].n >= 10 && w.entities()[t2].inv[0].n <= 20);   // an inserter keeps a turret topped up
    int nest = w.place(E_NEST, 25, 12, D_E); w.setPlayerPos(24.5f, 14.5f);
    CHECK(!w.playerRemove(25, 12) && w.entities()[nest].alive);                    // nests cannot be deconstructed
    Entity* tw = w.entityAt(15, 10); CHECK(w.damageStructure(w.tile(15, 10).ent, 100) && tw->hp == 250.0f);
    CHECK(!w.damageStructure(w.tile(15, 10).ent, 1000) && w.entityAt(15, 10) == nullptr && w.structuresLost == 1);
    w.playerPlace(E_GUN_TURRET, 20, 14, D_E);   // the engineer attacks nests with turrets: a nest is destroyed by damage and counted
    CHECK(!w.damageStructure(nest, 1000) && w.nestsDestroyed == 1);
  }
  { // ---- world generation places nests away from the spawn; combat is deterministic
    World g(160, 160, 1337); g.generate();
    int n = 0; bool far = true;
    for (auto& e : g.entities()) if (e.alive && e.kind == E_NEST) { n++; if (std::hypot(e.x - 80.0, e.y - 80.0) < 50) far = false; }
    printf("generated nests: %d\n", n);
    CHECK(n >= 4 && far);
    World q(160, 160, 1337); q.enemiesOn = false; q.generate(); int m = 0; for (auto& e : q.entities()) if (e.alive && e.kind == E_NEST) m++;
    CHECK(m == 0);
    auto build = [&](World& w) { w.testOnlyFreePower(true); w.place(E_NEST, 8, 18, D_E); w.place(E_BURNER_DRILL, 40, 18, D_E); int tt = w.place(E_GUN_TURRET, 36, 18, D_E); w.entities()[tt].inv[0] = {I_AMMO, 20}; for (int s = 0; s < 30; s++) { w.addPollution(8, 18, 300); w.run(60); } w.run(60 * 40); };
    World a(60, 40, 9), b(60, 40, 9); build(a); build(b);
    CHECK(a.checksum() == b.checksum() && a.kills == b.kills && a.kills > 0);
  }
  { // ---- a mid-size base far from a nest: does pollution travel there, and does a raid eventually start?
    World w(112, 40, 5); w.testOnlyFreePower(true);
    for (int k = 0; k < 20; k++) {
      const int bx = 6 + (k % 5) * 3, by = 4 + (k / 5) * 3;
      for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) { Tile& tl = w.tile(bx + i, by + j); tl.ore = I_IRON_ORE; tl.oreAmount = 1000000; }
      int d = w.place(E_BURNER_DRILL, bx, by, D_S); w.entities()[d].inv[0] = {I_COAL, 60000};   // direct fill: this test is about pollution, not fuel logistics
    }
    int nest = w.place(E_NEST, 70, 14, D_E); CHECK(nest >= 0);   // 55 tiles from the drills
    int first = -1; float maxNest = 0; bool medium = false;
    for (int s = 0; s < 3600 && first < 0; s++) {
      w.run(60); maxNest = std::max(maxNest, w.pollutionAt(70, 14));
      for (auto& e : w.enemies()) if (e.state == 1) first = s;
    }
    for (auto& e : w.enemies()) if (e.type == 1) medium = true;
    printf("mid-size base (20 burner drills, 55 tiles from the nest): first raid after %d s, evolution %.3f, medium crawlers %d, pollution near nest %.1f\n", first, w.evolution, medium ? 1 : 0, maxNest);
    CHECK(first >= 0 && first < 30 * 60);
  }
  { // ---- evolution: a heavily polluting base meets medium crawlers within an hour of sustained feeding
    World w(80, 40, 3); w.testOnlyFreePower(true);
    w.place(E_NEST, 8, 18, D_E); w.place(E_BURNER_DRILL, 60, 18, D_E);
    int turrets[3]; for (int k = 0; k < 3; k++) turrets[k] = w.place(E_GUN_TURRET, 55, 12 + k * 6, D_E);
    int mediumSeen = 0; int when = -1;
    for (int s = 0; s < 3600; s++) {
      w.addPollution(8, 18, 120);
      for (int tI : turrets) w.entities()[tI].inv[0] = {I_AMMO, 20};
      w.run(60);
      for (auto& e : w.enemies()) if (e.type == 1 && !mediumSeen) { mediumSeen = 1; when = s; }
    }
    printf("evolution after 1 h of heavy pollution: %.3f, first medium crawler at %d s\n", w.evolution, when);
    CHECK(mediumSeen == 1 && when < 3000 && w.evolution > 0.25f && w.evolution < 1.0f);
  }
  { // ---- artillery
    World w(120, 40, 2); w.testOnlyFreePower(true); w.setPlayerPos(20.5f, 10.5f);
    int nest = w.place(E_NEST, 80, 16, D_E), near = w.place(E_NEST, 100, 30, D_E);   // 55 tiles away and 75 tiles away
    w.player.inv.add(I_ITEM_ARTILLERY, 1); w.player.inv.add(I_SHELL, 6);
    CHECK(w.playerPlace(E_ARTILLERY, 25, 17, D_E)); int art = w.tile(25, 17).ent;
    CHECK(w.entityAt(25, 17)->hp == 500.0f && w.playerInteract(25, 17) && w.entities()[art].inv[0].n == 6);
    Enemy& pack = w.spawnEnemy(82.0f, 17.0f, 0, nest); (void)pack; w.spawnEnemy(83.0f, 17.5f, 0, nest);
    w.run(60 * 12);
    CHECK(!w.entities()[nest].alive && w.nestsDestroyed == 1 && w.entities()[near].alive);   // two shells (160 hp each) take a 300 hp nest; the far one is out of range
    CHECK(w.enemies().empty() && w.kills == 2 && w.entities()[art].inv[0].n == 4);          // splash killed the crawlers around the first impact
    w.run(60 * 20); CHECK(w.entities()[art].inv[0].n == 4 && w.entities()[near].alive);      // nothing left in range: no wasted shells
  }
  { // ---- phase 2: run
    World a(60, 40, 5), b(60, 40, 5), c(60, 40, 5); a.setPlayerPos(10.5f, 20.5f); b.setPlayerPos(10.5f, 20.5f); c.setPlayerPos(10.5f, 20.5f);
    a.input.mx = 1; b.input.mx = 1; b.input.run = true; c.input.mx = 1; c.input.run = true;
    a.run(120); b.run(120); c.run(120);
    float da = a.player.x - 10.5f, db = b.player.x - 10.5f;
    printf("walk %.2f tiles, run %.2f tiles in 2 s\n", da, db);
    CHECK(da > 10 && std::fabs(db / da - PLAYER_RUN_FACTOR) < 0.03f);
    CHECK(b.checksum() == c.checksum() && a.checksum() != b.checksum());   // running is deterministic and part of the state
  }
  { // ---- phase 8: research, modules, beacons
    const auto& T = techs();
    bool tableOk = T.size() >= 20;
    for (int i = 0; i < (int)T.size(); i++) {
      for (int p : T[i].pre) if (p >= i) tableOk = false;                       // prerequisites always come first (no cycles)
      for (const char* n : T[i].unlock) if (n && !recipeByName(n)) { tableOk = false; printf("unknown recipe in tech %s: %s\n", T[i].id, n); }
      if (!T[i].packs[0] || T[i].units == 0 || T[i].sec <= 0) tableOk = false;
    }
    CHECK(tableOk);
    int unlockedBy = 0; for (auto& r : recipes()) if (techUnlockedBy(&r) >= 0) unlockedBy++;
    CHECK(unlockedBy >= 40);
    { // gating: refused until researched, prerequisites enforced
      World w(60, 40, 8); w.researchOn = true; w.setPlayerPos(10.5f, 10.5f);
      w.player.inv.add(I_CIRCUIT, 20); w.player.inv.add(I_IRON_GEAR, 20); w.player.inv.add(I_IRON_PLATE, 20);
      const Recipe* asmR = recipeByName("assembling-machine");
      CHECK(!w.recipeUnlocked(asmR) && !w.playerCraft(*asmR) && w.player.msg == M_LOCKED && w.player.queueN == 0);
      CHECK(!w.startResearch(4) && w.startResearch(0) && w.curTech == 0);          // logistic-science needs automation first
      w.completeTech(0);
      CHECK(w.recipeUnlocked(asmR) && w.playerCraft(*asmR) && w.player.queueN == 1 && w.curTech == -1);
      CHECK(w.startResearch(4) && !w.startResearch(0));                           // done techs cannot be restarted
      World off(60, 40, 8); CHECK(off.recipeUnlocked(asmR));                      // research off = everything available
      // assembler recipe cycling skips locked recipes
      World c(60, 40, 8); c.researchOn = true; c.setPlayerPos(10.5f, 10.5f); c.completeTech(0);
      int a = c.place(E_ASSEMBLER, 10, 12, D_E); CHECK(a >= 0);
      for (int i = 0; i < 40; i++) { c.playerInteract(11, 13); if (c.entities()[a].recipe) CHECK(c.recipeUnlocked(c.entities()[a].recipe)); }
    }
    { // lab: no power -> no progress; powered -> exactly units x seconds; inserter-fed
      World w(60, 40, 9); w.setPlayerPos(10.5f, 10.5f); w.researchOn = true;
      int lab = w.place(E_LAB, 20, 10, D_E); CHECK(lab >= 0);
      World::insertInto(w.entities()[lab], I_RED_SCIENCE, 10);
      CHECK(w.startResearch(0)); w.run(600);
      CHECK(w.techProgress == 0 && w.entities()[lab].status == MS_NO_POWER && w.entities()[lab].inv[0].n == 10);   // unpowered: nothing happens, packs untouched
      World p(60, 40, 9); p.setPlayerPos(10.5f, 10.5f); p.researchOn = true; p.testOnlyFreePower(true);
      int pl = p.place(E_LAB, 20, 10, D_E);
      int ch = p.place(E_CHEST, 18, 11, D_E), ins = p.place(E_INSERTER, 19, 11, D_E); (void)ins;
      World::insertInto(p.entities()[ch], I_RED_SCIENCE, 10);
      p.entities()[pl].inv[0] = Stack();
      CHECK(p.startResearch(0));
      uint64_t done = 0; for (uint64_t i = 0; i < 60 * 130 && !done; i++) { p.step(); if (p.techDone(0)) done = i; }
      printf("automation (10 units x 10 s, one lab, inserter fed) finished after %.1f s\n", done / 60.0);
      CHECK(done >= 60 * 100 && done < 60 * 108 && p.curTech == -1 && p.unitsResearched == 10 && p.consumed[I_RED_SCIENCE] == 10);
    }
    { // modules + beacons on an assembler making gears
      auto gears = [&](int nSpeed, int nProd, int nBeacon, int beaconSpeed) {
        World w(60, 40, 10); w.testOnlyFreePower(true); w.setPlayerPos(20.5f, 20.5f);
        int a = w.place(E_ASSEMBLER, 20, 20, D_E); w.setRecipe(w.entities()[a], recipeByName("iron-gear"));
        w.entities()[a].inv[0] = {I_IRON_PLATE, 100};
        for (int i = 0; i < nSpeed; i++) CHECK(World::insertInto(w.entities()[a], I_SPEED_MODULE, 1) == 1);
        for (int i = 0; i < nProd; i++) CHECK(World::insertInto(w.entities()[a], I_PROD_MODULE, 1) == 1);
        for (int b = 0; b < nBeacon; b++) { int id = w.place(E_BEACON, 24 + b * 3, 20, D_E); CHECK(id >= 0); for (int i = 0; i < beaconSpeed; i++) World::insertInto(w.entities()[id], I_SPEED_MODULE, 1); }
        w.run(60 * (nProd ? 70 : 30));
        const Entity& e = w.entities()[a];
        return std::array<float, 4>{{(float)e.inv[3].n, e.modSpeed, e.modEnergy, (float)e.produced}};
      };
      auto base = gears(0, 0, 0, 0), sp2 = gears(2, 0, 0, 0), pr2 = gears(0, 2, 0, 0), bc = gears(0, 0, 1, 2);
      printf("gears in 30 s: base %.0f, 2 speed modules %.0f, 2 prod modules %.0f, 1 beacon x2 speed %.0f; speed %.2f/%.2f, energy x%.2f\n", base[0], sp2[0], pr2[0], bc[0], sp2[1], bc[1], sp2[2]);
      CHECK(std::fabs(sp2[1] - 0.40f) < 0.001f && std::fabs(sp2[2] - 2.0f) < 0.001f && sp2[0] > base[0] * 1.3f && sp2[0] < base[0] * 1.5f);   // +40 % speed, +100 % energy
      CHECK(std::fabs(bc[1] - 0.20f) < 0.001f && bc[0] > base[0] * 1.1f && bc[0] < base[0] * 1.3f);                                           // beacon: half of 2 x 20 %
      CHECK(pr2[3] == 50 && pr2[0] >= 53 && pr2[0] <= 55 && std::fabs(pr2[1] + 0.10f) < 0.001f);                                            // 50 crafts (100 plates) gave 54 gears: +8 % output, -10 % speed
      // a beacon out of range does nothing; an unpowered one does nothing; prod modules are refused by beacons
      World w(60, 40, 10); w.setPlayerPos(20.5f, 20.5f);
      int a = w.place(E_ASSEMBLER, 20, 20, D_E), far = w.place(E_BEACON, 30, 20, D_E), near = w.place(E_BEACON, 24, 20, D_E);
      CHECK(a >= 0 && far >= 0 && near >= 0);
      CHECK(!w.acceptsItem(w.entities()[near], I_PROD_MODULE) && w.acceptsItem(w.entities()[near], I_SPEED_MODULE));
      for (int b : {far, near}) World::insertInto(w.entities()[b], I_SPEED_MODULE, 2);
      w.run(60); CHECK(w.entities()[a].modSpeed == 0 && w.entities()[near].status == MS_NO_POWER);   // no grid: no effect
      World p(60, 40, 10); p.testOnlyFreePower(true); p.setPlayerPos(20.5f, 20.5f);
      a = p.place(E_ASSEMBLER, 20, 20, D_E); far = p.place(E_BEACON, 30, 20, D_E);
      World::insertInto(p.entities()[far], I_SPEED_MODULE, 2); p.run(60);
      CHECK(p.entities()[a].modSpeed == 0);   // 6 tiles of gap: outside the 3 tile supply area
      p.player.inv.add(I_EFF_MODULE, 1); CHECK(p.playerFitModule(21, 21) && p.entities()[a].inv[5].item == I_EFF_MODULE && p.player.inv.count(I_EFF_MODULE) == 0);
      p.run(20); CHECK(std::fabs(p.entities()[a].modEnergy - 0.7f) < 0.001f);
    }
    { // switching research keeps each tech's progress and abandons in-flight lab units
      World w(60, 40, 12); w.researchOn = true; w.testOnlyFreePower(true); w.setPlayerPos(10.5f, 10.5f);
      int lab = w.place(E_LAB, 20, 10, D_E); World::insertInto(w.entities()[lab], I_RED_SCIENCE, 10);
      w.completeTech(2);   // military
      CHECK(w.startResearch(0)); w.run(60 * 25); CHECK(w.techProgress == 2.0f);   // two 10 s units (the third is in flight)
      CHECK(w.startResearch(1) && w.techProgress == 0 && w.entities()[lab].progress == 0 && w.techProgressOf(0) == 2.0f);
      CHECK(w.startResearch(0) && w.techProgress == 2.0f);   // back: nothing lost
      const int lost = 10 - w.entities()[lab].inv[0].n; CHECK(lost == 3);   // the abandoned unit's pack stays spent
      // a beacon's own energy multiplier (shown in the inspector) does not change what it draws: the draw is fixed at 480 kW (see world_research.cpp)
      int b = w.place(E_BEACON, 30, 10, D_E); World::insertInto(w.entities()[b], I_SPEED_MODULE, 2); w.run(2);
      CHECK(w.entities()[b].modEnergy == 2.0f);
    }
    { // military bonus + determinism
      World a(60, 40, 11), b(60, 40, 11); a.researchOn = b.researchOn = true;
      CHECK(a.turretDamageMul() == 1.0f); a.completeTech(2); a.completeTech(3); CHECK(std::fabs(a.turretDamageMul() - 1.2f) < 1e-6f);
      b.completeTech(2); CHECK(a.checksum() != b.checksum()); b.completeTech(3); CHECK(a.checksum() == b.checksum());
      a.run(600); b.run(600); CHECK(a.checksum() == b.checksum());
    }
  }
  { // ---- phase 9: endgame
    // every building item and science pack can be made from raw resources (fluids assumed available)
    bool have[I_COUNT] = {}; for (ItemId r : {I_IRON_ORE, I_COPPER_ORE, I_COAL, I_STONE, I_WOOD}) have[r] = true;
    for (bool grew = true; grew;) { grew = false; for (auto& r : recipes()) { bool ok = true; for (int i = 0; i < r.nIn; i++) if (!have[r.in[i].item]) ok = false; if (ok) for (int i = 0; i < r.nOut; i++) if (!have[r.out[i].item]) { have[r.out[i].item] = true; grew = true; } } }
    for (int k = 1; k < E_COUNT; k++) { const Proto& pr = kProtos[k]; if (pr.item != I_NONE && !have[pr.item]) { printf("unreachable building item: %s\n", pr.label); CHECK(false); } }
    for (int p = 0; p < NUM_PACKS; p++) CHECK(have[packItem(p)]);
    CHECK(have[I_ROCKET_PART] && have[I_SATELLITE] && have[I_ITEM_SILO]);
    // no research deadlock: the tech that unlocks each pack's recipe is an ancestor of every tech that needs that pack
    const auto& T = techs();
    auto ancestor = [&](int a, int b) { std::vector<int> st{b}; std::vector<bool> seen(T.size(), false); while (!st.empty()) { int c = st.back(); st.pop_back(); for (int pr : T[c].pre) if (pr >= 0 && !seen[pr]) { if (pr == a) return true; seen[pr] = true; st.push_back(pr); } } return false; };
    bool deadlock = false;
    for (int i = 0; i < (int)T.size(); i++) for (int p = 0; p < NUM_PACKS; p++) if (T[i].packs[p]) {
      const Recipe* pr = nullptr; for (auto& r : recipes()) if (r.nOut && r.out[0].item == packItem(p)) pr = &r;
      const int u = pr ? techUnlockedBy(pr) : -1;
      if (u >= 0 && (u == i || !ancestor(u, i))) { printf("tech %s needs a pack whose recipe tech %s is not a prerequisite\n", T[i].id, T[u].id); deadlock = true; }
    }
    CHECK(!deadlock);
    { // every recipe a tech unlocks has ingredients that can be made with only that tech and its ancestors researched
      bool bad = false;
      for (int i = 0; i < (int)T.size(); i++) for (const char* n : T[i].unlock) if (n) {
        const Recipe* r = recipeByName(n);
        for (int k = 0; k < r->nIn; k++) {
          const ItemId it = r->in[k].item; bool producible = false, anyRecipe = false;
          for (auto& q : recipes()) for (int o = 0; o < q.nOut; o++) if (q.out[o].item == it) {
            anyRecipe = true; const int u = techUnlockedBy(&q);
            if (u < 0 || u == i || ancestor(u, i)) producible = true;
          }
          if (anyRecipe && !producible) { printf("tech %s: recipe %s needs %s, whose recipe is researched later\n", T[i].id, n, itemDef(it).name); bad = true; }
        }
      }
      CHECK(!bad);
    }
    { World w(60, 40, 13); w.researchOn = true; CHECK(!w.recipeUnlocked(recipeByName("rocket-part")) && !w.recipeUnlocked(recipeByName("rocket-silo")));
      for (int i = 0; i < 30; i++) w.completeTech(i); CHECK(!w.recipeUnlocked(recipeByName("rocket-silo"))); w.completeTech(30); CHECK(w.recipeUnlocked(recipeByName("rocket-silo"))); }
    for (auto* r : handRecipes()) CHECK(r->out[0].item != I_ROCKET_PART);
    { // a lab runs an all-colour tech only with all five packs
      World w(60, 40, 14); w.researchOn = true; w.testOnlyFreePower(true); for (int i = 0; i < 30; i++) w.completeTech(i);
      int lab = w.place(E_LAB, 20, 10, D_E); CHECK(w.startResearch(30));
      for (int p = 0; p < 4; p++) World::insertInto(w.entities()[lab], packItem(p), 5);
      w.run(60 * 70); CHECK(w.techProgress == 0 && w.entities()[lab].status == MS_NO_INPUT);
      World::insertInto(w.entities()[lab], I_YELLOW_SCIENCE, 5); w.run(60 * 62); CHECK(w.techProgress == 1.0f && w.entities()[lab].inv[4].n == 3);
    }
    { // silo: parts + satellite -> countdown -> ascent -> victory; no satellite = launch without winning; power and parts are required
      auto build = [&](bool free) { World* w = new World(60, 40, 15); if (free) w->testOnlyFreePower(true); w->setPlayerPos(10.5f, 10.5f); return w; };
      std::unique_ptr<World> w(build(true));
      int s = w->place(E_SILO, 15, 10, D_E); CHECK(s >= 0 && w->entityAt(19, 14) && w->entityAt(19, 14) == w->entityAt(15, 10));   // 5x5
      CHECK(!w->startLaunch(17, 12) && w->player.msg == M_SILO_PARTS);
      CHECK(World::insertInto(w->entities()[s], I_ROCKET_PART, 150) == 100 && World::insertInto(w->entities()[s], I_SATELLITE, 1) == 1 && World::insertInto(w->entities()[s], I_SATELLITE, 1) == 0);
      CHECK(w->startLaunch(17, 12) && w->entities()[s].siloState == 1 && w->entities()[s].inv[0].n == 0 && !w->startLaunch(17, 12));
      w->run(LAUNCH_COUNTDOWN_TICKS - 1); CHECK(w->entities()[s].siloState == 1 && !w->won);
      w->run(2); CHECK(w->entities()[s].siloState == 2);
      w->run(LAUNCH_ASCENT_TICKS - 5); CHECK(!w->won && w->rocketsLaunched == 0);
      w->run(10); CHECK(w->won && w->rocketsLaunched == 1 && w->satellitesLaunched == 1 && w->entities()[s].siloState == 0 && w->winTick > 0);
      printf("launch sequence: won at %.1f s after the button\n", w->winTick / 60.0);
      // a second rocket without a satellite does not change the win tick
      const uint64_t wt = w->winTick; World::insertInto(w->entities()[s], I_ROCKET_PART, 100); CHECK(w->startLaunch(17, 12)); w->run(LAUNCH_COUNTDOWN_TICKS + LAUNCH_ASCENT_TICKS + 5);
      CHECK(w->rocketsLaunched == 2 && w->satellitesLaunched == 1 && w->winTick == wt);
      // without power the sequence holds
      std::unique_ptr<World> u(build(false)); int s2 = u->place(E_SILO, 15, 10, D_E);
      World::insertInto(u->entities()[s2], I_ROCKET_PART, 100); World::insertInto(u->entities()[s2], I_SATELLITE, 1);
      CHECK(u->startLaunch(15, 10)); u->run(3000); CHECK(!u->won && u->entities()[s2].siloState == 1 && u->entities()[s2].siloTimer == 0 && u->entities()[s2].status == MS_NO_POWER);
      // determinism
      std::unique_ptr<World> a(build(true)), b(build(true));
      for (World* x : {a.get(), b.get()}) { int id = x->place(E_SILO, 15, 10, D_E); World::insertInto(x->entities()[id], I_ROCKET_PART, 100); World::insertInto(x->entities()[id], I_SATELLITE, 1); x->startLaunch(15, 10); x->run(1000); }
      CHECK(a->checksum() == b->checksum());
      // hand loading from the inventory, then A again launches
      std::unique_ptr<World> h(build(true)); h->place(E_SILO, 15, 10, D_E); h->player.inv.add(I_ROCKET_PART, 100); h->player.inv.add(I_SATELLITE, 1);
      CHECK(h->playerInteract(17, 12) && h->entityAt(17, 12)->inv[0].n == 100 && h->entityAt(17, 12)->inv[1].n == 1 && h->player.inv.count(I_ROCKET_PART) == 0);
      CHECK(h->playerInteract(17, 12) && h->entityAt(17, 12)->siloState == 1);
    }
  }
  { // ---- phase 10: save / load on the rich demo scene (belts, power, fluids, trains, research, enemies, a launch under way)
    auto makeRich = [&]() {
      std::unique_ptr<World> w(new World(160, 160, 4242)); w->generate(); buildFullDemo(*w); buildSkirmish(*w, 80, 80);
      w->researchOn = true; w->completeTech(0); w->completeTech(1); w->completeTech(2); w->startResearch(4);
      w->player.inv.add(I_IRON_PLATE, 30); w->player.inv.add(I_IRON_GEAR, 10);
      w->playerCraft(*recipeByName("iron-gear"));
      w->run(1200); w->startLaunch(g_demoSiloX, g_demoSiloY); w->run(900);   // countdown over, the rocket is climbing
      for (int i = 0; i < 4; i++) w->spawnEnemy(20.5f + i, 20.5f, i & 1, -1);
      w->run(30); return w;
    };
    auto a = makeRich();
    printf("rich world: %zu trains, %zu enemies, pollution %.0f, tech %d, silo state %d\n", a->trains().size(), a->enemies().size(), a->pollutionTotal(), a->curTech, a->entityAt(g_demoSiloX, g_demoSiloY)->siloState);
    CHECK(a->trains().size() >= 1 && a->pollutionTotal() > 0 && a->curTech == 4 && a->entityAt(g_demoSiloX, g_demoSiloY)->siloState == 2 && !a->enemies().empty());
    const std::vector<uint8_t> blob = a->saveBytes();
    printf("save file: %.2f MB (%zu entities slots, %zu trains)\n", blob.size() / 1048576.0, a->entities().size(), a->trains().size());
    World b(10, 10, 1); std::string err;
    CHECK(b.loadBytes(blob.data(), blob.size(), &err) && err.empty());
    CHECK(b.checksum() == a->checksum() && b.width() == 160 && b.tick() == a->tick());
    CHECK(b.saveBytes() == blob);   // a second save is byte-identical: every saved field survived the round trip
    bool same = true; for (int i = 0; i < 12 && same; i++) { a->run(300); b.run(300); same = a->checksum() == b.checksum() && a->enemies().size() == b.enemies().size() && a->kills == b.kills && a->curTech == b.curTech && a->techProgress == b.techProgress; }
    CHECK(same);   // the loaded world keeps evolving exactly like the original (derived caches are pure)
    CHECK(a->saveBytes() == b.saveBytes());
    // refusals leave the target untouched
    const uint64_t before = b.checksum(); std::string e2;
    std::vector<uint8_t> bad = blob; bad[bad.size() / 2] ^= 0x5a;
    CHECK(!b.loadBytes(bad.data(), bad.size(), &e2) && !e2.empty() && b.checksum() == before);
    std::vector<uint8_t> cut(blob.begin(), blob.begin() + blob.size() / 2);
    CHECK(!b.loadBytes(cut.data(), cut.size(), &e2) && b.checksum() == before);
    std::vector<uint8_t> junk(64, 0x41); CHECK(!b.loadBytes(junk.data(), junk.size(), &e2) && b.checksum() == before);
    std::vector<uint8_t> ext = blob; ext.push_back(0); CHECK(!b.loadBytes(ext.data(), ext.size(), &e2) && b.checksum() == before);
    CHECK(!b.loadBytes(blob.data(), 0, &e2) && b.checksum() == before);
    for (size_t cutAt : {size_t(3), size_t(40), size_t(200), blob.size() - 1}) CHECK(!b.loadBytes(blob.data(), cutAt, &e2));   // no crash on any truncation
    printf("sizeof(Entity) = %zu, sizeof(Tile) = %zu\n", sizeof(Entity), sizeof(Tile));
  }

  // ---- Phase 10: procedural audio (host-side checks only: this proves the samples are sane, not how they sound on a device)
  {
    using namespace ff::audio;
    auto stats = [](const std::vector<int16_t>& b, int& peak, double& rms) { peak = 0; double s = 0; for (int16_t x : b) { peak = std::max(peak, (int)std::abs((int)x)); s += (double)x * x; } rms = b.empty() ? 0 : std::sqrt(s / b.size()); };
    // every effect, alone, is audible, bounded, and ends
    for (int s = 0; s < SFX_COUNT; s++) {
      Synth sy(44100); sy.setMusic(false); sy.setVolume(10); sy.play((Sfx)s);
      std::vector<int16_t> b(44100 / 2); sy.render(b.data(), (int)b.size());
      int peak; double rms; stats(b, peak, rms);
      CHECK(peak > 800 && peak < 32000);
      std::vector<int16_t> tail(44100 * 9); sy.render(tail.data(), (int)tail.size());
      CHECK(sy.activeVoices() == 0);
    }
    // all of them at once on a 24-voice mixer: still bounded and no crash
    { Synth sy(44100); sy.setVolume(10); for (int r = 0; r < 4; r++) for (int s = 0; s < SFX_COUNT; s++) sy.play((Sfx)s, 1.0f);
      std::vector<int16_t> b(44100); sy.render(b.data(), (int)b.size()); int peak; double rms; stats(b, peak, rms); CHECK(peak < 32000 && peak > 1000); CHECK(sy.activeVoices() <= 24); }
    // music + ambience on their own: quiet but not silent, and the master volume scales it; volume 0 is exactly silent
    { Synth sy(44100); sy.setVolume(10); sy.setAmbient(1, 0); std::vector<int16_t> b(44100 * 30); sy.render(b.data(), (int)b.size());
      int peak; double rms; stats(b, peak, rms); CHECK(peak > 200 && peak < 12000 && rms > 50);
      Synth lo(44100); lo.setVolume(3); lo.setAmbient(1, 0); std::vector<int16_t> c(44100 * 30); lo.render(c.data(), (int)c.size()); int p2; double r2; stats(c, p2, r2); CHECK(r2 < rms * 0.5 && r2 > 5);
      Synth mu(44100); mu.setVolume(0); mu.play(SFX_VICTORY); std::vector<int16_t> d(44100); mu.render(d.data(), (int)d.size()); int p3; double r3; stats(d, p3, r3); CHECK(p3 == 0);
      Synth hi(44100); hi.setVolume(10); hi.setAmbient(1, 1); std::vector<int16_t> e(44100 * 30); hi.render(e.data(), (int)e.size()); CHECK(e != b); }   // danger changes the music
    // deterministic, independent of the callback block size
    { Synth a(44100), b(44100); a.setVolume(8); b.setVolume(8); a.play(SFX_TECH); b.play(SFX_TECH);
      std::vector<int16_t> x(44100 * 3), y(44100 * 3); a.render(x.data(), (int)x.size());
      for (size_t i = 0; i < y.size();) { size_t n = std::min<size_t>(y.size() - i, 1 + (i * 7919) % 2047); b.render(y.data() + i, (int)n); i += n; }
      CHECK(x == y); }
  }
  printf(fails ? "TESTS FAILED\n" : "ALL TESTS PASSED\n");
  return fails;
}

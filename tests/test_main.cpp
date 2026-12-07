#include "sim/world.h"
#include <cstdio>
#include <vector>
#include <cmath>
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
  printf(fails ? "TESTS FAILED\n" : "ALL TESTS PASSED\n");
  return fails;
}

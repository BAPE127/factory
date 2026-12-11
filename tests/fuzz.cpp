// Seeded fuzz + long-run soak for the simulation. Not part of ff_tests (it is slower): build and run `ff_soak [seeds] [soakMinutes]`.
//  - fuzz:  random place / remove / interact / craft / research / module / movement / enemy spawns, with structural invariants
//           checked after every burst of ticks and a save -> load -> compare round trip every so often;
//  - soak:  the full demo world simulated for N hours of game time twice: same final checksum, invariants hold, save/load round trips.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include "sim/scenarios.h"
#include "sim/world.h"

using namespace ff;

static uint64_t g_rng;
static long g_placed = 0, g_removed = 0, g_interacted = 0, g_crafted = 0, g_researched = 0, g_fitted = 0, g_maxEnts = 0;
static uint32_t rnd() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17; return (uint32_t)(g_rng >> 11); }
static int rr(int n) { return (int)(rnd() % (uint32_t)n); }

static bool finite(float v) { return std::isfinite(v); }

// Structural invariants that must hold at any tick boundary.
static bool invariants(const World& w, std::string& why) {
  char buf[160];
  const auto& es = w.entities();
  int labs = 0, beacons = 0, silos = 0;
  for (size_t i = 0; i < es.size(); i++) {
    const Entity& e = es[i];
    if (!e.alive) continue;
    const Footprint f = footprint(e.kind);
    if (e.kind == E_LAB) labs++; else if (e.kind == E_BEACON) beacons++; else if (e.kind == E_SILO) silos++;
    if (!finite(e.hp) || !finite(e.sat) || !finite(e.charge) || !finite(e.demandKJ)) { std::snprintf(buf, sizeof buf, "entity %zu non-finite state", i); why = buf; return false; }
    for (int dy = 0; dy < f.h; dy++) for (int dx = 0; dx < f.w; dx++) {
      if (!w.inBounds(e.x + dx, e.y + dy) || w.tile(e.x + dx, e.y + dy).ent != (int)i) { std::snprintf(buf, sizeof buf, "entity %zu (kind %d) footprint tile (%d,%d) does not point back", i, (int)e.kind, e.x + dx, e.y + dy); why = buf; return false; }
    }
  }
  for (int y = 0; y < w.height(); y++) for (int x = 0; x < w.width(); x++) {
    const int id = w.tile(x, y).ent;
    if (id < 0) continue;
    if (id >= (int)es.size() || !es[id].alive) { std::snprintf(buf, sizeof buf, "tile (%d,%d) points at dead entity %d", x, y, id); why = buf; return false; }
    const Entity& e = es[id]; const Footprint f = footprint(e.kind);
    if (x < e.x || y < e.y || x >= e.x + f.w || y >= e.y + f.h) { std::snprintf(buf, sizeof buf, "tile (%d,%d) outside footprint of entity %d", x, y, id); why = buf; return false; }
  }
  const Player& p = w.player;
  if (!finite(p.x) || !finite(p.y) || p.x < 0 || p.y < 0 || p.x > w.width() || p.y > w.height() || !finite(p.health)) { why = "player position/health invalid"; return false; }
  for (const Stack& s : p.inv.s) if (s.n < 0) { why = "negative stack"; return false; }
  for (const Enemy& en : w.enemies()) if (!finite(en.x) || !finite(en.y) || !finite(en.hp)) { why = "enemy non-finite"; return false; }
  if (!finite(w.pollutionTotal()) || w.pollutionTotal() < 0) { why = "pollution invalid"; return false; }
  if (!finite(w.evolution) || w.evolution < 0 || w.evolution > 1.0001f) { why = "evolution out of range"; return false; }
  (void)labs; (void)beacons; (void)silos;
  return true;
}

// save -> load into a scratch world -> identical checksum and bytes
static bool roundTrip(const World& w, std::string& why) {
  const std::vector<uint8_t> a = w.saveBytes();
  World b(8, 8, 1); std::string err;
  if (!b.loadBytes(a.data(), a.size(), &err)) { why = "load failed: " + err; return false; }
  if (b.checksum() != w.checksum()) { why = "checksum differs after load"; return false; }
  if (b.saveBytes() != a) { why = "re-save differs"; return false; }
  return true;
}

static int fuzzOne(uint64_t seed, int ops) {
  g_rng = seed * 0x9E3779B97F4A7C15ull + 12345; for (int i = 0; i < 8; i++) rnd();
  auto w = std::make_unique<World>(96, 96, seed);
  w->generate(); w->setPlayerPos(48.5f, 48.5f); w->player.giveStarterKit(true);
  w->researchOn = rr(2) == 0;
  const int nKinds = (int)E_COUNT;
  std::string why;
  for (int op = 0; op < ops; op++) {
    int tx = 0, ty = 0;
    int which = rr(14);
    if ((which >= 5 && which <= 8) || which == 11 || which == 9) {   // aim at something that exists: walk the engineer next to a random live entity
      const auto& es = w->entities(); int tries = 8, pick = -1;
      while (tries-- > 0 && !es.empty()) { const int i = rr((int)es.size()); if (es[i].alive) { pick = i; break; } }
      if (pick >= 0) { w->setPlayerPos(std::clamp(es[pick].x + 0.5f, 1.0f, (float)w->width() - 1), std::clamp(es[pick].y + 2.5f, 1.0f, (float)w->height() - 1)); }
    }
    const int px = (int)w->player.x, py = (int)w->player.y;
    tx = std::clamp(px + rr(13) - 6, 0, w->width() - 1); ty = std::clamp(py + rr(13) - 6, 0, w->height() - 1);
    if ((which >= 5 && which <= 8) || which == 11) { const auto& es = w->entities(); const int i = w->tile(px, std::max(0, py - 2)).ent; if (i >= 0 && es[i].alive) { tx = es[i].x; ty = es[i].y; } }
    switch (which) {
      case 0: case 1: case 2: case 3: case 4: {   // place something (give the item first so the attempt is real)
        const EntityKind k = (EntityKind)(1 + rr(nKinds - 1));
        if (itemForEntity(k) != I_NONE) w->player.inv.add(itemForEntity(k), 2);
        g_placed += w->playerPlace(k, tx, ty, (Dir)rr(4)); break;
      }
      case 5: case 6: g_removed += w->playerRemove(tx, ty); break;
      case 7: case 8: g_interacted += w->playerInteract(tx, ty); break;
      case 9: { const auto& hr = handRecipes(); g_crafted += w->playerCraft(*hr[rr((int)hr.size())]); break; }
      case 10: g_researched += w->startResearch(rr((int)techs().size())); break;
      case 11: g_fitted += w->playerFitModule(tx, ty); break;
      case 12: if (rr(3) == 0) w->setPlayerPos(2.5f + rr(w->width() - 5), 2.5f + rr(w->height() - 5)); break;
      case 13: { Enemy& en = w->spawnEnemy(px + rr(9) - 4 + 0.5f, py + rr(9) - 4 + 0.5f, rr(2), -1); en.state = (uint8_t)rr(3); break; }
    }
    w->input.mx = (rr(3) - 1) * 1.0f; w->input.my = (rr(3) - 1) * 1.0f; w->input.run = rr(2); w->input.mine = rr(3) == 0; w->input.mineX = tx; w->input.mineY = ty;
    if (rr(4) == 0) { for (int i = 1; i < I_COUNT; i++) if (rr(9) == 0) w->player.inv.add((ItemId)i, 20); }   // feed machines, labs, silos
    w->run(1 + rr(150));
    { long n = 0; for (const Entity& e : w->entities()) n += e.alive; g_maxEnts = std::max(g_maxEnts, n); }
    if (!invariants(*w, why)) { std::printf("  seed %llu op %d: %s\n", (unsigned long long)seed, op, why.c_str()); return 1; }
    if (op % 40 == 39 && !roundTrip(*w, why)) { std::printf("  seed %llu op %d: round trip: %s\n", (unsigned long long)seed, op, why.c_str()); return 1; }
  }
  return 0;
}

int main(int argc, char** argv) {
  const int seeds = argc > 1 ? std::atoi(argv[1]) : 24;
  const double soakHours = argc > 2 ? std::atof(argv[2]) : 1.0;
  using clk = std::chrono::steady_clock;
  int bad = 0;
  auto t0 = clk::now();
  for (int s = 1; s <= seeds; s++) bad += fuzzOne((uint64_t)s, 400);
  std::printf("fuzz: %d seeds x 400 ops, %d failed (%.1f s)\n", seeds, bad, std::chrono::duration<double>(clk::now() - t0).count());

  std::printf("fuzz coverage: %ld placed, %ld removed, %ld interactions, %ld crafts, %ld research starts, %ld modules fitted, up to %ld live entities\n", g_placed, g_removed, g_interacted, g_crafted, g_researched, g_fitted, g_maxEnts);
  // soak: the whole demo base for N game hours, twice per configuration (plain, and with a staged raiding party at the walls)
  bool soakOk = true; std::string why;
  for (int cfg = 0; cfg < 2; cfg++) {
    uint64_t sums[2] = {0, 0};
    for (int run = 0; run < 2; run++) {
      t0 = clk::now();
      World w(160, 160, 1337); w.generate(); buildFullDemo(w); if (cfg == 1) buildSkirmish(w, 80, 80);
      w.player.giveStarterKit(true);
      const uint64_t total = (uint64_t)(soakHours * 3600) * TICKS_PER_SEC, chunk = 60ull * TICKS_PER_SEC;
      for (uint64_t t = 0; t < total; t += chunk) {
        w.run(chunk);
        if ((t / chunk) % 10 == 9 && (!invariants(w, why) || !roundTrip(w, why))) { std::printf("  soak cfg %d run %d at %.0f min: %s\n", cfg, run, (t + chunk) / 3600.0, why.c_str()); soakOk = false; break; }
      }
      sums[run] = w.checksum();
      if (!invariants(w, why)) { std::printf("  soak cfg %d run %d final: %s\n", cfg, run, why.c_str()); soakOk = false; }
      int ents = 0; for (const Entity& e : w.entities()) ents += e.alive;
      std::printf("soak %s run %d: %.1f game hours in %.1f s, checksum %016llx, %d entities, %zu enemies, kills %llu, structures lost %llu\n", cfg ? "raid " : "plain", run, soakHours, std::chrono::duration<double>(clk::now() - t0).count(), (unsigned long long)sums[run], ents, w.enemies().size(), (unsigned long long)w.kills, (unsigned long long)w.structuresLost);
    }
    if (sums[0] != sums[1]) { std::printf("  soak cfg %d: the two runs diverged\n", cfg); soakOk = false; }
  }
  const bool ok = bad == 0 && soakOk;
  std::printf(ok ? "SOAK/FUZZ PASSED\n" : "SOAK/FUZZ FAILED\n");
  return ok ? 0 : 1;
}

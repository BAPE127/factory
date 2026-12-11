// Tick-rate benchmarks. (1) factory: 2000 belts + 200 (electric) inserters + chests on a real pole/generator grid, steady state.
// Since Phase 4 inserters need power, so this no longer builds against pre-power revisions.   usage: ff_bench [ticks]
#include "sim/world.h"
#include "sim/scenarios.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
using namespace ff;
int main(int argc, char** argv) {
  const int rows = 100, belts = 20, sp = 2;   // rows are 2 apart so poles fit between them
  World w(belts + 6, rows * sp, 1);
  for (int r = 0; r < rows; r++) {
    int y = r * sp;
    int c = w.place(E_CHEST, 0, y, D_E);
    for (int k = 0; k < 8; k++) w.entities()[c].inv[k] = {I_IRON_PLATE, 100};
    w.place(E_INSERTER, 1, y, D_E);
    for (int x = 0; x < belts; x++) w.place(E_BELT, 2 + x, y, D_E);
    w.place(E_INSERTER, 2 + belts, y, D_E);
    w.place(E_CHEST, 3 + belts, y, D_E);
    if (r % 2 == 0) { w.place(E_POLE, 1, y + 1, D_E); w.place(E_POLE, 2 + belts, y + 1, D_E); }   // one pole per two rows, per column
  }
  for (int x = 8; x < 2 + belts; x += 7) w.place(E_POLE, x, 1, D_E);   // tie the two columns together along row 1
  for (int g = 0; g < 6; g++) { int id = w.place(E_GENERATOR, 4 + belts, g * 2 * sp, D_E); if (id >= 0) w.entities()[id].inv[0] = {I_COAL, 100}; }
  w.run(3000);   // warm up to steady state
  int ticks = argc > 1 ? std::atoi(argv[1]) : 20000;
  auto t0 = std::chrono::steady_clock::now();
  w.run(ticks);
  double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  int unpowered = 0, ins = 0; long moved = 0;
  for (auto& e : w.entities()) if (e.alive && isInserter(e.kind)) { ins++; if (e.sat <= 0) unpowered++; }
  for (auto& e : w.entities()) if (e.alive && e.kind == E_CHEST && e.x == 3 + belts) moved += World::count(e, I_IRON_PLATE);
  printf("%d inserters, %d unpowered, %ld plates delivered to end chests\n", ins, unpowered, moved);
  printf("%d ticks in %.3f s = %.0f ticks/s (%.1fx real time)  checksum %llx\n", ticks, s, ticks / s, ticks / s / 60.0, (unsigned long long)w.checksum());
  // (2) fluids: 1200 pipes in a serpentine + 40 storage tanks (1M units of capacity) fed by one offshore pump,
  // so fluid is moving on every link for the whole run (worst case: a settled network is cheap).
  {
    World f(64, 48, 1);
    f.tile(0, 0).ground = G_WATER; f.place(E_OFFSHORE_PUMP, 1, 0, D_E);
    int placed = 0, tanks = 0;
    for (int row = 0; row < 40; row += 2) {
      for (int x = 0; x < 60; x++) { int xx = (row / 2) % 2 == 0 ? 2 + x : 61 - x; if (f.place(E_PIPE, xx, row, D_E) >= 0) placed++; }
      int ex = (row / 2) % 2 == 0 ? 61 : 2;
      if (row + 1 < 40) { f.place(E_PIPE, ex, row + 1, D_E); placed++; }
      if ((row / 2) % 2 == 0 && f.place(E_TANK, 30, row + 1 < 40 ? row + 1 : row, D_E) >= 0) tanks++;   // overlaps pipe rows: ignored when blocked
    }
    for (int i = 0; i < 40; i++) if (f.place(E_TANK, 6 + (i % 12) * 4, 41 + (i / 12) * 0, D_E) >= 0) tanks++;
    f.run(3000);
    auto g0 = std::chrono::steady_clock::now();
    f.run(ticks);
    double fs = std::chrono::duration<double>(std::chrono::steady_clock::now() - g0).count();
    long long moving = 0; for (auto& e : f.entities()) if (e.alive && e.kind == E_PIPE && e.fl[0] > 0 && e.fl[0] < 100000) moving++;
    printf("fluids: %d pipes, %d tanks, %zu links, %lld pipes part-filled; %d ticks in %.3f s = %.0f ticks/s (%.1fx real time) checksum %llx\n",
           placed, tanks, f.fluidLinks().size(), moving, ticks, fs, ticks / fs, ticks / fs / 60.0, (unsigned long long)f.checksum());
  }
  // (3) the full demo base (machines, labs, silo, trains, nests): where one tick's time goes, per phase.
  {
    World d(160, 160, 1337); d.generate(); buildFullDemo(d); buildSkirmish(d, 80, 80); d.player.giveStarterKit(true);
    d.run(3000);
    int n; const char* const* names = World::stepPhaseNames(n);
    uint64_t ns[32] = {};
    const int T = ticks / 2;
    for (int i = 0; i < T; i++) d.stepTimed(ns);
    uint64_t total = 0; for (int i = 0; i < n; i++) total += ns[i];
    int ents = 0; for (auto& e : d.entities()) ents += e.alive;
    printf("demo base (%d entities): %.0f ticks/s; per tick %.1f us\n", ents, T / (total / 1e9), total / 1e3 / T);
    for (int i = 0; i < n; i++) printf("  %-18s %6.2f us  %4.1f%%\n", names[i], ns[i] / 1e3 / T, 100.0 * ns[i] / total);
  }
}

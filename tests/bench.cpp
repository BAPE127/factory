// Tick-rate benchmark: 2000 belts + 200 (electric) inserters + chests on a real pole/generator grid, steady state.
// Since Phase 4 inserters need power, so this no longer builds against pre-power revisions.   usage: ff_bench [ticks]
#include "sim/world.h"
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
}

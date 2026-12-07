// Tick-rate benchmark: 2000 belts + 200 inserters + chests, steady state. Uses only place()/step() so it also
// builds against older revisions for before/after numbers.   usage: ff_bench [ticks]
#include "sim/world.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
using namespace ff;
int main(int argc, char** argv) {
  const int rows = 100, belts = 20;
  World w(belts + 6, rows, 1);
  for (int y = 0; y < rows; y++) {
    int c = w.place(E_CHEST, 0, y, D_E);
    for (int k = 0; k < 8; k++) w.entities()[c].inv[k] = {I_IRON_PLATE, 100};
    w.place(E_INSERTER, 1, y, D_E);
    for (int x = 0; x < belts; x++) w.place(E_BELT, 2 + x, y, D_E);
    w.place(E_INSERTER, 2 + belts, y, D_E);
    w.place(E_CHEST, 3 + belts, y, D_E);
  }
  w.run(3000);   // warm up to steady state
  int ticks = argc > 1 ? std::atoi(argv[1]) : 20000;
  auto t0 = std::chrono::steady_clock::now();
  w.run(ticks);
  double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  printf("%d ticks in %.3f s = %.0f ticks/s (%.1fx real time)  checksum %llx\n", ticks, s, ticks / s, ticks / s / 60.0, (unsigned long long)w.checksum());
}

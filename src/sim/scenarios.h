// Scene builders: a populated world for demos, screenshots and tests (the real game never calls these).
#pragma once
#include "sim/world.h"

namespace ff {
void buildDemo(World& world, int icx, int icy);       // iron / copper lines, power, oil, trains, defences, belt showcase
void buildLabs(World& world, int cx, int cy);         // research bay (labs, beacon, module assembler) on the nearest clear patch
void buildSilo(World& world, int cx, int cy);         // rocket silo with 100 parts and a satellite, five generators
void buildSkirmish(World& world, int icx, int icy);   // a nest and a raiding party west of the base
void clearNests(World& world, int x0, int y0, int x1, int y1);
extern int g_demoSiloX, g_demoSiloY;                  // a tile of the demo silo (set by buildSilo, -1 before)
// Everything --demo builds: generate() is the caller's job.
void buildFullDemo(World& world);
}  // namespace ff

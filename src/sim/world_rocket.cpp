// Phase 9: the rocket silo. A silo holds up to 100 rocket parts and a satellite. Pressing A starts the launch: the rocket is built (parts and
// satellite consumed), a 10 s countdown opens the doors, a 15 s ascent follows, and a rocket that carried a satellite wins the game.
#include "sim/world.h"
#include <algorithm>

namespace ff {

constexpr float DT = 1.0f / TICKS_PER_SEC;

bool World::startLaunch(int x, int y) {
  Entity* e = entityAt(x, y);
  if (!e || e->kind != E_SILO) return false;
  if (e->siloState != 0) { player.msg = M_SILO_BUSY; player.msgTick = tick_; return false; }
  if (e->inv[0].n < ROCKET_PARTS_NEEDED) { player.msg = M_SILO_PARTS; player.msgTick = tick_; return false; }
  e->inv[0] = Stack();
  e->siloSat = e->inv[1].n > 0; e->inv[1] = Stack();
  e->siloState = 1; e->siloTimer = 0;
  consumed[I_ROCKET_PART] += ROCKET_PARTS_NEEDED; if (e->siloSat) consumed[I_SATELLITE]++;
  player.msg = M_LAUNCH; player.msgTick = tick_;
  return true;
}

void World::stepSilos() {
  if (nSilos_ == 0) return;
  for (auto& e : ents_) {
    if (!e.alive || e.kind != E_SILO) continue;
    e.working = e.siloState != 0;
    if (e.siloState == 0) { e.status = MS_IDLE; continue; }
    e.demandKJ = proto(E_SILO).drawKW * DT;
    if (e.sat <= 0) { e.status = MS_NO_POWER; e.working = false; continue; }   // no power: the sequence holds
    e.status = e.sat < 0.99f ? MS_LOW_POWER : MS_WORKING;
    e.pacc += e.sat; if (e.pacc < 1.0f) continue;   // brown-out slows the sequence the way it slows a lab
    e.pacc -= 1.0f; e.siloTimer++;
    if (e.siloState == 1 && e.siloTimer >= (uint32_t)LAUNCH_COUNTDOWN_TICKS) { e.siloState = 2; e.siloTimer = 0; }
    else if (e.siloState == 2 && e.siloTimer >= (uint32_t)LAUNCH_ASCENT_TICKS) {
      rocketsLaunched++; produced[I_ROCKET_PART] += 0;
      if (e.siloSat) { satellitesLaunched++; if (!won) { won = true; winTick = tick_; } }
      e.siloState = 0; e.siloTimer = 0; e.siloSat = false; e.working = false; e.status = MS_IDLE;
    }
  }
}

}  // namespace ff

// Phase 8: research (labs, science packs, technology tree), modules and beacons.
#include "sim/world.h"
#include <algorithm>
#include <cmath>

namespace ff {

constexpr float DT = 1.0f / TICKS_PER_SEC;
static float distToTile(const Player& p, int tx, int ty) { return std::hypot(tx + 0.5f - p.x, ty + 0.5f - p.y); }

bool World::techAvailable(int i) const {
  const auto& T = techs();
  if (i < 0 || i >= (int)T.size() || techDone(i)) return false;
  for (int p : T[i].pre) if (p >= 0 && !techDone(p)) return false;
  return true;
}

bool World::startResearch(int i) {
  if (!techAvailable(i)) return false;
  if (curTech != i) {   // progress is kept per tech; units in flight inside labs are abandoned (their packs are spent)
    if (techSaved_.size() < techs().size()) techSaved_.resize(techs().size(), 0.f);
    if (curTech >= 0) techSaved_[curTech] = techProgress;
    curTech = i; techProgress = techSaved_[i];
    for (auto& e : ents_) if (e.alive && e.kind == E_LAB) e.progress = 0;
  }
  return true;
}

void World::completeTech(int i) {
  const auto& T = techs();
  if (i < 0 || i >= (int)T.size()) return;
  if (techDone_.size() < T.size()) techDone_.resize(T.size(), false);
  if (techDone_[i]) return;
  techDone_[i] = true;
  if (T[i].bonus == TB_TURRET_DMG) turretBonus_ += T[i].bonusV;
  lastTechDone = i; lastTechTick = tick_;
  if (techSaved_.size() < T.size()) techSaved_.resize(T.size(), 0.f);
  techSaved_[i] = 0;
  if (curTech == i) { curTech = -1; techProgress = 0; }
}

void World::unlockAll() {
  for (int i = 0; i < (int)techs().size(); i++) completeTech(i);
  lastTechDone = -1;
}

bool World::playerCraft(const Recipe& r) {
  if (!recipeUnlocked(&r)) { player.msg = M_LOCKED; player.msgTick = tick_; return false; }
  const bool ok = player.enqueueCraft(r);
  player.msgTick = tick_;
  return ok;
}

bool World::playerFitModule(int x, int y) {
  Entity* e = entityAt(x, y);
  if (!e || moduleBase(e->kind) < 0 || distToTile(player, x, y) > BUILD_REACH) { player.msg = e ? M_OUT_OF_REACH : M_NOTHING_HERE; player.msgTick = tick_; return false; }
  // best module for the target: beacons take speed then efficiency, machines take speed, productivity, efficiency
  static const ItemId order[3] = {I_SPEED_MODULE, I_PROD_MODULE, I_EFF_MODULE};
  for (ItemId m : order) {
    if (player.inv.count(m) < 1 || !machineAccepts(*e, m)) continue;
    if (insertInto(*e, m, 1) == 1) { player.inv.remove(m, 1); player.msg = M_MODULE_FITTED; player.msgTick = tick_; stepModulesNow_ = true; return true; }
  }
  player.msg = M_NO_MODULE; player.msgTick = tick_;
  return false;
}

// Effects of each module-hosting machine: own modules, plus half the effect of every powered beacon whose 9x9 area overlaps it.
void World::stepModules() {
  const bool refresh = stepModulesNow_ || tick_ % 10 == 0;
  stepModulesNow_ = false;
  if (nBeacons_ > 0) for (auto& b : ents_) if (b.alive && b.kind == E_BEACON) {   // beacons always ask for power, even while empty
    b.demandKJ = proto(E_BEACON).drawKW * DT;   // a beacon draws the same power whatever its modules
    b.working = b.sat > 0.5f && (b.inv[0].n || b.inv[1].n);
    b.status = b.sat <= 0 ? MS_NO_POWER : b.working ? MS_WORKING : MS_IDLE;
  }
  if (!refresh) return;
  for (auto& e : ents_) {
    if (!e.alive || moduleBase(e.kind) < 0) continue;
    float sp = 0, pr = 0, en = 0;
    const int mb = moduleBase(e.kind);
    for (int i = mb; i < mb + MODULE_SLOTS; i++) if (e.inv[i].n) { const ModuleEffect m = moduleEffect(e.inv[i].item); sp += m.speed; pr += m.prod; en += m.energy; }
    if (e.kind == E_BEACON) { e.modEnergy = std::max(0.2f, 1.0f + en); e.modSpeed = sp; e.modProd = 0; continue; }   // a beacon's own modules are what it transmits
    e.modSpeed = sp; e.modProd = pr; e.modEnergy = 1.0f + en;
  }
  for (auto& e : ents_) {
    if (!e.alive || moduleBase(e.kind) < 0 || e.kind == E_BEACON) continue;
    const Footprint f = footprint(e.kind);
    float sp = 0, en = 0;
    for (auto& b : ents_) {
      if (!b.alive || b.kind != E_BEACON || b.sat <= 0.5f) continue;
      if (e.x + f.w <= b.x - BEACON_RANGE || e.x >= b.x + 3 + BEACON_RANGE || e.y + f.h <= b.y - BEACON_RANGE || e.y >= b.y + 3 + BEACON_RANGE) continue;
      float bs = 0, be = 0;
      for (int i = 0; i < MODULE_SLOTS; i++) if (b.inv[i].n) { const ModuleEffect m = moduleEffect(b.inv[i].item); bs += m.speed; be += m.energy; }
      sp += bs * BEACON_TRANSMIT; en += be * BEACON_TRANSMIT;
    }
    e.modSpeed += sp; e.modEnergy = std::max(0.2f, e.modEnergy + en);
  }
}

// Labs turn packs into research units: a unit consumes one of each pack the technology asks for and takes `sec` seconds.
void World::stepLabs() {
  const auto& T = techs();
  if (techDone_.size() < T.size()) techDone_.resize(T.size(), false);
  if (nLabs_ == 0) return;
  const bool active = curTech >= 0 && !techDone_[curTech];
  for (auto& e : ents_) {
    if (!e.alive || e.kind != E_LAB) continue;
    e.working = false; e.status = MS_IDLE;
    if (!active) { e.progress = 0; continue; }
    const Tech& t = T[curTech];
    if (e.progress == 0) {
      bool have = true;
      for (int p = 0; p < NUM_PACKS; p++) if (t.packs[p] && e.inv[p].n < 1) have = false;
      if (!have) { e.status = MS_NO_INPUT; continue; }
      e.demandKJ = proto(E_LAB).drawKW * DT * e.modEnergy;
      if (e.sat <= 0) { e.status = MS_NO_POWER; continue; }
      for (int p = 0; p < NUM_PACKS; p++) if (t.packs[p]) { e.inv[p].n--; consumed[e.inv[p].item]++; if (!e.inv[p].n) e.inv[p].item = I_NONE; }
      e.progress = 1e-6f;
    }
    e.demandKJ = proto(E_LAB).drawKW * DT * e.modEnergy;
    if (e.sat <= 0) { e.status = MS_NO_POWER; continue; }
    e.working = true; e.status = e.sat < 0.99f ? MS_LOW_POWER : MS_WORKING;
    e.progress += DT * effectiveSpeed(e) * e.sat;
    if (e.progress >= t.sec) {
      e.progress = 0; e.produced++;
      float gain = 1.0f;
      e.prodAcc += e.modProd; if (e.prodAcc >= 1.0f) { e.prodAcc -= 1.0f; gain += 1.0f; }   // productivity modules: bonus units
      techProgress += gain; unitsResearched++;
      if (techProgress >= t.units) completeTech(curTech);
      if (curTech < 0) break;
    }
  }
}

}  // namespace ff

#include <chrono>
#include "sim/world.h"
#include <algorithm>
#include <cmath>

namespace ff {

static constexpr float DT = 1.0f / TICKS_PER_SEC;
static constexpr float FURNACE_MW = 0.09f;      // stone furnace, MJ/s
static constexpr float BURNER_DRILL_MW = 0.15f; // MJ/s
static constexpr float BURNER_DRILL_RATE = 0.25f;  // ore/s
static constexpr float ELECTRIC_DRILL_RATE = 0.5f; // ore/s
static constexpr float ELECTRIC_FURNACE_SPEED = 2.0f;
static constexpr int INSERTER_HALF = 36;        // ticks per half swing (1.2s cycle)
static constexpr float ASSEMBLER_SPEED = 0.5f;
static constexpr int FUEL_CAP = 5;
static constexpr int MACHINE_INPUT_CAP = 10;

const char* statusName(MachineStatus s) {
  switch (s) {
    case MS_WORKING: return "WORKING"; case MS_NO_INPUT: return "NO INPUT"; case MS_OUTPUT_FULL: return "OUTPUT FULL";
    case MS_NO_FUEL: return "NO FUEL"; case MS_NO_RECIPE: return "NO RECIPE"; case MS_NO_ORE: return "NO ORE";
    case MS_NO_POWER: return "NO POWER"; case MS_LOW_POWER: return "LOW POWER"; default: return "IDLE";
  }
}

World::World(int w, int h, uint64_t seed) : w_(w), h_(h), seed_(seed), tiles_(w * h) {}

Entity* World::entityAt(int x, int y) {
  if (!inBounds(x, y)) return nullptr;
  int id = tile(x, y).ent;
  return id < 0 ? nullptr : &ents_[id];
}

int World::place(EntityKind k, int x, int y, Dir d) {
  if (isCar(k)) return placeCar(k, x, y, d);   // cars are not tile entities
  auto free = [&](int tx, int ty) { return inBounds(tx, ty) && tile(tx, ty).ent < 0 && tile(tx, ty).ground != G_WATER; };
  const Footprint fp = footprint(k);
  for (int j = 0; j < fp.h; j++) for (int i = 0; i < fp.w; i++) if (!free(x + i, y + j)) return -1;
  int px = x, py = y;
  if (k == E_SPLITTER) { splitterPartner(x, y, d, px, py); if (!free(px, py)) return -1; }
  auto make = [&](int tx, int ty) {
    int id;
    if (!freeList_.empty()) { id = freeList_.back(); freeList_.pop_back(); ents_[id] = Entity(); }
    else { id = (int)ents_.size(); ents_.emplace_back(); }
    Entity& e = ents_[id];
    e.kind = k; e.x = (int16_t)tx; e.y = (int16_t)ty; e.dir = d; e.alive = true; e.hp = maxHp(k);
    e.nInv = proto(k).nInv;   // furnace 0 in / 1 out / 2 fuel; assembler 0..2 in, 3..4 out
    for (int j = 0; j < fp.h; j++) for (int i = 0; i < fp.w; i++) {
      Tile& t = tile(tx + i, ty + j);
      t.deco = DECO_NONE;  // building clears trees/rocks
      t.ent = id;
    }
    return id;
  };
  int ug = 0;
  if (k == E_UNDERGROUND) {
    // behind us (within range) an unpaired entrance of the same direction makes this piece its exit
    Entity probe; probe.kind = k; probe.dir = d; probe.x = (int16_t)x; probe.y = (int16_t)y;
    int c = ugScan(probe, -1);
    if (c >= 0 && ents_[c].ug == 0 && ugScan(ents_[c], +1) < 0) ug = 1;
  }
  int id = make(x, y);
  ents_[id].ug = (uint8_t)ug;
  if (k == E_SPLITTER) {
    int id2 = make(px, py);
    ents_[id].sp = 0; ents_[id2].sp = 1;
  }
  beltDirty_ = true;
  if (proto(k).power != PW_NONE) powerDirty_ = true;
  if (fluidDef(k)) fluidDirty_ = true;
  if (isRail(k)) railVersion_++;
  if (k == E_GUN_TURRET || k == E_NEST || k == E_ARTILLERY) combatDirty_ = true;
  if (k == E_LAB) nLabs_++; else if (k == E_BEACON) nBeacons_++; else if (k == E_SILO) nSilos_++;
  return id;
}

void World::drillOutput(const Entity& e, int& ox, int& oy) {
  const Footprint f = footprint(e.kind);
  if (f.w == 3) {   // 3x3 drill: the middle tile of the front edge
    switch (e.dir) {
      case D_E: ox = e.x + 3; oy = e.y + 1; return;
      case D_S: ox = e.x + 1; oy = e.y + 3; return;
      case D_W: ox = e.x - 1; oy = e.y + 1; return;
      default: ox = e.x + 1; oy = e.y - 1; return;
    }
  }
  switch (e.dir) {   // the corner tile just outside the footprint; 90-degree rotations of each other
    case D_E: ox = e.x + f.w; oy = e.y; break;
    case D_S: ox = e.x + f.w - 1; oy = e.y + f.h; break;
    case D_W: ox = e.x - 1; oy = e.y + f.h - 1; break;
    default: ox = e.x; oy = e.y - 1; break;
  }
}

bool World::remove(int x, int y) {
  Entity* e = entityAt(x, y);
  if (!e) return false;
  if (isRail(e->kind)) { if (trainOnTile(x, y)) return false; railVersion_++; }
  if (e->kind == E_GUN_TURRET || e->kind == E_NEST || e->kind == E_ARTILLERY) combatDirty_ = true;
  if (e->kind == E_LAB) nLabs_--; else if (e->kind == E_BEACON) nBeacons_--; else if (e->kind == E_SILO) nSilos_--;
  auto kill = [&](int tx, int ty) {
    int id = tile(tx, ty).ent;
    const Entity& en = ents_[id];
    const Footprint fp = footprint(en.kind);
    const int ax = en.x, ay = en.y;
    if (proto(en.kind).power != PW_NONE) powerDirty_ = true;
    if (fluidDef(en.kind)) fluidDirty_ = true;
    for (int j = 0; j < fp.h; j++) for (int i = 0; i < fp.w; i++) tile(ax + i, ay + j).ent = -1;
    ents_[id].alive = false; ents_[id].kind = E_NONE;
    freeList_.push_back(id);
  };
  if (e->kind == E_SPLITTER) {   // both halves go together
    int ax = e->x, ay = e->y;
    if (e->sp == 1) { Dir d = e->dir; int r = (d + 1) & 3; ax -= dx((Dir)r); ay -= dy((Dir)r); }
    int px, py; splitterPartner(ax, ay, e->dir, px, py);
    if (inBounds(px, py) && tile(px, py).ent >= 0 && ents_[tile(px, py).ent].kind == E_SPLITTER) kill(px, py);
    if (tile(ax, ay).ent >= 0 && ents_[tile(ax, ay).ent].kind == E_SPLITTER) kill(ax, ay);
  } else kill(x, y);
  beltDirty_ = true;
  return true;
}

int World::insertInto(Entity& e, ItemId it, int n) {
  int left = n;
  int cap = itemDef(it).stack;
  // Phase 8: labs take packs only in their own slot, and modules only go to module slots (never into ingredient slots)
  if (e.kind == E_SILO) {   // rocket parts in slot 0 (up to one rocket's worth), a satellite in slot 1
    if (it == I_ROCKET_PART) { int t = std::min(n, ROCKET_PARTS_NEEDED - (int)e.inv[0].n); if (t > 0) { e.inv[0].item = it; e.inv[0].n += t; } return std::max(t, 0); }
    if (it == I_SATELLITE && e.inv[1].n == 0) { e.inv[1] = {it, 1}; return 1; }
    return 0;
  }
  if (e.kind == E_LAB && packIndex(it) >= 0) { Stack& s = e.inv[packIndex(it)]; int t = std::min<int>(n, cap - (s.item == it ? s.n : 0)); if (s.n && s.item != it) t = 0; if (t > 0) { s.item = it; s.n += t; } return std::max(t, 0); }
  if (const int mb = moduleBase(e.kind); mb >= 0 && (isModule(it) || e.kind == E_BEACON)) {
    if (!isModule(it)) return 0;
    for (int i = mb; i < mb + MODULE_SLOTS && left; i++) if (e.inv[i].n == 0) { e.inv[i] = {it, 1}; left--; }
    return n - left;
  }
  if (e.kind == E_ASSEMBLER || e.kind == E_CHEM_PLANT) {   // ingredient / output slots only
    for (int i = 0; i < 5 && left; i++) if (e.inv[i].item == it && e.inv[i].n < cap) { int t = std::min<int>(left, cap - e.inv[i].n); e.inv[i].n += t; left -= t; }
    for (int i = 0; i < 5 && left; i++) if (e.inv[i].n == 0) { int t = std::min(left, cap); e.inv[i] = {it, (uint16_t)t}; left -= t; }
    return n - left;
  }
  for (int i = 0; i < e.nInv && left; i++)
    if (e.inv[i].item == it && e.inv[i].n < cap) { int t = std::min<int>(left, cap - e.inv[i].n); e.inv[i].n += t; left -= t; }
  for (int i = 0; i < e.nInv && left; i++)
    if (e.inv[i].n == 0) { int t = std::min(left, cap); e.inv[i] = {it, (uint16_t)t}; left -= t; }
  return n - left;
}
int World::count(const Entity& e, ItemId it) {
  int c = 0; for (int i = 0; i < e.nInv; i++) if (e.inv[i].item == it) c += e.inv[i].n; return c;
}
int World::takeFrom(Entity& e, ItemId it, int n) {
  int left = n;
  for (int i = 0; i < e.nInv && left; i++)
    if (e.inv[i].item == it && e.inv[i].n) {
      int t = std::min<int>(left, e.inv[i].n); e.inv[i].n -= t; left -= t;
      if (!e.inv[i].n) e.inv[i].item = I_NONE;
    }
  return n - left;
}

// ---------------------------------------------------------------- belts
BeltGeo World::beltGeometry(const Entity& b) const {
  BeltGeo g;
  auto feeds = [&](int s) {
    const Entity* n = entityAt(b.x + dx((Dir)s), b.y + dy((Dir)s));
    return n && isBelt(n->kind) && n->dir == (Dir)((s + 2) & 3) && !(n->kind == E_UNDERGROUND && n->ug == 0);
  };
  if (b.kind == E_UNDERGROUND || b.kind == E_SPLITTER) return g;   // never curves
  if (feeds((b.dir + 2) & 3)) return g;
  for (int s = 0; s < 4; s++) {
    if (s == b.dir || s == ((b.dir + 2) & 3) || !feeds(s)) continue;
    int r = (b.dir - D_S + 4) & 3;
    int sc = (s + 4 - r) & 3;
    g.curve = true; g.rot = r; g.flip = (sc == D_E); g.feeder = s;
    return g;
  }
  return g;
}

// Far lane from the dropper. Lane 0 is left of travel: left of dir d is (d+3)&3.
// The dropper sits on side (fromDir+2)&3 of the belt tile. Parallel droppers use lane 1.
int World::dropLane(const Entity& b, Dir fromDir) {
  int side = (fromDir + 2) & 3;
  if (side == b.dir || side == ((b.dir + 2) & 3)) return 1;
  return side == ((b.dir + 3) & 3) ? 1 : 0;
}

bool World::beltRoom(const Entity& b, int lane, int pos) const {
  if (b.beltN[lane] >= BELT_MAX) return false;
  for (int i = 0; i < b.beltN[lane]; i++) if (std::abs(b.belt[lane][i].pos - pos) < BELT_SPACING) return false;
  return true;
}

bool World::beltAccept(Entity& b, int lane, ItemId it, int16_t pos) {
  BeltItem* L = b.belt[lane]; uint8_t& n = b.beltN[lane];
  if (n >= BELT_MAX) return false;
  int idx = 0;
  while (idx < n && L[idx].pos > pos) idx++;
  if (idx > 0 && L[idx - 1].pos - pos < BELT_SPACING) return false;
  if (idx < n && pos - L[idx].pos < BELT_SPACING) return false;
  for (int i = n; i > idx; i--) L[i] = L[i - 1];
  L[idx] = {it, pos};
  n++;
  return true;
}

// Nearest underground piece of the same direction within range, scanning ahead (+1) or behind (-1).
int World::ugScan(const Entity& e, int sign) const {
  for (int i = 1; i <= UG_MAX_DIST; i++) {
    int tx = e.x + sign * i * dx(e.dir), ty = e.y + sign * i * dy(e.dir);
    if (!inBounds(tx, ty)) return -1;
    int id = tile(tx, ty).ent;
    if (id >= 0 && ents_[id].kind == E_UNDERGROUND && ents_[id].dir == e.dir) return id;
  }
  return -1;
}

void World::rebuildBeltOrder() {
  // 1) links: underground pairs and splitter partners
  for (auto& e : ents_) e.link = -1;
  for (int id = 0; id < (int)ents_.size(); id++) {
    Entity& e = ents_[id];
    if (!e.alive) continue;
    if (e.kind == E_UNDERGROUND && e.ug == 0) {
      int f = ugScan(e, +1);
      if (f >= 0 && ents_[f].ug == 1 && ugScan(ents_[f], -1) == id) { e.link = f; ents_[f].link = id; }
    } else if (e.kind == E_SPLITTER && e.sp == 0) {
      int px, py; splitterPartner(e.x, e.y, e.dir, px, py);
      if (inBounds(px, py)) { int q = tile(px, py).ent; if (q >= 0 && ents_[q].kind == E_SPLITTER && ents_[q].sp == 1) { e.link = q; ents_[q].link = id; } }
    }
  }
  // 2) downstream-first order (iterative post-order DFS over successors) so a belt always moves before
  //    the belts feeding it: handed-over items never move twice in one tick and build order is irrelevant.
  beltOrder_.clear();
  std::vector<uint8_t> mark(ents_.size(), 0);   // 1 = on stack, 2 = done
  struct Fr { int id; int k; };
  std::vector<Fr> st;
  auto succ = [&](int id, int k) -> int {
    const Entity& b = ents_[id];
    auto fwd = [&](const Entity& from) -> int {
      const Entity* n = entityAt(from.x + dx(from.dir), from.y + dy(from.dir));
      if (!n || !isBelt(n->kind) || (n->dir + 2) % 4 == from.dir || (n->kind == E_UNDERGROUND && n->ug == 1)) return -1;
      return tile(n->x, n->y).ent;
    };
    if (b.kind == E_UNDERGROUND && b.ug == 0) return k == 0 ? b.link : -1;
    if (b.kind == E_SPLITTER) { if (k == 0) return fwd(b); if (k == 1 && b.link >= 0) return fwd(ents_[b.link]); return -1; }
    return k == 0 ? fwd(b) : -1;
  };
  for (int id0 = 0; id0 < (int)ents_.size(); id0++) {
    if (!ents_[id0].alive || !isBelt(ents_[id0].kind) || mark[id0]) continue;
    mark[id0] = 1; st.push_back({id0, 0});
    while (!st.empty()) {
      Fr& f = st.back();
      if (f.k >= 2) { mark[f.id] = 2; beltOrder_.push_back(f.id); st.pop_back(); continue; }
      int n = succ(f.id, f.k++);
      if (n >= 0 && !mark[n]) { mark[n] = 1; st.push_back({n, 0}); }
    }
  }
  beltDirty_ = false;
}

void World::stepBelts() {
  if (beltDirty_) rebuildBeltOrder();
  struct Out { Entity* to; const Entity* via; };   // `via`: the tile the item geometrically comes from
  for (int id : beltOrder_) {
    Entity& b = ents_[id];
    const int speed = beltSpeed(b.kind);
    Out outs[2]; int nOut = 0;
    auto consider = [&](const Entity& from, Entity* n, bool tunnel) {
      if (!n || !isBelt(n->kind)) return;
      if (!tunnel && ((n->dir + 2) % 4 == from.dir || (n->kind == E_UNDERGROUND && n->ug == 1))) return;
      outs[nOut++] = {n, &from};
    };
    if (b.kind == E_UNDERGROUND && b.ug == 0) { if (b.link >= 0) consider(b, &ents_[b.link], true); }
    else {
      consider(b, entityAt(b.x + dx(b.dir), b.y + dy(b.dir)), false);
      if (b.kind == E_SPLITTER && b.link >= 0) { const Entity& pb = ents_[b.link]; consider(pb, entityAt(pb.x + dx(pb.dir), pb.y + dy(pb.dir)), false); }
    }
    // Lane rule per output: straight / curve / tunnel keep the lane and carry overflow; anything else is a
    // side-load onto the lane nearest the feeder, landing mid-tile.
    bool keep[2] = {false, false}; int sideLane[2] = {0, 0};
    for (int o = 0; o < nOut; o++) {
      Entity* n = outs[o].to; const Entity& from = *outs[o].via;
      if (b.kind == E_UNDERGROUND && b.ug == 0) keep[o] = true;
      else if (n->dir == from.dir) keep[o] = true;
      else {
        BeltGeo g = beltGeometry(*n);
        if (g.curve && g.feeder == (int)((from.dir + 2) & 3)) keep[o] = true;
        else sideLane[o] = ((from.dir + 2) & 3) == ((n->dir + 3) & 3) ? 0 : 1;
      }
    }
    for (int lane = 0; lane < 2; lane++) {
      BeltItem* L = b.belt[lane]; uint8_t& n = b.beltN[lane];
      for (int i = 0; i < n; i++) {
        int target = L[i].pos + speed;
        int limit = i == 0 ? BELT_LEN - 1 : L[i - 1].pos - BELT_SPACING;
        if (i == 0 && nOut && target >= BELT_LEN) {
          bool ok = false;
          int first = (b.kind == E_SPLITTER && nOut == 2) ? b.rr[lane] : 0;   // splitter: alternate outputs
          for (int t = 0; t < nOut && !ok; t++) {
            int o = (first + t) % nOut;
            ok = keep[o] ? beltAccept(*outs[o].to, lane, L[0].item, (int16_t)(target - BELT_LEN))
                         : beltAccept(*outs[o].to, sideLane[o], L[0].item, BELT_SIDELOAD_POS);
            if (ok && b.kind == E_SPLITTER && nOut == 2) b.rr[lane] = (uint8_t)((o + 1) & 1);
          }
          if (ok) { for (int j = 1; j < n; j++) L[j - 1] = L[j]; n--; i--; continue; }
        }
        if (target > limit) target = limit;
        if (target < L[i].pos) target = L[i].pos;
        L[i].pos = (int16_t)target;
      }
    }
  }
}

// ---------------------------------------------------------------- acceptance
bool World::machineAccepts(const Entity& e, ItemId it) const {
  const ItemDef& d = itemDef(it);
  switch (e.kind) {
    case E_BURNER_DRILL:
      return d.fuelMJ > 0 && count(e, it) < FUEL_CAP;
    case E_GENERATOR: case E_BOILER:
      return d.fuelMJ > 0 && count(e, it) < FUEL_CAP * 2;
    case E_FURNACE: case E_ELECTRIC_FURNACE: {
      if (e.kind == E_FURNACE && d.fuelMJ > 0 && count(e, it) < FUEL_CAP && (e.inv[2].n == 0 || e.inv[2].item == it)) return true;
      if (!smeltingFor(it)) return false;
      return (e.inv[0].n == 0 || e.inv[0].item == it) && e.inv[0].n < MACHINE_INPUT_CAP;
    }
    case E_ASSEMBLER: case E_CHEM_PLANT: {
      if (isModule(it)) { for (int i = 5; i < 7; i++) if (e.inv[i].n == 0) return true; return false; }
      if (!e.recipe) return false;
      for (int i = 0; i < e.recipe->nIn; i++)
        if (e.recipe->in[i].item == it) return e.inv[i].n < e.recipe->in[i].n * 2 + 1;
      return false;
    }
    case E_LOCOMOTIVE:
      return d.fuelMJ > 0 && count(e, it) < FUEL_CAP * 2;
    case E_GUN_TURRET:
      return it == I_AMMO && count(e, it) < 20;
    case E_ARTILLERY:
      return it == I_SHELL && count(e, it) < 10;
    case E_SILO: return (it == I_ROCKET_PART && e.inv[0].n < ROCKET_PARTS_NEEDED) || (it == I_SATELLITE && e.inv[1].n == 0);
    case E_LAB:
      if (isModule(it)) { for (int i = NUM_PACKS; i < NUM_PACKS + MODULE_SLOTS; i++) if (e.inv[i].n == 0) return true; return false; }
      return packIndex(it) >= 0 && e.inv[packIndex(it)].n < 10 && (e.inv[packIndex(it)].n == 0 || e.inv[packIndex(it)].item == it);
    case E_BEACON:
      if (it == I_PROD_MODULE || !isModule(it)) return false;   // productivity modules do not work in beacons
      for (int i = 0; i < MODULE_SLOTS; i++) if (e.inv[i].n == 0) return true;
      return false;
    case E_CHEST: case E_CARGO_WAGON:
      for (int i = 0; i < e.nInv; i++)
        if (e.inv[i].n == 0 || (e.inv[i].item == it && e.inv[i].n < d.stack)) return true;
      return false;
    default: return false;
  }
}

// Slot of `e` an inserter may take from (first item satisfying `ok`), or -1. Read-only peek.
template <class F> static int outputSlot(const Entity& e, F ok) {
  int lo = 0, hi = 0;
  switch (e.kind) {
    case E_FURNACE: case E_ELECTRIC_FURNACE: lo = 1; hi = 2; break;
    case E_ASSEMBLER: case E_CHEM_PLANT: lo = 3; hi = 5; break;
    case E_CHEST: case E_CARGO_WAGON: lo = 0; hi = e.nInv; break;
    default: return -1;
  }
  for (int i = lo; i < hi; i++) if (e.inv[i].n && ok(e.inv[i].item)) return i;
  return -1;
}

// ---------------------------------------------------------------- drills
void World::stepDrills() {
  for (auto& e : ents_) {
    if (!e.alive || !isDrill(e.kind)) continue;
    const bool electric = proto(e.kind).power == PW_CONSUMER;
    const Footprint fp = footprint(e.kind);
    e.working = false; e.status = MS_NO_ORE;
    // next footprint tile (round robin) that still has ore
    Tile* t = nullptr; int ti = 0;
    for (int k = 0; k < fp.w * fp.h && !t; k++) {
      int idx = (e.mineIdx + k) % (fp.w * fp.h);
      Tile& c = tile(e.x + idx % fp.w, e.y + idx / fp.w);
      if (c.ore != I_NONE && c.oreAmount > 0) { t = &c; ti = idx; }
    }
    if (!t) continue;
    if (electric) {
      if (e.mineProgress < 1.0f) e.demandKJ = proto(e.kind).drawKW * DT;   // a blocked drill draws nothing
      if (e.sat <= 0) { e.status = MS_NO_POWER; continue; }
      e.working = true; e.status = e.sat < 0.99f ? MS_LOW_POWER : MS_WORKING;
      if (e.mineProgress < 1.0f) e.mineProgress += ELECTRIC_DRILL_RATE * DT * e.sat;
    } else {
      if (e.fuelMJ <= 0 && e.inv[0].n) {
        consumed[e.inv[0].item]++;
        e.fuelMJ += itemDef(e.inv[0].item).fuelMJ; takeFrom(e, e.inv[0].item, 1);
      }
      if (e.fuelMJ <= 0) { e.status = MS_NO_FUEL; continue; }
      e.fuelMJ -= BURNER_DRILL_MW * DT;
      e.working = true; e.status = MS_WORKING;
      e.mineProgress += BURNER_DRILL_RATE * DT;
    }
    if (e.mineProgress >= 1.0f) {
      int ox, oy; drillOutput(e, ox, oy);
      Entity* out = entityAt(ox, oy);
      bool ok = false;
      if (out) {
        if (isBelt(out->kind)) ok = beltAccept(*out, dropLane(*out, e.dir), t->ore, BELT_SIDELOAD_POS);
        else if (machineAccepts(*out, t->ore)) ok = insertInto(*out, t->ore, 1) == 1;
      }
      if (ok) {
        e.mineProgress -= 1.0f; t->oreAmount--; e.produced++; produced[t->ore]++;
        if (t->oreAmount == 0) t->ore = I_NONE;
        e.mineIdx = (uint8_t)((ti + 1) % (fp.w * fp.h));
      } else { e.mineProgress = 1.0f; e.status = MS_OUTPUT_FULL; }  // output blocked: wait
    }
  }
}

// ---------------------------------------------------------------- machines
void World::stepMachines() {
  for (auto& e : ents_) {
    if (!e.alive) continue;
    if (isFurnace(e.kind)) {
      const bool elec = e.kind == E_ELECTRIC_FURNACE;
      e.working = false; e.status = MS_NO_INPUT;
      if (!e.recipe && e.inv[0].n) e.recipe = smeltingFor(e.inv[0].item);
      if (!e.recipe) continue;
      const Recipe* r = e.recipe;
      bool haveIn = e.inv[0].n >= r->in[0].n && e.inv[0].item == r->in[0].item;
      bool outOk = e.inv[1].n == 0 || (e.inv[1].item == r->out[0].item && e.inv[1].n + r->out[0].n <= itemDef(r->out[0].item).stack);
      if (e.progress == 0 && !(haveIn && outOk)) { e.status = haveIn ? MS_OUTPUT_FULL : MS_NO_INPUT; if (!e.inv[0].n) e.recipe = nullptr; continue; }
      if (elec) {
        e.demandKJ = proto(e.kind).drawKW * DT;
        if (e.sat <= 0) { e.status = MS_NO_POWER; continue; }
      } else {
        if (e.fuelMJ <= 0 && e.inv[2].n) { consumed[e.inv[2].item]++; e.fuelMJ += itemDef(e.inv[2].item).fuelMJ; takeFrom(e, e.inv[2].item, 1); }
        if (e.fuelMJ <= 0) { e.status = MS_NO_FUEL; continue; }
      }
      if (e.progress == 0) { takeFrom(e, r->in[0].item, r->in[0].n); consumed[r->in[0].item] += r->in[0].n; }
      e.working = true; e.status = MS_WORKING;
      if (elec) { e.progress += DT * ELECTRIC_FURNACE_SPEED * e.sat; if (e.sat < 0.99f) e.status = MS_LOW_POWER; }
      else { e.fuelMJ -= FURNACE_MW * DT; e.progress += DT; }
      if (e.progress >= r->timeSec) {
        e.progress = 0;
        e.inv[1] = {r->out[0].item, (uint16_t)(e.inv[1].n + r->out[0].n)};
        e.produced++; produced[r->out[0].item] += r->out[0].n;
        if (!e.inv[0].n) e.recipe = nullptr;
      }
    } else if (isCrafter(e.kind)) {
      e.working = false; e.status = MS_NO_RECIPE;
      if (!e.recipe) continue;
      const Recipe* r = e.recipe;
      const float speed = (e.kind == E_ASSEMBLER ? ASSEMBLER_SPEED : 1.0f) * effectiveSpeed(e);
      const float kjTick = proto(e.kind).drawKW * DT * e.modEnergy;
      if (e.progress == 0) {
        bool haveIn = true, outOk = true;
        for (int i = 0; i < r->nIn; i++) if (e.inv[i].item != r->in[i].item || e.inv[i].n < r->in[i].n) haveIn = false;
        for (int i = 0; i < r->nFin; i++) {
          const FluidStack& f = r->fin[i];
          if (e.ft[f.box] != f.f || e.fl[f.box] < f.n * 1000) haveIn = false;
        }
        for (int i = 0; i < r->nOut; i++) {
          Stack& o = e.inv[3 + i];
          if (o.n && (o.item != r->out[i].item || o.n + r->out[i].n > itemDef(o.item).stack)) outOk = false;
        }
        for (int i = 0; i < r->nFout; i++) {
          const FluidStack& f = r->fout[i];
          if ((e.ft[f.box] != F_NONE && e.ft[f.box] != f.f) || e.fl[f.box] + f.n * 1000 > fluidCap(e, f.box)) outOk = false;
        }
        if (!haveIn || !outOk) { e.status = outOk ? MS_NO_INPUT : MS_OUTPUT_FULL; continue; }
        e.demandKJ = kjTick;                             // wants to start: ask for power
        if (e.sat <= 0) { e.status = MS_NO_POWER; continue; }
        for (int i = 0; i < r->nIn; i++) { consumed[r->in[i].item] += r->in[i].n; e.inv[i].n -= r->in[i].n; if (!e.inv[i].n) e.inv[i].item = I_NONE; }
        for (int i = 0; i < r->nFin; i++) {
          const FluidStack& f = r->fin[i];
          e.fl[f.box] -= f.n * 1000; fluidConsumed[f.f] += f.n * 1000;
          if (!e.fl[f.box]) e.ft[f.box] = F_NONE;
        }
        e.progress = 1e-6f;
      }
      e.demandKJ = kjTick;
      if (e.sat <= 0) { e.status = MS_NO_POWER; continue; }
      e.working = true; e.status = e.sat < 0.99f ? MS_LOW_POWER : MS_WORKING;
      e.progress += DT * speed * e.sat;
      if (e.progress >= r->timeSec) {
        e.progress = 0;
        for (int i = 0; i < r->nOut; i++) {
          Stack& o = e.inv[3 + i]; o.item = r->out[i].item; o.n += r->out[i].n;
          produced[r->out[i].item] += r->out[i].n;
        }
        if (e.modProd > 0 && r->nOut) {   // productivity modules: a free extra batch whenever the bonus adds up to one
          e.prodAcc += e.modProd;
          if (e.prodAcc >= 1.0f) {
            bool room = true; for (int i = 0; i < r->nOut; i++) if (e.inv[3 + i].n + r->out[i].n > itemDef(r->out[i].item).stack) room = false;
            if (room) { e.prodAcc -= 1.0f; for (int i = 0; i < r->nOut; i++) { e.inv[3 + i].n += r->out[i].n; produced[r->out[i].item] += r->out[i].n; } }
            else e.prodAcc = 1.0f;
          }
        }
        for (int i = 0; i < r->nFout; i++) {
          const FluidStack& f = r->fout[i];
          e.fl[f.box] += f.n * 1000; e.ft[f.box] = f.f; fluidProduced[f.f] += f.n * 1000;
        }
        e.produced++;
      }
    }
  }
}

// ---------------------------------------------------------------- inserters
void World::stepInserters() {
  for (auto& e : ents_) {
    if (!e.alive || !isInserter(e.kind)) continue;
    const int reach = inserterReach(e.kind), half = inserterHalf(e.kind);
    Entity* src = targetAt(e.x - reach * dx(e.dir), e.y - reach * dy(e.dir));
    Entity* dst = targetAt(e.x + reach * dx(e.dir), e.y + reach * dy(e.dir));
    e.working = e.hand != I_NONE;
    // electric: runs at the network's satisfaction (fractional speed via an accumulator); idle ones draw nothing
    if (e.hand != I_NONE || e.ret) e.demandKJ = proto(e.kind).drawKW * DT;
    if (e.sat <= 0) { e.status = MS_NO_POWER; continue; }
    e.pacc += e.sat;
    if (e.pacc < 1.0f) { e.status = MS_LOW_POWER; continue; }
    e.pacc -= 1.0f;
    e.status = e.hand != I_NONE ? MS_WORKING : MS_IDLE;
    if (e.ret) { e.ret--; continue; }
    if (e.hand == I_NONE) {
      if (!src || !dst) continue;
      const bool filtered = e.kind == E_FILTER_INSERTER;
      if (filtered && e.filter == I_NONE) continue;   // an unset filter inserter does nothing
      const int dlane = isBelt(dst->kind) ? dropLane(*dst, e.dir) : 0;
      auto wanted = [&](ItemId it) {
        if (filtered && it != e.filter) return false;
        if (isBelt(dst->kind)) return beltRoom(*dst, dlane, BELT_SIDELOAD_POS);
        return machineAccepts(*dst, it);
      };
      ItemId pick = I_NONE;
      if (isBelt(src->kind)) {
        // take the front-most wanted item from either lane (ties: lane 0)
        int bl = -1, bi = -1, bp = 32;
        for (int l = 0; l < 2; l++)
          for (int i = 0; i < src->beltN[l]; i++)
            if (src->belt[l][i].pos > bp && wanted(src->belt[l][i].item)) { bl = l; bi = i; bp = src->belt[l][i].pos; break; }
        if (bl >= 0) {
          pick = src->belt[bl][bi].item;
          for (int i = bi + 1; i < src->beltN[bl]; i++) src->belt[bl][i - 1] = src->belt[bl][i];
          src->beltN[bl]--;
        }
      } else {
        int slot = outputSlot(*src, wanted);
        if (slot >= 0) {
          pick = src->inv[slot].item;
          if (!--src->inv[slot].n) src->inv[slot].item = I_NONE;
        }
      }
      if (pick != I_NONE) { e.hand = pick; e.swing = 0; }
    } else {
      if (e.swing < half) { e.swing++; continue; }
      bool ok = false;
      if (dst) {
        if (isBelt(dst->kind)) ok = beltAccept(*dst, dropLane(*dst, e.dir), e.hand, BELT_SIDELOAD_POS);
        else if (machineAccepts(*dst, e.hand)) ok = insertInto(*dst, e.hand, 1) == 1;
      }
      if (ok) { e.hand = I_NONE; e.swing = 0; e.ret = (uint8_t)half; }
    }
  }
}

// ---------------------------------------------------------------- electricity
static constexpr float ACC_CAPACITY_KJ = 5000.f;   // accumulator: 5 MJ

void World::rebuildPower() {
  powerDirty_ = false;
  nets_.clear(); wires_.clear();
  for (auto& e : ents_) { e.net = -1; if (proto(e.kind).power == PW_CONSUMER) e.sat = 0; }
  std::vector<int> poles;
  for (int id = 0; id < (int)ents_.size(); id++) if (ents_[id].alive && proto(ents_[id].kind).power == PW_POLE) poles.push_back(id);
  const int n = (int)poles.size();
  std::vector<int> par(n); for (int i = 0; i < n; i++) par[i] = i;
  auto find = [&](int i) { while (par[i] != i) { par[i] = par[par[i]]; i = par[i]; } return i; };
  struct Edge { float d2; int i, j; };
  std::vector<Edge> edges;
  for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) {
    const Entity& a = ents_[poles[i]]; const Entity& b = ents_[poles[j]];
    float reach = std::min(proto(a.kind).wireReach, proto(b.kind).wireReach);
    float ddx = (float)(a.x - b.x), ddy = (float)(a.y - b.y);
    if (ddx * ddx + ddy * ddy <= reach * reach) { edges.push_back({ddx * ddx + ddy * ddy, i, j}); int ra = find(i), rb = find(j); if (ra != rb) par[std::max(ra, rb)] = std::min(ra, rb); }
  }
  // wires drawn = a minimum spanning forest of the in-reach pairs: same connectivity as the network, far fewer lines
  std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.d2 != b.d2 ? a.d2 < b.d2 : a.i != b.i ? a.i < b.i : a.j < b.j; });
  std::vector<int> par2(n); for (int i = 0; i < n; i++) par2[i] = i;
  auto find2 = [&](int i) { while (par2[i] != i) { par2[i] = par2[par2[i]]; i = par2[i]; } return i; };
  for (auto& ed : edges) { int ra = find2(ed.i), rb = find2(ed.j); if (ra != rb) { par2[ra] = rb; wires_.emplace_back(poles[ed.i], poles[ed.j]); } }
  std::vector<int> netOfRoot(n, -1);
  std::vector<int> netOfPole(n);
  for (int i = 0; i < n; i++) {   // nets are numbered by their lowest pole id: deterministic
    int r = find(i);
    if (netOfRoot[r] < 0) { netOfRoot[r] = (int)nets_.size(); nets_.emplace_back(); }
    netOfPole[i] = netOfRoot[r]; nets_[netOfPole[i]].poles++;
    ents_[poles[i]].net = (int16_t)netOfPole[i];
  }
  for (int i = 0; i < n; i++) {
    const Entity& p = ents_[poles[i]];
    const float half = proto(p.kind).supplyHalf, cx = p.x + 0.5f, cy = p.y + 0.5f;
    int x0 = (int)std::ceil(cx - half - 0.5f), x1 = (int)std::floor(cx + half - 0.5f);
    int y0 = (int)std::ceil(cy - half - 0.5f), y1 = (int)std::floor(cy + half - 0.5f);
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
      if (!inBounds(x, y)) continue;
      int id = tile(x, y).ent;
      if (id < 0) continue;
      Entity& e = ents_[id];
      PowerRole r = proto(e.kind).power;
      if (r == PW_NONE || r == PW_POLE || e.net >= 0) continue;
      e.net = (int16_t)netOfPole[i];
      nets_[e.net].members.push_back(id);
    }
  }
}

void World::stepPower() {
  if (powerDirty_) rebuildPower();
  if (testFreePower_) {
    for (auto& e : ents_) if (e.alive && proto(e.kind).power == PW_CONSUMER) { e.sat = 1; e.demandKJ = 0; }
    return;
  }
  for (auto& net : nets_) {
    double demand = 0, solar = 0, genCap = 0, accStored = 0, accRate = 0, accHead = 0;
    for (int id : net.members) {
      Entity& e = ents_[id];
      switch (proto(e.kind).power) {
        case PW_CONSUMER: demand += e.demandKJ; e.demandKJ = 0; break;
        case PW_SOLAR: solar += proto(e.kind).drawKW * DT; break;
        case PW_GENERATOR:   // available if it holds fuel; fuel is only loaded when energy is actually drawn
          if (e.fuelMJ > 0 || e.inv[0].n) genCap += proto(e.kind).drawKW * DT;
          break;
        case PW_STEAM: {   // capability = the steam on hand (1 unit = 30 kJ); steam is only drawn for energy actually delivered
          e.gen = e.ft[0] == F_STEAM ? (float)std::min<double>(proto(e.kind).drawKW * DT, e.fl[0] * 0.03) : 0.f;
          genCap += e.gen; break;
        }
        case PW_ACCUMULATOR: accStored += e.charge; accRate += proto(e.kind).drawKW * DT; accHead += ACC_CAPACITY_KJ - e.charge; break;   // drawKW = charge/discharge limit
        default: break;
      }
    }
    const double supplyCap = solar + genCap;
    const double dischargeCap = std::min(accRate, accStored);
    double discharge = demand > supplyCap ? std::min(demand - supplyCap, dischargeCap) : 0;
    double charge = demand < supplyCap ? std::min({supplyCap - demand, accRate, accHead}) : 0;
    double avail = supplyCap + discharge;
    double sat = demand <= 1e-9 ? ((supplyCap + dischargeCap) > 0 ? 1.0 : 0.0) : std::min(1.0, avail / demand);
    double served = std::min(demand, avail);                       // energy delivered to consumers
    double genOut = std::max(0.0, std::min(genCap, (served - discharge) + charge - solar));
    energyGeneratedKJ += genOut;
    double storedKJ = 0, capKJ = 0;
    double remCharge = charge, remDis = discharge;
    for (int id : net.members) {
      Entity& e = ents_[id];
      PowerRole r = proto(e.kind).power;
      if (r == PW_STEAM) {
        const double take = genCap > 0 ? genOut * e.gen / genCap : 0;
        const int milli = (int)std::min<double>(e.fl[0], std::ceil(take / 0.03));
        e.fl[0] -= milli; fluidConsumed[F_STEAM] += milli; if (e.fl[0] <= 0) { e.fl[0] = 0; e.ft[0] = F_NONE; }
        e.working = take > 0; e.status = e.working ? MS_WORKING : (e.gen > 0 ? MS_IDLE : MS_NO_INPUT);
      }
      if (r == PW_GENERATOR) e.working = genOut > 0 && e.fuelMJ > 0;
      if (r == PW_GENERATOR && genCap > 0 && genOut > 0 && (e.fuelMJ > 0 || e.inv[0].n)) {
        if (e.fuelMJ <= 0) { consumed[e.inv[0].item]++; e.fuelMJ += itemDef(e.inv[0].item).fuelMJ; takeFrom(e, e.inv[0].item, 1); }
        e.fuelMJ -= (float)(genOut * (proto(e.kind).drawKW * DT / genCap) / 1000.0);
      }
      else if (r == PW_ACCUMULATOR) {
        double dc = std::min({(double)proto(e.kind).drawKW * DT, (double)e.charge, remDis}); e.charge -= (float)dc; remDis -= dc;
        double ch = std::min({(double)proto(e.kind).drawKW * DT, (double)(ACC_CAPACITY_KJ - e.charge), remCharge}); e.charge += (float)ch; remCharge -= ch;
        storedKJ += e.charge; capKJ += ACC_CAPACITY_KJ;
      } else if (r == PW_CONSUMER) e.sat = (float)sat;
    }
    net.demandKW = (float)(demand / DT); net.supplyKW = (float)(supplyCap / DT); net.satisfaction = (float)sat;
    net.storedMJ = (float)(storedKJ / 1000.0); net.capacityMJ = (float)(capKJ / 1000.0);
  }
}

// One list drives both the real step and the profiling step, so they can never drift apart.
#define FF_STEP_PHASES(X) X(stepPlayer) X(stepPower) X(stepDrills) X(stepInserters) X(stepFluidMachines) X(stepModules) X(stepMachines) \
  X(stepLabs) X(stepSilos) X(stepFluidFlow) X(stepTrains) X(stepBelts) X(stepCombat)

void World::step() {
#define X(n) n();
  FF_STEP_PHASES(X)
#undef X
  tick_++;
}

const char* const* World::stepPhaseNames(int& n) {
  static const char* const names[] = {
#define X(n) #n,
    FF_STEP_PHASES(X)
#undef X
  };
  n = (int)(sizeof names / sizeof names[0]);
  return names;
}

void World::stepTimed(uint64_t* ns) {
  int i = 0;
#define X(n) { const auto t0 = std::chrono::steady_clock::now(); n(); ns[i++] += (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count(); }
  FF_STEP_PHASES(X)
#undef X
  tick_++;
}

uint64_t World::checksum() const {
  uint64_t h = 1469598103934665603ull;
  auto mix = [&](uint64_t v) { h ^= v; h *= 1099511628211ull; };
  for (auto& e : ents_) {
    if (!e.alive) continue;
    mix(e.kind); mix(e.station); mix((uint64_t)e.x << 16 | (uint16_t)e.y); mix(e.mineIdx); mix((uint64_t)(int64_t)(e.fuelMJ * 1000)); mix((uint64_t)(int64_t)(e.charge * 100)); mix((uint64_t)(int64_t)(e.pacc * 1000)); mix(e.ug | e.sp << 1 | e.rr[0] << 2 | e.rr[1] << 3);
    for (int l = 0; l < 2; l++) { mix(l + 77); for (int i = 0; i < e.beltN[l]; i++) mix((uint64_t)e.belt[l][i].item << 16 | (uint16_t)e.belt[l][i].pos); }
    for (int i = 0; i < e.nInv; i++) mix((uint64_t)e.inv[i].item << 16 | e.inv[i].n);
    mix((uint64_t)(e.progress * 1000)); mix((uint64_t)(int64_t)(e.modSpeed * 1000) ^ (uint64_t)(int64_t)(e.modProd * 1000) << 20 ^ (uint64_t)(int64_t)(e.prodAcc * 1000) << 40); mix(e.hand); mix(e.filter); mix(e.siloState | (uint64_t)e.siloSat << 8 | (uint64_t)e.siloTimer << 16); mix((uint64_t)(int64_t)(e.hp * 10));
    for (int b = 0; b < 5; b++) mix((uint64_t)(uint32_t)e.fl[b] << 8 | e.ft[b]);
  }
  for (auto& t : trains_) {
    mix(t.id); mix(t.mode | t.state << 8); mix((uint64_t)(int64_t)(t.headOff * 10000)); mix((uint64_t)(int64_t)(t.speed * 1e7)); mix(t.target | (uint64_t)t.lastStation << 8); mix(t.dwell);
    for (auto& s : t.trail) mix((uint64_t)(uint16_t)s.x << 24 | (uint64_t)(uint16_t)s.y << 8 | s.hin << 2 | (s.hout & 7));
    for (auto& c : t.cars) { mix(c.kind); mix((uint64_t)(int64_t)(c.fuelMJ * 1000)); for (int i = 0; i < c.nInv; i++) mix((uint64_t)c.inv[i].item << 16 | c.inv[i].n); }
  }
  for (auto& en : enemies_) { mix((uint64_t)(int64_t)(en.x * 1000)); mix((uint64_t)(int64_t)(en.y * 1000)); mix((uint64_t)(int64_t)(en.hp * 100) ^ (uint64_t)en.state << 40 ^ (uint64_t)en.type << 44); }
  for (float v : pol_) mix((uint64_t)(int64_t)(v * 1000));
  for (size_t i = 0; i < techDone_.size(); i++) if (techDone_[i]) mix(i + 5000);
  for (size_t i = 0; i < techSaved_.size(); i++) if (techSaved_[i] > 0) mix((uint64_t)(techSaved_[i] * 100) << 8 ^ (i + 7000));
  mix((uint64_t)won | winTick << 1); mix((uint64_t)rocketsLaunched << 8 | (uint64_t)satellitesLaunched);
  mix((uint64_t)(int64_t)curTech + 9000); mix((uint64_t)(int64_t)(techProgress * 100));
  mix((uint64_t)(int64_t)(player.health * 100)); mix(kills); mix(structuresLost);
  mix((uint64_t)(int64_t)(player.x * 1000)); mix((uint64_t)(int64_t)(player.y * 1000));
  for (auto& st : player.inv.s) mix((uint64_t)st.item << 16 | st.n);
  return h;
}

}  // namespace ff

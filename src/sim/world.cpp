#include "sim/world.h"
#include <algorithm>

namespace ff {

static constexpr float DT = 1.0f / TICKS_PER_SEC;
static constexpr float FURNACE_MW = 0.09f;      // stone furnace, MJ/s
static constexpr float BURNER_DRILL_MW = 0.15f; // MJ/s
static constexpr float BURNER_DRILL_RATE = 0.25f;  // ore/s
static constexpr int INSERTER_HALF = 36;        // ticks per half swing (1.2s cycle)
static constexpr float ASSEMBLER_SPEED = 0.5f;
static constexpr int FUEL_CAP = 5;
static constexpr int MACHINE_INPUT_CAP = 10;

World::World(int w, int h, uint64_t seed) : w_(w), h_(h), seed_(seed), tiles_(w * h) {}

Entity* World::entityAt(int x, int y) {
  if (!inBounds(x, y)) return nullptr;
  int id = tile(x, y).ent;
  return id < 0 ? nullptr : &ents_[id];
}

int World::place(EntityKind k, int x, int y, Dir d) {
  auto free = [&](int tx, int ty) { return inBounds(tx, ty) && tile(tx, ty).ent < 0 && tile(tx, ty).ground != G_WATER; };
  if (!free(x, y)) return -1;
  int px = x, py = y;
  if (k == E_SPLITTER) { splitterPartner(x, y, d, px, py); if (!free(px, py)) return -1; }
  auto make = [&](int tx, int ty) {
    tile(tx, ty).deco = DECO_NONE;  // building clears trees/rocks
    int id;
    if (!freeList_.empty()) { id = freeList_.back(); freeList_.pop_back(); ents_[id] = Entity(); }
    else { id = (int)ents_.size(); ents_.emplace_back(); }
    Entity& e = ents_[id];
    e.kind = k; e.x = (int16_t)tx; e.y = (int16_t)ty; e.dir = d; e.alive = true;
    switch (k) {
      case E_BURNER_DRILL: e.nInv = 1; break;
      case E_FURNACE: e.nInv = 3; break;
      case E_ASSEMBLER: e.nInv = 5; break;   // 0..2 inputs, 3..4 outputs
      case E_CHEST: e.nInv = 8; break;
      default: break;
    }
    tile(tx, ty).ent = id;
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
  return id;
}

bool World::remove(int x, int y) {
  Entity* e = entityAt(x, y);
  if (!e) return false;
  auto kill = [&](int tx, int ty) {
    int id = tile(tx, ty).ent;
    ents_[id].alive = false; ents_[id].kind = E_NONE;
    tile(tx, ty).ent = -1;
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
    case E_FURNACE: {
      if (d.fuelMJ > 0 && count(e, it) < FUEL_CAP && (e.inv[2].n == 0 || e.inv[2].item == it)) return true;
      if (!smeltingFor(it)) return false;
      return (e.inv[0].n == 0 || e.inv[0].item == it) && e.inv[0].n < MACHINE_INPUT_CAP;
    }
    case E_ASSEMBLER: {
      if (!e.recipe) return false;
      for (int i = 0; i < e.recipe->nIn; i++)
        if (e.recipe->in[i].item == it) return e.inv[i].n < e.recipe->in[i].n * 2 + 1;
      return false;
    }
    case E_CHEST:
      for (int i = 0; i < e.nInv; i++)
        if (e.inv[i].n == 0 || (e.inv[i].item == it && e.inv[i].n < d.stack)) return true;
      return false;
    default: return false;
  }
}

ItemId World::machineTakeOutput(Entity& e) {
  switch (e.kind) {
    case E_FURNACE: if (e.inv[1].n) { ItemId it = e.inv[1].item; takeFrom(e, it, 1); return it; } break;
    case E_ASSEMBLER:
      for (int i = 3; i < 5; i++) if (e.inv[i].n) { ItemId it = e.inv[i].item; e.inv[i].n--; if (!e.inv[i].n) e.inv[i].item = I_NONE; return it; }
      break;
    case E_CHEST:
      for (int i = 0; i < e.nInv; i++) if (e.inv[i].n) { ItemId it = e.inv[i].item; e.inv[i].n--; if (!e.inv[i].n) e.inv[i].item = I_NONE; return it; }
      break;
    default: break;
  }
  return I_NONE;
}

// ---------------------------------------------------------------- drills
void World::stepDrills() {
  for (auto& e : ents_) {
    if (!e.alive || e.kind != E_BURNER_DRILL) continue;
    Tile& t = tile(e.x, e.y);
    e.working = false;
    if (t.ore == I_NONE || t.oreAmount == 0) continue;
    if (e.fuelMJ <= 0 && e.inv[0].n) {
      e.fuelMJ += itemDef(e.inv[0].item).fuelMJ; takeFrom(e, e.inv[0].item, 1);
    }
    if (e.fuelMJ <= 0) continue;
    e.fuelMJ -= BURNER_DRILL_MW * DT;
    e.working = true;
    e.mineProgress += BURNER_DRILL_RATE * DT;
    if (e.mineProgress >= 1.0f) {
      Entity* out = entityAt(e.x + dx(e.dir), e.y + dy(e.dir));
      bool ok = false;
      if (out) {
        if (isBelt(out->kind)) ok = beltAccept(*out, dropLane(*out, e.dir), t.ore, BELT_SIDELOAD_POS);
        else if (machineAccepts(*out, t.ore)) ok = insertInto(*out, t.ore, 1) == 1;
      }
      if (ok) {
        e.mineProgress -= 1.0f; t.oreAmount--; e.produced++; produced[t.ore]++;
        if (t.oreAmount == 0) t.ore = I_NONE;
      } else e.mineProgress = 1.0f;  // output blocked: wait
    }
  }
}

// ---------------------------------------------------------------- machines
void World::stepMachines() {
  for (auto& e : ents_) {
    if (!e.alive) continue;
    if (e.kind == E_FURNACE) {
      e.working = false;
      if (!e.recipe && e.inv[0].n) e.recipe = smeltingFor(e.inv[0].item);
      if (!e.recipe) continue;
      const Recipe* r = e.recipe;
      bool haveIn = e.inv[0].n >= r->in[0].n && e.inv[0].item == r->in[0].item;
      bool outOk = e.inv[1].n == 0 || (e.inv[1].item == r->out[0].item && e.inv[1].n + r->out[0].n <= itemDef(r->out[0].item).stack);
      if (e.progress == 0 && !(haveIn && outOk)) { if (!e.inv[0].n) e.recipe = nullptr; continue; }
      if (e.fuelMJ <= 0 && e.inv[2].n) { e.fuelMJ += itemDef(e.inv[2].item).fuelMJ; takeFrom(e, e.inv[2].item, 1); }
      if (e.fuelMJ <= 0) continue;
      if (e.progress == 0) { takeFrom(e, r->in[0].item, r->in[0].n); }
      e.fuelMJ -= FURNACE_MW * DT; e.working = true;
      e.progress += DT;
      if (e.progress >= r->timeSec) {
        e.progress = 0;
        e.inv[1] = {r->out[0].item, (uint16_t)(e.inv[1].n + r->out[0].n)};
        e.produced++; produced[r->out[0].item] += r->out[0].n;
        if (!e.inv[0].n) e.recipe = nullptr;
      }
    } else if (e.kind == E_ASSEMBLER) {
      e.working = false;
      if (!e.recipe) continue;
      const Recipe* r = e.recipe;
      if (e.progress == 0) {
        bool ok = true;
        for (int i = 0; i < r->nIn; i++) if (e.inv[i].item != r->in[i].item || e.inv[i].n < r->in[i].n) ok = false;
        for (int i = 0; i < r->nOut; i++) {
          Stack& o = e.inv[3 + i];
          if (o.n && (o.item != r->out[i].item || o.n + r->out[i].n > itemDef(o.item).stack)) ok = false;
        }
        if (!ok) continue;
        for (int i = 0; i < r->nIn; i++) { e.inv[i].n -= r->in[i].n; if (!e.inv[i].n) e.inv[i].item = I_NONE; }
        e.progress = 1e-6f;
      }
      e.working = true;
      e.progress += DT * ASSEMBLER_SPEED;
      if (e.progress >= r->timeSec) {
        e.progress = 0;
        for (int i = 0; i < r->nOut; i++) {
          Stack& o = e.inv[3 + i]; o.item = r->out[i].item; o.n += r->out[i].n;
          produced[r->out[i].item] += r->out[i].n;
        }
        e.produced++;
      }
    }
  }
}

// ---------------------------------------------------------------- inserters
void World::stepInserters() {
  for (auto& e : ents_) {
    if (!e.alive || e.kind != E_INSERTER) continue;
    Entity* src = entityAt(e.x - dx(e.dir), e.y - dy(e.dir));
    Entity* dst = entityAt(e.x + dx(e.dir), e.y + dy(e.dir));
    e.working = e.hand != I_NONE;
    if (e.ret) { e.ret--; continue; }
    if (e.hand == I_NONE) {
      if (!src || !dst) continue;
      // find an item the destination wants
      ItemId pick = I_NONE;
      const int dlane = isBelt(dst->kind) ? dropLane(*dst, e.dir) : 0;
      auto wanted = [&](ItemId it) {
        if (isBelt(dst->kind)) return beltRoom(*dst, dlane, BELT_SIDELOAD_POS);
        return machineAccepts(*dst, it);
      };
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
        // peek at outputs
        Entity probe = *src; ItemId it = machineTakeOutput(probe);
        if (it != I_NONE && wanted(it)) { pick = machineTakeOutput(*src); }
        else if (src->kind == E_CHEST) {
          for (int i = 0; i < src->nInv; i++) if (src->inv[i].n && wanted(src->inv[i].item)) { pick = src->inv[i].item; takeFrom(*src, pick, 1); break; }
        }
      }
      if (pick != I_NONE) { e.hand = pick; e.swing = 0; }
    } else {
      if (e.swing < INSERTER_HALF) { e.swing++; continue; }
      bool ok = false;
      if (dst) {
        if (isBelt(dst->kind)) ok = beltAccept(*dst, dropLane(*dst, e.dir), e.hand, BELT_SIDELOAD_POS);
        else if (machineAccepts(*dst, e.hand)) ok = insertInto(*dst, e.hand, 1) == 1;
      }
      if (ok) { e.hand = I_NONE; e.swing = 0; e.ret = INSERTER_HALF; }
    }
  }
}

void World::step() {
  stepPlayer();
  stepDrills();
  stepInserters();
  stepMachines();
  stepBelts();
  tick_++;
}

uint64_t World::checksum() const {
  uint64_t h = 1469598103934665603ull;
  auto mix = [&](uint64_t v) { h ^= v; h *= 1099511628211ull; };
  for (auto& e : ents_) {
    if (!e.alive) continue;
    mix(e.kind); mix((uint64_t)e.x << 16 | (uint16_t)e.y); mix(e.ug | e.sp << 1 | e.rr[0] << 2 | e.rr[1] << 3);
    for (int l = 0; l < 2; l++) { mix(l + 77); for (int i = 0; i < e.beltN[l]; i++) mix((uint64_t)e.belt[l][i].item << 16 | (uint16_t)e.belt[l][i].pos); }
    for (int i = 0; i < e.nInv; i++) mix((uint64_t)e.inv[i].item << 16 | e.inv[i].n);
    mix((uint64_t)(e.progress * 1000)); mix(e.hand);
  }
  mix((uint64_t)(int64_t)(player.x * 1000)); mix((uint64_t)(int64_t)(player.y * 1000));
  for (auto& st : player.inv.s) mix((uint64_t)st.item << 16 | st.n);
  return h;
}

}  // namespace ff

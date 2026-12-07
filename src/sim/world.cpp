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
  if (!inBounds(x, y) || tile(x, y).ent >= 0 || tile(x, y).ground == G_WATER) return -1;
  tile(x, y).deco = DECO_NONE;  // building clears trees/rocks
  int id;
  if (!freeList_.empty()) { id = freeList_.back(); freeList_.pop_back(); ents_[id] = Entity(); }
  else { id = (int)ents_.size(); ents_.emplace_back(); }
  Entity& e = ents_[id];
  e.kind = k; e.x = (int16_t)x; e.y = (int16_t)y; e.dir = d; e.alive = true;
  switch (k) {
    case E_BURNER_DRILL: e.nInv = 1; break;
    case E_FURNACE: e.nInv = 3; break;
    case E_ASSEMBLER: e.nInv = 5; break;   // 0..2 inputs, 3..4 outputs
    case E_CHEST: e.nInv = 8; break;
    default: break;
  }
  tile(x, y).ent = id;
  beltDirty_ = true;
  return id;
}

bool World::remove(int x, int y) {
  Entity* e = entityAt(x, y);
  if (!e) return false;
  int id = tile(x, y).ent;
  e->alive = false; e->kind = E_NONE;
  tile(x, y).ent = -1;
  freeList_.push_back(id);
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
bool World::beltAccept(Entity& b, ItemId it, int16_t pos) {
  if (b.beltN >= BELT_MAX) return false;
  // keep sorted by pos descending; enforce spacing against neighbours
  int idx = 0;
  while (idx < b.beltN && b.belt[idx].pos > pos) idx++;
  if (idx > 0 && b.belt[idx - 1].pos - pos < BELT_SPACING) return false;
  if (idx < b.beltN && pos - b.belt[idx].pos < BELT_SPACING) return false;
  for (int i = b.beltN; i > idx; i--) b.belt[i] = b.belt[i - 1];
  b.belt[idx] = {it, pos};
  b.beltN++;
  return true;
}

void World::rebuildBeltOrder() {
  // Downstream-first order so a belt always moves before the belt feeding it:
  // handed-over items never move twice in one tick and build order is irrelevant.
  beltOrder_.clear();
  std::vector<uint8_t> mark(ents_.size(), 0);   // 1 = on current chain, 2 = done
  std::vector<int> chain;
  for (int id0 = 0; id0 < (int)ents_.size(); id0++) {
    if (!ents_[id0].alive || ents_[id0].kind != E_BELT || mark[id0]) continue;
    chain.clear();
    int id = id0;
    while (id >= 0 && !mark[id]) {
      mark[id] = 1; chain.push_back(id);
      const Entity& b = ents_[id];
      const Entity* n = entityAt(b.x + dx(b.dir), b.y + dy(b.dir));
      id = (n && n->kind == E_BELT && (n->dir + 2) % 4 != b.dir) ? tile(n->x, n->y).ent : -1;
    }
    for (int i = (int)chain.size() - 1; i >= 0; i--) { beltOrder_.push_back(chain[i]); mark[chain[i]] = 2; }
  }
  beltDirty_ = false;
}

void World::stepBelts() {
  if (beltDirty_) rebuildBeltOrder();
  for (int id : beltOrder_) {
    Entity& b = ents_[id];
    Entity* next = entityAt(b.x + dx(b.dir), b.y + dy(b.dir));
    bool nextBelt = next && next->kind == E_BELT && (next->dir + 2) % 4 != b.dir;
    for (int i = 0; i < b.beltN; i++) {
      int target = b.belt[i].pos + BELT_SPEED;
      int limit = i == 0 ? BELT_LEN - 1 : b.belt[i - 1].pos - BELT_SPACING;
      if (i == 0 && nextBelt && target >= BELT_LEN) {
        // carry the overflow into the next tile (it already moved this tick)
        if (beltAccept(*next, b.belt[0].item, (int16_t)(target - BELT_LEN))) {
          for (int j = 1; j < b.beltN; j++) b.belt[j - 1] = b.belt[j];
          b.beltN--; i--; continue;
        }
      }
      if (target > limit) target = limit;
      if (target < b.belt[i].pos) target = b.belt[i].pos;
      b.belt[i].pos = (int16_t)target;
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

// Does entity accept `it`? Belts: only if space near insertion point.
static bool beltHasRoom(const Entity& b, int pos) {
  if (b.beltN >= BELT_MAX) return false;
  for (int i = 0; i < b.beltN; i++) if (std::abs(b.belt[i].pos - pos) < BELT_SPACING) return false;
  return true;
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
        if (out->kind == E_BELT) ok = beltAccept(*out, t.ore, BELT_LEN / 2);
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
      ItemId pick = I_NONE; int beltIdx = -1;
      auto wanted = [&](ItemId it) {
        if (dst->kind == E_BELT) return beltHasRoom(*dst, BELT_LEN / 2);
        return machineAccepts(*dst, it);
      };
      if (src->kind == E_BELT) {
        for (int i = 0; i < src->beltN; i++)
          if (src->belt[i].pos > 32 && wanted(src->belt[i].item)) { pick = src->belt[i].item; beltIdx = i; break; }
        if (pick != I_NONE) {
          for (int i = beltIdx + 1; i < src->beltN; i++) src->belt[i - 1] = src->belt[i];
          src->beltN--;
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
        if (dst->kind == E_BELT) ok = beltAccept(*dst, e.hand, BELT_LEN / 2);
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
    mix(e.kind); mix((uint64_t)e.x << 16 | (uint16_t)e.y);
    for (int i = 0; i < e.beltN; i++) mix((uint64_t)e.belt[i].item << 16 | (uint16_t)e.belt[i].pos);
    for (int i = 0; i < e.nInv; i++) mix((uint64_t)e.inv[i].item << 16 | e.inv[i].n);
    mix((uint64_t)(e.progress * 1000)); mix(e.hand);
  }
  mix((uint64_t)(int64_t)(player.x * 1000)); mix((uint64_t)(int64_t)(player.y * 1000));
  for (auto& st : player.inv.s) mix((uint64_t)st.item << 16 | st.n);
  return h;
}

}  // namespace ff

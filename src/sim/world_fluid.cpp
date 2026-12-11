// Fluids: pipes, undergrounds, tanks, pumps, boilers/engines, pumpjacks, and the fluid boxes of crafters.
//
// Model (deliberately simple and fully integer, so it is deterministic):
//  * Every fluid entity owns up to 5 fluid boxes holding one fluid type each, in milli-units.
//  * Boxes are joined by links: a pipe tile to the pipe/machine port it touches (both sides must have a port
//    facing the other), and the two ends of an underground pipe pair.
//  * Each tick, eight relaxation passes move fluid across every link toward equal FILL FRACTION (not equal
//    amount), scaled by the link counts so no box can be overdrawn or overfilled.
//  * A box accepts only its own fluid type; a pipe holding crude never takes water. Mixed networks simply block.
// This is NOT Factorio's flow solver: throughput over long pipes is qualitatively similar (it drops with length)
// but the numbers differ. See docs/ROADMAP.md.
#include "sim/world.h"
#include <algorithm>

namespace ff {

static constexpr float DT = 1.0f / TICKS_PER_SEC;
static constexpr int FLOW_PASSES = 8;                // relaxation passes per tick
static constexpr int PUMP_MILLI_PER_TICK = 20000;     // offshore pump: 1200 units/s
static constexpr int PUMPJACK_MILLI_PER_PCT_S = 100;  // pumpjack: 10 units/s at 100% yield (milli-units per second per percent)
static constexpr uint32_t PUMPJACK_DEPLETE = 3000000; // milli-units pumped per 1% of yield lost (min 20%)
static constexpr int BOILER_STEAM_PER_TICK = 1000;    // 60 steam/s
static constexpr float BOILER_MJ_PER_STEAM = 0.00003f; // 1.8 MW / 60 steam per s / 1000 milli

static void rot(int n, int d, int& x, int& y, int& vx, int& vy) {
  for (int i = 0; i < d; i++) { int nx = n - 1 - y, ny = x; x = nx; y = ny; int nvx = -vy, nvy = vx; vx = nvx; vy = nvy; }
}

int World::portsOf(const Entity& e, PortPos* out) const {
  const FluidDef* d = fluidDef(e.kind);
  if (!d) return 0;
  for (int i = 0; i < d->nPorts; i++) {
    const FluidPort& p = d->ports[i];
    int x = p.lx, y = p.ly, vx = p.ox, vy = p.oy;
    rot(d->n, e.dir, x, y, vx, vy);
    out[i] = {e.x + x, e.y + y, e.x + x + vx, e.y + y + vy, p.box};
  }
  return d->nPorts;
}

int World::fluidCap(const Entity& e, int box) const {
  const FluidDef* d = fluidDef(e.kind);
  if (!d || box < 0 || box >= d->nBox) return 0;
  if (isCrafter(e.kind)) {
    if (!e.recipe) return 0;
    for (int i = 0; i < e.recipe->nFin; i++) if (e.recipe->fin[i].box == box) return d->capU[box] * 1000;
    for (int i = 0; i < e.recipe->nFout; i++) if (e.recipe->fout[i].box == box) return d->capU[box] * 1000;
    return 0;
  }
  return d->capU[box] * 1000;
}

FluidId World::fluidFilter(const Entity& e, int box) const {
  if (isCrafter(e.kind) && e.recipe) {
    for (int i = 0; i < e.recipe->nFin; i++) if (e.recipe->fin[i].box == box) return e.recipe->fin[i].f;
    for (int i = 0; i < e.recipe->nFout; i++) if (e.recipe->fout[i].box == box) return e.recipe->fout[i].f;
  }
  if (e.kind == E_BOILER) return box == 0 ? F_WATER : F_STEAM;
  if (e.kind == E_STEAM_ENGINE) return F_STEAM;
  if (e.kind == E_PUMPJACK) return F_CRUDE;
  if (e.kind == E_OFFSHORE_PUMP) return F_WATER;
  return F_NONE;
}

void World::setRecipe(Entity& e, const Recipe* r) {
  e.recipe = r; e.progress = 0;
  for (int b = 0; b < 5; b++) { e.fl[b] = 0; e.ft[b] = F_NONE; }
}

// Partner of an underground pipe: the first underground pipe found behind it (opposite its open end) within range,
// accepted only if it faces back. Mutual by construction.
static int ugPipePartner(const World& w, const Entity& a) {
  const Dir back = (Dir)((a.dir + 2) & 3);
  for (int i = 1; i <= UG_MAX_DIST * 2; i++) {
    const Entity* b = w.entityAt(a.x + dx(back) * i, a.y + dy(back) * i);
    if (!b || b->kind != E_PIPE_UG) continue;        // the tunnel passes under anything else
    return b->dir == back ? (int)(b - w.entities().data()) : -1;
  }
  return -1;
}

void World::rebuildFluids() {
  fluidDirty_ = false;
  flinks_.clear();
  fdeg_.assign(ents_.size() * 5, 0);
  PortPos pa[8], pb[8];
  for (int id = 0; id < (int)ents_.size(); id++) {
    const Entity& a = ents_[id];
    if (!a.alive || !fluidDef(a.kind)) continue;
    const int na = portsOf(a, pa);
    for (int i = 0; i < na; i++) {
      const Tile* t = inBounds(pa[i].ox, pa[i].oy) ? &tile(pa[i].ox, pa[i].oy) : nullptr;
      if (!t || t->ent <= id) continue;               // each pair once: lower id looks upward
      const Entity& b = ents_[t->ent];
      if (!fluidDef(b.kind)) continue;
      const int nb = portsOf(b, pb);
      for (int j = 0; j < nb; j++)
        if (pb[j].ox == pa[i].ix && pb[j].oy == pa[i].iy && pb[j].ix == pa[i].ox && pb[j].iy == pa[i].oy) {
          flinks_.push_back({id, pa[i].box, t->ent, pb[j].box});
          fdeg_[id * 5 + pa[i].box]++; fdeg_[t->ent * 5 + pb[j].box]++;
        }
    }
    if (a.kind == E_PIPE_UG) {
      int p = ugPipePartner(*this, a);
      if (p > id && ugPipePartner(*this, ents_[p]) == id) { flinks_.push_back({id, 0, p, 0}); fdeg_[id * 5]++; fdeg_[p * 5]++; }
    }
  }
  fdelta_.assign(ents_.size() * 5, 0);
}

uint8_t World::pipeMask(const Entity& e) const {
  uint8_t m = 0;
  PortPos pa[8], pb[8];
  const int na = portsOf(e, pa);
  for (int i = 0; i < na; i++) {
    if (!inBounds(pa[i].ox, pa[i].oy)) continue;
    const Entity* b = entityAt(pa[i].ox, pa[i].oy);
    if (!b || !fluidDef(b->kind)) continue;
    const int nb = portsOf(*b, pb);
    for (int j = 0; j < nb; j++)
      if (pb[j].ox == pa[i].ix && pb[j].oy == pa[i].iy && pb[j].ix == pa[i].ox && pb[j].iy == pa[i].oy && fluidCap(*b, pb[j].box) > 0) {
        int vx = pa[i].ox - pa[i].ix, vy = pa[i].oy - pa[i].iy;
        m |= 1u << (vx > 0 ? D_E : vx < 0 ? D_W : vy > 0 ? D_S : D_N);
      }
  }
  return m;
}

// Is moving fluid `f` from box (a,ba) to box (b,bb) allowed?
static inline bool canMove(const World& w, const Entity& a, int ba, const Entity& b, int bb, FluidId f, const FluidDef& da, const FluidDef& db) {
  if (!(da.mode[ba] & FM_OUT) || !(db.mode[bb] & FM_IN)) return false;
  if (b.ft[bb] != F_NONE && b.ft[bb] != f) return false;
  FluidId flt = w.fluidFilter(b, bb);
  return flt == F_NONE || flt == f;
  (void)a;
}

void World::stepFluidFlow() {
  if (fluidDirty_) rebuildFluids();
  if (fdelta_.size() != ents_.size() * 5) { fdelta_.assign(ents_.size() * 5, 0); fdeg_.resize(ents_.size() * 5, 0); }
  // Capacities only change when a recipe changes, never inside a tick: look them up once, not once per relaxation pass.
  fcap_.resize(flinks_.size() * 2);
  for (size_t i = 0; i < flinks_.size(); i++) { fcap_[2 * i] = fluidCap(ents_[flinks_[i].a], flinks_[i].ba); fcap_[2 * i + 1] = fluidCap(ents_[flinks_[i].b], flinks_[i].bb); }
  for (int pass = 0; pass < FLOW_PASSES; pass++) {
    bool moved = false;   // a pass that moves nothing leaves the state untouched, so every later pass would move nothing too
    for (size_t li = 0; li < flinks_.size(); li++) {
      const FluidLink& l = flinks_[li];
      Entity& A = ents_[l.a]; Entity& B = ents_[l.b];
      const int capA = fcap_[2 * li], capB = fcap_[2 * li + 1];
      if (capA <= 0 || capB <= 0) continue;
      const int64_t fa = A.fl[l.ba], fb = B.fl[l.bb];
      const int64_t t = (fa * capB - fb * capA) / (capA + capB);
      if (t == 0) continue;
      Entity* src = &A; Entity* dst = &B; int sb = l.ba, db = l.bb; int64_t amt = t;
      if (t < 0) { src = &B; dst = &A; sb = l.bb; db = l.ba; amt = -t; }
      const FluidId f = (FluidId)src->ft[sb];
      if (f == F_NONE) continue;
      if (!canMove(*this, *src, sb, *dst, db, f, *fluidDef(src->kind), *fluidDef(dst->kind))) continue;
      // move 2/(2d+1) of the equilibrium amount, d = the larger link count of the two boxes: never more than 1/d, so a
      // box cannot be overdrawn or overfilled by all its links together, and the factor stays under 1/2 so a
      // checkerboard of levels is damped rather than preserved
      const int d = std::max<int>(fdeg_[l.a * 5 + l.ba], fdeg_[l.b * 5 + l.bb]);
      const int32_t m = (int32_t)(amt * 2 / (2 * d + 1));
      if (m <= 0) continue;
      const int si = (int)(src - ents_.data()) * 5 + sb, di = (int)(dst - ents_.data()) * 5 + db;
      fdelta_[si] -= m; fdelta_[di] += m;
      dst->ft[db] = f; moved = true;
    }
    bool cleared = false;
    for (const FluidLink& l : flinks_) {
      for (int s = 0; s < 2; s++) {
        Entity& E = ents_[s ? l.b : l.a]; const int b = s ? l.bb : l.ba;
        int32_t& d = fdelta_[(s ? l.b : l.a) * 5 + b];
        if (d) { E.fl[b] += d; d = 0; }
        if (E.fl[b] <= 0) { if (E.ft[b] != F_NONE) cleared = true; E.fl[b] = 0; E.ft[b] = F_NONE; }
      }
    }
    if (!moved && !cleared) break;   // nothing moved and nothing was reset: a fixed point, so every later pass would do nothing too
  }
}

// ---------------------------------------------------------------- pumps, pumpjacks, boilers
void World::stepFluidMachines() {
  for (auto& e : ents_) {
    if (!e.alive) continue;
    switch (e.kind) {
      case E_OFFSHORE_PUMP: {
        const int cap = fluidCap(e, 0);
        const int room = cap - e.fl[0];
        e.working = false; e.status = MS_OUTPUT_FULL;
        if (room <= 0 || (e.ft[0] != F_NONE && e.ft[0] != F_WATER)) break;
        const int add = std::min(room, PUMP_MILLI_PER_TICK);
        e.fl[0] += add; e.ft[0] = F_WATER; fluidProduced[F_WATER] += add;
        e.working = true; e.status = MS_WORKING;
      } break;
      case E_PUMPJACK: {
        e.working = false;
        const int yield = inBounds(e.x + 1, e.y + 1) ? tile(e.x + 1, e.y + 1).oil : 0;
        if (!yield) { e.status = MS_NO_ORE; break; }
        const int room = fluidCap(e, 0) - e.fl[0];
        if (room <= 0 || (e.ft[0] != F_NONE && e.ft[0] != F_CRUDE)) { e.status = MS_OUTPUT_FULL; break; }
        e.demandKJ = proto(e.kind).drawKW * DT;
        if (e.sat <= 0) { e.status = MS_NO_POWER; break; }
        const int tot = e.facc + (int)(PUMPJACK_MILLI_PER_PCT_S * yield * e.sat);
        const int out = std::min(tot / TICKS_PER_SEC, room);
        e.facc = tot % TICKS_PER_SEC;
        e.fl[0] += out; if (out) e.ft[0] = F_CRUDE;
        fluidProduced[F_CRUDE] += out;
        e.pumped += out;
        Tile& t = tile(e.x + 1, e.y + 1);
        while (e.pumped >= PUMPJACK_DEPLETE) { e.pumped -= PUMPJACK_DEPLETE; if (t.oil > 20) t.oil--; }
        e.working = true; e.status = e.sat < 0.99f ? MS_LOW_POWER : MS_WORKING;
      } break;
      case E_BOILER: {
        e.working = false;
        int s = std::min(BOILER_STEAM_PER_TICK, fluidCap(e, 1) - e.fl[1]);
        if (s <= 0) { e.status = MS_OUTPUT_FULL; break; }
        const bool haveWater = e.ft[0] == F_WATER && e.fl[0] > 0;
        if (!haveWater) { e.status = MS_NO_INPUT; break; }
        s = std::min(s, e.fl[0] * 10);                        // 1 water -> 10 steam (6 water/s -> 60 steam/s)
        float need = s * BOILER_MJ_PER_STEAM;
        if (e.fuelMJ < need && e.inv[0].n) { consumed[e.inv[0].item]++; e.fuelMJ += itemDef(e.inv[0].item).fuelMJ; takeFrom(e, e.inv[0].item, 1); }
        if (e.fuelMJ < need) { s = (int)(e.fuelMJ / BOILER_MJ_PER_STEAM); need = s * BOILER_MJ_PER_STEAM; }
        if (s <= 0) { e.status = MS_NO_FUEL; break; }
        e.fuelMJ -= need;
        e.fl[0] -= (s + 9) / 10; if (e.fl[0] < 0) e.fl[0] = 0; if (!e.fl[0]) e.ft[0] = F_NONE;
        e.fl[1] += s; e.ft[1] = F_STEAM;
        fluidConsumed[F_WATER] += (s + 9) / 10; fluidProduced[F_STEAM] += s;
        e.working = true; e.status = MS_WORKING;
      } break;
      default: break;
    }
  }
}

}  // namespace ff

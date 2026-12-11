// Save / load. One symmetric serializer (`io`) walks every piece of persistent state field by field, for both directions, so the two can't drift apart
// and struct padding never reaches the file. Derived caches (power nets, belt order, fluid links, train occupancy, combat id lists) are rebuilt after
// a load. The file ends with World::checksum(); a load that doesn't reproduce it is refused and the running world is left untouched.
#include "sim/world.h"
#include <cstring>

namespace ff {

namespace {
uint64_t fnv(const uint8_t* d, size_t n) { uint64_t h = 1469598103934665603ull; for (size_t i = 0; i < n; i++) { h ^= d[i]; h *= 1099511628211ull; } return h; }
constexpr uint32_t kMagic = 0x56534646u;   // "FFSV"
constexpr uint32_t kVersion = 1;

struct Ar {
  bool wr; std::vector<uint8_t>* out = nullptr; const uint8_t* in = nullptr; size_t n = 0, pos = 0; bool ok = true;
  template <class T> void sc(T& v) {
    static_assert(std::is_trivially_copyable<T>::value, "scalar");
    if (wr) { const uint8_t* b = reinterpret_cast<const uint8_t*>(&v); out->insert(out->end(), b, b + sizeof(T)); }
    else if (pos + sizeof(T) > n) { ok = false; v = T(); }
    else { std::memcpy(&v, in + pos, sizeof(T)); pos += sizeof(T); }
  }
  size_t count(size_t have) {   // element count of a vector; refuses counts the rest of the file could not hold
    uint32_t c = (uint32_t)have; sc(c);
    if (!wr && (size_t)c > n - std::min(pos, n)) { ok = false; c = 0; }
    return c;
  }
  template <class T, class F> void vec(std::vector<T>& v, F f) { const size_t c = count(v.size()); if (!wr) v.assign(c, T()); for (auto& x : v) f(x); }
};

void ioRecipe(Ar& a, const Recipe*& r) {
  int16_t i = r ? (int16_t)(r - recipes().data()) : (int16_t)-1; a.sc(i);
  if (!a.wr) { if (i >= 0 && i < (int16_t)recipes().size()) r = &recipes()[i]; else { r = nullptr; if (i != -1) a.ok = false; } }
}
void ioStack(Ar& a, Stack& s) { a.sc(s.item); a.sc(s.n); }
void ioEntity(Ar& a, Entity& e) {
  a.sc(e.kind); a.sc(e.dir); a.sc(e.x); a.sc(e.y); a.sc(e.alive);
  for (auto& l : e.belt) for (auto& b : l) { a.sc(b.item); a.sc(b.pos); }
  a.sc(e.beltN[0]); a.sc(e.beltN[1]);
  a.sc(e.net); a.sc(e.sat); a.sc(e.demandKJ); a.sc(e.pacc); a.sc(e.charge); a.sc(e.hp);
  a.sc(e.mineIdx); a.sc(e.station); a.sc(e.filter); a.sc(e.ug); a.sc(e.sp); a.sc(e.rr[0]); a.sc(e.rr[1]); a.sc(e.link);
  for (auto& f : e.fl) a.sc(f);
  for (auto& f : e.ft) a.sc(f);
  a.sc(e.facc); a.sc(e.pumped); a.sc(e.gen);
  for (auto& s : e.inv) ioStack(a, s);
  a.sc(e.nInv); ioRecipe(a, e.recipe);
  a.sc(e.progress); a.sc(e.fuelMJ); a.sc(e.mineProgress); a.sc(e.produced);
  a.sc(e.hand); a.sc(e.swing); a.sc(e.ret); a.sc(e.status);
  a.sc(e.modSpeed); a.sc(e.modProd); a.sc(e.modEnergy); a.sc(e.prodAcc);
  a.sc(e.siloState); a.sc(e.siloSat); a.sc(e.siloTimer); a.sc(e.working);
  if (!a.wr && (e.nInv < 0 || e.nInv > 8)) a.ok = false;
}
}  // namespace

template <class A> static void ioPlayer(A& a, Player& p) {
  a.sc(p.x); a.sc(p.y); a.sc(p.vx); a.sc(p.vy); a.sc(p.facing); a.sc(p.walkPhase); a.sc(p.moving);
  a.sc(p.health); a.sc(p.maxHealth); a.sc(p.deathX); a.sc(p.deathY); a.sc(p.deathTick);
  a.sc(p.bullets); a.sc(p.gunCd); a.sc(p.hurtTick); a.sc(p.deaths); a.sc(p.invuln);
  for (auto& s : p.inv.s) ioStack(a, s);
  a.sc(p.mining); a.sc(p.mineX); a.sc(p.mineY); a.sc(p.mineProgress); a.sc(p.mineNeed);
  a.sc(p.queueN);
  if (!a.wr && (p.queueN < 0 || p.queueN > Player::QUEUE_MAX)) { a.ok = false; p.queueN = 0; }
  for (auto& j : p.queue) { ioRecipe(a, j.r); a.sc(j.t); }
  a.sc(p.msg); a.sc(p.msgTick); a.sc(p.tilesWalkedMilli);
}

std::vector<uint8_t> World::saveBytes() const {
  std::vector<uint8_t> out; out.reserve(1 << 20);
  Ar a; a.wr = true; a.out = &out;
  World& self = const_cast<World&>(*this);   // io() is shared with load; in write mode it never modifies
  uint32_t magic = kMagic, ver = kVersion, ni = I_COUNT, ne = E_COUNT, nr = (uint32_t)recipes().size(), nt = (uint32_t)techs().size();
  a.sc(magic); a.sc(ver); a.sc(ni); a.sc(ne); a.sc(nr); a.sc(nt);
  int32_t w = w_, h = h_; a.sc(w); a.sc(h); uint64_t seed = seed_; a.sc(seed);
  self.io(&a);
  uint64_t cs = checksum(); a.sc(cs);
  uint64_t hh = fnv(out.data(), out.size()); a.sc(hh);   // whole-file hash: catches damage the world checksum doesn't cover
  return out;
}

void World::io(void* arp) {
  Ar& a = *static_cast<Ar*>(arp);
  a.sc(tick_);
  for (auto& t : tiles_) { a.sc(t.ground); a.sc(t.deco); a.sc(t.ore); a.sc(t.oreAmount); a.sc(t.ent); a.sc(t.oil); }
  a.vec(ents_, [&](Entity& e) { ioEntity(a, e); });
  a.vec(freeList_, [&](int& v) { a.sc(v); });
  a.vec(trains_, [&](Train& t) {
    a.sc(t.id); a.vec(t.cars, [&](Entity& e) { ioEntity(a, e); });
    a.vec(t.trail, [&](TrainStep& s) { a.sc(s.x); a.sc(s.y); a.sc(s.hin); a.sc(s.hout); });
    a.sc(t.headOff); a.sc(t.speed); a.sc(t.mode); a.sc(t.state); a.sc(t.target); a.sc(t.lastStation); a.sc(t.dwell); a.sc(t.idle); a.sc(t.retry); a.sc(t.cargoSig);
  });
  a.sc(nextTrainId_);
  a.vec(enemies_, [&](Enemy& e) { a.sc(e.x); a.sc(e.y); a.sc(e.hp); a.sc(e.type); a.sc(e.state); a.sc(e.anim); a.sc(e.ang); a.sc(e.home); a.sc(e.target); a.sc(e.cd); });
  a.vec(pol_, [&](float& v) { a.sc(v); });
  a.vec(polAbsorb_, [&](float& v) { a.sc(v); });
  a.sc(evolution); a.sc(pollutionMade); a.sc(kills); a.sc(structuresLost); a.sc(nestsDestroyed); a.sc(enemiesOn);
  for (auto& v : produced) a.sc(v);
  for (auto& v : consumed) a.sc(v);
  a.sc(energyGeneratedKJ);
  for (auto& v : fluidProduced) a.sc(v);
  for (auto& v : fluidConsumed) a.sc(v);
  a.sc(trainOverlaps); a.sc(trainFuelMJ); a.sc(trainTiles);
  a.sc(researchOn); a.sc(curTech); a.sc(techProgress);
  { uint32_t nd = (uint32_t)techDone_.size(); a.sc(nd); if (!a.wr) { if (nd > 4096) { a.ok = false; nd = 0; } techDone_.assign(nd, false); } for (uint32_t i = 0; i < nd; i++) { uint8_t b = techDone_[i]; a.sc(b); techDone_[i] = b != 0; } }
  a.vec(techSaved_, [&](float& v) { a.sc(v); });
  a.sc(turretBonus_); a.sc(lastTechDone); a.sc(lastTechTick); a.sc(unitsResearched);
  a.sc(won); a.sc(winTick); a.sc(rocketsLaunched); a.sc(satellitesLaunched);
  ioPlayer(a, player);
}

bool World::loadBytes(const uint8_t* data, size_t size, std::string* err) {
  auto fail = [&](const char* m) { if (err) *err = m; return false; };
  Ar a; a.wr = false; a.in = data; a.n = size;
  uint32_t magic = 0, ver = 0, ni = 0, ne = 0, nr = 0, nt = 0; int32_t w = 0, h = 0; uint64_t seed = 0;
  a.sc(magic); a.sc(ver); a.sc(ni); a.sc(ne); a.sc(nr); a.sc(nt); a.sc(w); a.sc(h); a.sc(seed);
  if (!a.ok || magic != kMagic) return fail("not a Factory Frontier save");
  if (ver != kVersion) return fail("save from a different version");
  if (ni != I_COUNT || ne != E_COUNT || nr != recipes().size() || nt != techs().size()) return fail("save from a different build (item / recipe tables differ)");
  if (w < 8 || h < 8 || w > 1024 || h > 1024) return fail("bad map size");
  auto tmp = std::make_unique<World>(w, h, seed);
  tmp->io(&a);
  uint64_t cs = 0; a.sc(cs);
  const size_t body = a.pos; uint64_t hh = 0; a.sc(hh);
  if (!a.ok || a.pos != size) return fail("save file is truncated or has trailing data");
  if (hh != fnv(data, body)) return fail("save file is corrupt (hash mismatch)");
  tmp->afterLoad();
  if (tmp->checksum() != cs) return fail("save file is corrupt (checksum mismatch)");
  const bool free = testFreePower_;
  *this = std::move(*tmp);
  testFreePower_ = free;
  return true;
}

// Rebuild everything that is derived from the saved state.
void World::afterLoad() {
  beltDirty_ = fluidDirty_ = powerDirty_ = combatDirty_ = true;
  railVersion_++; fields_.clear(); trainOcc_.clear(); shots_.clear(); nets_.clear(); wires_.clear(); flinks_.clear();
  nLabs_ = nBeacons_ = nSilos_ = 0;
  for (auto& e : ents_) if (e.alive) { if (e.kind == E_LAB) nLabs_++; else if (e.kind == E_BEACON) nBeacons_++; else if (e.kind == E_SILO) nSilos_++; }
  stepModulesNow_ = true; input = PlayerInput();
  if (!trains_.empty()) rebuildTrainOcc();
}

}  // namespace ff

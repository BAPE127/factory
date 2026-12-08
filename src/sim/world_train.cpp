// Trains. Rails are tile entities that join every adjacent rail (so parallel tracks need a gap of one tile).
// A train is a rigid chain of 2-tile cars following a trail of tile steps from its head point backwards.
//   * Routing: reverse breadth-first search per station number over (tile, heading) states; at each junction the train
//     takes the exit with the shortest distance to its current target station (straight, then right, then left on ties).
//   * Speed: accelerates to 12 tiles/s, brakes at 8 tiles/s^2 so that it stops exactly with its head on the centre of the
//     station tile (or 0.6 tiles before a tile occupied by another train, or at the middle of a dead-end tile).
//   * Cars are Entities (inventory, fuel) so inserters, interaction and removal reuse the building code.
// Not Factorio: no signals (a train simply waits for an occupied tile ahead, so head-on deadlocks are possible), no
// curve/diagonal rail pieces beyond 90-degree tile turns, no train limits, no custom schedules (stations are visited in
// number order), no collision with the engineer. Reversing happens only at a dead end / when the target is behind.
#include "sim/world.h"
#include <algorithm>
#include <cmath>

namespace ff {

static constexpr float PITCH = 2.0f;                   // tiles per car
static constexpr float VMAX = 0.2f;                    // tiles per tick = 12 tiles/s
static constexpr float ACC = 4.0f / 3600.0f;           // tiles/tick^2 (4 tiles/s^2 per fuelled locomotive, shared by the whole train)
static constexpr float DEC = 8.0f / 3600.0f;
static constexpr float FRICTION = 0.5f / 3600.0f;
static constexpr float ARC = 0.7853982f;               // length of a 90-degree turn inside one tile (radius 0.5)
static constexpr float LOCO_MW = 0.6f;                 // fuel burn at full speed, MW
static constexpr int16_t INF = 30000;
static constexpr int MAX_CARS = 10;
static inline int opp(int h) { return (h + 2) & 3; }
static inline float stepLen(const TrainStep& s) { return s.hout == 255 || s.hout == s.hin ? 1.0f : ARC; }

const char* trainModeName(uint8_t m) {
  switch (m) { case TM_TIME: return "AUTO: WAIT 5 S"; case TM_FULL: return "AUTO: WAIT UNTIL FULL"; case TM_EMPTY: return "AUTO: WAIT UNTIL EMPTY"; case TM_IDLE: return "AUTO: WAIT FOR NO CARGO CHANGE"; default: return "MANUAL"; }
}
const char* trainStateName(uint8_t s) {
  switch (s) { case TS_RUNNING: return "RUNNING"; case TS_DOCKED: return "AT STATION"; case TS_BLOCKED: return "WAITING: TRACK AHEAD OCCUPIED"; case TS_NO_PATH: return "NO PATH TO STATION"; case TS_NO_FUEL: return "OUT OF FUEL"; default: return "STOPPED"; }
}

// point + unit tangent at distance `off` inside a step
static void stepPoint(const TrainStep& s, float off, float& px, float& py, float& tx, float& ty) {
  const float cx = s.x + 0.5f, cy = s.y + 0.5f, ix = (float)dx((Dir)s.hin), iy = (float)dy((Dir)s.hin);
  if (s.hout == 255 || s.hout == s.hin) { px = cx - 0.5f * ix + ix * off; py = cy - 0.5f * iy + iy * off; tx = ix; ty = iy; return; }
  const float ox = (float)dx((Dir)s.hout), oy = (float)dy((Dir)s.hout);
  const float Cx = cx - 0.5f * ix + 0.5f * ox, Cy = cy - 0.5f * iy + 0.5f * oy;      // arc centre = the tile corner the track turns around
  const float th = std::min(1.0f, off / ARC) * 1.5707963f, c = std::cos(th), sn = std::sin(th);
  const float r0x = -0.5f * ox, r0y = -0.5f * oy, r1x = 0.5f * ix, r1y = 0.5f * iy;
  px = Cx + r0x * c + r1x * sn; py = Cy + r0y * c + r1y * sn;
  tx = -r0x * sn + r1x * c; ty = -r0y * sn + r1y * c;
  const float n = std::hypot(tx, ty); if (n > 1e-6f) { tx /= n; ty /= n; }
}

// position at distance d behind the head point
static void poseAtDist(const Train& t, float d, float& x, float& y, float& tx, float& ty) {
  d = std::max(0.0f, d);
  const TrainStep* s = &t.trail[0]; float off;
  if (d <= t.headOff) off = t.headOff - d;
  else {
    d -= t.headOff; size_t k = 1; off = 0;
    for (; k < t.trail.size(); k++) { const float L = stepLen(t.trail[k]); if (d <= L) { off = L - d; break; } d -= L; }
    s = &t.trail[std::min(k, t.trail.size() - 1)];
    if (k >= t.trail.size()) off = 0;
  }
  stepPoint(*s, off, x, y, tx, ty);
}

CarPose World::carPose(const Train& t, int i) const {
  const float D = i * PITCH + PITCH * 0.5f;
  float fx, fy, ftx, fty, rx, ry, rtx, rty;
  poseAtDist(t, D - 0.7f, fx, fy, ftx, fty); poseAtDist(t, D + 0.7f, rx, ry, rtx, rty);
  CarPose p; p.x = (fx + rx) * 0.5f; p.y = (fy + ry) * 0.5f; p.ang = std::atan2(fy - ry, fx - rx);
  return p;
}

uint8_t World::railMask(int x, int y) const {
  uint8_t m = 0;
  for (int d = 0; d < 4; d++) if (railAt(x + dx((Dir)d), y + dy((Dir)d))) m |= 1u << d;
  return m;
}

// ---------------------------------------------------------------- routing
const std::vector<int16_t>& World::stationField(int station) const {
  StationField& f = fields_[station];
  if (f.version == railVersion_ && f.d.size() == (size_t)w_ * h_ * 4) return f.d;
  f.version = railVersion_; f.d.assign((size_t)w_ * h_ * 4, INF);
  std::vector<int> q;
  for (auto& e : ents_) if (e.alive && e.kind == E_TRAIN_STOP && e.station == station)
    for (int h = 0; h < 4; h++) { int i = (e.y * w_ + e.x) * 4 + h; f.d[i] = 0; q.push_back(i); }
  for (size_t qi = 0; qi < q.size(); qi++) {
    const int S = q[qi], tx = (S / 4) % w_, ty = (S / 4) / w_, h = S & 3, d = f.d[S];
    const int px = tx - dx((Dir)h), py = ty - dy((Dir)h);          // the tile we came from when entering (tx,ty) heading h
    if (!railAt(px, py)) continue;
    for (int hin = 0; hin < 4; hin++) {
      if (hin == opp(h)) continue;                                 // no U-turns inside a tile
      const int i = (py * w_ + px) * 4 + hin;
      if (f.d[i] == INF) { f.d[i] = (int16_t)(d + 1); q.push_back(i); }
    }
  }
  return f.d;
}

int World::trainExit(int x, int y, int hin, int target) const {
  const int cand[3] = {hin, (hin + 1) & 3, (hin + 3) & 3};         // straight, right, left
  const std::vector<int16_t>* fd = target > 0 ? &stationField(target) : nullptr;
  int best = 255, bestd = 1 << 30;
  for (int h : cand) {
    const int nx = x + dx((Dir)h), ny = y + dy((Dir)h);
    if (!railAt(nx, ny)) continue;
    const int d = fd ? (*fd)[(ny * w_ + nx) * 4 + h] : 0;
    if (d < bestd) { bestd = d; best = h; }
  }
  return best;
}

int World::nextStation(int after) const {
  int first = 0, next = 0;
  for (auto& e : ents_) if (e.alive && e.kind == E_TRAIN_STOP) {
    if (!first || e.station < first) first = e.station;
    if (e.station > after && (!next || e.station < next)) next = e.station;
  }
  return next ? next : first;
}

// ---------------------------------------------------------------- trail geometry
void World::trimTrail(Train& t) const {
  const float need = t.cars.size() * PITCH + 2.0f;
  float cov = t.headOff; size_t k = 1;
  while (k < t.trail.size() && cov < need) { cov += stepLen(t.trail[k]); k++; }
  if (k < t.trail.size()) t.trail.resize(k);
}

// Walk backwards along the rails (straight first) until the trail covers `need` tiles behind the head.
void World::extendTail(Train& t, float need, bool& ok) const {
  ok = true;
  auto cover = [&]() { float c = t.headOff; for (size_t i = 1; i < t.trail.size(); i++) c += stepLen(t.trail[i]); return c; };
  float c = cover();
  while (c < need) {
    const TrainStep last = t.trail.back();
    const int px = last.x - dx((Dir)last.hin), py = last.y - dy((Dir)last.hin);
    if (!railAt(px, py)) { ok = false; return; }
    const int cand[3] = {last.hin, (last.hin + 1) & 3, (last.hin + 3) & 3};   // heading it had when it entered the previous tile
    int hp = -1;
    for (int h : cand) if (railAt(px - dx((Dir)h), py - dy((Dir)h))) { hp = h; break; }
    if (hp < 0) { ok = false; return; }                                        // the track ends right behind: not enough room
    TrainStep ps{(int16_t)px, (int16_t)py, (uint8_t)hp, (uint8_t)last.hin};
    t.trail.push_back(ps); c += stepLen(ps);
  }
}

void World::reverseTrain(Train& t) const {
  const float T = t.cars.size() * PITCH;
  bool ok; extendTail(t, T + 0.5f, ok);
  float d = T; size_t k = 0; float offIn;
  if (d <= t.headOff) offIn = t.headOff - d;
  else {
    d -= t.headOff; k = 1; offIn = 0;
    for (; k < t.trail.size(); k++) { const float L = stepLen(t.trail[k]); if (d <= L) { offIn = L - d; break; } d -= L; }
    if (k >= t.trail.size()) { k = t.trail.size() - 1; offIn = 0; }
  }
  std::vector<TrainStep> nt;
  for (int i = (int)k; i >= 0; i--) {
    const TrainStep& s = t.trail[i];
    TrainStep f;
    f.x = s.x; f.y = s.y;
    if (s.hout == 255 || s.hout == s.hin) { f.hin = (uint8_t)opp(s.hin); f.hout = f.hin; }
    else { f.hin = (uint8_t)opp(s.hout); f.hout = (uint8_t)opp(s.hin); }
    nt.push_back(f);
  }
  const float L = stepLen(t.trail[k]);
  t.trail = nt; t.headOff = L - offIn;
  std::reverse(t.cars.begin(), t.cars.end());
  t.speed = 0;
  t.trail[0].hout = (uint8_t)trainExit(t.trail[0].x, t.trail[0].y, t.trail[0].hin, t.target);
  trimTrail(t);
}

void World::advanceHead(Train& t, float ds) {
  t.headOff += ds; trainTiles += ds;
  for (;;) {
    const TrainStep s = t.trail[0]; const float L = stepLen(s);
    if (t.headOff < L - 1e-6f) break;
    if (s.hout == 255) { t.headOff = L; break; }
    const int nx = s.x + dx((Dir)s.hout), ny = s.y + dy((Dir)s.hout);
    if (!railAt(nx, ny)) { t.headOff = L - 1e-4f; t.speed = 0; break; }
    t.headOff -= L;
    t.trail.insert(t.trail.begin(), TrainStep{(int16_t)nx, (int16_t)ny, s.hout, (uint8_t)trainExit(nx, ny, s.hout, t.target)});
  }
  trimTrail(t);
}

// ---------------------------------------------------------------- occupancy, cars as containers
void World::rebuildTrainOcc() {
  if (trainOcc_.size() != tiles_.size()) trainOcc_.assign(tiles_.size(), -1);
  else std::fill(trainOcc_.begin(), trainOcc_.end(), (int16_t)-1);
  for (int ti = 0; ti < (int)trains_.size(); ti++) {
    const Train& t = trains_[ti]; const float need = t.cars.size() * PITCH;
    float cov = t.headOff;
    for (size_t k = 0; k < t.trail.size(); k++) {
      const TrainStep& s = t.trail[k];
      int16_t& o = trainOcc_[s.y * w_ + s.x];
      if (o >= 0 && o != ti) trainOverlaps++; else o = (int16_t)ti;
      if (k > 0) cov += stepLen(s);
      if (cov >= need) break;
    }
  }
}

Entity* World::carAt(int x, int y, int* trainIdx, int* carIdx) {
  Entity* best = nullptr; float bd = 1.0f + 1e-3f;
  for (int ti = 0; ti < (int)trains_.size(); ti++) {
    Train& t = trains_[ti];
    for (int ci = 0; ci < (int)t.cars.size(); ci++) {
      const CarPose p = carPose(t, ci);
      const float d = std::hypot(p.x - (x + 0.5f), p.y - (y + 0.5f));
      if (d < bd) { bd = d; best = &t.cars[ci]; if (trainIdx) *trainIdx = ti; if (carIdx) *carIdx = ci; }
    }
  }
  return best;
}

Entity* World::targetAt(int x, int y) {
  Entity* e = entityAt(x, y);
  if (!trains_.empty() && (!e || isRail(e->kind))) {
    int ti = -1; Entity* c = carAt(x, y, &ti);
    if (c && trains_[ti].speed == 0) return c;
  }
  return e;
}

// ---------------------------------------------------------------- placement
// Plans a new car. Locomotive: a new train with its head on the rail at (x,y). Wagon: appended to the tail of the nearest
// stopped train. Returns false if there is no track / room / train. `out` receives the resulting train, joinIdx the index
// of the train being extended (-1 for a new one).
bool World::planCar(EntityKind k, int x, int y, Dir d, Train* out, int* joinIdx) const {
  if (!isCar(k) || !inBounds(x, y)) return false;
  Train t; int joined = -1;
  if (k == E_LOCOMOTIVE) {
    if (!railAt(x, y)) return false;
    t.trail.push_back(TrainStep{(int16_t)x, (int16_t)y, (uint8_t)d, (uint8_t)trainExit(x, y, d, 0)});
    t.headOff = 0.5f;
    Entity c; c.kind = k; c.alive = true; c.nInv = proto(k).nInv; t.cars.push_back(c);
    bool ok; extendTail(t, PITCH + 1.5f, ok);
    if (!ok) return false;
    if (joinIdx) *joinIdx = -1;
    joined = -1;
  } else {
    int best = -1; float bd = 12.0f;
    for (int i = 0; i < (int)trains_.size(); i++) {
      const Train& tr = trains_[i];
      if (tr.speed > 0 || (int)tr.cars.size() >= MAX_CARS) continue;
      const CarPose p = carPose(tr, (int)tr.cars.size() - 1);
      const float dd = std::hypot(p.x - (x + 0.5f), p.y - (y + 0.5f));
      if (dd < bd) { bd = dd; best = i; }
    }
    if (best < 0) return false;
    t = trains_[best];
    Entity c; c.kind = k; c.alive = true; c.nInv = proto(k).nInv; t.cars.push_back(c);
    bool ok; extendTail(t, t.cars.size() * PITCH + 1.5f, ok);
    if (!ok) return false;
    if (joinIdx) *joinIdx = best;
    joined = best;
  }
  // the occupied tiles must be free of other trains
  const float need = t.cars.size() * PITCH; float cov = t.headOff;
  for (size_t i = 0; i < t.trail.size(); i++) {
    if (i > 0) cov += stepLen(t.trail[i]);
    const int16_t o = trainOcc_.size() == tiles_.size() ? trainOcc_[t.trail[i].y * w_ + t.trail[i].x] : (int16_t)-1;
    if (o >= 0 && joined != o) return false;
    if (cov >= need) break;
  }
  if (out) *out = t;
  return true;
}

int World::placeCar(EntityKind k, int x, int y, Dir d) {
  Train t; int join = -1;
  if (!planCar(k, x, y, d, &t, &join)) return -1;
  if (join >= 0) { trains_[join] = t; return trains_[join].id; }
  t.id = nextTrainId_++;
  trains_.push_back(t);
  rebuildTrainOcc();
  return t.id;
}

void World::setTrainMode(Train& t, uint8_t mode) {
  t.mode = mode;
  if (mode == TM_MANUAL) { t.target = 0; if (t.state == TS_DOCKED) t.state = TS_STOPPED; }
  else if (t.state != TS_DOCKED) { t.target = 0; t.state = t.speed > 0 ? TS_RUNNING : TS_STOPPED; }
}

bool World::leaveCondition(const Train& t) const {
  if (t.dwell < 60) return false;
  bool full = true, empty = true; int wagons = 0;
  for (auto& c : t.cars) if (c.kind == E_CARGO_WAGON) {
    wagons++;
    for (int i = 0; i < c.nInv; i++) {
      if (c.inv[i].n) empty = false;
      if (!c.inv[i].n || c.inv[i].n < itemDef(c.inv[i].item).stack) full = false;
    }
  }
  switch (t.mode) {
    case TM_TIME: return t.dwell >= 300;
    case TM_FULL: return wagons > 0 && full;
    case TM_EMPTY: return empty;
    case TM_IDLE: return t.idle >= 120;
    default: return false;
  }
}

// ---------------------------------------------------------------- simulation
void World::stepTrains() {
  if (trains_.empty()) { trainOcc_.clear(); return; }
  rebuildTrainOcc();
  for (int ti = 0; ti < (int)trains_.size(); ti++) {
    Train& t = trains_[ti];
    // ---- fuel
    int fueled = 0, wagons = 0;
    for (auto& c : t.cars) {
      if (c.kind == E_CARGO_WAGON) { wagons++; continue; }
      if (c.fuelMJ <= 0 && (c.inv[0].n || c.inv[1].n)) {
        Stack& s = c.inv[0].n ? c.inv[0] : c.inv[1];
        c.fuelMJ += itemDef(s.item).fuelMJ; consumed[s.item]++;
        if (!--s.n) s.item = I_NONE;
      }
      if (c.fuelMJ > 0) fueled++;
    }
    // ---- schedule
    uint32_t sig = 0; for (auto& c : t.cars) if (c.kind == E_CARGO_WAGON) for (int i = 0; i < c.nInv; i++) sig = sig * 31 + c.inv[i].n * 7 + c.inv[i].item;
    if (t.mode != TM_MANUAL) {
      if (t.state == TS_DOCKED) {
        t.dwell++; if (sig == t.cargoSig) t.idle++; else t.idle = 0;
        if (leaveCondition(t)) {
          const int nt = nextStation(t.lastStation);
          if (nt == 0 || nt == t.lastStation) t.dwell = 60;      // nowhere else to go: keep waiting
          else { t.target = nt; t.state = TS_STOPPED; t.retry = 0; }
        }
      } else if (t.target == 0 && t.speed == 0) {
        t.target = nextStation(t.lastStation);
      }
      if (t.target > 0 && t.state != TS_DOCKED && t.state != TS_RUNNING) {
        TrainStep& h = t.trail[0];
        if (t.retry > 0) t.retry--;
        else {
          h.hout = (uint8_t)trainExit(h.x, h.y, h.hin, t.target);
          const std::vector<int16_t>& fd = stationField(t.target);
          bool reach = fd[(h.y * w_ + h.x) * 4 + h.hin] < INF;
          if (!reach && t.speed == 0) {
            reverseTrain(t);
            const TrainStep& nh = t.trail[0];
            reach = fd[(nh.y * w_ + nh.x) * 4 + nh.hin] < INF;
          }
          if (reach) t.state = TS_RUNNING; else { t.state = TS_NO_PATH; t.retry = 180; }
        }
      }
    } else { t.target = 0; }
    t.cargoSig = sig;
    // ---- look ahead: how far until we must be stopped?
    float rem = 1e9f; int reason = 0;
    if (t.mode == TM_MANUAL || t.state == TS_DOCKED || t.state == TS_NO_PATH || t.target == 0) { rem = 0; reason = 4; }
    else {
      TrainStep s = t.trail[0]; float dist = -t.headOff;
      for (int k = 0; k < 24; k++) {
        const float L = stepLen(s); const Entity* te = entityAt(s.x, s.y);
        const bool isTarget = te && te->kind == E_TRAIN_STOP && te->station == t.target;
        const float centre = dist + L * 0.5f;
        if (isTarget && centre >= -1e-3f) { rem = std::max(0.0f, centre); reason = 1; break; }
        if (s.hout == 255) { rem = std::max(0.0f, centre); reason = 2; break; }
        dist += L;
        if (dist > 24.0f) break;
        const int nx = s.x + dx((Dir)s.hout), ny = s.y + dy((Dir)s.hout);
        if (!railAt(nx, ny)) { rem = std::max(0.0f, dist - 0.05f); reason = 2; break; }
        const int16_t occ = trainOcc_[ny * w_ + nx];
        if (occ >= 0 && occ != ti) { rem = std::max(0.0f, dist - 0.6f); reason = 3; break; }
        s = TrainStep{(int16_t)nx, (int16_t)ny, s.hout, (uint8_t)trainExit(nx, ny, s.hout, t.target)};
      }
    }
    // ---- speed
    float vAllow = VMAX;
    if (rem < 1e8f) vAllow = std::min(VMAX, std::sqrt(2.0f * DEC * rem));
    if (t.speed < vAllow) {
      const float acc = fueled ? ACC * fueled / (1.0f + 0.25f * wagons) : 0.0f;
      t.speed = std::min(vAllow, t.speed + acc);
    } else t.speed = std::max(vAllow, t.speed - DEC);
    if (!fueled && t.speed > 0 && reason != 4) t.speed = std::max(0.0f, t.speed - FRICTION);
    float ds = t.speed;
    bool arrived = false;
    if (rem < 1e8f && ds >= rem - 1e-5f) { ds = rem; t.speed = 0; arrived = true; }
    if (ds > 0) advanceHead(t, ds);
    // ---- fuel burn
    if (t.speed > 0) {
      const float burn = LOCO_MW / TICKS_PER_SEC * (0.2f + 0.8f * t.speed / VMAX);
      for (auto& c : t.cars) if (c.kind == E_LOCOMOTIVE) { c.fuelMJ = std::max(0.0f, c.fuelMJ - burn); trainFuelMJ += burn; }
    }
    // ---- state
    if (arrived && reason == 1 && t.state != TS_DOCKED) { t.state = TS_DOCKED; t.lastStation = t.target; t.dwell = 0; t.idle = 0; }
    else if (t.mode == TM_MANUAL) t.state = t.speed > 0 ? TS_RUNNING : TS_STOPPED;
    else if (t.state != TS_DOCKED && t.state != TS_NO_PATH) {
      if (t.speed > 0) t.state = TS_RUNNING;
      else if (reason == 3 && arrived) t.state = TS_BLOCKED;
      else if (!fueled && t.target > 0 && t.state == TS_RUNNING) t.state = TS_NO_FUEL;
      else if (reason == 2 && arrived) { t.state = TS_STOPPED; t.retry = 0; }
    }
    if (t.state == TS_BLOCKED && reason != 3) t.state = TS_RUNNING;
    if (!fueled && t.state == TS_STOPPED && t.target > 0) t.state = TS_NO_FUEL;
    if (t.state == TS_NO_FUEL && fueled) t.state = TS_STOPPED;
  }
}

}  // namespace ff

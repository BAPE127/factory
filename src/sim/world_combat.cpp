// Phase 7: pollution, enemy nests and crawlers, gun turrets, walls and the engineer's pistol.
// Deterministic: no randomness besides hashes of (tick, indices). All distances in tiles.
#include "sim/world.h"
#include <algorithm>
#include <cmath>

namespace ff {

namespace {
bool isTree(uint8_t d) { return d >= DECO_TREE_A && d <= DECO_TREE_C; }
constexpr float SMALL_HP = 15, MEDIUM_HP = 75;
constexpr float SMALL_SPEED = 0.07f, MEDIUM_SPEED = 0.06f;       // tiles per tick (4.2 / 3.6 tiles/s; the engineer walks 8.9)
constexpr float SMALL_DMG = 7, MEDIUM_DMG = 16;                  // per bite
constexpr int GROUP_SIZE = 5;                                    // idle crawlers at a nest that trigger an attack
constexpr int MAX_ENEMIES = 250;
constexpr float TURRET_RANGE = 18, TURRET_DMG = 5, ENGINEER_RANGE = 11;
constexpr int TURRET_CD = 6, ENGINEER_CD = 15, MAG = 10;
constexpr float ARTILLERY_RANGE = 60; constexpr int ARTILLERY_CD = 180;
constexpr float AGGRO = 7.0f, DEAGGRO = 12.0f;
uint32_t h32(uint64_t a, uint64_t b) { uint64_t x = a * 0x9E3779B97F4A7C15ull ^ (b + 0x7F4A7C15ull) * 0xC2B2AE3D27D4EB4Full; x ^= x >> 29; x *= 0xBF58476D1CE4E5B9ull; x ^= x >> 32; return (uint32_t)x; }
bool softThing(EntityKind k) { return isRail(k) || isBelt(k) || k == E_PIPE || k == E_PIPE_UG || k == E_POLE || k == E_MEDIUM_POLE; }
}

void World::addPollution(int x, int y, float v) {
  const int cw = polCols(), ch = (h_ + POL_CHUNK - 1) / POL_CHUNK;
  if (pol_.size() != (size_t)cw * ch) pol_.assign((size_t)cw * ch, 0.f);
  if (inBounds(x, y)) pol_[(y / POL_CHUNK) * cw + x / POL_CHUNK] += v;
}

Enemy& World::spawnEnemy(float x, float y, int type, int home) {
  Enemy e; e.x = x; e.y = y; e.type = (uint8_t)type; e.hp = type ? MEDIUM_HP : SMALL_HP; e.home = home;
  enemies_.push_back(e); return enemies_.back();
}

bool World::damageStructure(int id, float dmg) {
  Entity& e = ents_[id];
  if (!e.alive) return false;
  e.hp -= dmg;
  if (e.hp > 0) return true;
  const bool nest = e.kind == E_NEST;
  const int x = e.x, y = e.y;
  if (nest) { nestsDestroyed++; evolution = std::min(1.0f, evolution + 0.002f * (1 - evolution) * 10); }
  else structuresLost++;
  remove(x, y);
  return false;
}

int World::nearestEnemy(float x, float y, float r) const {
  int best = -1; float bd = r * r;
  for (int i = 0; i < (int)enemies_.size(); i++) {
    if (enemies_[i].hp <= 0) continue;
    const float d = (enemies_[i].x - x) * (enemies_[i].x - x) + (enemies_[i].y - y) * (enemies_[i].y - y);
    if (d < bd) { bd = d; best = i; }
  }
  return best;
}

void World::killEnemy(int i) { enemies_[i].hp = 0; kills++; }

// ---------------------------------------------------------------- pollution
void World::stepPollution() {
  const int cw = polCols(), ch = (h_ + POL_CHUNK - 1) / POL_CHUNK;
  if (pol_.size() != (size_t)cw * ch) pol_.assign((size_t)cw * ch, 0.f);
  if (polAbsorb_.size() != pol_.size()) {   // land soaks pollution up: forests best, water and bare ground barely
    polAbsorb_.assign(pol_.size(), 0.f);
    for (int y = 0; y < h_; y++) for (int x = 0; x < w_; x++) {
      const Tile& t = tile(x, y);
      float a = t.ground == G_WATER ? 0.00012f : isTree(t.deco) ? 0.0018f : (t.ground == G_GRASS || t.ground == G_DARK_GRASS) ? 0.0003f : 0.00008f;
      polAbsorb_[(y / POL_CHUNK) * cw + x / POL_CHUNK] += a;
    }
  }
  for (auto& e : ents_) {
    if (!e.alive) continue;
    const float r = pollutionPerMin(e.kind);
    if (r > 0 && e.working) { pol_[(e.y / POL_CHUNK) * cw + e.x / POL_CHUNK] += r / 60.0f; pollutionMade += r / 60.0; }
  }
  std::vector<float> nx = pol_;
  for (int cy = 0; cy < ch; cy++) for (int cx = 0; cx < cw; cx++) {
    const float v = pol_[cy * cw + cx];
    if (v < 4) continue;
    const float share = v * 0.02f;
    const int ox[4] = {1, -1, 0, 0}, oy[4] = {0, 0, 1, -1};
    for (int k = 0; k < 4; k++) {
      const int tx = cx + ox[k], ty = cy + oy[k];
      if (tx < 0 || ty < 0 || tx >= cw || ty >= ch) continue;
      nx[cy * cw + cx] -= share; nx[ty * cw + tx] += share;
    }
  }
  for (size_t i = 0; i < nx.size(); i++) pol_[i] = std::max(0.0f, nx[i] - polAbsorb_[i]);
  evolution = std::min(1.0f, evolution + 2e-6f * (1 - evolution));
}

// ---------------------------------------------------------------- nests
void World::stepNests() {
  const int cw = polCols();
  for (int id : nestIds_) {
    Entity& n = ents_[id];
    if (!n.alive) continue;
    float& pv = pol_.empty() ? n.charge : pol_[(n.y / POL_CHUNK) * cw + n.x / POL_CHUNK];
    if (!pol_.empty()) { const float take = std::min(pv, 6.0f); pv -= take; n.charge += take; evolution = std::min(1.0f, evolution + take * 2e-5f * (1 - evolution)); }
    for (int guard = 0; guard < 4 && (int)enemies_.size() < MAX_ENEMIES; guard++) {
      const bool medium = evolution > 0.25f && (h32(tick_, id * 7 + guard) % 100) < (uint32_t)(evolution * 100);
      const float cost = medium ? 20.0f : 4.0f;
      if (n.charge < cost) break;
      n.charge -= cost;
      const uint32_t h = h32(tick_ + guard, id);
      Enemy& e = spawnEnemy(n.x + 1.0f + ((h & 255) / 255.0f - 0.5f) * 3.0f, n.y + 1.0f + (((h >> 8) & 255) / 255.0f - 0.5f) * 3.0f, medium ? 1 : 0, id);
      e.anim = (uint8_t)(h >> 16);
    }
    // enough crawlers idling here: send them all to the nearest polluting building
    int idle = 0; for (auto& e : enemies_) if (e.hp > 0 && e.home == id && e.state == 0) idle++;
    if (idle >= GROUP_SIZE) {
      int best = -1; float bd = 100.0f * 100.0f;
      for (int i = 0; i < (int)ents_.size(); i++) {
        const Entity& t = ents_[i];
        if (!t.alive || pollutionPerMin(t.kind) <= 0) continue;
        const float d = (t.x - n.x) * (t.x - n.x) + (t.y - n.y) * (t.y - n.y);
        if (d < bd) { bd = d; best = i; }
      }
      if (best >= 0) for (auto& e : enemies_) if (e.hp > 0 && e.home == id && e.state == 0) { e.state = 1; e.target = best; }
    }
  }
}

// ---------------------------------------------------------------- crawlers
void World::stepEnemies() {
  const float px = player.x, py = player.y;
  for (int i = 0; i < (int)enemies_.size(); i++) {
    Enemy& e = enemies_[i];
    if (e.hp <= 0) continue;
    const float spd = e.type ? MEDIUM_SPEED : SMALL_SPEED, dmg = e.type ? MEDIUM_DMG : SMALL_DMG;
    e.anim++;
    // engineer aggro
    const float dp = std::hypot(px - e.x, py - e.y);
    if (e.state != 2 && dp < AGGRO && e.state == 1) e.state = 2;
    else if (e.state == 0 && dp < AGGRO * 0.7f) e.state = 2;
    else if (e.state == 2 && dp > DEAGGRO) e.state = (e.target >= 0 && ents_[e.target].alive) ? 1 : 0;
    // structure target: nearest turret in sight, else the assigned building, else the closest one around
    if (e.state == 1) {
      if (e.target < 0 || !ents_[e.target].alive) {
        e.target = -1; int best = -1; float bd = 18.0f * 18.0f;
        const int cx = (int)e.x, cy = (int)e.y;
        for (int y = std::max(0, cy - 18); y <= std::min(h_ - 1, cy + 18); y++) for (int x = std::max(0, cx - 18); x <= std::min(w_ - 1, cx + 18); x++) {
          const int id = tile(x, y).ent; if (id < 0) continue;
          const Entity& t = ents_[id]; if (softThing(t.kind) || t.kind == E_NEST) continue;
          const float d = (t.x - e.x) * (t.x - e.x) + (t.y - e.y) * (t.y - e.y);
          if (d < bd) { bd = d; best = id; }
        }
        e.target = best; if (best < 0) e.state = 0;
      } else {   // turrets in the way draw fire
        for (int id : turretIds_) {
          const Entity& t = ents_[id]; if (!t.alive || id == e.target) continue;
          if (std::hypot(t.x + 1 - e.x, t.y + 1 - e.y) < 5.0f) { e.target = id; break; }
        }
      }
    }
    float tx, ty, reach;
    if (e.state == 2) { tx = px; ty = py; reach = 0.9f; }
    else if (e.state == 1) { const Entity& t = ents_[e.target]; const Footprint f = footprint(t.kind); tx = t.x + f.w * 0.5f; ty = t.y + f.h * 0.5f; reach = f.w * 0.5f + 0.7f; }
    else { if (e.home >= 0 && ents_[e.home].alive) { tx = ents_[e.home].x + 1.0f; ty = ents_[e.home].y + 1.0f; } else { tx = e.x; ty = e.y; } reach = 2.5f; }
    const float dx_ = tx - e.x, dy_ = ty - e.y, dist = std::hypot(dx_, dy_);
    if (e.cd) e.cd--;
    if (dist > 0.01f) e.ang = std::atan2(dy_, dx_);
    if (dist <= reach) {
      if (e.state == 2 && !e.cd) { if (player.invuln <= 0) player.health -= dmg; player.hurtTick = tick_; e.cd = 36; }
      else if (e.state == 1 && !e.cd) { e.cd = 36; damageStructure(e.target, dmg); }
      continue;
    }
    const float ux = dx_ / dist, uy = dy_ / dist;
    auto blocker = [&](float x, float y) -> int {   // -2 water / edge, -1 free, else entity id
      const int tx_ = (int)std::floor(x), ty_ = (int)std::floor(y);
      if (!inBounds(tx_, ty_) || tile(tx_, ty_).ground == G_WATER) return -2;
      const int id = tile(tx_, ty_).ent;
      return id >= 0 && !softThing(ents_[id].kind) && ents_[id].kind != E_NEST ? id : -1;   // crawlers walk through their own nest
    };
    const float cand[5][2] = {{ux, uy}, {ux, 0}, {0, uy}, {uy, -ux}, {-uy, ux}};
    bool moved = false;
    for (int c = 0; c < 5 && !moved; c++) {
      float sx = cand[c][0], sy = cand[c][1];
      if (sx == 0 && sy == 0) continue;
      const float l = std::hypot(sx, sy); sx /= l; sy /= l;
      const float nx = e.x + sx * spd, ny = e.y + sy * spd;
      const int b = blocker(nx, ny);
      if (b == -1 || (b >= 0 && e.state == 1 && b == e.target)) { e.x = nx; e.y = ny; e.ang = std::atan2(sy, sx); moved = true; }
      else if (b >= 0 && c == 0 && e.state != 0) {   // chew through whatever is in the way
        if (!e.cd) { e.cd = 36; damageStructure(b, dmg); }
        moved = true;
      }
    }
  }
  // engineer death
  if (player.health <= 0) {
    player.deaths++; player.deathX = player.x; player.deathY = player.y; player.deathTick = tick_ + 1;
    player.health = player.maxHealth; player.vx = player.vy = 0;
    { // respawn at the map centre, or the nearest spot around it where the engineer fits
      float bx = w_ * 0.5f, by = h_ * 0.5f; bool found = false;
      for (int r = 0; r < 40 && !found; r++) for (int j = -r; j <= r && !found; j++) for (int i = -r; i <= r && !found; i++) {
        if (std::max(std::abs(i), std::abs(j)) != r) continue;
        const float cx = w_ * 0.5f + i + 0.0f, cy = h_ * 0.5f + j + 0.0f;
        if (!boxBlocked(cx, cy)) { bx = cx; by = cy; found = true; }
      }
      player.x = bx; player.y = by;
    }
    player.msg = M_DIED; player.msgTick = tick_; player.invuln = 180;
    for (auto& e : enemies_) if (e.state == 2) e.state = 0;
  }
  enemies_.erase(std::remove_if(enemies_.begin(), enemies_.end(), [](const Enemy& e) { return e.hp <= 0; }), enemies_.end());
}

// ---------------------------------------------------------------- turrets and the engineer's pistol
void World::stepTurrets() {
  for (int id : turretIds_) {
    Entity& t = ents_[id];
    if (!t.alive) continue;
    if (t.kind == E_ARTILLERY) {   // long range, slow, splash shells that hunt nests first (then the closest crawler pack)
      if (t.pacc > 0) t.pacc--;
      const float acx = t.x + 1.5f, acy = t.y + 1.5f;
      int tn = -1; float bd = ARTILLERY_RANGE * ARTILLERY_RANGE; float tx = 0, ty = 0;
      for (int nid : nestIds_) { const Entity& n = ents_[nid]; if (!n.alive) continue; const float d = (n.x + 1 - acx) * (n.x + 1 - acx) + (n.y + 1 - acy) * (n.y + 1 - acy); if (d < bd) { bd = d; tn = nid; tx = n.x + 1.0f; ty = n.y + 1.0f; } }
      int te = -1;
      if (tn < 0) { te = nearestEnemy(acx, acy, ARTILLERY_RANGE); if (te >= 0) { tx = enemies_[te].x; ty = enemies_[te].y; } }
      t.working = false;
      if (tn < 0 && te < 0) continue;
      t.charge = std::atan2(ty - acy, tx - acx);
      if (t.pacc > 0) { t.working = true; continue; }
      if (t.inv[0].n == 0) continue;
      t.inv[0].n--; if (!t.inv[0].n) t.inv[0].item = I_NONE; consumed[I_SHELL]++;
      t.pacc = ARTILLERY_CD; t.working = true;
      shots_.push_back({acx, acy, tx, ty, tick_, 2});
      for (auto& en : enemies_) if (en.hp > 0 && std::hypot(en.x - tx, en.y - ty) < 3.5f) { en.hp -= 150; if (en.hp <= 0) kills++; }
      if (tn >= 0) damageStructure(tn, 160.0f);
      continue;
    }
    if (t.pacc > 0) t.pacc--;
    const float cx = t.x + 1.0f, cy = t.y + 1.0f;
    const int ei = nearestEnemy(cx, cy, TURRET_RANGE);
    t.working = false;
    if (ei < 0) continue;
    Enemy& en = enemies_[ei];
    t.charge = std::atan2(en.y - cy, en.x - cx);   // aim angle (renderer)
    if (t.pacc > 0) { t.working = true; continue; }
    if (t.mineProgress <= 0) {
      if (t.inv[0].n == 0) continue;
      t.inv[0].n--; if (!t.inv[0].n) t.inv[0].item = I_NONE;
      t.mineProgress = (float)MAG; consumed[I_AMMO]++;
    }
    t.mineProgress -= 1; t.pacc = TURRET_CD; t.working = true;
    en.hp -= std::max(1.0f, TURRET_DMG * turretDamageMul() - (en.type ? 1.0f : 0.0f));
    shots_.push_back({cx, cy, en.x, en.y, tick_, 0});
    if (en.hp <= 0) killEnemy(ei);
  }
}

void World::stepEngineerGun() {
  if (player.gunCd > 0) player.gunCd--;
  if (player.gunCd > 0) return;
  const int ei = nearestEnemy(player.x, player.y, ENGINEER_RANGE);
  if (ei < 0) return;
  if (player.bullets <= 0) { if (player.inv.remove(I_AMMO, 1) < 1) return; player.bullets = MAG; consumed[I_AMMO]++; }
  Enemy& en = enemies_[ei];
  player.bullets--; player.gunCd = ENGINEER_CD;
  player.facing = std::atan2(en.y - player.y, en.x - player.x);
  en.hp -= std::max(1.0f, TURRET_DMG * turretDamageMul() - (en.type ? 1.0f : 0.0f));
  shots_.push_back({player.x, player.y, en.x, en.y, tick_, 1});
  if (en.hp <= 0) killEnemy(ei);
}

void World::stepCombat() {
  if (combatDirty_) {
    combatDirty_ = false; turretIds_.clear(); nestIds_.clear();
    for (int i = 0; i < (int)ents_.size(); i++) if (ents_[i].alive) { if (ents_[i].kind == E_GUN_TURRET || ents_[i].kind == E_ARTILLERY) turretIds_.push_back(i); else if (ents_[i].kind == E_NEST) nestIds_.push_back(i); }
  }
  if (!shots_.empty() && tick_ - shots_.front().tick > 6) shots_.erase(std::remove_if(shots_.begin(), shots_.end(), [&](const Shot& s) { return tick_ - s.tick > 6; }), shots_.end());
  if (tick_ % 60 == 0) stepPollution();
  if (tick_ % 60 == 30) stepNests();
  if (player.invuln > 0) player.invuln--;
  if (player.health < player.maxHealth && tick_ - player.hurtTick > 600) player.health = std::min(player.maxHealth, player.health + 0.04f);
  if (enemies_.empty() && turretIds_.empty()) return;
  stepTurrets();
  stepEngineerGun();
  stepEnemies();
}

}  // namespace ff

// Player-facing parts of the world: movement/collision, manual mining, crafting queue,
// and the build / deconstruct / interact actions (all reach- and inventory-checked).
#include "sim/world.h"
#include <algorithm>
#include <cmath>

namespace ff {

static constexpr float DT = 1.0f / TICKS_PER_SEC;
static constexpr float TREE_MINE_SEC = 0.55f, BOULDER_MINE_SEC = 1.0f, ORE_MINE_SEC = 1.0f;

static bool isTree(uint8_t d) { return d >= DECO_TREE_A && d <= DECO_TREE_C; }

bool World::blockedForPlayer(int tx, int ty) const {
  if (!inBounds(tx, ty)) return true;
  const Tile& t = tile(tx, ty);
  if (t.ground == G_WATER) return true;
  if (isTree(t.deco) || t.deco == DECO_BOULDER) return true;
  if (t.ent >= 0 && !isBelt(ents_[t.ent].kind) && !isRail(ents_[t.ent].kind)) return true;   // belts and rails are walkable
  return false;
}

bool World::boxBlocked(float cx, float cy) const {
  int x0 = (int)std::floor(cx - PLAYER_HALF), x1 = (int)std::floor(cx + PLAYER_HALF);
  int y0 = (int)std::floor(cy - PLAYER_HALF), y1 = (int)std::floor(cy + PLAYER_HALF);
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) if (blockedForPlayer(x, y)) return true;
  return false;
}

static float distToTile(const Player& p, int tx, int ty) { return std::hypot(tx + 0.5f - p.x, ty + 0.5f - p.y); }

void World::stepPlayer() {
  Player& p = player;
  // ---- movement: smooth acceleration, per-axis collision so the engineer slides along obstacles
  float mx = input.mx, my = input.my, len = std::hypot(mx, my);
  if (len > 1.0f) { mx /= len; my /= len; }
  const float speed = PLAYER_SPEED_TPS * (input.run ? PLAYER_RUN_FACTOR : 1.0f) / TICKS_PER_SEC;
  p.vx += (mx * speed - p.vx) * 0.4f; p.vy += (my * speed - p.vy) * 0.4f;
  if (std::fabs(p.vx) < 1e-4f && mx == 0) p.vx = 0;
  if (std::fabs(p.vy) < 1e-4f && my == 0) p.vy = 0;
  float nx = p.x + p.vx;
  if (!boxBlocked(nx, p.y)) p.x = nx; else p.vx = 0;
  float ny = p.y + p.vy;
  if (!boxBlocked(p.x, ny)) p.y = ny; else p.vy = 0;
  float sp = std::hypot(p.vx, p.vy);
  p.moving = sp > 0.02f;
  if (p.moving) { p.walkPhase += sp * 1.9f; p.facing = std::atan2(p.vy, p.vx); p.tilesWalkedMilli += (uint64_t)(sp * 1000); }

  // ---- manual mining of ore / trees / boulders at the target tile
  p.mining = false;
  if (input.mine) {
    int tx = input.mineX, ty = input.mineY;
    if (tx != p.mineX || ty != p.mineY) { p.mineX = tx; p.mineY = ty; p.mineProgress = 0; }
    if (!inBounds(tx, ty)) { p.mineProgress = 0; }
    else if (distToTile(p, tx, ty) > MINE_REACH) { p.msg = M_OUT_OF_REACH; p.msgTick = tick_; p.mineProgress = 0; }
    else {
      Tile& t = tile(tx, ty);
      ItemId yield = I_NONE; int amount = 0; float need = 1;
      if (t.ent < 0) {
        if (isTree(t.deco)) { yield = I_WOOD; amount = 4; need = TREE_MINE_SEC; }
        else if (t.deco == DECO_BOULDER) { yield = I_STONE; amount = 15; need = BOULDER_MINE_SEC; }
        else if (t.ore != I_NONE && t.oreAmount) { yield = t.ore; amount = 1; need = ORE_MINE_SEC; }
      }
      if (yield == I_NONE) { p.msg = M_NOTHING_HERE; p.msgTick = tick_; p.mineProgress = 0; }
      else if (!p.inv.canFit(yield, amount)) { p.msg = M_INV_FULL; p.msgTick = tick_; }
      else {
        p.mining = true; p.mineNeed = need;
        p.facing = std::atan2(ty + 0.5f - p.y, tx + 0.5f - p.x);
        p.mineProgress += DT;
        if (p.mineProgress >= need) {
          p.mineProgress = 0;
          p.inv.add(yield, amount);
          if (isTree(t.deco) || t.deco == DECO_BOULDER) t.deco = DECO_NONE;
          else if (--t.oreAmount == 0) t.ore = I_NONE;
          p.msg = M_MINED; p.msgTick = tick_;
        }
      }
    }
  } else p.mineProgress = 0;

  // ---- hand crafting: one job at a time, finished items go to the inventory (waits if full)
  if (p.queueN) {
    CraftJob& j = p.queue[0];
    j.t += DT;
    if (j.t >= j.r->timeSec) {
      std::vector<Stack> outs; for (int i = 0; i < j.r->nOut; i++) outs.push_back(j.r->out[i]);
      if (p.inv.canFit(outs)) {
        for (auto& o : outs) p.inv.add(o.item, o.n);
        for (int i = 1; i < p.queueN; i++) p.queue[i - 1] = p.queue[i];
        p.queueN--;
      } else j.t = j.r->timeSec;
    }
  }
}

// ---------------------------------------------------------------- build / remove / interact
World::PlaceStatus World::placeStatus(EntityKind k, int cx, int cy, Dir d) const {
  if (!inBounds(cx, cy)) return PLACE_BLOCKED;
  if (distToTile(player, cx, cy) > BUILD_REACH) return PLACE_OUT_OF_REACH;
  if (isCar(k)) {   // cars sit on rails, not on tiles of their own
    if (player.inv.count(itemForEntity(k)) < 1) return PLACE_NO_ITEM;
    return planCar(k, cx, cy, d, nullptr, nullptr) ? PLACE_OK : PLACE_NEEDS_TRACK;
  }
  const Footprint fp = footprint(k);
  int ax, ay; anchorFor(k, cx, cy, ax, ay);
  bool ore = false;
  for (int j = 0; j < fp.h; j++) for (int i = 0; i < fp.w; i++) {
    int x = ax + i, y = ay + j;
    if (!inBounds(x, y)) return PLACE_BLOCKED;
    const Tile& t = tile(x, y);
    const bool stopOnRail = k == E_TRAIN_STOP && t.ent >= 0 && entities()[t.ent].kind == E_RAIL && !trainOnTile(x, y);   // a stop replaces a bare rail
    if ((t.ent >= 0 && !stopOnRail) || t.ground == G_WATER) return PLACE_BLOCKED;
    if (isTree(t.deco) || t.deco == DECO_BOULDER) return PLACE_BLOCKED;   // clear it by hand first
    if (t.ore != I_NONE && t.oreAmount > 0) ore = true;
  }
  if (isDrill(k) && !ore) return PLACE_NEEDS_ORE;
  if (k == E_PUMPJACK && !tile(ax + 1, ay + 1).oil) return PLACE_NEEDS_OIL;     // the middle tile must be an oil spot
  if (k == E_OFFSHORE_PUMP) {                                                   // shore: water directly behind the pump
    int bx = cx - dx(d), by = cy - dy(d);
    if (!inBounds(bx, by) || tile(bx, by).ground != G_WATER) return PLACE_NEEDS_WATER;
  }
  if (!isBelt(k)) {  // walkable belts may be built under the engineer; everything else may not
    float ox = std::max(0.0f, std::min(player.x + PLAYER_HALF, ax + (float)fp.w) - std::max(player.x - PLAYER_HALF, (float)ax));
    float oy = std::max(0.0f, std::min(player.y + PLAYER_HALF, ay + (float)fp.h) - std::max(player.y - PLAYER_HALF, (float)ay));
    if (ox > 0 && oy > 0) return PLACE_BY_PLAYER;
  }
  if (k == E_SPLITTER) {   // the second half sits to the right of travel and needs the same checks
    int px, py; splitterPartner(cx, cy, d, px, py);
    if (!inBounds(px, py)) return PLACE_BLOCKED;
    const Tile& t2 = tile(px, py);
    if (t2.ent >= 0 || t2.ground == G_WATER || isTree(t2.deco) || t2.deco == DECO_BOULDER) return PLACE_BLOCKED;
  }
  if (player.inv.count(itemForEntity(k)) < 1) return PLACE_NO_ITEM;
  return PLACE_OK;
}

bool World::playerPlace(EntityKind k, int x, int y, Dir d) {
  PlaceStatus st = placeStatus(k, x, y, d);
  if (st != PLACE_OK) {
    player.msg = st == PLACE_OUT_OF_REACH ? M_OUT_OF_REACH : st == PLACE_NO_ITEM ? M_NO_ITEM : st == PLACE_NEEDS_ORE ? M_NEEDS_ORE : st == PLACE_BY_PLAYER ? M_BY_PLAYER : st == PLACE_NEEDS_TRACK ? M_NEEDS_TRACK : M_BLOCKED;
    player.msgTick = tick_;
    return false;
  }
  int ax, ay; anchorFor(k, x, y, ax, ay);
  if (isCar(k)) { if (placeCar(k, x, y, d) < 0) return false; player.inv.remove(itemForEntity(k), 1); return true; }
  bool swapRail = false;
  if (k == E_TRAIN_STOP) { const Entity* r = entityAt(x, y); swapRail = r && r->kind == E_RAIL; if (swapRail) remove(x, y); }
  if (place(k, ax, ay, d) < 0) return false;
  player.inv.remove(itemForEntity(k), 1);
  if (swapRail) player.inv.add(I_ITEM_RAIL, 1);
  return true;
}

bool World::playerRemove(int x, int y) {
  { // a train car under the cursor: only the tail car (or a lone car) can be taken, with everything inside it
    int ti = -1, ci = -1; Entity* car = carAt(x, y, &ti, &ci);
    if (car && (!entityAt(x, y) || isRail(entityAt(x, y)->kind))) {
      if (distToTile(player, x, y) > BUILD_REACH) { player.msg = M_OUT_OF_REACH; player.msgTick = tick_; return false; }
      Train& t = trains_[ti];
      if (ci != (int)t.cars.size() - 1 || t.speed > 0) { player.msg = M_TRAIN_TAIL; player.msgTick = tick_; return false; }
      std::vector<Stack> back; back.push_back({itemForEntity(car->kind), 1});
      for (int i = 0; i < car->nInv; i++) if (car->inv[i].n) back.push_back(car->inv[i]);
      if (!player.inv.canFit(back)) { player.msg = M_INV_FULL; player.msgTick = tick_; return false; }
      for (auto& st : back) player.inv.add(st.item, st.n);
      t.cars.pop_back();
      if (t.cars.empty()) trains_.erase(trains_.begin() + ti);
      rebuildTrainOcc();
      return true;
    }
  }
  Entity* e = entityAt(x, y);
  if (e && isRail(e->kind) && trainOnTile(x, y)) { player.msg = M_TRAIN_TAIL; player.msgTick = tick_; return false; }
  if (!e) { player.msg = M_NOTHING_HERE; player.msgTick = tick_; return false; }
  if (e->kind == E_NEST) { player.msg = M_BLOCKED; player.msgTick = tick_; return false; }   // nests only die by damage
  if (distToTile(player, x, y) > BUILD_REACH) { player.msg = M_OUT_OF_REACH; player.msgTick = tick_; return false; }
  std::vector<Stack> back;
  back.push_back({itemForEntity(e->kind), 1});
  if (e->kind == E_SPLITTER) {   // the other half's belt contents come back too (the item only once)
    int r = (e->dir + 1) & 3, ox = e->x + (e->sp ? -dx((Dir)r) : dx((Dir)r)), oy = e->y + (e->sp ? -dy((Dir)r) : dy((Dir)r));
    const Entity* o = entityAt(ox, oy);
    if (o && o->kind == E_SPLITTER) for (int l = 0; l < 2; l++) for (int i = 0; i < o->beltN[l]; i++) back.push_back({o->belt[l][i].item, 1});
  }
  for (int i = 0; i < e->nInv; i++) if (e->inv[i].n) back.push_back(e->inv[i]);
  for (int l = 0; l < 2; l++) for (int i = 0; i < e->beltN[l]; i++) back.push_back({e->belt[l][i].item, 1});
  if (e->hand != I_NONE) back.push_back({e->hand, 1});
  if (!player.inv.canFit(back)) { player.msg = M_INV_FULL; player.msgTick = tick_; return false; }
  for (auto& st : back) player.inv.add(st.item, st.n);
  remove(x, y);
  return true;
}

bool World::playerInteract(int x, int y) {
  int cti = -1; Entity* e = carAt(x, y, &cti);
  if (!(e && (!entityAt(x, y) || isRail(entityAt(x, y)->kind)))) { e = entityAt(x, y); cti = -1; }
  if (!e || distToTile(player, x, y) > BUILD_REACH) { player.msg = e ? M_OUT_OF_REACH : M_NOTHING_HERE; player.msgTick = tick_; return false; }
  Inventory& inv = player.inv;
  bool did = false;
  auto fuelItem = [&]() { return inv.count(I_COAL) ? I_COAL : inv.count(I_WOOD) ? I_WOOD : I_NONE; };
  auto topUpFuel = [&](Stack& slot) {
    ItemId f = fuelItem();
    if (f == I_NONE || (slot.n && slot.item != f)) return;
    int want = std::min<int>(5, itemDef(f).stack) - slot.n;
    if (want <= 0) return;
    int got = inv.remove(f, want);
    if (got) { slot.item = f; slot.n += got; did = true; }
  };
  switch (e->kind) {
    case E_BURNER_DRILL: case E_GENERATOR: case E_BOILER: topUpFuel(e->inv[0]); break;
    case E_SILO: {   // A loads parts and the satellite from the inventory; with everything in place it starts the launch
      const int want = ROCKET_PARTS_NEEDED - (int)e->inv[0].n, got = want > 0 ? inv.remove(I_ROCKET_PART, std::min(want, inv.count(I_ROCKET_PART))) : 0;
      if (got) { e->inv[0].item = I_ROCKET_PART; e->inv[0].n += got; did = true; }
      if (e->inv[1].n == 0 && inv.count(I_SATELLITE)) { inv.remove(I_SATELLITE, 1); e->inv[1] = {I_SATELLITE, 1}; did = true; }
      if (!did) { startLaunch(x, y); return true; }
    } break;
    case E_LAB: case E_BEACON: {   // A fills a lab with science packs (up to 10 each) and fits modules from the inventory
      if (e->kind == E_LAB) for (ItemId pk : {I_RED_SCIENCE, I_GREEN_SCIENCE, I_BLUE_SCIENCE, I_PURPLE_SCIENCE, I_YELLOW_SCIENCE}) {
        const int s = packIndex(pk), want = 10 - (e->inv[s].item == pk ? (int)e->inv[s].n : 0);
        if (want > 0 && inv.count(pk)) { const int got = inv.remove(pk, std::min(want, inv.count(pk))); if (got) { e->inv[s].item = pk; e->inv[s].n += got; did = true; } }
      }
      if (!did) { playerFitModule(x, y); return true; }
    } break;
    case E_ARTILLERY: {   // A loads shells (up to 10)
      int want = 10 - (int)e->inv[0].n, got = inv.remove(I_SHELL, want);
      if (got) { e->inv[0].item = I_SHELL; e->inv[0].n += got; did = true; }
    } break;
    case E_GUN_TURRET: {   // A loads magazines (up to 20)
      int want = 20 - (int)e->inv[0].n, got = inv.remove(I_AMMO, want);
      if (got) { e->inv[0].item = I_AMMO; e->inv[0].n += got; did = true; }
    } break;
    case E_LOCOMOTIVE:   // A refuels; with nothing to add (or full), it cycles the train's mode
      topUpFuel(e->inv[0]);
      if (!did && cti >= 0) { Train& t = trains_[cti]; setTrainMode(t, (uint8_t)((t.mode + 1) % TM_COUNT)); did = true; }
      break;
    case E_CARGO_WAGON:
      for (int i = 0; i < e->nInv; i++) if (e->inv[i].n) {
        int got = inv.add(e->inv[i].item, e->inv[i].n);
        e->inv[i].n -= got; if (!e->inv[i].n) e->inv[i].item = I_NONE;
        if (got) did = true;
      }
      if (!did) { player.msg = M_INV_FULL; player.msgTick = tick_; }
      break;
    case E_TRAIN_STOP: e->station = (uint8_t)(e->station % 8 + 1); railVersion_++; did = true; break;
    case E_FURNACE: case E_ELECTRIC_FURNACE: {
      if (e->kind == E_FURNACE) topUpFuel(e->inv[2]);
      for (ItemId ore : {I_IRON_ORE, I_COPPER_ORE, I_STONE, I_IRON_PLATE}) {
        if (!inv.count(ore) || (e->inv[0].n && e->inv[0].item != ore)) continue;
        int got = inv.remove(ore, std::min(20 - (int)e->inv[0].n, inv.count(ore)));
        if (got > 0) { e->inv[0].item = ore; e->inv[0].n += got; did = true; }
        break;
      }
    } break;
    case E_ASSEMBLER: case E_CHEM_PLANT: case E_REFINERY: {   // cycle this machine's recipes
      const auto& hr = machineRecipes(e->kind);
      if (e->recipe) {  // refund inputs/outputs held by the machine (not its modules), then pick the next recipe
        for (int i = 0; i < std::min(e->nInv, 5); i++) if (e->inv[i].n) { inv.add(e->inv[i].item, e->inv[i].n); e->inv[i] = Stack(); }
      }
      int idx = -1;
      for (int i = 0; i < (int)hr.size(); i++) if (hr[i] == e->recipe) idx = i;
      int nxt = idx, tries = 0;   // skip recipes that are not researched yet
      do { nxt = (nxt + 1) % (int)hr.size(); } while (!recipeUnlocked(hr[nxt]) && ++tries < (int)hr.size());
      if (!recipeUnlocked(hr[nxt])) { player.msg = M_LOCKED; player.msgTick = tick_; break; }
      setRecipe(*e, hr[nxt]);   // fluid held in the machine is discarded
      did = true;
    } break;
    case E_FILTER_INSERTER: {   // cycle the filter through the raw/intermediate items (none first)
      int f = (int)e->filter + 1;
      e->filter = f >= I_ITEM_DRILL ? I_NONE : (ItemId)f;
      did = true;
    } break;
    case E_CHEST:
      for (int i = 0; i < e->nInv; i++) if (e->inv[i].n) {
        int got = inv.add(e->inv[i].item, e->inv[i].n);
        e->inv[i].n -= got; if (!e->inv[i].n) e->inv[i].item = I_NONE;
        if (got) did = true;
      }
      if (!did) { player.msg = M_INV_FULL; player.msgTick = tick_; }
      break;
    default: break;
  }
  if (!did && e->kind != E_CHEST && e->kind != E_CARGO_WAGON) { player.msg = M_NO_ITEM; player.msgTick = tick_; }
  return did;
}

}  // namespace ff

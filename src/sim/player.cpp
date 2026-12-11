#include "sim/player.h"
#include <algorithm>

namespace ff {

int Inventory::add(ItemId it, int n) {
  if (it == I_NONE || n <= 0) return 0;
  int cap = itemDef(it).stack, left = n;
  for (auto& st : s) if (left && st.item == it && st.n < cap) { int t = std::min<int>(left, cap - st.n); st.n += t; left -= t; }
  for (auto& st : s) if (left && st.n == 0) { int t = std::min(left, cap); st = {it, (uint16_t)t}; left -= t; }
  return n - left;
}
int Inventory::remove(ItemId it, int n) {
  int left = n;
  // take from the back so partially-filled stacks drain first
  for (int i = SLOTS - 1; i >= 0 && left; i--) {
    Stack& st = s[i];
    if (st.item != it || !st.n) continue;
    int t = std::min<int>(left, st.n); st.n -= t; left -= t;
    if (!st.n) st.item = I_NONE;
  }
  return n - left;
}
int Inventory::count(ItemId it) const { int c = 0; for (auto& st : s) if (st.item == it) c += st.n; return c; }
bool Inventory::canFit(ItemId it, int n) const { Inventory tmp = *this; return tmp.add(it, n) == n; }
bool Inventory::canFit(const std::vector<Stack>& items) const {
  Inventory tmp = *this;
  for (auto& st : items) if (st.n && tmp.add(st.item, st.n) != st.n) return false;
  return true;
}
int Inventory::usedSlots() const { int c = 0; for (auto& st : s) if (st.n) c++; return c; }

void Player::giveStarterKit(bool rich) {
  if (rich) {
    inv.add(I_ITEM_DRILL, 6); inv.add(I_ITEM_FURNACE, 6); inv.add(I_ITEM_BELT, 60); inv.add(I_ITEM_INSERTER, 12);
    inv.add(I_ITEM_CHEST, 6); inv.add(I_ITEM_ASSEMBLER, 2);
    inv.add(I_ITEM_LONG_INSERTER, 4); inv.add(I_ITEM_FAST_INSERTER, 4); inv.add(I_ITEM_FILTER_INSERTER, 2);
    inv.add(I_ITEM_POLE, 20); inv.add(I_ITEM_GENERATOR, 2); inv.add(I_ITEM_SOLAR, 4); inv.add(I_ITEM_ACCUMULATOR, 4);
    inv.add(I_ITEM_MEDIUM_POLE, 10); inv.add(I_ITEM_ELECTRIC_DRILL, 4); inv.add(I_ITEM_ELECTRIC_FURNACE, 2);
    inv.add(I_ITEM_PIPE, 100); inv.add(I_ITEM_PIPE_UG, 10); inv.add(I_ITEM_OFFSHORE_PUMP, 2); inv.add(I_ITEM_TANK, 4); inv.add(I_ITEM_PUMPJACK, 3);
    inv.add(I_ITEM_BOILER, 4); inv.add(I_ITEM_ENGINE, 8); inv.add(I_ITEM_REFINERY, 2); inv.add(I_ITEM_CHEM_PLANT, 4);
    inv.add(I_ITEM_RAIL, 200); inv.add(I_ITEM_TRAIN_STOP, 4); inv.add(I_ITEM_LOCOMOTIVE, 2); inv.add(I_ITEM_WAGON, 4);
    inv.add(I_ITEM_LAB, 4); inv.add(I_ITEM_BEACON, 4); inv.add(I_SPEED_MODULE, 8); inv.add(I_EFF_MODULE, 4); inv.add(I_PROD_MODULE, 4);
    inv.add(I_RED_SCIENCE, 100); inv.add(I_GREEN_SCIENCE, 100); inv.add(I_BLUE_SCIENCE, 60); inv.add(I_PURPLE_SCIENCE, 40); inv.add(I_YELLOW_SCIENCE, 40);
    inv.add(I_ITEM_SILO, 1); inv.add(I_ROCKET_PART, 100); inv.add(I_SATELLITE, 1);
    inv.add(I_AMMO, 100); inv.add(I_ITEM_TURRET, 6); inv.add(I_ITEM_WALL, 40); inv.add(I_SHELL, 20); inv.add(I_ITEM_ARTILLERY, 2);
    inv.add(I_COAL, 100); inv.add(I_IRON_PLATE, 200); inv.add(I_COPPER_PLATE, 100); inv.add(I_STONE, 50); inv.add(I_WOOD, 20);
  } else {  // Factorio-like humble start
    inv.add(I_ITEM_DRILL, 1); inv.add(I_ITEM_FURNACE, 1); inv.add(I_COAL, 10); inv.add(I_WOOD, 4);
  }
}

const std::vector<const Recipe*>& handRecipes() {
  static std::vector<const Recipe*> v = [] {
    std::vector<const Recipe*> r;
    for (auto& x : recipes()) if (!x.smelting && x.cat == RC_ASSEMBLE && x.nFin == 0 && x.out[0].item != I_ROCKET_PART) r.push_back(&x);   // rocket parts are assembler-only
    return r;
  }();
  return v;
}

bool Player::canCraft(const Recipe& r) const {
  for (int i = 0; i < r.nIn; i++) if (inv.count(r.in[i].item) < r.in[i].n) return false;
  return true;
}

bool Player::enqueueCraft(const Recipe& r) {
  if (queueN >= QUEUE_MAX) { msg = M_QUEUE_FULL; return false; }
  if (!canCraft(r)) { msg = M_CRAFT_NO_INGREDIENTS; return false; }
  for (int i = 0; i < r.nIn; i++) inv.remove(r.in[i].item, r.in[i].n);
  queue[queueN++] = {&r, 0};
  return true;
}

}  // namespace ff

#include "sim/defs.h"
#include <cstring>

namespace ff {

static const ItemDef kItems[I_COUNT] = {
  {"none", 0, 0},
  {"iron-ore", 50, 0}, {"copper-ore", 50, 0}, {"coal", 50, 4}, {"stone", 50, 0}, {"wood", 100, 2},
  {"iron-plate", 100, 0}, {"copper-plate", 100, 0}, {"stone-brick", 100, 0},
  {"iron-gear", 100, 0}, {"copper-cable", 200, 0}, {"electronic-circuit", 200, 0},
};
const ItemDef& itemDef(ItemId id) { return kItems[id]; }

static const std::vector<Recipe> kRecipes = {
  {"iron-plate",   3.2f, {{I_IRON_ORE,1}},               1, {{I_IRON_PLATE,1}},   1, true},
  {"copper-plate", 3.2f, {{I_COPPER_ORE,1}},             1, {{I_COPPER_PLATE,1}}, 1, true},
  {"stone-brick",  3.2f, {{I_STONE,2}},                  1, {{I_STONE_BRICK,1}},  1, true},
  {"iron-gear",    0.5f, {{I_IRON_PLATE,2}},             1, {{I_IRON_GEAR,1}},    1, false},
  {"copper-cable", 0.5f, {{I_COPPER_PLATE,1}},           1, {{I_COPPER_CABLE,2}}, 1, false},
  {"electronic-circuit", 0.5f, {{I_IRON_PLATE,1},{I_COPPER_CABLE,3}}, 2, {{I_CIRCUIT,1}}, 1, false},
};
const std::vector<Recipe>& recipes() { return kRecipes; }

const Recipe* smeltingFor(ItemId input) {
  for (auto& r : kRecipes) if (r.smelting && r.in[0].item == input) return &r;
  return nullptr;
}
const Recipe* recipeByName(const std::string& n) {
  for (auto& r : kRecipes) if (n == r.name) return &r;
  return nullptr;
}

}  // namespace ff

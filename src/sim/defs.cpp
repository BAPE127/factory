#include "sim/defs.h"
#include <cstring>

namespace ff {

static const ItemDef kItems[I_COUNT] = {
  {"none", 0, 0},
  {"iron-ore", 50, 0}, {"copper-ore", 50, 0}, {"coal", 50, 4}, {"stone", 50, 0}, {"wood", 100, 2},
  {"iron-plate", 100, 0}, {"copper-plate", 100, 0}, {"stone-brick", 100, 0},
  {"iron-gear", 100, 0}, {"copper-cable", 200, 0}, {"electronic-circuit", 200, 0},
  {"steel-plate", 100, 0}, {"automation-science-pack", 200, 0},
  {"burner-mining-drill", 50, 0}, {"stone-furnace", 50, 0}, {"transport-belt", 100, 0},
  {"inserter", 50, 0}, {"wooden-chest", 50, 0}, {"assembling-machine", 50, 0},
  {"fast-transport-belt", 100, 0}, {"express-transport-belt", 100, 0},
  {"underground-belt", 50, 0}, {"splitter", 50, 0},
  {"long-handed-inserter", 50, 0}, {"fast-inserter", 50, 0}, {"filter-inserter", 50, 0},
  {"small-electric-pole", 50, 0}, {"steam-generator", 10, 0}, {"solar-panel", 50, 0}, {"accumulator", 50, 0},
  {"medium-electric-pole", 50, 0}, {"electric-mining-drill", 50, 0}, {"electric-furnace", 50, 0},
};
const ItemDef& itemDef(ItemId id) { return kItems[id]; }

static const std::vector<Recipe> kRecipes = {
  {"iron-plate",   3.2f, {{I_IRON_ORE,1}},               1, {{I_IRON_PLATE,1}},   1, true},
  {"copper-plate", 3.2f, {{I_COPPER_ORE,1}},             1, {{I_COPPER_PLATE,1}}, 1, true},
  {"stone-brick",  3.2f, {{I_STONE,2}},                  1, {{I_STONE_BRICK,1}},  1, true},
  {"steel-plate",  16.0f, {{I_IRON_PLATE,5}},            1, {{I_STEEL_PLATE,1}},  1, true},
  {"iron-gear",    0.5f, {{I_IRON_PLATE,2}},             1, {{I_IRON_GEAR,1}},    1, false},
  {"copper-cable", 0.5f, {{I_COPPER_PLATE,1}},           1, {{I_COPPER_CABLE,2}}, 1, false},
  {"electronic-circuit", 0.5f, {{I_IRON_PLATE,1},{I_COPPER_CABLE,3}}, 2, {{I_CIRCUIT,1}}, 1, false},
  {"automation-science-pack", 5.0f, {{I_COPPER_PLATE,1},{I_IRON_GEAR,1}}, 2, {{I_RED_SCIENCE,1}}, 1, false},
  {"transport-belt", 0.5f, {{I_IRON_PLATE,1},{I_IRON_GEAR,1}},               2, {{I_ITEM_BELT,2}},      1, false},
  {"inserter",       0.5f, {{I_CIRCUIT,1},{I_IRON_GEAR,1},{I_IRON_PLATE,1}}, 3, {{I_ITEM_INSERTER,1}},  1, false},
  {"stone-furnace",  0.5f, {{I_STONE,5}},                                    1, {{I_ITEM_FURNACE,1}},   1, false},
  {"burner-mining-drill", 2.0f, {{I_IRON_GEAR,3},{I_IRON_PLATE,3},{I_ITEM_FURNACE,1}}, 3, {{I_ITEM_DRILL,1}}, 1, false},
  {"wooden-chest",   0.5f, {{I_WOOD,2}},                                     1, {{I_ITEM_CHEST,1}},     1, false},
  {"fast-transport-belt", 0.5f, {{I_IRON_GEAR,5},{I_ITEM_BELT,1}}, 2, {{I_ITEM_FAST_BELT,1}}, 1, false},
  // simplified: the real recipe also needs lubricant (fluids come in a later phase)
  {"express-transport-belt", 0.5f, {{I_IRON_GEAR,10},{I_ITEM_FAST_BELT,1}}, 2, {{I_ITEM_EXPRESS_BELT,1}}, 1, false},
  {"underground-belt", 1.0f, {{I_IRON_PLATE,10},{I_ITEM_BELT,5}}, 2, {{I_ITEM_UNDERGROUND,2}}, 1, false},
  {"splitter", 1.0f, {{I_CIRCUIT,5},{I_IRON_PLATE,5},{I_ITEM_BELT,4}}, 3, {{I_ITEM_SPLITTER,1}}, 1, false},
  {"long-handed-inserter", 0.5f, {{I_IRON_GEAR,1},{I_IRON_PLATE,1},{I_ITEM_INSERTER,1}}, 3, {{I_ITEM_LONG_INSERTER,1}}, 1, false},
  {"fast-inserter", 0.5f, {{I_CIRCUIT,2},{I_IRON_PLATE,2},{I_ITEM_INSERTER,1}}, 3, {{I_ITEM_FAST_INSERTER,1}}, 1, false},
  {"filter-inserter", 0.5f, {{I_CIRCUIT,4},{I_ITEM_FAST_INSERTER,1}}, 2, {{I_ITEM_FILTER_INSERTER,1}}, 1, false},
  {"small-electric-pole", 0.5f, {{I_WOOD,1},{I_COPPER_CABLE,1}}, 2, {{I_ITEM_POLE,2}}, 1, false},
  // simplified: one combined solid-fuel generator stands in for boiler + steam engine until fluids exist
  {"steam-generator", 2.0f, {{I_IRON_GEAR,8},{I_IRON_PLATE,10},{I_ITEM_FURNACE,1}}, 3, {{I_ITEM_GENERATOR,1}}, 1, false},
  // simplified: no day/night yet, so a panel delivers its 42 kW average all the time
  {"solar-panel", 10.0f, {{I_STEEL_PLATE,5},{I_CIRCUIT,15},{I_COPPER_PLATE,5}}, 3, {{I_ITEM_SOLAR,1}}, 1, false},
  // simplified: the real recipe needs batteries (sulfuric acid); circuits stand in until fluids exist
  {"accumulator", 10.0f, {{I_IRON_PLATE,2},{I_CIRCUIT,5}}, 2, {{I_ITEM_ACCUMULATOR,1}}, 1, false},
  // simplified: the real medium pole also needs iron sticks, which are not modelled
  {"medium-electric-pole", 0.5f, {{I_STEEL_PLATE,2},{I_COPPER_PLATE,2}}, 2, {{I_ITEM_MEDIUM_POLE,1}}, 1, false},
  {"electric-mining-drill", 2.0f, {{I_CIRCUIT,3},{I_IRON_GEAR,5},{I_IRON_PLATE,10}}, 3, {{I_ITEM_ELECTRIC_DRILL,1}}, 1, false},
  {"electric-furnace", 5.0f, {{I_STEEL_PLATE,10},{I_CIRCUIT,5},{I_STONE_BRICK,10}}, 3, {{I_ITEM_ELECTRIC_FURNACE,1}}, 1, false},
  {"assembling-machine", 0.5f, {{I_CIRCUIT,3},{I_IRON_GEAR,5},{I_IRON_PLATE,9}}, 3, {{I_ITEM_ASSEMBLER,1}}, 1, false},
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

// Order must match EntityKind.
const Proto kProtos[] = {
  //  label                  item                 w h inv bs  sw rc power        kW  wire sup belt
  {"",                      I_NONE,              1, 1, 0,  0,  0, 0, PW_NONE,     0, 0, 0, false},   // E_NONE
  {"BURNER DRILL",          I_ITEM_DRILL,        2, 2, 1,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"TRANSPORT BELT",        I_ITEM_BELT,         1, 1, 0,  8,  0, 0, PW_NONE,     0, 0, 0, true},
  {"INSERTER",              I_ITEM_INSERTER,     1, 1, 0,  0, 36, 1, PW_CONSUMER, 13.2f, 0, 0, false},
  {"STONE FURNACE",         I_ITEM_FURNACE,      2, 2, 3,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"ASSEMBLER",             I_ITEM_ASSEMBLER,    3, 3, 5,  0,  0, 0, PW_CONSUMER, 75, 0, 0, false},
  {"WOODEN CHEST",          I_ITEM_CHEST,        1, 1, 8,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"FAST BELT",             I_ITEM_FAST_BELT,    1, 1, 0, 16,  0, 0, PW_NONE,     0, 0, 0, true},
  {"EXPRESS BELT",          I_ITEM_EXPRESS_BELT, 1, 1, 0, 24,  0, 0, PW_NONE,     0, 0, 0, true},
  {"UNDERGROUND BELT",      I_ITEM_UNDERGROUND,  1, 1, 0,  8,  0, 0, PW_NONE,     0, 0, 0, true},
  {"SPLITTER",              I_ITEM_SPLITTER,     1, 1, 0,  8,  0, 0, PW_NONE,     0, 0, 0, true},
  {"LONG-HANDED INSERTER",  I_ITEM_LONG_INSERTER,1, 1, 0,  0, 28, 2, PW_CONSUMER, 20, 0, 0, false},
  {"FAST INSERTER",         I_ITEM_FAST_INSERTER,1, 1, 0,  0, 14, 1, PW_CONSUMER, 46, 0, 0, false},
  {"FILTER INSERTER",       I_ITEM_FILTER_INSERTER,1,1,0,  0, 14, 1, PW_CONSUMER, 46, 0, 0, false},
  {"SMALL ELECTRIC POLE",   I_ITEM_POLE,         1, 1, 0,  0,  0, 0, PW_POLE,     0, 7.5f, 2.5f, false},
  {"STEAM GENERATOR",       I_ITEM_GENERATOR,    2, 2, 1,  0,  0, 0, PW_GENERATOR,900, 0, 0, false},
  {"SOLAR PANEL",           I_ITEM_SOLAR,        3, 3, 0,  0,  0, 0, PW_SOLAR,    42, 0, 0, false},
  {"ACCUMULATOR",           I_ITEM_ACCUMULATOR,  2, 2, 0,  0,  0, 0, PW_ACCUMULATOR, 300, 0, 0, false},
  {"MEDIUM ELECTRIC POLE",  I_ITEM_MEDIUM_POLE,  1, 1, 0,  0,  0, 0, PW_POLE,     0, 9.0f, 3.5f, false},
  {"ELECTRIC DRILL",        I_ITEM_ELECTRIC_DRILL,3, 3, 0,  0,  0, 0, PW_CONSUMER, 90, 0, 0, false},
  {"ELECTRIC FURNACE",      I_ITEM_ELECTRIC_FURNACE,3,3, 3,  0,  0, 0, PW_CONSUMER, 180, 0, 0, false},
};
static_assert(sizeof(kProtos) / sizeof(kProtos[0]) == E_COUNT, "kProtos must have one row per EntityKind");

}  // namespace ff

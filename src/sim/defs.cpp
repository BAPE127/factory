#include "sim/defs.h"
#include <array>
#include <iterator>
#include <cstring>

namespace ff {

static const ItemDef kItems[I_COUNT] = {
  {"none", 0, 0},
  {"iron-ore", 50, 0}, {"copper-ore", 50, 0}, {"coal", 50, 4}, {"stone", 50, 0}, {"wood", 100, 2},
  {"iron-plate", 100, 0}, {"copper-plate", 100, 0}, {"stone-brick", 100, 0},
  {"iron-gear", 100, 0}, {"copper-cable", 200, 0}, {"electronic-circuit", 200, 0},
  {"steel-plate", 100, 0}, {"automation-science-pack", 200, 0},
  {"plastic-bar", 100, 0}, {"sulfur", 50, 0}, {"solid-fuel", 50, 12}, {"advanced-circuit", 200, 0},
  {"burner-mining-drill", 50, 0}, {"stone-furnace", 50, 0}, {"transport-belt", 100, 0},
  {"inserter", 50, 0}, {"wooden-chest", 50, 0}, {"assembling-machine", 50, 0},
  {"fast-transport-belt", 100, 0}, {"express-transport-belt", 100, 0},
  {"underground-belt", 50, 0}, {"splitter", 50, 0},
  {"long-handed-inserter", 50, 0}, {"fast-inserter", 50, 0}, {"filter-inserter", 50, 0},
  {"small-electric-pole", 50, 0}, {"steam-generator", 10, 0}, {"solar-panel", 50, 0}, {"accumulator", 50, 0},
  {"medium-electric-pole", 50, 0}, {"electric-mining-drill", 50, 0}, {"electric-furnace", 50, 0},
  {"pipe", 100, 0}, {"pipe-to-ground", 50, 0}, {"offshore-pump", 20, 0}, {"storage-tank", 50, 0}, {"pumpjack", 20, 0},
  {"boiler", 50, 0}, {"steam-engine", 10, 0}, {"oil-refinery", 10, 0}, {"chemical-plant", 10, 0},
  {"rail", 100, 0}, {"train-stop", 10, 0}, {"locomotive", 5, 0}, {"cargo-wagon", 5, 0},
  {"firearm-magazine", 200, 0}, {"gun-turret", 50, 0}, {"stone-wall", 100, 0},
  {"artillery-shell", 20, 0}, {"artillery-turret", 5, 0},
  {"logistic-science-pack", 200, 0}, {"chemical-science-pack", 200, 0},
  {"speed-module", 50, 0}, {"productivity-module", 50, 0}, {"efficiency-module", 50, 0}, {"lab", 10, 0}, {"beacon", 10, 0},
  {"production-science-pack", 200, 0}, {"utility-science-pack", 200, 0}, {"low-density-structure", 200, 0}, {"rocket-control-unit", 200, 0},
  {"rocket-fuel", 100, 0}, {"rocket-part", 200, 0}, {"satellite", 1, 0}, {"rocket-silo", 1, 0},
};
static_assert(sizeof(kItems) / sizeof(kItems[0]) == I_COUNT, "kItems must have one row per ItemId");

static const FluidInfo kFluids[F_COUNT] = {
  {"none", 0x000000}, {"water", 0x3f76e4}, {"crude-oil", 0x54405e}, {"heavy-oil", 0x8a4a1c},
  {"light-oil", 0xd29a2a}, {"petroleum-gas", 0xcf7fe0}, {"lubricant", 0x4a8a3a}, {"steam", 0xdde4ea},
};
const FluidInfo& fluidInfo(FluidId f) { return kFluids[f]; }
const ItemDef& itemDef(ItemId id) { return kItems[id]; }

static const Recipe kRecipeTable[] = {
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
  // lubricant comes in through a fluid port: the recipe only runs in an assembler (not by hand)
  {"express-transport-belt", 0.5f, {{I_IRON_GEAR,10},{I_ITEM_FAST_BELT,1}}, 2, {{I_ITEM_EXPRESS_BELT,1}}, 1, false, RC_ASSEMBLE, {{F_LUBRICANT,20,0}}, 1},
  {"underground-belt", 1.0f, {{I_IRON_PLATE,10},{I_ITEM_BELT,5}}, 2, {{I_ITEM_UNDERGROUND,2}}, 1, false},
  {"splitter", 1.0f, {{I_CIRCUIT,5},{I_IRON_PLATE,5},{I_ITEM_BELT,4}}, 3, {{I_ITEM_SPLITTER,1}}, 1, false},
  {"long-handed-inserter", 0.5f, {{I_IRON_GEAR,1},{I_IRON_PLATE,1},{I_ITEM_INSERTER,1}}, 3, {{I_ITEM_LONG_INSERTER,1}}, 1, false},
  {"fast-inserter", 0.5f, {{I_CIRCUIT,2},{I_IRON_PLATE,2},{I_ITEM_INSERTER,1}}, 3, {{I_ITEM_FAST_INSERTER,1}}, 1, false},
  {"filter-inserter", 0.5f, {{I_CIRCUIT,4},{I_ITEM_FAST_INSERTER,1}}, 2, {{I_ITEM_FILTER_INSERTER,1}}, 1, false},
  {"small-electric-pole", 0.5f, {{I_WOOD,1},{I_COPPER_CABLE,1}}, 2, {{I_ITEM_POLE,2}}, 1, false},
  // the combined solid-fuel generator is the early-game stand-in; boiler + steam engine (fluids) are the real thing
  {"steam-generator", 2.0f, {{I_IRON_GEAR,8},{I_IRON_PLATE,10},{I_ITEM_FURNACE,1}}, 3, {{I_ITEM_GENERATOR,1}}, 1, false},
  // simplified: no day/night yet, so a panel delivers its 42 kW average all the time
  {"solar-panel", 10.0f, {{I_STEEL_PLATE,5},{I_CIRCUIT,15},{I_COPPER_PLATE,5}}, 3, {{I_ITEM_SOLAR,1}}, 1, false},
  // simplified: the real recipe needs batteries (sulfuric acid); circuits stand in until fluids exist
  {"accumulator", 10.0f, {{I_IRON_PLATE,2},{I_CIRCUIT,5}}, 2, {{I_ITEM_ACCUMULATOR,1}}, 1, false},
  // simplified: the real medium pole also needs iron sticks, which are not modelled
  {"medium-electric-pole", 0.5f, {{I_STEEL_PLATE,2},{I_COPPER_PLATE,2}}, 2, {{I_ITEM_MEDIUM_POLE,1}}, 1, false},
  {"electric-mining-drill", 2.0f, {{I_CIRCUIT,3},{I_IRON_GEAR,5},{I_IRON_PLATE,10}}, 3, {{I_ITEM_ELECTRIC_DRILL,1}}, 1, false},
  {"electric-furnace", 5.0f, {{I_STEEL_PLATE,10},{I_CIRCUIT,5},{I_STONE_BRICK,10}}, 3, {{I_ITEM_ELECTRIC_FURNACE,1}}, 1, false},
  // ---- Phase 5: fluids and oil
  {"pipe", 0.5f, {{I_IRON_PLATE,1}}, 1, {{I_ITEM_PIPE,1}}, 1, false},
  {"pipe-to-ground", 0.5f, {{I_ITEM_PIPE,10},{I_IRON_PLATE,5}}, 2, {{I_ITEM_PIPE_UG,2}}, 1, false},
  {"offshore-pump", 0.5f, {{I_CIRCUIT,2},{I_IRON_GEAR,1},{I_ITEM_PIPE,1}}, 3, {{I_ITEM_OFFSHORE_PUMP,1}}, 1, false},
  {"storage-tank", 3.0f, {{I_IRON_PLATE,20},{I_STEEL_PLATE,5}}, 2, {{I_ITEM_TANK,1}}, 1, false},
  {"pumpjack", 5.0f, {{I_STEEL_PLATE,5},{I_IRON_GEAR,10},{I_CIRCUIT,5}}, 3, {{I_ITEM_PUMPJACK,1}}, 1, false},   // simplified: no pipes (3 ingredients max)
  {"boiler", 0.5f, {{I_ITEM_FURNACE,1},{I_ITEM_PIPE,4}}, 2, {{I_ITEM_BOILER,1}}, 1, false},
  {"steam-engine", 0.5f, {{I_IRON_GEAR,8},{I_IRON_PLATE,5},{I_ITEM_PIPE,10}}, 3, {{I_ITEM_ENGINE,1}}, 1, false},
  {"oil-refinery", 8.0f, {{I_STEEL_PLATE,15},{I_CIRCUIT,10},{I_ITEM_PIPE,10}}, 3, {{I_ITEM_REFINERY,1}}, 1, false},   // simplified: no gears / stone brick
  {"chemical-plant", 5.0f, {{I_STEEL_PLATE,5},{I_CIRCUIT,5},{I_ITEM_PIPE,5}}, 3, {{I_ITEM_CHEM_PLANT,1}}, 1, false}, // simplified: no gears
  {"advanced-circuit", 6.0f, {{I_CIRCUIT,2},{I_PLASTIC,2},{I_COPPER_CABLE,4}}, 3, {{I_ADV_CIRCUIT,1}}, 1, false},
  // chemical plant recipes (fluid in / out through ports; items through inserters)
  {"plastic-bar", 1.0f, {{I_COAL,1}}, 1, {{I_PLASTIC,2}}, 1, false, RC_CHEM, {{F_PETROLEUM,20,0}}, 1},
  {"sulfur", 1.0f, {}, 0, {{I_SULFUR,2}}, 1, false, RC_CHEM, {{F_WATER,30,0},{F_PETROLEUM,30,1}}, 2},
  {"lubricant", 1.0f, {}, 0, {}, 0, false, RC_CHEM, {{F_HEAVY,10,0}}, 1, {{F_LUBRICANT,10,2}}, 1},
  {"solid-fuel-from-light-oil", 2.0f, {}, 0, {{I_SOLID_FUEL,1}}, 1, false, RC_CHEM, {{F_LIGHT,10,0}}, 1},
  {"solid-fuel-from-petroleum-gas", 2.0f, {}, 0, {{I_SOLID_FUEL,1}}, 1, false, RC_CHEM, {{F_PETROLEUM,20,0}}, 1},
  {"heavy-oil-cracking", 2.0f, {}, 0, {}, 0, false, RC_CHEM, {{F_HEAVY,40,0},{F_WATER,30,1}}, 2, {{F_LIGHT,30,2}}, 1},
  {"light-oil-cracking", 2.0f, {}, 0, {}, 0, false, RC_CHEM, {{F_LIGHT,30,0},{F_WATER,30,1}}, 2, {{F_PETROLEUM,20,2}}, 1},
  // refinery recipes: outputs are always heavy -> box 2, light -> box 3, petroleum gas -> box 4
  {"basic-oil-processing", 5.0f, {}, 0, {}, 0, false, RC_REFINE, {{F_CRUDE,100,0}}, 1, {{F_PETROLEUM,45,4}}, 1},
  {"advanced-oil-processing", 5.0f, {}, 0, {}, 0, false, RC_REFINE, {{F_CRUDE,100,0},{F_WATER,50,1}}, 2, {{F_HEAVY,25,2},{F_LIGHT,45,3},{F_PETROLEUM,55,4}}, 3},
  // ---- Phase 6: trains (simplified: no iron sticks / engine units)
  {"rail", 0.5f, {{I_STONE,1},{I_STEEL_PLATE,1},{I_IRON_GEAR,1}}, 3, {{I_ITEM_RAIL,2}}, 1, false},
  {"train-stop", 0.5f, {{I_CIRCUIT,5},{I_IRON_PLATE,10},{I_STEEL_PLATE,3}}, 3, {{I_ITEM_TRAIN_STOP,1}}, 1, false},
  {"locomotive", 4.0f, {{I_CIRCUIT,10},{I_IRON_GEAR,30},{I_STEEL_PLATE,30}}, 3, {{I_ITEM_LOCOMOTIVE,1}}, 1, false},
  {"cargo-wagon", 1.0f, {{I_IRON_GEAR,10},{I_IRON_PLATE,20},{I_STEEL_PLATE,20}}, 3, {{I_ITEM_WAGON,1}}, 1, false},
  {"firearm-magazine", 1.0f, {{I_IRON_PLATE,4}}, 1, {{I_AMMO,1}}, 1, false},
  {"gun-turret", 8.0f, {{I_IRON_GEAR,10},{I_COPPER_PLATE,10},{I_IRON_PLATE,20}}, 3, {{I_ITEM_TURRET,1}}, 1, false},
  {"stone-wall", 0.5f, {{I_STONE_BRICK,5}}, 1, {{I_ITEM_WALL,1}}, 1, false},
  {"artillery-shell", 4.0f, {{I_STEEL_PLATE,2},{I_IRON_PLATE,4},{I_COAL,2}}, 3, {{I_SHELL,1}}, 1, false},
  {"artillery-turret", 20.0f, {{I_STEEL_PLATE,60},{I_IRON_GEAR,40},{I_CIRCUIT,20}}, 3, {{I_ITEM_ARTILLERY,1}}, 1, false},
  // ---- Phase 8: research and modules
  {"lab", 2.0f, {{I_CIRCUIT,10},{I_IRON_GEAR,10},{I_ITEM_BELT,4}}, 3, {{I_ITEM_LAB,1}}, 1, false},
  {"logistic-science-pack", 6.0f, {{I_ITEM_INSERTER,1},{I_ITEM_BELT,1}}, 2, {{I_GREEN_SCIENCE,1}}, 1, false},
  {"chemical-science-pack", 24.0f, {{I_ADV_CIRCUIT,2},{I_SULFUR,1},{I_STEEL_PLATE,1}}, 3, {{I_BLUE_SCIENCE,2}}, 1, false},   // simplified: no engine units
  {"speed-module", 15.0f, {{I_ADV_CIRCUIT,5},{I_CIRCUIT,5}}, 2, {{I_SPEED_MODULE,1}}, 1, false},
  {"productivity-module", 15.0f, {{I_ADV_CIRCUIT,5},{I_CIRCUIT,5}}, 2, {{I_PROD_MODULE,1}}, 1, false},
  {"efficiency-module", 15.0f, {{I_ADV_CIRCUIT,5},{I_CIRCUIT,5}}, 2, {{I_EFF_MODULE,1}}, 1, false},
  {"beacon", 15.0f, {{I_CIRCUIT,20},{I_ADV_CIRCUIT,20},{I_STEEL_PLATE,10}}, 3, {{I_ITEM_BEACON,1}}, 1, false},   // simplified: no copper cable
  // ---- Phase 9: advanced science and rocket manufacturing (simplified ingredient lists, 3 at most)
  {"production-science-pack", 21.0f, {{I_ITEM_ELECTRIC_FURNACE,1},{I_PROD_MODULE,1},{I_ITEM_RAIL,30}}, 3, {{I_PURPLE_SCIENCE,3}}, 1, false},
  {"utility-science-pack", 21.0f, {{I_RCU,2},{I_LDS,3},{I_ITEM_ACCUMULATOR,1}}, 3, {{I_YELLOW_SCIENCE,3}}, 1, false},
  {"low-density-structure", 20.0f, {{I_COPPER_PLATE,20},{I_STEEL_PLATE,2},{I_PLASTIC,5}}, 3, {{I_LDS,1}}, 1, false},
  {"rocket-control-unit", 30.0f, {{I_ADV_CIRCUIT,2},{I_SPEED_MODULE,1}}, 2, {{I_RCU,1}}, 1, false},
  {"rocket-fuel", 30.0f, {{I_SOLID_FUEL,10}}, 1, {{I_ROCKET_FUEL,1}}, 1, false, RC_ASSEMBLE, {{F_LIGHT,10,0}}, 1},   // light oil through a fluid port: assembler only
  {"rocket-part", 3.0f, {{I_LDS,10},{I_RCU,10},{I_ROCKET_FUEL,10}}, 3, {{I_ROCKET_PART,1}}, 1, false},               // assembler only (not hand-craftable); 100 parts make a rocket
  {"satellite", 5.0f, {{I_LDS,100},{I_RCU,100},{I_ITEM_SOLAR,50}}, 3, {{I_SATELLITE,1}}, 1, false},
  {"rocket-silo", 30.0f, {{I_STEEL_PLATE,200},{I_ADV_CIRCUIT,100},{I_ITEM_PIPE,200}}, 3, {{I_ITEM_SILO,1}}, 1, false},
  {"assembling-machine", 0.5f, {{I_CIRCUIT,3},{I_IRON_GEAR,5},{I_IRON_PLATE,9}}, 3, {{I_ITEM_ASSEMBLER,1}}, 1, false},
};
static const std::vector<Recipe> kRecipes(std::begin(kRecipeTable), std::end(kRecipeTable));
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
  {"ASSEMBLER",             I_ITEM_ASSEMBLER,    3, 3, 7,  0,  0, 0, PW_CONSUMER, 75, 0, 0, false},
  {"WOODEN CHEST",          I_ITEM_CHEST,        1, 1, 8,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"FAST BELT",             I_ITEM_FAST_BELT,    1, 1, 0, 16,  0, 0, PW_NONE,     0, 0, 0, true},
  {"EXPRESS BELT",          I_ITEM_EXPRESS_BELT, 1, 1, 0, 24,  0, 0, PW_NONE,     0, 0, 0, true},
  {"UNDERGROUND BELT",      I_ITEM_UNDERGROUND,  1, 1, 0,  8,  0, 0, PW_NONE,     0, 0, 0, true},
  {"SPLITTER",              I_ITEM_SPLITTER,     1, 1, 0,  8,  0, 0, PW_NONE,     0, 0, 0, true},
  {"LONG-HANDED INSERTER",  I_ITEM_LONG_INSERTER,1, 1, 0,  0, 28, 2, PW_CONSUMER, 20, 0, 0, false},
  {"FAST INSERTER",         I_ITEM_FAST_INSERTER,1, 1, 0,  0, 14, 1, PW_CONSUMER, 46, 0, 0, false},
  {"FILTER INSERTER",       I_ITEM_FILTER_INSERTER,1,1,0,  0, 14, 1, PW_CONSUMER, 46, 0, 0, false},
  {"SMALL ELECTRIC POLE",   I_ITEM_POLE,         1, 1, 0,  0,  0, 0, PW_POLE,     0, 7.5f, 2.5f, false},
  {"COMPACT GENERATOR",       I_ITEM_GENERATOR,    2, 2, 1,  0,  0, 0, PW_GENERATOR,900, 0, 0, false},
  {"SOLAR PANEL",           I_ITEM_SOLAR,        3, 3, 0,  0,  0, 0, PW_SOLAR,    42, 0, 0, false},
  {"ACCUMULATOR",           I_ITEM_ACCUMULATOR,  2, 2, 0,  0,  0, 0, PW_ACCUMULATOR, 300, 0, 0, false},
  {"MEDIUM ELECTRIC POLE",  I_ITEM_MEDIUM_POLE,  1, 1, 0,  0,  0, 0, PW_POLE,     0, 9.0f, 3.5f, false},
  {"ELECTRIC DRILL",        I_ITEM_ELECTRIC_DRILL,3, 3, 0,  0,  0, 0, PW_CONSUMER, 90, 0, 0, false},
  {"ELECTRIC FURNACE",      I_ITEM_ELECTRIC_FURNACE,3,3, 3,  0,  0, 0, PW_CONSUMER, 180, 0, 0, false},
  {"PIPE",                  I_ITEM_PIPE,         1, 1, 0,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"UNDERGROUND PIPE",      I_ITEM_PIPE_UG,      1, 1, 0,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"OFFSHORE PUMP",         I_ITEM_OFFSHORE_PUMP,1, 1, 0,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"STORAGE TANK",          I_ITEM_TANK,         3, 3, 0,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"PUMPJACK",              I_ITEM_PUMPJACK,     3, 3, 0,  0,  0, 0, PW_CONSUMER, 90, 0, 0, false},
  {"BOILER",                I_ITEM_BOILER,       2, 2, 1,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"STEAM ENGINE",          I_ITEM_ENGINE,       3, 3, 0,  0,  0, 0, PW_STEAM,    900, 0, 0, false},
  {"OIL REFINERY",          I_ITEM_REFINERY,     3, 3, 0,  0,  0, 0, PW_CONSUMER, 420, 0, 0, false},
  {"CHEMICAL PLANT",        I_ITEM_CHEM_PLANT,   3, 3, 7,  0,  0, 0, PW_CONSUMER, 210, 0, 0, false},
  {"RAIL",                  I_ITEM_RAIL,         1, 1, 0,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"TRAIN STOP",            I_ITEM_TRAIN_STOP,   1, 1, 0,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"LOCOMOTIVE",            I_ITEM_LOCOMOTIVE,   1, 1, 2,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"CARGO WAGON",           I_ITEM_WAGON,        1, 1, 8,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"GUN TURRET",            I_ITEM_TURRET,       2, 2, 1,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"STONE WALL",            I_ITEM_WALL,         1, 1, 0,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"ENEMY NEST",            I_NONE,              2, 2, 0,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"ARTILLERY TURRET",      I_ITEM_ARTILLERY,    3, 3, 1,  0,  0, 0, PW_NONE,     0, 0, 0, false},
  {"RESEARCH LAB",          I_ITEM_LAB,          3, 3, 7,  0,  0, 0, PW_CONSUMER, 60, 0, 0, false},   // E_LAB: 3 pack slots + 2 module slots
  {"BEACON",                I_ITEM_BEACON,       3, 3, 2,  0,  0, 0, PW_CONSUMER, 480, 0, 0, false},  // E_BEACON: 2 module slots
  {"ROCKET SILO",           I_ITEM_SILO,         5, 5, 2,  0,  0, 0, PW_CONSUMER, 4000, 0, 0, false}, // E_SILO: slot 0 rocket parts, slot 1 satellite; draws power only while launching
};
static_assert(sizeof(kProtos) / sizeof(kProtos[0]) == E_COUNT, "kProtos must have one row per EntityKind");

// Fluid ports, facing east. Capacities in units. Inputs/outputs: machine input boxes only accept, output boxes only give.
static const FluidDef kFluidDefs[] = {
  /* PIPE */      {1, 1, {100}, {FM_BOTH}, 4, {{0,0, 1,0,0}, {0,0, 0,1,0}, {0,0,-1,0,0}, {0,0, 0,-1,0}}},
  /* PIPE UG */   {1, 1, {100}, {FM_BOTH}, 1, {{0,0, 1,0,0}}},
  /* PUMP */      {1, 1, {100}, {FM_OUT},  1, {{0,0, 1,0,0}}},
  /* TANK */      {3, 1, {25000}, {FM_BOTH}, 4, {{1,0, 0,-1,0}, {2,1, 1,0,0}, {1,2, 0,1,0}, {0,1, -1,0,0}}},
  /* PUMPJACK */  {3, 1, {100}, {FM_OUT},  1, {{2,1, 1,0,0}}},
  /* BOILER */    {2, 2, {200, 200}, {FM_BOTH, FM_OUT}, 3, {{0,0, 0,-1,0}, {1,1, 0,1,0}, {1,0, 1,0,1}}},
  /* ENGINE */    {3, 1, {200}, {FM_BOTH}, 2, {{0,1, -1,0,0}, {2,1, 1,0,0}}},
  /* REFINERY */  {3, 5, {1000,1000,1000,1000,1000}, {FM_IN,FM_IN,FM_OUT,FM_OUT,FM_OUT}, 5,
                   {{0,0,-1,0,0}, {0,2,-1,0,1}, {2,0,1,0,2}, {2,1,1,0,3}, {2,2,1,0,4}}},
  /* CHEM */      {3, 4, {1000,1000,1000,1000}, {FM_IN,FM_IN,FM_OUT,FM_OUT}, 4,
                   {{0,0,-1,0,0}, {0,2,-1,0,1}, {2,0,1,0,2}, {2,2,1,0,3}}},
  /* ASSEMBLER */ {3, 4, {1000,1000,1000,1000}, {FM_IN,FM_IN,FM_OUT,FM_OUT}, 4,
                   {{0,0,-1,0,0}, {0,2,-1,0,1}, {2,0,1,0,2}, {2,2,1,0,3}}},
};
const FluidDef* fluidDef(EntityKind k) {
  switch (k) {
    case E_PIPE: return &kFluidDefs[0]; case E_PIPE_UG: return &kFluidDefs[1]; case E_OFFSHORE_PUMP: return &kFluidDefs[2];
    case E_TANK: return &kFluidDefs[3]; case E_PUMPJACK: return &kFluidDefs[4]; case E_BOILER: return &kFluidDefs[5];
    case E_STEAM_ENGINE: return &kFluidDefs[6]; case E_REFINERY: return &kFluidDefs[7]; case E_CHEM_PLANT: return &kFluidDefs[8];
    case E_ASSEMBLER: return &kFluidDefs[9];
    default: return nullptr;
  }
}

const std::vector<const Recipe*>& machineRecipes(EntityKind k) {
  static const std::array<std::vector<const Recipe*>, 3> v = [] {
    std::array<std::vector<const Recipe*>, 3> t;
    for (auto& r : recipes()) if (!r.smelting) t[r.cat].push_back(&r);
    return t;
  }();
  return k == E_CHEM_PLANT ? v[RC_CHEM] : k == E_REFINERY ? v[RC_REFINE] : v[RC_ASSEMBLE];
}


// ---------------------------------------------------------------- Phase 8: technology tree
// Packs: {automation (red), logistic (green), chemical (blue)}. A unit costs one of each flagged pack and `sec` seconds in a lab.
static const std::vector<Tech> kTechs = {
  /* 0*/ {"automation", "AUTOMATION", "ASSEMBLING MACHINES AND LONG-HANDED INSERTERS", {1,0,0}, 10, 10, {-1,-1,-1}, {"assembling-machine","long-handed-inserter"}, TB_NONE, 0},
  /* 1*/ {"logistics", "LOGISTICS", "UNDERGROUND BELTS AND SPLITTERS", {1,0,0}, 20, 15, {-1,-1,-1}, {"underground-belt","splitter"}, TB_NONE, 0},
  /* 2*/ {"military", "MILITARY", "GUN TURRETS AND STONE WALLS", {1,0,0}, 10, 15, {-1,-1,-1}, {"gun-turret","stone-wall"}, TB_NONE, 0},
  /* 3*/ {"physical-damage-1", "TURRET DAMAGE 1", "+20% DAMAGE FOR GUN TURRETS AND THE PISTOL", {1,0,0}, 100, 30, {2,-1,-1}, {}, TB_TURRET_DMG, 0.20f},
  /* 4*/ {"logistic-science", "LOGISTIC SCIENCE", "GREEN SCIENCE PACKS", {1,0,0}, 75, 5, {0,-1,-1}, {"logistic-science-pack"}, TB_NONE, 0},
  /* 5*/ {"electronics", "ELECTRONICS", "FAST AND FILTER INSERTERS", {1,1,0}, 40, 15, {4,-1,-1}, {"fast-inserter","filter-inserter"}, TB_NONE, 0},
  /* 6*/ {"electric-mining", "ELECTRIC MINING", "ELECTRIC MINING DRILLS", {1,1,0}, 50, 30, {5,-1,-1}, {"electric-mining-drill"}, TB_NONE, 0},
  /* 7*/ {"fast-belt", "FAST BELTS", "FAST TRANSPORT BELTS", {1,1,0}, 100, 30, {1,4,-1}, {"fast-transport-belt"}, TB_NONE, 0},
  /* 8*/ {"power-distribution", "POWER DISTRIBUTION", "MEDIUM ELECTRIC POLES", {1,1,0}, 120, 30, {5,-1,-1}, {"medium-electric-pole"}, TB_NONE, 0},
  /* 9*/ {"advanced-material", "ADVANCED MATERIALS", "ELECTRIC FURNACES", {1,1,0}, 75, 30, {5,-1,-1}, {"electric-furnace"}, TB_NONE, 0},
  /*10*/ {"solar-energy", "SOLAR ENERGY", "SOLAR PANELS", {1,1,0}, 150, 30, {8,-1,-1}, {"solar-panel"}, TB_NONE, 0},
  /*11*/ {"accumulators", "ACCUMULATORS", "ENERGY STORAGE", {1,1,0}, 150, 30, {10,-1,-1}, {"accumulator"}, TB_NONE, 0},
  /*12*/ {"fluid-handling", "FLUID HANDLING", "STORAGE TANKS AND UNDERGROUND PIPES", {1,1,0}, 50, 15, {4,0,-1}, {"storage-tank","pipe-to-ground"}, TB_NONE, 0},
  /*13*/ {"oil-processing", "OIL PROCESSING", "PUMPJACKS, REFINERIES, CHEMICAL PLANTS AND BASIC OIL", {1,1,0}, 100, 30, {12,-1,-1}, {"pumpjack","oil-refinery","chemical-plant","basic-oil-processing","plastic-bar","sulfur","solid-fuel-from-petroleum-gas"}, TB_NONE, 0},
  /*14*/ {"advanced-electronics", "ADVANCED ELECTRONICS", "ADVANCED CIRCUITS", {1,1,0}, 150, 30, {13,-1,-1}, {"advanced-circuit"}, TB_NONE, 0},
  /*15*/ {"chemical-science", "CHEMICAL SCIENCE", "BLUE SCIENCE PACKS", {1,1,0}, 75, 30, {14,-1,-1}, {"chemical-science-pack"}, TB_NONE, 0},
  /*16*/ {"railway", "RAILWAY", "RAILS, STOPS, LOCOMOTIVES AND WAGONS", {1,1,0}, 75, 30, {1,12,-1}, {"rail","train-stop","locomotive","cargo-wagon"}, TB_NONE, 0},
  /*17*/ {"advanced-oil", "ADVANCED OIL PROCESSING", "CRACKING, LUBRICANT AND SOLID FUEL FROM LIGHT OIL", {1,1,1}, 75, 30, {15,-1,-1}, {"advanced-oil-processing","heavy-oil-cracking","light-oil-cracking","lubricant","solid-fuel-from-light-oil"}, TB_NONE, 0},
  /*18*/ {"logistics-3", "EXPRESS BELTS", "EXPRESS TRANSPORT BELTS", {1,1,1}, 150, 30, {7,17,-1}, {"express-transport-belt"}, TB_NONE, 0},
  /*19*/ {"physical-damage-2", "TURRET DAMAGE 2", "+20% DAMAGE FOR GUN TURRETS AND THE PISTOL", {1,1,0}, 200, 30, {3,4,-1}, {}, TB_TURRET_DMG, 0.20f},
  /*20*/ {"artillery", "ARTILLERY", "ARTILLERY TURRETS AND SHELLS", {1,1,1}, 300, 45, {19,15,16}, {"artillery-turret","artillery-shell"}, TB_NONE, 0},
  /*21*/ {"modules", "MODULES", "SPEED AND EFFICIENCY MODULES", {1,1,0}, 100, 30, {14,-1,-1}, {"speed-module","efficiency-module"}, TB_NONE, 0},
  /*22*/ {"productivity-module", "PRODUCTIVITY MODULES", "PRODUCTIVITY MODULES", {1,1,1}, 50, 30, {21,15,-1}, {"productivity-module"}, TB_NONE, 0},
  /*23*/ {"effect-transmission", "EFFECT TRANSMISSION", "BEACONS SHARE MODULE EFFECTS WITH NEARBY MACHINES", {1,1,1}, 75, 30, {21,15,-1}, {"beacon"}, TB_NONE, 0},
  /*24*/ {"physical-damage-3", "TURRET DAMAGE 3", "+30% DAMAGE FOR GUN TURRETS AND THE PISTOL", {1,1,1}, 300, 30, {19,15,-1}, {}, TB_TURRET_DMG, 0.30f},
  /*25*/ {"production-science", "PRODUCTION SCIENCE", "PURPLE SCIENCE PACKS", {1,1,1}, 100, 30, {9,22,16}, {"production-science-pack"}, TB_NONE, 0},
  /*26*/ {"low-density-structure", "LOW DENSITY STRUCTURE", "LIGHT, STRONG ROCKET HULL PLATING", {1,1,1}, 150, 30, {9,15,-1}, {"low-density-structure"}, TB_NONE, 0},
  /*27*/ {"rocket-fuel", "ROCKET FUEL", "SOLID FUEL AND LIGHT OIL REFINED FOR LAUNCH", {1,1,1}, 300, 30, {17,-1,-1}, {"rocket-fuel"}, TB_NONE, 0},
  /*28*/ {"rocket-control-unit", "ROCKET CONTROL UNIT", "GUIDANCE ELECTRONICS", {1,1,1}, 300, 30, {21,26,-1}, {"rocket-control-unit"}, TB_NONE, 0},
  /*29*/ {"utility-science", "UTILITY SCIENCE", "YELLOW SCIENCE PACKS", {1,1,1}, 100, 30, {28,11,-1}, {"utility-science-pack"}, TB_NONE, 0},
  /*30*/ {"rocket-silo", "ROCKET SILO", "SILO, ROCKET PARTS AND SATELLITE: THE WAY OFF THIS ISLAND", {1,1,1,1,1}, 1000, 60, {25,27,29}, {"rocket-silo","rocket-part","satellite"}, TB_NONE, 0},
};
const std::vector<Tech>& techs() { return kTechs; }
int techUnlockedBy(const Recipe* r) {
  static const std::vector<int> by = [] {
    std::vector<int> v(kRecipes.size(), -1);
    for (int i = 0; i < (int)kTechs.size(); i++)
      for (const char* n : kTechs[i].unlock) if (n) { const Recipe* rr = recipeByName(n); if (rr) v[rr - kRecipes.data()] = i; }
    return v;
  }();
  const long i = r - kRecipes.data();
  return i >= 0 && i < (long)by.size() ? by[i] : -1;
}

}  // namespace ff

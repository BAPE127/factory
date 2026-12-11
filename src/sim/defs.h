// Data-driven definitions: items, recipes, entity kinds.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ff {

enum ItemId : uint8_t {
  I_NONE = 0, I_IRON_ORE, I_COPPER_ORE, I_COAL, I_STONE, I_WOOD,
  I_IRON_PLATE, I_COPPER_PLATE, I_STONE_BRICK, I_IRON_GEAR, I_COPPER_CABLE,
  I_CIRCUIT, I_STEEL_PLATE, I_RED_SCIENCE,
  I_PLASTIC, I_SULFUR, I_SOLID_FUEL, I_ADV_CIRCUIT,
  // placeable building items
  I_ITEM_DRILL, I_ITEM_FURNACE, I_ITEM_BELT, I_ITEM_INSERTER, I_ITEM_CHEST, I_ITEM_ASSEMBLER,
  I_ITEM_FAST_BELT, I_ITEM_EXPRESS_BELT, I_ITEM_UNDERGROUND, I_ITEM_SPLITTER,
  I_ITEM_LONG_INSERTER, I_ITEM_FAST_INSERTER, I_ITEM_FILTER_INSERTER,
  I_ITEM_POLE, I_ITEM_GENERATOR, I_ITEM_SOLAR, I_ITEM_ACCUMULATOR,
  I_ITEM_MEDIUM_POLE, I_ITEM_ELECTRIC_DRILL, I_ITEM_ELECTRIC_FURNACE,
  I_ITEM_PIPE, I_ITEM_PIPE_UG, I_ITEM_OFFSHORE_PUMP, I_ITEM_TANK, I_ITEM_PUMPJACK,
  I_ITEM_BOILER, I_ITEM_ENGINE, I_ITEM_REFINERY, I_ITEM_CHEM_PLANT,
  I_ITEM_RAIL, I_ITEM_TRAIN_STOP, I_ITEM_LOCOMOTIVE, I_ITEM_WAGON,
  I_AMMO, I_ITEM_TURRET, I_ITEM_WALL, I_SHELL, I_ITEM_ARTILLERY,   // Phase 7: ammunition magazine (10 bullets), gun turret, stone wall
  I_GREEN_SCIENCE, I_BLUE_SCIENCE, I_SPEED_MODULE, I_PROD_MODULE, I_EFF_MODULE, I_ITEM_LAB, I_ITEM_BEACON,   // Phase 8: research, modules, beacons
  I_PURPLE_SCIENCE, I_YELLOW_SCIENCE, I_LDS, I_RCU, I_ROCKET_FUEL, I_ROCKET_PART, I_SATELLITE, I_ITEM_SILO,   // Phase 9: advanced science, rocket parts
  I_COUNT
};

struct ItemDef { const char* name; uint16_t stack; uint16_t fuelMJ; };
const ItemDef& itemDef(ItemId id);

struct Stack { ItemId item = I_NONE; uint16_t n = 0; };

// Fluids live in pipes and machine fluid boxes, never as items. Amounts are whole units in recipes and
// milli-units (1/1000 unit) inside the simulation.
enum FluidId : uint8_t { F_NONE = 0, F_WATER, F_CRUDE, F_HEAVY, F_LIGHT, F_PETROLEUM, F_LUBRICANT, F_STEAM, F_COUNT };
struct FluidInfo { const char* name; uint32_t rgb; };
const FluidInfo& fluidInfo(FluidId f);
struct FluidStack { FluidId f = F_NONE; uint16_t n = 0; uint8_t box = 0; };   // box: machine fluid box (inputs 0..1, outputs 2..4)

struct Recipe {
  const char* name;
  float timeSec;               // crafting time at speed 1.0
  Stack in[3];  int nIn;
  Stack out[2]; int nOut;
  bool smelting;               // furnace recipe vs assembler recipe
  uint8_t cat = 0;             // RC_*: which machine runs it (smelting recipes use furnaces)
  FluidStack fin[2] = {}; int nFin = 0;     // fluid inputs  (assembler, chemical plant, refinery)
  FluidStack fout[3] = {}; int nFout = 0;   // fluid outputs (chemical plant, refinery)
};
enum RecipeCat : uint8_t { RC_ASSEMBLE = 0, RC_CHEM = 1, RC_REFINE = 2 };
const std::vector<Recipe>& recipes();
const Recipe* smeltingFor(ItemId input);
const Recipe* recipeByName(const std::string& n);

enum EntityKind : uint8_t {
  E_NONE = 0, E_BURNER_DRILL, E_BELT, E_INSERTER, E_FURNACE, E_ASSEMBLER, E_CHEST,
  E_FAST_BELT, E_EXPRESS_BELT, E_UNDERGROUND, E_SPLITTER,
  E_LONG_INSERTER, E_FAST_INSERTER, E_FILTER_INSERTER,
  E_POLE, E_GENERATOR, E_SOLAR, E_ACCUMULATOR,
  E_MEDIUM_POLE, E_ELECTRIC_DRILL, E_ELECTRIC_FURNACE,
  E_PIPE, E_PIPE_UG, E_OFFSHORE_PUMP, E_TANK, E_PUMPJACK, E_BOILER, E_STEAM_ENGINE, E_REFINERY, E_CHEM_PLANT,
  E_RAIL, E_TRAIN_STOP, E_LOCOMOTIVE, E_CARGO_WAGON,   // locomotive / wagon are not tile entities: they are cars of a Train
  E_GUN_TURRET, E_WALL, E_NEST, E_ARTILLERY,                         // Phase 7: defences and the enemy spawner (world generation only)
  E_LAB, E_BEACON,                                                   // Phase 8: research lab, module beacon
  E_SILO,                                                            // Phase 9: rocket silo (5x5)
  E_COUNT
};

enum PowerRole : uint8_t { PW_NONE = 0, PW_CONSUMER, PW_GENERATOR, PW_SOLAR, PW_ACCUMULATOR, PW_POLE, PW_STEAM };

// One row per entity kind: everything that differs between kinds and is not behaviour code.
struct Proto {
  const char* label;        // display name (upper case for the bitmap font)
  ItemId item;              // building item consumed by placement / refunded by deconstruction
  uint8_t w, h;             // footprint in tiles; entity (x,y) is its top-left tile, machines do not rotate their shape
  uint8_t nInv;             // inventory slots
  uint8_t beltSpeed;        // belts: sub-tile units per tick (basic 2.5, fast 5, express 7.5 tiles/s); 0 = not a belt
  uint8_t swingHalf;        // inserters: ticks per half swing; 0 = not an inserter
  uint8_t reach;            // inserters: tiles to the pickup / drop tile
  PowerRole power;
  float drawKW;             // consumers: draw while working; generators: max output; solar: average output
  float wireReach;          // poles: max wire length in tiles
  float supplyHalf;         // poles: supply area is the square within this many tiles of the pole centre
  bool belt;                // carries items in lanes (belts, undergrounds, splitter halves)
};
extern const Proto kProtos[];
inline const Proto& proto(EntityKind k) { return kProtos[k]; }

inline bool isFurnace(EntityKind k) { return k == E_FURNACE || k == E_ELECTRIC_FURNACE; }   // slots: 0 in, 1 out, 2 fuel
inline bool isDrill(EntityKind k) { return k == E_BURNER_DRILL || k == E_ELECTRIC_DRILL; }
inline bool isBelt(EntityKind k) { return proto(k).belt; }
inline int beltSpeed(EntityKind k) { return proto(k).beltSpeed ? proto(k).beltSpeed : 8; }
struct Footprint { int w, h; };
inline Footprint footprint(EntityKind k) { return {proto(k).w, proto(k).h}; }
// Machines that run a recipe from their item inventory (slots 0..2 in, 3..4 out) and fluid boxes.
inline bool isCrafter(EntityKind k) { return k == E_ASSEMBLER || k == E_CHEM_PLANT || k == E_REFINERY; }
inline bool isRail(EntityKind k) { return k == E_RAIL || k == E_TRAIN_STOP; }
// Phase 7: structure health, and pollution emitted per minute while working.
inline float maxHp(EntityKind k) { return k == E_WALL ? 350.f : k == E_GUN_TURRET ? 400.f : k == E_NEST ? 300.f : k == E_ARTILLERY ? 500.f : isRail(k) ? 1e9f : (k == E_BELT || k == E_PIPE || k == E_POLE || k == E_FAST_BELT || k == E_EXPRESS_BELT) ? 60.f : 200.f; }
inline float pollutionPerMin(EntityKind k) {
  switch (k) {
    case E_BURNER_DRILL: return 12; case E_FURNACE: return 2; case E_ELECTRIC_DRILL: return 10; case E_ELECTRIC_FURNACE: return 1;
    case E_BOILER: return 30; case E_GENERATOR: return 20; case E_ASSEMBLER: return 4; case E_REFINERY: return 6; case E_CHEM_PLANT: return 4;
    case E_PUMPJACK: return 10; default: return 0;
  }
}
// ---- Phase 9: rocket silo
constexpr int ROCKET_PARTS_NEEDED = 100;        // parts that make one rocket
constexpr int LAUNCH_COUNTDOWN_TICKS = 600;     // 10 s with the doors opening
constexpr int LAUNCH_ASCENT_TICKS = 900;        // 15 s of climb
// ---- Phase 8: research, modules, beacons
// Lab slots: 0 automation (red), 1 logistic (green), 2 chemical (blue), 3 production (purple), 4 utility (yellow) packs, then two module slots. Beacons: two module slots.
constexpr int NUM_PACKS = 5;
inline int packIndex(ItemId it) { return it == I_RED_SCIENCE ? 0 : it == I_GREEN_SCIENCE ? 1 : it == I_BLUE_SCIENCE ? 2 : it == I_PURPLE_SCIENCE ? 3 : it == I_YELLOW_SCIENCE ? 4 : -1; }
inline ItemId packItem(int i) { static const ItemId v[NUM_PACKS] = {I_RED_SCIENCE, I_GREEN_SCIENCE, I_BLUE_SCIENCE, I_PURPLE_SCIENCE, I_YELLOW_SCIENCE}; return v[i]; }
inline bool isModule(ItemId it) { return it == I_SPEED_MODULE || it == I_PROD_MODULE || it == I_EFF_MODULE; }
inline int moduleBase(EntityKind k) { return k == E_ASSEMBLER || k == E_CHEM_PLANT ? 5 : k == E_LAB ? NUM_PACKS : k == E_BEACON ? 0 : -1; }   // first module slot, -1 = no module slots
constexpr int MODULE_SLOTS = 2;
struct ModuleEffect { float speed, prod, energy; };   // fractions: +0.2 = +20 %
inline ModuleEffect moduleEffect(ItemId it) {
  switch (it) { case I_SPEED_MODULE: return {0.20f, 0, 0.50f}; case I_PROD_MODULE: return {-0.05f, 0.04f, 0.40f}; case I_EFF_MODULE: return {0, 0, -0.30f}; default: return {0, 0, 0}; }
}
constexpr float BEACON_TRANSMIT = 0.5f;   // a beacon passes on half of the speed / energy effect of its modules
constexpr int BEACON_RANGE = 3;           // tiles beyond the beacon's edge (9x9 supply area)

enum TechBonus : uint8_t { TB_NONE = 0, TB_TURRET_DMG };   // permanent bonus granted on completion
struct Tech {
  const char* id; const char* name; const char* desc;
  uint8_t packs[NUM_PACKS];    // 1 if each unit needs one pack of that colour (see packItem)
  uint16_t units; float sec;   // units to research, seconds per unit in one lab at speed 1
  int8_t pre[3];               // prerequisite tech indices (always lower than this tech's own index), -1 = none
  const char* unlock[8];       // recipes unlocked by name (nullptr terminated)
  uint8_t bonus; float bonusV;
};
const std::vector<Tech>& techs();
int techUnlockedBy(const Recipe* r);   // index of the tech that unlocks this recipe, -1 = available from the start

inline bool isCar(EntityKind k) { return k == E_LOCOMOTIVE || k == E_CARGO_WAGON; }
inline bool isInserter(EntityKind k) { return proto(k).swingHalf != 0; }
// ticks per half swing (full pick-and-drop cycle = 2x): basic 1.2 s, long 0.93 s, fast/filter 0.47 s
inline int inserterHalf(EntityKind k) { return proto(k).swingHalf; }
inline int inserterReach(EntityKind k) { return proto(k).reach; }   // tiles to the pickup / drop tile
inline ItemId itemForEntity(EntityKind k) { return proto(k).item; } // building item consumed/refunded by placement

// ---- fluid boxes. Ports are given for a machine facing east and rotate with its direction.
// Footprints of fluid machines are square, so a port is (inner tile, outward vector) in an n x n frame.
struct FluidPort { int8_t lx, ly, ox, oy; uint8_t box; };
enum FluidMode : uint8_t { FM_IN = 1, FM_OUT = 2, FM_BOTH = 3 };
struct FluidDef { uint8_t n; uint8_t nBox; uint16_t capU[5]; uint8_t mode[5]; uint8_t nPorts; FluidPort ports[8]; };
const FluidDef* fluidDef(EntityKind k);      // nullptr for non-fluid entities
const std::vector<const Recipe*>& machineRecipes(EntityKind k);   // recipes a machine kind can be set to

}  // namespace ff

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
  // placeable building items
  I_ITEM_DRILL, I_ITEM_FURNACE, I_ITEM_BELT, I_ITEM_INSERTER, I_ITEM_CHEST, I_ITEM_ASSEMBLER,
  I_ITEM_FAST_BELT, I_ITEM_EXPRESS_BELT, I_ITEM_UNDERGROUND, I_ITEM_SPLITTER,
  I_ITEM_LONG_INSERTER, I_ITEM_FAST_INSERTER, I_ITEM_FILTER_INSERTER,
  I_ITEM_POLE, I_ITEM_GENERATOR, I_ITEM_SOLAR, I_ITEM_ACCUMULATOR,
  I_ITEM_MEDIUM_POLE, I_ITEM_ELECTRIC_DRILL, I_ITEM_ELECTRIC_FURNACE,
  I_COUNT
};

struct ItemDef { const char* name; uint16_t stack; uint16_t fuelMJ; };
const ItemDef& itemDef(ItemId id);

struct Stack { ItemId item = I_NONE; uint16_t n = 0; };

struct Recipe {
  const char* name;
  float timeSec;               // crafting time at speed 1.0
  Stack in[3];  int nIn;
  Stack out[2]; int nOut;
  bool smelting;               // furnace recipe vs assembler recipe
};
const std::vector<Recipe>& recipes();
const Recipe* smeltingFor(ItemId input);
const Recipe* recipeByName(const std::string& n);

enum EntityKind : uint8_t {
  E_NONE = 0, E_BURNER_DRILL, E_BELT, E_INSERTER, E_FURNACE, E_ASSEMBLER, E_CHEST,
  E_FAST_BELT, E_EXPRESS_BELT, E_UNDERGROUND, E_SPLITTER,
  E_LONG_INSERTER, E_FAST_INSERTER, E_FILTER_INSERTER,
  E_POLE, E_GENERATOR, E_SOLAR, E_ACCUMULATOR,
  E_MEDIUM_POLE, E_ELECTRIC_DRILL, E_ELECTRIC_FURNACE,
  E_COUNT
};

enum PowerRole : uint8_t { PW_NONE = 0, PW_CONSUMER, PW_GENERATOR, PW_SOLAR, PW_ACCUMULATOR, PW_POLE };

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
inline bool isInserter(EntityKind k) { return proto(k).swingHalf != 0; }
// ticks per half swing (full pick-and-drop cycle = 2x): basic 1.2 s, long 0.93 s, fast/filter 0.47 s
inline int inserterHalf(EntityKind k) { return proto(k).swingHalf; }
inline int inserterReach(EntityKind k) { return proto(k).reach; }   // tiles to the pickup / drop tile
inline ItemId itemForEntity(EntityKind k) { return proto(k).item; } // building item consumed/refunded by placement

}  // namespace ff

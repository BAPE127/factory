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
  E_COUNT
};

// every kind that carries items in lanes (belts, undergrounds, splitter halves)
inline bool isBelt(EntityKind k) { return k == E_BELT || k == E_FAST_BELT || k == E_EXPRESS_BELT || k == E_UNDERGROUND || k == E_SPLITTER; }
// sub-tile units per tick: basic 2.5, fast 5, express 7.5 tiles/s
inline int beltSpeed(EntityKind k) { return k == E_FAST_BELT ? 16 : k == E_EXPRESS_BELT ? 24 : 8; }
// Footprint in tiles; the entity's (x,y) is its top-left tile. Machines do not change shape when rotated.
struct Footprint { int w, h; };
inline Footprint footprint(EntityKind k) {
  switch (k) { case E_BURNER_DRILL: case E_FURNACE: return {2, 2}; case E_ASSEMBLER: return {3, 3}; default: return {1, 1}; }
}
inline bool isInserter(EntityKind k) { return k == E_INSERTER || k == E_LONG_INSERTER || k == E_FAST_INSERTER || k == E_FILTER_INSERTER; }
// ticks per half swing (full pick-and-drop cycle = 2x): basic 1.2 s, long 0.93 s, fast/filter 0.47 s
inline int inserterHalf(EntityKind k) { return k == E_LONG_INSERTER ? 28 : (k == E_FAST_INSERTER || k == E_FILTER_INSERTER) ? 14 : 36; }
inline int inserterReach(EntityKind k) { return k == E_LONG_INSERTER ? 2 : 1; }   // tiles to the pickup / drop tile
ItemId itemForEntity(EntityKind k);   // building item consumed/refunded by placement

}  // namespace ff

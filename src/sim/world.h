// Deterministic fixed-tick factory simulation. No rendering/SDL dependencies.
// Every item physically exists in a belt slot, machine inventory, or chest.
#pragma once
#include "sim/defs.h"
#include "sim/player.h"
#include <cstdint>
#include <vector>

namespace ff {

constexpr int TICKS_PER_SEC = 60;
enum Dir : uint8_t { D_E = 0, D_S = 1, D_W = 2, D_N = 3 };
inline int dx(Dir d) { return d == D_E ? 1 : d == D_W ? -1 : 0; }
inline int dy(Dir d) { return d == D_S ? 1 : d == D_N ? -1 : 0; }

constexpr int BELT_LEN = 256;        // sub-tile units along a belt tile
constexpr int BELT_SPACING = 64;     // min gap between items -> 4 items/tile
constexpr int BELT_SPEED = 8;        // units/tick => 1.875 tiles/s (basic belt)
constexpr int BELT_MAX = 4;

struct BeltItem { ItemId item = I_NONE; int16_t pos = 0; };

struct Entity {
  EntityKind kind = E_NONE;
  Dir dir = D_E;
  int16_t x = 0, y = 0;
  bool alive = false;
  // Belt: items ordered by pos descending (front first).
  BeltItem belt[BELT_MAX]; uint8_t beltN = 0;
  // Machines / chests
  Stack inv[8]; int nInv = 0;           // chest/machine input+output storage
  const Recipe* recipe = nullptr;       // furnace/assembler
  float progress = 0;                   // seconds of crafting progress
  float fuelMJ = 0;                     // burner fuel energy buffer
  float mineProgress = 0;
  uint64_t produced = 0;                // lifetime output count (statistics)
  // Inserter: hand state
  ItemId hand = I_NONE; uint8_t swing = 0; uint8_t ret = 0;  // ret: return-swing ticks left
  bool working = false;                 // for status / animation
};

enum Ground : uint8_t { G_GRASS = 0, G_DARK_GRASS, G_DIRT, G_SAND, G_WATER, G_ROCK, G_COUNT };
enum Deco : uint8_t { DECO_NONE = 0, DECO_TREE_A, DECO_TREE_B, DECO_TREE_C, DECO_BUSH, DECO_BOULDER, DECO_FLOWERS };

struct Tile { uint8_t ground = 0; uint8_t deco = 0; ItemId ore = I_NONE; uint32_t oreAmount = 0; int32_t ent = -1; };

class World {
 public:
  World(int w, int h, uint64_t seed);
  int width() const { return w_; }
  int height() const { return h_; }
  uint64_t tick() const { return tick_; }
  Tile& tile(int x, int y) { return tiles_[y * w_ + x]; }
  const Tile& tile(int x, int y) const { return tiles_[y * w_ + x]; }
  bool inBounds(int x, int y) const { return x >= 0 && y >= 0 && x < w_ && y < h_; }

  int place(EntityKind k, int x, int y, Dir d);      // returns entity id or -1
  bool remove(int x, int y);
  Entity* entityAt(int x, int y);
  const Entity* entityAt(int x, int y) const { if (!inBounds(x, y)) return nullptr; int id = tile(x, y).ent; return id < 0 ? nullptr : &ents_[id]; }
  const std::vector<Entity>& entities() const { return ents_; }
  std::vector<Entity>& entities() { return ents_; }

  // ---- engineer (player) ----
  Player player;
  PlayerInput input;                                  // set by the front end before each step()
  enum PlaceStatus { PLACE_OK, PLACE_OUT_OF_REACH, PLACE_BLOCKED, PLACE_NO_ITEM, PLACE_NEEDS_ORE, PLACE_BY_PLAYER };
  PlaceStatus placeStatus(EntityKind k, int x, int y) const;
  bool playerPlace(EntityKind k, int x, int y, Dir d);   // consumes the building item from the inventory
  bool playerRemove(int x, int y);                       // deconstruct: item + contents back to the inventory
  bool playerInteract(int x, int y);                     // insert fuel/ore, cycle recipe, loot chest
  bool blockedForPlayer(int tx, int ty) const;
  bool boxBlocked(float cx, float cy) const;
  void setPlayerPos(float x, float y) { player.x = x; player.y = y; }

  void generate();                                    // procedural terrain, decorations, ore patches
  void step();                                        // advance exactly one tick
  void run(uint64_t ticks) { for (uint64_t i = 0; i < ticks; i++) step(); }

  // Inventory helpers
  static int insertInto(Entity& e, ItemId it, int n);
  static int count(const Entity& e, ItemId it);
  static int takeFrom(Entity& e, ItemId it, int n);

  uint64_t checksum() const;                          // determinism / regression
  // Statistics: total items produced per item id.
  uint64_t produced[I_COUNT] = {};

 private:
  void stepPlayer();
  void stepBelts();
  void rebuildBeltOrder();
  void stepDrills();
  void stepMachines();
  void stepInserters();
  bool beltAccept(Entity& b, ItemId it, int16_t pos);
  bool machineAccepts(const Entity& e, ItemId it) const;
  ItemId machineTakeOutput(Entity& e);
  int w_, h_; uint64_t tick_ = 0, seed_;
  std::vector<Tile> tiles_;
  std::vector<Entity> ents_;
  std::vector<int> freeList_;
  std::vector<int> beltOrder_; bool beltDirty_ = true;
};

}  // namespace ff

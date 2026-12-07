// Deterministic fixed-tick factory simulation. No rendering/SDL dependencies.
// Every item physically exists in a belt slot, machine inventory, or chest.
#pragma once
#include "sim/defs.h"
#include "sim/player.h"
#include <cstdint>
#include <utility>
#include <vector>

namespace ff {

constexpr int TICKS_PER_SEC = 60;
enum Dir : uint8_t { D_E = 0, D_S = 1, D_W = 2, D_N = 3 };
inline int dx(Dir d) { return d == D_E ? 1 : d == D_W ? -1 : 0; }
inline int dy(Dir d) { return d == D_S ? 1 : d == D_N ? -1 : 0; }

constexpr int BELT_LEN = 192;        // sub-tile units along a belt tile (chosen so 8/16/24 and the spacing divide evenly)
constexpr int BELT_SPACING = 48;     // min gap between items -> 4 items/tile/lane
constexpr int BELT_SPEED = 8;        // units/tick => 2.5 tiles/s basic (fast 5, express 7.5); see beltSpeed(kind)
constexpr int BELT_MAX = 4;          // items per lane per tile
constexpr int UG_MAX_DIST = 5;       // exit at most 5 tiles after the entrance (4 tiles of gap)
constexpr int BELT_SIDELOAD_POS = BELT_LEN / 2;  // where side-loaded / inserted items land

struct BeltItem { ItemId item = I_NONE; int16_t pos = 0; };

// Why a machine is (not) working; refreshed every tick for the inspector and bottleneck analysis.
enum MachineStatus : uint8_t { MS_IDLE = 0, MS_WORKING, MS_NO_INPUT, MS_OUTPUT_FULL, MS_NO_FUEL, MS_NO_RECIPE, MS_NO_ORE, MS_NO_POWER, MS_LOW_POWER };
const char* statusName(MachineStatus s);

struct Entity {
  EntityKind kind = E_NONE;
  Dir dir = D_E;
  int16_t x = 0, y = 0;
  bool alive = false;
  // Belt: two lanes (0 = left of travel, 1 = right), each ordered by pos descending (front first).
  BeltItem belt[2][BELT_MAX]; uint8_t beltN[2] = {0, 0};
  // Underground: ug 0 = entrance, 1 = exit. Splitter: sp 0 = anchor half, 1 = the half to its right.
  // link = paired underground piece / splitter partner (entity id, -1 if none; recomputed on any change).
  // Power (see World::stepPower): net = electric network index (-1 none); sat = this tick's satisfaction 0..1;
  // demandKJ = energy the entity asked for this tick (rebuilt from scratch every tick); pacc = fractional-speed
  // accumulator for inserters; charge = accumulator stored energy (kJ).
  int16_t net = -1; float sat = 0, demandKJ = 0, pacc = 0, charge = 0;
  uint8_t mineIdx = 0;                   // drill: next footprint tile to mine from
  ItemId filter = I_NONE;                // filter inserter: the only item it moves (none = idle)
  uint8_t ug = 0, sp = 0, rr[2] = {0, 0}; int32_t link = -1;
  int beltCount() const { return beltN[0] + beltN[1]; }
  // Machines / chests
  Stack inv[8]; int nInv = 0;           // chest/machine input+output storage
  const Recipe* recipe = nullptr;       // furnace/assembler
  float progress = 0;                   // seconds of crafting progress
  float fuelMJ = 0;                     // burner fuel energy buffer
  float mineProgress = 0;
  uint64_t produced = 0;                // lifetime output count (statistics)
  // Inserter: hand state
  ItemId hand = I_NONE; uint8_t swing = 0; uint8_t ret = 0;  // ret: return-swing ticks left
  MachineStatus status = MS_IDLE;
  bool working = false;                 // for status / animation
};

// Shape of a belt tile, derived from its neighbours (shared by simulation and renderer).
// A belt with no belt feeding it from behind but one feeding it from a side is a curve.
struct BeltGeo { bool curve = false; bool flip = false; int rot = 0; int feeder = -1; /* side index of curve feeder */ };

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

  // place(): (x,y) is the TOP-LEFT tile of the footprint. Returns entity id or -1.
  int place(EntityKind k, int x, int y, Dir d);
  // Player-facing calls take the CURSOR tile; 3x3 machines centre on it, 2x2 take it as top-left.
  static void anchorFor(EntityKind k, int cx, int cy, int& ax, int& ay) { Footprint f = footprint(k); ax = cx - (f.w - 1) / 2; ay = cy - (f.h - 1) / 2; }
  // The tile a drill drops its ore on (just outside the footprint; rotates with the drill).
  static void drillOutput(const Entity& e, int& ox, int& oy);
  bool remove(int x, int y);                          // any covered tile removes the whole entity
  Entity* entityAt(int x, int y);
  const Entity* entityAt(int x, int y) const { if (!inBounds(x, y)) return nullptr; int id = tile(x, y).ent; return id < 0 ? nullptr : &ents_[id]; }
  const std::vector<Entity>& entities() const { return ents_; }
  std::vector<Entity>& entities() { return ents_; }

  // ---- engineer (player) ----
  Player player;
  PlayerInput input;                                  // set by the front end before each step()
  enum PlaceStatus { PLACE_OK, PLACE_OUT_OF_REACH, PLACE_BLOCKED, PLACE_NO_ITEM, PLACE_NEEDS_ORE, PLACE_BY_PLAYER };
  PlaceStatus placeStatus(EntityKind k, int x, int y, Dir d = D_E) const;
  bool playerPlace(EntityKind k, int x, int y, Dir d);   // consumes the building item from the inventory
  bool playerRemove(int x, int y);                       // deconstruct: item + contents back to the inventory
  bool playerInteract(int x, int y);                     // insert fuel/ore, cycle recipe, loot chest
  bool blockedForPlayer(int tx, int ty) const;
  bool boxBlocked(float cx, float cy) const;
  void setPlayerPos(float x, float y) { player.x = x; player.y = y; }

  BeltGeo beltGeometry(const Entity& b) const;
  // Tile of the splitter's second half relative to the anchor at (x,y) facing d.
  static void splitterPartner(int x, int y, Dir d, int& px, int& py) { px = x + dx((Dir)((d + 1) & 3)); py = y + dy((Dir)((d + 1) & 3)); }
  int linkOf(const Entity& e) { if (beltDirty_) rebuildBeltOrder(); return e.link; }
  // Lane an inserter/drill facing `fromDir` at belt `b` drops onto (far lane; parallel -> right lane).
  static int dropLane(const Entity& b, Dir fromDir);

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
  // Statistics: total items consumed (recipe inputs and burned fuel) per item id.
  uint64_t consumed[I_COUNT] = {};
  double energyGeneratedKJ = 0;   // total electrical energy produced by generators (fuel burned follows this)

  // ---- electricity ----
  struct NetInfo { std::vector<int> members; float demandKW = 0, supplyKW = 0, satisfaction = 0, storedMJ = 0, capacityMJ = 0; int poles = 0; };
  const NetInfo* netOf(const Entity& e) const { return e.net >= 0 && e.net < (int)nets_.size() ? &nets_[e.net] : nullptr; }
  const std::vector<std::pair<int, int>>& wires() const { return wires_; }   // pole-id pairs joined by a wire
  // TEST ONLY: treats every consumer as fully powered. The game never calls this; the demo runs on a real grid.
  void testOnlyFreePower(bool on) { testFreePower_ = on; }

 private:
  void stepPlayer();
  void stepPower();
  void rebuildPower();
  void stepBelts();
  void rebuildBeltOrder();
  int ugScan(const Entity& e, int sign) const;
  void stepDrills();
  void stepMachines();
  void stepInserters();
  bool beltAccept(Entity& b, int lane, ItemId it, int16_t pos);
  bool beltRoom(const Entity& b, int lane, int pos) const;
  bool machineAccepts(const Entity& e, ItemId it) const;
  int w_, h_; uint64_t tick_ = 0, seed_;
  std::vector<Tile> tiles_;
  std::vector<Entity> ents_;
  std::vector<int> freeList_;
  std::vector<int> beltOrder_; bool beltDirty_ = true;
  std::vector<std::pair<int, int>> wires_;
  std::vector<NetInfo> nets_; bool powerDirty_ = true, testFreePower_ = false;
};

}  // namespace ff

// Deterministic fixed-tick factory simulation. No rendering/SDL dependencies.
// Every item physically exists in a belt slot, machine inventory, or chest.
#pragma once
#include "sim/defs.h"
#include "sim/player.h"
#include <cstdint>
#include <deque>
#include <unordered_map>
#include <utility>
#include <string>
#include <memory>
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
  float hp = 0;                          // structure health (set on placement; destroyed at 0)
  uint8_t mineIdx = 0;                   // drill: next footprint tile to mine from
  uint8_t station = 1;                   // train stop: station number 1..8 (trains visit stations in number order)
  ItemId filter = I_NONE;                // filter inserter: the only item it moves (none = idle)
  uint8_t ug = 0, sp = 0, rr[2] = {0, 0}; int32_t link = -1;
  // Fluids (see world_fluid.cpp): up to 5 fluid boxes; fl = milli-units held, ft = FluidId held (F_NONE when empty).
  // facc = fractional-rate remainder (pumps), pumped = milli-units pumped since the last 1% of yield was lost,
  // gen = steam engine: energy it could deliver this tick (kJ).
  int32_t fl[5] = {0, 0, 0, 0, 0}; uint8_t ft[5] = {0, 0, 0, 0, 0}; int32_t facc = 0; uint32_t pumped = 0; float gen = 0;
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
  float modSpeed = 0, modProd = 0, modEnergy = 1, prodAcc = 0;   // Phase 8: effect of own + beacon modules (speed bonus, productivity bonus, energy multiplier), productivity remainder
  uint8_t siloState = 0; bool siloSat = false; uint32_t siloTimer = 0;   // Phase 9 rocket silo: 0 idle, 1 countdown, 2 ascent; carries a satellite; ticks into the state
  bool working = false;                 // for status / animation
};

// Shape of a belt tile, derived from its neighbours (shared by simulation and renderer).
// A belt with no belt feeding it from behind but one feeding it from a side is a curve.
// ---- Phase 7: enemies, pollution, military (see world_combat.cpp)
struct Enemy {
  float x = 0, y = 0, hp = 0;
  uint8_t type = 0;      // 0 small crawler, 1 medium crawler
  uint8_t state = 0;     // 0 idle at the nest, 1 attacking a structure, 2 chasing the engineer
  uint8_t anim = 0; float ang = 0;   // ang: heading in radians (0 = east)
  int home = -1;         // entity id of the nest it came from
  int target = -1;       // entity id of the structure it is sent to
  uint16_t cd = 0;
};
struct Shot { float x0, y0, x1, y1; uint64_t tick; uint8_t kind; };   // tracer for the renderer: 0 turret, 1 engineer
constexpr int POL_CHUNK = 16;

struct BeltGeo { bool curve = false; bool flip = false; int rot = 0; int feeder = -1; /* side index of curve feeder */ };

// ---- trains (see world_train.cpp). Rails are 1x1 tile entities that join every adjacent rail; a train is a rigid chain of
// 2-tile-long cars that follows the rail graph. A TrainStep is one tile of the path: entered while heading `hin`, left
// heading `hout` (255 = dead end). Straight steps are 1 tile long, a 90 degree turn inside one tile is a 0.785-tile arc.
struct TrainStep { int16_t x, y; uint8_t hin, hout; };
enum TrainMode : uint8_t { TM_MANUAL = 0, TM_TIME, TM_FULL, TM_EMPTY, TM_IDLE, TM_COUNT };   // what a train at a station waits for
enum TrainState : uint8_t { TS_STOPPED = 0, TS_RUNNING, TS_DOCKED, TS_BLOCKED, TS_NO_PATH, TS_NO_FUEL };
const char* trainModeName(uint8_t m);
const char* trainStateName(uint8_t s);
struct Train {
  int id = 0;
  std::vector<Entity> cars;             // [0] leads; E_LOCOMOTIVE or E_CARGO_WAGON (inventory + fuel live in the Entity)
  std::vector<TrainStep> trail;         // trail[0] = tile of the head point, older tiles behind it
  float headOff = 0;                    // tiles travelled inside trail[0]
  float speed = 0;                      // tiles per tick, always >= 0 along the heading
  uint8_t mode = TM_MANUAL, state = TS_STOPPED;
  int target = 0, lastStation = 0;      // station number being driven to / last one reached
  int dwell = 0, idle = 0, retry = 0; uint32_t cargoSig = 0;
};
struct CarPose { float x = 0, y = 0, ang = 0; };   // tile units; ang in radians, 0 = east, clockwise on screen

enum Ground : uint8_t { G_GRASS = 0, G_DARK_GRASS, G_DIRT, G_SAND, G_WATER, G_ROCK, G_COUNT };
enum Deco : uint8_t { DECO_NONE = 0, DECO_TREE_A, DECO_TREE_B, DECO_TREE_C, DECO_BUSH, DECO_BOULDER, DECO_FLOWERS };

struct Tile { uint8_t ground = 0; uint8_t deco = 0; ItemId ore = I_NONE; uint32_t oreAmount = 0; int32_t ent = -1; uint16_t oil = 0; /* crude-oil spot yield in percent (0 = none) */ };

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
  enum PlaceStatus { PLACE_OK, PLACE_OUT_OF_REACH, PLACE_BLOCKED, PLACE_NO_ITEM, PLACE_NEEDS_ORE, PLACE_BY_PLAYER, PLACE_NEEDS_OIL, PLACE_NEEDS_WATER, PLACE_NEEDS_TRACK };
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

  // ---- save / load (world_save.cpp): a complete, checksummed snapshot; load leaves the world untouched on any error
  std::vector<uint8_t> saveBytes() const;
  bool loadBytes(const uint8_t* data, size_t size, std::string* err = nullptr);
  uint64_t checksum() const;                          // determinism / regression
  // Statistics: total items produced per item id.
  uint64_t produced[I_COUNT] = {};
  // Statistics: total items consumed (recipe inputs and burned fuel) per item id.
  uint64_t consumed[I_COUNT] = {};
  double energyGeneratedKJ = 0;   // total electrical energy produced by generators (fuel burned follows this)

  // ---- trains ----
  const std::vector<Train>& trains() const { return trains_; }
  std::vector<Train>& trains() { return trains_; }
  bool railAt(int x, int y) const { const Entity* e = entityAt(x, y); return e && isRail(e->kind); }
  uint8_t railMask(int x, int y) const;                   // bit d set if the tile toward Dir d is also a rail
  CarPose carPose(const Train& t, int car) const;
  // nearest car whose body covers tile (x,y); null if none. Optionally reports its train / car index.
  Entity* carAt(int x, int y, int* trainIdx = nullptr, int* carIdx = nullptr);
  const Entity* carAt(int x, int y, int* trainIdx = nullptr, int* carIdx = nullptr) const { return const_cast<World*>(this)->carAt(x, y, trainIdx, carIdx); }
  bool trainOnTile(int x, int y) const { return inBounds(x, y) && trainOcc_.size() == tiles_.size() && trainOcc_[y * w_ + x] >= 0; }
  int placeCar(EntityKind k, int x, int y, Dir d);        // locomotive: on a rail, head at the tile centre; wagon: couples to the nearest train's tail. -1 if refused
  void setTrainMode(Train& t, uint8_t mode);
  uint64_t trainOverlaps = 0;                              // times two trains covered the same tile (should stay 0; tested)
  double trainFuelMJ = 0, trainTiles = 0;                  // lifetime stats

  // ---- enemies / pollution / military ----
  bool enemiesOn = true;                                   // world generation places nests only when set (call before generate())
  const std::vector<Enemy>& enemies() const { return enemies_; }
  const std::vector<Shot>& shots() const { return shots_; }
  int polCols() const { return (w_ + POL_CHUNK - 1) / POL_CHUNK; }
  float pollutionAt(int x, int y) const { const int i = (y / POL_CHUNK) * polCols() + x / POL_CHUNK; return i >= 0 && i < (int)pol_.size() ? pol_[i] : 0.f; }
  void addPollution(int x, int y, float v);                // also a test hook
  float pollutionTotal() const { float s = 0; for (float v : pol_) s += v; return s; }
  Enemy& spawnEnemy(float x, float y, int type, int home);  // test hook / nests
  float evolution = 0;                                     // 0..1: share of medium crawlers
  double pollutionMade = 0;
  uint64_t kills = 0, structuresLost = 0, nestsDestroyed = 0;
  bool damageStructure(int id, float dmg);                 // false once it is destroyed (and removed)

  // ---- Phase 9: rocket silo, launch, victory (see world_rocket.cpp)
  bool won = false; uint64_t winTick = 0;                  // a satellite reached orbit
  int rocketsLaunched = 0, satellitesLaunched = 0;
  bool startLaunch(int x, int y);                          // silo at the tile: needs 100 parts, starts the countdown (a loaded satellite goes along)
  // ---- Phase 8: research, modules, beacons (see world_research.cpp)
  bool researchOn = false;                                 // false: every recipe is available (tests, demo scenes). The real game turns it on.
  int curTech = -1; float techProgress = 0;                // research in progress, units done so far
  bool techDone(int i) const { return i >= 0 && i < (int)techDone_.size() && techDone_[i]; }
  bool techAvailable(int i) const;                         // not done, every prerequisite done
  // Profiling: the same tick as step(), adding each phase's wall time (ns) to ns[0..n). Only the benchmark uses it.
  static const char* const* stepPhaseNames(int& n);
  void stepTimed(uint64_t* ns);
  bool startResearch(int i);                               // false if locked / already done
  bool recipeUnlocked(const Recipe* r) const { if (!researchOn) return true; int t = techUnlockedBy(r); return t < 0 || techDone(t); }
  bool playerCraft(const Recipe& r);                       // enqueues a hand craft if the recipe is unlocked
  bool playerFitModule(int x, int y);                      // moves a module from the inventory into the machine / beacon at the tile
  void unlockAll();                                        // test / demo hook: everything researched
  void completeTech(int i);
  int techsDone() const { int n = 0; for (bool b : techDone_) n += b; return n; }
  float turretDamageMul() const { return 1.0f + turretBonus_; }
  float techProgressOf(int i) const { return i == curTech ? techProgress : i >= 0 && i < (int)techSaved_.size() ? techSaved_[i] : 0.f; }   // progress is kept per tech when you switch
  int lastTechDone = -1; uint64_t lastTechTick = 0;        // for the completion banner
  uint64_t unitsResearched = 0;
  // Effective speed / energy of a machine after its own modules and nearby beacons (valid after stepModules).
  bool acceptsItem(const Entity& e, ItemId it) const { return machineAccepts(e, it); }   // would an inserter be allowed to drop it in?
  float effectiveSpeed(const Entity& e) const { return std::max(0.2f, 1.0f + e.modSpeed); }

  // ---- fluids ----
  struct PortPos { int ix, iy, ox, oy; uint8_t box; };   // inner tile (inside the footprint) and the outside tile it faces
  std::vector<int> fcap_;                                 // scratch: per-link box capacities for the current tick
  struct FluidLink { int a, ba, b, bb; };                 // two fluid boxes that exchange fluid
  int portsOf(const Entity& e, PortPos* out) const;       // world-space ports of a fluid entity (rotated by its direction)
  int fluidCap(const Entity& e, int box) const;           // capacity in milli-units right now (0 = box closed / unused)
  FluidId fluidFilter(const Entity& e, int box) const;    // fluid the box is restricted to (F_NONE = any)
  uint8_t pipeMask(const Entity& e) const;                // pipe / underground: bit i set if connected toward Dir i
  const std::vector<FluidLink>& fluidLinks() { if (fluidDirty_) rebuildFluids(); return flinks_; }
  void setRecipe(Entity& e, const Recipe* r);             // sets a machine recipe; fluid in its boxes is discarded
  uint64_t fluidProduced[F_COUNT] = {};                   // milli-units made by pumps, pumpjacks, boilers, refineries, plants
  uint64_t fluidConsumed[F_COUNT] = {};                   // milli-units used by boilers, engines, refineries, plants

  // ---- electricity ----
  struct NetInfo { std::vector<int> members; float demandKW = 0, supplyKW = 0, satisfaction = 0, storedMJ = 0, capacityMJ = 0; int poles = 0; };
  const NetInfo* netOf(const Entity& e) const { return e.net >= 0 && e.net < (int)nets_.size() ? &nets_[e.net] : nullptr; }
  const std::vector<std::pair<int, int>>& wires() const { return wires_; }   // pole-id pairs joined by a wire
  // TEST ONLY: treats every consumer as fully powered. The game never calls this; the demo runs on a real grid.
  void testOnlyFreePower(bool on) { testFreePower_ = on; }

 private:
  void io(void* ar);          // shared save / load walker (world_save.cpp)
  void afterLoad();
  void stepSilos();
  void stepLabs();
  void stepModules();
  std::vector<bool> techDone_; std::vector<float> techSaved_; float turretBonus_ = 0; bool stepModulesNow_ = false; int nLabs_ = 0, nBeacons_ = 0, nSilos_ = 0;
  void stepCombat();
  void stepPollution();
  void stepNests();
  void stepEnemies();
  void stepTurrets();
  void stepEngineerGun();
  int nearestEnemy(float x, float y, float r) const;
  void killEnemy(int i);
  void stepPlayer();
  void stepTrains();
  bool planCar(EntityKind k, int x, int y, Dir d, Train* out, int* joinIdx) const;
  int trainExit(int x, int y, int hin, int target) const;
  const std::vector<int16_t>& stationField(int station) const;
  void extendTail(Train& t, float need, bool& ok) const;
  void rebuildTrainOcc();
  void reverseTrain(Train& t) const;
  void trimTrail(Train& t) const;
  bool leaveCondition(const Train& t) const;
  int nextStation(int after) const;
  void advanceHead(Train& t, float ds);
  Entity* targetAt(int x, int y);                         // building at a tile, or a docked train car standing on that rail
  void rebuildFluids();
  void stepFluidMachines();   // pumps, pumpjacks, boilers
  void stepFluidFlow();       // pipes, tanks and ports equalise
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
  std::vector<Train> trains_; std::vector<int16_t> trainOcc_; int nextTrainId_ = 1;
  struct StationField { uint32_t version = 0; std::vector<int16_t> d; };
  mutable std::unordered_map<int, StationField> fields_; uint32_t railVersion_ = 1;
  std::vector<FluidLink> flinks_; std::vector<uint8_t> fdeg_; std::vector<int32_t> fdelta_; bool fluidDirty_ = true;
  std::vector<Enemy> enemies_; std::vector<Shot> shots_; std::vector<float> pol_, polAbsorb_; std::vector<int> turretIds_, nestIds_; bool combatDirty_ = true;
  std::vector<NetInfo> nets_; bool powerDirty_ = true, testFreePower_ = false;
};

}  // namespace ff

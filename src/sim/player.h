// The engineer: position, movement state, inventory, manual mining and hand-crafting.
// Part of the deterministic simulation: the only external input is PlayerInput each tick.
#pragma once
#include "sim/defs.h"
#include <vector>

namespace ff {

constexpr float PLAYER_HALF = 0.22f;        // collision half-size in tiles
constexpr float PLAYER_SPEED_TPS = 8.9f;    // tiles per second (walking)
constexpr float PLAYER_RUN_FACTOR = 1.45f;  // running multiplier
constexpr float BUILD_REACH = 10.0f;        // tiles
constexpr float MINE_REACH = 3.2f;          // tiles

struct Inventory {
  static constexpr int SLOTS = 80;
  Stack s[SLOTS];
  int add(ItemId it, int n);                // returns amount actually added
  int remove(ItemId it, int n);             // returns amount actually removed
  int count(ItemId it) const;
  bool canFit(ItemId it, int n) const;
  bool canFit(const std::vector<Stack>& items) const;
  int usedSlots() const;
};

struct PlayerInput {
  float mx = 0, my = 0;                     // movement, -1..1
  bool run = false;                         // hold to run (1.45x speed)
  bool mine = false;                        // hold to mine target tile
  int mineX = 0, mineY = 0;
};

enum PlayerMsg : uint8_t {
  M_NONE = 0, M_OUT_OF_REACH, M_BLOCKED, M_NO_ITEM, M_NEEDS_ORE, M_BY_PLAYER, M_INV_FULL, M_NOTHING_HERE,
  M_MINED, M_CRAFT_NO_INGREDIENTS, M_QUEUE_FULL, M_NEEDS_TRACK, M_TRAIN_TAIL, M_DIED, M_LOCKED, M_NO_MODULE, M_MODULE_FITTED, M_SILO_PARTS, M_SILO_BUSY, M_LAUNCH
};

struct CraftJob { const Recipe* r = nullptr; float t = 0; };

struct Player {
  float x = 0, y = 0;                       // feet position, tile units
  float vx = 0, vy = 0;
  float facing = 0;                         // radians, 0 = east, +pi/2 = south
  float walkPhase = 0;
  bool moving = false;
  float health = 250, maxHealth = 250;
  float deathX = 0, deathY = 0; uint64_t deathTick = 0;   // where and when the engineer last died (renderer draws the collapse)
  int bullets = 0; int gunCd = 0; uint64_t hurtTick = 0; int deaths = 0; int invuln = 0;   // Phase 7: rounds left in the loaded magazine, fire cooldown, last damage, deaths
  Inventory inv;
  // manual mining
  bool mining = false;                      // true while actively mining a valid target
  int mineX = 0, mineY = 0; float mineProgress = 0, mineNeed = 1;
  // hand crafting
  static constexpr int QUEUE_MAX = 8;
  CraftJob queue[QUEUE_MAX]; int queueN = 0;
  // last action feedback for the UI
  PlayerMsg msg = M_NONE; uint64_t msgTick = 0;
  uint64_t tilesWalkedMilli = 0;

  void giveStarterKit(bool rich);
  bool canCraft(const Recipe& r) const;
  bool enqueueCraft(const Recipe& r);       // consumes ingredients immediately
};

// Recipes the engineer can craft by hand (everything that is not furnace smelting).
const std::vector<const Recipe*>& handRecipes();

}  // namespace ff

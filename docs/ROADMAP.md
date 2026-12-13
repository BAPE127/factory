# Factory Frontier — Roadmap & Honest Status

Legend: [x] done and tested · [~] written, NOT yet compiled/tested · [ ] not started

## Environment findings (2026-12-07)
- Dev container: x86_64 Ubuntu 24.04, gcc 13.3, CMake 3.28, 4 cores. **No TrimUI hardware available** —
  nothing has been run on a Smart Pro S. No claim of device compatibility is made.
- SDL2 dev packages and `g++-aarch64-linux-gnu` are available via apt but installs were blocked by a
  transient tooling error; install must be retried before the SDL front end can be compiled.
- Hardware assumptions to verify on a real device: aarch64, SDL2 present via PortMaster runtime,
  KMSDRM/fbdev (no X11), Mali-G57 GLES drivers. Software renderer is the baseline.

## Architecture
- `src/sim/` pure C++17 deterministic fixed-tick (60 Hz) simulation. No SDL. Headless-testable.
- `src/game/` SDL2 front end: fixed-step accumulator, rendering, input. Sim never depends on frame rate.
- `tests/` headless regression tests incl. determinism checksum.
- `portmaster/` launch script + metadata (see below).
- Planned data-driven defs: items/recipes live in `sim/defs.cpp` now; migrate to data files once
  entity count grows.

## Phase 1 — Platform foundation
- [x] CMake build, sim library + tests build on x86_64
- [~] SDL2 front end (window, software-renderer fallback, gamepad + keyboard)
- [~] PortMaster launch script skeleton
- [ ] aarch64 cross build, run on device, controller mapping verification
## Phase 2 — World & player
- [x] Procedural island terrain, decorations, ore patches (fixed 160x160 map)
- [x] Player entity (sim/player.*, sim/world_player.cpp): acceleration + per-axis collision (water, trees, boulders, buildings; belts walkable),
      80-slot inventory, manual mining (ore/trees/boulders, reach 3.2), hand-crafting queue (9 recipes), build/deconstruct/interact with reach (10) +
      inventory rules, placement status reasons. Deterministic; covered by tests (movement, collision, mining, crafting, build/remove/interact, determinism).
- [x] Camera: follow with look-ahead toward the cursor, free camera (L3), 3 zoom levels, smoothing. Cursor is bound to the engineer (offset, clamped to reach).
- [x] UI: hotbar with counts, inventory grid, crafting menu + queue, toasts, floating pick-up text, ghost labels, health bar, reach ring, mining laser/progress.
- [x] Minimap. [x] Full-screen map (M / L1+R1: resources, nests, belts, buildings, trains, crawlers, pollution overlay, cursor readout, A = free camera there).
- [x] Run (Shift / full left-stick deflection, x1.45 speed, in the sim + tested). [x] Camera: boundary clamp/centring, zoom easing, hit/death shake.
- [x] Player animation (renderer-side transforms of the walk sprites): idle bob, run lean + dust, mining jitter, hurt tint, respawn flicker, death collapse + respawn ring.
- [ ] Chunk streaming (map stays a fixed 160x160). No sprint stamina. Animations are transforms of existing sprites, not new drawn frames.
- NOT verified on hardware: gamepad run (full stick) and the L1+R1 map chord.
- Verified: unit tests, screenshots, and a driven real session (synthetic keyboard via xdotool under Xvfb: walk, place, craft, free camera, zoom).
- NOT verified: gamepad input on real hardware (event handling written against SDL GameController API, untested with a physical pad);
  actions (place/craft/interact) are applied between sim ticks, so a future replay/multiplayer layer must log them as inputs.
- Health exists; enemies damage the engineer since Phase 7. Hand-crafting has no intermediate-product auto-crafting.
## Phase 3 — Factory engine
- [x] Burner drills, belts (4 items/tile, spacing, handoff), inserters (swing timing), stone furnaces
      (fuel), assemblers, chests, depletion — covered by tests/test_main.cpp
- [x] S1 belts step downstream-first (order independent, exact throughput, tested)
- [x] S2 two-lane belts (4 items/lane/tile), 3 tiers (basic/fast/express), curves keep lanes, side-load onto the
      nearest lane, inserters/drills drop on the far lane (parallel droppers use the right lane). Express recipe
      is simplified (no lubricant until fluids). Belt speeds are 2.5/5/7.5 tiles/s, not Factorio's numbers.
- [x] S3 underground belts (pair by placement order, max 5 tiles apart, items hidden under the hood, a belt
      between pieces is unaffected) and splitters (two linked 1x1 halves placed/removed atomically, per-lane
      alternating output, a blocked output sends everything to the other). Tunnel transit is instant (no travel
      time between entrance and exit); a third piece placed between a pair breaks that pair. Hotbar is now 10 slots.
- [ ] S0 prototype table, S4 inserter variants, S5 multi-tile footprints, S6 status/stats/benchmark
## Phase 4 — Electricity
- [x] P0 prototype table
- [x] P1 power core: small electric poles (wire reach 7.5, 5x5 supply area, any footprint tile counts), networks from wire
      reach, solid-fuel generator (900 kW), per-tick demand/satisfaction (rebuilt from scratch each tick), inserters
      (13-46 kW) and assemblers (75 kW) now need power and run at the grid's satisfaction. Fuel burn follows energy
      delivered (tested); an idle grid burns nothing. Wires drawn as a minimum spanning forest.
      Bootstrap path (decision: no burner inserter): hand-craft a generator and poles, fuel it by hand. Tested.
      Simplifications: one combined generator replaces boiler + steam engine until Phase 5 (it is kept as the "compact generator"); idle machines draw 0
      (Factorio has a small idle drain); power state uses floats (fine on one platform; fixed-point if cross-platform
      replays are ever needed). `testOnlyFreePower()` exists for legacy sim tests; the game never calls it.
- [x] P2 solar panel (3x3, 42 kW flat average - NO day/night cycle yet) and accumulator (2x2, 5 MJ, 300 kW limit):
      charge from surplus (generators burn extra fuel to charge them), discharge on deficit, both rate- and
      capacity-limited, tested. Accumulator recipe is simplified (circuits instead of batteries) until fluids/chemistry.
- [x] P3 electric mining drill (3x3, 90 kW, 0.5 ore/s, drops on the middle of its front edge), electric furnace (3x3,
      180 kW, speed 2, takes no fuel - an inserter will not push coal into it), medium pole (wire 9, 7x7 area; wire
      to a small pole is min(7.5, 9) = 7.5 as in Factorio). Medium pole recipe omits iron sticks.
- [x] P4 render/benchmark/packaging: wires (minimum spanning forest), pole supply-area preview on the ghost, inspector shows
      grid demand/supply/satisfaction/stored energy, new placeholder art for every power building.
      Benchmark with a real grid (2000 belts, 200 powered inserters, 6 generators; `ff_bench`, x86 host, -O2):
      ~38.5-39k ticks/s (about 650x real time), checksum stable. The pre-power numbers (67k -> 43k, see S6) came from
      a bench without power, so they are not directly comparable and the bench no longer builds against old revisions.
      Still NOT measured on the TrimUI's A523.
## Phase 5 — Fluids and oil
- [x] F0 fluid engine (`src/sim/world_fluid.cpp`): every fluid entity has up to 5 integer fluid boxes (milli-units, one fluid
      type each). Boxes link where two ports face each other (pipes connect to a machine only at its real ports; ports rotate
      with the machine). Per tick, 8 relaxation passes move fluid across each link toward equal FILL FRACTION, scaled by link
      count so a box can never be overdrawn/overfilled; boxes accept only their own fluid so mixed networks block instead of
      mixing. Conservation is tested every tick (pump -> pipes -> tank drift == 0). Pipe, underground pipe (pairs under
      anything, max 10 tiles), storage tank (25,000), offshore pump (needs water directly behind it, 1,200/s).
- [x] F1 steam power: boiler (2x2, 1.8 MW of fuel -> 60 steam/s from 6 water/s, back-pressure stops the burn) and steam engine
      (3x3, 900 kW from 30 steam/s; 1 steam = 30 kJ). Engines only draw steam for energy actually delivered. Tested:
      steam made / water used / fuel burned / energy generated all reconcile. The combined "COMPACT GENERATOR" from Phase 4
      stays as the early-game option.
- [x] F2 oil: crude-oil spots in worldgen (fields of 4-6 spots, 100-300 % yield; one guaranteed 26-34 tiles from spawn),
      pumpjack (3x3, 90 kW, 10 units/s at 100 %, needs an oil spot under its middle tile, loses 1 % yield per 3,000 units
      pumped down to 20 %), oil refinery (3x3, 420 kW; basic oil processing 100 crude -> 45 petroleum, advanced oil
      processing 100 crude + 50 water -> 25 heavy + 45 light + 55 petroleum, 5 s), chemical plant (3x3, 210 kW; plastic,
      sulfur, lubricant, solid fuel x2, heavy/light cracking) and fluid ports on the assembler (lubricant -> express belt).
      Plastic, sulfur, solid fuel (12 MJ) and advanced circuit are new items. A (interact) cycles a machine's recipes;
      changing a recipe discards the fluid inside the machine. A recipe's ports open/close with it.
- [x] F3 game: pipe/machine art drawn in a rotating native frame (no new textures except the oil spot), fluid colours + fill
      level in pipes, tanks and port collars, inspector shows each fluid box, oil spot tooltip, placement messages
      (NEEDS OIL SPOT / SHORE: WATER BEHIND), hotbar now 29 entries over 3 pages, demo oil site 30 tiles north-east of spawn
      (3 pumpjacks -> refinery -> chemical plant making plastic, powered by pump -> boiler -> 2 engines).
- Benchmarks (x86 host, -O2, `ff_bench`): factory scenario ~32-33k ticks/s (was ~38.5k before Phase 5, about 15 % slower; the cause
  was NOT profiled - the larger `Entity` struct and the per-tick fluid loops are the suspects). Fluid worst case (1,190 pipes + tanks, fluid moving on all 1,219 links
  every tick): ~4.1k ticks/s = 69x real time. NOT measured on the device; the 8 passes per tick are the first thing to
  cut (or to skip settled links) if the A523 is too slow.
- **Honest simplifications / gaps**
  - The flow solver is NOT Factorio's: long pipes fill slowly (80 pipes ~30 s for the first 2,000 units; undergrounds
    shortcut that), throughput numbers differ, and no temperatures (steam is always 165 C, no 500 C turbines).
  - Fluid machine footprints are square and smaller than the real ones (refinery 3x3 not 5x5, engine 3x3 not 3x5, chemical
    plant 3x3); machine ports are one fixed layout per machine kind (inputs west, outputs east when facing east).
  - Recipes list at most 3 item ingredients: pumpjack, refinery, chemical plant, accumulator and pipes-for-boiler recipes
    drop an ingredient (documented in `defs.cpp`). No sulfuric acid, batteries, coal liquefaction, rocket fuel, barrels,
    pumps/valves, fluid wagons, or flamethrower. Advanced oil is gated by research since Phase 8 (the `advanced-oil` tech); it is ungated only when `researchOn` is false.
  - Oil yield depletion rate is simplified. Water is infinite. Pipes block walking (belts do not).
  - Fluids are lost on deconstruct and when a machine's recipe changes (no refund, no barrels). The production panel shows items
    only; fluid totals (`fluidProduced` / `fluidConsumed`) exist in the sim and are tested but are not displayed yet.
  - Boiler water ports sit on diagonal corners (north of the back tile, south of the front tile), so boilers need a jog pipe
    to chain water in a straight column. The demo terraforms its oil site (flat grass, pond, three oil spots).
  - A tank nearly empty gives too little pressure to start a 100-unit recipe (levels equalise by fill fraction).
  - Not run on the device. Fluid state is not saved (saves are a later phase).
## Phase 6 — Trains (done 2026-12-08, sim and art tested on the host only)
- [x] Rail graph on tiles (`E_RAIL`, `E_TRAIN_STOP`); 90 degree curves, junctions (Y / T / cross) drawn and routed. Trains pick the
      branch that leads to their target station (BFS distance field, cached per rail change).
- [x] `Train` = locomotive + up to 9 cars, a rigid chain following a trail of tiles (2 tiles per car). Speed 12 tiles/s, acceleration
      4 tiles/s^2, braking 8 tiles/s^2, stops exactly on the stop tile (tested). Fuel: coal etc. burned at 0.6 MW while moving.
- [x] Schedule: stops are numbered 1-8 (A on a stop cycles the number); a train visits stations in number order and loops.
      Modes (A on the locomotive cycles them): MANUAL, WAIT 5 S, WAIT UNTIL FULL, WAIT UNTIL EMPTY, WAIT UNTIL IDLE (no cargo change for 2 s).
- [x] Loading: inserters reach docked cars (wagon = 8-slot chest, locomotive = fuel slots). Wagon contents can be looted with A.
- [x] Placement: the locomotive needs a rail with 3.5 tiles of track behind it; a wagon joins the tail of the nearest stopped train
      (within 12 tiles). The tail car can be taken back (items refunded); the rest of the train cannot. Rail under a train cannot be removed.
- [x] Dead ends reverse the train; a blocked or unreachable path shows a warning lamp (amber = blocked / no path, red = no fuel).
- [x] Art: ballast + sleeper + steel rail tiles (16 neighbour masks incl. arcs), 64x32 locomotive and wagon sprites rotated onto the rail pose,
      station sign with number, headlight glow, train inspector, hotbar pages 3-4 (rails on page 3, stop / locomotive / wagon on page 4), demo rail loop with a loading and an unloading station
      south-east of the spawn (about x 88-118, y 88-100).
- Honest limits: no signals (two trains can deadlock head-on; they stop short of each other rather than overlap), 90 degree
  turns only, parallel tracks need a one tile gap, stations are visited in number order only (no per-train schedules), only the
  tail car can be removed, no fluid wagons, the player does not collide with trains (and is not run over), simplified recipes,
  trains are not saved. Not run on the device.

## Model detail pass (2026-12-08)
- Burner drill, stone furnace, assembler, generator, accumulator, solar panel and chest are now drawn at native resolution (32 px per tile:
  64 px for 2x2 machines, 96 px for 3x3). The 3x3 electric drill and electric furnace are NOT: they reuse the 64 px 2x2 art tinted and
  upscaled 1.5x (uneven pixels, not screenshotted yet) with a shared detail toolkit (contact shadow, brushed-metal panels, bolts, vents, hazard
  stripes, gauges, pipes) instead of 32 px art scaled up. Fluid machines (Phase 5) were already native-resolution. Inserters, belts,
  poles and items are unchanged.

## Phase 7 — Military (PARTIAL, 2026-12-08, host-tested only)
Scope (from the original spec, "Phase 7: Military"): alien nests, pollution, enemy AI, waves, turrets, artillery, artillery trains, vehicles.
Done: nests, pollution, a simple enemy AI, pollution-triggered attack groups (not escalating timed waves), gun turrets, walls, and a fixed artillery turret.
NOT done: artillery wagons / artillery trains, vehicles (no drivable car), timed waves.
Robotics (the spec's Phase 6) was skipped in favour of trains, as requested, and is still to do.
- [x] Pollution: 16x16-tile chunks. Working burner drills / furnaces / boilers / generators / electric drills / pumpjacks / assemblers /
      refineries / chemical plants emit per minute (`pollutionPerMin`); every second a chunk leaks 2 % to each neighbour and land absorbs
      (forest 0.004/s per tree tile, grass 0.0007, bare 0.0002, water 0.0003). Minimap tints polluted chunks; the inspector shows the chunk value.
- [x] Nests (`E_NEST`, 2x2, 300 hp; clusters of 2-4 placed by world generation, every nest at least 50 tiles from the spawn; the demo removes any nest inside its oil-site area) absorb up to
      6 pollution/s from their chunk and spend it on crawlers (4 each; medium crawlers cost 20). Nests cannot be deconstructed, only destroyed.
- [x] Crawlers: small (15 hp, 4.2 tiles/s, 7 dmg) and medium (75 hp, 3.6 tiles/s, 16 dmg, appears as `evolution` grows with pollution absorbed
      and time). Five idle crawlers form a group and walk to the nearest polluting building; they chew through anything in the way,
      (untested:) divert to turrets within 5 tiles, chase the engineer within 7 tiles, and retarget the nearest building when theirs dies.
- [x] Military: gun turret (2x2, 400 hp, 18 range, 5 dmg x 10 shots/s, magazines of 10 bullets, accepts ammo from inserters or A), stone wall
      (350 hp, solid), firearm magazine (4 iron plates). The engineer auto-fires a pistol (4 shots/s, 5 dmg, range 11) while ammo is in the bag.
- [x] Artillery turret (3x3, 500 hp, 60 tile range, one 160-damage shell per 3 s with 3.5 tile splash of 150 on crawlers, shells loaded with A or by inserter, up to 10).
      It shells the nearest nest in range first, then the nearest crawler. Shells: 2 steel + 4 iron plate + 2 coal.
- [x] Health: structures have hp and a bar when damaged. The engineer has 250 hp, regenerates after 10 s without damage, and on death
      respawns at the map centre with 3 s of invulnerability (the bag is kept).
- [x] Art/UI: nest, two crawler types with walk frames, turret with rotating twin barrels and muzzle flash, connected walls, tracers,
      hurt flash, hotbar page 4 (turret, wall), `--skirmish` debug scene (nest + raiding party + turret post next to the demo base).
- Honest limits: enemies walk straight (no pathfinding; they slide along water and chew obstacles, so a lake can leave them stuck), no
  expansion parties, no flamethrower / grenades / armour (turret damage upgrades arrived with Phase 8 research), structures are not repaired,
  no sound, no friendly fire, pollution does not harm trees, enemies ignore trains and rails. Balance numbers are untuned guesses (measured on the host: 20 permanently fuelled burner drills near the spawn of the default 1337 map were first raided after about 8 minutes
  by the nearest nest, ~50 tiles away; on an open test strip it took ~4 minutes; medium crawlers need about 40 minutes of sustained heavy
  pollution; the `--demo` base never attracts a raid within an hour; `--stats` prints the totals). Absorption is very sensitive: halving
  it moved the 20-drill raid from minutes to nearly two hours.
  Not run on the device. Combat state is not saved.

## Phase 8 — Advanced technology (PARTIAL, 2026-12-08, host-tested only)
Spec Phase 8 lists: circuit networks, modules, beacons, nuclear power, advanced research, advanced military. The basic research tree (spec section 19)
did not exist yet, so it is built first as the foundation for "advanced research".
- [x] Research (`sim/world_research.cpp`, tech table in `defs.cpp`): 25 technologies with prerequisites (always lower index, tested), three science packs
      (automation red, logistic green, chemical blue), research lab (3x3, 60 kW, A loads packs by hand or inserters feed it, speed/productivity modules apply).
      A unit costs one pack of each required colour and `sec` seconds in a lab; exact completion time is tested (10 units x 10 s = 100.6 s with inserter feed).
      Gating is by recipe: techs unlock recipes (`techUnlockedBy`), which gates hand crafting, assembler/chem recipe cycling and, through crafting, every building.
      `World::researchOn` is false by default (all tests and the `--demo` scene have everything); a real new game turns it on.
- [x] Tech tree screen (G; X from the craft menu on a pad): graph by depth, link lines, state colours, details (cost, prerequisites, unlocks), A starts. HUD progress box + completion banner.
- [x] Modules: speed (+20 % speed, +50 % energy), productivity (+4 % output, -5 % speed, +40 % energy), efficiency (-30 % energy). 2 slots in assemblers, chemical plants, labs.
      Modules go in by hand (A on the machine, F, or X on a pad), or by inserter. Productivity adds a free batch when the bonus accumulates to 1 (items only, not fluids).
- [x] Beacons (3x3, 480 kW, 2 module slots): transmit 50 % of the speed / energy effect of speed and efficiency modules to machines overlapping the 9x9 area; productivity modules refused.
      Effects stack additively, no diminishing returns; a beacon with no power transmits nothing; its draw stays 480 kW whatever its modules.
      Quirk: inserters may drop modules into assemblers / labs / beacons (Factorio does not allow that).
      Switching research keeps each tech's progress, but a lab's unit in flight is abandoned (its packs stay spent).
- [x] Advanced military (partial): three turret-damage techs (+20 %, +20 %, +30 % for gun turrets and the pistol), artillery gated behind a research chain.
- [ ] NOT done: circuit networks (wires, combinators, conditional inserters), nuclear power, refinery modules, electric-furnace modules, tech queue, infinite techs,
      science pack durability / lab-to-lab pack passing, more bonuses (mining productivity, inserter stack size, ...). Research state is not saved (saves are Phase 10).
- Verified: unit tests (tech table sanity, gating, prerequisites, unpowered lab, inserter-fed timing, module/beacon maths, range, determinism), screenshots.
  NOT verified: on hardware; gamepad bindings (X in craft menu = research, X in world = fit module) are untested on a real pad.
- Game balance is unplaytested: pack costs, unit counts and times are Factorio-like guesses, and no start-to-finish run of the tree was played.
## Phase 9 — Endgame (done 2026-12-11 for the spec's five bullets, host-tested only)
- [x] Advanced science: production (purple) and utility (yellow) packs. Labs now have five pack slots (red, green, blue, purple, yellow) then two module slots.
      Six new techs: production-science, low-density-structure, rocket-fuel, rocket-control-unit, utility-science and rocket-silo (the last needs all five pack colours,
      1000 units x 60 s). The tree is now 31 techs / 10 columns. Tested: no research deadlock (the tech unlocking each pack's recipe is an ancestor of every tech that uses the pack).
- [x] Rocket manufacturing: low-density structure, rocket control unit (advanced circuit + speed module), rocket fuel (solid fuel + light oil, assembler fluid port),
      rocket part (assembler only, 10 + 10 + 10 per part, not hand-craftable), satellite, rocket silo item. Tested: every building item and pack is reachable from raw resources.
      Recipes are simplified to at most 3 ingredients (no processing units, flying robot frames, radars, concrete or engine units).
- [x] Rocket silo (`E_SILO`, 5x5, `sim/world_rocket.cpp`): holds up to 100 rocket parts and a satellite. Parts and satellite come in by inserter or by hand (A on the silo).
      A on a loaded silo starts the launch: parts and satellite are consumed, 10 s countdown (doors open, engines light), 15 s ascent, then the rocket is gone.
      Needs power during the sequence (4 MW; no power = the sequence holds, tested; a brown-out slows it in proportion to satisfaction). A rocket without a satellite launches but does not win.
- [x] Launch sequence: silo art with sliding doors, rocket sprite, accelerating climb with smoke trail and engine flame; countdown / liftoff banner (and a no-power warning).
- [x] Victory system: the first satellite launch sets `World::won` and opens a victory screen (time, techs, rockets, items made, structures, kills, losses, deaths).
      A / B closes it and play continues. Debug flags: `--launch` (start the demo silo), `--won` (show the victory screen).
- NOT done / limits: removing a silo mid-launch loses the rocket (parts are consumed when the launch starts); nothing is saved (a win is not remembered); no "rocket in flight" camera / cinematic; satellites give no further reward; the 100-part rocket and the
  recipe costs are Factorio-like guesses and the full production chain has never been played end to end, only checked by tests; the demo silo is pre-loaded.
## Phase 10 — Polish and optimisation (done 2026-12-11 where listed; PARTIAL overall; host-tested only)
- [x] Save/load: `sim/world_save.cpp`. One symmetric walker writes and reads every sim field (format v1: header, body, world-checksum trailer, whole-file FNV-1a hash).
      A damaged or truncated file is refused and leaves the running world untouched. Tests: round trip on a rich world (labs, silo mid-launch, train, enemies, research), re-save is byte-identical,
      the loaded world evolves identically for 3600 more ticks, every corruption/truncation is refused. File ~0.36 MB for the demo base.
- [x] Front end: title screen (Continue / New Game / Demo World / Volume / Quit) over a slowly panning map; pause menu on Esc / Start (Resume / Save / Load / Volume / Quit to Title / Quit Game).
      Autosave every 5 min and on quit/quit-to-title to `autosave.ffs`; the pause-menu save is `save.ffs`; Continue loads the newer, falling back to the other if it is damaged. Writes are temp file + fsync + rename.
      The demo world never saves. Save dir = `$FF_SAVE_DIR` (the launcher sets it to `conf/`), else SDL's pref path. Settings (`settings.cfg`): volume. The launcher no longer passes `--demo`.
      Verified by driving the real binary with synthetic keys under xvfb: New Game -> walk -> Save -> Quit, relaunch -> Continue loads the same checksum.
- [x] Sound and music: `src/audio/synth.*` (no SDL, no sample files). 18 effects (UI, build/remove/refuse, mining, pick-up, craft, shots, hurt, death, kills, structure loss, research jingle, countdown beeps, rocket roar,
      victory fanfare, save), wind + a machinery hum that follows how many machines run, and a generative pad/arpeggio over a four-chord loop that turns darker and faster when crawlers are near.
      Triggered by diffing the world between frames (`game/audio_dev.*`). Host tests: every effect is audible, bounded and ends; mixes are bounded; volume scales and 0 is exactly silent; output is
      deterministic and independent of the callback block size. With `SDL_AUDIODRIVER=dummy` the real game rendered ~9 s of non-silent audio. **No human has listened to any of it**; levels and taste are unverified.
- [x] Extended testing: `ff_soak [seeds] [gameHours]` = seeded fuzz (random place/remove/interact/craft/research/module/teleport/enemy spawns, tile<->footprint invariants, finiteness, save->load round trip)
      and a soak of the demo base (plain and with a raiding party) for N game hours, twice, same checksum required. Last run: 300 seeds x 400 ops, 3 game hours x 2 configs, all passed;
      a deliberately broken invariant is caught.
- [x] Performance: `ff_bench` now breaks a tick down per phase on the full demo base (~6.6 us/tick, ~150k ticks/s on the build host; fluid flow is about half). Fluid relaxation now looks capacities up once per tick and
      stops when a pass moves nothing and clears nothing, a true fixed point (soak and fluid-bench checksums unchanged). Worst-case 1200-pipe network ~6.7k ticks/s on the host. These are host numbers; **no frame-rate or CPU measurement exists for the device**.
- [~] Art / animation / UI: title logo, menus, and everything from earlier phases. No new sprite work this phase; no settings beyond volume; no controller-remap or key-help screen.
- Animations: nothing new this phase (the Phase 2 player animations and earlier machine animations are unchanged).
- Not done / limits: the PortMaster exit hotkey (gptokeyb) kills the process without the on-quit autosave, so leaving that way can lose up to 5 minutes of play; no chunk streaming (fixed 160x160 map); no per-slot save management (one manual slot + autosave); New Game starts immediately (no confirm, the next autosave replaces `autosave.ffs`);
  the autosave blocks for one fsync (unmeasured on an SD card); audio device failure is silent (game runs without sound); Start now opens the pause menu on gamepads (it used to quit).
## Phase 11 — Final packaging (release candidate 1.0.0-rc1, 2026-12-13; NOT verified on a device)
- [x] Release binary: `tools/build_arm_zig.sh` (-O2, stripped, static libc++, glibc <= 2.27 symbols). Version string `FF_VERSION` (`src/game/version.h`) is in the log and on the title screen.
- [x] PortMaster package: `tools/package_portmaster.sh` -> `dist/factoryfrontier.zip`; `tools/verify_package.sh` statically checks the zip (layout, port.json, launcher syntax and exec bit, aarch64 ELF, stripped,
      max glibc symbol, launcher starts the real game). Metadata and README text rewritten (no longer "early development slice").
- [x] Controls: the launcher no longer starts gptokeyb (its default mappings would inject keyboard events for the same buttons the game already reads natively, and its exit behaviour could not be confirmed
      from documentation). The game handles **Select+Start** itself: autosave, then quit, from any screen. Untested with a real pad (no gamepad is available here).
- [x] Install docs: `docs/INSTALL.md`, top-level `README.md`, port README.
- [x] Long-duration (host): `ff_soak 200 24` = 24 game hours x 2 scenes x 2 runs, identical checksums, invariants hold; real binary run for 6.3 min under xvfb with a 1-minute autosave setting: 5 periodic autosaves (ticks 3600, 7200, 10800, 14401, 18001) plus one on quit, clean exit, RSS flat (168.6 -> 169.5 MB; that is host RSS with Mesa software GL, not a device number).
- [ ] **Test on actual hardware: NOT DONE and not possible from this environment.** `docs/DEVICE_QA.md` is the checklist (launch, display, every button, audio, save/power-cycle, FPS, long run, endgame).
      Controls, audio output, save behaviour on the device's storage and real frame rate are all unverified.
- The window is a fixed 1280x720 with no scaling or fullscreen request (assumes a 1280x720 panel). With no gptokeyb, a frozen game cannot be quit with Select+Start (handled in the game's event loop); the chord itself has never been run, even with synthetic input.
- Known risks for the first device run: SDL2/GL driver differences (software renderer fallback exists), the 0.93 full-stick run threshold, audio device refusing 44100 Hz stereo S16 (the game then runs silent),
  autosave fsync stalls on slow SD cards, glibc/SDL2 on the firmware being older than assumed.
- Still open from earlier phases: robotics, circuit networks, nuclear power, train signals, fluid tankers, artillery wagons, vehicles, timed waves, chunk streaming.

## Known limitations / bugs
- Belts: no in-place tier upgrade (remove and rebuild); lane-drop rules for inserters are our own, not Factorio's.
- Stone furnaces and burner drills burn fuel (no power); the electric drill and electric furnace (Phase 4) do not.
- Inserters ignore stack-size bonuses. Multi-tile machines (2x2 / 3x3) are supported since Phase 3; fluid machines are square and
  smaller than Factorio's (see Phase 5).
- The hand-craft menu used to run off the bottom of the screen (every recipe after about the 17th was unreachable on screen);
  it now scrolls (fixed in Phase 5).

## Cross build (aarch64) — verified 2026-12-07 on x86_64 host
`cmake -S . -B build-arm -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64.cmake -DFF_ARM64_SYSROOT=<sysroot>/usr -DCMAKE_PREFIX_PATH=<sysroot>/usr`
- Result: `factoryfrontier` and `ff_tests` link as ELF aarch64, NEEDED = libSDL2-2.0.so.0, libstdc++, libgcc_s, libc.
- Sysroot = Ubuntu 24.04 arm64 packages (libsdl2-dev + deps) extracted with `dpkg-deb -x` (glibc/libm linker scripts removed).
- **Not run**: no qemu/arm64 hardware here. Binary requires GLIBC >= 2.34; TrimUI firmware glibc is UNVERIFIED and may be older
  (then build against an older sysroot or the PortMaster toolchain image, and/or link libstdc++ statically).

## PortMaster package — rebuilt 2026-12-07 (`tools/package_portmaster.sh <sysroot>/usr` -> `dist/factoryfrontier.zip`)
- Layout follows portmaster.games/contribute/porting/packaging: `Factory Frontier.sh`, `port.json`, `gameinfo.xml`, `README.md`,
  `screenshot.png` (640x480, real capture of the host build), `factoryfrontier/` with `factoryfrontier.aarch64`, `libs.aarch64/`, `licenses/`.
  Zip integrity verified with `unzip -t`; launch script passes `bash -n`.
- **Old-glibc build (done)**: `tools/build_arm_zig.sh` uses Zig (`pip install ziglang`, 0.17.1) targeting `aarch64-linux-gnu.2.31`.
  Result (re-checked after Phase 10 with `readelf -V`; the synth uses float `powf` because the double `pow` needs GLIBC_2.29): needs only glibc **2.27**, NEEDED = libSDL2-2.0.so.0, libm, libc, libpthread, libdl; libc++ is static (no libstdc++ bundle).
  (Previous GCC-13 build needed glibc 2.38.) Still unverified: that the device firmware has SDL2 2.0.x and glibc >= 2.27.
- **NOT tested**: not installed via PortMaster, not run on a device or under qemu. port.json/script follow the docs but are unvalidated by PortMaster's checks.
- Sysroot recipe (arm64 SDL2 headers + libSDL2 stub for linking only): download Ubuntu noble arm64 `libsdl2-dev` + deps with apt using a private
  arm64 source/state dir, `dpkg-deb -x` into a folder; only `include/SDL2`, `include/aarch64-linux-gnu/SDL2`, `lib/aarch64-linux-gnu/libSDL2-2.0.so.0` are used.
- Game start in package uses `--demo`. Dev flags: `--shot f.bmp --warm SEC --at X Y --zoom Z --seed N --frames N`.
- Software renderer (`SDL_RENDER_DRIVER=software`) verified on host to render the scene; GL path verified only on Mesa software GL under Xvfb.

## Graphics (rewritten 2026-12-07)
All art is procedural and original (generated at start-up in `src/game/art.cpp`): 6 ground types with blended edges, animated water + foam
shorelines, 3 tree species + bushes/boulders/flowers, 4 ore types x 3 densities x 6 variants, animated straight/curved belts, drills with spinning heads,
furnaces with fire frames/glow/smoke, assemblers with rotating gears, inserters with swinging arms, item icons, particles, vignette, bitmap-font HUD,
minimap, inspector panel, placement ghost with validity tint. Terrain is baked into 512px chunk textures (LRU cached). Zoom 1x/0.5x.
Known visual limits: inserters / poles / belts are still small simple sprites, ore fields show a per-tile stamp pattern, no day/night, no animation for idle belts stopping,
no per-biome ground sprites beyond 6 types; no art for desert/swamp/volcanic/frozen/fungal biomes yet.

## World generation (Phase 2 started)
`World::generate()` (src/sim/worldgen.cpp): seeded integer-hash fBm noise -> island with water, beaches, forests, rock, dirt; decorations; guaranteed starter
patches (iron, copper, coal, stone) near spawn plus ~28 random patches. Tested: deterministic per seed, differs by seed, spawn on land, ores exist, no building on water.
Not yet: chunk streaming (map is a fixed 160x160), more biomes, oil/uranium, enemy nests.

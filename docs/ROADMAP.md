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
- [x] Minimap. [ ] Full-screen map, chunk streaming, camera boundaries tuning, player animation beyond walk cycle (no run/idle/death).
- Verified: unit tests, screenshots, and a driven real session (synthetic keyboard via xdotool under Xvfb: walk, place, craft, free camera, zoom).
- NOT verified: gamepad input on real hardware (event handling written against SDL GameController API, untested with a physical pad);
  actions (place/craft/interact) are applied between sim ticks, so a future replay/multiplayer layer must log them as inputs.
- Health exists but nothing damages the engineer yet (Phase 7). Hand-crafting has no intermediate-product auto-crafting.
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
      Simplifications: one combined generator replaces boiler + steam engine until fluids; idle machines draw 0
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
## Phases 5–11
- [ ] Not started: fluids/oil, trains, robots/blueprints, enemies/pollution/military,
      circuits, modules, nuclear, research tree, rocket, saves, audio, art, packaging, device QA.

## Known limitations / bugs
- Belts: no in-place tier upgrade (remove and rebuild); lane-drop rules for inserters are our own, not Factorio's.
- Stone furnaces and burner drills burn fuel (no power); electric drill/furnace come in Phase 4 P3.
- Inserters ignore stack-size bonuses and only handle 1x1 entities.
- Entities are 1x1 only; multi-tile footprint needed for real assemblers/drills.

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
  Result: needs only glibc **2.27**, NEEDED = libSDL2-2.0.so.0, libm, libc, libpthread, libdl; libc++ is static (no libstdc++ bundle).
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
Known visual limits: placeholder-grade silhouettes (all buildings 1x1), ore fields show a per-tile stamp pattern, no day/night, no animation for idle belts stopping,
no per-biome ground sprites beyond 6 types; no art for desert/swamp/volcanic/frozen/fungal biomes yet.

## World generation (Phase 2 started)
`World::generate()` (src/sim/worldgen.cpp): seeded integer-hash fBm noise -> island with water, beaches, forests, rock, dirt; decorations; guaranteed starter
patches (iron, copper, coal, stone) near spawn plus ~28 random patches. Tested: deterministic per seed, differs by seed, spawn on land, ores exist, no building on water.
Not yet: chunk streaming (map is a fixed 160x160), more biomes, oil/uranium, enemy nests.

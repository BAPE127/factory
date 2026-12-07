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
- [ ] Procedural terrain/biomes/resources (demo ore patches only), chunks, player entity, camera zoom, minimap
## Phase 3 — Factory engine
- [x] Burner drills, belts (4 items/tile, spacing, handoff), inserters (swing timing), stone furnaces
      (fuel), assemblers, chests, depletion — covered by tests/test_main.cpp
- [ ] Underground belts, splitters, belt lane model, curves, long/fast/filter/stack inserters, electric machines, UI
## Phases 4–11
- [ ] Not started: electricity, fluids/oil, trains, robots/blueprints, enemies/pollution/military,
      circuits, modules, nuclear, research tree, rocket, saves, audio, art, packaging, device QA.

## Known limitations / bugs
- Belts model 1 lane, 4 items/tile (no 2-lane/side-loading yet); belt order is entity-index dependent
  (deterministic but not physically exact at merges).
- Assembler/furnace run without power (power system is Phase 4).
- Inserters ignore stack-size bonuses and only handle 1x1 entities.
- Entities are 1x1 only; multi-tile footprint needed for real assemblers/drills.

## Cross build (aarch64) — verified 2026-12-07 on x86_64 host
`cmake -S . -B build-arm -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64.cmake -DFF_ARM64_SYSROOT=<sysroot>/usr -DCMAKE_PREFIX_PATH=<sysroot>/usr`
- Result: `factoryfrontier` and `ff_tests` link as ELF aarch64, NEEDED = libSDL2-2.0.so.0, libstdc++, libgcc_s, libc.
- Sysroot = Ubuntu 24.04 arm64 packages (libsdl2-dev + deps) extracted with `dpkg-deb -x` (glibc/libm linker scripts removed).
- **Not run**: no qemu/arm64 hardware here. Binary requires GLIBC >= 2.34; TrimUI firmware glibc is UNVERIFIED and may be older
  (then build against an older sysroot or the PortMaster toolchain image, and/or link libstdc++ statically).

## PortMaster package — built 2026-12-07 (`tools/package_portmaster.sh <sysroot>/usr` -> `dist/factoryfrontier.zip`)
- Layout follows portmaster.games/contribute/porting/packaging: `Factory Frontier.sh`, `port.json`, `gameinfo.xml`, `README.md`,
  `screenshot.png` (640x480, real capture of the host build), `factoryfrontier/` with `factoryfrontier.aarch64`, `libs.aarch64/`
  (libstdc++, libgcc_s), `licenses/`. Zip integrity verified with `unzip -t`; launch script passes `bash -n`.
- **NOT tested**: not installed via PortMaster, not run on any device or under qemu. `port.json`/script follow the docs but are unvalidated by PortMaster's checks.
- **Compatibility risk (important)**: binary needs glibc 2.34, but the bundled GCC-13 libstdc++.so.6 needs **glibc 2.38**
  (static libstdc++ is worse: also 2.38 via __isoc23_strtoul). Devices with older glibc will fail to start it. Proper fix:
  rebuild with an older toolchain/sysroot (e.g. Debian bullseye/bookworm arm64 or PortMaster's build container).
- Game start in package uses `--demo` (pre-built mining/smelting line). `FF_SAVE_DIR` is exported but saves are not implemented yet.
- `--shot <file.bmp>` renders ~1200 frames then saves a screenshot (used for the package screenshot).

# Installing Factory Frontier (PortMaster, TrimUI Smart Pro S)

Status: **release candidate 1.0.0-rc1. It has never been run on a real device.** Everything below describes the intended
install; the first run on hardware is what `docs/DEVICE_QA.md` is for. Please report what differs.

## Requirements
- A TrimUI Smart Pro S (or another aarch64 handheld) running a custom firmware with PortMaster installed (e.g. via the PortMaster app/installer for your firmware).
- SDL2 (`libSDL2-2.0.so.0`) on the device. PortMaster firmwares ship it. The binary needs glibc 2.27 or newer.
- About 3 MB of disk for the game plus ~0.4 MB per save.

## Install
1. Easiest: use PortMaster's own "install local zip" / drop `factoryfrontier.zip` where PortMaster looks for new ports; it unpacks it for you.
   Manual install: copy **only** these two items from the zip into your ports folder (usually `/roms/ports/` or `/mnt/SDCARD/Roms/PORTS/`, depending on firmware):
   - `Factory Frontier.sh`
   - the `factoryfrontier/` folder (the `factoryfrontier.aarch64` binary, `libs.aarch64/`, `licenses/`; `conf/` is created on first run)

   `port.json`, `README.md`, `gameinfo.xml` and `screenshot.png` in the zip are metadata for the PortMaster installer. They share their file names with other ports, so do **not** copy them into the shared ports folder.
2. Refresh the game list. "Factory Frontier" appears under Ports.
3. Launch it. A title screen appears: **Continue / New Game / Demo World / Volume / Quit**.

## Where things are
- Saves and settings: `factoryfrontier/conf/` -> `save.ffs` (pause-menu save), `autosave.ffs` (every 5 min + on quit), `settings.cfg` (volume).
- Log of the last run: `factoryfrontier/log.txt` (the launcher overwrites it each start). Attach this when reporting a problem.
- To reset everything, delete the `conf/` folder. To keep a backup of a game, copy `save.ffs`.

## Controls (short)
Left stick move, right stick/D-pad cursor, A build/interact, B remove, X mine, Y craft, Select inventory, L1/R1 hotbar, L1+R1 map,
Start pause menu, **Select+Start together: save and quit**. Full table in `README.md`.

## If the game hangs
The launcher does not run gptokeyb, so the only quit chord, Select+Start, is handled by the game's own event loop. If the game freezes on a first run (GL or audio driver stall), that chord will not work and the only way out is holding the power button. Please report it with `factoryfrontier/log.txt`. The Select+Start code path has not been exercised at all, not even with synthetic input.

## Uninstall
Delete `Factory Frontier.sh` and the `factoryfrontier/` folder (nothing else; other ports' files live next to them).

## Building from source
- Host (tests, no SDL needed): `cmake -S . -B build && cmake --build build && ./build/ff_tests`. With SDL2 dev files the same command also builds `factoryfrontier`.
- Longer checks: `./build/ff_soak 300 3` (fuzz + 3 game hours soak), `./build/ff_bench`.
- aarch64 package: `ZIG="python3 -m ziglang" tools/package_portmaster.sh <arm64-sysroot>/usr` -> `dist/factoryfrontier.zip` (needs `pip install ziglang`
  and an arm64 sysroot holding SDL2; recipe in `docs/ROADMAP.md`, "Cross build").

# Installing Factory Frontier (PortMaster, TrimUI Smart Pro S)

Status: **release candidate 1.0.0-rc1. It has never been run on a real device.** Everything below describes the intended
install; the first run on hardware is what `docs/DEVICE_QA.md` is for. Please report what differs.

## Requirements
- A TrimUI Smart Pro S (or another aarch64 handheld) running a custom firmware with PortMaster installed (e.g. via the PortMaster app/installer for your firmware).
- SDL2 (`libSDL2-2.0.so.0`) on the device. PortMaster firmwares ship it. The binary needs glibc 2.27 or newer.
- About 3 MB of disk for the game plus ~0.4 MB per save.

## Install
1. Copy `factoryfrontier.zip` to the device's PortMaster install folder, or unzip it so that these end up in your ports folder
   (usually `/roms/ports/` or `/mnt/SDCARD/Roms/PORTS/`, depending on firmware):
   - `Factory Frontier.sh`
   - `factoryfrontier/` (the `factoryfrontier.aarch64` binary, `libs.aarch64/`, `licenses/`; `conf/` is created on first run)
   - `port.json`, `README.md`, `gameinfo.xml`, `screenshot.png` (PortMaster metadata, kept next to the launcher)
2. Refresh the game list. "Factory Frontier" appears under Ports.
3. Launch it. A title screen appears: **Continue / New Game / Demo World / Volume / Quit**.

## Where things are
- Saves and settings: `factoryfrontier/conf/` -> `save.ffs` (pause-menu save), `autosave.ffs` (every 5 min + on quit), `settings.cfg` (volume).
- Log of the last run: `factoryfrontier/log.txt` (the launcher overwrites it each start). Attach this when reporting a problem.
- To reset everything, delete the `conf/` folder. To keep a backup of a game, copy `save.ffs`.

## Controls (short)
Left stick move, right stick/D-pad cursor, A build/interact, B remove, X mine, Y craft, Select inventory, L1/R1 hotbar, L1+R1 map,
Start pause menu, **Select+Start together: save and quit**. Full table in `README.md`.

## Uninstall
Delete `Factory Frontier.sh`, `port.json`, `README.md`, `gameinfo.xml`, `screenshot.png` and the `factoryfrontier/` folder.

## Building from source
- Host (tests, no SDL needed): `cmake -S . -B build && cmake --build build && ./build/ff_tests`. With SDL2 dev files the same command also builds `factoryfrontier`.
- Longer checks: `./build/ff_soak 300 3` (fuzz + 3 game hours soak), `./build/ff_bench`.
- aarch64 package: `ZIG="python3 -m ziglang" tools/package_portmaster.sh <arm64-sysroot>/usr` -> `dist/factoryfrontier.zip` (needs `pip install ziglang`
  and an arm64 sysroot holding SDL2; recipe in `docs/ROADMAP.md`, "Cross build").

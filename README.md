# Factory Frontier

An original factory-automation / survival game in C++17 + SDL2, built for the TrimUI Smart Pro S through PortMaster (and playable on any Linux host with SDL2).
Mine, smelt and belt resources, build power, oil and trains, research technology, defend against crawler nests and launch a satellite to win.

**Status: release candidate 1.0.0-rc1. Never run on real hardware.** See `docs/INSTALL.md`, `docs/DEVICE_QA.md`, `docs/ROADMAP.md` (what exists, what does not, how each part was tested).

- `src/sim/` deterministic simulation (headless-testable), `src/audio/` procedural sound, `src/game/` SDL front end, `tests/` tests, fuzz/soak and benchmark, `tools/` packaging.
- Not implemented: robots, circuit networks, nuclear power, train signals, vehicles, map streaming (fixed 160x160 island).

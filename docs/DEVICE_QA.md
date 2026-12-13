# Device QA checklist (Phase 11, still to be done on hardware)

Nothing in this file has been checked by a human on a TrimUI Smart Pro S. Each line is a test to run, with what "pass" means.
Please fill in the result column and send back `factoryfrontier/log.txt` for any FAIL.

| # | Area | Test | Pass when | Result |
|---|---|---|---|---|
| 1 | Launch | Start from the ports list | Title screen appears within ~10 s, logo and menu readable, no crash; log.txt first lines show `Factory Frontier 1.0.0-rc1, renderer: ...` and `audio: ..., 44100 Hz` | |
| 2 | Display | Check at the device's native resolution | Image fills the screen, nothing cropped, text legible. The game opens a plain 1280x720 window and does NOT scale: it assumes the panel is 1280x720. If the screen is another size, report the size and what you see | |
| 3 | Controls | Title menu with D-pad, A, B | D-pad moves one row per press, A selects, B backs out of pause | |
| 4 | Controls | New Game, left stick, right stick, D-pad | Engineer walks smoothly; cursor moves; D-pad nudges exactly one tile | |
| 5 | Controls | Run (push left stick fully) | Noticeably faster than a half push. If it never triggers, report the stick range (deadzone/threshold in `main.cpp` is 0.93) | |
| 6 | Controls | A / B / X / Y / Select / L1 / R1 / L2 / R2 / L3 / R3 | Each does what the README table says (build, remove, mine, craft, inventory, hotbar, rotate, quick-build, camera toggle, zoom) | |
| 7 | Controls | L1+R1 together | Full map opens (and the hotbar ends where it started) | |
| 8 | Controls | Start, then Select+Start | Start opens the pause menu; Select+Start saves and quits to the launcher. This chord has never been exercised, even with synthetic input; the launcher has no gptokeyb fallback, so if the game freezes only the power button helps | |
| 9 | Controls | Check that no stray keyboard input happens (launcher does not start gptokeyb) | No double movement or phantom menu moves | |
| 10 | Audio | Play 5 minutes | Music audible and not harsh, effects audible, no crackle/dropouts, volume row in the menu changes the level, 0 mutes | |
| 11 | Audio | Hardware volume vs. in-game volume | Both work; note whether the default (7) is too loud or quiet | |
| 12 | Save | Pause > Save Game, quit, relaunch, Continue | Same base, same inventory, same research | |
| 13 | Save | Leave a game running 6+ minutes, power-cycle the console (no clean quit), relaunch, Continue | `autosave.ffs` loaded; at most ~5 minutes lost; no corruption message | |
| 14 | Save | Note any hitch when the autosave fires | Hitch under ~0.3 s (the write does an fsync on the SD card) | |
| 15 | Performance | Demo World at zoom 1x for 5 minutes (FPS counter is in the top bar) | Report FPS. Target 30+ steady. Also try zoom 0.5x (worst case for drawing) | |
| 16 | Performance | A big belt/furnace/train base for 30 minutes | FPS does not decay; no memory growth leading to a crash (check `free` if you can) | |
| 17 | Performance | Battery / temperature after 30 min | Report; no thermal shutdown | |
| 18 | Long run | Leave the game running overnight on the title screen, and one night in a game | Still responsive in the morning | |
| 19 | Robustness | Remove the SD card write access / fill the disk, then Save | A "SAVE FAILED" message, no crash, old save intact | |
| 20 | Endgame | Research to the rocket silo and launch a satellite (or `--demo --launch` via a shell) | Countdown, liftoff, victory screen; Select+Start still quits | |

## What the host verification already covers (not a substitute for the above)
`ff_tests`, `ff_soak 300 3` (fuzz + 3 game hours, twice, identical checksums), real-binary key-driven runs under a virtual display
(title -> new game -> save -> quit -> continue), audio rendered through SDL's dummy driver. See `docs/ROADMAP.md`.

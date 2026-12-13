# Factory Frontier 1.0.0-rc1

Original factory-automation game for PortMaster (aarch64). **Release candidate: it has not been run on a real device yet** (see the checklist in docs/DEVICE_QA.md of the source repository).
It has a procedurally generated island, a walking engineer, hand mining and crafting, an item-based factory simulation (belts, inserters, furnaces, assemblers, power, fluids and oil, trains), a research tree, enemy nests and defences, and a rocket silo endgame.
Not yet implemented: robots, circuit networks, nuclear power. Launch a satellite from a rocket silo to win: stand near the silo and press A to load 100 rocket parts and a satellite from your inventory (inserters work too), then press A again to start the launch. All art is generated in code (original).

Saving: the game opens on a title screen (Continue / New Game / Demo World). The pause menu saves to `conf/save.ffs`; the game also autosaves to `conf/autosave.ffs` every 5 minutes and on quit, and Continue loads the newest. The demo world never saves. Saves, audio and the menus are untested on a device.

## Controls
| Input | Action |
|---|---|
| Left stick | Move the engineer |
| Right stick | Move the build cursor (within reach); pans the camera in free-camera mode |
| D-pad | Nudge cursor one tile (menus: navigate) |
| A | Build the selected item / interact with the building under the cursor (fuel + ore into drills and furnaces, cycle assembler recipe, take everything from a chest) |
| B | Deconstruct building under the cursor (item and contents return to your bag); closes menus |
| X (hold) | Mine ore, trees and boulders within reach |
| Y | Hand-crafting menu |
| Select | Inventory |
| L1 / R1 | Previous / next building (36 entries over 4 pages of 10; power buildings on page 2, pipes / oil on page 3, rails and trains on pages 3-4). Press A on a filter inserter to cycle its filter, on an assembler / chemical plant / refinery to cycle its recipe |
| L2 | Rotate |
| R2 (hold) | Quick build |
| L3 | Toggle follow / free camera |
| X (in the craft menu) | Open the research tree (X in the world fits a module into the machine under the cursor) |
| L1+R1 together | Full-screen map (D-pad moves cursor, A = look there, B closes) |
| Left stick fully pushed | Run (untested on hardware) |
| R3 | Zoom (1x, 0.5x, 2x) |
| Start | Pause menu (resume, save, load, volume, quit) |
| Select + Start together | Save and quit immediately (works in any menu) |

Keyboard: WASD move, arrows cursor, Z build/interact, X remove, C mine, T craft, I inventory, Q/E or 1-6 building, R rotate, V camera, Tab zoom, Shift run, M map, G research, F fit module, Esc pause menu.

Reach: building 10 tiles (the faint ring), mining 3 tiles. Buildings are consumed from and returned to your inventory; craft more by hand.
## Install
Copy `Factory Frontier.sh` and the `factoryfrontier/` folder into your `ports` folder, or install the zip via PortMaster.
Needs aarch64, SDL2 and glibc 2.27+ (built with Zig against glibc 2.31 headers). Logs: `factoryfrontier/log.txt`.

## Oil and steam demo site (Phase 5)
The Demo World option (or `--demo`) is still the iron / belt / power scene at the spawn. The Phase 5 showcase is an oil site about 35 tiles
north-east of the spawn (roughly x 97-122, y 40-60 on the 160x160 map; the minimap shows the way): three pumpjacks on oil spots,
a pipe trunk to an oil refinery (basic oil processing), petroleum gas into a chemical plant making plastic from coal, and a
power plant of offshore pump -> boiler -> two steam engines on a small pond. Real oil fields (dark pools) are scattered over the
map, one about 30 tiles from the spawn. Fluid machines are built from page 3 of the building list; hand-craft them from the
crafting menu (it scrolls). Not tested on a device.

## Trains demo (Phase 6)
South-east of the spawn (about x 88-118, y 88-100; look at the minimap) a rail loop runs clockwise with a loading station on the
top edge (chests -> inserters -> wagons) and an unloading station on the bottom edge. The locomotive waits 5 s at each numbered stop.
Build your own from the hotbar (pages 3-4): rails (they connect to every neighbouring rail and curve automatically), train stop (place it on a rail to replace the rail; A to
change its number 1-8), locomotive (place on a rail with track behind it, then press A on it to fuel it with coal and again to cycle
the schedule mode), cargo wagon (place near a stopped train to couple it to the tail). Inserters load and unload docked cars. Not tested on a device.

## Enemies and defence (Phase 7)
Working machines pollute; pollution drifts across the map and nests (pink mounds, at least 50 tiles from the spawn, shown on the minimap)
turn it into crawlers that raid the nearest polluting building once a base is big enough (a few tens of fuelled drills near the spawn is enough; the demo base is too small to attract a raid). Build gun turrets (hotbar page 4; hand-craft them, load magazines
with A or with an inserter from a chest) and walls, and keep magazines in your bag: the engineer fires automatically at crawlers within
11 tiles. An artillery turret (hand-craft it and its shells; needs steel) shells nests within 60 tiles. Dying respawns you at the map centre. `--demo --skirmish` starts a staged raid west of the iron lines. Not tested on a device.

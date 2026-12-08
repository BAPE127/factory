# Factory Frontier (early development slice)

Original factory-automation game for PortMaster (aarch64). **This build is a tech slice, not the finished game.**
It has a procedurally generated island (biomes, water, forests, ore fields), a walking engineer with an inventory, manual mining
and hand-crafting, and a working item-based factory simulation: burner drills, belts (straight + curved), inserters, stone furnaces, assemblers and chests.
Not yet implemented: power, fluids, research, trains, robots, enemies, saving. All art is generated in code (original).
**Untested on real hardware** at the time of packaging.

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
| L1 / R1 | Previous / next building (29 entries over 3 pages of 10; power buildings on page 2, pipes / oil on page 3). Press A on a filter inserter to cycle its filter, on an assembler / chemical plant / refinery to cycle its recipe |
| L2 | Rotate |
| R2 (hold) | Quick build |
| L3 | Toggle follow / free camera |
| R3 | Zoom (1x, 0.5x, 2x) |
| Start | Quit |

Keyboard: WASD move, arrows cursor, Z build/interact, X remove, C mine, T craft, I inventory, Q/E or 1-6 building, R rotate, V camera, Tab zoom, Esc quit.

Reach: building 10 tiles (the faint ring), mining 3 tiles. Buildings are consumed from and returned to your inventory; craft more by hand.
## Install
Copy `Factory Frontier.sh` and the `factoryfrontier/` folder into your `ports` folder, or install the zip via PortMaster.
Needs aarch64, SDL2 and glibc 2.27+ (built with Zig against glibc 2.31 headers). Logs: `factoryfrontier/log.txt`.

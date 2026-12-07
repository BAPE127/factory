# Factory Frontier (early development slice)

Original factory-automation game for PortMaster (aarch64). **This build is a tech slice, not the finished game.**
It has a procedurally generated island (biomes, water, forests, ore fields) and a working item-based factory
simulation: burner drills, belts (straight + curved), inserters, stone furnaces, assemblers and chests.
Not yet implemented: power, fluids, research, trains, robots, enemies, saving. All art is generated in code (original).
**Untested on real hardware** at the time of packaging.

## Controls
| Input | Action |
|---|---|
| Left stick / D-pad | Move cursor |
| A (or right trigger) | Place selected building |
| B | Remove building under cursor |
| Y | Cycle building (drill, belt, inserter, furnace, chest, assembler) |
| L1 / R1 | Rotate |
| X | Add coal to drill/furnace; toggle assembler recipe (gear/cable) |
| Select / R3 | Zoom |
| Start | Quit |

Drills can only be placed on ore. Inserters take from the tile behind them and drop into the tile in front.

## Install
Copy `Factory Frontier.sh` and the `factoryfrontier/` folder into your `ports` folder, or install the zip via PortMaster.
Needs aarch64, SDL2 and glibc 2.27+ (built with Zig against glibc 2.31 headers). Logs: `factoryfrontier/log.txt`.

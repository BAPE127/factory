# Factory Frontier (early development slice)

Original factory-automation game for PortMaster (aarch64). **This build is a tech slice, not the finished game:**
placeholder block graphics, 1x1 buildings, no power, research, enemies, saves or world generation yet.
**Untested on real hardware** at the time of packaging.

## Controls
| Input | Action |
|---|---|
| Left stick / D-pad | Move cursor |
| A | Place selected building |
| B | Remove building under cursor |
| Y | Cycle building (drill, belt, inserter, furnace, chest, assembler) |
| L1 / R1 | Rotate |
| X | Add coal to drill/furnace under cursor; set assembler to iron-gear |
| Start | Quit |

## Install
Copy `Factory Frontier.sh` and the `factoryfrontier/` folder into your `ports` folder, or install the zip via PortMaster.
Requires an aarch64 device with PortMaster and glibc 2.34+ (see docs/ROADMAP.md).

Logs are written to `factoryfrontier/log.txt`.

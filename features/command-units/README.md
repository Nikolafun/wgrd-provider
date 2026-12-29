# Command units with an aura

Command units raise the veterancy of units near them and hold a zone while they drive.

[All features](../../README.md#features)

## What you see

- A turning circle shows the area.
- Raised units get small arrows and a smiley.

## How to use it

Keep a command unit close to the units that fight.

## Code

| File | Job |
| --- | --- |
| [`src/command.cpp`](../../src/command.cpp) | all of it |
| [`src/schema.cpp`](../../src/schema.cpp) | the data classes for the mod |

## How it works

The settings are objects in the mod's NDF data, registered through `WgrdNdfApiV1`:

    TCommandAuraSettings ( Radius = 700  Circle = 1  Arrows = 1  IconSize = 55 )
    TMobileCommandDescriptor ( Unit = <unit> )

| Property | Meaning |
| --- | --- |
| `Radius` | metres around a command unit, 50 to 5000 |
| `Circle`, `Arrows` | 1 shows them, 0 hides them |
| `IconSize` | size of the smiley in percent of the name box height, 0 to 200, 0 = no smiley |
| `Unit` | a command unit that raises units around it and holds a zone while it drives, one object per unit, at most 256 |

A mod without a `TCommandAuraSettings` object is not changed. `wgrd_data/command.txt` still works without the extension.

Only the units named in `TMobileCommandDescriptor` objects do anything (since 1.13.0; before, every command unit raised others). Each raises friendly units around it by one veterancy level: the DLL lowers the malus the game subtracts from the
level whenever it looks it up, so level and experience points stay as they are. Units named there also hold a command zone
while they drive inside it: their "active" mark is set only during the game's own count. Both run inside the simulation step and
use simulation values only. The areas of these units of the
player's team are shown as turning circles and raised units get two small turning arrows and a small smiley
next to their name label (drawn from the game's own filled rectangles, no picture file); that part only draws.

A command unit without any weapon is left out: it raises nobody and holds no zone while it drives.

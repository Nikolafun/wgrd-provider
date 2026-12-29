# Multiplayer and crash help

What keeps all computers of a battle equal, and what helps to find a mistake.

[All features](../../README.md#features)

## What you see

- A code in the main menu: players with the same code have the same files.
- Records of a battle to compare between two computers.
- A log that says where the game crashed or froze.

## How to use it

Compare the code in the main menu before a game. It was not tested with two PCs yet.

## Code

| File | Job |
| --- | --- |
| [`src/main.cpp`](../../src/main.cpp) | battle count, log, crash and freeze notes |
| [`src/command.cpp`](../../src/command.cpp) | record of all places (`Record`) |
| [`src/check.cpp`](../../src/check.cpp) | the code |
| [`src/common.h`](../../src/common.h) | checked changes in memory |

## How it works

### What a decision may depend on

Rule for all of this: a decision may depend on steps, simulation values and the network number of a unit (`NetName`), never on the unit numbers of the game (they differ from computer to computer, found in the logs of a real battle), on the order of its lists, on addresses, the clock of the computer, what the interface asked before or what an earlier battle left behind.

### What may be remembered

Everything the simulation remembers in this DLL belongs to one battle. `Battle()` (src/main.cpp) counts battles by the world and the step number; each part compares the count with the one it saw last and forgets all when it changed (`NewBattle`, `RoutesNew`, `PacesNew`). Otherwise a computer that has played before comes to other results than one that was just started: a helicopter with the number of a cargo plane of the battle before, for example, counted as a plane for all weapons. For the same reason there are no short cuts like "nobody has used this yet", and hooks that are put in late are put in at the first step of a battle.

### Units that only one computer has

While a player places a unit, the interface shows it on the map as a whole unit with all its modules, on this computer alone. Real units have a network number from 0xc0000000 on, these a small one. Whatever changes the battle must leave them out (`Ghost` in src/command.cpp). Up to 0.94 a command unit that was only being placed raised the real units around it on one computer.

### Who comes first in a step

The game goes through its units in the order of its own list, and that order differs from computer to computer. So a unit must never see what another one did in the same step. Cargo planes look at each other as they were before the step (`Was` in src/cargo.cpp), and where only one can have something (a parking place, the runway, the supplies of a truck, a target of a group of launchers) the lowest number in the network comes first. Up to 0.96 several cargo planes that were bought or sent off together could end up in different places on two computers.

### Looking for a desync

Every five seconds `Record` (src/command.cpp) writes the places of all units into `wgrd_sync.bin` next to the game; the file of the start before is `wgrd_sync.previous.bin`. All numbers are 32 bits. A battle begins with `SYNC`, 0, battle, step; then come blocks `STEP`, count, step, sum over all places, and for each unit its network number, x and y (floats). Since 0.95 there is also a block in every step: `TTEP`, step, units, sum of the places, sum of the damage, followed by five numbers for each thing that happened: `BORN` (number, kind of movement, x, y), `HURT` (number, damage, step, malus of the veterancy) and `GONE` (number, step). Two players' files show the first step and the unit where their battles part. Nothing is sent, and the files may be deleted.

### When the game freezes

A thread in `src/main.cpp` looks once a second whether the game's window still answers. After ten seconds without an answer it writes `FREEZE` into `wgrd_provider.log`: the last simulation step and picture, who holds the DLL's locks, and the callers of every thread, twice. It changes nothing.

### Crash notes

When the game crashes, the log gets the place (code address, registers, callers on the stack), at most 12 times per start.

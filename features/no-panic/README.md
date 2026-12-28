# Units do not run away

Units keep their orders under fire. Fear still makes them shoot worse.

[All features](../../README.md#features)

## What you see

- No unit leaves the control of its player.

## How to use it

Nothing to press. All players need the DLL.

## Code

| File | Job |
| --- | --- |
| [`src/command.cpp`](../../src/command.cpp) | all of it |

## How it works

Once a step the game looks which units give up (0xbf6370, called at 0xbdb2a9). It asks for each unit whether it has calmed down (0xbf5f30, called at 0xbf65ec); the answer is always yes now. Fear still makes units shoot worse. Every player needs the DLL.

The look itself has to run. A plane that is sent home gets the same mark as a unit that runs (company + 0x71), only this look takes it away again, and only then the plane is back in the airport. Up to 0.69.9 the whole look was left out: planes stayed on their mission for ever.

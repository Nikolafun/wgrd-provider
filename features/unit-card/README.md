# Better unit card

Artillery and missiles show the numbers that matter, and units with more than three weapons show all of them.

[All features](../../README.md#features)

## What you see

- Smallest range, aim time, salvo, reload time and supplies of a salvo.
- Units with more than three weapons: turn the mouse wheel over the card.

## How to use it

Look at a unit in the armory or in battle.

## Code

| File | Job |
| --- | --- |
| [`src/card.cpp`](../../src/card.cpp) | rows for artillery and missiles |
| [`src/columns.h`](../../src/columns.h) | more than three weapons |

## How it works

`src/card.cpp`: artillery (`ProjectileType` 1 with `TirIndirect`: rockets, howitzers, mortars) shows its reload time (`TempsEntreDeuxSalves`) where the game puts the rate of fire, as missiles do. Its empty rows are left out, instead there are the smallest range (`PorteeMinimale`), the time to aim (`TempsDeVisee`), the salvo (`NbTirParSalves`, `TempsEntreDeuxTirs`) and its price in supplies (`SupplyCost`). The dispersion of a missile is `DispersionAtMaxRange` in metres.

More than three weapons: the game fills three columns from a list of the weapons. `src/columns.h` moves that list on and asks for the same card again.

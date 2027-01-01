# Line of sight tool

Shows what a unit would see from any place on the map, its weapon ranges, and a ruler.

[All features](../../README.md#features)

## What you see

- A disc around the mouse: green is seen, black is not.
- Rings with the ranges of the unit's weapons and the names of the weapons.
- A yellow ruler from the selected unit to the mouse.
- On a town block it shows the view of a squad inside the houses.

## How to use it

Hold **Alt**, or press it shortly to leave the tool on. Two short presses change between the view from a house and from the street. **R** takes the ruler away or brings it back while the tool is shown (kept). The key of the tool can be changed in the options.

## Code

| File | Job |
| --- | --- |
| [`src/los.h`](../../src/los.h) | works out what is seen |
| [`src/weather.cpp`](../../src/weather.cpp) | draws it (`Sight`) |
| [`src/keys.h`](../../src/keys.h) | the key |

## How it works

Hold the key (Alt at first), or press it shortly to leave the tool on and once more to take it away: a disc of 3500 m around the mouse, or around the own land unit next to it, shows what a land unit there would see (src/los.h, drawn by `Sight` in src/weather.cpp): green is seen, black is not (a wood in between counts as not seen). Rings show the ranges of that unit's weapons with the names of up to two weapons for each (white: ground targets, blue: helicopters or planes), with the place on a standing town block it shows the view of a squad inside: from the middle of the block, a floor higher, and its own houses are no walls (`HomeAt`), two short presses of the key change to the view from the street and back; and a yellow ruler goes from the nearest selected unit, or from the place where the key was pressed, to the mouse. Heights, buildings and woods are read from the map once and kept in `wgrd_data\sight_<map>.bin`; these files can be deleted safely. It is an estimate made from the map: smoke is not in it, and how far one sees into a wood (40 m) is our own number. Interface only; the grid is read in the simulation's thread, but nothing there depends on it.

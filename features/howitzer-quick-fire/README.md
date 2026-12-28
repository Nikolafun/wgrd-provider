# Quick fire and guided shells

Old howitzers can fire in a hurry with a wider spread. Guns with guided shells switch to them with the same key.

[All features](../../README.md#features)

## What you see

- A third of the aim time, 1.3 times the spread.
- A ring at the mouse shows the spread, a line the aim time.

## How to use it

Turn on **Caps Lock** and order fire. The key can be changed in the options.

## Code

| File | Job |
| --- | --- |
| [`src/fast.h`](../../src/fast.h) | all of it |
| [`src/command.cpp`](../../src/command.cpp) | carries out the orders |
| [`src/keys.h`](../../src/keys.h) | the key |

## How it works

With Caps Lock on (or after another key chosen in the options), an order for a place carries one more bit in the mark that group speed uses. On every computer the guns of the units in that order (indirect shells, power 200, at least 20 s of aim) then aim in a third of the time, 10 s at least, with 1.3 times the spread, until their next order without it (src/fast.h). While such a unit is selected and Caps Lock is on, the ring at the mouse is the spread of the next order (call 0xbdf76c) and a line shows the aim time and the spread in metres, also while a fire position is chosen. Nothing in the mod's data changes.

Guided shells: a howitzer can carry them as a second weapon with its own stock. A shell in an arc with a spread of 1.5 units or less in the mod's data counts as one. With Caps Lock on the next order takes the guided shells, without it the normal ones; the weapon that has to wait gets a copy of its data with a range of zero. The line at the mouse then shows how many guided shells are left.

# Group speed, route lines, Tab

Keep a group together, see where everybody goes, and give orders to one card of a selection.

[All features](../../README.md#features)

## What you see

- A button lets the group drive at the speed of its slowest unit.
- Lines show the ways of all own units, coloured by order.
- A mortar, howitzer or rocket launcher that fires at a place shows a red line to it and a marker: while it is selected, with Shift, and for four seconds after the order.
- Tab goes through the cards of the selection.

## How to use it

Button or key for **group speed**, hold **Shift** for the lines, **Tab** and Shift + Tab for the cards.

## Code

| File | Job |
| --- | --- |
| [`src/group.h`](../../src/group.h) | group speed and lines |
| [`src/view.h`](../../src/view.h) | Tab |
| [`src/keys.h`](../../src/keys.h) | the keys |

## How it works

The mod brings a button (container `GroupSpeedPanel`). While it is on, a move order for several ground units carries a sign in its second point (slot 61, see [missiles](../missiles/README.md)), and on every computer they keep to the speed of the slowest one until they arrive or get another order.
With Shift held, the ways of all own units are drawn, and after an order for four seconds those of the units that got it. They are the points of the game's own path search (`TTargetWithPath`, +0x94, 32 bytes each), only read.
Colours by order: move green, fast move yellow, attack red, reverse blue. A way is worked out once and then only gets shorter from the near end; every drawn piece is found again by its far end, so nothing is laid anew while units drive. Queued orders (Shift) follow as straight lines: every order for a place is written down when it is carried out, and a unit's current way tells which of them are done.
Not yet tested in a battle: all of this section, the deployment and the changes to take-off.

### Tab

With several units selected, Tab (or the key chosen in the options) gives the orders to one card of the group after the other, Shift + Tab goes back, after the last one the whole group has them again (src/view.h). A card is a company: all vehicles bought together. A selection of one company has no cards, there Tab goes through its vehicles. It uses the game's own selection inside the selection (s + 0x30): orders take it when it is not empty (0x1318dc0). The game empties it whenever it copies the selection (0x9b0ab0, hooked); the DLL puts it back until something else is selected. The selection exists only on the player's own computer and orders are sent by the game as always, so other players' games see nothing of it.

When Tab is pressed while the game waits for a place to fire at (order 2 of the manager 0x51a500), that order is begun anew for the picked units (0x1358d50): the game keeps the list of units from its beginning, also for the lines it draws.

The group panel stays while a card is picked, with the panel of the picked units below it. The group panel wants ids of companies, not of units: 0x11f2080 turns one into the other (entry +0x138 of the interface, id at +0x18). The game marks a card only when all its units are picked (0x11e39d5).

### Keys

The keys of the tools stand in the game's own list of keys (options, controls), so the player changes them there: next unit in the group (Tab), line of sight (Alt, hold or short press), quick fire (Caps Lock), same speed for the group (none). The mod brings four `TUserInputBinding` with their values, `$/GameOptionsInterface/KeyNext`, `KeySight`, `KeyCareful` and `KeyPace` (numbers 40 to 43 in the list), and the game itself keeps two actions from sharing a key. The values are kept in `wgrd_data\options.txt`, not in the player's profile, which must stay readable without the mod (`WeatherOptions` in src/weather.cpp, src/keys.h). A tool whose key the player has not chosen gives way when the game uses that key: the first tool then takes the key left of 1 or the backslash. Without the entries in the mod the first keys count.

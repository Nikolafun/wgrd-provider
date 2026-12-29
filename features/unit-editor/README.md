# Unit editor in the armory

Menus on a unit card: choose the weapons, the missile or the skin, and the card changes to that variant.

[All features](../../README.md#features)

## What you see

- Up to three lists on one card, with prices.
- All variants of one unit share one card limit and one place in the list.
- A small gear marks units that have a menu.
- Transports have their own menu below the one of the unit.

## How to use it

Open the armory or a deck, pick a unit with a gear and click its lists.

## Code

| File | Job |
| --- | --- |
| [`src/loadouts.cpp`](../../src/loadouts.cpp) | menus, card limit, drawing |
| [`src/menus.h`](../../src/menus.h) | texts and pictures of the menus |
| [`src/schema.cpp`](../../src/schema.cpp) | the data class for the mod |

## How it works

With `blacktearemos_extensions.dll` (public-api-v1), each loadout is one object of the class `TArmoryLoadoutDescriptor`, schema
`wgrd.armory-loadout.v1`, registered through `WgrdNdfApiV1`:

    TArmoryLoadoutDescriptor ( Unit = <unit>  Menu = 1  First = 2  Second = 0  Third = 1 )

`First = 255` marks a unit that only counts as a variant in older decks. The structures in `src/schema.cpp` were read from the
extension, because its header is not public. They need the author's confirmation.

Menus of a coalition: `Menu = 256 * coalition + number` (1 USA and Canada, 2 USSR and North Korea, 3 Germany and Canada, 4 USSR and East Germany, 5 USA and South Korea, 6 East Germany and Poland, 7 USSR and Poland). Such an entry counts only while a deck of that coalition is open, and then replaces the usual menus of its units, so
a unit of one nation can be an option of the other nation's card there and stays a card of its own in every other deck. The coalition itself is made in the deck window: big flags for the nation and its partner (a panel of the
mod, 114 pictures for 27 flags, at 901.25, 77.5; without it two lists) (`ALLIES` in src/specs.cpp, one line per alliance, two or three nations, at most 30 because more do not fit into the deck code and the toolkit; new lines only at the end; texts `DS_ALLY`, `DS_ALONE`, `DS_LOSS` or `L_<code>`, one for each alliance in the mod's interface_outgame.dic).

The same vehicle of two allied nations is one card ("twins"): `Menu = 0x100000`, `First` = number of the vehicle, `Second` = rank. In a deck of allied nations only the unit with the lowest rank that the deck allows is listed. In decks of one nation nothing changes.

The menus also work in the armory outside of a deck, and the row of coalitions at the top of that screen is hidden.

Without the extension, or without such objects, the DLL uses tags instead. A unit joins a menu through its NDF property `AliasName`:

    AliasName = "T-80UM #menu 1 3.2.2 2.0.1"

| Part | Meaning |
| --- | --- |
| `#menu 1` | menu number, 0 to 9 here, 0 to 255 in NDF entries |
| `3.2.2` | number of options in the three lists, 1 to 8 each (a list with 1 option has no pieces in the picture), at most 64 units together |
| `2.0.1` | the options of this unit, counted from 0. `old` marks a unit that only counts as a variant in older decks |

In the list of infantry, vehicles of one menu are one card too: the first version that the squad can ride and the deck allows, with the chosen one in its place.

Combinations may be missing, but `0.0.0` must exist. A list with only one possible option for the choices above it is not shown, unless that is not its first option: then the row stays as it is, and a pick there changes the lists above.
Two units with the same options, or different list sizes inside one menu, switch the menu off. The log names it.

The picture is a container of the mod at x = 356 + panel number / 16, y = 455.5 from the top, left of the unit card, and its lists open below it; panel number (menu number % 8; menus from 200 on: menu number % 8 + 8; 160 to 199: menu number - 144; panels from 32 on are for transports: x = 356 + (panel number - 32) / 16, y = 513.5, drawn below the menu of the unit; menus 129 to 143 have one each at x + 1/64, panels 96 to 110; menus 145 to 159 at x + 3/64, panels 128 to 142; in a menu of a coalition the numbers 0 to 63 share panel 112 + 2 * (coalition - 1) and 64 to 127 the next one: "which nation's version", with six pieces for the names of each menu behind the usual ones; menus 221 to 223 and 216 to 219 have panels 56 to 62, for transports, too; menus from 224 on have one each: panel number menu - 160, x = 356 + (panel number - 64) / 16 + 1 / 32, y = 455.5) in the armory's foreground components, so menus with the same lists can share one picture (menus 0, 8, 16 ... use the first). Since 0.68.5 there are 256 more menus: `Menu = 4096 + 256 * coalition + number` for the menus 256 to 511. 256 to 383 have the panels 160 to 287 (x + 1/128, 3/128, 5/128, 7/128 for each 32 of them, y = 455.5), 384 to 479 the panels 288 to 383 for transports (x + 1/64, 1/32, 3/64, y = 513.5). Since 0.73.0 there are 1024 menus and 640 panels: `Menu = 4096 * (number / 256) + number % 256 + 256 * coalition`; a menu from 512 on has the panel number - 128, x = 356 + m / 16 + part / 128 with panel = 384 + part * 32 + m, y = 456.5. A menu may have 128 combinations. Up to version 1.11.0 each menu had its own picture. Its pieces, in this order:
background; per list its rows: normal, highlighted, pressed; then per list a title and its options: normal, marked, highlighted.
The game expects textures with premultiplied alpha.

### Drawn menus

The menus need no prepared pictures any more. The mod keeps one text for each menu among the names of its units, under the name `M<number, five digits>_X` (six bits a letter, the game's own way to pack short names):

    Title^Option~what it is~picture^Option~what it is~picture|Title of the second list^...

`picture` is the number of a shape, a text `P<number>_X`: width, height, then the runs of empty and full points, row by row, as digits of 64 signs. The add-on turns letters and shapes into filled rectangles once for each size and keeps them. Shapes can have any color, so the picture of the chosen line is black on white. Prices are worked out from the units. Only the frame of one panel for units and one for transports is used. A menu without such a text is shown with its prepared pictures, as before.

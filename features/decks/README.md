# Decks: two specs, coalitions, moving cards

A deck can have two specs at once, more nations can join, and cards can be pulled to another place.

[All features](../../README.md#features)

## What you see

- "Create a deck" asks for unspecialized or specced and shows two lists.
- Partner nations are picked with big flags, in any order: 30 alliances for 23 nations. The coalitions of a whole side are gone.
- A unit can be marked "specced only".

## How to use it

Create a deck. To move a card, pull it with the mouse; a green bar shows its new place.

## Code

| File | Job |
| --- | --- |
| [`src/specs.cpp`](../../src/specs.cpp) | specs, coalitions, deck codes |
| [`src/drag.h`](../../src/drag.h) | moving cards |
| [`src/schema.cpp`](../../src/schema.cpp) | the data classes for the mod |

## How it works

One `TDeckSpecDescriptor` per spec and side in the mod's NDF data: `Side` (0 USA, West Germany, Canada; 1 USSR, East Germany, North Korea), `Place` (0 to 5; place 2 of side 0, the Marines, is offered to the USA only), and as Low/High number pairs `Type` (the deck type with the bonuses), `Units` (the spec name the units carry) and `Second` (the deck category that stands for this spec as second one). Without such objects the decks stay as they are.

- Each pair is a deck type of its own, made in the toolkit (Decks, Deck types). The game applies its points, discounts and veterancy itself. One `TDeckPairDescriptor` per pair names it: `Side`, `First` and `Second` (places of the two specs), `TypeLow`/`TypeHigh`.
- A deck code has room for seven deck types. While a code is written (0x1264FAD, 0x132FDBB) the pair is shown as `Type` of the first spec and `Second` of the other; after reading (0xC09CE7) it becomes the pair again. A side may have up to six specs (places 0 to 5); pairs with place 5 are written with the types and categories of the first three specs and the coalition EURO as a mark. Pairs with place 3 or 4 use the deck types that the first three specs of the side leave free, so the codes of the first three never change.
- Units of either spec may enter the deck; the deck screen's own table of allowed specs (0x12C2914) is ticked for both.
- Units whose deck types include DPONLY ("Specced only", a type of the mod) are not offered to decks without a spec. Decks with specs ignore the mark.
- The ATACMS missile keeps a line of waypoints (up to 12). The extension sends every order as "replace", so an order given with Shift gets its place moved by less than a metre onto a mark; all computers read the mark. Detour on the game's order function 0xb361b0, only for calls that come from outside the game's exe.
- "Create a deck" shows UNSPEC / SPECCED and two spec lists. "All" is gone from the nation list. Create needs two specs.
- Decks without a spec take their icon and points from the naval deck type's rules.

### Moving cards

In the deck a card can be pulled to another place in its row (src/drag.h), while the deck is built and in the overview of the deck: the DLL changes the order in the list of the open deck and raises its counter, as the game does after a change. A green bar shows the place.

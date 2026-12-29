# Decks: two specs, coalitions, moving cards

A deck can have two specs at once, more nations can join, and cards can be pulled to another place.

[All features](../../README.md#features)

## What you see

- "Create a deck" asks for unspecialized or specced and shows two lists.
- Partner nations are picked with big flags, in any order: 30 alliances for 23 nations. While one picks, the two flags slide to the left and the next one comes in from the right. An alliance of three is offered as such, or its third nation behind a plus, which opens the choice; none is added by itself. The coalitions of a whole side are gone.
- Tanks of partner nations that cost about the same share one card in a deck of an alliance (a PT-91 with a T-72B of 1989). In a deck of one nation every tank has its own card.
- A unit can be marked "specced only".

## How to use it

Create a deck. To move a card, pull it with the mouse; a green bar shows its new place.

## Code

| File | Job |
| --- | --- |
| [`src/specs.cpp`](../../src/specs.cpp) | specs, coalitions, deck codes |
| [`src/pairs.h`](../../src/pairs.h) | tanks of an alliance on one card |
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

### Flags

The flag pictures of the mod are placed at run time: before the game draws a picture, its rectangle on the screen (+0x30) and its clip rectangle (+0x40) are overwritten. So one picture serves for every place and size and no layout is needed for a new alliance.

### Flags of alliances

The toolkit gives a new alliance the flag of one nation. The three places where the game asks for such a picture (0x12ccf71, 0x12ccf7f, 0x1262bad) are answered with a picture of its own: `a_<code>.png` and `a_<code>_flag.png` in the folder of the nation flags, made with the game's own maker of picture objects.

### Shared cards of an alliance

[`src/pairs.h`](../../src/pairs.h) finds the pairs when such a deck is opened, from nation (+0x88), kind (+0xa8, 9: tanks) and price (+0xdc) of the units: the same class (under 50, to 80, to 130, to 155, from 160 on), up to ten points apart (five for cheap tanks, five more within one family; the usual versions never more than 15), at most one of each nation, light tanks only with light ones. The first list of such a card is the tank; below it stand the lists of the chosen tank's own menu (ammunition, skin), each at its place. A tank that is left alone in its row joins the end of the partner's row of its family (`UpgradeRequire`, +0xa4, only while a deck of an alliance is open). The menu is drawn with filled rectangles; the letters come from a font through GDI and are kept as rectangles. The two tanks keep their own numbers of cards. Only the deck screen uses it, nothing of it reaches the battle.

### Moving cards

In the deck a card can be pulled to another place in its row (src/drag.h), while the deck is built and in the overview of the deck: the DLL changes the order in the list of the open deck and raises its counter, as the game does after a change. A green bar shows the place.

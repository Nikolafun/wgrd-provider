# WGRD provider 1.31.0-test

A small native DLL for Wargame: Red Dragon mods (game revision 131545). License: Apache 2.0. Not connected with Eugen Systems.

> **Source code only.** The loader's author signs every single build of a mod DLL himself; a DLL without his signature must not be
> published in the mod manager or anywhere else. Build it for your own PC, and ask him before you give a build to others.
> `AGENTS.md` is the short version for an AI that continues the work.

| Feature | Data file | What it does |
| --- | --- | --- |
| Loadouts | none, entries in the mod's NDF data | Customization menus in the armory. Picks between prebuilt units of the mod. The variants of one menu share one card limit, and the armory lists only the chosen one. |
| Airfield | `wgrd_data/airfield.txt` | Planes that arrive in line with a runway start on the ground, roll and climb, instead of entering in flight. Evacuated planes fly back, land and stop there before the game takes them back. |
| Showroom | `wgrd_data/showroom.txt` | The armory shows land and air units in an open field of the armory map instead of the hangar. |
| Cargo planes | `wgrd_data/cargo.txt` | Transport units that fly, land, unload and take off like planes. |
| Command units | NDF | Units that raise the veterancy around them and hold a zone while they drive. |
| Missiles | NDF | Missiles that fly a route planned by the player, or a ballistic arc. They can be shot down. |
| Deck specs | NDF | Decks from two specs. |
| Weather | `wgrd_data/weather.txt` | Time of day, clouds, rain, burning vehicles. Picture only. |
| Main menu | two own films in `wgrd_data` | Buttons for two sides with a film each, and a check of the installed files. |

Airfield and showroom start only when their data file exists and is valid. The DLL contains no unit ids, unit names or prices and no map
positions, except the rough area of the hangar on the armory map. A mod can change its units or runways without a new DLL.

## Loadout menus

With `blacktearemos_extensions.dll` (public-api-v1), each loadout is one object of the class `TArmoryLoadoutDescriptor`, schema
`wgrd.armory-loadout.v1`, registered through `WgrdNdfApiV1`:

    TArmoryLoadoutDescriptor ( Unit = <unit>  Menu = 1  First = 2  Second = 0  Third = 1 )

`First = 255` marks a unit that only counts as a variant in older decks. The structures in `src/schema.cpp` were read from the
extension, because its header is not public. They need the author's confirmation.

Without the extension, or without such objects, the DLL uses tags instead. A unit joins a menu through its NDF property `AliasName`:

    AliasName = "T-80UM #menu 1 3.2.2 2.0.1"

| Part | Meaning |
| --- | --- |
| `#menu 1` | menu number, 0 to 9 here, 0 to 255 in NDF entries |
| `3.2.2` | number of options in the three lists, 1 to 8 each (a list with 1 option has no pieces in the picture), at most 64 units together |
| `2.0.1` | the options of this unit, counted from 0. `old` marks a unit that only counts as a variant in older decks |

Combinations may be missing, but `0.0.0` must exist. A list with only one possible option for the choices above it is not shown.
Two units with the same options, or different list sizes inside one menu, switch the menu off. The log names it.

The picture is a container of the mod at x = 674 + panel number (menu number % 8; menus from 200 on: menu number % 8 + 8) in the armory's foreground components, so menus with the same lists can
share one picture (menus 0, 8, 16 ... use the first). Up to version 1.11.0 each menu had its own picture. Its pieces, in this order:
background; per list its rows: normal, highlighted, pressed; then per list a title and its options: normal, marked, highlighted.
The game expects textures with premultiplied alpha.

## Build

Windows: `build.bat`. Linux: `build.sh`. Both need Python 3 and install the pinned compiler `ziglang==0.17.1` from PyPI.

Expected SHA-256 of `out/wgrd_provider.dll`:

    90d159526221e4c3aedaf2abf44afdf1c9a1e658dad30f62b8aec14c5a2d1715

Built twice on Linux in different folders with the same result. The Windows build has not been compared yet.

## What it changes in the game

Everything is done in memory. Each place is compared with the expected bytes first and left alone if it differs.
The table holds the places of the first features. Later ones are named in their sections below or at the top of the source file;
`grep -n VirtualProtect src/*` finds every function that writes into the game.

| Address | Change | Feature |
| --- | --- | --- |
| 0x1a0c4cc, 0x1a0c4d0 | armory "unit selected" handler (pointer) | Loadouts |
| 0x1a0c454 | deck screen draw (pointer) | Loadouts |
| 0x19e923c | container draw (pointer), shows and hides our menu pieces | Loadouts |
| 0xbcc220 | "card contains this unit" test (jump) | Loadouts |
| 0x12bfbd2 | card counter in the unit list (14 bytes) | Loadouts |
| 0x12c3d7e | call to the unit list builder, keeps the selection after a rebuild | Loadouts |
| 0x12bea8a, 0x12bebe6, 0x12bfba6, 0x12bfe45 | calls to the armory list filter | Loadouts |
| 0x1a0d6a8 | draw of a unit card in the armory (pointer), adds a small gear to units that have a menu | Loadouts |
| 0x19ba194 | plane placement (pointer) | Airfield |
| 0x19ba19c | plane movement step (pointer) | Airfield |
| 0xd2d850 | "has the evacuated group left" test (jump at the start) | Airfield |
| 0xcf4019 | call to the guided missile step: missiles that belong to a company are not given up as "past the target" while they climb or turn | Command units (test) |
| 0xd07ea0 | place of the unit in the armory (jump at the start) | Showroom |

Called, not changed: 0x10d0c50 (scroll position of the unit list, put back after a rebuild), 0x12d0200 (press a unit's tile in the list), 0xcd19c0 (landing gear), 0xcdfbb0 (pose on the wheels), 0xbb0ec0 (ground height), 0x6e11a0 (units of a group).

It also reads the mouse position and button state while the game window is active (menu) and writes `wgrd_provider.log`
next to the game and `wgrd_data/menu_side.txt` (the chosen side of the main menu). It has no network code and starts no programs.

## Status and open points

- Entry point: `WgrdProviderInitV1` from the patcher's `wrg_provider.h`. So far it runs only with a developer build of
  WRG-Patcher 4.1.0. The official patcher does not load it.
- The NDF part of the runtime API is used for the loadout entries and the command units. The runway and showroom files are not converted yet.
  The extension loaded a test entry in the game and the DLL read it. The menus run from entries in the game.
- Every part passes a test of the compiled DLL on emulated game memory. In the game itself, in single player: loadout cards and menu, ground takeoff and landing, the cargo plane, and command units work. The marks on unit cards and shared menu pictures (1.12.0) have not run in the game yet. Multiplayer in the real game is untested for all.
- The combination of a developer patcher and `blacktearemos_extensions.dll` 1.4.0 stopped responding at startup
  in one test. The cause is not known.

## Cargo planes (src/cargo.cpp)
If `blacktearemos_extensions.dll` has replaced the same movement step, all other helicopters go on to its function.
Starts only with `wgrd_data/cargo.txt`. It replaces one function pointer (the movement step of helicopters) and five calls in the deck code, so that these planes
can be cards of their own although they carry units. Units whose
`LowAltitudeFlyingAltitude` equals the number in that file move like planes: ground roll, circling instead of hovering,
approach, touch-down, roll-out to the ordered spot. Orders, loading and unloading stay with the game.
The landing arrows use the game's own path drawer (`direct_path_order`) in its own update call, only for the local player's
units. They are drawing only. The flight itself uses simulation values, basic arithmetic and square roots, so all
computers of a multiplayer game compute the same positions if they run the same DLL and the same mod.
The Unload button works for these planes while they fly: the player clicks a place, which sends a move order and a queued unload order.
Press, pull and release instead of a click also chooses the landing direction. The direction travels in the unused second point of the
move order, so every computer gets it with the order; it is taken out again before the game carries the order out.
Four calls in the order panel are redirected for that. Nothing of it runs inside the simulation.

## Command units (src/command.cpp)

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

## Planned missile routes (src/routes.h, src/command.cpp)
`TRouteLauncherDescriptor ( Unit = <launcher>  Points = 5 )` marks a launcher whose missiles fly a route that the player plans before the launch. Its missiles take no orders in flight; steerable missiles of all other launchers work as before.
Planning: button "fire position"; every click is one missile, never more than the selected launchers still carry (up to 8 targets). A second click on the same target adds one more missile there; Shift + click before the target sets places on the way (planes). The order goes out with the last missile, or earlier with a right click or a double click; a right click with an open place takes that place back. Launchers take turns; one without a missile gets no order. A launcher that has fired what was asked is held until its next target. A route ends when its launcher is dead or gone, and for planes when they have fired or fly away.
In a multiplayer battle each place travels as a copy of the "fire position" order, packed into the second point that such an order carries. The call at 0xb3157e, where every computer carries out an order for a place, takes the copies out again. No other message is sent.

`Points = 0` makes the launcher ballistic: no places on the way. The missile flies one parabola, worked out anew in every step from its place, so it also ends on a target that drives.
Missiles from a plane (launched more than 20000 above the ground) fly low: they go down to 26000 above the ground, follow it and the route, and dive from close by.

## Effects (src/command.cpp, Look)
The mod's effects `FX_ZZ_Shipblast_Small` and `FX_ZZ_Shipblast` (copies of the game's own explosion of a ship) are looked up by name and drawn where a rocket of a rocket launcher lands and where a steerable missile is shot down. Without them in the mod nothing extra is drawn.

## Ground at every zoom (src/weather.cpp, Ground)
The game's ground shader fades from detailed fields to a baked picture between 0.4 and 0.85 of the graphics value `LevelBuild_Mid`; the two have different colours. The value is made smaller during a battle (`ground` in weather.txt) and restored afterwards. Picture only.

## Steerable missile flight (src/command.cpp)

A missile unit that has company orders flies one ballistic arc: steep climb, coast, dive on the goal. It leaves the launcher slowly, turns at most about 17 degrees per second and gets up to six times faster in the dive. An order that points at the ground or at a unit ends in a dive; a move order (goal more than 40000 above the ground) makes it climb to 160000, fly there level and circle until the next order. Launchers whose ammunition is an indirect missile (`ProjectileType` 5 with `TirIndirect`) raise their tubes to the launch angle (0xDAB99E). Missiles whose ammunition is marked `IsSubAmmunition` use the cluster explosion.

## Deck specs in pairs (src/specs.cpp)

One `TDeckSpecDescriptor` per spec and side in the mod's NDF data: `Side` (0 USA, West Germany, Canada; 1 USSR, East Germany, North Korea), `Place` (0 to 5; place 2 of side 0, the Marines, is offered to the USA only), and as Low/High number pairs `Type` (the deck type with the bonuses), `Units` (the spec name the units carry) and `Second` (the deck category that stands for this spec as second one). Without such objects the decks stay as they are.

- Each pair is a deck type of its own, made in the toolkit (Decks, Deck types). The game applies its points, discounts and veterancy itself. One `TDeckPairDescriptor` per pair names it: `Side`, `First` and `Second` (places of the two specs), `TypeLow`/`TypeHigh`.
- A deck code has room for seven deck types. While a code is written (0x1264FAD, 0x132FDBB) the pair is shown as `Type` of the first spec and `Second` of the other; after reading (0xC09CE7) it becomes the pair again. A side may have up to six specs (places 0 to 5); pairs with place 5 are written with the types and categories of the first three specs and the coalition EURO as a mark. Pairs with place 3 or 4 use the deck types that the first three specs of the side leave free, so the codes of the first three never change.
- Units of either spec may enter the deck; the deck screen's own table of allowed specs (0x12C2914) is ticked for both.
- Units whose deck types include DPONLY ("Specced only", a type of the mod) are not offered to decks without a spec. Decks with specs ignore the mark.
- The ATACMS missile keeps a line of waypoints (up to 12). The extension sends every order as "replace", so an order given with Shift gets its place moved by less than a metre onto a mark; all computers read the mark. Detour on the game's order function 0xb361b0, only for calls that come from outside the game's exe.
- "Create a deck" shows UNSPEC / SPECCED and two spec lists. "All" is gone from the nation list. Create needs two specs.
- Decks without a spec take their icon and points from the naval deck type's rules.

## Crash notes

When the game crashes, the log gets the place (code address, registers, callers on the stack), at most 12 times per start.

## Main menu (src/menu.cpp)
- Buttons: the light under the mouse fades in and out, a held button is darker, a released one flashes. The DLL writes the colour of the three pictures (+0x50 of a drawn picture, vtable 0x19e95ec).
- The mod adds four boxes to the main menu's layer lists (background, room, screen, foreground). The DLL finds them by their place and shows the layers of the chosen side.
- Films: two plain WMV files in wgrd_data. The game's own player is used; at 0x74e68d the reader gets the file (IWMSyncReader::Open) instead of the packed stream. If Windows refuses the file, the packed stream is used.
- Volume, start and stop: hook on the player's step function (vtable slot 0x196c8a4). The music fader is lowered while a film is heard and set back afterwards. Switched off since 1.22.1 (SOUND in src/menu.cpp): the films are silent and the music goes on.

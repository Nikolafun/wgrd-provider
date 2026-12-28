# WGRD provider 0.72.14-test

A small native DLL for Wargame: Red Dragon mods (game revision 131545). License: Apache 2.0. Not connected with Eugen Systems.

> **Source code only.** The loader's author signs every single build of a mod DLL himself; a DLL without his signature must not be
> published in the mod manager or anywhere else. Build it for your own PC, and ask him before you give a build to others.
> `AGENTS.md` is the short version for an AI that continues the work.

| Feature | Data file | What it does |
| --- | --- | --- |
| Loadouts | none, entries in the mod's NDF data | Customization menus in the armory. Picks between prebuilt units of the mod. The variants of one menu share one card limit, and the armory lists only the chosen one, always in the place of the first one. A transport with variants has a menu of its own, drawn below the one of the unit it carries. |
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

Menus of a coalition: `Menu = 256 * coalition + number` (1 NORAD, 2 SOVKOR, 3 Germany and Canada, 4 USSR and East Germany, 5 USA and South Korea, 6 East Germany and Poland, 7 USSR and Poland). Such an entry counts only while a deck of that coalition is open, and then replaces the usual menus of its units, so
a unit of one nation can be an option of the other nation's card there and stays a card of its own in every other deck. The coalition itself is made in the deck window: big flags for the nation and its partner (a panel of the
mod, 36 pictures, at 901.25, 77.5; without it two lists) (`ALLIES` in src/specs.cpp, one line per pair; texts `DS_ALLY`, `DS_ALONE`, `DS_LOSS` (or `DS_LOSS1` to `DS_LOSS6`, one for each coalition) in the mod's interface_outgame.dic).

Without the extension, or without such objects, the DLL uses tags instead. A unit joins a menu through its NDF property `AliasName`:

    AliasName = "T-80UM #menu 1 3.2.2 2.0.1"

| Part | Meaning |
| --- | --- |
| `#menu 1` | menu number, 0 to 9 here, 0 to 255 in NDF entries |
| `3.2.2` | number of options in the three lists, 1 to 8 each (a list with 1 option has no pieces in the picture), at most 64 units together |
| `2.0.1` | the options of this unit, counted from 0. `old` marks a unit that only counts as a variant in older decks |

Combinations may be missing, but `0.0.0` must exist. A list with only one possible option for the choices above it is not shown, unless that is not its first option: then the row stays as it is, and a pick there changes the lists above.
Two units with the same options, or different list sizes inside one menu, switch the menu off. The log names it.

The picture is a container of the mod at x = 356 + panel number / 16, y = 455.5 from the top, left of the unit card, and its lists open below it; panel number (menu number % 8; menus from 200 on: menu number % 8 + 8; 160 to 199: menu number - 144; panels from 32 on are for transports: x = 356 + (panel number - 32) / 16, y = 513.5, drawn below the menu of the unit; menus 129 to 143 have one each at x + 1/64, panels 96 to 110; menus 145 to 159 at x + 3/64, panels 128 to 142; in a menu of a coalition the numbers 0 to 63 share panel 112 + 2 * (coalition - 1) and 64 to 127 the next one: "which nation's version", with six pieces for the names of each menu behind the usual ones; menus 221 to 223 and 216 to 219 have panels 56 to 62, for transports, too; menus from 224 on have one each: panel number menu - 160, x = 356 + (panel number - 64) / 16 + 1 / 32, y = 455.5) in the armory's foreground components, so menus with the same lists can Since 0.68.5 there are 256 more menus: `Menu = 4096 + 256 * coalition + number` for the menus 256 to 511. 256 to 383 have the panels 160 to 287 (x + 1/128, 3/128, 5/128, 7/128 for each 32 of them, y = 455.5), 384 to 479 the panels 288 to 383 for transports (x + 1/64, 1/32, 3/64, y = 513.5). A menu may have 128 combinations.
share one picture (menus 0, 8, 16 ... use the first). Up to version 1.11.0 each menu had its own picture. Its pieces, in this order:
background; per list its rows: normal, highlighted, pressed; then per list a title and its options: normal, marked, highlighted.
The game expects textures with premultiplied alpha.

## Destructible woods and town blocks

`src/destruct.h`. Heavy high explosive (shells, bombs and missiles with at least 3.5 points of damage; no tank guns, no autocannons, no cluster) wears down the wood and the town block it lands in, three runs with napalm burn a wood down.
Woods that are gone count as open ground for sight, cover and speed. A block that is gone can not be entered, gives no cover, and squads inside lose half of their strength. Its houses go down into the ground and are gone (`Lowered`, picture only; plants stay, except where a shell or bomb hit). In the very far view the game shows a finished picture of the whole map in tiles; and the ground picture for near has dark shapes under all houses and woods. In both, what is gone is painted over in the tiles while they are loaded (`src/afar.cpp`, `src/paint.h`), so names and zones stay above it and nothing is drawn extra. And vehicles and squads find their way through it: `src/ways.h` puts circles into the free ground of their route networks, at the end of the step in which the block fell.
All of it is worked out in the simulation step, in whole numbers, from the explosions of the simulation. The log writes a check sum every 300 steps (`destruct: step`): it must be the same on every computer.
The two numbers `WOOD_BEARS` and `BLOCK_BEARS` say how much they bear, counted in the HE of the unit card: 100 for a wood (or three runs with napalm, the bombs of one run count once), 150 for a town block. A heavy missile counts three times its HE. A fallen block leaves light smoke (`FX_ZZ_Collapse` of the mod) and rubble: the game's own ruins of its houses, pressed flat. Both are only pictures.

## Rockets that disappear

`src/tips.h`. A model of the mod may hang its rockets on bones named `dkws_tip_01`, `dkws_tip_02` ... (up to 12, children of `canon_01`, in the order of firing). When the launcher has fired that part of its salvo the bones are folded up, after loading they are back. Works for indirect missiles and rocket artillery. Pictures only.

## Build

Windows: `build.bat`. Linux: `build.sh`. Both need Python 3 and install the pinned compiler `ziglang==0.17.1` from PyPI.

Expected SHA-256 of `out/wgrd_provider.dll`:

    4e077a3905b4e9e575e943fca016d40c1431d9ebf419e21e237afb697557db82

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
| 0x12bea8a, 0x12bebe6, 0x12bfba6, 0x12bfe45 | calls to the armory list filter; the last three also put the chosen variant into the list's own copy of the row | Loadouts |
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
The Unload and Land buttons work for these planes while they fly: the player clicks a place, which sends a move order and a queued unload (or land) order.
Press, pull and release instead of a click also chooses the landing direction. The direction travels in the unused second point of the
move order, so every computer gets it with the order; it is taken out again before the game carries the order out.
Four calls in the order panel are redirected for that. Nothing of it runs inside the simulation.

### The hold (src/hold.h)

A plane carries several units: `slots` in cargo.txt is its room, the lines below it name the units that take another number of slots than usual
(infantry 1, vehicles 2). Without the line `slots` a plane carries one unit, as in the game.
The game keeps one load for each transporter. Each load also points back to its transporter, and that is all this part uses: nothing extra is stored.
While the game's own function loads or unloads a unit, its single place is lent to that unit. Redirected are the test for the mouse pointer (three calls),
the test of a unit on its way, the comparison in the loop that joins companies, the loss of a transporter (one call), and the start of three functions
(unit in, unit out, company out). Units that leave get their own place on a circle around the plane, eight in the first ring.
All of it runs in the simulation step with the same values on every computer. The name label of such a plane shows an inventory, for the own team only: one cell for each slot, and a unit with its sign over as many cells as it needs.
The loading order of the two companies has its own test for "transporter is empty" (calls 0xd16c6e and 0xd16f12); for a plane it asks for room instead. Without that, only the first unit gets in. The game's last step waits until transporter and unit are at a meeting point, which a standing plane never reaches; `HoldStep` therefore sends the
game's own "gets in" message (0xd17900) as soon as a unit with that order stands next to a plane on the ground. `wheels` in `cargo.txt` is how far the model reaches below its middle.
Tested with the game's own functions on emulated memory; not yet in a battle.

### Airbase (src/base.h, src/runway.h) and roads (src/roads.h)

The airbase is put away since 0.63.0: the mod has no base and `cargo.txt` has no `base` lines, so none of its hooks is set and the planes come from the edge of the map. The code stays for later. Landing on roads is not touched by this.

`plane` and `base` lines in cargo.txt: such a plane can only be bought while its player has a standing base, and a new plane starts there instead of at the map edge.
A base is a building of the mod whose model is a runway. Its place and direction come from the place module of the unit (+0x30, +0x70). The first plane stands on the start of the runway, others beside it;
they taxi behind the runway and wait until nobody is taking off. `Floor` is the ground or the top of a runway, whichever is higher.
The game asks every production order on every computer whether it can be carried out (slot 9 of the order's class, 0xc0cfb0); there the order for a plane without a base is refused. Without `base` lines nothing changes.
Landings follow roads: the game keeps the routes of land vehicles as one block, with points in the middle of the roads and links between them (in memory without the file's sign GRA3, so its parts are checked instead). The plane takes the road
closest to the ordered place that has a long, not too bent way without a bridge, and rolls out along it. From a road it also takes off along the road. Without a road within 1.5 km it lands as before.
Rule for all of this: a decision may depend on steps, simulation values and the network number of a unit (`NetName`), never on the unit numbers of the game (they differ from computer to computer, found in the logs of a real battle), on the order of its lists, on addresses, the clock of the computer, what the interface asked before or what an earlier battle left behind.

A plane on the ground only takes off after two clicks on the map within a second, or after "Unload" / "Land" and a place. A single click, or a unit that wants to board, leaves it where it is. The bases of a team are there for all its players.
Planes come with the base: when a deck is turned into the list of units that can be bought (0xbbdc60), two planes are added for each card of a base. They need no card and no activation points.
A number behind a `plane` line is the room of that plane; without it `slots` counts.

### Deployment anywhere (src/deploy.h)

In the deployment phase a unit may be put anywhere on the map. Outside the own zone it waits at the free place of the zone with the shortest drive to it (Dijkstra over the road net, across country counts twice; helicopters: the closest place) and gets the game's own order for reinforcements when the battle starts.
Redirected are three questions "is this place in the zone" (0xbd9108 and 0xbd920e under the mouse, 0xc0d051 when the order is checked; not the one of the computer player) and the call that makes one unit of an order (0xc08cb7). The clicked place travels inside the game's order, so every computer works out the same waiting place.

### Group speed and ways (src/group.h)

The mod brings a button (container `GroupSpeedPanel`). While it is on, a move order for several ground units carries a sign in its second point (slot 61, see the routes below), and on every computer they keep to the speed of the slowest one until they arrive or get another order.
With Shift held, the ways of all own units are drawn, and after an order for four seconds those of the units that got it. They are the points of the game's own path search (`TTargetWithPath`, +0x94, 32 bytes each), only read.
Colours by order: move green, fast move yellow, attack red, reverse blue. A way is worked out once and then only gets shorter from the near end; every drawn piece is found again by its far end, so nothing is laid anew while units drive. Queued orders (Shift) follow as straight lines: every order for a place is written down when it is carried out, and a unit's current way tells which of them are done.
Not yet tested in a battle: all of this section, the deployment and the changes to take-off.

### Scenery (src/weather.cpp)

`ground` in weather.txt shortens `LevelBuild_Mid`, and the scenery reads the same value. So the distances of the map's scenery (`Range`, +0x5c in its levels) are pointed to copies with the game's own numbers times `lod` percent.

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

`Points + 100` (103: three places on the way) also lets the player take over the missile in flight: it can be selected and flies its plan until it gets an order. Then a click on the ground sends it there, low, where it circles; attack or fire position makes it hit; Shift adds places.
### Fast mode for old howitzers

With Caps Lock on (or after another key chosen in the options), an order for a place carries one more bit in the mark that group speed uses. On every computer the guns of the units in that order (indirect shells, power 200, at least 20 s of aim) then aim in a third of the time, 10 s at least, with 1.3 times the spread, until their next order without it (src/fast.h). While such a unit is selected and Caps Lock is on, the ring at the mouse is the spread of the next order (call 0xbdf76c) and a line shows the aim time and the spread in metres, also while a fire position is chosen. Nothing in the mod's data changes.

Guided shells: a howitzer can carry them as a second weapon with its own stock. A shell in an arc with a spread of 1.5 units or less in the mod's data counts as one. With Caps Lock on the next order takes the guided shells, without it the normal ones; the weapon that has to wait gets a copy of its data with a range of zero. The line at the mouse then shows how many guided shells are left.

Such a missile has fuel (src/fuel.h): `missile` in weather.txt, metres it can fly (12000), or 1.3 times the way of its plan if that is longer. While it is selected a ring shows how far it still gets: light blue, amber below half, red below a quarter. Without fuel it blows up in the air and hurts nothing; one that is about to hit still does. All players need the same number.
`Points = -1` is a cruise missile that cannot be given a route: it flies low and straight to its target. `Points = -2` does the same high up (2300 m), like the old supersonic P-35: quick, but easy to see and to shoot at. It cruises level above the hills and comes down in one long curve that gets steeper and more than twice as fast; one with a `Maxspeed` above 80000 (3M44) even faster. Every cruise missile ends in such a curve, without a corner. Missiles from launchers land somewhere in a circle around their marker: `DispersionAtMinRange` and `DispersionAtMaxRange` of their ammunition. A value of 1 means exactly on the marker.
`Points = 0` makes the launcher ballistic: no places on the way. The missile flies one parabola, worked out anew in every step from its place, so it also ends on a target that drives.
All other missiles of such launchers fly low: 26000 above the ground, they follow it and the route, and dive from close by. One from a plane goes down to that height, one from a truck climbs out of its tube first.


### Multiplayer: what may be remembered

Everything the simulation remembers in this DLL belongs to one battle. `Battle()` (src/main.cpp) counts battles by the world and the step number; each part compares the count with the one it saw last and forgets all when it changed (`NewBattle`, `RoutesNew`, `PacesNew`). Otherwise a computer that has played before comes to other results than one that was just started: a helicopter with the number of a cargo plane of the battle before, for example, counted as a plane for all weapons. For the same reason there are no short cuts like "nobody has used this yet", and hooks that are put in late are put in at the first step of a battle.

### Looking for a desync

Every five seconds `Record` (src/command.cpp) writes the places of all units into `wgrd_sync.bin` next to the game; the file of the start before is `wgrd_sync.previous.bin`. All numbers are 32 bits. A battle begins with `SYNC`, 0, battle, step; then come blocks `STEP`, count, step, sum over all places, and for each unit its network number, x and y (floats). Two players' files show the first step and the unit where their battles part. Nothing is sent, and the files may be deleted.

A block that falls throws up earth and dust between its houses (`Dust`, pictures and sounds only). Lights go out where the houses are gone.

### Unit card

`src/card.cpp`: artillery (`ProjectileType` 1 with `TirIndirect`: rockets, howitzers, mortars) shows its reload time (`TempsEntreDeuxSalves`) where the game puts the rate of fire, as missiles do. Its empty rows are left out, instead there are the smallest range (`PorteeMinimale`), the time to aim (`TempsDeVisee`), the salvo (`NbTirParSalves`, `TempsEntreDeuxTirs`) and its price in supplies (`SupplyCost`). The dispersion of a missile is `DispersionAtMaxRange` in metres.

### Line of sight

Hold the key (Alt at first), or press it shortly to leave the tool on and once more to take it away: a disc of 3500 m around the mouse, or around the own land unit next to it, shows what a land unit there would see (src/los.h, drawn by `Sight` in src/weather.cpp): green is seen, black is not (a wood in between counts as not seen). Rings show the ranges of that unit's weapons with the names of up to two weapons for each (white: ground targets, blue: helicopters or planes), with the place on a standing town block it shows the view of a squad inside: from the middle of the block, a floor higher, and its own houses are no walls (`HomeAt`), two short presses of the key change to the view from the street and back; and a yellow ruler goes from the nearest selected unit, or from the place where the key was pressed, to the mouse. Heights, buildings and woods are read from the map once and kept in `wgrd_data\sight_<map>.bin`; these files can be deleted safely. It is an estimate made from the map: smoke is not in it, and how far one sees into a wood (40 m) is our own number. Interface only; the grid is read in the simulation's thread, but nothing there depends on it.

### Keys

The keys of the tools stand in the game's own list of keys (options, controls), so the player changes them there: next unit in the group (Tab), line of sight (Alt, hold or short press), quick fire (Caps Lock), same speed for the group (none). The mod brings four `TUserInputBinding` with their values, `$/GameOptionsInterface/KeyNext`, `KeySight`, `KeyCareful` and `KeyPace` (numbers 40 to 43 in the list), and the game itself keeps two actions from sharing a key. The values are kept in `wgrd_data\options.txt`, not in the player's profile, which must stay readable without the mod (`WeatherOptions` in src/weather.cpp, src/keys.h). A tool whose key the player has not chosen gives way when the game uses that key: the first tool then takes the key left of 1 or the backslash. Without the entries in the mod the first keys count.

### Cards of a deck

In the deck a card can be pulled to another place in its row (src/drag.h), while the deck is built and in the overview of the deck: the DLL changes the order in the list of the open deck and raises its counter, as the game does after a change. A green bar shows the place.

### No rout

Once a step the game looks which units give up (0xbf6370, called at 0xbdb2a9). It asks for each unit whether it has calmed down (0xbf5f30, called at 0xbf65ec); the answer is always yes now. Fear still makes units shoot worse. Every player needs the DLL.

The look itself has to run. A plane that is sent home gets the same mark as a unit that runs (company + 0x71), only this look takes it away again, and only then the plane is back in the airport. Up to 0.69.9 the whole look was left out: planes stayed on their mission for ever.

### Tab

With several units selected, Tab (or the key chosen in the options) gives the orders to one card of the group after the other, Shift + Tab goes back, after the last one the whole group has them again (src/view.h). A card is a company: all vehicles bought together. A selection of one company has no cards, there Tab goes through its vehicles. It uses the game's own selection inside the selection (s + 0x30): orders take it when it is not empty (0x1318dc0). The game empties it whenever it copies the selection (0x9b0ab0, hooked); the DLL puts it back until something else is selected. The selection exists only on the player's own computer and orders are sent by the game as always, so other players' games see nothing of it.

When Tab is pressed while the game waits for a place to fire at (order 2 of the manager 0x51a500), that order is begun anew for the picked units (0x1358d50): the game keeps the list of units from its beginning, also for the lines it draws.

The group panel stays while a card is picked, with the panel of the picked units below it. The group panel wants ids of companies, not of units: 0x11f2080 turns one into the other (entry +0x138 of the interface, id at +0x18). The game marks a card only when all its units are picked (0x11e39d5).

## Effects (src/command.cpp, Look)
The mod's effects `FX_ZZ_Shipblast_Small` and `FX_ZZ_Shipblast` (copies of the game's own explosion of a ship) are looked up by name and drawn where a rocket of a rocket launcher lands and where a steerable missile is shot down. Without them in the mod nothing extra is drawn.

## When the game freezes
A thread in `src/main.cpp` looks once a second whether the game's window still answers. After ten seconds without an answer it writes `FREEZE` into `wgrd_provider.log`: the last simulation step and picture, who holds the DLL's locks, and the callers of every thread, twice. It changes nothing.

## Lights in towns (src/lights.h, src/weather.cpp)
Needs `lights 1` in weather.txt. No map is changed: during the first minutes of a battle the kind of ground is read at places on a grid, and where it is one of the five kinds of building a light is put with some luck.
They are drawn like the rain, as soft triangles below the interface, with the matrix of the battle's camera. A light behind a hill fades out. At most 1800 are drawn in one picture. The places are kept in `wgrd_data/lights_<number>.bin`, so the next battle on the map has them at once. Picture only; not seen in the game yet.

## Ground at every zoom (src/weather.cpp, Ground)
The game's ground shader fades from detailed fields to a baked picture between 0.4 and 0.85 of the graphics value `LevelBuild_Mid`; the two have different colours. The value is made smaller during a battle (`ground` in weather.txt) and restored afterwards. Picture only.

## Steerable missile flight (src/command.cpp)

A missile unit that has company orders flies one ballistic arc: steep climb, coast, dive on the goal. It leaves the launcher slowly, turns at most about 17 degrees per second and gets faster in the dive, 2.2 times at most. An order that points at the ground or at a unit ends in a dive; a move order (goal more than 40000 above the ground) makes it climb to 160000, fly there level and circle until the next order. Launchers whose ammunition is an indirect missile (`ProjectileType` 5 with `TirIndirect`) raise their tubes to the launch angle (0xDAB99E). Rockets without guidance (`DispersionAtMaxRange` above 2000) are raised to 35 degrees and fly a flatter arc, all others to 50. Missiles whose ammunition is marked `IsSubAmmunition` use the cluster explosion.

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

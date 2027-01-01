# Cargo planes

Transport planes that take off, land on fields or roads, and carry several units.

[All features](../../README.md#features)

## What you see

- They roll, circle and land instead of hovering.
- The label shows what is inside.
- An arrow shows the landing direction.
- They fly high unless the altitude button brings them down.
- Airborne squads and light vehicles jump out of a flying plane with parachutes. Their cards have a small parachute.

## How to use it

Load a plane on the ground. In the air press **Unload** or **Land** and click a place; press, pull and release sets the direction.
Paradrop: **Unload** and a place in the air, when something inside can jump. **Land** always lands.

## Code

| File | Job |
| --- | --- |
| [`src/cargo.cpp`](../../src/cargo.cpp) | flight and orders |
| [`src/hold.h`](../../src/hold.h) | several units in one plane |
| [`src/drop.h`](../../src/drop.h) | paradrop |
| [`src/chutes.h`](../../src/chutes.h) | the parachutes, picture only |
| [`src/roads.h`](../../src/roads.h) | landing on roads |
| [`src/base.h`](../../src/base.h) | airbase, switched off now |
| [`src/runway.h`](../../src/runway.h) | runway of the airbase |
| [`src/arrows.h`](../../src/arrows.h) | landing arrows |

## How it works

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

### The hold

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

### Airbase and roads

The airbase is put away since 0.63.0: the mod has no base and `cargo.txt` has no `base` lines, so none of its hooks is set and the planes come from the edge of the map. The code stays for later. Landing on roads is not touched by this.

`plane` and `base` lines in cargo.txt: such a plane can only be bought while its player has a standing base, and a new plane starts there instead of at the map edge.
A base is a building of the mod whose model is a runway. Its place and direction come from the place module of the unit (+0x30, +0x70). The first plane stands on the start of the runway, others beside it;
they taxi behind the runway and wait until nobody is taking off. `Floor` is the ground or the top of a runway, whichever is higher.
The game asks every production order on every computer whether it can be carried out (slot 9 of the order's class, 0xc0cfb0); there the order for a plane without a base is refused. Without `base` lines nothing changes.
Landings follow roads: the game keeps the routes of land vehicles as one block, with points in the middle of the roads and links between them (in memory without the file's sign GRA3, so its parts are checked instead). The plane takes the road
closest to the ordered place that has a long, not too bent way without a bridge, and rolls out along it. From a road it also takes off along the road. Without a road within 1.5 km it lands as before.

A plane on the ground only takes off after two clicks on the map within a second, or after "Unload" / "Land" and a place. A single click, or a unit that wants to board, leaves it where it is. The bases of a team are there for all its players.
Planes come with the base: when a deck is turned into the list of units that can be bought (0xbbdc60), two planes are added for each card of a base. They need no card and no activation points.
A number behind a `plane` line is the room of that plane; without it `slots` counts.

### Paradrop

`drop <unit> <unit> ...` in cargo.txt names who may jump. The order travels like the one for unloading, with another number in its second point (`JUMP`), and no order to land follows it. The plane slows down over the place, high or low, and one unit
leaves every 0.4 s, vehicles first. From high up they fall free first and the parachutes open 200 m above the ground. A unit that jumps is unloaded at once with the game's own two functions and then put at the height of its parachute in each step, for 60 steps (12 s) and the free fall. So it is a real unit in the air: weapons with a range against helicopters can shoot it down. It lands suppressed, and if the plane is lost it keeps falling. An empty supply crate is taken off the map after three seconds, and what a loaded supply truck still carries takes room in the hold (1000 one slot).
A squad inside a vehicle gets a parachute of its own and lands next to it. What may not jump stays inside until the plane lands.
The parachutes are drawn as triangles over the landscape, from the list of jumps; nothing goes back into the battle. Tested with the game's own functions on emulated memory.

### Supplies

`crate <unit> <n>` in cargo.txt, one line for each side: a supply truck or supply helicopter that stands next to a plane on the ground for two seconds gives its supplies to it, 40 in each step. Its bar gets shorter, 1000 take one slot of the hold.
A supply truck with room takes what is in a crate next to it; a full truck that stands next to a crate for two seconds takes the whole crate along (60 % of its speed) and puts it down where it stops next, also when its order is broken off.
"Unload" and a place in the air drops them in crates with n each, one every 0.4 s, after the units. Where a crate comes down the named unit of the mod appears with these supplies. It is made by the game's own function for bought units (0xc0a330), in the simulation, from the same numbers on every computer.
What is in the plane when it is lost is lost. Bases do not give supplies to a plane. The table has a fixed size, nothing is allocated. Tested with emulated memory, not yet in a battle.

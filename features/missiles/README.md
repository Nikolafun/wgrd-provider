# Planned, steered and ballistic missiles

Missiles that fly a route you plan, that you steer in flight, or that fall in a ballistic arc. All can be shot down.

[All features](../../README.md#features)

## What you see

- One click is one missile, with places on the way.
- Steered missiles can be selected in flight; a ring shows how far the fuel lasts.
- Ballistic missiles climb, coast and dive.
- Small explosions where a missile is shot down.
- Long range air defence and long air to air missiles (AMRAAM class) can shoot down ballistic missiles.

## How to use it

Select a launcher and choose **fire position**. Shift + click sets places on the way, a click on the target adds a missile, a right click sends the order.

## Code

| File | Job |
| --- | --- |
| [`src/routes.h`](../../src/routes.h) | planning and flying a route |
| [`src/command.cpp`](../../src/command.cpp) | flight, interception, effects |
| [`src/fuel.h`](../../src/fuel.h) | fuel and its ring |
| [`src/schema.cpp`](../../src/schema.cpp) | the data class for the mod |

## How it works

`TRouteLauncherDescriptor ( Unit = <launcher>  Points = 5 )` marks a launcher whose missiles fly a route that the player plans before the launch. Its missiles take no orders in flight; steerable missiles of all other launchers work as before.
Planning: button "fire position"; every click is one missile, never more than the selected launchers still carry (up to 8 targets). A second click on the same target adds one more missile there; Shift + click before the target sets places on the way (planes). The order goes out with the last missile, or earlier with a right click or a double click; a right click with an open place takes that place back. Launchers take turns; one without a missile gets no order. A launcher that has fired what was asked is held until its next target. A route ends when its launcher is dead or gone, and for planes when they have fired or fly away.
In a multiplayer battle each place travels as a copy of the "fire position" order, packed into the second point that such an order carries. The call at 0xb3157e, where every computer carries out an order for a place, takes the copies out again. No other message is sent.

`Points + 100` (103: three places on the way) also lets the player take over the missile in flight: it can be selected and flies its plan until it gets an order. Then a click on the ground sends it there, low, where it circles; attack or fire position makes it hit; Shift adds places.

### Fuel and kinds of missiles

Such a missile has fuel (src/fuel.h): `missile` in weather.txt, metres it can fly (12000), or 1.3 times the way of its plan if that is longer. While it is selected a ring shows how far it still gets: light blue, amber below half, red below a quarter. Without fuel it blows up in the air and hurts nothing; one that is about to hit still does. All players need the same number.
`Points = -1` is a cruise missile that cannot be given a route: it flies low and straight to its target. `Points = -2` does the same high up (2300 m), like the old supersonic P-35: quick, but easy to see and to shoot at. It cruises level above the hills and comes down in one long curve that gets steeper and more than twice as fast; one with a `Maxspeed` above 80000 (3M44) even faster. Every cruise missile ends in such a curve, without a corner. Missiles from launchers land somewhere in a circle around their marker: `DispersionAtMinRange` and `DispersionAtMaxRange` of their ammunition. A value of 1 means exactly on the marker.
`Points = 0` makes the launcher ballistic: no places on the way. Only long missiles can shoot such a missile down, unless its `Maxspeed` is below 50000 (an old, slow rocket): then every weapon with a range against missiles can. The missile flies one parabola, worked out anew in every step from its place, so it also ends on a target that drives.
All other missiles of such launchers fly low: 26000 above the ground, they follow it and the route, and dive from close by. One from a plane goes down to that height, one from a truck climbs out of its tube first.

### Steered flight

A missile unit that has company orders flies one ballistic arc: steep climb, coast, dive on the goal. It leaves the launcher slowly, turns at most about 17 degrees per second and gets faster in the dive, 2.2 times at most. An order that points at the ground or at a unit ends in a dive; a move order (goal more than 40000 above the ground) makes it climb to 160000, fly there level and circle until the next order. Launchers whose ammunition is an indirect missile (`ProjectileType` 5 with `TirIndirect`) raise their tubes to the launch angle (0xDAB99E). Rockets without guidance (`DispersionAtMaxRange` above 2000) are raised to 35 degrees and fly a flatter arc, all others to 50. Missiles whose ammunition is marked `IsSubAmmunition` use the cluster explosion.

### Effects

The mod's effects `FX_ZZ_Shipblast_Small` and `FX_ZZ_Shipblast` (copies of the game's own explosion of a ship) are looked up by name and drawn where a rocket of a rocket launcher lands and where a steerable missile is shot down. Without them in the mod nothing extra is drawn.

### Shooting down ballistic missiles

Allowed: missiles with several shots per salvo and a range against missiles (`PorteeMaximaleProjectile`, +0x84) of 2200 m or more, and single ones of 2800 m or more. Against a ballistic missile their range is 1.5 times as long, because it is in reach for a few seconds only, and one shot hits with 65 % at least (50 % for single air to air missiles). Range: table entries 0xc2babc and 0xc2bb5c; chance: 0x19b4834 (`TModernWarfareHitRollRule`). Other missiles keep the values of the mod's data.

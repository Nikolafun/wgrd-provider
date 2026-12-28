# Breakable buildings and forests

Heavy HE brings down town blocks and woods, napalm burns woods. What is gone is gone for sight, cover and routes too.

[All features](../../README.md#features)

## What you see

- Houses sink into the ground and leave rubble and light smoke.
- A fallen block gives no cover and can not be entered. A fallen wood hides nobody.
- Vehicles drive through the free ground.
- The far view of the map shows the gaps as well.
- A supply base (FOB) that is destroyed blows up and hurts what stands next to it.

## How to use it

Nothing to press. A wood bears 75 HE or three runs with napalm, a town block 100 HE. Howitzers, bombs, rockets, mortars, tank guns and heavy infantry weapons count, autocannons and machine guns do not. Heavy missiles count three times.

## Code

| File | Job |
| --- | --- |
| [`src/destruct.h`](../../src/destruct.h) | damage, sight, cover, rubble |
| [`src/ways.h`](../../src/ways.h) | new ways through the free ground |
| [`src/afar.cpp`](../../src/afar.cpp) | the ground picture and the far view |
| [`src/paint.h`](../../src/paint.h) | paints open ground into that picture |

## How it works

`src/destruct.h`. High explosive (bombs and missiles with at least 3.5 points of damage, shells and rockets of guns, tanks, mortars and squads with at least 2; no autocannons, no cluster) wears down the wood and the town block it lands in, three runs with napalm burn a wood down.
Woods that are gone count as open ground for sight, cover and speed. A block that is gone can not be entered, gives no cover, and squads inside lose half of their strength. Its houses go down into the ground and are gone (`Lowered`, picture only; plants stay, except where a shell or bomb hit). In the very far view the game shows a finished picture of the whole map in tiles; and the ground picture for near has dark shapes under all houses and woods. In both, what is gone is painted over in the tiles while they are loaded (`src/afar.cpp`, `src/paint.h`), so names and zones stay above it and nothing is drawn extra. And vehicles and squads find their way through it: `src/ways.h` puts circles into the free ground of their route networks, at the end of the step in which the block fell.
All of it is worked out in the simulation step, in whole numbers, from the explosions of the simulation. The log writes a check sum every 300 steps (`destruct: step`): it must be the same on every computer.
The two numbers `WOOD_BEARS` and `BLOCK_BEARS` say how much they bear, counted in the HE of the unit card: 100 for a wood (or three runs with napalm, the bombs of one run count once), 150 for a town block. A heavy missile counts three times its HE. A fallen block leaves light smoke (`FX_ZZ_Collapse` of the mod) and rubble: the game's own ruins of its houses, pressed flat. Both are only pictures.

A block that falls throws up earth and dust between its houses (`Dust`, pictures and sounds only). Lights go out where the houses are gone.

Supply bases: `Killed` in `src/command.cpp`. The game plays the explosion of the data (`DeathExplosionAmmo`) for vehicles and aircraft alone, buildings only fade away. Now a building whose data names an explosion gets it too: damage and radius are those of that ammunition in the mod, the picture is that of a ship that blows up. It happens in the step of the simulation in which the building dies, so it is the same on every computer.

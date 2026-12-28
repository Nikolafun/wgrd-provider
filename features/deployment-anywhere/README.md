# Deployment anywhere

Like in newer games of the kind: in the deployment phase a unit may be placed anywhere on the map and drives there when the battle starts.

[All features](../../README.md#features)

## What you see

- Units outside the own zone wait at the best place of the zone.
- They start by themselves with the battle.

## How to use it

Place units outside the zone in the deployment phase.

## Code

| File | Job |
| --- | --- |
| [`src/deploy.h`](../../src/deploy.h) | all of it |
| [`src/cargo.cpp`](../../src/cargo.cpp) | puts it into the game |

## How it works

In the deployment phase a unit may be put anywhere on the map. Outside the own zone it waits at the free place of the zone with the shortest drive to it (Dijkstra over the road net, across country counts twice; helicopters: the closest place) and gets the game's own order for reinforcements when the battle starts.
Redirected are three questions "is this place in the zone" (0xbd9108 and 0xbd920e under the mouse, 0xc0d051 when the order is checked; not the one of the computer player) and the call that makes one unit of an order (0xc08cb7). The clicked place travels inside the game's order, so every computer works out the same waiting place.

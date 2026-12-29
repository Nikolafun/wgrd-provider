# Rockets that disappear from the launcher

Launchers look empty after they have fired. Picture only.

[All features](../../README.md#features)

## What you see

- Each rocket of the model is gone after its shot and back after loading.

## How to use it

Nothing to press.

## Code

| File | Job |
| --- | --- |
| [`src/tips.h`](../../src/tips.h) | all of it |

## How it works

`src/tips.h`. A model of the mod may hang its rockets on bones named `dkws_tip_01`, `dkws_tip_02` ... (up to 12, children of `canon_01`, in the order of firing). When the launcher has fired that part of its salvo the bones are folded up, after loading they are back. Works for indirect missiles and rocket artillery. Pictures only.

### Doors

A model with the bones `dkws_door_01` (left), `dkws_door_02` (right) and `dkws_door_03` (a mark under the middle of the opening) opens its roof doors while the rocket is raised: they begin at 0.6 degrees and are open at 6 degrees of elevation. The bones are turned in the picture only.

### Trailers

A model with `dkws_trail_01` on the hitch and `dkws_trail_02` at the rear axle of its trailer (both on `chassis`) swings the first bone, and everything on it, behind the vehicle: the axle is pulled along behind the hitch as a real one is. Picture only.

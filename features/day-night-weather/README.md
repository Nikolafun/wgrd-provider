# Day, night and weather

Time passes during a battle, clouds and rain come and go, and towns are lit at night. Picture only.

[All features](../../README.md#features)

## What you see

- Dawn, day, dusk and night.
- Rain, lights in towns, smoke and fire on damaged vehicles.
- Fields keep their colour at every zoom.

## How to use it

Settings are in `wgrd_data/weather.txt`. Without that file all of it is off.

**Potato mode:** a graphics preset for as little picture as possible. The mod adds it to the game's own list (Options, Video, graphics preset number 9); the DLL then also turns off rain, lights and burning vehicles and shows only the simplest houses and trees. The file `data/potato.txt` in `wgrd_data` does the same without the preset. It belongs to one computer alone: it changes nothing but the picture and is not part of the multiplayer code.

## Code

| File | Job |
| --- | --- |
| [`src/weather.cpp`](../../src/weather.cpp) | time, sky, fire, ground |
| [`src/rain.h`](../../src/rain.h) | rain |
| [`src/lights.h`](../../src/lights.h) | lights in towns |

## How it works

### Lights in towns

Needs `lights 1` in weather.txt. No map is changed: during the first minutes of a battle the kind of ground is read at places on a grid, and where it is one of the five kinds of building a light is put with some luck.
They are drawn like the rain, as soft triangles below the interface, with the matrix of the battle's camera. A light behind a hill fades out. At most 1800 are drawn in one picture. The places are kept in `wgrd_data/lights_<number>.bin`, so the next battle on the map has them at once. Picture only; not seen in the game yet.

### Ground at every zoom

The game's ground shader fades from detailed fields to a baked picture between 0.4 and 0.85 of the graphics value `LevelBuild_Mid`; the two have different colours. The value is made smaller during a battle (`ground` in weather.txt) and restored afterwards. Picture only.

### Scenery

`ground` in weather.txt shortens `LevelBuild_Mid`, and the scenery reads the same value. So the distances of the map's scenery (`Range`, +0x5c in its levels) are pointed to copies with the game's own numbers times `lod` percent.

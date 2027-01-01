# WGRD provider 0.98.22-test

A small native DLL for Wargame: Red Dragon mods (game revision 131545). License: Apache 2.0. Not connected with Eugen Systems.

> **Source code only.** The loader's author signs every single build of a mod DLL himself; a DLL without his signature must not be
> published in the mod manager or anywhere else. Build it for your own PC, and ask him before you give a build to others.
> `AGENTS.md` is the short version for an AI that continues the work.

## Features

Every mechanic has a folder with a page: what you see, how to use it, which files do it, how it works. The code itself is in `src`.

| Mechanic | What it does |
| --- | --- |
| [Line of sight tool](features/line-of-sight/README.md) | Shows what a unit would see from any place on the map, its weapon ranges, and a ruler. |
| [Breakable buildings and forests](features/breakable-buildings/README.md) | Heavy HE brings down town blocks and woods, napalm burns woods. What is gone is gone for sight, cover and routes too. |
| [Deployment anywhere](features/deployment-anywhere/README.md) | Like in newer games of the kind: in the deployment phase a unit may be placed anywhere on the map and drives there when the battle starts. |
| [Unit editor in the armory](features/unit-editor/README.md) | Menus on a unit card: choose the weapons, the missile or the skin, and the card changes to that variant. |
| [Decks: two specs, coalitions, moving cards](features/decks/README.md) | A deck can have two specs at once, more nations can join, and cards can be pulled to another place. |
| [Planned, steered and ballistic missiles](features/missiles/README.md) | Missiles that fly a route you plan, that you steer in flight, or that fall in a ballistic arc. All can be shot down. |
| [Quick fire and guided shells](features/howitzer-quick-fire/README.md) | Old howitzers can fire in a hurry with a wider spread. Guns with guided shells switch to them with the same key. |
| [Group speed, route lines, Tab](features/group-control/README.md) | Keep a group together, see where everybody goes, and give orders to one card of a selection. |
| [Command units with an aura](features/command-units/README.md) | Command units raise the veterancy of units near them and hold a zone while they drive. |
| [Cargo planes](features/cargo-planes/README.md) | Transport planes that take off, land on fields or roads, and carry several units. Airborne units jump out with parachutes. |
| [Take-off and landing on a runway](features/runway-takeoff/README.md) | On maps with a runway planes start and land there instead of appearing in the air. |
| [Better unit card](features/unit-card/README.md) | Artillery and missiles show the numbers that matter, and units with more than three weapons show all of them. |
| [Day, night and weather](features/day-night-weather/README.md) | Time passes during a battle, clouds and rain come and go, and towns are lit at night. Picture only. |
| [Rockets that disappear from the launcher](features/rocket-models/README.md) | Launchers look empty after they have fired. Picture only. |
| [Units do not run away](features/no-panic/README.md) | Units keep their orders under fire. Fear still makes them shoot worse. |
| [Soundpad](features/soundpad/README.md) | Plays your own sound files with a few keys. In a battle the other players with the same files hear them, too. |
| [Main menu and armory](features/main-menu/README.md) | A main menu with two sides and a film for each, and units in an open field in the armory, or on another map with a place for each side. |
| [Multiplayer and crash help](features/multiplayer-safety/README.md) | What keeps all computers of a battle equal, and what helps to find a mistake. |

## Folders

| Folder | What is in it |
| --- | --- |
| [features](features) | one folder for each mechanic |
| [src](src) | the source code, all of it |
| [data](data) | examples of the text files in `wgrd_data` |

## Where a mod sets it up

| Feature | Data file | What it does |
| --- | --- | --- |
| Loadouts | none, entries in the mod's NDF data | Customization menus in the armory. Picks between prebuilt units of the mod. The variants of one menu share one card limit, and the armory lists only the chosen one, always in the place of the first one. A transport with variants has a menu of its own, drawn below the one of the unit it carries. |
| Airfield | `wgrd_data/airfield.txt` | Planes that arrive in line with a runway start on the ground, roll and climb, instead of entering in flight. Evacuated planes fly back, land and stop there before the game takes them back. |
| Showroom | `wgrd_data/showroom.txt` | The armory shows units in an open field instead of the hangar. When the mod has put another map there, NATO, the East and ships get a place each. Two compared units stand close together. |
| Cargo planes | `wgrd_data/cargo.txt` | Transport units that fly, land, unload and take off like planes. |
| Command units | NDF | Units that raise the veterancy around them and hold a zone while they drive. |
| Missiles | NDF | Missiles that fly a route planned by the player, or a ballistic arc. They can be shot down. |
| Deck specs | NDF | Decks from two specs. |
| Weather | `wgrd_data/weather.txt` | Time of day, clouds, rain, burning vehicles. Picture only. |
| Main menu | two own films in `wgrd_data` | Buttons for two sides with a film each, and a check of the installed files. |

Airfield and showroom start only when their data file exists and is valid. The DLL contains no unit ids, unit names or prices and no map
positions, except the rough area of the hangar on the armory map. A mod can change its units or runways without a new DLL.

## Build

Windows: `build.bat`. Linux: `build.sh`. Both need Python 3 and install the pinned compiler `ziglang==0.17.1` from PyPI.

Expected SHA-256 of `out/wgrd_provider.dll`:

    2af1550b02d62c43322405d0ce0c3725e0b7313edb1d693b3e961c7bde310da0

Built twice on Linux in different folders with the same result. The Windows build has not been compared yet.

## What it changes in the game

Everything is done in memory. Each place is compared with the expected bytes first and left alone if it differs.
The table holds the places of the first features. Later ones are named on the pages in `features` or at the top of the source file;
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
| 0xbea9fd, 0x118aac7 | calls that look up what a coalition costs; alliances made by the add-on use the numbers of another one | Deck specs |
| 0x12bfb08 | call of the deck screen that asks which units follow the first one of a row; in an alliance the add-on answers for tanks | Loadouts |
| 0x1a0d6a8 | draw of a unit card in the armory (pointer), adds a small gear to units that have a menu | Loadouts |
| 0x19ba194 | plane placement (pointer) | Airfield |
| 0x19ba19c | plane movement step (pointer) | Airfield |
| 0xd2d850 | "has the evacuated group left" test (jump at the start) | Airfield |
| 0x1994448, 0x19a98c8 | table entries of the function that counts a dead unit (losses, kills, points): a steerable missile is left out, the experience for shooting it down stays | Missiles |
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

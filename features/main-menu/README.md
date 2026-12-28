# Main menu and armory

A main menu with two sides and a film for each, and units in an open field in the armory.

[All features](../../README.md#features)

## What you see

- Two buttons change the side.
- The menu says whether the installed files are the right ones.
- Land and air units stand outside instead of in the hangar.

## How to use it

Click a side in the main menu.

## Code

| File | Job |
| --- | --- |
| [`src/menu.cpp`](../../src/menu.cpp) | menu and films |
| [`src/check.cpp`](../../src/check.cpp) | check of the files |
| [`src/showroom.cpp`](../../src/showroom.cpp) | place in the armory |

## How it works

- Buttons: the light under the mouse fades in and out, a held button is darker, a released one flashes. The DLL writes the colour of the three pictures (+0x50 of a drawn picture, vtable 0x19e95ec).
- The mod adds four boxes to the main menu's layer lists (background, room, screen, foreground). The DLL finds them by their place and shows the layers of the chosen side.
- Films: two plain WMV files in wgrd_data. The game's own player is used; at 0x74e68d the reader gets the file (IWMSyncReader::Open) instead of the packed stream. If Windows refuses the file, the packed stream is used.
- Volume, start and stop: hook on the player's step function (vtable slot 0x196c8a4). The music fader is lowered while a film is heard and set back afterwards. Switched off since 1.22.1 (SOUND in src/menu.cpp): the films are silent and the music goes on.

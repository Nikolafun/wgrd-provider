# For an AI that continues this work

A 32-bit DLL in C++20 without libraries, loaded into `WarGame3.exe` (revision 131545) by WRG-Patcher. Build with `build.sh` or
`build.bat`; the compiler is pinned, so the same source gives the same file and the hash in README.md can be compared.

Rules of the loader's author
1. Use the API of `blacktearemos_extensions.dll` wherever it can do the job.
2. The source stays open, and he must be able to build it. He signs one build of one version; each update needs a new signature.
3. Values belong into the NDF data of the mod (`src/schema.cpp` registers the classes), so the mod changes while the DLL stays the same.
4. No unsigned DLL in the mod manager. Do not add a built DLL or an installer to this repository.

Rules of the code
- No unit names, ids or prices in the DLL. A mod without our NDF objects and data files must behave like vanilla.
- Compare the bytes in the game before every change and switch only that feature off when they differ. Say it in the log.
- Multiplayer: everything that runs inside the simulation may use simulation values, basic arithmetic and square roots only. Orders
  of the local player must travel as real orders. Drawing code must never write simulation values.
- When a feature moves into the extension's API or into plain NDF, delete it here.
- No game files in this repository: no textures, films, extracted NDF or disassembly listings.

Pages
- `features/<mechanic>/README.md` tells what a mechanic does, how it is used, which files do it and how it works. Change the page together with the code; a new mechanic gets a folder and a line in the table of README.md.
- The code stays in `src`. No copies of it in `features`.

Files
| File | Job |
| --- | --- |
| `main.cpp`, `common.h` | start, log, checked changes, text files, crash notes |
| `schema.cpp` | NDF classes of this DLL |
| `alliances.h` | alliances beyond the 31 names the data can hold, put into the game's lists at run time |
| `loadouts.cpp`, `menus.h`, `pairs.h` | customization menus in the armory, card limit, shared cards of alliances |
| `airfield.cpp`, `cargo.cpp`, `arrows.h` | planes on the ground, cargo planes, landing arrows |
| `command.cpp`, `routes.h` | command units, missiles, planned routes, effects |
| `specs.cpp` | decks from two specs |
| `menu.cpp`, `check.cpp` | main menu, check of installed files and multiplayer code |
| `profile.cpp` | one profile (decks) per mod, changed when the list of mods in `mods\load_order.txt` is another one than at the last start |
| `sounds.cpp` | soundpad |
| `showroom.cpp`, `weather.cpp`, `rain.h` | armory place, time of day, weather |

Tests so far: compiled DLL on emulated game memory, and single player by the mod's owner. Multiplayer was never tested with two PCs.
Open: the runway and showroom files are not in NDF yet; the extension's structures were read from its file and need its author's confirmation.

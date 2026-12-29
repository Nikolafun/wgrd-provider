# Soundpad

Plays your own sound files during the game. In a battle the other players with the same files hear them, too.

[All features](../../README.md#features)

## What you see

A small list at the left edge of the window, in the main menu and in a battle.

## How to use it

Put `.mp3`, `.wav` or `.wma` files into `wgrd_data\sounds`. The repository brings no sounds.

| Key | What it does |
| --- | --- |
| Ctrl+Alt+S | open or close the list |
| 1 to 9, 0 | play |
| Page Up, Page Down | another page |
| + and - | volume |
| Backspace | stop everything |
| Esc | close |
| Ctrl+Alt+D | play the first file, the list may be closed |

A number in front of a file name sorts the list and is not shown. New files are found when the list is opened.

## Code

| File | Job |
| --- | --- |
| [`src/sounds.cpp`](../../src/sounds.cpp) | keys, list, player |

## How it works

- While the list is open its keys do not reach the game. All other keys work as before.
- Windows plays the files (`mciSendString`), on a thread of its own, up to eight at once. The game never waits for a file.
- Nothing touches the simulation, so it cannot cause a desync. The files are not part of the multiplayer code.

### The other players

In a battle with others the add-on sends one short line through the game's own chat, `#wgrd <number> <sum of the file name>`, not the sound itself. The add-on of the others plays its own file of that name and keeps the line out of the chat. Who does not have the file hears nothing; who has no add-on sees the line.
At most one line in 0.7 seconds is sent. A muted player is muted here as well. The chat is not part of the simulation. Hooked: where the chat of a battle is made (0x13220b2) and where a line arrives after the mute list (0x1339d88). Not yet tested between two computers.

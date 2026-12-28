# Soundpad

Plays your own sound files during the game. Only you hear them.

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
- Nothing is sent to other players and nothing touches the simulation, so it cannot cause a desync. The files are not part of the multiplayer code.

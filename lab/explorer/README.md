<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Destiny explorer

Go to any zone of the game, also the cut ones nothing leads to any more, alone, with the servers on your own PC. There are no missions there and mostly
no enemies: you look around, on foot or flying through everything. It runs beside an installed release and changes no file of it or of the game.

> **Early, and not part of a release.** What was seen in the game and what was not is listed at the end.

| | Windows | Linux | macOS |
|---|---|---|---|
| With the emulator | yes | written, only tried against a stand-in for the game | not yet |
| Without the emulator (`native/`) | not yet | not yet | |

## Starting it

You need the release, your own copy of the game (chosen in the release's setup) and one Play on **This PC**, which sets up
the servers on your PC. Nothing else has to be installed on Windows; Linux needs `python openssl iproute2 xorg-xwayland cairo libx11 libxext`.

1. Start `EXPLORE.bat`, or on Linux `bash EXPLORE-LINUX.sh`. It finds the release, prepares the zones and starts the game itself; do not press Play.
2. Choose your Guardian and wait in orbit with all menus closed.
3. Press **Delete** for the list of places and choose one, or type its number in the explorer's own window.

`--check` tries everything except the game and says what is missing. For normal play start the release as always.

It uses your Guardian on This PC.

| Key | Typed | |
|---|---|---|
| Delete | a number, or part of a name | the list of places |
| Home | `fly` | fly on and off: you move where you look, jump goes up, crouch goes down |
| Page Up, Page Down | `faster`, `slower` | 4 to 400 metres a second |
| End | `next` | the next known spot of the zone, for when you are lost or falling |
| Insert | `remember` | remember this spot; End visits it from then on |
| | `maps`, `list`, `where`, `orbit`, `help`, `quit` | |

Unfinished zones miss floors and light, and the game may crash in them. Start again and try another one.

## Places without a start point

`explorer/atlas.json` names the zones of every map. Most have a start point of their own in the game's files. The others, the early Traitor's Ketch among
them, need places to stand in, which were worked out from the game's scenery. They are not in this repository. The explorer reads them from
`D1_EXPLORER_SPOTS`, else from `spots.json` in its folder (`%LOCALAPPDATA%\d1-explorer`, on Linux `~/.local/share/d1-explorer`), and leaves those zones out
without it:

```
{"<map>": {"<zone number>": {"spots": [[x, y, z, degrees], ...], "box": [x0, y0, z0, x1, y1, z1]}}}
```

`box`, the outline of the zone, is optional; it tells in which zone you are after flying to another one.

## How it works

A map's scenery is cut into numbered zones. The game loads a zone only through a record of an activity that names it. When a zone was cut its records
went, and the scenery stayed.

- **Five changed records.** Copies of three small package files make old quests' records point at the cut zones: a quest of the Moon opens the earlier Moon
  inside the map of Crota's End, two records open early zones under the finished Moon, one opens the early Ketch a second way, and a quest on Mars gets all its
  zones private. They are read from the player's own game with the release's own reader and lie in `<game>-mods`, which the emulator reads first.
- **The servers' tables.** The session gets a copy of `activities.tsv` in which rows no place needs lead to these starts.
- **The signature check.** The game verifies the signature of every package file, and a changed one cannot have one. A copy of the release's game patch, used
  for explorer sessions only, lets that check pass. A normal start has it on as always.
- **Going there.** In orbit the explorer writes the wanted activity into the running game, the way the project's lab tools do. From one place to the next it
  sets the game's own flag for "return to orbit" first. A zone without a start point gets one in the game's list of respawn points while it loads.
- **Flying.** `explorer/src/fly.c` runs once per tick and moves the local player's own Guardian. `build.sh` turns it into the two `.hex` files. On Windows it is
  put into the running game, on Linux it is part of the game patch.

Everything of a session is taken away when the game is closed, by a helper that only deletes files that are still exactly the ones the explorer made.
Addresses belong to build 56578; with another one it refuses to start.

| File | |
|---|---|
| `explorer/explore.py` | the session, the window, the keys, the way from place to place |
| `explorer/client.py`, `linux.py` | reading and writing the running game; the Linux release and session |
| `explorer/packages.py`, `worlds.py` | the changed records; the servers' tables |
| `explorer/release.py`, `start.ps1` | finding the release and what it can do |
| `explorer/overlay.py`, `overlay_x11.py` | the list and the line of text over the game |

A new cut place needs a line in `cut` of the atlas, and one in `changes` if no activity has a record for it. Add it at the end, so the numbers stay the same.

## What has been tried

- In the game, on Windows with release 0.1.34 and an earlier version of the explorer: place 1, the early Ketch, loads from orbit and can be explored.
- Not seen in the game: every other place, the list over the game, going from one place to the next, taking over a game that already runs, copying the
  Guardian. They ran against a small program that plays the game's part.
- On Linux nothing has run in the real game. The start with the release's script and servers, the changed records, the flight and the keys (KDE, Sway, X11) were
  tried the same way.

<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# strike_pandora: the project's own The Sunless Cell script (build 56578)

BullShcript source for the strike The Sunless Cell (world `strike_pandora`; activity 73 and the weekly and
nightfall strike activities that name the same world). It is **ours**: written for this project from the rows
of the content export. It is not Bungie's script and nothing here is copied from one (the existing
`strike_pandora` is a start-only stub that names the world and its start slice and nothing else). It is the
strike's own folder: load it with `D1_SCRIPTS_DIR_FOR=strike_pandora=<this folder>`. It is written the way
the four strikes of `cosmo_portal_2`, `mars_portal_1`, `mars_portal_2` and `venus_portal_2` were (see
`cosmo_portal_2/README.md` for the method).

Offline results only: the replay below is a unit test on the content export, with no emulator, no client and
no player. Nothing here says the strike works in game.

**The phase order, the start slice and the slice of each phase are from a live capture** (Xbox 360, build 51539) of
this same world, label `capture`; it is one run, so it gives an order and the slices the party moved through, not
timings or constants. Everything else (the flow inside a phase, which squads belong to which phase) is read from row
names and is labelled **ours** or **inferred**. An earlier version of this folder had the order from row names only;
where the capture disagreed, the capture won.

## Layout

| Path | What it is |
|---|---|
| `es/strike_pandora/strike_pandora.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/strike_pandora/strike_pandora/strike_pandora_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/strike_pandora/strike_pandora/enc_*_pandora.es` | one file per encounter bundle (squads, the encounter's flow) |
| `es/strike_pandora/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the two-part interaction) |

## The binder is written from the rows

The world's own group (`0xf29221f5`, shared by the three Dreadnaught strikes) holds the lifetime, the
lifetime timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`. No script of this folder is its
script. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle
0xf29221f5`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, a count); **capture** = the live capture
(Xbox 360, build 51539) of this same world, one run: it is used for the phase order, the start slice and the
slice of each phase, and for nothing else (no timing is taken from it); **ours** = an arrangement we chose; **inferred**
= a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a
placeholder of ours.

**No community source was consulted.** Every flow below is read from row names and labelled ours or
inferred. A reviewer with the D1 pages can compare the flows with the strike as it was played; where they
differ, the pages win.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the export's
40 bundle hashes: 15 match a name (`strike_pandora`, `strike_pandora_audio`, `public_common` and the ambient
`enc_<region>_amb` layers of six regions, three of them with their `_loot` and `_materials` bundles). The pattern of the
Moon strike (`strike_<name>_<region>`) does **not** match here, nor do `enc_<region>_<name>`,
`<region>_<name>` or any three- or four-token `enc_`/`strike_` combination of the words of the rows (a search of some
millions of candidates found only three hits, which at this list size are coincidences and are not used). The strike's own encounter bundles are therefore written
by their group id, and their file names are ours:

| Bundle | Group id | Slice set (region) | What it holds |
|---|---|---|---|
| `strike_pandora` | `0x458998cb` | all | the eight phase rows (type 60), their objectives, triggers and locations |
| `enc_block_pandora` (name not found) | `0x62f33e56` | 0 (`block`) | the start: Hive thrall, trooper and wizard squads, four volumes (127 rows) |
| `enc_tower_pandora` (name not found) | `0x36befb56` | 136 (`tower`) | the tower: fodder, shriekers, cutters, wizards, the door guards, the after-door squads (261 rows) |
| `enc_cell_pandora` (name not found) | `0xc6b5b997` | 24 (`cell`) | the cell: guards, shriekers, the bridge, the blademasters, the boss and its adds (164 rows) |
| `strike_pandora_audio` | `0x822c64ec` | all | dialogue and audio sequences (not scripted) |

The regions are the FNV-1 of `block`, `tower` and `cell`, the names of the phase bundle's location rows and
of slice sets 0, 136 and 24. The remaining bundles are the ambient layers shared by the three Dreadnaught
strikes (the ring-of-blood and blight encounters of slice set 72, the breach and
wall layers, the hold, deck and shroud layers), the world binder and object bundles; they are the public or
ambient layers other scripts own and are not scripted here.

## Phase order

The bundle lists the phases in no order and their names carry no numbers. The order is `capture` (Xbox 360, build 51539, this same
world): the party starts in the public slice set 152 (its region name was not found, so the script writes its region
hash `0x7DB16DB9`) and moves 152, 0 (`block`), 136 (`tower`), 24 (`cell`). The objectives seen going active, in order, are
`pf_objective_block` (in 152, done on entering 0), the tower goto, `pf_obj_open_door` then `pf_obj_cleanup`,
`pf_obj_crypt_keepers`, the cell goto, the cell intro, the boss objective and then `pf_generic_kill_watcher`. So
`pandora_tower_open_cell_phase` comes **before** `pandora_tower_defeat_taken_phase` (the earlier version of this folder had
them the other way round, from row names). A goto objective is active in the slice before its destination and is done by a trigger volume in the destination, so a goto phase plays in the slice it leaves.

| # | Phase row | Region (slice set) | Encounter bundle | The phase |
|---|---|---|---|---|
| 1 | `pandora_block_goto_phase` | `0x7DB16DB9` (152, public) | `enc_block_pandora` | the Hive at the start; a goto bound to the `block` location, done on entering slice 0; it ends on its trigger, not when the squads are down |
| 2 | `pandora_tower_goto_phase` | `block` (0) | none | a goto bound to the `tower` location |
| 3 | `pandora_tower_open_cell_phase` | `tower` (136) | `enc_tower_pandora` | the two-part interaction, the door guards, the after-door squads and the sweepers |
| 4 | `pandora_tower_defeat_taken_phase` | `tower` (136) | `enc_tower_pandora` | the tower's fodder, shriekers, balconies, wizards and terrace |
| 5 | `pandora_cell_goto_phase` | `tower` (136) | none | a goto bound to the `cell` location |
| 6 | `pandora_cell_intro_phase` | `cell` (24) | `enc_cell_pandora` | the guards in three rounds, the bridge and the blademasters |
| 7 | `pandora_cell_boss_phase` | `cell` (24) | `enc_cell_pandora` | the descent into the pit, the boss and its adds |
| 8 | `pandora_cell_post_boss_phase` | `cell` (24) | none | `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions: the order and the slice sequence are `capture`; the slice of each goto phase (152, 0, 136) follows from the goto
rule above and is **inferred** where the capture does not show it directly. Open: the start squads of
`enc_block_pandora` (a bundle of slice set 0) are fought here while the first phase is still in 152.

Replay (script seconds, from the test): `pandora_tower_goto_phase` begins at 211 s,
`pandora_tower_open_cell_phase` 234, `pandora_tower_defeat_taken_phase` 321, `pandora_cell_goto_phase` 444,
`pandora_cell_intro_phase` 467, `pandora_cell_boss_phase` 711, `pandora_cell_post_boss_phase` 796,
`activity_complete` at about 799 s with 39 assists; nearly all of it assist waits (20 s each) where a player
would be the real wait. 177 declared members, every one a row of its bundle with the row's type; no member
is "not a row".

## Values that are not content rows

- Place triggers and phase ends: a scene script arms its place triggers when it starts, not after the fights before it; a trigger that is only polled and that nothing else resets is armed where its encounter begins; a phase whose only objective ends at its own place trigger ends on that trigger alone (the encounter keeps running on its own thread; the phases are marked in their `.esp`). All ours, inferred from the objective ending in a trigger row and from tester runs of 16 Dec (Winter's Run, The Sunless Cell).
- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective.esu`, `*_goto.esu`,
  `*_goto_area.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is. Ours (the cell's boss has no actor
  row and is waited on as a squad).
- 3 s: the pause before the last phase completes the activity. Ours.
- `end_game(30)`: follows the #506 scripts' usage, unverified (e.g.
  `cosmo_portal_2`, which this folder follows).
- Test budgets (assist 20 s, 7200 s limit) are ours.
- The squads of each round and their order, which squad answers which volume, and which of the Hive and
  `_taken` variants the strike plays (the Hive ones are placed): ours (the rows say none of it).
- No hard wipe is armed (`@hard_wipe()` appears nowhere): retail's flags for this strike are unknown.

## Doors

The doors are device rows (type 22), ordered only with `D1_AH_SCRIPTS_DEVICE_ROWS=1`. The positions and the moments
they change at are `capture` (one run); tying a moment inside a phase to our events is **inferred**. Offline only.

| Bundle (script) | Rows ordered |
|---|---|
| `0x3fb99687` (`enc_bow_pandora`) | the ship's bow door: open as the strike starts |
| `0x92fe2532` (`enc_gates_pandora`) | the catacomb gate (block); the tower door, open to 0.65 on the way to the tower (the capture's shutting it again is not written) |
| `0x36befb56` (`enc_tower_pandora`) | the arena door (0.1, 0.2, 0.3), the scan and glow devices, the cell door (cell goto) |
| `0x916a0d4f` (`enc_cell_doors_pandora`) | the cell's left door (cell guards) |

## Not written (open items)

- The `_taken` variants of the squads, the blight and polyp prefabs, the Taken mines and fx objects, the
  transmat countdown prefabs, the thrall spawn machines, the ammo crates.
- The squad groups (`sg_*`: the rows list no children), the firing areas and their sets, the kill volumes.
- The tower's scanner prefabs, the cutter devices (the capture cycles them on a timer through the tower's
  fights) and the transmat countdown devices; the cell's right door. The two-part interaction uses
  the phase bundle's own two objects (`pf_multi_interact_tower._objects`) and leaves its four object filters
  declared and unused.
- `pandora_tower_open_cell_phase`'s objectives `pf_obj_open_door` and `pf_obj_cleanup` are announced and
  finished around the flows described above; what they ask beyond that is our reading.
- The cell's `pf_generic_kill_watcher` is read as the boss itself; the Watcher is not identified.
- `sv_spawn_override_*` volumes, the navigation row, the HUD (`css.hud`) and the audio bundle.

## Run it

```sh
node --test test/strikes_ttk_a.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `strike_pandora.json`. The test compiles the folder (no
errors), checks that every declared member is a row of its bundle with the row's type, then replays from
phase 0 with an assist of 20 s and expects the eight phases once each, in order, `activity_complete` and
`ended`, no failed thread and every assist logged. The same test file runs the other three strikes
(`strike_reliquary`, `strike_overlord`, `strike_kingpin`).

In the lab, the sidecar knob `D1_SCRIPTS_DIR_FOR=strike_pandora=<this folder>` (one world per run, set in the
profile's `[sidecar]` section) and `D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 73.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `strike_pandora_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `strike_pandora: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

## A party already past the spot (ours)

Ours: phase 2 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phases 1, 3, 4 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

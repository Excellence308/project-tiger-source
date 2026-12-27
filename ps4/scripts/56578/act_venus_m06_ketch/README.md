<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_venus_m06_ketch: the project's own Scourge of Winter script (build 56578)

BullShcript source for the story mission Scourge of Winter (world `act_venus_m06_ketch`; activity 191 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, objective order and slice sequence taken from the live capture (Xbox 360, build 51539) of this same world. It is not
Bungie's script and nothing here is copied from one (the repo holds no script for this world). The activity
host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_venus_m06_ketch=<this folder>`. It is written the way the strikes were (#506, `tools/script-host/tools/strike-gen`); the generator is `tools/script-host/tools/story-gen`.

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch1.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_venus_m06_ketch/act_venus_m06_ketch.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_venus_m06_ketch/act_venus_m06_ketch/act_venus_m06_ketch_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_venus_m06_ketch/act_venus_m06_ketch/enc_*.es` | one file per encounter bundle, named for its bundle (squads, triggers, the encounter's flow) |
| `es/act_venus_m06_ketch/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the interaction) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = the live capture (Xbox 360, build 51539) of this same world, one run
(another run agrees): its values are test targets, not constants, and no timing is taken from it; **ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it;
**open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice set 24**, agreeing with the activity table (a public slice of Venus whose region name was not found, so the script writes its region hash `0x8E80D8BE`).

**The slice sequence is `capture`:** one run of the live capture (another run agrees) shows 24, 72 (a transit slice), 184 (`thieves_den`), 48 (`dock`) and 88 (`ketch`). The objectives in that order are: the goto to the thieves' den (24, completed on entering 184), kill Kell (184), the goto to the dock (184), infiltrate the ketch (48), the goto to the throne (88) and kill the captain (88). Which phase an objective belongs to is read from the row-name prefixes. The encounter groups by slice are `993ee7f8` (`sq_caldera_ent01`, `sq_den_bottom01`) in 184, `3a9ab084` (`sq_den_entrance`, `sq_dock01`; no name found, its file is named for its group id) in 48 and `74ad1531` (`sq_equipment01`, `sq_equipment02`) in 88.

**The last phase is inferred.** `phase_ketch_outro` carries no objective row and the capture never shows it; it is placed last from its name. The four others are in the capture's order.

**What the capture does not show is open:** what completes the first goto (that phase has no trigger row: the script waits for the party at the encounter's bottom volume, ours), which squad is Kell (ours), the order of the squads, trigger conditions, counters, failure and retry, checkpoints and rewards, and the transit slice's content.

Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the export's bundle hashes (the phase bundle, the audio bundle and two of the three encounters matched; 4 of the world's 51 bundles have a name in all (the dock's bundle, the Venus bundles shared with its siblings and the slice sets' ambient, loot and materials bundles were not matched by the names tried)):

| Bundle | Group id | What it holds |
|---|---|---|
| `act_venus_m06_ketch` | `0x21d6e12f` | the five phase rows (type 60), their objectives, triggers and volumes (50 rows) |
| `enc_thieves_den_m06` | `0x993ee7f8` | the thieves' den (slice set 184): bottom, ledge and top squads, the major vandals, snipers (59 rows) |
| `bundle_3a9ab084` | `0x3a9ab084` | the dock (slice set 48; no name found): dock, bridge and bay squads, the skiff (107 rows) |
| `enc_ketch_m06` | `0x74ad1531` | the ketch (slice set 88): equipment, hall, control, throne and captain squads (91 rows) |
| `seq_act_venus_m06_ketch` | `0x9ed3bc2b` | dialogue and music sequences with their volumes (48 rows, not scripted) |

The phase bundle is the world's own name; the audio bundle is `seq_` plus the world's name (with or without its `act_` prefix); the encounters are `enc_<region>_<mission suffix>`. Each encounter bundle sits in the slice set of the region its name carries
(thieves_den 184, dock 48, ketch 88), which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture` except the last phase, which is inferred (above). The objectives of a phase are listed in the order the capture shows them; which squads belong to which objective is ours.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_thieves_den_hunt_kell` | start slice (24) | goto the den, kill Kell | `enc_thieves_den_m06` | ready, the arrival at the den's bottom volume (ours), then the den's squads |
| 2 | `phase_ketch_infiltrate` | `dock` (48) | goto the dock, infiltrate the ketch | `bundle_3a9ab084` | the dock volume, then the dock's squads and the party in the ketch's location (`ketch`) |
| 3 | `phase_ketch_goto_throne` | `ketch` (88) | goto the throne | `enc_ketch_m06` | the equipment, hall and control squads while the party goes to the throne volume |
| 4 | `phase_ketch_kill_captain` | `ketch` (88) | kill the captain | `enc_ketch_m06` | the throne's squads, then the captain with his squads |
| 5 | `phase_ketch_outro` | `ketch` (88) | none | none | `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions: the first phase plays in the start slice (its goto is done on entering slice 184); the others in the slice their name or last objective carries. The capture's transit slice 72 has no phase of its own.

## Replay

Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds): `phase_thieves_den_hunt_kell` begins at 0 s, `phase_ketch_infiltrate` 150, `phase_ketch_goto_throne` 420, `phase_ketch_kill_captain` 442, `phase_ketch_outro` 546, `activity_complete` at about 549 s with 33 assists. Most of it is assist waits where a player would be the real wait.
The test also checks that every declared member (104 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the capture's order.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- The order of the squads inside the encounters, the volume each comes at and which squads make up the kill and infiltrate objectives are ours.

## Not observable (open)

Dialogue and music sequences, any in-mission cinematic, what `phase_ketch_outro` does do, completion conditions (counts, kills, interactions), squad spawn triggers and positions, checkpoints and rewards are not in the rows or the capture.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue and music sequences (the audio bundle's `md_vn06_*`, `venus_m06_*` rows) and the phase objectives' own incoming and completion lines beyond waiting on them.
- The door objects (`phase_ketch_infiltrate.o_door`, `phase_ketch_kill_captain.o_door`), the lock-door monitor and volume, the boss volumes, the major vandals' filter (`of_major_vandal`), the nav points and action points.
- The squad groups (the rows list no children), the candy objects, the skiff's control-point sets, the kill volumes, the spawn volumes of the ketch (`pt_spawn01`, `pt_spawn02`) and the encounters' AI objectives.
- The ambient, loot and materials bundles of the slice sets and the Venus public bundles shared with the siblings; the transit slice's own content.
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch1.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its five siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`. The sibling missions are `act_moon_m6_reactor` (Shrine of Oryx), `act_venus_m05_vault` (The Archive) and the other three of this batch.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phase 2 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phases 1, 2 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- start of `phase_ketch_infiltrate`: `phase_ketch_infiltrate.o_door`
- start of `phase_ketch_kill_captain`: `phase_ketch_kill_captain.o_door`

## Volume switches taken from a recording of the original

Kill, damage and respawn zones (trigger groups), written by `tools/script-host/tools/strike-gen/recorded.mjs`, each with its
volume. The switch is recorded; the moment of ours that stands for it is ours. The host sends the volume in every activity
once its row settings are wanted (`D1_AH_SCRIPTS_HOP_ONS`).

- phase 4, `main` after `sleep_until(enc_ketch_m06.captain_placed())`: on `phase_ketch_kill_captain.tg_boss_fight_respawn`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_venus_m06_ketch_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_venus_m06_ketch: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

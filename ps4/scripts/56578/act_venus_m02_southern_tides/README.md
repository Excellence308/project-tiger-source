<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_venus_m02_southern_tides: the project's own Ishtar Collective script (build 56578)

BullShcript source for the story mission Ishtar Collective (world `act_venus_m02_southern_tides`; activity 187 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, objective order and slice sequence taken from the live capture (Xbox 360, build 51539) of this same world. It is not
Bungie's script and nothing here is copied from one (the repo holds no script for this world). The activity
host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_venus_m02_southern_tides=<this folder>`. It is written the way the strikes were (#506, `tools/script-host/tools/strike-gen`); the generator is `tools/script-host/tools/story-gen`.

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch1.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_venus_m02_southern_tides/act_venus_m02_southern_tides.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_venus_m02_southern_tides/act_venus_m02_southern_tides/act_venus_m02_southern_tides_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_venus_m02_southern_tides/act_venus_m02_southern_tides/enc_*.es` | one file per encounter bundle, named for its bundle (squads, triggers, the encounter's flow) |
| `es/act_venus_m02_southern_tides/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the interaction, the analyze interaction) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = the live capture (Xbox 360, build 51539) of this same world, one run
: its values are test targets, not constants, and no timing is taken from it; **ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it;
**open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice set 24**, agreeing with the activity table (a public slice of Venus whose region name was not found, so the script writes its region hash `0x8E80D8BE`).

**The slice sequence is `capture`:** one run of the live capture shows 24, 160 (a transit slice), 80 (`headlands`), 224 (a transit slice) and 168 (`southern_tides`). The objectives in that run are, in order: enter the bubble (24, done on entering the headlands), collect loot (80), the goto to the tides (80, done on entering 168), objective01 and secure (168), then analyze, defend and return (168). Which phase an objective belongs to is read from the row-name prefixes (`phase00`, `phase_goto_tides`, `phase01`, `phase02`). The group `4e2c28e6` (`obj_southern_tides_m02__follow_vex_task`, `sq_fallen_dropship1`) arrives on entering 168 and the group `38ec3ea6` (`dig_site_ambush_encounter01`) earlier; the latter is the dig site's own bundle (slice set 40, no name found for it) and is not written, as nothing ties it to a phase.

**The last phase is inferred.** `phase_southern_tides_outro` carries no objective row and the capture never shows it; it is placed last from its name. The four others are in the capture's order.

**What the capture does not show is open:** what completes the loot objective (a 10 s wait of ours), that the analyze objective is done by its interaction (inferred from the rows), which squads belong to secure, defend and objective01 (ours), what the dome trigger does (we wait on it before the interaction), trigger conditions, counters, failure and retry, checkpoints and rewards, and the transit slices' content.

Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the export's bundle hashes (the phase bundle, the audio bundle and the one encounter matched; 3 of the world's 53 bundles have a name in all (the dig site's, and the other public bundles of the slice sets, were not matched by the names tried)):

| Bundle | Group id | What it holds |
|---|---|---|
| `act_venus_m02_southern_tides` | `0x6d4a34f4` | the five phase rows (type 60), their objectives, interaction, triggers and volumes (62 rows) |
| `enc_southern_tides_m02` | `0x4e2c28e6` | Southern Tides (slice set 168): Fallen and dropships, Vex clouds, four waves, firing areas (258 rows) |
| `seq_venus_m02_southern_tides` | `0x7e8804eb` | dialogue and music sequences with their volumes (32 rows, not scripted) |

The phase bundle is the world's own name; the audio bundle is `seq_` plus the world's name (with or without its `act_` prefix); the encounters are `enc_<region>_<mission suffix>`. Each encounter bundle sits in the slice set of the region its name carries
(headlands 80, southern_tides 168), which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture` except the last phase, which is inferred (above). The objectives of a phase are listed in the order the capture shows them; which squads belong to which objective is ours.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase00` | start slice (24) | enter-bubble, collect-loot | none | ready, the goto bound to the phase's location row (`headlands`), then a 10 s wait (open value) |
| 2 | `phase_goto_tides` | `southern_tides` (168) | southern-tides goto | none | the goto bound to the phase's location row (`southern_tides`) |
| 3 | `phase01` | `southern_tides` (168) | objective01, secure | `enc_southern_tides_m02` | the Vex clouds placed and objective01's volume, then the Fallen and their dropships |
| 4 | `phase02` | `southern_tides` (168) | analyze, defend, return | `enc_southern_tides_m02` | the dome trigger and the analyze interaction, four waves, the return volume |
| 5 | `phase_southern_tides_outro` | `southern_tides` (168) | none | none | `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions: the first phase plays in the start slice (its goto is done on entering the headlands, slice 80); the others in the slice their name carries. The capture's transit slices 160 and 224 have no phase of their own.

## Replay

Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds): `phase00` begins at 0 s, `phase_goto_tides` 35, `phase01` 58, `phase02` 188, `phase_southern_tides_outro` 338, `activity_complete` at about 342 s with 15 assists. Most of it is assist waits where a player would be the real wait.
The test also checks that every declared member (86 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the capture's order.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 10 s: how long the collect-loot objective waits before it is done (`phase00`): nothing in the rows or the capture says what completes it. Open value, placeholder of ours.
- The order of the squads inside the encounter, which objective each belongs to and the number of waves are ours.

## Not observable (open)

Dialogue and music sequences, any in-mission cinematic, what `phase_southern_tides_outro` does do, completion conditions (counts, kills, interactions), squad spawn triggers and positions, checkpoints and rewards are not in the rows or the capture.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue and music sequences (the audio bundle's `seq_vn02_*` rows) and the phase objectives' own incoming and completion lines beyond waiting on them.
- The loot objective's loot row (type 35) and squad row (type 61), the terminal cage (`o_m02_terminal_cage`), the analyze objective's phase-side object (type 61) and what the interaction does to the world, the elimination volume (`tv_eliminate`), the nav points and action points.
- The squad groups (the rows list no children), the firing areas, the dynamic and explosive candy objects, the follow task (`obj_southern_tides_m02__follow_vex_task`), the bubble and drop monitors, the dropships' control-point sets and the kill volumes.
- The dig site's bundle (`38ec3ea6`, slice set 40) and the ambient, loot and materials bundles of the slice sets; the transit slices' own content (160, 224).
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

Ours: phase 1 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. No timer, and no earlier fight or console wait is touched. Only waits in the phase scripts are covered, not those inside the encounter files. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- after `pf_po_defend.finish()` in `phase02`: `phase02.o_m02_terminal_cage`
- start of `phase00`: `o_m1_sensor_cage_a`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_venus_m02_southern_tides_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_venus_m02_southern_tides: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

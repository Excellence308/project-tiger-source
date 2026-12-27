<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_mars_m03_penthouse: the project's own The Buried City script (build 56578)

BullShcript source for the story mission The Buried City (world `act_mars_m03_penthouse`; activity 198 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, objective order and slice sequence taken from the live capture (Xbox 360, build 51539) of this same world. It is not
Bungie's script and nothing here is copied from one (the repo holds no script for this world). The activity
host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_mars_m03_penthouse=<this folder>`. It is written the way the strikes were (#506, `tools/script-host/tools/strike-gen`); the generator is `tools/script-host/tools/story-gen`.

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch1.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_mars_m03_penthouse/act_mars_m03_penthouse.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_mars_m03_penthouse/act_mars_m03_penthouse/act_mars_m03_penthouse_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_mars_m03_penthouse/act_mars_m03_penthouse/enc_*.es` | one file per encounter bundle, named for its bundle (squads, triggers, the encounter's flow) |
| `es/act_mars_m03_penthouse/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the interaction, the close interaction) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = the live capture (Xbox 360, build 51539) of this same world, one run
: its values are test targets, not constants, and no timing is taken from it; **ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it;
**open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice set 144 (`plains`)**, agreeing with the activity table.

**The slice sequence is `capture`:** one run of the live capture shows 144, 48 (`downtown`), then slice 0 for the atrium and office stretch and 136 (`penthouse`). The capture reads 0 there without a name; that it is the atrium is **inferred**: the region hash of `atrium` is slice set 0's, and the bundle `enc_atrium_m03` (the office and atrium squads, group `338ed9cb`) is in it. The objectives in that run are, in order: the downtown goto (144), downtown trigger and interact and the atrium goto (48), the atrium trigger and the penthouse goto, then the penthouse trigger, the darkness (generic) and the close interaction (136). Which phase an objective belongs to is read from the row-name prefixes; all eight type-60 rows appear as prefixes, in capture order. The close sequence touches `o_penthouse_ai_dummy`, `pf_placement_penthouse_interact._object`, `o_ghost_bottom_cage` and `o_ghost_top_cage`: not written. The groups are `338ed9cb` (`sq_office_cabal_support1`, `sq_office_cabal_support2`) in the atrium and office stretch and `c473ae50` (`sq_room0_support1`, `sq_room1_anchor1`, `o_courtyard_door_dummy`) in 136.

**The end is ours.** The last phase carries an objective (the close interaction); the capture never shows what ends the mission, so the script ends it after the interaction by `set_activity_complete()` and the lifetime's `end_game(30)`.

**What the capture does not show is open:** the phase of the atrium_trigger and penthouse_goto objectives (read from names), the squad order, trigger conditions, counters, failure and retry, checkpoints and rewards.

Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the export's bundle hashes (the phase bundle, the audio bundle and the two encounters matched; 4 of the world's 62 bundles have a name in all (the ambient, loot and materials bundles of the slice sets and the public bundles were not matched by the names tried)):

| Bundle | Group id | What it holds |
|---|---|---|
| `act_mars_m03_penthouse` | `0xd3b45b3e` | the eight phase rows (type 60), their objectives, interaction, triggers and volumes (83 rows) |
| `enc_atrium_m03` | `0x338ed9cb` | the office and the atrium (slice set 0): Cabal and Vex squads, the dummy doors (145 rows) |
| `enc_penthouse_m03` | `0xc473ae50` | the penthouse (slice set 136): the four rooms' squads and the major centurion (139 rows) |
| `seq_act_mars_m03_penthouse` | `0xc588d132` | dialogue and music sequences with their volumes (33 rows, not scripted) |

The phase bundle is the world's own name; the audio bundle is `seq_` plus the world's name (with or without its `act_` prefix); the encounters are `enc_<region>_<mission suffix>`. Each encounter bundle sits in the slice set of the region its name carries
(downtown 48, atrium 0, penthouse 136; plains is 144), which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture`. The objectives of a phase are listed in the order the capture shows them; which squads belong to which objective is ours.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_m03_downtown_goto` | `plains` (144) | downtown goto | none | ready, the goto bound to the phase's location row (`downtown`) |
| 2 | `phase_m03_downtown` | `downtown` (48) | trigger, interact | none | the trigger (volume), then the console used (180 s at most, ours) |
| 3 | `phase_m03_atrium_goto` | `atrium` (0) | atrium goto | `enc_atrium_m03` | the goto bound to the phase's location row (`atrium`) and the office squads |
| 4 | `phase_m03_atrium` | `atrium` (0) | trigger | `enc_atrium_m03` | the atrium's squads, the trigger (volume) |
| 5 | `phase_m03_penthouse_goto` | `penthouse` (136) | penthouse goto | none | the goto bound to the phase's location row (`penthouse`) |
| 6 | `phase_m03_penthouse` | `penthouse` (136) | trigger | `enc_penthouse_m03` | the first three rooms' squads, the trigger (volume) |
| 7 | `phase_m03_penthouse_darkness` | `penthouse` (136) | generic | `enc_penthouse_m03` | the last room's waves, then the major |
| 8 | `phase_m03_penthouse_close` | `penthouse` (136) | interact | none | the interaction, then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's `@phase` region is the slice its name carries, `plains` for the first phase (the start, slice 144). The goto phases are active in the slice before their destination in the capture; the script does not model that.

## Replay

Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds): `phase_m03_downtown_goto` begins at 0 s, `phase_m03_downtown` 23, `phase_m03_atrium_goto` 58, `phase_m03_atrium` 80, `phase_m03_penthouse_goto` 103, `phase_m03_penthouse` 127, `phase_m03_penthouse_darkness` 150, `phase_m03_penthouse_close` 280, `activity_complete` at about 305 s with 31 assists. Most of it is assist waits where a player would be the real wait.
The test also checks that every declared member (103 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the capture's order.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- Squad tasks, their triggers and the gaps between steps of the Buried City's office, atrium and penthouse come from the reference notes of the 2014 build (v41375), not from the 56578 build's (whose scripts for these steps are not available to us); values and order only, the code and words are ours. The tasks are checked against the 56578 content export (each is a task of its objective row). Not seen in game yet.
- 180 s: how long the script waits for the use of the downtown console `pf_placement_m03_button` (bundle `4b13d95c`) before it goes on. Ours, so an unreported use never stops the mission.
- The order of the squads inside the encounters and the volume each comes at are ours (the rows list neither).

## Not observable (open)

Dialogue and music sequences, any in-mission cinematic, what the close phase, beyond its interaction, does do, completion conditions (counts, kills, interactions), squad spawn triggers and positions, checkpoints and rewards are not in the rows or the capture.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue and music sequences (the audio bundle's `seq_d_*`, `seq_m_*` rows) and the phase objectives' own incoming and completion lines beyond waiting on them.
- The close sequence's objects (`o_penthouse_ai_dummy`, `o_ghost_bottom_cage`, `o_ghost_top_cage`) and what the interaction does to the world, the dummy doors and the courtyard door (objects), the downtown interact objective's phase-side object (type 61), the downtown overlook trigger, volume and monitor (`pt_downtown_overlook`), the penthouse bubble monitor.
- The squad groups (the rows list no children), the third office volume, the atrium's landing, balcony and up volumes, the second room's exit volume, the nav points and action points and the encounters' AI objectives.
- The ambient, loot and materials bundles of the slice sets and the public bundles.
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

Ours: phases 1, 2, 3, 4 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. No timer, and no earlier fight or console wait is touched. Only waits in the phase scripts are covered, not those inside the encounter files. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- start of `phase_m03_downtown_goto`: `o_door`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_mars_m03_penthouse_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_mars_m03_penthouse: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_cosmo_m4_dome_c: the project's own The Last Array script (build 56578)

BullShcript source for the story mission The Last Array (world `act_cosmo_m4_dome_c`; activity 172 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_cosmo_m4_dome_c=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the earlier story missions were (#515, #519, #520); the generator is `tools/script-host/tools/story-gen` (`last_array.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch3.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_cosmo_m4_dome_c/act_cosmo_m4_dome_c.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_cosmo_m4_dome_c/act_cosmo_m4_dome_c/act_cosmo_m4_dome_c_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_cosmo_m4_dome_c/act_cosmo_m4_dome_c/enc_*.es` | one file per encounter bundle, named for its bundle |
| `es/act_cosmo_m4_dome_c/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the o2 and finish interactions) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire); **ours** =
an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice set 48** (`delta_n`), which matches the activity table's start.

**The slice sequence is `capture`:** one run of the live capture shows 48, 64, 72 (`delta_n`, `dome_a`, `dome_c`). The objective order in that run is `capture`: `obj_m4_o1a` (48), `obj_m4_o1b`, `obj_m4_o2` (announced again at 72), `obj_m4_o3a`, `obj_m4_finish`, then the activity completes. Phase membership (row-name prefixes) gives, in that order, `phase00_array`, `phase01_dome_c`, `phase02_dome_c` and `phase_end`. **`obj_m4_o3b` is never seen and is not scripted as reached (open).** The trigger `obj_m4_o1a._player_trigger` and the monitor `pm_array` are served; the finish trigger and the monitors `pm_assault_start` and `pm_trigger_volume` on entering 72; the loot row of `obj_m4_o1b` is also served.

**Outside the array, the squads are the ones one run of the live capture serves, in the order it serves them.** The upper level `enc_dome_a_m4` (on entering 64): the Hive and Fallen upper squads. The array's own bundle `0x34e80eed` (slice set 0, not seen in the capture): its five Fallen and five Hive squads, placed once `obj_m4_o1a` is reached (ours). The control level `enc_dome_c_m4` (once 72 is entered): the corridor squads, the landing, flank and raised squads, the control entrance, the control ambush, then the placement and the terminal with `obj_m4_o3a`, and the Hive assault in three groups. A skiff and three Hive ships fly as scenery on the notes' timing: the drop from a ship is not sent yet (the activity host has no encoding for it), so nothing is lowered and every squad is placed and appears at its own spawn points. Squads are pointed at the bundle's AI objective and given the task the 56578 reference notes give them, at its triggers and gaps (order and values only); the console does not wait for the corridors to be clear. Which mission objective each belongs to is ours. The sequence bundle `0xf9e600a7` (the Ghost's lines and the music) is written.

**One community source:** the gate and the auto door opening (device position 1; ours: both at the mission's start, the reference does it at startup), the satellite objects (both at 0 from the mission's start, then 1 three seconds apart once the terminal appears) and the console's device position 0.28 follow Blam Network's restored 56578 mission scripts (Fukugen Daihon, read from a local checkout; see THIRD_PARTY.md), as values, order and timing in our own words; the console's flicker is not written. The ships (paths, abilities, order, gaps) and the Ghost's lines and music (which plays when, and the gaps) follow 56578 reference notes too, as values, order and timing in our own words. Every other flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; both encounters matched a name (`enc_dome_a_m4`, `enc_dome_c_m4`, found by hashing `enc_<region>_<mission>` candidates against the export's group ids).

| Bundle | Group id | What it holds |
|---|---|---|
| `act_cosmo_m4_dome_c` | `0xead551eb` | the four phase rows (type 60), their objectives, triggers and volumes (51 rows) |
| `bundle_34e80eed` | `0x34e80eed` | the array area: eight Fallen and Hive squad groups and the strike's own (not placed) (106 rows; no name found) |
| `enc_dome_a_m4` | `0x41d61611` | the dome's upper level: Hive and Fallen squads, a door, two monitors (42 rows) |
| `enc_dome_c_m4` | `0x85639457` | the control level: Fallen corridors, control, the Hive assault, two placements (210 rows) |
| `bundle_f9e600a7` | `0xf9e600a7` | the Ghost's lines and the music (35 rows, 22 of them sequences; no name found) |

The regions `array` 0, `delta_n` 48, `dome_a` 64 and `dome_c` 72 each equal the region hash of that slice set, which is the check that a match is not a hash coincidence (`array` is never seen in the capture).

## Phases and objectives

Order is `capture`. The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `cosmo_m4_phase00_array` | `delta_n` (48, the start) | o1a (goto), o1b | `bundle_34e80eed`, `enc_dome_a_m4` | ready, o1a at its trigger bound to the `array` location; then the array's groups for o1b, done once three of its Fallen squads have fallen (ours); the upper squads hold no objective |
| 2 | `cosmo_m4_phase01_dome_c` | `dome_c` (72) | o2 | `enc_dome_c_m4` | the corridor, landing, control squads, then the o2 placement used (ours) |
| 3 | `cosmo_m4_phase02_dome_c` | `dome_c` (72) | o3a (o3b not scripted) | `enc_dome_c_m4` | the terminal, the satellite objects and the three assault groups, done once the third is dead (ours) |
| 4 | `cosmo_m4_phase_end` | `dome_c` (72) | finish (goto) | `enc_dome_c_m4` | the finish placement, the finish at its trigger, a 3 s wait (open value: ours), `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: the first phase plays in the start slice (48), the later three in `dome_c` (72), the slice their names carry; slice 64 is passed through in the first phase and has no phase of its own.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`cosmo_m4_phase00_array` begins at 0 s, `cosmo_m4_phase01_dome_c` 50, `cosmo_m4_phase02_dome_c` 79, `cosmo_m4_phase_end` 112, `activity_complete` at about 135 s with 16 assists. Most of it is assist waits where a player would be the real wait; the figures are the replay's own, not the mission's.
The test also checks that every declared member (148 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the wait before the activity completes (`cosmo_m4_phase_end`). Open value, ours.
- Which squads each objective counts, and where and when each is placed, are ours (one run of the live capture serves them and says no more).

## Not observable (open)

Dialogue, music and cinematics (playback and state), trigger conditions and firing, counters, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: `obj_m4_o3b` (never seen, not scripted as reached); what completes `obj_m4_o1b` (ours: three fallen Fallen squads of the array), `obj_m4_o2` and `obj_m4_o3a` beyond our readings; the loot of `obj_m4_o1b`.
Everything the scripts do about them is ours and labelled so above.

## Not written

- `seq_d_o2_s03`, the music mask as a player first reaches the control room, the point triggers and volumes of the sequence bundle, and the objectives' own incoming and completion lines beyond waiting on them.
- The pick-up of the dead Ghosts (`obj_m4_o1b`): the 56578 reference notes count three picked up from the Fallen at the array; here each fallen Fallen squad of the array counts as one (ours), and the loot row (type 35) is not written.
- The console's and terminal's flicker, and the checkpoint re-run after a team wipe in phases 2 and 3.
- `obj_m4_o3b`, the loot and squad rows of `obj_m4_o1b`, the volumes `tv_obj_m4_o1b` and `tv_assault_start`, the action point `ap_mission05b`, and the objectives' phase-side objects and nav points.
- The monitors of the upper level; the other thrall elements, the third first-thrall squad, the other troopers and heavies, the `sq_t2_*` squads, `corridor01c2`, the sniper squad, the spawn and pressure monitors and the action points of the control level.
- The other slice bundles (patrols, chests, events, ambient squads of the world).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch3.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_cosmo_m4_dome_c_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_cosmo_m4_dome_c: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_beagle: the project's own The Walls Come Down script (build 56578)

BullShcript source for the story mission The Walls Come Down (world `mission_beagle`; activity 389 and 390 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with no live capture behind it: its phase and objective order and its slices are inferred from the row names. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_beagle=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`beagle.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch10.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_beagle/mission_beagle.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_beagle/mission_beagle/mission_beagle_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_beagle/mission_beagle/bundle_*.es` | one file per encounter bundle (four), named for its group id (no name found for any) |
| `es/mission_beagle/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the goto-area variant) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **inferred** = a reading of ours from the row names, the bundle structure and the slice sets the bundles are served in, with the way to confirm it (a lab run; there is no live capture of this world); **ours** = an arrangement we chose; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**There is no live capture of this world. No run of the live capture (Xbox 360, build 51539) exists for it, so the order is inferred from the row names: each phase's name says where it goes (highway, breach, graveyard, rocketyard) and its objective rows name that place as the phase's location, the intro and the reveal are first and last by their names, and the mission's own bundles are served in the slice set of the same name; the way to confirm it is a lab run.** Every start slice, phase order, objective order and squad assignment below is ours or inferred, and the replay below shows only that the scripts compile and run offline on the export.

**The start slice is inferred:** slice set 88 (`highway`). The bundles served in several worlds (the other Plaguelands missions') are not mission content.

The squad and object rows the scripts place are rows of the 56578 export, in bundles served in one slice set of the world; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; no name was found for the four encounter bundles, so each is a file named for its group id. The other slice bundles are shared with the other Plaguelands worlds or public and are not written.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_beagle` | `0xe2277a66` | the phase rows (type 60), their objectives and triggers (60 rows) |
| `bundle_d7bf1a45` | `0xd7bf1a45` | slice 88: the highway's fodder, sniper, skiff and ketch squads (44 rows) |
| `bundle_e5211e7b` | `0xe5211e7b` | slice 16: the breach's squads and two triggers (74 rows) |
| `bundle_2abcc44b` | `0x2abcc44b` | slice 56: the graveyard's six cutter squads (31 rows) |
| `bundle_9cf102d4` | `0x9cf102d4` | slice 112: the rocketyard's Hive and Fallen squads (76 rows) |

The regions `highway` (slice set 88), `breach` (16), `graveyard` (56) and `rocketyard` (112) each equal the region hash of that slice set.

## Phases and objectives

Order is inferred (above): the phase names. The objectives of a phase are listed in the order of the phase files.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_highway_intro` | `highway` (88, the start) | none (inferred) | none | ready; ends at once |
| 2 | `phase_highway_gameplay` | `highway` (88) | `obj_goto_breach` | `bundle_d7bf1a45` | the highway squads; the objective's trigger (inferred) |
| 3 | `phase_goto_graveyard` | `breach` (16) | `obj_goto_graveyard` | `bundle_e5211e7b` | the breach squads; the objective's trigger (inferred) |
| 4 | `phase_scan_graveyard` | `graveyard` (56) | `obj_scannables` | `bundle_2abcc44b` | the scan objects; the cutter squads; the scan trigger, then a Ghost's scan (inferred) |
| 5 | `phase_goto_rocketyard` | `graveyard` (56) | `obj_goto_rocketyard` | none | the objective's trigger (inferred) |
| 6 | `phase_rocketyard_boss` | `rocketyard` (112) | `obj_kill_hive` | `bundle_9cf102d4` | the Hive squads, done once dead (ours) |
| 7 | `phase_siva_reveal` | `rocketyard` (112) | `obj_sensor_grid`, `obj_clear_out_hostiles` | `bundle_9cf102d4` | a Ghost's scan of the sensor grid; the Fallen groups, done once dead (ours); a 3 s wait, `set_activity_complete()`, the lifetime's `end_game(30)` |

Regions: a phase's region is the slice set its objective's destination or its bundle is served in (inferred).

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`phase_highway_gameplay` begins at 1 s, `phase_goto_graveyard` 24, `phase_scan_graveyard` 46, `phase_goto_rocketyard` 68, `phase_rocketyard_boss` 92, `phase_siva_reveal` 137, `activity_complete` at about 218 s with 9 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (81 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 300 s: the longest wait for the scans of the stalk and the sensor grid. Open value, placeholder of ours.
- 3 s: the wait before the activity completes. Open value, ours.
- Which phase and objective each squad belongs to and that the steps are sequential are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives (nothing shows any of them), failure and retry, checkpoints and rewards are in neither the rows nor any capture.
Open: everything about the order and the slices (the way to confirm it is a lab run); what the sensor grid waits for; the conditions of every trigger; the highway's dialogue trigger (no volume row of its own name); the seven sniper and five hall squads of the breach (their names are also rows of public bundles of the world, which the offline host cannot tell apart).
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

- The dialogue and music sequences (`0xdf5c1ea0` and the phase bundle's own), the objectives' own incoming and completion lines beyond waiting on them.
- The breach's seven sniper squads and five hall squads (names shared with public bundles of the world), the bundles' objectives, the rocketyard's laser wall, blocker and Hive attack object.
- The highway's dialogue trigger.
- The squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch10.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phases 2, 3, 4, 5 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. No timer, and no earlier fight or console wait is touched. Only waits in the phase scripts are covered, not those inside the encounter files. Offline results only: nothing here says how it plays in game.

## Objects placed for a step (ours)

Written by `tools/script-host/tools/strike-gen/objects.mjs`. This replaces anything above that calls these rows not written. The
rows are the content's; that they are made and in which step is ours. Offline only: whether they appear, and whether the client
reports a destroyed one, has not been seen in the game.

- phase 6: `siva_tendril_cloud_1.o_siva_tendril_cloud` (1)

Left out:

- a laser wall and its blocker: nothing would remove them (2 rows)
- The rocketyard's Hive attack object.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_beagle_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_beagle: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

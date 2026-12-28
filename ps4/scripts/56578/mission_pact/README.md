<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_pact: the project's own The Ruling House script (build 56578)

BullShcript source for the story mission The Ruling House (world `mission_pact`; activity 216 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_pact=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`pact.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch6.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_pact/mission_pact.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_pact/mission_pact/mission_pact_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_pact/mission_pact/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for any) |
| `es/mission_pact/*.esu` | small classes for rows that come in groups (the phase objective and its variants, no other class) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 120** (`hive_shore`), which matches the fixture.

**The slice sequence is `capture`:** one run of the live capture shows 120, 152, 160 and 32 (`hive_shore` is 120, `refinery` 152, `command` 32). Slice 160 is a transit slice whose content comes from a public host and is not written. The objective order in that run is `capture`: the two shore objectives in 120; the refinery objective in 152; the first command objective in 152 and again in 32; the kill objective in 32; then the activity completes. The phase's other objectives (`obj_m7_o2a`, `obj_m7_o3a`) never activate in that run and are not scripted. The type-60 order of the phase rows (shore, refinery, command, boss) is `capture`; the last phase (`phase_command_end`) is **inferred** (it has no row but its own).

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The shore's squads in the order that run shows them (the Hive entrance thrall, then the cave squads); the refinery's eight; the command centre's rooms, then the adds and the three bosses in the order that run shows them. The three bosses are read as the kill objective.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; no name was found for the three encounter bundles of the visited slices, so each is a file named for its group id. The unvisited slices' bundles (for example `0x51f665ba`) are not used. One squad of the shore (`sq_hive_entrance_thrall01`) cannot be placed with `place()` in the offline host (see below).

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_pact` | `0x0f0a7e94` | the five phase rows (type 60), their objectives, triggers and volumes, the dialogue rows (100 rows) |
| `bundle_99f4fbfa` | `0x99f4fbfa` | the hive shore: the Fallen and Hive squads of the road, the entrance and the cave (103 rows) |
| `bundle_61b048de` | `0x61b048de` | the refinery: the Fallen and Hive strikes, pods, runners and guards (57 rows) |
| `bundle_66c01eb9` | `0x66c01eb9` | the command centre: the rooms, the adds, the three captains (205 rows) |

The regions `command` 32, `hive_shore` 120 and `refinery` 152 each equal the region hash of that slice set.

## Phases and objectives

Order is `capture` except the last phase, which is inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_hive_shore` | `hive_shore` (120, the start) | o1a (goto), o1b | `bundle_99f4fbfa` | ready; the entrance thrall, the trigger; the cave squads, done once dead (ours) |
| 2 | `phase_refinery` | `refinery` (152) | o2b | `bundle_61b048de` | the refinery squads, done once dead (ours) |
| 3 | `phase_command` | `refinery` (152, then 32) | o3b (goto) | `bundle_66c01eb9` | the rooms, done once dead (ours); then the trigger |
| 4 | `phase_command_boss` | `command` (32) | kill generic | `bundle_66c01eb9` | the adds and bosses in the order one run of the live capture shows, done once the three bosses are dead (ours) |
| 5 | `phase_command_end` | `command` (32) | none (inferred) | none | a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`phase_refinery` begins at 46 s, `phase_command` 70, `phase_command_boss` 115, `phase_command_end` 140, `activity_complete` at about 143 s with 6 assists (the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (88 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the wait before the activity completes. Open value, ours.
- Which squads each objective counts and that the three bosses are what the kill objective counts are ours.
- `sq_hive_entrance_thrall01` is put down with `respawn()`: its `place()` fails in the offline host with "Attempt to call a table value" (every other squad of the bundle places; `respawn()` puts the same bodies down). Open: why; the script says so.

- Open (live capture, 51539): the last two cave squads (`sq_fallen_cave04a`, then `sq_fallen_cave04b`) change about 33 s after the first cave squads and 7 to 9 s before the client reports `pt_fallen_cave_04_spawn`, so that trigger is not what places them; what does is not known. They are placed with the other cave squads (no trigger gate, no timer guessed).
## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: what the two shore objectives complete on; what the triggers gate; the squad whose `place()` fails offline; the dialogue and cue sequences; the transit slice's content.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The dialogue and cue sequences of the phase bundle and the objectives' own incoming and completion lines beyond waiting on them.
- The fallback and transition volumes, the action points, the per-phase globals, the nav points.
- The shore's Fallen pike guards, dropship and entrance squads, the Hive road, entrance front and back squads, the shrieker and cave 01 squads, the despawn monitors and control point sets.
- The refinery's second Fallen strike, pod and guard squads, its servitor, the second Hive pod, the runner monitors.
- The command centre's second-tier squads (`sq_t2_*`), the sword vandals, the ammo adds, the wave announce sequences, the monitors, the flee performances, the kill volumes.
- The squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch6.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A fight already left behind (ours)

Ours: in phases 1, 2 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_pact_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_pact: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

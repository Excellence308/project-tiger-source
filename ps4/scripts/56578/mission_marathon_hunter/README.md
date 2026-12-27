<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_marathon_hunter: the project's own A Ranger Found script (build 56578)

BullShcript source for the quest A Ranger Found (world `mission_marathon_hunter`; activity 247). It is **ours**: written for this
project from the rows of the content export. It is not Bungie's script: the repo holds no script for this world.
The activity host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_marathon_hunter=<this folder>`. It is
written the way the strikes were (#506, `tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #530); the generator is
`tools/script-host/tools/story-gen` (`hunter.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch12.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## There is no capture behind this script

**No live capture of this world exists** (no run of the live capture, Xbox 360, build 51539, covers it). So nothing is taken from one: the order of the phases and objectives,
the start slice, the squad assignments and every wait below are inferred from the row names, the bundle structure and the slice sets (the way #530 did for King of the Mountain,
The Plaguelands and The Iron Tomb), and the way to confirm them is a lab run.

The world has two slice sets (0 and 1) that share one region, `pvp_longshot`; our world table starts the world in slice set 0 (`ps4/fixtures/56578/scripts/activities.txt`, activity 247: `start=0`) and the script starts in that region. Slice set 0 serves the two encounter bundles; slice set 1 serves the phase bundle, a dialogue bundle and the world's group only. The world table is not changed in this change; with no capture, which slice set a party really starts in is not known.

## Layout

| Path | What it is |
|---|---|
| `es/mission_marathon_hunter/mission_marathon_hunter.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_marathon_hunter/mission_marathon_hunter/mission_marathon_hunter_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_marathon_hunter/mission_marathon_hunter/bundle_*.es` | one file per encounter bundle (two), named for its group id (no name found for any) |
| `es/mission_marathon_hunter/*.esu` | small classes for rows that come in groups (the cutscene class, the interaction class and the objective class) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **inferred** = a reading of ours from the row names, the bundle structure and the slice sets the bundles are served in, with the way to confirm it (a lab run);
**ours** = an arrangement we chose; **open value** = a number that no row or source gives, a placeholder of ours (each is marked `# open value: ours` in the script).
Nothing is labelled capture: there is none.

**The phases** are the four type-60 rows (`phase_longshot_goto`, `phase_longshot_cinematic`, `phase_longshot_kill`, `phase_longshot_end`); the order is inferred from their names (go to Tevis, the bow cinematic, kill the Vex, the end) and from the order of the export's rows. **The objectives** are `pf_obj_tevis_interact` and `pf_obj_kill_vex` (each with an incoming and a completion line and no trigger of its own); the cinematic and end phases have none.

**The squads** are the two encounter bundles' (both served in slice set 0): `0xdef1e620` (the push to Tevis: 19 squads, ten player triggers, Tevis's interaction and three objects) with the goto and cinematic phases and `0xdf881839` (the final: 17 squads and three player monitors) with the kill phase. Which squad belongs to which step is inferred from the names: each `sq_push_<name>` waits for the trigger `pt_push_<name>_spawn` of its own name where one exists, and the final's groups wait for the monitors `pm_final_<name>_spawn`. The order of the groups is ours.

The squad and object rows the scripts place are rows of the 56578 export, in bundles served in the world's own slice sets; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`mission_marathon_hunter`: the FNV-1 of that name is the bundle's group id); no name was found for the two encounter bundles, so each is a file named for its group id. The region `pvp_longshot` is the FNV-1 name of the region hash.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_marathon_hunter` | `0xd3c61d97` | the phase rows (type 60), the two objectives, the bow cinematic and the action points (18 rows) |
| (`0xf6c84b0c`) | `0xf6c84b0c` | the dialogue sequences and the music (7 rows); not written |
| `bundle_def1e620` | `0xdef1e620` | slice set 0: the push to Tevis, 19 squads, Tevis's interaction, triggers and firing areas (123 rows) |
| `bundle_df881839` | `0xdf881839` | slice set 0: the final, 17 squads, monitors and firing areas (84 rows) |

The region `pvp_longshot` equals the region hash of both slice sets (0 and 1).

## Phases and objectives

Order is inferred (above): the phase names and the order of the export's rows. The objectives of a phase are listed in the order of the phase files.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_longshot_goto` | `pvp_longshot` (0 and 1, the start) | `pf_obj_tevis_interact` | `bundle_def1e620` | ready; the push squads in groups, ten waits on the spawn and guard triggers (inferred); Tevis's interaction armed and used (ours) |
| 2 | `phase_longshot_cinematic` | `pvp_longshot` | none | `bundle_def1e620` | Tevis's cinematic object and the bow orb; the cinematic `pf_135d_bow` |
| 3 | `phase_longshot_kill` | `pvp_longshot` | `pf_obj_kill_vex` | `bundle_df881839` | Tevis's ambush, the anchors, the second and third ambush on their monitors (inferred) |
| 4 | `phase_longshot_end` | `pvp_longshot` | none | none | a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: every phase is in the one region the world has (both slice sets).

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`phase_longshot_cinematic` begins at 453 s, `phase_longshot_kill` 473, `phase_longshot_end` 616, `activity_complete` at about 619 s with 30 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (74 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the pause before the end. Open value, ours.
- The order of the squad groups, which trigger or monitor each waits for, that the interaction follows the push and that the objective waits on it are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives (there is no capture), failure and retry, checkpoints and rewards are in the rows only as names.
Open: everything about the order and the slices (the way to confirm it is a lab run); what the disable triggers do; what completes the Tevis interaction in the real mission; the conditions of every trigger and monitor.
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger or a monitor whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

- The dialogue bundle and the music, the objectives' own incoming and completion lines beyond waiting on them, the two action points and the nav point.
- The nine disable triggers and their volumes, the three enemy objectives of the push, the final's objective and its trigger, the three ambush announcement sequences with their action points, the restrict monitors and volumes, the infinite super hop-on.
- The firing areas and influencer sets, the squad groups (the rows list no children), the kill volumes and the globals.
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch12.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_marathon_hunter_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_marathon_hunter: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

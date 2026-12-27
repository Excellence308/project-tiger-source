<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_marathon_titan: the project's own Bound by Fire script (build 56578)

BullShcript source for the quest Bound by Fire (world `mission_marathon_titan`; activity 248). It is **ours**: written for this
project from the rows of the content export. It is not Bungie's script: the repo holds no script for this world.
The activity host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_marathon_titan=<this folder>`. It is
written the way the strikes were (#506, `tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #530); the generator is
`tools/script-host/tools/story-gen` (`titan.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch12.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## There is no capture behind this script

**No live capture of this world exists** (no run of the live capture, Xbox 360, build 51539, covers it). So nothing is taken from one: the order of the phases and objectives,
the start slice, the squad assignments and every wait below are inferred from the row names, the bundle structure and the slice sets (the way #530 did for King of the Mountain,
The Plaguelands and The Iron Tomb), and the way to confirm them is a lab run.

The world has two slice sets (0 and 1) that share one region hash (`0xEF476688`; no name was found for it, so the script writes the hash); our world table starts the world in slice set 0 (`activities.txt`, activity 248: `start=0`) and the script starts in that region. Slice set 0 serves the encounter bundle; slice set 1 serves the phase bundle, a dialogue bundle and the world's group only. The world table is not changed in this change; with no capture, which slice set a party really starts in is not known.

## Layout

| Path | What it is |
|---|---|
| `es/mission_marathon_titan/mission_marathon_titan.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_marathon_titan/mission_marathon_titan/mission_marathon_titan_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_marathon_titan/mission_marathon_titan/bundle_*.es` | one file per encounter bundle (one), named for its group id (no name found for any) |
| `es/mission_marathon_titan/*.esu` | small classes for rows that come in groups (the cutscene class, the interaction class and the objective class) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **inferred** = a reading of ours from the row names, the bundle structure and the slice sets the bundles are served in, with the way to confirm it (a lab run);
**ours** = an arrangement we chose; **open value** = a number that no row or source gives, a placeholder of ours (each is marked `# open value: ours` in the script).
Nothing is labelled capture: there is none.

**The phases** are the five type-60 rows (`phase_solarforge_goto`, `_activate`, `_cinematic`, `_kill`, `_end`). The order is inferred from the names: go to the forge, activate and focus the lasers, the cinematic, kill, the end. **The export lists the lasers' phase before the goto phase**, so the order of those two is ours (a goto first is the natural start; a lab run would confirm it). **The objectives** are `pf_obj_goto_forge`, `pf_obj_activate_laser`, `pf_obj_focus_laser` and `pf_obj_kill_vex` (each with an incoming and a completion line and no trigger of its own).

**The squads and objects** are the one encounter bundle's (`0x9bbee020`, served in slice set 0): the first emitter and the first laser's four beam objects go with the activate objective, the second emitter, the focus squad and the second laser's two beam objects with the focus objective, and the eight ambush squads with their clouds with the kill phase. That split is inferred from the names; the order is ours.

The squad and object rows the scripts place are rows of the 56578 export, in bundles served in the world's own slice sets; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle's name was not found (`0xd21c7894`), so the root names it by its group id; no name was found for the encounter bundle either, so it is a file named for its group id.

| Bundle | Group id | What it holds |
|---|---|---|
| (`0xc17d6719`) | `0xc17d6719` | the dialogue sequences and the music (6 rows); not written |
| (`0xd21c7894`) | `0xd21c7894` | the phase rows (type 60), four objectives, the cinematic, the forge monitor and volume (32 rows) |
| `bundle_9bbee020` | `0x9bbee020` | slice set 0: the forge, the lasers, 19 squads, two laser placements, devices and firing areas (95 rows) |

The region `0xEF476688` is the region hash of both slice sets (0 and 1).

## Phases and objectives

Order is inferred (above): the phase names, with the first two phases' order ours (see above). The objectives of a phase are listed in the order of the phase files.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_solarforge_goto` | `0xEF476688` (0 and 1, the start) | `pf_obj_goto_forge` | `bundle_9bbee020` | ready; the forge raised; the monitor `pm_enter_forge` bound to `tv_enter_forge` (inferred) |
| 2 | `phase_solarforge_activate` | `0xEF476688` | `pf_obj_activate_laser`, `pf_obj_focus_laser` | `bundle_9bbee020` | each laser's placement used (ours) and its squads dead; the beam objects raised |
| 3 | `phase_solarforge_cinematic` | `0xEF476688` | none | `bundle_9bbee020` | the cinematic object and the forge's spark; the cinematic `pf_135e_ham` |
| 4 | `phase_solarforge_kill` | `0xEF476688` | `pf_obj_kill_vex` | `bundle_9bbee020` | the eight ambush squads and their clouds in two groups (ours) |
| 5 | `phase_solarforge_end` | `0xEF476688` | none | none | a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: every phase is in the one region the world has (both slice sets).

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`phase_solarforge_activate` begins at 23 s, `phase_solarforge_cinematic` 70, `phase_solarforge_kill` 91, `phase_solarforge_end` 136, `activity_complete` at about 140 s with 8 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (48 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the pause before the end. Open value, ours.
- That the lasers' phase follows the goto phase, which squads belong to which laser, that a laser's objective is done by using its placement and the order of the ambush groups are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives (there is no capture), failure and retry, checkpoints and rewards are in the rows only as names.
Open: everything about the order and the slices (the way to confirm it is a lab run); what the lasers' sequences do; what kills the Vex in the kill phase (the world's squads are named for the ambush).
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger or a monitor whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

- The dialogue bundle and the music, the objectives' own incoming and completion lines beyond waiting on them, the two nav points and the action point `ap_forge`.
- The two enemy objectives (pre-forge and ambush), the squad members (the goblins and clouds), the three devices, the two laser activation sequences, the laser origins, the infinite super hop-on.
- The firing areas and influencer sets, the squad group (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch12.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_marathon_titan_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_marathon_titan: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

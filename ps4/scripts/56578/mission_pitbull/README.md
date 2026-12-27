<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_pitbull: the project's own Download Complete script (build 56578)

BullShcript source for the story mission Download Complete (world `mission_pitbull`; activity 393 and 394 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with no live capture behind it: its phase and objective order and its slices are inferred from the row names. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_pitbull=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`pitbull.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch10.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_pitbull/mission_pitbull.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_pitbull/mission_pitbull/mission_pitbull_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_pitbull/mission_pitbull/bundle_*.es` | one file per encounter bundle (three), named for its group id (no name found for any) |
| `es/mission_pitbull/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the placement class) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **inferred** = a reading of ours from the row names, the bundle structure and the slice sets the bundles are served in, with the way to confirm it (a lab run; there is no live capture of this world); **ours** = an arrangement we chose; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**There is no live capture of this world. No run of the live capture (Xbox 360, build 51539) exists for it, so the order is inferred from the row names: each phase's name says where it is and what it asks (the penthouse: go there, interact; the atrium: open the door, get the data, defend it; then the end), the phase bundle's objectives carry the same names, and the mission's own bundles are served in one slice set each (the courtyard 40, the penthouse 136, the atrium 0); the way to confirm it is a lab run.** Every start slice, phase order, objective order and squad assignment below is ours or inferred, and the replay below shows only that the scripts compile and run offline on the export.

**The start slice is inferred:** slice set 40 (the courtyard, no region name found: `0x1fe2db2a`), because the first phase's objective walks to the penthouse and the courtyard bundle is the mission's only other bundle before it. **The phase bundle's name was not found** (the world's name is not its group id): the root names it by its group id, `0xaf720cf5`.

The squad and object rows the scripts place are rows of the 56578 export, in bundles served in one slice set of the world; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle's name was not found (its group id is `0xaf720cf5`; the root names it by id); no name was found for the three encounter bundles either, so each is a file named for its group id. The dialogue and music bundle (`0x3c1908b9`) and the other slice bundles are not written.

| Bundle | Group id | What it holds |
|---|---|---|
| (no name found) | `0xaf720cf5` | the phase rows (type 60), their objectives and objects (65 rows) |
| `bundle_b3107af0` | `0xb3107af0` | slice 40: the courtyard's eight squads (40 rows) |
| `bundle_88fb49f0` | `0x88fb49f0` | slice 136: the penthouse's 15 squads and two placements (78 rows) |
| `bundle_e45dbdc3` | `0xe45dbdc3` | slice 0: the atrium's 16 squads and two placements (95 rows) |

The region `penthouse` (slice set 136) equals the region hash of that slice set; slice sets 40 and 0 are named by their hashes (`0x1fe2db2a`, `0x92a9921f`).

## Phases and objectives

Order is inferred (above): the phase names. The objectives of a phase are listed in the order of the phase files.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `pitbull_penthouse_goto_phase` | `0x1fe2db2a` (40, the start) | `pitbull_penthouse_goto_objective` | `bundle_b3107af0` | ready; the courtyard squads; the penthouse monitor (inferred) |
| 2 | `pitbull_penthouse_interact_phase` | `penthouse` (136) | `pitbull_penthouse_interactable_objective`, `pitbull_penthouse_terminal_objective` | `bundle_88fb49f0` | the placements and the upper and lower squads; a 10 s wait (open value, ours); the terminal used (180 s at most, ours) |
| 3 | `pitbull_atrium_open_door_phase` | `0x92a9921f` (0) | `pitbull_atrium_open_door_objective`, `pitbull_atrium_drop_down_objective` | `bundle_e45dbdc3` | the door console and squads; the console used (180 s at most, ours); the drop-down trigger (inferred) |
| 4 | `pitbull_atrium_get_data_phase` | `0x92a9921f` (0) | `pitbull_atrium_clear_objective` | `bundle_e45dbdc3` | the engineering squads, done once dead (ours) |
| 5 | `pitbull_atrium_defend_phase` | `0x92a9921f` (0) | `pitbull_atrium_get_data_objective`, `pitbull_atrium_clear_again_objective` | `bundle_e45dbdc3` | the get-data placement; a 10 s wait (open value, ours); the three waves in steps (ours) |
| 6 | `pitbull_end_phase` | `0x92a9921f` (0) | none (inferred) | none | a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice set the bundle of its objectives is served in (inferred).

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`pitbull_penthouse_interact_phase` begins at 23 s, `pitbull_atrium_open_door_phase` 48, `pitbull_atrium_get_data_phase` 82, `pitbull_atrium_defend_phase` 149, `pitbull_end_phase` 227, `activity_complete` at about 230 s with 8 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (72 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 10 s (twice): what completes the interaction and the get-data objective. Open value, placeholder of ours.
- 180 s (twice): how long the terminal's and the door console's use is waited on before the script goes on (ours).
- 3 s: the wait before the activity completes. Open value, ours.
- Which phase and objective each squad belongs to, that the penthouse monitor is the first objective's end and that the waves are in steps are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives (nothing shows any of them), failure and retry, checkpoints and rewards are in neither the rows nor any capture.
Open: everything about the order and the slices (the way to confirm it is a lab run); what completes the interaction and data objectives; the conditions of every trigger; the region names of two slice sets.
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

- The dialogue and music sequences (`0x3c1908b9`), the objectives' own incoming and completion lines beyond waiting on them.
- The archive ghost link, the clear volumes and the nav points of the phases.
- The courtyard's dummy door and control-panel objects, the spawn-ambush monitor and volume, the penthouse's door objects and fallback volumes and spawn trigger, the atrium's elevator door devices, screens, alert trigger and volumes, and the bundles' objectives.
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

Ours: phase 1 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. No timer, and no earlier fight or console wait is touched. Only waits in the phase scripts are covered, not those inside the encounter files. Offline results only: nothing here says how it plays in game.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_pitbull_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_pitbull: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

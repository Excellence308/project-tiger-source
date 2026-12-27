<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# quest_paper: the project's own A Spark in Shadow script (build 56578)

BullShcript source for the quest A Spark in Shadow (world `quest_paper`; activity 258). It is **ours**: written for this
project from the rows of the content export. It is not Bungie's script: the repo holds no script for this world.
The activity host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=quest_paper=<this folder>`. It is
written the way the strikes were (#506, `tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #530); the generator is
`tools/script-host/tools/story-gen` (`paper.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch14.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## There is no capture behind this script

**No live capture of this world exists** (no run of the live capture, Xbox 360, build 51539, covers it). So nothing is taken from one: the order of the phases and objectives,
the start slice, the squad assignments and every wait below are inferred from the row names, the bundle structure and the slice sets (the way #530 did for King of the Mountain,
The Plaguelands and The Iron Tomb), and the way to confirm them is a lab run.

The world has 30 slice sets; the script starts in `lobby`, the region of slice set 97, whose state hash is the FNV-1 of `opening_cri_phase` (inferred: a state belongs to the mission phase it is named for). The world table starts the activity there (`ps4/fixtures/56578/scripts/activities.txt`, activity 258: `start=97`, source `first phase state`; it was slice set 0, a stand-in). The subway phases are played in `subway` (176).

Joining it: the join rule was not read for this folder.

## Layout

| Path | What it is |
|---|---|
| `es/quest_paper/quest_paper.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/quest_paper/quest_paper/quest_paper_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/quest_paper/quest_paper/bundle_*.es` | one file per encounter bundle (two), named for its group id (no name found for any) |
| `es/quest_paper/*.esu` | small classes for rows that come in groups (the cutscene class, the warp gate class and the objective classes) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **inferred** = a reading of ours from the row names, the bundle structure and the slice sets the bundles are served in, with the way to confirm it (a lab run);
**ours** = an arrangement we chose; **open value** = a number that no row or source gives, a placeholder of ours (each is marked `# open value: ours` in the script).
Nothing is labelled capture: there is none.

**The phases** are the five type-60 rows (`opening_cri_phase`, `goto_lobby_phase`, `goto_subway_phase`, `subway_action_phase`, `subway_boss_phase`); the order is ours, read from the names (the export lists subway_action before goto_subway). The lobby fight is placed in the goto_subway phase because the phase's sequence is `_seq_disciples_spawn` (ours).

**The squads** are the two encounter bundles' (`0x65f8d907`, served in slice set 96: the lobby's front and main squads; `0xd1806916`, served in 176: the subway's two encounters and a warp gate) and the boss's squads, which are rows of the phase bundle. Where a phase has a trigger, the wait is the trigger OR the phase's squads dead (ours), so no goto wait stalls on a trigger that never fires. The boss fight has no trigger wait: its squads are placed as the phase starts (ours).

The squad and object rows the scripts place are rows of the 56578 export, in bundles served in the world's own slice sets; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`quest_paper`: the FNV-1 of that name is the bundle's group id); no name was found for the two encounter bundles, so each is a file named for its group id. The regions `lobby` and `subway` equal the region hashes of slice sets 96 and 97, and 176.

| Bundle | Group id | What it holds |
|---|---|---|
| `quest_paper` | `0x941b9b76` | the phase rows (type 60), the four objectives, the cinematic, the phase triggers, the boss's squads and arc objects (130 rows) |
| `bundle_65f8d907` | `0x65f8d907` | slice set 96: the lobby, 21 squads, five monitors, firing areas (107 rows) |
| `bundle_d1806916` | `0xd1806916` | slice set 176: the subway, 15 squads, a warp gate, three monitors (67 rows) |

The regions `lobby` (slice sets 96 and 97) and `subway` (176) equal the region hashes of those slice sets.

## Phases and objectives

Order is inferred (above): the phase names (not the export's row order). The objectives of a phase are listed in the order of the phase files.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `opening_cri_phase` | `lobby` (96 and 97; 97 is the start) | none | none | ready; the opening cinematic `pf_135c_mag` |
| 2 | `goto_lobby_phase` | `lobby` | `pf_obj_goto_lobby` | `bundle_65f8d907` | the front squads; `pt_lobby` (bound to the lobby location) or the squads dead |
| 3 | `goto_subway_phase` | `lobby` | `pf_obj_goto_subway` | `bundle_65f8d907` | the main fight in groups; `pt_subway` (bound to the subway location) or the squads dead |
| 4 | `subway_action_phase` | `subway` (176) | `pf_obj_find_vekron` | `bundle_d1806916` | the two encounters and the warp gate; `pt_complete_subway_action_phase` (bound to its volume) or the squads dead |
| 5 | `subway_boss_phase` | `subway` | `pf_obj_kill_vekron` | none (the phase's own rows) | Vekron, his fodder, the minotaur and the clouds placed together; the boss's fall; a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: the world has 30 slice sets; the phases use two of them.

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`goto_lobby_phase` begins at 21 s, `goto_subway_phase` 58, `subway_action_phase` 80, `subway_boss_phase` 103, `activity_complete` at about 148 s with 13 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s and logs no phase message). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (67 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the pause before the end. Open value, ours.
- 30 s: how long the boss is waited on to stand before its fall is (the shared helper). Ours.
- The order and grouping of the squads, which phase holds the lobby fight and what each trigger does are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives (there is no capture), failure and retry, checkpoints and rewards are in the rows only as names.
Open: everything about the order and the groups (the way to confirm it is a lab run); what the boss start trigger does; the conditions of every trigger.
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger or a monitor whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

- The music, the objectives' own incoming and completion lines beyond waiting on them, the phases' sequences and action points.
- The lobby's vex gate and arc effect objects, the AI objectives, the monitors and volumes of both bundles, the squad groups and pilots, the boss phase's arc objects, teleport checks and AI sequence, the invincible warp gate object and its filter.
- The public events the world's other slice sets serve, the firing areas and influencer sets and the globals.
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch14.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A fight already left behind (ours)

Ours: in phases 2, 3 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `quest_paper_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `quest_paper: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

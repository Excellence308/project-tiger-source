<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_moon_m7_selection: the project's own The Wakening script (build 56578)

BullShcript source for the story mission The Wakening (world `act_moon_m7_selection`; activity 211 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_moon_m7_selection=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way Shrine of Oryx and The Archive were (#515); the generator is `tools/script-host/tools/story-gen` (`wakening.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch2.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_moon_m7_selection/act_moon_m7_selection.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_moon_m7_selection/act_moon_m7_selection/act_moon_m7_selection_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_moon_m7_selection/act_moon_m7_selection/enc_*.es` | one file per encounter bundle, named for its bundle |
| `es/act_moon_m7_selection/*.esu` | small classes for rows that come in groups (the phase objective and its variants) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = the live capture (Xbox 360, build 51539) of this same world, one run
each: its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows and trigger firing are never on its wire); **ours** =
an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice set 8** (`accelerator`), which matches the activity table's start.

**The slice sequence is `capture`:** one run of the live capture shows 8, 48, 24, 88, 80 (`accelerator`, `moonbase`, `launchtubes`, `strength`, `selection`). The objective order in that run is `capture`: the launch tubes goto is active from 8 until the party is in 24; the selection goto is active in 24 and then 88; the hall goto and the boss kill are served in 80. The trigger rows served agree with the phases they belong to (`pt_crota` of the boss phase among them).

**The last phase is inferred.** `moon_m7_phase_selection_final` has no objective and no other row; it is placed after the boss. **The accelerator phase is not scripted:** `moon_m7_phase_accelerator` is never seen in the capture, nothing says where it plays, and the root does not declare it (open). Slice 8 is the accelerator's region, which is the start.

**The squads are the ones one run of the live capture serves.** The twist troopers (`sq_twist_left_trooper`, `sq_twist_right_trooper` of `enc_selection_m7`) and, on the load of slice 88, the first two exploders (`sq_m7_exploder1`, `sq_m7_exploder2` of `enc_strength_m7`). Where and when each is placed is ours. The boss is no squad one run of the live capture serves.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; the three encounters matched a name (`enc_<region>_m7`); the other bundles of the world hold no name found.

| Bundle | Group id | What it holds |
|---|---|---|
| `act_moon_m7_selection` | `0xf8725c53` | the six phase rows (type 60; five are played), their objectives, triggers and volumes (43 rows) |
| `enc_selection_m7` | `0x1bf75a33` | the selection chamber (slice set 80): twist, hall, cave, deck, arena, Crota's spawns (473 rows) |
| `enc_strength_m7` | `0x7da1d57c` | strength (slice set 88): exploders, shriekers, wizard (57 rows) |
| `enc_launchtubes_m7` | `0x52f0f353` | the launch tubes (slice set 24): the bowl, tube and floor squads, gates (135 rows; the squads are ours, the capture does not serve them) |

The regions `accelerator` 8, `launchtubes` 24, `moonbase` 48, `selection` 80 and `strength` 88 each equal the region hash of that slice set, which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture` except the last phase, which is inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `moon_m7_phase_launchtubes` | `accelerator` (8, the start) | goto | `enc_launchtubes_m7` | ready, the launch tubes' gates opened and their bowl, tube and floor squads set to be placed at their volumes (stand-in, ours: the party walks those rooms during this goto), then the goto to the launch tubes |
| 2 | `moon_m7_phase_selection` | `selection` (80) | goto | `enc_strength_m7` | the two exploders, the gates of Strength opened (stand-in), then the goto through Strength |
| 3 | `moon_m7_phase_selection_hall` | `selection` (80) | goto | `enc_selection_m7` | the two twist troopers, then the hall goto |
| 4 | `moon_m7_phase_selection_boss` | `selection` (80) | kill | none | Crota's trigger, a 10 s wait (open value), then the kill is done |
| 5 | `moon_m7_phase_selection_final` | `selection` (80) | none (inferred) | none | a 3 s wait (ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: the first phase plays in the start slice (its goto is done on entering 24); the selection phases play in `selection` (80), the slice their names carry (the selection goto is active in 24 and 88 before it).

## Replay

Against the content export, with the lab assist (20 s) releasing the player-only waits: `moon_m7_phase_launchtubes` begins at 0 s, `moon_m7_phase_selection` 23, `moon_m7_phase_selection_hall` 46, `moon_m7_phase_selection_boss` 68, `moon_m7_phase_selection_final` 134, `activity_complete` at about 137 s with 9 assists. Most of it is assist waits where a player would be the real wait.
The test also checks that every declared member (28 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 10 s: how long the boss objective waits after the Crota trigger (`moon_m7_phase_selection_boss`): nothing in the rows or the capture says what kills the boss. Open value, placeholder of ours.
- 3 s: the wait before the activity completes. Ours.
- The route doors and gates (`o_door*`, `o_gate*`) go to device position 1 when the first phase that lists their encounter starts its objective (`open_doors`), and each encounter's squads are pointed at its one AI objective (`set_objective`), with a task when one task of that objective is named for the squad (`set_task`, FNV-1 of the squad's name without `sq_`). Stand-ins, ours: what opens a door and what gives a squad its objective is not in the rows.
- The selection bundle holds two AI objectives, so its squads are pointed at neither.

## Not observable (open)

Dialogue, music and cinematics, trigger conditions, what causes a transition, counters, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: the accelerator phase (never seen, position unknown, not declared); what the boss is and what kills it; the rest of the selection bundle.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue and music sequences (the audio bundle, the crota chant) and the objectives' own incoming and completion lines beyond waiting on them.
- The accelerator phase (`moon_m7_phase_accelerator`, no rows), the selection dialogue trigger (`pt_selection_phase_dialog_a`), the arena volume and nav point of the boss phase, and the phases' location rows beyond a declaration.
- The rest of the selection bundle (twist knights and troopers, hall, cave, deck and ogre, the arena squads and minions, Crota's thrall spawns, the oversoul prefab, the flame sequences) and of the strength bundle (the other four exploders, shriekers, the wizard).
- The other slice bundles (patrols, chests, coils, events, ambient squads of the world).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch2.test.mjs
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

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_moon_m7_selection_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_moon_m7_selection: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

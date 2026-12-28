<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_elevator: the project's own Cayde's Stash script (build 56578)

BullShcript source for the story mission Cayde's Stash (world `mission_elevator`; activity 241 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_elevator=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #524); the generator is `tools/script-host/tools/story-gen` (`elevator.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch7.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_elevator/mission_elevator.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_elevator/mission_elevator/mission_elevator_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_elevator/mission_elevator/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for any) |
| `es/mission_elevator/*.esu` | small classes for rows that come in groups (the phase objective and its variants, no other class) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 16** (`blast`), which matches the fixture.

**The slice sequence is `capture`:** one run of the live capture shows 16, 168, 8 (`blast` is slice set 16, `ship` 168 and `ball` 8). The objective order in that run is `capture`: the goto-ship objective in 16; the goto-ball objective in 16, then 168, then 8; the goto-bridge and gantry objectives in 8; then the goto-boss, boss and loot objectives; then the activity completes. The elevator objective and the checkpoint objective never appear in that run: they are declared, never announced, and not scripted as reached (open). The type-60 order of the phase rows in that run is `capture`. In that run the credits cinematic (activity 229) follows as a separate activity; it is not part of this script.

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The blast's squads (the dropship, the snipers, the left and right Taken, the centre anchor) in the order that run shows them, split over the first two phases; the ship's two psion squads, served on the entry to 168; the ball's squads, served on the entry to 8, in the order that run shows them, split by us over the goto-bridge, gantry, goto-boss and boss objectives, each group behind the bundle trigger its name says it belongs to (inferred from the row names).

**Trigger rows are `row`; what each gates is inferred.** The goto objectives' triggers end their objectives; the ball bundle's ten triggers are declared and the script waits on the nine whose names say what they place (the remove-elevator-squad trigger and the ketch-peace-out trigger are declared only). Trigger firing is never on the wire.

**The doors, the elevator, the ball panels and the crate are ordered as one run of the live capture orders them;** where this script has no event of its own for an order the moment is inferred and the script says so. Closing orders on anything that blocks the way are not written, so that nobody is shut out. The elevator car returns for the next player. Most are device rows (type 22), sent only with `D1_AH_SCRIPTS_DEVICE_ROWS=1`.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`mission_elevator`); no name was found for the three encounter bundles of the visited slices, so each is a file named for its group id. The phase bundle also holds the mission's phase objects (not all written); the bundles of the slices that run never visits are not used.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_elevator` | `0x5bf0aa06` | the five phase rows (type 60), their objectives, triggers, volumes and objects (78 rows) |
| `bundle_4a0f2dd9` | `0x4a0f2dd9` | the blast: the initial, Taken and dropship squads, the blights (78 rows) |
| `bundle_73410941` | `0x73410941` | the ship: the psion, sniper and anchor squads, the hangar door (37 rows) |
| `bundle_9d6d5f70` | `0x9d6d5f70` | the ball: the elevator, ambush, mid, ring, lift and boss squads, the ball elevators, the triggers (197 rows) |

The regions `blast` 16, `ship` 168 and `ball` 8 each equal the region hash of that slice set.

## Phases and objectives

Order is `capture`. The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `goto_ship_phase` | `blast` (16, the start) | go to the ship (goto) | `bundle_4a0f2dd9` | ready; the dropship and sniper squads; the trigger |
| 2 | `gantry_ball_phase` | `blast` (16, then 168, then 8) | goto the ball (goto), the bridge (goto), the gantry; the elevator objective declared only | `bundle_4a0f2dd9`, `bundle_73410941`, `bundle_9d6d5f70` | the Taken squads, the psions, then the ball's elevator, ambush and mid squads behind their triggers |
| 3 | `climb_ball_phase` | `ball` (8) | goto the boss (goto); the checkpoint objective declared only | `bundle_9d6d5f70` | the ring and lift squads behind their triggers; the three gantry-fall triggers declared |
| 4 | `boss_ball_phase` | `ball` (8) | the boss | `bundle_9d6d5f70` | the boss, psion and sniper squads once the boss trigger has fired; done once the boss squad is dead (ours) |
| 5 | `get_item_ball_phase` | `ball` (8) | the loot button | none | a wait (open value, ours), then `set_activity_complete()`, the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`gantry_ball_phase` begins at 23 s, `climb_ball_phase` 178, `boss_ball_phase` 201, `get_item_ball_phase` 246, `activity_complete` at 262 s with 17 assists (the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (102 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 10 s: what completes the loot. Nothing in the rows or in one run of the live capture (Xbox 360, build 51539) says. Open value, placeholder of ours.
- 3 s: the wait before the activity completes. Open value, ours.
- Which squads each objective counts and which trigger gates which group are ours or inferred.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: the elevator and checkpoint objectives (never appear in that run); what completes the gantry objective and the loot; the conditions of every trigger; the cinematics.
A section that waits on an in-game trigger whose condition is inferred from its row name would stall the mission in game if that trigger never fires (open). Everything the scripts do about them is ours and labelled so above.

## Not written

- The dialogue and music sequences and the objectives' own incoming and completion lines beyond waiting on them.
- The phase bundle's pipes, gantry ghost link, elevator device and objects, nav points, loot button object and filter.
- The blast's initial squads, mid snipers, skiff, blights, Taken fx and schism loop objects; the ship's snipers, anchors, psion spawn trigger and hangar door object; the ball's first ambush sniper, ball elevator objects, hop-on and filters, spawn overrides, teleport point and ketch monitor.
- The shade performance (declared, not driven).
- The firing areas and the squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch7.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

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
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 445 are ordered by a script and 593 are left out.

- start of `climb_ball_phase`: `climb_ball_phase.o_gantry_arm`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_elevator_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_elevator: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

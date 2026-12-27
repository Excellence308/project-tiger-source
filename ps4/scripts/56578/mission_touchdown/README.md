<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_touchdown: the project's own The Dreadnaught script (build 56578)

BullShcript source for the story mission The Dreadnaught (world `mission_touchdown`; activity 275 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_touchdown=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way Shrine of Oryx and The Archive were (#515); the generator is `tools/script-host/tools/story-gen` (`dreadnaught.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch2.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_touchdown/mission_touchdown.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_touchdown/mission_touchdown/mission_touchdown_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_touchdown/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the cutscene) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = the live capture (Xbox 360, build 51539) of this same world, one run
each: its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows and trigger firing are never on its wire); **ours** =
an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice 129** (the landing cinematic), which matches the activity table's start. The mission is private (no public host). The region name `shroud` is the region hash of both slice 128 and slice 129 (one hash for both); the start is slice 129.

**The slice sequence is `capture`:** one run of the live capture shows 129, 128, 72, 8 (`shroud`, `shroud`, `core`, `breech`). The objective order in that run is `capture`: `goto_core`, `find_path`, `goto_core` again, `goto_core_fallback` (the infiltrate phase, in 129 and 128); `goto_core` (slice 72), `goto_core_fallback`, `disable_shroud` (the disable-core phase); `investigate_cabal` (slice 8), `deploy_link` (the breech phase); `eliminate_cabal` (the secure phase); then the activity completes. The phase order infiltrate_shroud, disable_core, goto_breech, secure_breech is `capture`.

**The first and last phases are inferred.** `phase_touchdown_cinematic_landing` (the landing cinematic row) is placed first because the capture starts in the landing cinematic's slice, and `phase_touchdown_outro` last; neither has an objective in the capture.

**The fallback objectives are ours.** One run of the live capture shows each `_fallback` objective after its main one (order only). What brings it, whether a timer or the phase's `objective_fallback_trigger` is not observed: the scripts hold the main objective up to 60 s (open value: ours) and then announce the fallback.

**The squads are the ones one run of the live capture serves; their phase is ours.** The caves' two squads (`0x9405a5b0`) and the courtyard's door sentries and first summoner (`0x9e35e180`) go to the infiltrate phase; the three guards (`0x45de78dc`) to the disable-core phase; the breech task's squads (`0x9e7d3c02`) to the goto-breech phase; the ten Cabal squads of the assault bundle (`0x0c6ea3a4`, served to the end) to the secure phase, where `eliminate_cabal` is done once they are dead. When each is served is `capture`; which phase and objective it belongs to is ours. The bundles `0x9e5c0663`, `0x4612a11e`, `0x3a56a729`, `0xabd45f37` and `0xe57d6be6` hold no squad (objects, devices, a trigger) and are not scripted; the ghost dialogue sequences (`0x5476e5b1`) are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`mission_touchdown`); the five encounter bundles scripted hold no name found, so each is a file named for its group id.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_touchdown` | `0x368a1501` | the six phase rows (type 60), their objectives, triggers, volumes, devices and the cinematics (142 rows) |
| `bundle_9405a5b0` | `0x9405a5b0` | the caves, exterior and hall squads (113 rows; no name found) |
| `bundle_9e35e180` | `0x9e35e180` | the courtyard: sentries, summoners, mezzanine, shards, blight squads (552 rows; no name found) |
| `bundle_45de78dc` | `0x45de78dc` | the ambient guards, officers, champions (178 rows; no name found) |
| `bundle_9e7d3c02` | `0x9e7d3c02` | the breech defence: gateway, passage, wall, breech and transept squads (378 rows; no name found) |
| `bundle_0c6ea3a4` | `0x0c6ea3a4` | the assault: Cabal waves, Hive waves, cutters, the goliath (191 rows; no name found) |

The regions `shroud` (slices 128 and 129), `core` 72 and `breech` 8 each equal the region hash of that slice set.

## Phases and objectives

Order is `capture` except the first and last phases, which are inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_touchdown_cinematic_landing` | `shroud` (129, the start) | none | none | ready, then the landing cinematic until it is done (inferred first) |
| 2 | `phase_touchdown_infiltrate_shroud` | `shroud` | goto_core, find_path, goto_core, goto_core_fallback | `bundle_9405a5b0`, `bundle_9e35e180` | find_path at its trigger, goto_core again, a wait (open value), the fallback at its trigger |
| 3 | `phase_touchdown_disable_core` | `core` (72) | goto_core, goto_core_fallback, disable_shroud | `bundle_45de78dc` | the view trigger (a wait of 60 s first, open value), the fallback, then the three node capture triggers, armed together (inferred), each node's shell removed once reached |
| 4 | `phase_touchdown_goto_breech` | `breech` (8) | investigate_cabal, deploy_link | `bundle_9e7d3c02` | investigate at its trigger, deploy_link once the deploy link placement is used (inferred) or after 90 s |
| 5 | `phase_touchdown_secure_breech` | `breech` (8) | eliminate_cabal | `bundle_0c6ea3a4` | the ten Cabal squads, done once they are dead (ours) |
| 6 | `phase_touchdown_outro` | `breech` (8) | none | none | a 3 s wait (ours), then `set_activity_complete()` and the lifetime's `end_game(30)` (inferred last) |

Regions: the first two phases play in `shroud`, the disable-core phase in `core` (72) and the last three in `breech` (8).

## Replay

Against the content export, with the lab assist (20 s) releasing the player-only waits: `phase_touchdown_cinematic_landing` begins at 0 s, `phase_touchdown_infiltrate_shroud` 21, `phase_touchdown_disable_core` 90, `phase_touchdown_goto_breech` 263, `phase_touchdown_secure_breech` 311, `phase_touchdown_outro` 381, `activity_complete` at about 399 s with 17 assists. Most of it is assist waits where a player would be the real wait.
The test also checks that every declared member (122 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- Squad tasks, their triggers and the gaps between steps follow the 56578 reference notes (values and order only; the code and words are ours). A wait on a trigger or a health reading that could hang is capped (the caps are ours). Not seen in game yet.
- 60 s: how long a main objective is held before its fallback follows (infiltrate and disable-core phases). Open value, ours.
- 18 s and 47 s: how long after the passage and breech nodes are reached their shells go (the wall's goes at once): the 56578 reference notes' holds.
- 90 s: how long the deploy link placement is waited on before the mission goes on (ours).
- 3 s: the wait before the activity completes. Ours.

## Not observable (open)

Dialogue, music and cinematics, trigger conditions, what causes a transition, counters, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: what completes the disable objective, whether the deploy link is a use or a timed hold, what opens the other doors of the Dreadnaught's slices and which squads eliminate_cabal counts; the dustoff cinematic (`lz_dustoff_cinematic`) of the secure phase.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue (the ghost dialogue sequences) and the objectives' own incoming and completion lines beyond waiting on them; the secure phase's dustoff cinematic.
- The infiltrate phase's other triggers and volumes (platforms, caves, exploring, the ghost prompt), the ghost links, turret squads, stun hop-on and filter, look triggers and loot, the breech phases' caches, every nav point and the deck's other doors (the doors, bridges, shells, lights and conduits that one run of the live capture orders are ordered as device rows, D1_AH_SCRIPTS_DEVICE_ROWS=1).
- The rest of the five scripted encounter bundles (the courtyard's mezzanine, shard and blight squads, the breech defence's gateway, passage, wall and transept squads, the assault's Hive squads, cutters and goliath), the squadless bundles and the other slice bundles.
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

Ours: phase 2 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. No timer, and no earlier fight or console wait is touched. Only waits in the phase scripts are covered, not those inside the encounter files. Offline results only: nothing here says how it plays in game.

## Volume switches taken from a recording of the original

Kill, damage and respawn zones (trigger groups), written by `tools/script-host/tools/strike-gen/recorded.mjs`, each with its
volume. The switch is recorded; the moment of ours that stands for it is ours. The host sends the volume in every activity
once its row settings are wanted (`D1_AH_SCRIPTS_HOP_ONS`).

- `bundle_9e7d3c02`, `begin_core` after `ring_of_blood_aod_floor.raise_floor()`: off `ring_of_blood_aod_floor.remove_fire_debuff_toggle`, `ring_of_blood_aod_floor.safe_area_back_toggle`, `ring_of_blood_aod_floor.safe_area_left_toggle`, `ring_of_blood_aod_floor.safe_area_right_toggle`, `ring_of_blood_aod_floor.safe_area_middle_toggle`, `ring_of_blood_aod_floor.safe_area_bottom_toggle`
- not ordered, a fire floor the party walks on, whose cycle no script of ours runs: `ring_of_blood_aod_floor.fire_floor_back_toggle` on, `ring_of_blood_aod_floor.fire_floor_left_toggle` on, `ring_of_blood_aod_floor.fire_floor_right_toggle` on, `ring_of_blood_aod_floor.fire_floor_middle_toggle` on, `ring_of_blood_aod_floor.fire_floor_bottom_toggle` on, `ring_of_blood_aod_floor.center_left_toggle` on, `ring_of_blood_aod_floor.center_right_toggle` on, `ring_of_blood_aod_floor.bottom_left_toggle` on, `ring_of_blood_aod_floor.bottom_right_toggle` on, `ring_of_blood_aod_floor.stairs_left_toggle` on, `ring_of_blood_aod_floor.stairs_right_toggle` on, `ring_of_blood_aod_floor.top_volume_toggle` on

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_touchdown_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap.
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_touchdown: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock completes a mission or an objective. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

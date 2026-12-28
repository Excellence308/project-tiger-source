<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_deja: the project's own Lost to Light script (build 56578)

BullShcript source for the story mission Lost to Light (world `mission_deja`; activity 238 (the normal path; activity 230 is a derived cinematic row of it) and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_deja=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #524); the generator is `tools/script-host/tools/story-gen` (`deja.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch7.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_deja/mission_deja.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_deja/mission_deja/mission_deja_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_deja/mission_deja/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for any) |
| `es/mission_deja/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the objective with an incoming and a completion line and no trigger (rows with no phase prefix)) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 40** (`lowercitadel`), which matches the fixture (activity 238's row).

**The slice sequence is `capture`:** one run of the live capture shows 40, 88, 80, 88, 24 (`lowercitadel` is slice set 40, `strength` 88, `selection` 80 and `launchtubes` 24). The objective order in that run is `capture`: the goto-selection objective from 40 (announced again in 80); kill the boss (announced only), gather the shard and the dummy objective (announced only) in 80; the escape objective in 80 and then 88; the pick-up-key objective in 88; the escape objective again in 88 and then 24; then the activity completes. The explore-ketch and clear-ketch objectives belong to the secret branch (activity 239, the heroic variant; slices 64 and 56), not the normal path, and are not scripted (open).

**The phase order is the export's, not the capture's.** The eleven phase rows are type 60, which never appear on that run's wire; the order here is the order the export lists them. **Which phase holds which objective is inferred from the phase names** (goto-selection and selection-entrance for the goto objective; selection-boss for kill-boss and the shard; selection-crystal for the dummy objective; selection-escape through moon bay for the escape objective, the key and the escape again). The objective rows carry no phase prefix (except the dummy objective): placing them is ours. The pick-up-key objective is put in the phase where the return to slice 88 fits (ours). The escape objective is one objective across the last phases; the phase that announces it again, and the one that finishes it, are ours.

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The citadel's ambient squads (40); the strength bundle's ambient squads (88, the first visit) and the three ambush groups the export holds (a, b and c) together on the return to 88; the selection's ambient squads, the boss squad with its reinforcements, thralls, anchors and Oryx, and the ambush that follows (80); the launch tubes' D, E and F ambushes (24), the E ambush's squads and the D ambush's last items placed together in the second tubes phase (ours). The two bundles of the slices the party never visits in the normal path (`0xd1250fdc`, `0x61b7ee6b`) are not used.

**Trigger rows are `row`; what each gates is inferred.** The phase triggers end the phases that wait on them (inferred from the names: a trigger named for a location is bound to the phase's location of that name). The moon bay trigger is declared and not waited on: that run shows the activity complete in slice 24 and the moon bay is slice set 56, which it does not visit (open). The secret door trigger is not used.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`mission_deja`); no name was found for the four script bundles of the visited slices, so each is a file named for its group id. The phase bundle also holds the strength and launch-tubes doors' devices (ordered), the secret door's and the music row (not written); `0xd1250fdc` and `0x61b7ee6b` and the bundles of the slices that run never visits are not used.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_deja` | `0xff0bf112` | the eleven phase rows (type 60), the seven objectives (rows with no phase prefix), the triggers and volumes (86 rows) |
| `bundle_f9ce1750` | `0xf9ce1750` | the lower citadel: three ambient squads (30 rows) |
| `bundle_63e75cfa` | `0x63e75cfa` | the strength: the ambient and ambush squads, the doors' locks and keys (242 rows) |
| `bundle_72133705` | `0x72133705` | the selection: the ambient, boss, thrall, anchor, Oryx and ambush squads (190 rows) |
| `bundle_f3b33635` | `0xf3b33635` | the launch tubes: the D, E and F ambushes (180 rows) |

The regions `lowercitadel` 40, `selection` 80, `strength` 88 and `launchtubes` 24 each equal the region hash of that slice set.

## Phases and objectives

Order is the export's (type-60 rows are never on the wire); the objective order is `capture`. The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `goto_selection_phase` | `lowercitadel` (40, the start) | goto selection | `bundle_f9ce1750`, `bundle_63e75cfa` | ready; the ambient squads; the selection trigger (bound to the `selection` location) |
| 2 | `selection_entrance_phase` | `selection` (80) | goto selection again | `bundle_72133705` | the selection's ambient squads; the destination trigger |
| 3 | `selection_boss_phase` | `selection` (80) | kill the boss, gather the shard | `bundle_72133705` | the boss fight, done once the boss squad is dead (ours); a wait (open value) |
| 4 | `selection_crystal_phase` | `selection` (80) | the dummy objective | none | set incoming, active, a wait (open value), complete |
| 5 | `selection_escape_phase` | `selection` (80, then 88) | escape | `bundle_72133705` | the ambush; the strength trigger; two triggers declared |
| 6 | `strength_escape_a_phase` | `strength` (88) | pick up the key | `bundle_63e75cfa` | the three ambush groups; the quarantine trigger |
| 7 | `strength_escape_b_phase` | `strength` (88) | escape (again) | none | the destination trigger |
| 8 | `goto_launchtubes_phase` | `strength` (88, then 24) | none | none | the launch tubes trigger (bound to the `launchtubes` location) |
| 9 | `launchtubes_escape_a_phase` | `launchtubes` (24) | none | `bundle_f3b33635` | the D ambush's first steps; the destination trigger |
| 10 | `launchtubes_escape_b_phase` | `launchtubes` (24) | none | `bundle_f3b33635` | the D ambush's last items and the E ambush; the destination trigger |
| 11 | `moonbay_phase` | `launchtubes` (24) | finishes the escape | `bundle_f3b33635` | the F ambush; `set_activity_complete()` after a short wait (open value), the lifetime's `end_game(30)`; the moon bay location and trigger declared |

Regions: a phase's region is the slice its first objective is served in in that run; the phases without an objective take the slice around them, and the last three take `launchtubes`, where that run ends (the moon bay phase's own location is slice set 56, which it does not visit).

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`selection_entrance_phase` begins at 23 s, `selection_boss_phase` 46, `selection_crystal_phase` 81, `selection_escape_phase` 92, `strength_escape_a_phase` 115, `strength_escape_b_phase` 138, `goto_launchtubes_phase` 161, `launchtubes_escape_a_phase` 182, `launchtubes_escape_b_phase` 306, `moonbay_phase` 447, `activity_complete` at 472 s with 21 assists (the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (152 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 10 s (twice): what completes the shard and the dummy objective. Nothing in the rows or in one run of the live capture (Xbox 360, build 51539) says. Open value, placeholder of ours.
- 3 s: the wait before the activity completes. Open value, ours.
- Which squads each objective counts, that the ambush steps are sequential and which phase holds which objective are ours or inferred.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: the secret branch (the explore-ketch and clear-ketch objectives, the secret door trigger and volume, activity 239); what completes the shard, the dummy objective and the escape; the moon bay trigger; the conditions of every trigger; the cinematics.
A section that waits on an in-game trigger whose condition is inferred from its row name would stall the mission in game if that trigger never fires (open). Everything the scripts do about them is ours and labelled so above.

## Not written

- The music row and the objectives' own incoming and completion lines beyond waiting on them.
- The secret door device (the strength and launch-tubes doors are ordered, as are the first to fourth doors and their locks; the boss door is left open, ours; the device rows need D1_AH_SCRIPTS_DEVICE_ROWS=1), the nav points and the quarantine, third-door, approaching-surface, approaching-arena, secret-door and trans-to-selection volumes (no phase prefix) and the secret door trigger.
- The lower citadel's AI objective and volumes; the strength bundle's other ambient squads, keys, receptacles and monitor; the selection's crystal and blight objects, spawners, performances and triggers; the launch tubes' F suppressor, E suppressors, E and F triggers.
- The secret-path bundles and the two unused bundles.
- The squad groups and firing areas (the rows list no children).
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

Ours: phases 1, 2, 5, 6 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. No timer, and no earlier fight or console wait is touched. Only waits in the phase scripts are covered, not those inside the encounter files. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 445 are ordered by a script and 593 are left out.

- start of `strength_escape_b_phase`: `secret_door_device`
- start of `goto_selection_phase`: `o_door_dummy`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_deja_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_deja: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

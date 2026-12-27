<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# quest_apollo: the project's own Tenebrous Tunnels script (build 56578)

BullShcript source for the quest Tenebrous Tunnels (world `quest_apollo`; activity 225). It is **ours**: written for this
project from the rows of the content export. It is not Bungie's script: the repo holds no script for this world.
The activity host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=quest_apollo=<this folder>`. It is
written the way the strikes were (#506, `tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #530); the generator is
`tools/script-host/tools/story-gen` (`apollo.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch14.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## What the capture backs

There is one live capture of this world (Xbox 360, build 51539, batch 2026-11b); it backs only the world's identity and its start slice (slice set 8: `ps4/fixtures/56578/worlds/activities.tsv`, `start=8`, source `capture`). No objective timeline was taken from it (Xbox 360 layouts do not decode with the 56578 schema, and none was tried): the order of the phases and objectives, the squad assignments and every wait below are inferred from the row names, the bundle structure and the slice sets, and the way to confirm them is a lab run.

The world has 29 slice sets, each a region of its own; the five the phases use are `transit` (192, the capture's start slice), `lobby` (96), `subway` (176), `catacombs` (32) and `uppergarden` (200). The world table already starts the activity in slice set 192.

Joining it: the join rule was not read for this folder.

## Layout

| Path | What it is |
|---|---|
| `es/quest_apollo/quest_apollo.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/quest_apollo/quest_apollo/quest_apollo_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/quest_apollo/quest_apollo/bundle_*.es` | one file per encounter bundle (five), named for its group id (no name found for any) |
| `es/quest_apollo/*.esu` | small classes for rows that come in groups (the warp gate class and the objective classes) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **inferred** = a reading of ours from the row names, the bundle structure and the slice sets the bundles are served in, with the way to confirm it (a lab run);
**ours** = an arrangement we chose; **open value** = a number that no row or source gives, a placeholder of ours (each is marked `# open value: ours` in the script).
The start slice is labelled capture (the world table's, from the live capture); nothing else is.

**The phases** are the seven type-60 rows (`transit_phase`, `lobby_a_phase`, `lobby_b_phase`, `subway_phase`, `catacombs_phase`, `uppergarden_phase`, `uppergarden_scan_phase`); the order is ours, read from the names and the story's geography (the export lists them in no order). The four objectives' rows carry no phase prefix, so which phase announces which is ours: `track_taken_objective` in transit, `chase_shade_objective` in the catacombs, `kill_taken_objective` in the upper garden and `scan_gate_objective` in the scan.

**The squads** are the five encounter bundles' (one per region, each served in its own slice set only): `0x4e9dfa65` (transit: three squads), `0xc9515940` (lobby: two encounters), `0xd2857cbb` (subway: ten squads), `0x19c643d9` (catacombs: the Shade and twelve chase squads) and `0xfa1c069f` (upper garden: the Shade, the boss, turrets, three waves and the warp gate's squad). The groups and their order are ours. Where a phase has a trigger, the wait is the trigger OR the phase's squads dead (ours), so no goto wait stalls on a trigger that never fires; the scan has no trigger or other evidence and is held for 10 s (open value, ours).

The squad and object rows the scripts place are rows of the 56578 export, in bundles served in the world's own slice sets; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`quest_apollo`: the FNV-1 of that name is the bundle's group id); no name was found for the five encounter bundles, so each is a file named for its group id. The regions are named for the phase rows and equal the region hashes of their slice sets.

| Bundle | Group id | What it holds |
|---|---|---|
| `quest_apollo` | `0x1364ecdd` | the phase rows (type 60), the four objectives, the phase triggers and volumes, nav points and dialogue sequences (50 rows) |
| `bundle_4e9dfa65` | `0x4e9dfa65` | slice set 192: transit, 3 squads (14 rows) |
| `bundle_c9515940` | `0xc9515940` | slice set 96: lobby, 15 squads, a polyp, two triggers (75 rows) |
| `bundle_d2857cbb` | `0xd2857cbb` | slice set 176: subway, 10 squads, a trigger (112 rows) |
| `bundle_19c643d9` | `0x19c643d9` | slice set 32: catacombs, the Shade and 12 squads, six triggers (84 rows) |
| `bundle_fa1c069f` | `0xfa1c069f` | slice set 200: upper garden, the Shade, the boss, turrets, three waves, the warp gate (91 rows) |

The regions `transit` (192), `lobby` (96), `subway` (176), `catacombs` (32) and `uppergarden` (200) equal the region hashes of those slice sets.

## Phases and objectives

Order is inferred (above): the phase names and the regions' geography. The objectives of a phase are listed in the order of the phase files.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `transit_phase` | `transit` (192, the start) | `track_taken_objective` | `bundle_4e9dfa65` | ready; the forward squads, then the rear squad; the trigger `lobby_trigger` or the squads dead |
| 2 | `lobby_a_phase` | `lobby` (96) | none | `bundle_c9515940` | the first encounter; `end_trigger` (bound to `end_volume`) or the squads dead |
| 3 | `lobby_b_phase` | `lobby` | none | `bundle_c9515940` | the second encounter; `subway_trigger` or the squads dead |
| 4 | `subway_phase` | `subway` (176) | none | `bundle_d2857cbb` | the lead thrall, primary and anchor, thrall squads; the two catacombs triggers or the squads dead |
| 5 | `catacombs_phase` | `catacombs` (32) | `chase_shade_objective` | `bundle_19c643d9` | the Shade and five chase groups, each after the one before is dead (ours) |
| 6 | `uppergarden_phase` | `uppergarden` (200) | `kill_taken_objective` | `bundle_fa1c069f` | the Shade and turrets, three waves, the boss |
| 7 | `uppergarden_scan_phase` | `uppergarden` | `scan_gate_objective` | `bundle_fa1c069f` | the warp gate's squad; a 10 s hold and a 3 s wait (open values, ours); `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: the world has 29 slice sets; the phases use five of them.

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`lobby_a_phase` begins at 23 s, `lobby_b_phase` 44, `subway_phase` 64, `catacombs_phase` 85, `uppergarden_phase` 193, `uppergarden_scan_phase` 279, `activity_complete` at about 294 s with 20 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s and logs no phase message). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (84 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 10 s: the hold of the scan objective, whose end the rows do not give. Open value, ours.
- 3 s: the pause before the end. Open value, ours.
- The order and grouping of the squads, which objective belongs to which phase and what each trigger does are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives (there is no capture), failure and retry, checkpoints and rewards are in the rows only as names.
Open: everything about the order and the groups (the way to confirm it is a lab run); what completes the gate scan; the conditions of every trigger.
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger or a monitor whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

- The dialogue sequences and the music, the objectives' own incoming and completion lines beyond waiting on them, the nav points, the ghost link of the scan.
- The lobby's polyp, the Taken effect objects, the AI objectives, the squad groups and utility prefabs, the Shade's teleport points and trigger, the chase and thrall triggers, the kill volumes and the background blights.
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

Ours: in phases 1, 2, 3, 4, 5 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `quest_apollo_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `quest_apollo: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

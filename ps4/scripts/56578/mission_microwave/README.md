<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_microwave: the project's own Fear's Embrace script (build 56578)

BullShcript source for the quest Fear's Embrace (world `mission_microwave`; activities 250, 251 and 252, which share the world). It is **ours**: written for this
project from the rows of the content export. It is not Bungie's script: the repo holds no script for this world.
The activity host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_microwave=<this folder>`. It is
written the way the strikes were (#506, `tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #530); the generator is
`tools/script-host/tools/story-gen` (`microwave.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch11.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## What the live capture backs, and what it does not

Two runs of the live capture (build 51539) of this world exist. An earlier batch read its first slice as region 8 (slice set 8, `base`); a native run (755 s, the activity completes at about 696 s) is in slice set 0 (`airfield`) at about 19 s, reaches slice set 8 at about 225 s and crosses the triggers in this order: `encounter_a_trigger` (about 55 s), `encounter_b_trigger` (about 154 s), `base_trigger` (about 226 s, on entering slice set 8), `encounter_c_trigger` (about 228 s), `arena_trigger` (about 337 s), `lure_trigger` (about 434 s); encounter d's squads are placed at about 227 s, right after `base_trigger`, and encounter c's after its trigger. The first slice's key list matches this world's phase bundle 36 of 36.

**No objective timeline was extracted from it.** The order of the phases and objectives, the squad assignments and every wait below are inferred from the row names (the way #530
did for King of the Mountain, The Plaguelands and The Iron Tomb), and the way to confirm them is a lab run. The capture backs the world's identity and its start slice, nothing else.

**The start slice is slice set 0, as the native run starts:** the world table (`ps4/fixtures/56578/worlds/activities.tsv`, and `ps4/fixtures/56578/scripts/activities.txt`, activities 250 to 252: `start=0`) and the script (`@start_slice("airfield", "airfield_phase")`) start the party in slice set 0 (`airfield`), which serves the bundle with the airfield encounters and `encounter_a_trigger`. The table said slice set 8 (`base`) before: an earlier capture batch had been read that way. A client started in slice set 8 never crosses `encounter_a_trigger`, so the first phase held there.

## Layout

| Path | What it is |
|---|---|
| `es/mission_microwave/mission_microwave.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_microwave/mission_microwave/mission_microwave_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_microwave/mission_microwave/bundle_*.es` | one file per encounter bundle (two), named for its group id (no name found for any) |
| `es/mission_microwave/*.esu` | small classes for rows that come in groups (the objective class and the polyp class) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = the live capture (Xbox 360, build 51539) of this same world, for the world's identity and start slice only;
**inferred** = a reading of ours from the row names, the bundle structure and the slice sets the bundles are served in, with the way to confirm it (a lab run); **ours** = an arrangement we chose;
**open value** = a number that no row or source gives, a placeholder of ours (each is marked `# open value: ours` in the script).

**The start slice is slice set 0** in the native run, the table and this script (see above).

**The phases** are the three type-60 rows (`airfield_phase`, `base_entrance_phase`, `base_boss_phase`); the order is inferred from their names (airfield, then the base entrance, then the base boss). **The objectives** (`track_shade_objective`, `kill_taken_objective`, `kill_shade_objective`) are rows of the phase bundle that carry no phase prefix, so they belong to no phase by name: which phase announces which is ours (inferred from the names: tracking the shade first, killing the Taken at the base, killing the shade at the end).

**The squads** are the two encounter bundles': `0xd46e0aaa` (served in slice set 0 only: encounters a and b and the Taken effect object) is played in the airfield phase, `0x6bb0c6e1` (served in slice set 8 only: encounters c and d, the polyps, the boss, the mines, vents, darkness pools and shade spawner) in the base phases. Which squad belongs to which step, and the order inside an encounter, are ours (inferred from the names).

**The three door devices are ordered as one run of the live capture orders them** (the transition door comes early, so it is never in the way: inferred). Closing orders on anything that blocks the way are not written, so that nobody is shut out. They are device rows (type 22), sent only with `D1_AH_SCRIPTS_DEVICE_ROWS=1`.

The squad and object rows the scripts place are rows of the 56578 export, in bundles served in the world's own slice sets; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`mission_microwave`: the FNV-1 of that name is the bundle's group id); no name was found for the two encounter bundles, so each is a file named for its group id.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_microwave` | `0x0eaa3407` | the phase rows (type 60), the three objectives, triggers, doors and sequences (36 rows) |
| `bundle_d46e0aaa` | `0xd46e0aaa` | slice set 0: encounters a and b (nine squads), the Taken effect object, triggers, firing areas (55 rows) |
| `bundle_6bb0c6e1` | `0x6bb0c6e1` | slice set 8: encounters c and d, the boss and its waves, the polyps, mines, vents, firing areas (196 rows) |

The regions `airfield` (slice set 0), `base` (8) and `impactsite` (16) each equal the region hash of that slice set; slice set 24's name was not found and no phase is placed there.

## Phases and objectives

Order is inferred (above): the phase names. The objectives of a phase are listed in the order of the phase files.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `airfield_phase` | `airfield` (0, the start) | `track_shade_objective` | `bundle_d46e0aaa` | ready; encounters a then b; the phase's trigger bound to its location `base` (inferred) |
| 2 | `base_entrance_phase` | `base` (8) | `kill_taken_objective` | `bundle_6bb0c6e1` | the arena trigger (inferred); encounter d as the phase begins, then encounter c and its polyps at its own trigger; the arena trigger; done once both are dead (ours; the order of d and c, d placed as the phase begins and c when the client reports encounter_c_trigger, is from one live capture (51539)) |
| 3 | `base_boss_phase` | `base` (8) | `kill_shade_objective` | `bundle_6bb0c6e1` | the lure object and trigger (inferred); the boss, its minions and the three waves (ours); `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice set whose bundle holds its squads (inferred): the airfield's encounters are served in slice set 0 and the base's in slice set 8.

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`base_entrance_phase` begins at 170 s, `base_boss_phase` 318, `activity_complete` at about 421 s with 20 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (103 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice (and that the capture's start slice is one of the world's), that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance, including the elements of an array of class instances), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- Which phase announces which objective, the order of the encounters and the grouping of the squads are ours.
- 15 s: the incoming and completion lines of each objective. Open value, ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives (the capture gives no timeline), failure and retry, checkpoints and rewards are in neither the rows nor the capture as it is used here.
Open: everything about the order and the slices (the way to confirm it is a lab run); what the three objectives count; the conditions of every trigger; what the door devices gate; the start slice (see above).
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger or a monitor whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

- The dialogue and music sequences, the objectives' own incoming and completion lines beyond waiting on them.
- The track-shade navigation point and volume, the dialogue volumes and the quarantine, lure and dummy volumes beyond the lure trigger.
- The firing areas and influencer sets, the squad groups (the rows list no children), the psion utility rows and the boss's teleport points, performance, floor toggles, hop-on and filter.
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch11.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_microwave_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_microwave: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

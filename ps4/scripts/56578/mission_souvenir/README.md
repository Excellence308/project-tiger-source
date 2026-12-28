<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_souvenir: the project's own Last Rites script (build 56578)

BullShcript source for the story mission Last Rites (world `mission_souvenir`; activity 268 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_souvenir=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`souvenir.mjs`).

The opening (the abyss phase, up to the hand-over into the lens) was seen in the lab once on 23 December 2026 (run abyss268d, driven by our own test tools); it needs the activity host's device rows (D1_AH_SCRIPTS_DEVICE_ROWS=1). Everything after it is offline results only.
The replay below is a unit test (`tools/script-host/test/story_batch8.test.mjs`) on the content export, with no emulator, no
client and no player.

## Layout

| Path | What it is |
|---|---|
| `es/mission_souvenir/mission_souvenir.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_souvenir/mission_souvenir/mission_souvenir_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_souvenir/mission_souvenir/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for any) |
| `es/mission_souvenir/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the objective class for rows with no phase prefix, the carry prefab, the blight, the Taken effect and the checkpoint) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 0** (`abyss`), which matches the fixture. In that run the client reports slice 0 first (the first objective goes active there and a slice-0-only group, `0x23064a8e` with `eris_squad`, is served) and then 32.

**The slice sequence is `capture`:** slice 0, then 32 (`lens` is slice set 32, `abyss` 0; the region name of slice set 16 was not found). The objective order in that run is `capture`: the go-to-the-lens objective (shown active); the get-the-key and summon-the-bridge objectives (each announced, never shown active: scripted as reached, labelled so); the go-to-the-funeral objective; the coffin ghost link objective; the survive-the-Taken objective of the bomb phase (announced only: scripted as reached, labelled so); then the activity completes. Never activated in that run: the hellmouth Eris, go-to-the-abyss, abyss maze, abyss Eris and plant-bomb objectives; they are not scripted (open).

**The phase order is `capture`:** the type-60 rows are the bridge, hallway, funeral, bomb and outro phases and the abyss phase. The bridge, funeral and bomb phases follow the objectives; the hallway phase's boundary with the bridge phase is **inferred** (the go-to-the-funeral objective is its only row group), and the outro phase's place (completion, the teleport objects) is read from the capture's last object changes. The abyss phase (`abyss_phase`) comes first: that it is the phase of the slice 0 part, and that its exit trigger ends it, is **inferred** (the phase row is never on the wire).

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The sentry group's ten squads (the six patrols, the three door patrols and the wizard, together) on the entry to 32; the funeral's wizard, catwalk, tower and pit patrols; the bomb's Taken squads in steps and the ultra ogre and centurion. The oryx, knight, worshipper, bouncer and failure squads and the anchors never change in that run and are not placed.

**The abyss phase's devices are `capture`:** the bridge and door devices are created at position 0; the door goes to 1 about 30 s later and the bridge about 16 s after the door, in one run. That both are plain waits is inferred. The sixteen checkpoint triggers are armed (ours). The move to the lens is the activity host's, as in the capture (`D1_AH_SCRIPTS_HOST_MOVES`).

**The five story objectives' rows (all but the bomb phase's) carry no phase prefix** (`goto_lens_objective._player_objective`): they belong to no phase by name. The script declares each in a phase file and the host binds a phase member under the phase's name and then bare; the placement is ours.

**The objects** one run of the live capture shows served are placed where the phase's name suggests (ours): the carry prefab (`carry_hive`) in the bridge phase, the sarcophagus and the four deathsinger chants in the funeral phase, the Taken effect object, the five blights and the ring controller in the bomb phase, the four teleport points in the outro. The two hop-ons (tomb activated, teleport) are not written (no verb).

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; no name was found for the four encounter bundles, so each is a file named for its group id. The slice set 16 bundle (`0x8962f2a4`) and the dialogue and music bundle (`0x2879c98c`) are not written.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_souvenir` | `0x6828d1a7` | the phase rows (type 60), their objectives, the carry prefab and the sarcophagus (78 rows) |
| `bundle_23064a8e` | `0x23064a8e` | the abyss: the bridge and door devices, the sixteen checkpoints, Eris, the kill volumes (80 rows) |
| `bundle_b6cb0732` | `0xb6cb0732` | the sentry group: the sentries, the patrols, the wizard, the bridge and door devices (51 rows) |
| `bundle_04c4619a` | `0x04c4619a` | the funeral and the bomb: the patrols, the Taken waves, the blights, the teleport points (189 rows) |
| `bundle_7cfedd66` | `0x7cfedd66` | the ring controller and the failure rows (8 rows) |

The regions `lens` (slice set 32) and `abyss` (slice set 0) each equal the region hash of that slice set; both are used by phases.

## Phases and objectives

Order is `capture` except the abyss phase's place, the hallway phase's boundary and the outro's place, which are inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `abyss_phase` | `abyss` (0, the start) | go to the lens (stays active) | `bundle_23064a8e` | ready; 30 s, the door opens; 16 s, the bridge rises; the checkpoints (ours); the exit trigger |
| 2 | `lens_bridge_phase` | `lens` (32) | go to the lens, get the key, summon the bridge (the last two announced only) | `bundle_b6cb0732` | the sentry group's ten squads; the interior trigger; the carry prefab used; the bridge trigger; the end trigger |
| 3 | `lens_hallway_phase` | `lens` (32) | go to the funeral | none | the phase's end trigger |
| 4 | `lens_funeral_phase` | `lens` (32) | the coffin ghost link | `bundle_04c4619a` | the sarcophagus and chants; the funeral's squads (ours: done once they are dead) |
| 5 | `lens_bomb_phase` | `lens` (32) | survive the Taken (announced only) | `bundle_04c4619a`, `bundle_7cfedd66` | the Taken effect object, blights and ring controller; the Taken steps one at a time (ours) |
| 6 | `lens_outro_phase` | `lens` (32) | none | `bundle_04c4619a` | the four teleport points, a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: the abyss phase plays in `abyss` (0), the other five in `lens` (32).

## Offline replay against the content export (synthetic, the the offline replay's assist release (20 s, ours, a test value); script seconds)

`lens_bridge_phase` begins at 69 s, `lens_hallway_phase` 158, `lens_funeral_phase` 181, `lens_bomb_phase` 206, `lens_outro_phase` 331, `activity_complete` at about 335 s with 13 assists (the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (117 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts declare is placed (its rows change in the replay), and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the wait before the activity completes. Open value, ours.
- Which squads each objective counts, that the funeral and bomb squads are waited on in steps, and where each object is placed are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: what the original waits for before it opens the abyss door and raises the bridge, what Eris does there, what a checkpoint trigger changes; the five objectives that never activate (hellmouth Eris, go to the abyss, abyss maze, abyss Eris, plant bomb); what completes the coffin objective (the Crota ghost link is not written); the conditions of every trigger; the hop-ons; the cinematics.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The abyss phase's nav point; the five objectives that never activate.
- The dialogue and music sequences (`0x2879c98c`), the objectives' own incoming and completion lines beyond waiting on them.
- Of the abyss bundle: `eris_squad` (no script here places a standing squad that is not fought), the invisibility hop-on, the state machine, the player filter, the kill and Eris volumes and the checkpoints' nav points; the slice set 16 bundle (`0x8962f2a4`).
- The bridge phase's door and bridge devices and triggers and the bundle's bridge objective, the wizard performance and the patrol sequences.
- The funeral's Oryx and knight squads, the worshippers, the bouncer, the failure squads, the anchors, the performances, the battleship device, the tomb sequence and the two hop-ons; the ring controller's failure rows; the Crota ghost link and the teleport success monitor and volume.
- The squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch8.test.mjs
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
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- after `lens_summon_bridge_objective.finish()` in `lens_bridge_phase`: `bridge_device`
- start of `lens_hallway_phase`: `door_device`
- start of `lens_funeral_phase`: `battleship_device`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_souvenir_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_souvenir: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

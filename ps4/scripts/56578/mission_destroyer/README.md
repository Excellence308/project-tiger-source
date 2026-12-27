<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_destroyer: the project's own Summoner's Circle script (build 56578)

BullShcript source for the story mission Summoner's Circle (world `mission_destroyer`; activity 240 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_destroyer=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`destroyer.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch8.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_destroyer/mission_destroyer.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_destroyer/mission_destroyer/mission_destroyer_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_destroyer/mission_destroyer/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for either) |
| `es/mission_destroyer/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the objective class and its goto and area variants) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 8** (`breech`), which matches the fixture.

**The slice sequence is `capture`:** 8, 152, 0 (`breech` is slice set 8, `block` 0; 152 is passed through and has no phase of its own). The objective order in that run is `capture`: go to the block (the bubble objective: 8, 152 and then 0); collect the loot (0; its count goes up, which is not observable); go to the carry, get the key, place the key; kill the Kraken; then the activity completes. The block-volume objective (`goto_volume_block`) never activates in that run and is not scripted (open).

**The phase order is `capture`;** the outro phase (`phase_destroyer_outro`) is **inferred** last and completes the activity by our choice.

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The block's squads in the order that run shows them after slice 0 is entered (the summoners, mezzanine squads and shadows, the sentries and hounds, the Kraken, the swarm squads one after another, the Kraken's adds), split by us into three groups; the bubbling tar object changes during the Kraken fight. The 20 object rows the export holds in `0x50e92c05` are served on the entry to 0. The squads are placed one step at a time, each once the one before is dead (ours).

**The doors and the catacomb gate are ordered as one run of the live capture orders them** (when the bow door and the gate first open is inferred). Closing orders on anything that blocks the way are not written, so that nobody is shut out. They are device rows (type 22), sent only with `D1_AH_SCRIPTS_DEVICE_ROWS=1`.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; no name was found for the other bundles written, so each is a file named for its group id. The dialogue bundle (`0xeb839ccf`) and the other slices' bundles are not written.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_destroyer` | `0x8f0f5cdf` | the phase rows (type 60), their objectives, triggers and volumes (52 rows) |
| `bundle_b3cdc348` | `0xb3cdc348` | the block: the summoners, shadows, sentries, hounds, the Kraken, the swarms and adds (371 rows) |
| `bundle_50e92c05` | `0x50e92c05` | the dynamic and explosive objects (20 rows) |
| `bundle_4e8d6ed0` | `0x4e8d6ed0` | public content of slice 8; the landing zone device alone (724 rows) |
| `bundle_6c4aec54` | `0x6c4aec54` | the stern door device (6 rows) |
| `bundle_3fb99687` | `0x3fb99687` | the bow door (6 rows) |
| `bundle_92fe2532` | `0x92fe2532` | the catacomb gate device (8 rows) |

The regions `breech` 8 and `block` 0 each equal the region hash of that slice set.

## Phases and objectives

Order is `capture` except the outro phase, which is inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `goto_block_phase` | `breech` (8, the start) | go to the block (the bubble objective) | none | ready; the objective's trigger, bound to the phase's block location (ours) |
| 2 | `recon_core_phase` | `block` (0) | collect the loot | `bundle_b3cdc348`, `bundle_50e92c05` | the objects; the five recon steps one at a time (ours); a 10 s wait (open value, ours) |
| 3 | `contain_block_phase` | `block` (0) | go to the carry, get the key, place the key | `bundle_b3cdc348` | the hound and sentry steps; the carry volume; two 10 s waits (open values, ours) |
| 4 | `kraken_block_phase` | `block` (0) | kill the Kraken | `bundle_b3cdc348` | the bubbling tar; the Kraken, the swarms one at a time and the adds; done once the Kraken is dead (ours) |
| 5 | `phase_destroyer_outro` | `block` (0) | none (inferred) | none | a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the the offline replay's assist release (20 s, ours, a test value); script seconds)

`recon_core_phase` begins at 23 s, `contain_block_phase` 140, `kraken_block_phase` 187, `phase_destroyer_outro` 654, `activity_complete` at about 657 s with 34 assists (the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (89 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts declare is placed (its rows change in the replay), and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 10 s (three times): what completes the loot count, the key pick-up and the key placing. Nothing in the rows or the live capture says. Open value, placeholder of ours.
- 3 s: the wait before the activity completes. Open value, ours.
- That the squad steps are sequential, which objective each squad belongs to and that the Kraken's squad is what the kill objective counts are ours.
- The objects are placed with one line per element: in the offline host a loop over an array of its 20 object rows also took in same-named rows of other bundles.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: the block-volume objective; what completes the loot, key and key-placing objectives; what the bubbling tar does; the conditions of every trigger; the carry prefab; the cinematics.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The dialogue and music sequences, the objectives' own incoming and completion lines beyond waiting on them.
- The loot and squad rows of the recon phase, the block trigger, the nav points and the phase's point rows.
- The block's first two hounds, seventh and eighth hounds, fourth sentry, carry prefab and filter, stun and immune hop-ons and filters, monitors, triggers, sentry alert tasks, objectives and ultra ogre performance.
- The tower-door device (`0x92fe2532`).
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

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- start of `goto_block_phase`: `cabal_screen_a`, `cabal_screen_b`, `hive_console_a`, `hive_console_b`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_destroyer_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_destroyer: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

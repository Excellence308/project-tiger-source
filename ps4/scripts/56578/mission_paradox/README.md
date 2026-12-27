<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_paradox: the project's own Paradox script (build 56578)

BullShcript source for the story mission Paradox (world `mission_paradox`; activity 259 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_paradox=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`paradox.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch6.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_paradox/mission_paradox.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_paradox/mission_paradox/mission_paradox_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_paradox/mission_paradox/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for either) |
| `es/mission_paradox/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the objective class for rows with no phase prefix) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 224**, which matches the fixture. It is a slice whose region name was not found, so the script writes its region hash `0x4623E38F`. The world is shared by activity 259 and its secret variant, activity 260; this script is the 259 path.

**The slice sequence is `capture`:** one run of the live capture shows 224, 16, 128, 136 (`baby_ruins` is 16, `raid_bridge` 128, `raid_pit` 136). The objective order in that run is `capture`: open the vault, then explore the vault (224, the second until 128); destroy the Taken (128); kill the boss and scan the remains (136); then the activity completes. The phase triggers show the phase order: the baby ruins trigger on entering 16, the destination trigger, the bridge's gate trigger, the pit trigger on entering 136. The secret objective and the secret chest objective are reached only in the secret variant (slice 144) and are not scripted (open, with that evidence).

**Phases without an observable objective are inferred.** The chase (`pit_chase_phase`), boss (`pit_boss_phase`), scan (`pit_scan_phase`) and buffer phases are placed from the type-60 order and their names (the chase from the wave-4 chase trigger, the boss and scan from their objectives); the buffer phase has nothing observable and ends the activity by our choice. The two throne phases are the secret variant's and are not scripted.

**The five story objectives' rows carry no phase prefix** (`open_vault_objective._player_objective`, not `<phase>.open_vault_objective...`): they belong to no phase by name. The script declares each in a phase file (the vault objectives in the first phase, the others in the phase their names say) and the host binds a phase member under the phase's name and then bare; the placement is ours.

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The bridge's six steps in the order that run shows them, placed one step at a time; the pit's squads in the order that run shows them. The squads of the vault's and the baby ruins' bundles never change in that run and are not placed. The vault's bundle is written for its gate trigger alone: that it finishes the first objective is inferred from the row names (reaching the baby ruins finishes it too, and the vault's gate is opened then), and the scan listens for an interaction carrying the ghost link's row name (inferred, not seen; `D1_AH_SCRIPTS_INTERACTABLE` on).

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; no name was found for the three encounter bundles of the visited slices, so each is a file named for its group id. The secret variant's bundle (`0xed748528`, slice 144) and the bundles of the other slices are not used.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_paradox` | `0x36f21793` | the phase rows (type 60), their objectives, triggers and volumes, the dialogue rows (96 rows) |
| `bundle_795379bc` | `0x795379bc` | the vault: its gate trigger |
| `bundle_f93d2241` | `0xf93d2241` | the bridge: the three waves and the blight spawners (178 rows) |
| `bundle_f9440ab9` | `0xf9440ab9` | the pit: the boss, the four waves, the shield generators (129 rows) |

The regions `baby_ruins` 16, `raid_bridge` 128 and `raid_pit` 136 each equal the region hash of that slice set, and `0x4623E38F` is that of slice set 224 (a slice whose name was not found).

## Phases and objectives

Order is `capture` for the first four phases, inferred for the rest (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `goto_baby_ruins_phase` | `0x4623E38F` (224, the start) | open the vault, explore the vault | `bundle_795379bc` | ready; the gate trigger (inferred) or the baby ruins trigger; then the baby ruins trigger |
| 2 | `goto_bridge_phase` | `baby_ruins` (16) | none | none | the destination trigger |
| 3 | `bridge_phase` | `raid_bridge` (128) | destroy the Taken | `bundle_f93d2241` | the six wave steps one at a time (ours); the gate trigger |
| 4 | `goto_pit_phase` | `raid_bridge` (128) | none | none | the pit trigger |
| 5 | `pit_chase_phase` | `raid_pit` (136) | none (inferred) | `bundle_f9440ab9` | the waves 1 to 3 one at a time (ours); the chase trigger; wave 4 |
| 6 | `pit_boss_phase` | `raid_pit` (136) | kill the boss (inferred place) | `bundle_f9440ab9` | done once the boss squad is dead (ours) |
| 7 | `pit_scan_phase` | `raid_pit` (136) | scan the remains (inferred place) | none | an interaction with the ghost link (inferred), or 60 s (open value, ours) |
| 8 | `buffer_phase` | `raid_pit` (136) | none (inferred) | none | a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice the phase is entered in in that run.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`goto_bridge_phase` begins at 45 s, `bridge_phase` 66, `goto_pit_phase` 215, `pit_chase_phase` 237, `pit_boss_phase` 379, `pit_scan_phase` 382, `buffer_phase` 444, `activity_complete` at about 447 s with 18 assists (the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (77 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 60 s: how long the scan of the remains waits for the ghost link's interaction before it finishes anyway. Open value, placeholder of ours.
- 3 s: the wait before the activity completes. Open value, ours.
- That the bridge's waves and the pit's waves are sequential, which phase holds each wave, and that the boss squad is what the kill objective counts are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: whether the vault's gate trigger is what opens the vault; whether the client shows and reports the ghost link; the secret path (the secret objective, the secret chest objective, the two throne phases, slice 144); the pit floor trigger (no phase prefix); the conditions of every trigger; the cinematics; the buffer phase.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The dialogue and music sequences, the memory objects and sequences, the objectives' own incoming and completion lines beyond waiting on them.
- The secret objective and secret chest objective, the throne phases, the throne chest door, the pit floor trigger.
- The bridge's blight spawners and spawn points, the wall, blocker and blight objects, the monitor, the volumes and the AI objective (the vault's gate, the bridge door, the Taken area effect and the pit's door are ordered; the device rows need D1_AH_SCRIPTS_DEVICE_ROWS=1); the vault's squads and gate performance (`0x795379bc`) and the baby ruins' squad (`0xa83a643e`).
- The pit's wave 2 to 4 boss and spawn squads, the shield generators and detain applicator, the shield hop-ons and filter, the blight spawners, the boss performance, look trigger and teleport and chase points, the AI objective.
- The squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch6.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phases 1, 2, 3, 4 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phase 3 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_paradox_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_paradox: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

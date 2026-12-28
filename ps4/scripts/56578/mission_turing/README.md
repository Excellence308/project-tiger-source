<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_turing: the project's own The Promethean Code script (build 56578)

BullShcript source for the story mission The Promethean Code (world `mission_turing`; activity 277 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_turing=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way Shrine of Oryx and The Archive were (#515); the generator is `tools/script-host/tools/story-gen` (`promethean.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch2.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_turing/mission_turing.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_turing/mission_turing/mission_turing_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_turing/mission_turing/bundle_*.es` | one file per encounter bundle, named for its group id (no name found) |
| `es/mission_turing/*.esu` | small classes for rows that come in groups (the phase objective and its variants) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = the live capture (Xbox 360, build 51539) of this same world, one run
each: its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows and trigger firing are never on its wire); **ours** =
an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice set 88**, which matches the activity table's start. It is a public slice whose region name was not found, so the script writes its region hash `0xE9D33EDC`.

**The slice sequence is `capture`:** one run of the live capture shows 88, 144, 136, 40, 128 (`rasputin` is 136, `crypt` is 40, `mind_a` is 128; 88 and 144 have no name found). The phase and objective order in that run is `capture`: `goto_rasputin_vendor`, `goto_mind_a` (slice 128 is entered during it), `goto_checkpoint`, `goto_door_charge`, `clear_taken`, `goto_elevator`; then the activity completes. All six phase rows are played, in that order.

**Two objectives of the last phase are not scripted.** `goto_door` and `malice_objective` of `open_door_mind_a_phase` are NEVER seen in that run (open); the script announces `goto_elevator` and completes after it.

**The squads are the ones one run of the live capture serves.** The vendor and the repairing Fallen are served by the host with the bundle at slice 144's load (`capture`: first served 0.4 s after that load, never in slice 88); never placed: the capture never spawns them (they stay in their initial state) and the runtime has no place without spawn. The Rasputin hall's squads are placed when slice 136 is loaded (`capture`: first served 0.5 s after that load, during the first phase): the mid, stairs and back snipers, the mid and back anchors and the first thrall squad about 7 s after the load, then the second and third thrall squads after the gaps that run shows (26 s and 21 s). The three waits are open values of ours from one run, test targets and not constants, and the runtime places each squad at the moment the capture spawns it (ours). The front sniper is served and never spawned in that run, so it is not placed. Each is the bundle's own startup thread, which runs once the bundle is active (the client has loaded its slice). The crypt's centurion and psion, and the entry's upper and lower snipers, are placed by the phase as it goes (ours: the moment; the capture serves the crypt at the load of slice 40 and the entry at the load of slice 128); `clear_taken` is done once the entry's two snipers are dead (ours).

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`mission_turing`); the four encounters hold no name found (the candidates tried did not hit), so each script is a file named for its group id.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_turing` | `0xd60c346f` | the six phase rows (type 60), their objectives, triggers and volumes (64 rows) |
| `bundle_a21381dc` | `0xa21381dc` | the vendor and the repairing Fallen (10 rows; no name found) |
| `bundle_d6312be4` | `0xd6312be4` | Rasputin's hall: snipers, anchors, thralls (82 rows; no name found) |
| `bundle_8c776dc2` | `0x8c776dc2` | the crypt: the centurion and the psion (29 rows; no name found) |
| `bundle_5e50029c` | `0x5e50029c` | the mind: entry, hall, elevator, depths, malice squads (136 rows; no name found) |

The regions `rasputin` 136 and `mind_a` 128 each equal the region hash of that slice set, and `0xE9D33EDC` is that of slice set 88.

## Phases and objectives

Order is `capture`. The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `goto_rasputin_phase` | start slice (88) | goto the vendor | none | ready, then the goto (the vendor's squads are never placed) |
| 2 | `goto_mind_a_phase` | `mind_a` (128) | goto the mind | `bundle_8c776dc2`, `bundle_5e50029c` | the crypt's pair, the goto, then the entry snipers (the hall's squads are placed by their bundle when slice 136 is loaded) |
| 3 | `chase_echo_mind_a_phase` | `mind_a` (128) | goto the checkpoint | none | the goto |
| 4 | `chase_echo_checkpoint_mind_a_phase` | `mind_a` (128) | goto the door charge | none | the goto |
| 5 | `clear_taken_mind_a_phase` | `mind_a` (128) | clear the Taken | `bundle_5e50029c` | the elevator hall's four squads come and are done once dead (ours) |
| 6 | `open_door_mind_a_phase` | `mind_a` (128) | goto the elevator | none | the goto, a 3 s wait (ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: the first phase plays in the start slice (its goto is done around the entry to 136); the others in `mind_a` (128), the slice the mission ends in.

## Replay

Against the content export, with the lab assist (20 s) releasing the player-only waits: `goto_rasputin_phase` begins at 0 s, `goto_mind_a_phase` 24, `chase_echo_mind_a_phase` 47, `chase_echo_checkpoint_mind_a_phase` 69, `clear_taken_mind_a_phase` 98, `open_door_mind_a_phase` 121, `activity_complete` at about 147 s with 6 assists. Most of it is assist waits where a player would be the real wait.
The test also checks that every declared member (37 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the wait before the activity completes. Ours.
- Which squads each phase counts, and where and when each is placed, are ours (one run of the live capture serves them and says no more).

## Not observable (open)

Dialogue, music and cinematics, trigger conditions, what causes a transition, counters, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: the last phase's `goto_door` and `malice_objective` (never seen); what `clear_taken` counts; the echo and the checkpoint; the rest of the mind bundle.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue sequences (`cdm_tur_*`) and the objectives' own incoming and completion lines beyond waiting on them.
- The vendor's, the crypt's and the mind bundle's strike doors are ordered as device rows (D1_AH_SCRIPTS_DEVICE_ROWS=1); not written: the last phase's `goto_door` and `malice_objective`, its vault trigger, ghost links and door device; the clear-taken volume and every nav point.
- The rest of the four encounter bundles (the hall's back snipers, anchors and thralls, `elevator_vandal_squad`, the malice squads, the elevator device and the summon trigger) and the other slice bundles.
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

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_turing_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_turing: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

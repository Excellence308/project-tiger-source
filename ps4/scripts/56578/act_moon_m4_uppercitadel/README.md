<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_moon_m4_uppercitadel: the project's own The Sword of Crota script (build 56578)

BullShcript source for the story mission The Sword of Crota (world `act_moon_m4_uppercitadel`; activity 178 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, objective order and slice sequence taken from the live capture (Xbox 360, build 51539) of this same world. It is not
Bungie's script and nothing here is copied from one (the repo holds no script for this world). The activity
host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_moon_m4_uppercitadel=<this folder>`. It is written the way the strikes were (#506, `tools/script-host/tools/strike-gen`); the generator is `tools/script-host/tools/story-gen`.

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch1.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_moon_m4_uppercitadel/act_moon_m4_uppercitadel.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_moon_m4_uppercitadel/act_moon_m4_uppercitadel/act_moon_m4_uppercitadel_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_moon_m4_uppercitadel/act_moon_m4_uppercitadel/enc_*.es` | one file per encounter bundle, named for its bundle (squads, triggers, the encounter's flow) |
| `es/act_moon_m4_uppercitadel/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the interaction, the sword prefab) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = the live capture (Xbox 360, build 51539) of this same world, one run
: its values are test targets, not constants, and no timing is taken from it; **ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it;
**open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice set 8 (`accelerator`).** The activity table's `private_start` for this world is 24; one run of the live capture shows the party start in slice 8 and never shows 24. The fixture is not edited; the script starts in `accelerator` (the region hash of slice set 8 is the FNV-1 of that name).

**The slice sequence is `capture`:** one run of the live capture shows 8, 16, 96 (`accelerator`, `hellmouth`, `uppercitadel`). The objectives in that run are, in order: the Hellmouth goto (active in 8), the henge goto and the henge kill (16), the Upper Citadel goto (16, completed on entering 96), then trigger, clear and relic (96; the relic prefab's rows `pf_sword_relic.o_sword` and `.of_relic` change with the relic objective) and the darkness kill (96). Which phase an objective belongs to is read from the row-name prefixes. The encounter group `502ef696` (`sq_overlook_*`, `sq_chainroom_*`) changes on entering 96; the audio group `861cc3e2` holds the intro and climax sequences (not written).

**The last phase is inferred.** `phase_m4_uppercitadel_close` carries no objective row and the capture never shows it (no type-60 row is ever seen); it is placed last from its name. The first phase's order is the capture's.

**What the capture does not show is open:** what the henge kill waits on in the original (the capture serves no Hellmouth group: the kill is the Hellmouth bundle's two henge waves, placed and waited on by us, the second wave's major knight standing for the first Blade Prince, ours), what completes the relic objective (also a 10 s wait of ours), which objective the placed squads' fall completes (the overlook's and chain room's squads for clear, the waves for the darkness kill, ours), trigger conditions, counters, failure and retry, checkpoints and rewards.

**The Upper Citadel's first squads are `capture`** (one run): the overlook's two supports and the chain room's melee and support squads are placed, with their tasks of `obj_uppercitadel_m4`, at the moment the trigger objective is announced and before its volume is reached; the overlook's anchor 5 s later; the chain room's anchor when the party comes to `pt_chainroom_pool_approach`. `sq_overlook_support4` is never placed in that run and is not placed. Ours: the clear objective ends once all of these have fallen, and a party that never crosses the pool approach gets the anchor once the others are down.

Every other flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the export's bundle hashes (the phase bundle, the audio bundle and the one encounter matched; 3 of the world's 27 bundles have a name in all (the other encounter-sized bundles of the Moon's public slices were not matched by the names tried)):

| Bundle | Group id | What it holds |
|---|---|---|
| `act_moon_m4_uppercitadel` | `0xbd2ad5ae` | the six phase rows (type 60), their objectives, triggers and volumes (60 rows) |
| `enc_uppercitadel_m4` | `0x502ef696` | the Upper Citadel (slice set 96): the overlook and chain room squads, the sword prefab, gate locks, relic container (223 rows) |
| `seq_act_moon_m4_uppercitadel` | `0x861cc3e2` | dialogue and music sequences with their volumes (26 rows, not scripted) |

The phase bundle is the world's own name; the audio bundle is `seq_` plus the world's name (with or without its `act_` prefix); the encounters are `enc_<region>_<mission suffix>`. Each encounter bundle sits in the slice set of the region its name carries
(accelerator 8, hellmouth 16, uppercitadel 96), which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture` except the last phase, which is inferred (above). The objectives of a phase are listed in the order the capture shows them; which squads belong to which objective is ours.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_m4_hellmouth_goto` | `accelerator` (8) | goto the Hellmouth | none | ready, then the goto bound to the phase's location row (`hellmouth`) |
| 2 | `phase_m4_hellmouth` | `hellmouth` (16) | henge goto, henge kill | `enc_hellmouth_amb1` | the henge goto (volume), then the henge waves of `enc_hellmouth_amb1`, the kill done when both have fallen (the prince's wave is never carried on) |
| 3 | `phase_m4_uppercitadel_goto` | `uppercitadel` (96) | goto the Upper Citadel | none | the goto bound to the phase's location row (`uppercitadel`) |
| 4 | `phase_m4_uppercitadel` | `uppercitadel` (96) | trigger, clear, relic | `enc_uppercitadel_m4` | the overlook and chain room squads placed with the trigger objective, the trigger (volume), clear once they have fallen, the sword placed and a 10 s wait (open value) |
| 5 | `phase_m4_uppercitadel_darkness` | `uppercitadel` (96) | kill | `enc_uppercitadel_m4` | the chain room's four waves, behind no volume |
| 6 | `phase_m4_uppercitadel_close` | `uppercitadel` (96) | none | none | `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions: a phase's `@phase` region is the slice its name carries, `accelerator` for the first phase (the start, slice 8). A goto objective is active in the slice before its destination in the capture (the Upper Citadel goto in 16); the script does not model that.

## Replay

Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds): `phase_m4_hellmouth_goto` begins at 0 s, `phase_m4_hellmouth` 23, `phase_m4_uppercitadel_goto` 90, `phase_m4_uppercitadel` 113, `phase_m4_uppercitadel_darkness` 174, `phase_m4_uppercitadel_close` 261, `activity_complete` at about 264 s with 12 assists. Most of it is assist waits where a player would be the real wait.
The test also checks that every declared member (90 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the capture's order.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 10 s: how long the relic objective waits before it is done (`phase_m4_uppercitadel`): nothing in the rows or the capture says what completes it. Open value, placeholder of ours.
- Which squad is the first Blade Prince (the major knight of the second henge wave) and the order of the two henge waves: ours.
- The order of the four chain room waves is ours (the rows list none).
- The chain room squads placed with the trigger objective count towards the 60 s never-reported carry-on from the clear objective's announcement, not from their placement (ours).

## Not observable (open)

Dialogue and music sequences, any in-mission cinematic, what `phase_m4_uppercitadel_close` does do, completion conditions (counts, kills, interactions), squad spawn triggers and positions, checkpoints and rewards are not in the rows or the capture.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue and music sequences (the audio bundle's `seq_d_*` and `seq_m_*` rows) and the phase objectives' own incoming and completion lines beyond waiting on them.
- The doors and gate locks (objects), the relic container (`om_relic_container`, `tv_up_relic_container`), the sword prefab's shatter hop-on (`pf_sword_relic.ho_shatter_artifact`) and what picking the sword up does, the chain room wizard's spawn performance, the object filter `of_relic` of the encounter.
- The squad groups (the rows list no children), the kill volumes and the `sp_shared_uppercitadel_simple` prefab, the nav points and action points of the phases, the phase-side squad of the darkness kill (row type 61), the overlook exit volume (`pt_overlook_exit`), the henge volume (`tv_hive_henge_near_m4`) and the chain room volume of the phase (`tv_up_chainroom_whole`).
- The Moon's public bundles of slices 8 and 16, which hold public events (the henge's among them, by row names); nothing ties them to a phase here.
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch1.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its five siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`. The sibling missions are `act_moon_m6_reactor` (Shrine of Oryx), `act_venus_m05_vault` (The Archive) and the other three of this batch.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phase 1 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phase 2 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_moon_m4_uppercitadel_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_moon_m4_uppercitadel: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

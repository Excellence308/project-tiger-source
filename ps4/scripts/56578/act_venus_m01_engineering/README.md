<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_venus_m01_engineering: the project's own A Stranger's Call script (build 56578)

BullShcript source for the story mission A Stranger's Call (world `act_venus_m01_engineering`; activity 184 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. The entrance and sensor behaviour also draws on the 56578 reference. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_venus_m01_engineering=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`venus_m01.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch4.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_venus_m01_engineering/act_venus_m01_engineering.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_venus_m01_engineering/act_venus_m01_engineering/act_venus_m01_engineering_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_venus_m01_engineering/act_venus_m01_engineering/bundle_529d4bdc.es` | entrance dialogue |
| `es/act_venus_m01_engineering/act_venus_m01_engineering/enc_entrance_m01.es` | the entrance encounter, named for its bundle |
| `es/act_venus_m01_engineering/act_venus_m01_engineering/bundle_22859cf8.es` | the sensors' encounter (no name found; the file is named for its group id) |
| `es/act_venus_m01_engineering/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the cutscene, the interaction and the per-placement squad wait) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 161** (the intro cinematic; `shattered_coast` is the region hash of 160 and 161), which matches the fixture.

**The slice sequence is `capture`:** one run of the live capture shows 161, 24, 160, 64, 65 (`shattered_coast`, a slice with no name found, `shattered_coast`, `entrance`, `entrance`; 65 is the outro). The objective order in that run is `capture`: the first sensor in 24; the second sensor in 160; the academy goto in 160 and 64; the Vex block, kill the Vex and resist the Vex in 64, the last two overlapping (resist turns on as kill winds down and they end together); then slice 65 and the activity completes.

**The first and last phases are inferred.** `phase_shattered_coast_intro` (the intro cinematic row, `pf_112_vnr`) is placed first because that run starts in the intro cinematic's slice, and `phase_engineering_outro` (the outro cinematic row, `pf_113_str`) last because it is the slice the run ends in. The type-60 order of the others is `capture`. The root-level trigger `pt_in_baby_shat` and its location `baby_shat` belong to no phase and are not written.

**The placement order comes from one capture.** The sequential gates are ours: the encounter's clearance rules are not in our data.
We assign the marchers and middle wave to conflux clearance and the last three waves to entrance clearance.
One observation (session ending 0041) showed `sq_cloud02` alive throughout the middle wait. Excluding every cloud is an open value, ours. All seven still spawn.
At each release the script names any earlier or current cloud still reported standing.

| Wait | Release | Placed without gating |
|---|---|---|
| Scan | Player uses `pf_vex_block` | `sq_dummies` |
| Ghost after use | `md_vn01_020_60` finishes, then `md_vn01_020_70` finishes alongside the first march | |
| March 1 | `sq_march01` | `sq_cloud01` |
| March 2 | `sq_march02` | |
| March 3 | `sq_march03` | |
| Middle | `sq_mid_snipers`, `sq_mid_goblins`, `sq_anchor`, `sq_center01` | `sq_cloud05`, `sq_cloud02` |
| Right | `sq_def_center01`, `sq_def_center02`, `sq_right_ledge_sniper` | `sq_cloud03`, `sq_right_ledge_cloud` |
| Left | `sq_left_ledge_sniper` | `sq_left_ledge_cloud` |
| Anchors | `sq_def_anchor01`, `sq_def_anchor02` | `sq_cloud04` |
| Entrance | Defence gates clear and at least one defence squad has fallen | |
| Closing | After entrance clearance, end Kill the Vex, pause 1 s, end Resist, pause 6 s (1 + 5), wait for `md_vn01_020_100` to finish | |

**Each listed fighter has its own wait.** Ours, open values. A positive client report removes the cap. The raw count must then hold at zero for 3 s to filter brief dips.
A positive reading resets the hold. Credited kills alone cannot override a positive count.
With no positive report (silence or zero only), carry that squad once at 60 s from its own placement to avoid waiting forever for a missing spawn.
The phase polls every script tick (10 Hz in the bridge). Hard wipes discard the phase and its counters. Re-placement starts a full allowance.
Requiring a confirmed defence fall is ours, to prevent an entirely silent defence from winning on time alone. Late reports still work.
The 15 s limits are ours. An incoming line ends or reaches its limit before activation. The completion line starts **after** completion and only delays clearing the display.

**Offline checks.** Run `node --test test/venus_m01_conflux.test.mjs` from the script host with the export.
The direct replays use no assist. For activity 184 on This PC and Our servers use the same generated world and enable `D1_SCRIPT_HOST_LOG=lua` for the check.
Look for `venus: waiting`, the per-squad reason, `still standing` for any live clouds, and `venus: released`. Verify both objectives overlap and the closing line precedes the outro.

The 56578 reference gives the scan lengths, interaction, dialogue order, hard wipes and overlapping objectives. Its encounter implementation is missing. See THIRD_PARTY.md.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; the entrance encounter matched a name (`enc_entrance_m01`); the other bundles of the world hold no name found. `29cbd99a` holds loot candy objects (not written) and `38ec3ea6` monitors and dig site squads only (not written).

| Bundle | Group id | What it holds |
|---|---|---|
| `act_venus_m01_engineering` | `0x7b7ae5f8` | the six phase rows (type 60), their objectives, triggers, volumes and the two cinematics (51 rows) |
| `bundle_22859cf8` | `0x22859cf8` | the sensors: the two terminals (`pf_sensor01`, `pf_sensor02`: an object and its filter each), the cage objects, the patrol beacons (105 rows) |
| `bundle_529d4bdc` | `0x529d4bdc` | entrance dialogue among 39 rows |
| `enc_entrance_m01` | `0x288128f1` | the entrance: the marchers, the clouds, the defensive waves, the Vex block (151 rows) |

The regions `shattered_coast` (160 and 161) and `entrance` (64 and 65) each equal the region hash of those slice sets (one hash for both), and `0x8E80D8BE` is that of slice set 24, which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture` except the first and last phases, which are inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_shattered_coast_intro` | `shattered_coast` (161, the start) | none | none | ready, then the intro cinematic until it is done (inferred first) |
| 2 | `phase_shattered_coast_sensors` | `0x8E80D8BE` (24) | sensor 1, sensor 2 | `bundle_22859cf8` | each terminal is armed as its objective is announced and the objective waits for a player to use it (the interact prompt; the activity-flag filter form, as the conflux), then the Ghost's scan wait, 54 s and 40 s (the 56578 reference timing; stand-in: that the scan follows the use and whether the player must stay are not observed), then the objective's completion line |
| 3 | `phase_entrance_goto` | `shattered_coast` (160) | enter the academy | none | the phase's trigger (`pt_entrance`) |
| 4 | `phase_entrance_vex_conflux` | `entrance` (64) | Vex block, Kill the Vex | `enc_entrance_m01` | Place the model and dummies with the scan. Use starts the two lines and the fight. Announce Kill the Vex after the second line and keep it active into defence. |
| 5 | `phase_entrance_resist_vex` | `entrance` (64) | Resist the Vex | `enc_entrance_m01` | Start the objective with the first defensive group. Finish both combat objectives after clearance, then play the closing dialogue. |
| 6 | `phase_engineering_outro` | `entrance` (65) | none (inferred) | none | the outro cinematic, a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run (the intro and outro: the slices of their cinematics).

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

With synthetic squad reports and assisted player actions, the intro starts at 0 s, the sensors at 21, the academy approach at 161, conflux at 184, defence at 228 and the outro at 254. The activity completes at about 277 s. Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (60 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
There is no boss gate in the entrance.
- Squad tasks, their triggers and the gaps between steps follow the 56578 reference notes (values and order only; the code and words are ours). The two 20 s waits on a trigger are the reference's; no other wait on a trigger, a health reading or a line is capped. Not seen in game yet.
- 54 s and 40 s: how long the Ghost's scan runs after a sensor terminal is used, the 56578 reference notes' timing (one reference). Stand-in: that the scan follows the use, and whether the player must stay for it, are not observed; each wait starts after the objective's incoming line has finished (up to 15 s), so completion is a little later than in the reference. An optional reminder line before the second sensor and a closing line are not rows of this bundle and are not written.
- The Vex block is done by a player using the conflux (the reference completes it on the block's interactable); the marching squads no longer end it. Ours: the interaction is the activity-flag filter form (an object, a filter and an interactable).
- 3 s: the wait before the activity completes. Open value, ours.
- Ours, inferred from names and the prompt without a model. Create `o_vex_block_network_a` when arming the block. The dummy placement and mapping of captured squads to waves are also ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
The original wave triggers and clearance rules, any requirement to stay near the sensors and the squads absent from the capture remain open.
Everything the scripts do about them is ours and labelled so above.

## Not written

- Music and dialogue beyond the three entrance lines and the objectives' own sequences.
- The sensors' own bundle beyond the two terminals (the cage objects, the patrol beacons and the rest), the phase's globals, the nav points and action points, the kill and resist volumes, `pt_in_baby_shat` and its location `baby_shat`.
- The door hack prefab, the minotaur, the tier 2 anchors, the squad members, the marchers' control point paths, the spawn volumes and action point, the candy objects and the dig-site bundle.
- The squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch4.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

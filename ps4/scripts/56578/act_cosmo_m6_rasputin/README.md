<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_cosmo_m6_rasputin: the project's own Siege of the Warmind script (build 56578)

BullShcript source for the story mission Siege of the Warmind (world `act_cosmo_m6_rasputin`; activity 209 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_cosmo_m6_rasputin=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way Shrine of Oryx and The Archive were (#515); the generator is `tools/script-host/tools/story-gen` (`siege.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch2.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_cosmo_m6_rasputin/act_cosmo_m6_rasputin.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_cosmo_m6_rasputin/act_cosmo_m6_rasputin/act_cosmo_m6_rasputin_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_cosmo_m6_rasputin/act_cosmo_m6_rasputin/*.es` | one file per encounter bundle (the two named ones by their name, the unnamed ones `bundle_<group id>.es`) |
| `es/act_cosmo_m6_rasputin/*.esu` | small classes for rows that come in groups (the phase objective and its variants) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = the live capture (Xbox 360, build 51539) of this same world, one run
each: its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows and trigger firing are never on its wire); **ours** =
an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice set 48**, which matches the activity table's start. It is a public slice whose region name was not found, so the script writes its region hash `0x6AA103C6`.

**The slice sequence is `capture`:** one run of the live capture shows 48, 88, 144, 136. The objective order in that run is `capture`: the vendor goto (`phase_rasputin_vendor_main`) is active from 48 and completes around the entry to 144; the intro's terminal goto (`phase_rasputin_intro`) is active in 144 and then 136; the boss kill (`phase_rasputin_boss`, sparse frames) is served in 136. The phase order vendor_main, intro, boss is `capture`.

**The fourth phase is inferred.** The bundle has a fourth phase row, `phase_rasputin_final` (a goto to the end, trigger `pt_end`), whose objective the capture NEVER shows: in that run the activity completes after the boss phase. The script keeps the phase last, announces no objective in it and completes the activity after a short wait (ours). Ending at the boss phase would be equally consistent with the capture; the final objective is listed open.

**The squads are the ones one run of the live capture serves.** The two hall troopers (`enc_rasputin_m6_hall`), the boss fight's squads (`enc_rasputin_m6`, order from one recording of the original: `sq_omnigul`, `sq_omnigul_watch`, the minion waves, the Ultra Ogre `sq_boss`) and, until slice 136 loads, the tank, the dropship tank, the Fallen road squad and the Hive road squad of the two road bundles. Where and when each is placed is ours.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; two encounters matched a name (`enc_<region>_m6`); the two road bundles and the others hold no name found, so their scripts are files named for their group id.

| Bundle | Group id | What it holds |
|---|---|---|
| `act_cosmo_m6_rasputin` | `0xa303830e` | the four phase rows (type 60), their objectives, triggers and volumes (37 rows) |
| `enc_rasputin_m6_hall` | `0x698062d6` | the hall: troopers, knights, thralls, the control room squads, the core door (75 rows) |
| `enc_rasputin_m6` | `0x60aa1f18` | the boss fight: Omnigul, the minion waves, the Ultra Ogre, the enforcers (451 rows) |
| `bundle_bc9a36c7` | `0xbc9a36c7` | the bunker door at the start of the way to the hall (4 rows; no name found) |
| `bundle_51f665ba` | `0x51f665ba` | the road's tank and dropship tank, ambient squads (85 rows; no name found) |
| `bundle_6071a5f0` | `0x6071a5f0` | the road's Fallen and Hive squads, the Hive sea squads (62 rows; no name found) |

The one region whose name was found, `rasputin`, is slice set 136 (the FNV-1 of the name equals the region hash of that set, which is the check that a match is not a hash coincidence); the hall and boss bundles are in it.

## Phases and objectives

Order is `capture` except the last phase, which is inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_rasputin_vendor_main` | start slice (48) | goto | road bundles | ready, then the goto to the vendor; the road squads are placed |
| 2 | `phase_rasputin_intro` | slice 144 | goto the terminal | `enc_rasputin_m6_hall` | the hall troopers are placed, then the terminal goto |
| 3 | `phase_rasputin_boss` | `rasputin` (136) | kill | `enc_rasputin_m6` | Omnigul appears, leaves and watches unhurt, two waves, the Ultra Ogre; done once he is dead |
| 4 | `phase_rasputin_final` | `rasputin` (136) | none (inferred) | none | a 3 s wait (ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: the first phase plays in the start slice (48), the intro in 144 (a public slice with no name found, written by its region hash `0xB909C7B2`), the boss and the last phase in `rasputin` (136). Slice 88 is passed through and has no phase of its own.

## Replay

Against the content export, with the lab assist (20 s) releasing the player-only waits: `phase_rasputin_vendor_main` begins at 0 s, `phase_rasputin_intro` 23, `phase_rasputin_boss` 46, `phase_rasputin_final` 170, `activity_complete` at about 174 s with 5 assists. Most of it is assist waits where a player would be the real wait.
The test also checks that every declared member (77 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the wait before the activity completes (`phase_rasputin_final`). Ours.
- Which of the hall and road squads must die, and where each is placed, are ours (one run of the live capture serves them and says no more).
- The boss fight: 0.5 of Omnigul's health or 12 s before she leaves, the pauses between the steps and the 180 s without any change in a wave (no loss, no new body) after which the next one comes anyway. Ours.

## Not observable (open)

Dialogue, music and cinematics, trigger conditions, what causes a transition, counters, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: the fourth phase's objective (`sp_objective_goto_terminal`, trigger `pt_end`), which one run of the live capture never shows; whether the enforcers of the boss bundle come.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue and music sequences (the audio bundle) and the objectives' own incoming and completion lines beyond waiting on them.
- The final phase's objective and trigger (`phase_rasputin_final.sp_objective_goto_terminal`, `pt_end`), the boss phase's volume and nav point (`tv_core`, `np_core`) and its location row's use beyond a declaration.
- The rest of the hall bundle (knights, thralls, control room squads, the core door and its monitor, the hall triggers), the boss bundle's squads the recording does not place (among them the enforcers), its spawn objects and vestige prefab, and the road bundles' ambient content.
- The other slice bundles (patrols, chests, thorium, events, ambient squads of the world).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch2.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## A party already past the spot (ours)

Ours: phase 1 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. No timer, and no earlier fight or console wait is touched. Only waits in the phase scripts are covered, not those inside the encounter files. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- after `sp_objective_kill.finish()` in `phase_rasputin_boss`: `o_core_lights`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_cosmo_m6_rasputin_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_cosmo_m6_rasputin: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

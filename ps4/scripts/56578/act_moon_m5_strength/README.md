<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_moon_m5_strength: the project's own Chamber of Night script (build 56578)

BullShcript source for the story mission Chamber of Night (world `act_moon_m5_strength`; activity 180 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world; the restored sets were read for the values, order and timings named in the paragraph on the community source below, and nothing of their structure, wording or code is copied. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_moon_m5_strength=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`moon_m5.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch4.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_moon_m5_strength/act_moon_m5_strength.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_moon_m5_strength/act_moon_m5_strength/act_moon_m5_strength_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_moon_m5_strength/act_moon_m5_strength/*.es` | one file per encounter bundle (`enc_strength_m5.es` by its name, the three unnamed ones `bundle_<group id>.es`) |
| `es/act_moon_m5_strength/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the cutscene, the button and its placement, the kill objective, the ritual's anomaly) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 16** (`hellmouth`), which matches the fixture.

**The slice sequence is `capture`:** one run of the live capture shows 16, 48, 24, 25, 24, 88 (`hellmouth`, `moonbase`, `launchtubes` for 24 and 25, `strength`). The objective order in that run is `capture`: the Hellmouth interaction in 16; the launch tubes goto in 16, 48 and 24; the cinematic trigger in 24; the Strength goto in 24; the ritual trigger, then the kill, with the jammer appearing while the kill is still counting (the two overlap), then the button, in 88; then the activity completes.

**The cinematic phase is inferred:** slice 25 is the cinematic; the phase row `phase_cinematic` (the door device and the cinematic, no objective) is placed there, between the launch tubes and the Strength goto. The type-60 order phase_2_hellmouth, phase_goto_launchtubes, phase_3_launchtubes, phase_goto_strength, phase_strength_start, phase_4_strength, phase_strength_complete is `capture`.

**The squads of the approach are the ones one run of the live capture shows activate; which objective each belongs to is ours.** The launch tubes squads served in slice 24 during the Strength goto, in the order that run shows (the court, tube and end squads); the cave ledge and hall squads on the entry to 88 and the Strength thralls later. **The chamber follows one capture-timed run of the project's own** (Authored from one capture run: its structure and order are used where the live capture agrees, and every timing in it is an open value, marked so in the scripts): the phases and their regions as the live capture walks them (the goto to Strength stays in `launchtubes`, the party walks to 88), `@hard_wipe()` on the two chamber phases, the rush gate on its trigger, the three wizards, the anomaly, the kill objective bound to the wizards' import identifier, the waves with their gate moves, announce sequences and music masks, the jammer, the button bound to the identifier its binding row gives, the Ghost's lines and the music and the ending. The Lower Citadel and Wisdom bundles (`651ac41f`, `61b7ee6b`) are not served in that run and are not placed.

**One community source:** the approach's squads, tasks, delays, the cutter's flight and drop, and the thrall rushes (the 56578 script) follow the reference notes (credited in CREDITS.md; see THIRD_PARTY.md) as values, order and timings in our own words; the structure, the helper scripts and the wording are ours, and the ships of the four Moon worlds fly through one shared helper (`moon_ship.mjs`). Those timings come from one retail capture. The chamber, the Ghost's lines and the Hellmouth are not taken from it. The approach's waits on volumes are uncapped; the wait for the cutter to be gone keeps a 120 s safety net of ours. Every other flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; one encounter matched a name (`enc_strength_m5`); the launch tubes (`0x43f9e8c3`) and the ritual (`0xd53aaa20`) hold no name found, so each is a file named for its group id. `f385d0ca` holds the mission's sequences (37 rows) and is written as `bundle_f385d0ca.es`: the Ghost's lines and the music.

| Bundle | Group id | What it holds |
|---|---|---|
| `act_moon_m5_strength` | `0x916e81ae` | the eight phase rows (type 60), their objectives, triggers and volumes (75 rows) |
| `bundle_43f9e8c3` | `0x43f9e8c3` | the launch tubes: the court, hold-point, gate, tube and end squads (167 rows; no name found) |
| `enc_strength_m5` | `0x7da1d57e` | Strength: the cave, the annex, the thralls, the gate objects (74 rows) |
| `bundle_d53aaa20` | `0xd53aaa20` | the chamber: the dark ritual, the waves, the gates, the anomaly (114 rows; no name found) |
| `bundle_f385d0ca` | `0xf385d0ca` | the Ghost's lines and the music: 24 sequences, two locations, nine volumes (37 rows; no name found) |

The regions `hellmouth` 16, `launchtubes` 24 and 25 (one region hash for both) and `strength` 88 each equal the region hash of that slice set, which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture` except the cinematic phase, which is inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_2_hellmouth` | `hellmouth` (16, the start) | multiple interaction | `bundle_f385d0ca` | ready, a pause, the objective; done when the Ghost's last Hellmouth line has ended (capped), then a pause (open values) |
| 2 | `phase_goto_launchtubes` | `hellmouth` (16) | goto the launch tubes | none | the goto |
| 3 | `phase_3_launchtubes` | `launchtubes` (24) | cinematic trigger | `bundle_f385d0ca` | a pause, the trigger; the launch tubes lines stop |
| 4 | `phase_cinematic` | `launchtubes` (25) | none (inferred) | `bundle_43f9e8c3` | its gates open, a pause, the cinematic, until it is done |
| 5 | `phase_goto_strength` | `launchtubes` (24) | goto Strength | `bundle_43f9e8c3`, `bundle_f385d0ca` | ready after the cinematic, the Ghost's line, the eleven squads, then the goto |
| 6 | `phase_strength_start` | `strength` (88) | ritual trigger | `enc_strength_m5` | hard wipe; the two entry squads, then the trigger |
| 7 | `phase_4_strength` | `strength` (88) | kill, jammer | `bundle_d53aaa20`, `enc_strength_m5` | hard wipe; the wizards, the kill objective (three kills of the wizards' identifier), then the waves and the jammer until the last wave is dead |
| 8 | `phase_strength_complete` | `strength` (88) | button | `bundle_d53aaa20`, `bundle_f385d0ca` | the button, used once; the ending (line, music, shard, line, ascent music), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`phase_2_hellmouth` begins at 0 s, `phase_goto_launchtubes` 102, `phase_3_launchtubes` 126, `phase_cinematic` 152, `phase_goto_strength` 176, `phase_strength_start` 201, `phase_4_strength` 224, `phase_strength_complete` 437, `activity_complete` at about 494 s with 13 assists, and only because that replay sends one `squad_alive` report for the ogre once it is placed: the lab assist does not answer `was_reported_alive()`, so with the assist on and no real client reports the ogre's wait (a boss: no carry-on) holds for ever; `test/chamber_of_night.test.mjs` also plays it with no assist and only the messages the activity host sends (with `D1_SCRIPTS_KILLS_FROM_ALIVE` on it completes; with it off it stalls at the kill objective). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (121 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- Every pause marked `open value: from one capture run` (the Hellmouth lead, the launch tubes and cinematic pauses, the rush gate's pause, the waves' pauses, the music's pauses, the ending's pauses, the shard's steps) comes from one capture-timed run of the project's own, and is a test target, not a constant. Where the rows allow it the script waits on a sequence's `is_done()` (the Ghost's lines, whose durations are the export's) or on a squad's death and the number is only the pause after it.
- Which task of the chamber's AI objective each wave squad is given, and which squad is retasked when, is one capture-timed run's reading: the ten tasks are the export's, the choice is open. The generator checks that each is a task of the objective.
- The first objective waits on the Ghost's last Hellmouth line (a game condition, capped at 120 s, ours) and then a pause; no player condition is known for it. The capture-timed run clears it by the clock; this script does not copy that clock.
- The device positions the anomaly's objects take (0.5 when the first wizard falls, 1 when the shard is used) are extrapolated from another mission's reading of a device (the Breach), not read from these objects. The gates take 1 to open and 0 to shut.
- The route doors and gates of the approach and the launch tubes (`o_gate*`) go to device position 1 when the first phase that lists their encounter starts its objective (`open_doors`), each encounter's squads are pointed at its one AI objective (`set_objective`), with a task when one task of that objective is named for the squad (`set_task`, FNV-1 of the squad's name without `sq_`). Stand-ins, ours: what opens them and what gives them their task is not in the rows. `o_m3_doors` is left closed (unknown).
- The rush gate moves when its trigger fires; if that trigger is never reported it moves when the ritual starts (stand-in, ours).
- The kill objective counts the wizards' deaths; the activity host does not send kills, so it needs `D1_SCRIPTS_KILLS_FROM_ALIVE=1` in the sidecar (see `tools/script-host/README.md`: a derivation from enemy-status reports, not the client's kill report). The button needs `D1_AH_SCRIPTS_INTERACTABLE` on the activity host.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: what the Hellmouth interactions are and what completes that objective; what the door device does in the cinematic; every pause from the capture-timed run; the task of each wave squad; the squads that run does not show change.
Everything the scripts do about them is ours and labelled so above.

## Not written

- Dialogue lines no phase starts (`seq_d_o1_s03`, `s05`, `s06`, `s07`, `s09`, `seq_d_o2_s02`, `s04`, `s052`) and the nine volumes beside them; checkpoints.
- The Hellmouth interaction's four binding rows, the climax trigger group's volume and the hazard filter; the lasers, ghosts, orb, explosion and damage void objects of the chamber.
- The squads that run does not show change: in the launch tubes bundle the other court, hold-point, gate and end squads; in the Strength bundle the cave thrall, the annex ogre and the cutter; in the chamber bundle `sq_thrall`, `sq_thrall_intro`, `sq_thrall_exploders_a2` and `_b3` and `sq_minibosses_tier2`; the Lower Citadel and Wisdom bundles (not served in that run).
- The triggers and monitors of the approach and the launch tubes, the firing areas and the squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch4.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

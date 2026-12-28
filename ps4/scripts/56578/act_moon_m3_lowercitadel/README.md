<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_moon_m3_lowercitadel: the project's own The World's Grave script (build 56578)

BullShcript source for the story mission The World's Grave (world `act_moon_m3_lowercitadel`; activity 176 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world; the restored sets were read for the values, order and timings named in the paragraph on the community source below, and nothing of their structure, wording or code is copied. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_moon_m3_lowercitadel=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`moon_m3.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch4.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_moon_m3_lowercitadel/act_moon_m3_lowercitadel.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_moon_m3_lowercitadel/act_moon_m3_lowercitadel/act_moon_m3_lowercitadel_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_moon_m3_lowercitadel/act_moon_m3_lowercitadel/enc_*.es` | one file per encounter bundle, named for its bundle |
| `es/act_moon_m3_lowercitadel/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the Strength interaction) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 8** (`accelerator`), which matches the fixture. The activity table's private start (24) is never seen in that run.

**The slice sequence is `capture`:** one run of the live capture shows 8, 104, 40, 88 (`accelerator`, `wisdom`, `lowercitadel`, `strength`). The objective order in that run is `capture`: the Wisdom goto is served in 8 and 104 and again in 40; the ultra trigger and the loot in 40; the Strength goto in 40 and again in 88; the kill, the interaction and the defence in 88; then the activity completes. Phase membership comes from the row-name prefixes. The type-60 phase order phase_wisdom, phase_lowercitadel, phase_strength, phase_strength_b is `capture`.

**The last phase is inferred.** `phase_strength_complete` has no objective and no other row; it is placed after the defence.

**The squads are the ones one run of the live capture shows activate; which objective each belongs to is ours.** The bridge's thrall, then wizard, squads (slice 104); the Lower Citadel's eight steps in the order that run shows (the Wisdom drop's cutter with its pilot, the Strength transport, the Wisdom drop, the Strength drop, the arena with its minions, the Wisdom transport, the second arena minions, the second Strength wave; slice 40); and the Strength bundle's squads on the entry to 88 (the cave, guards, stairs, pushes and the first two exploders), with its four objects and `sq_m3_rear` during the interaction and the defence. Where and when each is placed, and what must die, is ours.

**One community source:** the Strength chamber's squads, tasks, delays and the scan's timeline (the 56578 script), and the Hall of Wisdom's and the Lower Citadel's squads, tasks, volumes and order (the older 41375 script, the only one of the two that has them) follow the reference notes (credited in CREDITS.md; see THIRD_PARTY.md) as values, order and timings in our own words; the structure, the helper scripts and the wording are ours, and the ships of the four Moon worlds fly through one shared helper (`moon_ship.mjs`). Those timings come from one retail capture. Where the reference has a wait on a volume or on a squad it is uncapped here too. Stand-ins (ours): the task of the strength cutter's Knights (the reference writes the name `deck`, which is not one of the bundle's nine tasks in the export, so they take the task the reference gives the strength side's waves and hall, `0xE60B0F71`), and the kill objective's end by the objective volume `pt_obj`. Every other flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; the three encounters matched a name (`enc_strength_m3`, and `enc_wisdom_amb1` and `enc_lowercitadel_amb1`, the ambient bundles of the two regions); the other bundles of the world hold no name found. `e2388efa` holds the mission's sequences (31 rows) and is not written.

| Bundle | Group id | What it holds |
|---|---|---|
| `act_moon_m3_lowercitadel` | `0x952f313e` | the five phase rows (type 60), their objectives, triggers and volumes (64 rows) |
| `enc_wisdom_amb1` | `0x61b7ee6b` | the Wisdom landing, hub, reactor and bridge squads (82 rows) |
| `enc_lowercitadel_amb1` | `0x651ac41f` | the Lower Citadel: the arena, the drops, the transports and waves (103 rows) |
| `enc_strength_m3` | `0x7da1d578` | Strength: the cave, the guards, the pushes, the exploders, the gate objects (141 rows) |

The regions `accelerator` 8, `lowercitadel` 40, `strength` 88 and `wisdom` 104 each equal the region hash of that slice set, which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture` except the last phase, which is inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_wisdom` | `accelerator` (8, the start) | goto the Lower Citadel | `enc_wisdom_amb1` | ready, the bridge squads, then the goto |
| 2 | `phase_lowercitadel` | `lowercitadel` (40) | ultra trigger, loot | `enc_lowercitadel_amb1` | the trigger, then the loot once the key is picked up, or 30 s after the arena is dead (stand-in, ours) |
| 3 | `phase_strength` | `lowercitadel` (40) | goto Strength, kill | `enc_strength_m3` | the goto, then the kill once the squads are dead or a player has reached the objective volume `pt_obj` (stand-in, ours); two music triggers declared |
| 4 | `phase_strength_b` | `strength` (88) | interact, defend | `enc_strength_m3` | the placement object, used once; then the defence, a timed scan that ends when the console's device position reaches 1 (the 56578 reference; only its 90 s length is ours), which completes the activity |
| 5 | `phase_strength_complete` | `strength` (88) | none (inferred) | none | nothing (the activity is completed by the defence phase, as in the 56578 reference); the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`phase_wisdom` begins at 0 s, `phase_lowercitadel` 23, `phase_strength` 69, `phase_strength_b` 115, `phase_strength_complete` 233, `activity_complete` at about 232 s with 8 assists. Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (65 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- The defence is the reference's timed scan: its steps, waves and gaps are the 56578 script's, the console reaches 1 about 77 s after the use and the objective ends when it does (the reference's own end condition, a device position); no squad is waited on.
- The route doors and gates (`o_door*`, `o_gate*`) go to device position 1 when the first phase that lists their encounter starts its objective (`open_doors`); those a recording of the original leaves at 0 are only made (`AT_REST` in `strike-gen/recorded_data.mjs`), and each encounter's squads are pointed at its one AI objective (`set_objective`), with a task when one task of that objective is named for the squad (`set_task`, FNV-1 of the squad's name without `sq_`). Stand-ins, ours: what opens a door and what gives a squad its objective is not in the rows.
- `o_m3_doors` stands shut until the kill starts, as one run of the live capture shows it (the other route doors are our stand-in). The scan console `o_m3_console_scan` is created with the interaction and moved by the scan script once a player has used the placement object, through the reference's own positions (0.3, then 1).
- Which squads each objective counts, and where and when each is placed, are ours (one run of the live capture shows them activate and says no more).

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: whether the client drops the key and reports its pickup (not yet seen in game); what the interaction's console does; the squads that run does not show change; the music and the wave announcements.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue and music sequences (the sequence bundle `e2388efa`, the music triggers' effect) and the objectives' own incoming and completion lines beyond waiting on them.
- The interaction's encounter binding, the wave announcement sequence and every nav point.
- The squads that run does not show change: the landing, hub and reactor squads, the rest of the bridge, the cutter, the wormway, the halls and first waves, the cave ledge, hall, annex, tower and bridge squads, the exploders 3 and 4, the shrieker and the remaining pushes.
- The gate and door objects beyond the four placed, the spawn and despawn triggers and monitors, the firing areas and the squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch4.test.mjs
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

- start of `phase_wisdom`: `o_gate_blocker`, `o_gate_exit`, `o_gate_intro`

## Volume switches taken from a recording of the original

Kill, damage and respawn zones (trigger groups), written by `tools/script-host/tools/strike-gen/recorded.mjs`, each with its
volume. The switch is recorded; the moment of ours that stands for it is ours. The host sends the volume in every activity
once its row settings are wanted (`D1_AH_SCRIPTS_HOP_ONS`).

- phase 4, `main`: on `phase_strength_b.tg_moon_m3_climax_so`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_moon_m3_lowercitadel_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_moon_m3_lowercitadel: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

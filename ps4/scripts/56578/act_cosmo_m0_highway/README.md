<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_cosmo_m0_highway: the project's own A Guardian Rises script (build 56578)

BullShcript source for the story mission A Guardian Rises (world `act_cosmo_m0_highway`; activity 164 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_cosmo_m0_highway=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`agr.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch10.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_cosmo_m0_highway/act_cosmo_m0_highway.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_cosmo_m0_highway/act_cosmo_m0_highway/act_cosmo_m0_highway_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_cosmo_m0_highway/act_cosmo_m0_highway/bundle_*.es` | one file per encounter bundle (five), named for its group id (no name found for any) |
| `es/act_cosmo_m0_highway/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the cutscene and placement classes) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world: its values are test targets, not constants, and no timing is taken from it (every row it serves exists in the export; type-60 phase rows and trigger state are never on its wire); **inferred** = a reading of ours with the way to confirm it; **ours** = an arrangement we chose; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**One run of the live capture (Xbox 360, build 51539) shows slice set 113 as the start** (`highway`, which shares its hash with slice set 112).

**One run of the live capture (Xbox 360, build 51539) shows the slice sequence:** 113, 112, 24, 96, 104, 105 (`highway` is slice sets 112 and 113, `breach` 24, `graveyard` 96, `hangar` 104 and 105). The objective order in that run is `capture`: the first highway objective (112); the wall investigation (112, then as the party enters 24); the weapon objective (announced only; scripted as announced and then done); the walk to the graveyard (24, then 96); the graveyard objective (96); the first hangar objective (104) and the second (104); then the activity completes (105). Never served in that run: the phase's go-to-the-hangar objective; it is not scripted (open).

**The phase order is `capture` for the five middle phases; the intro and the outro are inferred.** The type-60 rows are the intro, highway, breach (two), graveyard, hangar and outro phases. The intro phase (cinematics and a static skeleton) is placed first and ends at once; the outro phase (the cinematic `pf_105_cto`) is placed last because that run shows the activity complete just after the move to 105.

**The squads are the ones that run shows change on the mission host; which objective each belongs to is ours, read from when that run shows them change.** The 22 pigeon objects of `0xecf574b5` (slice 112); the 16 squads of `0xfc0e45a3` that change while the walk to the graveyard is active (slice 24); the six squads of `0x9243dffb` (96); the eight squads and the placement of `0x062dd95d` (104 and 105). The squads that never change in that run are not placed. The class's weapon chest of `0xfc0e45a3` is created as the breach begins, and the ship and its wires of `0x062dd95d` as the first hangar objective starts (ours: that run does not show them change).

The squad and object rows the scripts place are rows of the 56578 export, in bundles served in one slice set of the world; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.

**No community source was consulted.** Every flow below is read from row names and one run of the live capture (Xbox 360, build 51539) and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; no name was found for the five encounter bundles, so each is a file named for its group id. Of the dialogue and music bundle (`0x3c2f5ed5`) only the Ghost's lines inside the Wall are played; the other slice bundles are not written.

| Bundle | Group id | What it holds |
|---|---|---|
| `act_cosmo_m0_highway` | `0x992bb471` | the phase rows (type 60), their objectives, triggers and cinematics (93 rows) |
| `bundle_3c2f5ed5` | `0x3c2f5ed5` | dialogue: the Ghost's lines inside the Wall |
| `bundle_ecf574b5` | `0xecf574b5` | slice 112: the pigeons, the ghost objects and performance (40 rows) |
| `bundle_fc0e45a3` | `0xfc0e45a3` | slice 24: the breach's Fallen squads, the weapon chest, objects and triggers (244 rows) |
| `bundle_9243dffb` | `0x9243dffb` | slice 96: the graveyard's drops, dropships and triggers (97 rows) |
| `bundle_062dd95d` | `0x062dd95d` | slice 104: the hangar's Fallen squads, the ship and placement (47 rows) |

The regions `highway` (slice sets 112 and 113), `breach` (24), `graveyard` (96) and `hangar` (104 and 105) each equal the region hash of those slice sets.

## Phases and objectives

Order is `capture` except the intro's and the outro's places, which are inferred (above). The objectives of a phase are listed in the order of the phase files (the order one run of the live capture (Xbox 360, build 51539) shows them, where it shows them).

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `cosmo_m0_phase00_highway_intro` | `highway` (113, the start) | none (inferred) | none | ready; ends at once |
| 2 | `cosmo_m0_phase00_highway` | `highway` (112) | `obj_m0_phase00_m1` | `bundle_ecf574b5` | the pigeons; the objective's trigger (inferred) |
| 3 | `cosmo_m0_phase01_breach` | `highway` (112) | `obj_investigate_wall`, `obj_get_weapon` | none | the first objective's trigger (inferred); the weapon object; a 3 s wait (open value, ours) |
| 4 | `cosmo_m0_phase01b_breach` | `breach` (24) | `obj_goto_graveyard` | `bundle_fc0e45a3` | the breach's 16 squads, one after the other, not waited on (ours); the objective's trigger (inferred) |
| 5 | `cosmo_m0_phase02_graveyard` | `graveyard` (96) | `obj_m0_m04` | `bundle_9243dffb` | the six squads; done once they are dead (ours) |
| 6 | `cosmo_m0_phase03_hangar` | `hangar` (104) | `obj_m0_m04a`, `obj_m0_m04b` | `bundle_062dd95d` | the placement and the gating and playership squads; the first objective's trigger (inferred); the two hangar squads, done once they are dead (ours) |
| 7 | `cosmo_m0_phase04_outro` | `hangar` (105) | none (inferred) | `bundle_062dd95d` | the two initial squads; `set_activity_complete()`; the cinematic `pf_105_cto`; the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`cosmo_m0_phase00_highway` begins at 1 s, `cosmo_m0_phase01_breach` 24, `cosmo_m0_phase01b_breach` 51, `cosmo_m0_phase02_graveyard` 74, `cosmo_m0_phase03_hangar` 98, `cosmo_m0_phase04_outro` 146, `activity_complete` at about 146 s with 7 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (111 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s (twice): the wait before the weapon objective is done and the wait before the activity completes. Open value, ours.
- Which objective each squad belongs to, that the breach and graveyard squads are placed one after the other and that the graveyard and hangar objectives count their squads are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture (Xbox 360, build 51539) never shows, failure and retry, checkpoints and rewards are in neither the rows nor the live capture (Xbox 360, build 51539).
Open: the go-to-the-hangar objective; whether the weapon objective goes active; the conditions of every trigger; the intro's and the weapon's cinematics; the squads and objects that run never shows change.
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

- The dialogue and music sequences (`0x3c2f5ed5`) other than the Ghost's lines inside the Wall, the objectives' own incoming and completion lines beyond waiting on them.
- The intro's cinematics, the weapon cinematic and its trigger, the gating trigger, the wall monitor and the skeleton object.
- The breach's 14 squads that never change in that run, its other objects (the cables, invisible light, tripwires and floor grates; the weapon chest is placed and the breach controls and lights are opened, below), its 21 triggers, the sequences and the ghost performance.
- The graveyard's squads that never change (the dropships and the drop-down), the ketch, signal flare and gantry objects, the ten triggers, the skiff passenger and the objective.
- The hangar's gating, exit and ship objects, the placement's filter, the four triggers and the objective; the highway bundle's ghost objects, ghost squad and performance, and its triggers.
- The squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch10.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phases 2, 3, 4 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phase 5 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- after `obj_investigate_wall.finish()` in `cosmo_m0_phase01_breach`: `o_breach_control`, `o_breach_gating_lights`

## Volume switches taken from a recording of the original

Kill, damage and respawn zones (trigger groups), written by `tools/script-host/tools/strike-gen/recorded.mjs`, each with its
volume. The switch is recorded; the moment of ours that stands for it is ours. The host sends the volume in every activity
once its row settings are wanted (`D1_AH_SCRIPTS_HOP_ONS`).

- phase 3, `main` after `obj_investigate_wall.finish()`: on `cosmo_m0_phase01_breach.tg_m0_gating`
- phase 3, `main` after `obj_get_weapon.finish()`: off `cosmo_m0_phase01_breach.tg_m0_gating`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_cosmo_m0_highway_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_cosmo_m0_highway: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

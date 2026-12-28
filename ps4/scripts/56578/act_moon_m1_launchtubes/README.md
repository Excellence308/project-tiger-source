<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_moon_m1_launchtubes: the project's own The Dark Beyond script (build 56578)

BullShcript source for the story mission The Dark Beyond (world `act_moon_m1_launchtubes`; activity 174 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world; the restored sets were read for the values, order and timings named in the paragraph on the community source below, and nothing of their structure, wording or code is copied. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_moon_m1_launchtubes=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the earlier story missions were (#515, #519, #520); the generator is `tools/script-host/tools/story-gen` (`dark_beyond.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch3.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_moon_m1_launchtubes/act_moon_m1_launchtubes.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_moon_m1_launchtubes/act_moon_m1_launchtubes/act_moon_m1_launchtubes_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_moon_m1_launchtubes/act_moon_m1_launchtubes/bundle_*.es` | one file per encounter bundle, named for its group id (no name found) |
| `es/act_moon_m1_launchtubes/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the cutscene, the button interactions) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire); **ours** =
an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice 9** (`accelerator`; slices 8 and 9 share one region hash), which matches the activity table's start; the private start, 8, is seen afterwards.

**The slice sequence is `capture`:** one run of the live capture shows 9, 8, 48, 24, 25, 24 (`accelerator`, `accelerator`, `moonbase`, `launchtubes`, `launchtubes`, `launchtubes`). All 11 objectives are seen, in this order: `pf_gen_obj_explore`, `pf_objective_button_a`, `pf_gen_obj_defend`, `pf_obj_moonbase_m1_terminal` (slice 8 until 48), `pf_objective_goto`, `pf_gen_obj_find_guardian`, `pf_objective_button_false`, `pf_gen_obj_kill_all`, `pf_trigger_ghost`, `pf_objective_kill`, `pf_objective_button_ghost`, then the activity completes. Phase membership (row-name prefixes) gives the phase order `phase_1_accelerator`, `phase_moonbase`, `phase_goto_launchtubes`, `phase_3_launchtubes`, `phase_door_launchtubes`, `phase_5_launchtubes`, `phase_launchtubes_complete`.

**Two phases are inferred.** `phase_intro_cin` (the cinematic `pf_cine_109_mnr`) is placed first and `phase_4_launchtubes` (the cinematic `pf_cine_110_mst`) between the door and the fifth phase: neither has an objective and cinematic playback is never on the wire.

**The squads are the ones one run of the live capture serves.** The accelerator bundle (`0x2495f541`) is active in slice 8; the launch tubes bundle (`0x43f9e8c0`) wakes on entering 25, its gate squads around `pf_gen_obj_kill_all` and its court squads later. Which objective the rest belong to is ours. The sequence and audio bundles are not written.

**One community source:** the accelerator's and the launch tubes' squad tasks, the two dropships' paths, abilities and hop counts, the delays between the steps and the phases' waits (the 56578 script) follow the reference notes (credited in CREDITS.md; see THIRD_PARTY.md) as values, order and timings in our own words; the structure, the helper scripts and the wording are ours, and the ships of the four Moon worlds fly through one shared helper (`moon_ship.mjs`). Those timings come from one retail capture. Where the reference has a wait on a volume or on a squad it is uncapped here too; the one exception is the wait for the west dropship to be seen, which keeps a 120 s safety net of ours. The patrol, court and gate-thrall squads are placed as they get their task or objective (ours: the reference only sets those; gameplay videos of the original show the patrols outside and the Acolytes in the hall); the helipad, tube and end squads are placed in the order of the live capture (ours: the reference does not script them). Every other flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`act_moon_m1_launchtubes`); the two encounters hold no name found (the candidates tried did not hit), so each is a file named for its group id.

| Bundle | Group id | What it holds |
|---|---|---|
| `act_moon_m1_launchtubes` | `0x7029bd3d` | the nine phase rows (type 60), their objectives, triggers, volumes and the two cinematics (106 rows) |
| `bundle_2495f541` | `0x2495f541` | the accelerator: interior, drop, north, east and pike squads, two placements (202 rows; no name found) |
| `bundle_43f9e8c0` | `0x43f9e8c0` | the launch tubes: helipad, gate, court, tube and end squads, the gate objects (194 rows; no name found) |

The regions `accelerator` (8 and 9), `launchtubes` (24 and 25) and `moonbase` 48 each equal the region hash of that slice set.

## Phases and objectives

Order is `capture` except the two cinematic phases, which are inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_intro_cin` | `accelerator` (9, the start) | none (inferred) | none | ready, then the introduction cinematic until it is done |
| 2 | `phase_1_accelerator` | `accelerator` | explore, button_a, defend | `bundle_2495f541` | the interior squads; the button used; the drop, north, east and pike squads, each done once dead or used (ours) |
| 3 | `phase_moonbase` | `accelerator` | moonbase terminal | none | the terminal used (600 s at most, ours) |
| 4 | `phase_goto_launchtubes` | `moonbase` (48) | goto | none | the goto at its trigger bound to the `launchtubes` location |
| 5 | `phase_3_launchtubes` | `launchtubes` | find_guardian, button_false | `bundle_43f9e8c0` | the helipad squads, `pt_guardian_down` (inferred), then the button used |
| 6 | `phase_door_launchtubes` | `launchtubes` | kill_all | `bundle_43f9e8c0` | the gate objects and squads, done once the squads are dead (ours) |
| 7 | `phase_4_launchtubes` | `launchtubes` | none (inferred) | none | the cinematic until it is done |
| 8 | `phase_5_launchtubes` | `launchtubes` | trigger_ghost, kill | `bundle_43f9e8c0` | the ghost trigger (inferred), then the court, tube and end squads dead (ours) |
| 9 | `phase_launchtubes_complete` | `launchtubes` | button_ghost | none | the button used, a 3 s wait (open value: ours), `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is active in (the terminal objective is active in 8 until 48 is entered); the introduction, accelerator and terminal phases are in `accelerator`, the walk in `moonbase`, the rest in `launchtubes`.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`phase_intro_cin` begins at 0 s, `phase_1_accelerator` 21, `phase_moonbase` 133, `phase_goto_launchtubes` 145, `phase_3_launchtubes` 169, `phase_door_launchtubes` 215, `phase_4_launchtubes` 239, `phase_5_launchtubes` 260, `phase_launchtubes_complete` 345, `activity_complete` at about 370 s with 17 assists. Most of it is assist waits where a player would be the real wait; the figures are the replay's own, not the mission's.
The test also checks that every declared member (102 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 600 s, then 1 s and 2 s: how long the script waits for the moonbase terminal's use (`phase_moonbase`; ours: the way there takes about six minutes in gameplay videos of the original, the reference caps it at 75 s), then the reference's 1 s and 2 s.
- 180 s: how long `button_false` and `button_ghost` are waited on before the script goes on (ours). Their objects carry no identifier, so each is bound to its objective object's (our pairing, by the row names).
- 3 s: the wait before the activity completes (`phase_launchtubes_complete`). Open value, ours.
- Which squads each objective counts, and where and when each is placed, are ours (one run of the live capture serves them and says no more).

## Not observable (open)

Dialogue, music and cinematics (playback and state), trigger conditions and firing, counters, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: the two cinematic phases' places; what completes each button; what `pt_guardian_down`, `pt_wizard` and the trigger groups gate; the wizard spawn; the sequences.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue and music sequences, the cinematics' contents and the objectives' own incoming and completion lines beyond waiting on them.
- The music triggers, `tv_obj_defend`, `tv_loot`, the wizard trigger's use, the action points and the objectives' phase-side objects and squads.
- The other drop squads, dropships, patrol objectives, audio sequences and kill volumes of the accelerator bundle; the exit gates, the spawn performance and prefabs, the friendly objective and the triggers of the launch tubes bundle.
- The other slice bundles (patrols, chests, events, ambient squads of the world).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch3.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phase 4 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phase 2 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- after `pf_obj_moonbase_m1_terminal.finish()` in `phase_moonbase`: `o_m01_guardian_cage`

## Volume switches taken from a recording of the original

Kill, damage and respawn zones (trigger groups), written by `tools/script-host/tools/strike-gen/recorded.mjs`, each with its
volume. The switch is recorded; the moment of ours that stands for it is ours. The host sends the volume in every activity
once its row settings are wanted (`D1_AH_SCRIPTS_HOP_ONS`).

- phase 2, `main`: on `phase_1_accelerator.tg_m1_accel_combat`
- phase 7, `main`: on `phase_door_launchtubes.tg_moon_m1_door_so`
- phase 8, `main`: on `phase_5_launchtubes.tg_moon_m1_climax_so`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_moon_m1_launchtubes_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_moon_m1_launchtubes: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

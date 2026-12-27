<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_mars_m05_warbase: the project's own The Garden's Spire script (build 56578)

BullShcript source for the story mission The Garden's Spire (world `act_mars_m05_warbase`; activity 200 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_mars_m05_warbase=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #522); the generator is `tools/script-host/tools/story-gen` (`mars_m05.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch5.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_mars_m05_warbase/act_mars_m05_warbase.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_mars_m05_warbase/act_mars_m05_warbase/act_mars_m05_warbase_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_mars_m05_warbase/act_mars_m05_warbase/enc_*.es` | one file per encounter bundle, named for its bundle |
| `es/act_mars_m05_warbase/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the placements) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 144** (`plains`).

**The slice sequence is `capture`:** one run of the live capture shows 144, 8, 160, 112, 72, 224 (`plains`, `battleground`, `rubicon`, `mesa`, `gatehouse`, `warbase`; slice 8 is passed through). The objective order in that run is `capture`: the Rubicon goto, the mesa goto, the mesa button, the gatehouse goto, the wall, the ambush, the door button, the warbase goto, then in the warbase the ascend trigger *before* the clear (the clear's row has the lower index; the script follows the activation order), button b, the boss kill and button c; then the activity completes. Phase membership comes from the row-name prefixes. The type-60 phase order is `capture`.

**The last phase is inferred.** `phase_warbase_complete` has no objective and no other row; it is placed last. **The hellmouth phase (2) is not a row of the export** and is not written: the numbering skips it.

**The squads are the ones one run of the live capture shows activate; which objective each belongs to is ours.** The Rubicon bundle's second floor squads and the countdown squads (served on the entry to 160); the gatehouse's three waves and mini-boss (served on the entry to 72); and the warbase's bridge, last line, pre-boss and boss squads in order (slice 224). Which trigger starts which group is read from the names (ours).

**One community source:** the gatehouse's doors (the side doors, the ambush door and the invisible ambush device created at 0, the side doors and the device set to 1 as the first wave is placed and the side doors back to 0 with the second, the ambush door set to 1 0.7 s after the door button is used) follow Blam Network's restored 56578 mission scripts (Fukugen Daihon, read from a local checkout; see THIRD_PARTY.md), as values, order and timing in our own words. Every other flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; the three encounters matched a name (`enc_rubicon_amb1`, `enc_gatehouse_m05` and `enc_warbase_m05`); the other bundles of the world hold no name found. `enc_checkpoint_amb1` (`0xdfdd0e7e`, 51 rows) never changed in that run and is not written; `0x3d68033c` holds the mission's music sequences (55 rows) and is not written.

| Bundle | Group id | What it holds |
|---|---|---|
| `act_mars_m05_warbase` | `0x33ccb0f0` | the nine phase rows (type 60), their objectives, placements, triggers and volumes (111 rows) |
| `enc_rubicon_amb1` | `0x21709520` | the Rubicon: the second floor, the countdown and the drop squads, the triggers (132 rows) |
| `enc_gatehouse_m05` | `0xdb9e22b4` | the gatehouse: the waves, the mini-boss and the exit squads, the doors (127 rows) |
| `enc_warbase_m05` | `0xf305afe6` | the warbase: the bridge, the last line, the pre-boss and the boss squads, the triggers, the key prefab (152 rows) |

The regions `plains` 144, `rubicon` 160, `mesa` 112, `gatehouse` 72 and `warbase` 224 each equal the region hash of that slice set, which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture` except the last phase, which is inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_1_rubicon_goto` | `plains` (144, the start) | goto the Rubicon | none | ready, then the goto |
| 2 | `phase_3_mesa_goto` | `rubicon` (160) | goto the mesa | `enc_rubicon_amb1` | the Rubicon's squads, then the goto |
| 3 | `phase_4_mesa` | `mesa` (112) | the button | none | the console used (180 s at most, ours) |
| 4 | `phase_5_gatehouse_goto` | `mesa` (112, then 72) | goto the gatehouse | none | the goto |
| 5 | `phase_6_gatehouse` | `gatehouse` (72) | wall, ambush, door button | `enc_gatehouse_m05` | the wall trigger; the waves and mini-boss, dead (ours); the door placement, used once |
| 6 | `phase_7_warbase_goto` | `gatehouse` (72, then 224) | goto the warbase | none | the goto |
| 7 | `phase_7_5_warbase` | `warbase` (224) | ascend, clear | `enc_warbase_m05` | the ascend trigger with the bridge squads behind theirs; the clear once the bridge squads are dead (ours) |
| 8 | `phase_8_warbase` | `warbase` (224) | button b, kill the boss, button c | `enc_warbase_m05` | the two button placements, used once each; the boss steps behind the pre-boss and boss triggers, done once the boss is dead (ours) |
| 9 | `phase_warbase_complete` | `warbase` (224) | none (inferred) | none | a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`phase_1_rubicon_goto` begins at 0 s, `phase_3_mesa_goto` 23, `phase_4_mesa` 46, `phase_5_gatehouse_goto` 58, `phase_6_gatehouse` 80, `phase_7_warbase_goto` 215, `phase_7_5_warbase` 238, `phase_8_warbase` 302, `phase_warbase_complete` 409, `activity_complete` at about 412 s with 20 assists. Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (111 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- Squad tasks, their triggers and the gaps between steps follow the 56578 reference notes (values and order only; the code and words are ours). A wait on a trigger or a health reading that could hang is capped (the caps are ours). Not seen in game yet.
- 180 s: how long the script waits for the use of the mesa console `pf_placement_button` (bundle `77e0c26a`) before it goes on. Ours, so an unreported use never stops the mission.
- 3 s: the wait before the activity completes. Open value, ours.
- Which squads each objective counts, which trigger starts which group, and what the buttons do are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: the invulnerability hop-on (`ho_ultra_invuln`: no verb of its type is known); the squads that run does not show change.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's music sequences (the bundle `0x3d68033c`), the alarm and wave announcement sequences and the objectives' own incoming and completion lines beyond waiting on them.
- The ghost and Minotaur eye objects, the objectives' encounter bindings, nav points and action points.
- `pt_bubble` of the warbase bundle (it has no volume of its own name there; the other two bubble triggers are declared and not waited on).
- The invulnerability hop-on `ho_ultra_invuln`, the key prefab's objects (laser, pillar, cable, eye), the boss arena volume, the squad groups, the control points and the filters.
- The squads that run does not show change, among them the Rubicon's bunkers, walls, courtyard and drop assault, the gatehouse's exit squads and the warbase's start, snipers and later last-line and pre-boss squads.
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch5.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phases 1, 2, 4 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. No timer, and no earlier fight or console wait is touched. Only waits in the phase scripts are covered, not those inside the encounter files. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- start of `phase_8_warbase`: `phase_8_warbase.o_minoeye_cage`
- start of `phase_1_rubicon_goto`: `o_door`
- start of `phase_8_warbase`: `specops_warbase_key.o_minotaur_eye`

## Volume switches taken from a recording of the original

Kill, damage and respawn zones (trigger groups), written by `tools/script-host/tools/strike-gen/recorded.mjs`, each with its
volume. The switch is recorded; the moment of ours that stands for it is ours. The host sends the volume in every activity
once its row settings are wanted (`D1_AH_SCRIPTS_HOP_ONS`).

- phase 5, `main`: on `phase_6_gatehouse.tg_mars_m5_gatehouse_climax_so`
- phase 5, `main` after `pf_objective_button_door.finish()`: off `phase_6_gatehouse.tg_mars_m5_gatehouse_climax_so`
- phase 7, `main`: on `phase_7_5_warbase.tg_mars_m5_climax_1_so`
- phase 7, `main` after `pf_gen_obj_clear.finish()`: off `phase_7_5_warbase.tg_mars_m5_climax_1_so`
- phase 8, `main`: on `phase_8_warbase.tg_mars_m5_climax_2_so`
- phase 8, `main` after `pf_objective_button_c.finish()`: off `phase_8_warbase.tg_mars_m5_climax_2_so`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_mars_m05_warbase_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_mars_m05_warbase: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

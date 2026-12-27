<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_mars_m06_subway: the project's own A Rising Tide script (build 56578)

BullShcript source for the story mission A Rising Tide (world `act_mars_m06_subway`; activity 202 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_mars_m06_subway=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #522); the generator is `tools/script-host/tools/story-gen` (`mars_m06.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch5.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_mars_m06_subway/act_mars_m06_subway.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_mars_m06_subway/act_mars_m06_subway/act_mars_m06_subway_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_mars_m06_subway/act_mars_m06_subway/enc_*.es` | one file per encounter bundle, named for its bundle |
| `es/act_mars_m06_subway/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the closing placement) |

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

**The slice sequence is `capture`:** one run of the live capture shows 144, 8, 16, 192, 96, 176 (`plains`, `battleground`, `bg_ruin`, `transit`, `lobby`, `subway`; 16 and 192 are passed through). The objective order in that run is `capture`: the battleground goto, the battleground interaction, the lobby goto, the south and the north lobby triggers, the subway goto, the warp gate kill, the generic clear and the subway interaction; then the activity completes. **The south and north lobby objectives are active at once in that run; the script runs them one after the other, south first (ours).** Phase membership comes from the row-name prefixes. The type-60 phase order is `capture`.

**No phase is inferred.** Every phase has an objective.

**The squads are the ones one run of the live capture shows activate; which objective each belongs to is ours.** The lobby bundle's south and north squads (served on the entry to 96) and the subway bundle's platform and warp gate squads (served on the entry to 176), in order. Which trigger starts which group is read from the names (ours). The warp gate prefabs' own squads (`pf_warp_gate1` to 5) never changed in that run and are not written; the kill waits on the gate squads one run of the live capture shows (ours).

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is `act_mars_m06_subway` hashed as written (its group id is `0x0c4fdbf5`); the three encounters matched a name (`enc_lobby_m06`, `enc_subway_m06` and `enc_gatehouse_amb1`); the other bundles of the world hold no name found. `0x04e6ac69` holds the mission's sequences (24 rows) and is not written.

| Bundle | Group id | What it holds |
|---|---|---|
| `act_mars_m06_subway` | `0x0c4fdbf5` | the eight phase rows (type 60), their objectives, triggers and volumes (75 rows) |
| `enc_lobby_m06` | `0xf2d4113c` | the lobby: the south and north squads and their triggers (147 rows) |
| `enc_subway_m06` | `0xc38f3243` | the subway: the platform and warp gate squads, the gate prefabs, the triggers (229 rows) |
| `enc_gatehouse_amb1` | `0x0f0dd50d` | the gatehouse ambush: only its lights trigger is written (71 rows) |

The regions `plains` 144, `battleground` 8, `lobby` 96 and `subway` 176 each equal the region hash of that slice set (as do `bg_ruin` 16 and `transit` 192, which are no phase's region), which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture`. The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_m06_battleground_goto` | `plains` (144, the start) | goto the battleground | none | ready, then the goto |
| 2 | `phase_m06_battleground` | `battleground` (8) | the battleground interaction | none | the console used (180 s at most, ours) |
| 3 | `phase_m06_lobby_goto` | `battleground` (8, then 96) | goto the lobby | `enc_gatehouse_amb1` | the goto; the lights trigger declared |
| 4 | `phase_m06_lobby_s` | `lobby` (96) | the south trigger | `enc_lobby_m06` | the south squads behind their triggers, the objective's own trigger |
| 5 | `phase_m06_lobby_n` | `lobby` (96) | the north trigger | `enc_lobby_m06` | the north squads behind their triggers, the objective's own trigger (after the south one: ours) |
| 6 | `phase_m06_subway_goto` | `lobby` (96, then 176) | goto the subway | none | the goto; the bubble monitor declared |
| 7 | `phase_m06_subway` | `subway` (176) | kill the warp gates, clear | `enc_subway_m06` | the platform and gate squads behind their triggers, dead (ours); the last squad of the run, dead or after 60 s (it refills; ours) |
| 8 | `phase_m06_subway_close` | `subway` (176) | the subway interaction | none | the placement, used once; then a 3 s wait (open value, ours), `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`phase_m06_battleground_goto` begins at 0 s, `phase_m06_battleground` 23, `phase_m06_lobby_goto` 36, `phase_m06_lobby_s` 58, `phase_m06_lobby_n` 80, `phase_m06_subway_goto` 104, `phase_m06_subway` 127, `phase_m06_subway_close` 279, `activity_complete` at about 304 s with 17 assists. Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (109 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- Squad tasks, their triggers and the gaps between steps follow the 56578 reference notes (values and order only; the code and words are ours). No wait on a trigger, a health reading or the party is capped; the reference's are not. Not seen in game yet.
- 180 s: how long the script waits for the use of the battleground console `pf_placement_m06_interact` (bundle `61f2c2cd`) before it goes on. Ours, so an unreported use never stops the mission.
- 3 s: the wait before the activity completes. Open value, ours.
- Which squads each objective counts, which trigger starts which group, and what completes the warp gate kill are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: the warp gates' own squads and the warp gate hop-on; what the closing interaction does in the world; the squads that run does not show change.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's sequences (the bundle `0x04e6ac69`) and the objectives' own incoming and completion lines beyond waiting on them.
- `pt_bubble` (no volume of its own name in the gatehouse ambush bundle), the gatehouse ambush's squads, doors, lights device and dynamics, the lobby objectives' encounter rows and every nav point and action point.
- The warp gate prefabs (`pf_warp_gate1` to 5 with their squads and members), the warp gate hop-on (`ho_warpgate_invincible`) and filter, the destroy and clear volumes, the ghost pulse and Vex block objects, the squad groups, the clouds' members and the firing areas.
- The squads that run does not show change (`sq_s_cloud3` and its support, `sq_n_cloud2_support1` and `_support2`, the first gate's second and infinite supports, the infinite supports of gates 2 to 4 and the anchors of gates 3 and 5).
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

Ours: phases 1, 3, 4, 5 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. No timer, and no earlier fight or console wait is touched. Only waits in the phase scripts are covered, not those inside the encounter files. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- start of `phase_m06_battleground_goto`: `o_door`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_mars_m06_subway_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_mars_m06_subway: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

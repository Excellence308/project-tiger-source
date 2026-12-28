<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_venus_m07_northern_tides: the project's own Eye of a Gate Lord script (build 56578)

BullShcript source for the story mission Eye of a Gate Lord (world `act_venus_m07_northern_tides`; activity 193 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_venus_m07_northern_tides=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`venus_m07.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch4.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_venus_m07_northern_tides/act_venus_m07_northern_tides.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_venus_m07_northern_tides/act_venus_m07_northern_tides/act_venus_m07_northern_tides_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_venus_m07_northern_tides/act_venus_m07_northern_tides/enc_*.es` | one file per encounter bundle, named for its bundle |
| `es/act_venus_m07_northern_tides/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the mega warpgate, the boss pillar's altar) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 24**, which matches the fixture. It is a slice whose region name was not found, so the script writes its region hash `0x8E80D8BE`.

**The slice sequence is `capture`:** one run of the live capture shows 24, 72, 32, 224, 168, 104 (`complex` is 32, `southern_tides` 168, `northern_tides` 104; 24, 72 and 224 have no name found). The objective order in that run is `capture`: the Vex node scan in 24, 72 and 32; the goto to the Northern Tides in 32, 224 and 168; the ascent of the steps in 168 and 104; the summon of the Gatekeeper and its kill in 104; then the activity completes (the mega warpgate object changes just before).

**The last phase is inferred.** `phase_northern_tides_outro` has no objective and no other row; it is placed after the boss. The type-60 order of the others is `capture`.

**The squads are the ones one run of the live capture shows activate; which objective each belongs to is ours.** The vex-gate pocket's squads in the order that run shows, served on the entry to 168 during the goto; and the boss bundle's in slice 104 in order (the first transition squad as the ascent starts, the hills, the boss with its invincible hop-on near the kill, the adds, the hobgoblins). Which trigger starts which group is read from the names (ours). The harpies and snipers of the boss and hill groups, the fourth boss goblin squad, the back transition squad and the bottom hill squad did not change in that run and are not placed.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; both encounters matched a name (`enc_south_tides_m07` and `enc_north_tides_m07`); the other bundles of the world hold no name found. `3854b365` holds the mission's sequences (37 rows) and is not written.

| Bundle | Group id | What it holds |
|---|---|---|
| `act_venus_m07_northern_tides` | `0xd6817c89` | the five phase rows (type 60), their objectives, triggers and volumes (50 rows) |
| `enc_south_tides_m07` | `0x0b2207ec` | the vex-gate pocket: the pocket and gate squads, the warp gates (135 rows) |
| `enc_north_tides_m07` | `0xe2e79d8e` | the boss group: the transition, the hills, the boss, the adds, the hobgoblins, the mega warpgate (152 rows) |

The regions `complex` 32, `southern_tides` 168 and `northern_tides` 104 each equal the region hash of that slice set, and `0x8E80D8BE` is that of slice set 24, which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture` except the last phase, which is inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_complex_scan_node` | `0x8E80D8BE` (24, the start) | Vex node scan | none | ready, then a wait (open value, ours) |
| 2 | `phase_southern_tides_goto` | `complex` (32) | goto the Northern Tides | `enc_south_tides_m07` | the pocket squads behind their triggers, then the goto |
| 3 | `phase_northern_tides_ascend_steps` | `southern_tides` (168) | ascend the steps | `enc_north_tides_m07` | the transition squad and the hills; the phase's trigger (`pt_top_stairs`) |
| 4 | `phase_northern_tides_boss` | `northern_tides` (104) | summon, kill the Gatekeeper | `enc_north_tides_m07` | the altar and a wait (open value, ours); the boss, adds and hobgoblins, done once the boss is dead (ours); the warpgate |
| 5 | `phase_northern_tides_outro` | `northern_tides` (104) | none (inferred) | none | a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`phase_complex_scan_node` begins at 0 s, `phase_southern_tides_goto` 13, `phase_northern_tides_ascend_steps` 36, `phase_northern_tides_boss` 58, `phase_northern_tides_outro` 95, `activity_complete` at about 98 s with 9 assists. Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (73 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- Squad tasks, their triggers and the gaps between steps follow the 56578 reference notes (values and order only; the code and words are ours). A wait on a trigger or a health reading that could hang is capped (the caps are ours). Not seen in game yet.
- 10 s (twice): the Vex node scan and the summon of the Gatekeeper: nothing in the rows or the capture says what completes them. Open value, placeholder of ours.
- 3 s: the wait before the activity completes. Open value, ours.
- Which squads each objective counts, which trigger starts which group, and what kills the Gatekeeper are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: what a scan needs; what summons the Gatekeeper; the invincible hop-on; the squads that run does not show change.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue and music sequences (the sequence bundle `3854b365`), the roar sequence and the objectives' own incoming and completion lines beyond waiting on them.
- The Vex node's scan positions (its object is not moved when it is used), and those of the doors of mars_portal_1 and mars_portal_1_com01.
- The Vex node's encounter binding, the boss pillar's AI objective, volume, firing area and monitor, the bubble and pillar monitors, the nav points and action points.
- The invincible hop-on (`ho_invincible`) and the boss and clear filters, the warpgate's squad and its member, the minotaur roar object, the kill volumes, the candy objects.
- The squads that run does not show change: the pocket and gate snipers and reinforcements, the north tides snipers and hydra and the warp gate prefabs; the boss and hill harpies and snipers, the fourth boss goblin squad, the back transition squad and the bottom hill squad.
- The squad groups (the rows list no children).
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

Ours: phase 2 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phase 1 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Volume switches taken from a recording of the original

Kill, damage and respawn zones (trigger groups), written by `tools/script-host/tools/strike-gen/recorded.mjs`, each with its
volume. The switch is recorded; the moment of ours that stands for it is ours. The host sends the volume in every activity
once its row settings are wanted (`D1_AH_SCRIPTS_HOP_ONS`).

- phase 4, `main` after `enc_north_tides_m07.begin_boss()`: on `phase_northern_tides_boss.tg_boss_fight_respawn`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_venus_m07_northern_tides_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap.
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_venus_m07_northern_tides: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock completes a mission or an objective. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

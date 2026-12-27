<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# strike_tracker: the project's own Echo Chamber script (build 56578)

BullShcript source for the strike Echo Chamber (world `strike_tracker`; activity 89 and the weekly, nightfall and playlist strike activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its phase order, start slice and phase slices taken from the live capture (Xbox 360, build 51539) of this same world. It is not
Bungie's script and nothing here is copied from one. There is no other script for this world: the
activity host starts it with its own start-only stub (the 'start-only stub; the scripts do not drive the lifetime' path in `tools/script-host`). It is the strike's own folder: load it
with `D1_SCRIPTS_DIR_FOR=strike_tracker=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no
client and no player. Nothing here says the strike works in game.

## Layout

| Path | What it is |
|---|---|
| `es/strike_tracker/strike_tracker.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/strike_tracker/strike_tracker/strike_tracker_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/strike_tracker/strike_tracker/enc_*.es`, `strike_*.es` | one file per encounter bundle, named for its bundle (squads, objects, the encounter's flow) |
| `es/strike_tracker/*.esu` | small classes for rows that come in groups (the phase objective and its variants) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, the FNV-1 of `story_common`) holds the lifetime, the lifetime
timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`. No script of this folder is its script.
The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle
0x4786c0e0`. Nothing about the binder is stored in this repository, and no other file is needed to
load this folder (the shared binders of `D1_SCRIPTS_DIR` are not required, but harmless when set).

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = a live capture:
the phase order, the start slice (the public slice 224) and the slice of each phase come from the live capture (Xbox 360, build 51539) of this same world, the same strike (activity 297 there); everything else (the flow inside a phase, the squads of each phase) is read from the rows and is not captured; **ours** = an arrangement we
chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row
or source gives, a placeholder of ours.

**The order and the start are `capture`.** The six phase rows are named for what they hold (`goto_southerntides_phase`, `gates_southerntides_phase`, `fallen_northerntides_phase`, `goto_tracker_phase`, `boss_tracker_phase`, `end_tracker_phase`). The live capture (Xbox 360, build 51539) of this same world shows them in that order: the Southern Tides first, then the Northern Tides, then the Tracker, with the end phase last. The earlier reading of this folder, the Northern Tides first, was an inference from the names and the capture contradicts it. The objectives seen going active, in order, are `pf_obj_goto_southerntides`, `pf_find_charge`, `pf_obj_goto_northerntides`, `pf_tracker_door_obj`, `pf_obj_goto_tracker`, `pf_obj_enter_tracker` and `pf_obj_disrupt_power`; the flow between them and inside each phase is ours.

**No community source was consulted.** The brief for this script named no mechanic from the community and no page was read, so no mechanic or number is cited to the community. Every flow
below is read from row names and is labelled ours or inferred. A reviewer with the
D1 pages can compare the flows with the strike as it was played; where they differ, the pages win.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the
export's 57 bundle hashes; 30 (and 27 hold nothing the strike needs) match a name (the patterns tried and the hit rate are below), and the rest (ambient, public-event and object bundles, the empty ones and one audio bundle at most) hold neither a phase row nor an encounter of the strike. Five are the strike's own:

| Bundle | Group id | What it holds |
|---|---|---|
| `strike_tracker` | `0x14d36b1a` | the six phase rows (type 60), their objectives, triggers and volumes (76 rows) |
| `strike_tracker_northerntides` | `0xebdaafc6` | the Northern Tides: Vex, cyclopes, Taken, skiffs, the spider tank, the cave, the carry prefab and the Blight prefabs (246 rows) |
| `strike_tracker_southerntides` | `0x8e24a7e8` | the Southern Tides: the campus, the charge zone, the timotaurs and three carry prefabs (494 rows) |
| `strike_tracker_tracker` | `0x9a907e17` | the Tracker: the harpies, the adds, the six relay carries and the boss (299 rows) |
| `strike_tracker_audio` | `0xde6a20d5` | dialogue and audio sequences (12 rows, not scripted) |

The names follow the pattern `strike_<world suffix>` for the phase bundle (the world's own name), `strike_<suffix>_audio` and `strike_<suffix>_<region without underscores>` for the encounters (`northern_tides` becomes `northerntides`): the #506 scripts' `<world>_activity` and `enc_<region>_<name>` patterns, tried first, hit none of the strike's own bundles here. The other 25 matches are ambient and shared bundles that follow `enc_<region>_amb1`, `<region>_loot` and `<region>_materials`, and the region names (25 of the 27 slice sets' region hashes) were cracked from words of the row names. Each encounter bundle sits in the slice set of the region its name carries, which is the check that the match is not a hash coincidence (a hit on a name list this size can be one). Hit rate for the strike's own bundles: 5 of 5 (the phase bundle, the audio bundle and three encounters); the #506 scripts' `<world>_activity` pattern was tried and hit none; 30 of 57 bundles in all.

## Phase to encounter mapping

Order is `capture` (Xbox 360, build 51539, the same world; one run, so no timing is taken from it).

| # | Phase row | Region (slice set) | Encounter bundle | The phase |
|---|---|---|---|---|
| 1 | `goto_southerntides_phase` | `warp_ruins` (224) | none | goto the Southern Tides (bound to its location row); the party starts in the public slice (224) |
| 2 | `gates_southerntides_phase` | `southern_tides` (168) | `strike_tracker_southerntides` | find, get and bring the charge: the campus, the charge zone, the carries, the timotaurs |
| 3 | `fallen_northerntides_phase` | `northern_tides` (104) | `strike_tracker_northerntides` | goto the Northern Tides, the Vex, cyclopes, Taken and the cave, the tracker door (the gate volume) |
| 4 | `goto_tracker_phase` | `northern_tides` (104) | none | goto the Tracker (bound to its location row) |
| 5 | `boss_tracker_phase` | `tracker` (200) | `strike_tracker_tracker` | enter (the reveal volume), disrupt the power (six relay carries and the adds), kill the ultra harpy |
| 6 | `end_tracker_phase` | `tracker` (200) | none | `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions (`capture`, Xbox 360, build 51539, the same world): the start is `warp_ruins`, the public slice set 224, and the party then moves 224, 168, 104, 200. A goto objective is active in the slice before its destination and is done by a trigger volume in the destination, so `goto_southerntides_phase` plays in 224 and `goto_tracker_phase` in 104 (the slice the party leaves for the Tracker); `goto_tracker_phase` placed in 104 is read from that rule and not seen as such. The other phases play in the slice their names carry. The encounter bundles each sit in their own region's slice set.

Replay (script seconds, from the test): `goto_southerntides_phase` begins at 0 s, `gates_southerntides_phase` 23, `fallen_northerntides_phase` 113, `goto_tracker_phase` 305, `boss_tracker_phase` 327, `end_tracker_phase` 458, `activity_complete` at about 461 s with 29 assists; nearly all
of it assist waits (20 s each) where a player would be the real wait.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the pause before the last phase completes the activity. Ours.
- `end_game(30)`: follows the #506 scripts' usage, unverified (e.g. cosmo_portal_2, which this folder follows).
- Test budgets (assist 20 s, 7200 s limit) are ours.
- Place triggers and phase ends: a scene script arms its place triggers when it starts, not after the fights before it; a trigger that is only polled and that nothing else resets is armed where its encounter begins; a phase whose only objective ends at its own place trigger ends on that trigger alone (the encounter keeps running on its own thread; the phases are marked in their `.esp`). All ours, inferred from the objective ending in a trigger row and from tester runs of 16 Dec (Winter's Run, The Sunless Cell).
- The order of the squads within a phase and which squads belong to which phase: ours (the rows say neither).
- No hard wipe is armed (`@hard_wipe()` appears nowhere): retail's flags for this strike are unknown, and a
  phase without the decorator is never wiped.
- The carry prefabs (`strike_tracker_carry.esu`): the objects are placed and the party is assumed to use the interact object once; how a carried object is held, moved and delivered to a receptacle is not written (the rows list the objects and a holder filter and nothing about the rules).
- Which of the three faction variants of the campus and the charge zone a run gets (Fallen: no suffix or `_fallen`; `_vex`; `_taken`): the Fallen set is placed, ours.

## Not written (open items)

- The Vex clouds, the warpgates, the Blight prefabs (the Taken, polyps and tendril clouds), the seven intro skiffs' flight, the Taken area effect, the turrets and the boss pillar's altar and monitor: the squads they own are not placed.
- The Tracker's moving walls and centre pieces and its exit door (devices), the wall and centre-avoidance objects, the beam's on and off per relay, any shutting of the tracker door or drop of the pit floor (so that nobody is shut out), the boss's invulnerability hop-on, the 29 kill-volume triggers. The campus gates, the tracker door, the beam and the pit floor are ordered open (device rows, sent only with `D1_AH_SCRIPTS_DEVICE_ROWS=1`).
- The squad groups (`sg_*`: the rows list no children), the AI objectives (`obj_*` rows of type objective), the firing areas and the influencers.
- `po_left_behind` (a bare player objective with no lines), the shenanigans monitors and volumes, the ammo drops.
- The audio bundle (dialogue sequences and its trigger); the phase's `ap_*` action points.
- The two other faction variants of the Southern Tides' campus and charge zone; the Northern Tides' own carry prefab (the tracker door is read as the walk to the gate).

## Run it

```sh
node --test test/strikes_ttk_b.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `strike_tracker.json`. The test compiles the folder (no
errors), checks that every declared member is a row of its bundle with the row's type (248 members), then
replays from phase 0 with an assist of 20 s and expects the 6 phases once each, in order,
`activity_complete` and `ended`, no failed thread, no "is not a row" log line (0 in this replay) and every assist logged (29 in this replay). The same test file runs the other
three strikes of the batch (`strike_oath`, `strike_starfish`, `strike_turtle_dlc03`).

In the lab, the sidecar knob `D1_SCRIPTS_DIR_FOR=strike_tracker=<this folder>` (one world per run, set in the profile's `[sidecar]` section; the lab's extra-settings list is itself split on `;`, so pass one entry) and
`D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 89, the same way King's Fall and the Vault of
Glass are loaded; no profile knob names it. Whether it runs in game has not been tried.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phases 1, 3, 4 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. No timer, and no earlier fight or console wait is touched. Only waits in the phase scripts are covered, not those inside the encounter files. Offline results only: nothing here says how it plays in game.

## Volume switches taken from a recording of the original

Kill, damage and respawn zones (trigger groups), written by `tools/script-host/tools/strike-gen/recorded.mjs`, each with its
volume. The switch is recorded; the moment of ours that stands for it is ours. The host sends the volume in every activity
once its row settings are wanted (`D1_AH_SCRIPTS_HOP_ONS`).

- after `strike_tracker_tracker.show_arena()` in phase 5: off `t_kv_10`, `t_kv_20`, `t_kv_30`, `t_kv_40`, `t_kv_50`, `t_kv_60`, `t_kv_70`, `t_kv_80`, `t_kv_90`, `t_kv_100`, `t_kv_110`, `t_kv_120`, `t_kv_130`, `t_kv_140`, `t_kv_150`, `t_kv_160`, `t_kv_170`, `t_kv_180`, `t_kv_190`, `t_kv_200`, `t_kv_210`, `t_kv_220`, `t_kv_230`, `t_kv_240`, `t_kv_250`, `t_kv_260`, `t_kv_270`
- after `sleep_until(pf_carry_initial.used())` in phase 5: off `t_kv_center`
- after `sleep_until(strike_tracker_tracker.boss_cleared())` in phase 5: off `t_kv_stairs`
- not ordered, moving kill zones, swept in time with the lasers: a mechanic our script does not run: `t_kv_10` on, `t_kv_20` on, `t_kv_30` on, `t_kv_40` on, `t_kv_50` on, `t_kv_60` on, `t_kv_70` on, `t_kv_80` on, `t_kv_90` on, `t_kv_100` on, `t_kv_110` on, `t_kv_120` on, `t_kv_130` on, `t_kv_140` on, `t_kv_150` on, `t_kv_160` on, `t_kv_170` on, `t_kv_180` on, `t_kv_190` on, `t_kv_200` on, `t_kv_210` on, `t_kv_220` on, `t_kv_230` on, `t_kv_240` on, `t_kv_250` on, `t_kv_260` on, `t_kv_270` on
- not ordered, on when the party arrives, but whether somebody can then stand in it is not known: `t_kv_stairs` on, `t_kv_center` on

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `strike_tracker_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `strike_tracker: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

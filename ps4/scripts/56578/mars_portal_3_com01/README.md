<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mars_portal_3_com01: the project's own The Undying Mind script, Taken King rework (build 56578)

BullShcript source for the reworked The Undying Mind (world `mars_portal_3_com01`; activity 77 and the playlist
and Nightfall activities that name the same world). It is **ours**, written for this project from the rows of the
content export alone, the way the folders beside it were (read `../cosmo_portal_2/README.md` for the method). It
is not Bungie's script and nothing here is copied from one (the activity host starts it with its own start-only stub, the "start-only stub; the scripts do not drive the lifetime" path in tools/script-host). Its encounters are its own: only the order of the
phases comes from the base strike's folder, `../mars_portal_3`. Load it with
`D1_SCRIPTS_DIR_FOR=mars_portal_3_com01=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no client and no
player. Nothing here says the strike works in game.

## Provenance

Labels: **row** = a row of the 56578 content export; **ours** = an arrangement we chose; **inferred** = a reading
of ours with the way to confirm it; **open value** = a number no row gives, a placeholder of ours. **There is no
live capture for this world.** The start and the order of the phases are **inferred** from the base strike
(`../mars_portal_3`), whose recordings start in the lower garden and end in the Hypogeum: the rows here have the same
phases, and give no order themselves. No community source was consulted.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The rework's names are the pattern of its neighbours
(`mars_portal3_activity_com01`, `enc_<region>_portal3_com01`; found by hashing; each encounter sits in the slice set of
the region its name carries). The world's own group is `0xf29221f5`, not `story_common`'s.

| Bundle | Group id | What it holds |
|---|---|---|
| `mars_portal3_activity_com01` | `0x0423ef61` | the six phase rows (type 60), their objectives, triggers and volumes |
| `enc_hypogeum_portal3_com01` | `0xd50aa1c1` | the Hypogeum: entry, the Vex and Taken at the gate, the boss and its polyp groups (250 rows) |
| `enc_lowergarden_portal3_com01` | `0x0a9e846d` | the lower garden: Vex, harpies, Taken, polyps, blight bosses (506 rows) |
| `enc_uppergarden_portal3_com01` | `0xf61961aa` | the upper garden: the climb, the exterior, the cyclops, the interior and the necromancer (515 rows) |
| `mars_portal3_audio_com01` | `0x9c8b7f92` | dialogue and audio (not scripted) |

Not scripted: the penthouse and atrium ambient layers (`0x9c231daf`, `0x01b383f2`) and the shared ones. Regions:
`hypogeum` (slice set 88), `lowergarden` (104), `uppergarden` (200). `phase_upper_uppergarden` has no region of its own
in the export (its name did not match a slice set's region in our name search); it is placed in `uppergarden` (inferred).

## Phases

| # | Phase row | Region | Objectives (rows) and flow |
|---|---|---|---|
| 1 | `phase_lowergarden` | `lowergarden` | `pf_objective_lower`, `_lower_gate`, `_lower_taken_kill`, `_lower_taken_polyps`, `_lower_taken_boss`, then `_upper` (a trigger bound to the phase's location `uppergarden`) |
| 2 | `phase_uppergarden` | `uppergarden` | `pf_objective_gate` (goto, own volume); the climb's squads ride with the walk (ours); the phase ends at the gate whether or not they are down |
| 3 | `phase_upper_uppergarden` | `uppergarden` | `pf_objective_kill` (the exterior), `_cyclops`, `_taken_int` (goto, own volume), `_taken_necro` (the interior) |
| 4 | `phase_hypogeum` | `hypogeum` | `pf_objective_gate` (goto, own volume); the entry squads ride with the walk (ours); the phase ends at the gate whether or not they are down |
| 5 | `phase_boss` | `hypogeum` | `pf_objective_kill_a`: the boss intro, the polyp groups, then the boss (`sq_boss`, hydra member) |
| 6 | `phase_end` | `hypogeum` | no rows: `set_activity_complete()`; `end_game(30)` |

Which squads go with which objective, the order inside a phase, and that the encounter's volumes (`pt_*`) gate the
fights in the order of their names are **ours** (the rows give none). The Vex and Taken variants of each room are
both played (the phase's objectives name the Taken ones, `*_taken_*`; the rest are plain). Start: the lower garden,
where the base strike's recordings start.

A phase whose objective ends at a place (a player trigger row) ends when the party reaches that place and does not also wait for the fight beside it (the fight keeps running on its own thread); the rule is ours, inferred from the objective ending in a trigger row and from a tester's run.

Replay (script seconds, from the test): `phase_lowergarden` begins at 0, `phase_uppergarden` 406,
`phase_upper_uppergarden` 428, `phase_hypogeum` 761, `phase_boss` 783, `phase_end` 1008, `activity_complete` at about
1008 s with 59 assists. 250 declared members all bind to a row of their bundle with the row's type; "is not a row" count: 0.

## Values that are not content rows

- 15 s: how long an objective's lines may hold it (open value, placeholder of ours); 30 s: how long a boss's
  `is_alive()` is waited on before its death is (ours); `end_game(30)` follows the #506 scripts' usage, unverified (e.g. cosmo_portal_2, which this folder follows).
- 120 s: how long the opening waits for somebody at the gate once the lower garden is cleared (ours, as in the base strike).
- Test budgets (assist 20 s, 7200 s limit) are ours.
- No hard wipe is armed (`@hard_wipe()` appears nowhere): retail's flags are unknown.

## Not written (open items)

- Doors other than the four of the upper garden (devices `d_*`, objects `o_*door*`, the phase bundle's `lower_garden_door` row), the Vex clouds, warp
  gate, titan spawn-in and hop-ons of the Hypogeum, the blight and polyp prefabs, the turrets' prefabs, the
  containment wall, the boss chest (`o_boss_chest`), the nightfall controller, the AI objectives, the squad groups
  (the rows list no children), the kill volumes, the mines and ammo props, the dialogue triggers of the audio bundle.
- The phase bundle's location `phase_boss.hypogeum` is declared or ignored, not used. The objectives' own nav points are shown (an objective whose bundle has a `_nav_point` row uses the `*_nav.esu` class of its kind, which shows the waypoint while the objective is active and clears it when it is done).
- Whether the rework starts and goes on as the base strike does (see Provenance).

## Run it

```sh
node --test test/strikes_redux_com01.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `mars_portal_3_com01.json`. In the lab,
`D1_SCRIPTS_DIR_FOR=mars_portal_3_com01=<this folder>` (one world per run, in the profile's `[sidecar]` section) and
`D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 77.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mars_portal_3_com01_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mars_portal_3_com01: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

## A party already past the spot (ours)

Ours: phase 1 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phases 1, 2, 3 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- start of the activity: `lower_garden_door`
- after `pf_objective_lower_taken_kill.announce()` in `phase_lowergarden`: `d_original_door`, `d_taken_door`, `o_lowergarden_door`
- after `pf_objective_lower_taken_boss.announce()` in `phase_lowergarden`: `d_door_hypogeum`, `d_door_lowergarden`

<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mars_portal_1_com01: the project's own Dust Palace script, Taken King rework (build 56578)

BullShcript source for the reworked Dust Palace (world `mars_portal_1_com01`; activity 75 and the playlist and
Nightfall activities that name the same world). It is **ours**, written for this project the way the folders
beside it were (`cosmo_portal_2`, `mars_portal_1`, `mars_portal_2`, `venus_portal_2`; read
`../cosmo_portal_2/README.md` for the method). It is not Bungie's script and nothing here is copied from
one (the activity host starts it with its own start-only stub, the "start-only stub; the scripts do not drive the lifetime" path in tools/script-host). Load it with
`D1_SCRIPTS_DIR_FOR=mars_portal_1_com01=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no client and no
player. Nothing here says the strike works in game.

## Provenance

Labels: **row** = a row of the 56578 content export; **ours** = an arrangement we chose; **inferred** = a reading
of ours with the way to confirm it; **open value** = a number no row gives, a placeholder of ours. **There is no
live capture for this world**: the order of phases comes from the phase rows' own names alone and every flow below
is **ours** or **inferred** from row names. No capture is cited and no community source was consulted.

## Reuse of our own base script

The reworked world's phase bundle holds the same nine phase rows (`phase00`..`phase08`) as `mars_portal_1`, and
every row of the base world's phase and encounter bundles is also a row here (the rework only adds; the diff is
by row name and type). So the root, the nine phases, the objective, goto and door classes and the three
encounters' structure and flow are `../mars_portal_1/`'s, renamed (reuse of our own script). What the rework adds
is written on top of that (the objectives that have a `_nav_point` row use the `*_nav.esu` classes, and `phase00` announces `pf_tv_entrance` at once, as in `mars_portal_1`):

| What the rows add | Where it is written |
|---|---|
| `phase03.pf_atrium_kill_vex_turrets` (objective, nav point, `_squad`) | `mars_portal_1_com01_mission4.esp` runs it after the second kill objective; the encounter's `sq_atrium_turret_vex` (inferred from the name) is its fight |
| `phase05.pf_kill_taken_penthouse`, `phase05.pf_kill_vex_penthouse` | `mars_portal_1_com01_mission6.esp`: the Taken squads of the foyer and third gate, then the Vex squads of the foyer and the reactor room (the split is inferred from the squad and AI objective names, `obj_foyer_taken`, `obj_gate_taken`, `obj_foyer_vex`, `obj_reactor_vex`) |
| the Taken squads of the atrium, penthouse and courtyard encounters (their top-level squads; not the blight prefabs' own) | played in the fights of the existing objectives, next to the base's Cabal squads (both sets are rows; which of the base's squads the rework dropped is not known: open) |

## Bundle names

Every group id of the export is the FNV-1 of a file name. The rework appends `_com01` to the base world's names
(found by hashing; each encounter sits in the slice set of the region its name carries, which is the check that the
match is not a coincidence):

| Bundle | Group id | What it holds |
|---|---|---|
| `mars_portal1_activity_com01` | `0x2096f353` | the nine phase rows (type 60), their objectives, triggers and volumes |
| `enc_atrium_portal1_com01` | `0x1fc59631` | the atrium (office, two gates, upper and lower atrium) |
| `enc_penthouse_portal1_com01` | `0xb3175896` | the penthouse |
| `enc_courtyard_portal1_com01` | `0xe577a382` | the courtyard and the last gate |
| `mars_portal1_audio_com01` | `0x66ee139c` | dialogue and audio (not scripted) |

Regions are the base world's: `downtown` (slice set 48), `penthouse` (136), `courtyard` (40).

## Phases (row names; order by the number in the name)

`phase00`, `phase01`, `phase02`, `phase03` in `downtown`; `phase04`, `phase05` in `penthouse`; `phase06`, `phase07`,
`phase08` in `courtyard` (region per phase: the base world's reading, inferred). The start is `downtown`; the
client's activity table gives this world a stand-in start (slice set 0), so the script's `@start_slice` is the
base world's, inferred, and the lab should show it.

Replay (script seconds, from the test): `phase01` begins at 84, `phase02` 257, `phase03` 277, `phase04` 505,
`phase05` 588, `phase06` 857, `phase07` 1002, `phase08` 1067, `activity_complete` at about 1173 s with 56 assists
(nearly all assist waits of 20 s where a player would be the real wait). 200 declared members all bind to a row of
their bundle with the row's type; "is not a row" count: 0.

## Values that are not content rows

- 15 s: how long an objective's lines may hold it (open value, placeholder of ours).
- `end_game(30)`: follows the #506 scripts' usage, unverified (e.g. cosmo_portal_2, which this folder follows).
- Test budgets (assist 20 s, 7200 s limit) are ours.
- The order of squads within a phase and which squads go with which objective: ours (the rows say neither).
- No hard wipe is armed (`@hard_wipe()` appears nowhere): retail's flags are unknown.

## Not written (open items)

- Taken blight and polyp prefabs, the Vex cloud squads (`pf_*_vex_cloud`), the Taken turret prefab, the mines and
  ammo props, the AI objectives (`obj_*`, new: `*_taken` and `*_vex` variants), the squad groups (the rows list
  no children), the firing areas, the new triggers and volumes (`pt_office_start_faction_fight`,
  `pt_atrium_door_ambush`, `pt_atrium_taken_fallback`, `pt_atrium_vex_door_ambushers`), the kill volumes.
- Of the Vex squads only `sq_atrium_turret_vex` and the penthouse and reactor ones are played; the rest (the
  office and atrium Vex) are not, and whether the Taken and Vex are variants chosen per run or a second wave is open.
- Everything the base README lists as not written (the Cabal drop path, the psion AI's destruction, dialogue).
- The atrium bundle sits in slice set 0 (region `atrium`), not in 48 (`downtown`), where the phases that use it
  begin: offline this does not matter; in game the lab should show whether the atrium's squads are served in 48.

## Run it

```sh
node --test test/strikes_redux_com01.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `mars_portal_1_com01.json`. The test compiles the folder (no
errors), checks that every declared member is a row of its bundle with the row's type, then replays from phase 0
with an assist of 20 s and expects the nine phases once each, in order, `activity_complete` and `ended`, no failed
thread and every assist logged. The same file runs the other three worlds of this batch.

In the lab, `D1_SCRIPTS_DIR_FOR=mars_portal_1_com01=<this folder>` (one world per run, in the profile's
`[sidecar]` section) and `D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 75.

## The door consoles (ours)

Each of the four doors has a console (rows `pf_io_door<n>` in its encounter's bundle) whose object carries the identifier
of the door objective's own object (rows). The script offers it, then starts the door's fight (doors 1 and 2: the fight
follows the use; doors 3 and 4: the use follows the fight before it). That order, and what a use starts, are our reading.
What shuts and opens the ways is **not known**: after doors 1, 2 and 4 the script removes only the console's object; the
atrium's `o_dummy_door1` and `o_dummy_door2` rows are never created, and door 4 has no such row. For door 3 the script
moves `o_dummy_door3` from 0 to 1, as recorded; deleting it left the shutter shut in the game. A tester's
run saw a shutter closed in phase00 and the first door's volume never reached, so phase00 does not wait on it.
Stand-ins (ours), so that no console is a dead end: a console counts as used after 180 s, and phase00's two arrival volumes
are waited on 30 s each once the party is at the entrance. Fights and walks have no limit.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mars_portal_1_com01_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mars_portal_1_com01: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

## A party already past the spot (ours)

Ours: phases 1, 3, 5 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phase 6 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- start of `phase00`: `o_dummy_dn_ele_door_nw`, `o_dummy_dn_ele_door_se`, `o_dummy_door_atrium_to_dt_portal`, `o_dummy_up_ele_door_sw`
- start of `phase01`: `o_dummy_door1`, `o_dummy_door2`

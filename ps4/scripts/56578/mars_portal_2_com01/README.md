<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mars_portal_2_com01: the project's own Cerberus Vae III script, Taken King rework (build 56578)

BullShcript source for the reworked Cerberus Vae III (world `mars_portal_2_com01`; activity 76 and the playlist and
Nightfall activities that name the same world). It is **ours**, written for this project the way the folders
beside it were (read `../cosmo_portal_2/README.md` for the method). It is not Bungie's script and nothing here is
copied from one (the activity host starts it with its own start-only stub, the "start-only stub; the scripts do not drive the lifetime" path in tools/script-host). Load it with
`D1_SCRIPTS_DIR_FOR=mars_portal_2_com01=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no client and no
player. Nothing here says the strike works in game.

## Provenance

Labels: **row** = a row of the 56578 content export; **ours** = an arrangement we chose; **inferred** = a reading
of ours with the way to confirm it; **open value** = a number no row gives, a placeholder of ours. **There is no
live capture for this world**: the order of phases comes from the phase rows' own names (the number at the front)
and every flow below is **ours** or **inferred** from row names. No capture is cited and no community source was
consulted.

## Reuse of our own base script

The reworked world renames its phase rows with a `_com01` suffix (`phase00_mesa_garage_com01`..
`phase06_postgame_wrapup_com01`); apart from that suffix (and a few new rows), every row of the base
world's phase bundle is here with the same name and type, and every row of the base encounter bundles too (the
rework only adds). So the root, the seven phases, the classes and the three encounters' structure and flow are
`../mars_portal_2/`'s, renamed (reuse of our own script). The rework's additions are written on top:

| What the rows add | Where it is written |
|---|---|
| `phase02_..._com01.pf_obj_taken_outpost_kill_majors` (objective, nav point, `_squad`) | `mars_portal_2_com01_mission3.esp` runs it after the push; the outpost's Taken squads (garage, tower, platform, two waves with their majors, snipers) are its fight |
| `phase03_..._com01.pf_obj_gatehouse_arena_scan` and `pf_obj_gatehouse_arena_boss`, nav point `np_obj_lure_first` | `mars_portal_2_com01_mission4.esp` runs scan then boss after the arena kill objective; the scan waits on the three lure triggers (`pt_lure_gatehouse_arena_1..3`) with a Taken stage after each (stage1..3), the boss is the Taken gate lord (`sq_taken_gatehouse_arena_boss`, actor member); reading of the names, inferred |
| the Taken cave squads of `enc_gatehouse_portal2_com01` (top-level ones; not the blight prefabs' own) | played after the base's Cabal cave squads, in five fights (entrance and snipers, the pit, the platform, the back and beast, the exit with its two Vex squads) |
| the tank's Taken squads in `enc_tank_portal2_com01` (and a Cabal boss-room defenders squad) | the staging and repair fights, ending with the boss room's squads before the commander is waited on |

Both the Cabal squads of the base and the Taken ones are rows; which of the base's the rework dropped is not
known, so both are played (open: the lab should show whether the rework replaced them).

## Bundle names

The rework appends `_com01` to the base world's bundle names (found by hashing; each encounter sits in the slice
set of the region its name carries):

| Bundle | Group id | What it holds |
|---|---|---|
| `mars_portal2_activity_com01` | `0x081b2662` | the seven phase rows (type 60), their objectives, triggers and volumes |
| `enc_gatehouse_portal2_com01` | `0xe27c54a3` | the cave of the first phase (also the Taken cave) |
| `enc_gatehouse_outer_portal2_com01` | `0x0d4148af` | the outpost, the arena |
| `enc_tank_portal2_com01` | `0x5abf636c` | the tank: staging and repair bay |
| `mars_portal2_audio_com01` | `0x78ea7633` | dialogue and audio (not scripted) |

Regions are the base world's: `mesa` (slice set 112), `gatehouse_outer` (80), `tank` (184).

## Phases (row names; order by the number in the name)

| # | Phase row | Region |
|---|---|---|
| 1 | `phase00_mesa_garage_com01` | `mesa` |
| 2 | `phase01_gatehouse_outer_goto_com01` | `gatehouse_outer` |
| 3 | `phase02_gatehouse_outer_outpost_com01` | `gatehouse_outer` |
| 4 | `phase03_gatehouse_outer_tank_com01` | `gatehouse_outer` |
| 5 | `phase04_tank_goto_com01` | `tank` |
| 6 | `phase05_tank_commander_com01` | `tank` |
| 7 | `phase06_postgame_wrapup_com01` | `tank` (sets `set_activity_complete()`; `end_game(30)`) |

Region per phase: the base world's reading, inferred. The start is `mesa`; the client's activity table gives this
world a stand-in start (slice set 0), so the script's `@start_slice` is the base world's, inferred.

Replay (script seconds, from the test): `phase01` begins at 231, `phase02` 255, `phase03` 577, `phase04` 808,
`phase05` 831, `phase06` 1102, `activity_complete` at about 1103 s with 52 assists. 191 declared members all bind
to a row of their bundle with the row's type; "is not a row" count: 0.

## Values that are not content rows

- 15 s: how long an objective's lines may hold it (open value, placeholder of ours); 30 s: how long a boss's
  `is_alive()` is waited on before its death is (ours); `end_game(30)` follows the #506 scripts' usage, unverified (e.g. cosmo_portal_2, which this folder follows).
- Test budgets (assist 20 s, 7200 s limit) are ours.
- The order of squads within a phase and which squads go with which objective: ours (the rows say neither). That the
  scan's three lure triggers each bring one stage is inferred from the names.
- No hard wipe is armed (`@hard_wipe()` appears nowhere): retail's flags are unknown.

## Not written (open items)

- The Taken blight, polyp and turret prefabs, the vex clouds, the mines and ammo props, the lure objects, the cliff
  volumes' use, the AI objectives (`obj_*_taken`), the squad groups (the rows list no children), the kill volumes.
- Everything the base README lists as not written (the repair bay's hop-ons, the anti-camp squad, dialogue).

## Run it

```sh
node --test test/strikes_redux_com01.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `mars_portal_2_com01.json`. In the lab,
`D1_SCRIPTS_DIR_FOR=mars_portal_2_com01=<this folder>` (one world per run, in the profile's `[sidecar]` section) and
`D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 76.

## The consoles and the waits (ours)

The mesa garage's console (rows `pf_obj_mesa_garage_placement`, bundle `77e0c26a`) is offered as phase00 begins; its use
opens the gatehouse door and starts the cave (our reading: the export links no squad and no door to it). Stand-ins (ours), so that a console is no
dead end: it starts by itself 45 s after the party is at the garage, or 180 s after the announce if the garage's monitor
never reports; the outpost console and the loot pickup are waited on for 180 s. No wait on a squad or a boss has a limit,
and the waits on the player walking somewhere have none either. Whether the gatehouse door is the cave's entrance or exit
is not in the data. The 180 s also runs out while a working monitor has not seen anyone yet, so the cave can start before
a slow party arrives.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mars_portal_2_com01_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mars_portal_2_com01: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

## A party already past the spot (ours)

Ours: phase 2 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phases 1, 3, 4 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

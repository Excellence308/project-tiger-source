<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# venus_portal_2_redux: the project's own Winter's Run script, Taken King rework (build 56578)

BullShcript source for the reworked Winter's Run (world `venus_portal_2_redux`; activity 88 and the playlist and
Nightfall activities that name the same world). It is **ours**, written for this project the way the folders
beside it were (read `../cosmo_portal_2/README.md` for the method). It is not Bungie's script and nothing here is
copied from one (the activity host starts it with its own start-only stub, the "start-only stub; the scripts do not drive the lifetime" path in tools/script-host). Load it with
`D1_SCRIPTS_DIR_FOR=venus_portal_2_redux=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no client and no
player. Nothing here says the strike works in game.

## Provenance

Labels: **row** = a row of the 56578 content export; **ours** = an arrangement we chose; **inferred** = a reading
of ours with the way to confirm it; **open value** = a number no row gives, a placeholder of ours. **There is no
live capture for this world**: the order of phases comes from the phase rows' own names and every flow below is
**ours** or **inferred** from row names. No capture is cited and no community source was consulted.

## Reuse of our own base script, and where the rows differ

The structure (root, eight phases, objective, door and coffin classes, four encounters) is `../venus_portal_2/`'s,
renamed (reuse of our own script). The reworked world's rows differ from the base's in ways the scripts follow:

- Phase rows carry a `_redux` suffix, and two are renamed: `phase_dock_objective01` is `phase_dock_objective1_redux`
  and `phase_technogod_objective02` is `phase_technogod_objective_redux`. The phase bundle is the world's own group
  `venus_portal_2_redux` (the base's was `portal_2_activity`).
- Each room's squads exist in three faction variants (`_fallen`, `_vex`, `_taken`). The base's plain squads in the
  Thieves' Den, the back of the dock and the Technogod are gone (`sq_bottom01`, `sq_snipers`, `sq_bottom_hydra`,
  `sq_ledge_*` hydra and cloud, `sq_center`, `sq_ledge01..03`, `sq_lower01`, `sq_drop01/02`, the tier-two servitor and
  captains, `tv_bottom_hydra`, `pt_bottom_hydra`): the three encounter files that named them are rewritten on the
  new rows. The dock encounter only gained rows, so its base fights stand and the new squads are added.
- The phase rows name only Fallen and Taken objectives, so the **Fallen and the Taken variants are played and the Vex
  variants are not written** (open: whether the variant is chosen per run, or the Vex are a third wave).
- New objectives: `phase_technogod_objective_redux.pf_kill_taken` (after `pf_kill_fallen`) and
  `phase_technogod_boss_redux.pf_summon_taken_boss` and `pf_kill_taken_boss` (after `pf_kill_archon`; the Taken boss
  is `sq_boss_taken` with its ultra captain member; the rows have one soul coffin, so the same volume answers; inferred).
  New triggers `pt_big_bottom` and `pt_spawn_hall` gate the Thieves' Den. Six hover bikes (`sq_pike[0..5]`) are placed
  with the back of the dock.

## Bundle names

The rework appends `_redux` to the base world's encounter names (found by hashing; each encounter sits in the slice
set of the region its name carries):

| Bundle | Group id | What it holds |
|---|---|---|
| `venus_portal_2_redux` | `0xcdf2d9b1` | the eight phase rows (type 60), their objectives, triggers and volumes |
| `enc_thieves_den_portal2_redux` | `0x303a4fc4` | the Thieves' Den |
| `enc_fallen_dock_portal2_redux` | `0xbe11abb8` | the dock: clear, door terminal, defend |
| `enc_baby_dock_portal2_redux` | `0xbf405526` | the back of the dock |
| `enc_technogod_portal2_redux` | `0xd2503051` | the Technogod: first fight, the coffin, the Archon |

Regions are the base world's: `baby_shat` (slice set 24), `dock` (48), `technogod` (176).

## Phases (row names; order by the base world's reading of the same names)

| # | Phase row | Region |
|---|---|---|
| 1 | `phase_thieves_den_goto_redux` | `baby_shat` |
| 2 | `phase_dock_goto_redux` | `dock` |
| 3 | `phase_dock_objective1_redux` | `dock` |
| 4 | `phase_dock_defend_redux` | `dock` |
| 5 | `phase_technogod_goto_redux` | `technogod` |
| 6 | `phase_technogod_objective_redux` | `technogod` |
| 7 | `phase_technogod_boss_redux` | `technogod` |
| 8 | `phase_technogod_outro_redux` | `technogod` (`set_activity_complete()`; `end_game(30)`) |

Region per phase: the base world's reading, inferred. The start is `baby_shat`; the client's activity table gives this
world a stand-in start (slice set 0), so the script's `@start_slice` is the base world's, inferred.

A phase whose objective ends at a place (a player trigger row) ends when the party reaches that place and does not also wait for the fight beside it (the fight keeps running on its own thread); the rule is ours, inferred from the objective ending in a trigger row and from a tester's run of this strike. The figures below predate it (the goto phases now end earlier, so the later times are shorter) and are not recomputed.

Replay (script seconds, from the test): `phase_dock_goto_redux` begins at 23, `phase_dock_objective1_redux` 214,
`phase_dock_defend_redux` 299, `phase_technogod_goto_redux` 544, `phase_technogod_objective_redux` 648,
`phase_technogod_boss_redux` 854, `phase_technogod_outro_redux` 1026, `activity_complete` at about 1029 s with
49 assists. 189 declared members all bind to a row of their bundle with the row's type; "is not a row" count: 0.

## Values that are not content rows

- 15 s: how long an objective's lines may hold it (open value, placeholder of ours); 30 s: how long a boss's
  `is_alive()` is waited on before its death is (ours); `end_game(30)` follows the #506 scripts' usage, unverified (e.g. cosmo_portal_2, which this folder follows).
- Test budgets (assist 20 s, 7200 s limit) are ours.
- The order of squads within a phase and which squads go with which objective: ours (the rows say neither).
- No hard wipe is armed (`@hard_wipe()` appears nowhere): retail's flags are unknown.

## Not written (open items)

- The Vex variants of every room, the Vex tokens, the skiffs' flight and the cheese-skiff volume, the AI objectives,
  the squad groups (the rows list no children), the props (mines, polyps, stains, candy objects), the kill volumes.
- Everything the base README lists as not written.

## Run it

```sh
node --test test/strikes_redux_com01.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `venus_portal_2_redux.json`. In the lab,
`D1_SCRIPTS_DIR_FOR=venus_portal_2_redux=<this folder>` (one world per run, in the profile's `[sidecar]` section) and
`D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 88.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `venus_portal_2_redux_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `venus_portal_2_redux: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

## A party already past the spot (ours)

Ours: phase 1 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phases 2, 3 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- after `pf_kill_taken_boss.announce()` in `phase_technogod_boss_redux`: `d_zerog`

## Volume switches taken from a recording of the original

Kill, damage and respawn zones (trigger groups), written by `tools/script-host/tools/strike-gen/recorded.mjs`, each with its
volume. The switch is recorded; the moment of ours that stands for it is ours. The host sends the volume in every activity
once its row settings are wanted (`D1_AH_SCRIPTS_HOP_ONS`).

- phase 7, `main`: on `phase_technogod_boss_redux.tg_boss_fight_respawn`
- after `sleep_until(enc_technogod_portal2_redux.taken_boss_dead())` in phase 7: off `t_kv_sphere_top`, `t_kv_sphere_mid`, `t_kv_sphere_low`, `t_kv_sphere_bottom`
- not ordered, on when the party arrives, but whether somebody can then stand in it is not known: `t_kv_sphere_top` on, `t_kv_sphere_mid` on, `t_kv_sphere_low` on, `t_kv_sphere_bottom` on

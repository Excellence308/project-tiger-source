<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# strike_dolphin_dlc03: the project's own The Will of Crota script (build 56578)

BullShcript source for the strike The Will of Crota (world `strike_dolphin_dlc03`; activity 561 and the weekly, nightfall and playlist strike activities that name the same world). It is **ours**: written for this
project from the rows of the content export (the live capture, Xbox 360, build 51539, of the original world of this strike, `cosmo_portal_2`, is applied by analogy, see below). It is not
Bungie's script and nothing here is copied from one. There is no other script for this world: the
activity host starts it with its own start-only stub (the 'start-only stub; the scripts do not drive the lifetime' path in `tools/script-host`). It is the strike's own folder: load it
with `D1_SCRIPTS_DIR_FOR=strike_dolphin_dlc03=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no
client and no player. Nothing here says the strike works in game.

## Layout

| Path | What it is |
|---|---|
| `es/strike_dolphin_dlc03/strike_dolphin_dlc03.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/strike_dolphin_dlc03/strike_dolphin_dlc03/strike_dolphin_dlc03_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/strike_dolphin_dlc03/strike_dolphin_dlc03/enc_*.es`, `strike_*.es` | one file per encounter bundle, named for its bundle (squads, objects, the encounter's flow) |
| `es/strike_dolphin_dlc03/*.esu` | small classes for rows that come in groups (the phase objective and its variants) |

## The binder is written from the rows

The world's own group (`0xf29221f5` (a group of 20 rows; its name was not found among the names tried)) holds the lifetime, the lifetime
timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`. No script of this folder is its script.
The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle
0xf29221f5`. Nothing about the binder is stored in this repository, and no other file is needed to
load this folder (the shared binders of `D1_SCRIPTS_DIR` are not required, but harmless when set).

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = a live capture:
the live capture (Xbox 360, build 51539) of the **original** world of this strike, `cosmo_portal_2`, is applied here by analogy and is labelled _capture of the original world, applied by analogy_ (the Taken King rework may differ). Nothing is captured of this reworked world itself; **ours** = an arrangement we
chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row
or source gives, a placeholder of ours.

**The order is the number in the phase rows' names; the original world's capture agrees with it where it has a counterpart (analogy only).** The nine phase rows are `phase00` to `phase07` and `phase03_trans`; the order is the number in their names, and what each holds agrees with the project's own `cosmo_portal_2` script (the same objective names `obj_r1_s2_strike2_phase0N_mM`, dome C's central console, the scan codes, the dialogue volumes, the awakening volume), which is read as an analogy and never as a capture of this world; the live capture of the original world (`cosmo_portal_2`) is the same kind of analogy. `phase03_trans` has no number to place it by: it holds a player trigger with no volume row (`pt_array`) and a location row `array`, so it is read as the transition at the array and placed **after `phase03`**, whose second objective goes to the same location. Placing it before `phase03` is not excluded by the rows, and the original world has no counterpart of it in its capture, so its place is still unconfirmed. The title is the activity table's ("The Will of Crota", the same title as `cosmo_portal_2`'s), not ours.

**No community source was consulted.** The brief for this script named no mechanic from the community and no page was read, so no mechanic or number is cited to the community. Every flow
below is read from row names and is labelled ours or inferred. A reviewer with the
D1 pages can compare the flows with the strike as it was played; where they differ, the pages win.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the
export's 49 bundle hashes; 28 match a name (the patterns tried and the hit rate are below), and the rest (ambient, public-event and object bundles, the empty ones and one audio bundle at most) hold neither a phase row nor an encounter of the strike. Six are the strike's own:

| Bundle | Group id | What it holds |
|---|---|---|
| `strike_dolphin_dlc03` | `0xb70dc6f3` | the nine phase rows (type 60), their objectives, triggers and volumes (110 rows) |
| `enc_dolphin_dome_c_dlc03` | `0x7c0c3adf` | dome C: the Fallen ground floor, the majors, the dropships and drop squads, the Hive of the array, the trash and the basement's Hive (395 rows) |
| `enc_dolphin_dome_hive_dlc03` | `0xf4ebf7bc` | the Hive dome: the ground, the hillside, the Fallen of the hill, the witch with five doppelgangers, the adds' waves and the last boss (569 rows) |
| `enc_dolphin_array_dlc03` | `0x40852929` | the array (slice set 0): two Fallen overwatch squads, two Hive brawl squads and the Hive interior (21 rows) |
| `strike_dolphin_boss_chest` | `0x78f5fe34` | the boss chest: one object row (not scripted) |
| `strike_dolphin_audio` | `0x617e690d` | dialogue and audio sequences (12 rows, not scripted) |

The encounters are named `enc_dolphin_<region>_dlc03` (the strike's short name, then the region, then the DLC tag: the pattern of the Taken King strikes of #511 with the short name first), the phase bundle is the world's own name `strike_dolphin_dlc03`, the audio bundle `strike_dolphin_audio` (short name only) and the chest `strike_dolphin_boss_chest`. The #506 scripts' `<world>_activity` pattern hit none. Hit rate for the strike's own bundles: 6 of 6 once the pattern was found (the standard patterns missed the encounters because of the infix); 28 of the 49 bundles have a name in all. Each encounter bundle sits in the slice set of the region its name carries (array 0, dome C 72, Hive dome 80: `dome_c` and `dome_hive` are the FNV-1 of the names whose hashes the export gives as the regions of slice sets 72 and 80, as in `cosmo_portal_2`), which is the check that the match is not a hash coincidence. the other bundles of the export are the public-space and ambient bundles of the slice sets this world shares with other strikes (their `enc_<region>_amb1`, `_loot` and `_materials` bundles and the unnamed encounters of regions this strike's phases never name); that reading is not checked bundle by bundle.

## Phase to encounter mapping

Order is the number in the phase rows' names, the transition phase excepted (above); the live capture of the original world (`cosmo_portal_2`, Xbox 360, build 51539) agrees with the order by analogy only. Which squads belong to which phase of dome C is ours, set by analogy with `cosmo_portal_2` (the encounter of this world has other squads, so the assignment is not copied).

| # | Phase row | Region (slice set) | Encounter bundle | The phase |
|---|---|---|---|---|
| 1 | `phase00` | `dry_sea` (88) | none | goto dome C (volume) |
| 2 | `phase01` | `dome_c` (72) | `enc_dolphin_dome_c_dlc03` | the ground floor's Fallen in four rounds, then the party upstairs and at the central console |
| 3 | `phase02` | `dome_c` (72) | `enc_dolphin_dome_c_dlc03` | the scan codes, the door, the phase-two squads, then the two majors |
| 4 | `phase03` | `dome_c` (72) | `enc_dolphin_dome_c_dlc03` | the three Fallen dropships' drop squads, the Hive of the array at its volume, then a goto bound to the `array` location |
| 5 | `phase03_trans` | `array` (0) | `enc_dolphin_array_dlc03` | the array's squads at the spawn volume; the player trigger bound to the `array` location |
| 6 | `phase04` | `dome_c` (72) | `enc_dolphin_dome_c_dlc03` | the last squad, the Hive and Fallen trash at the two trash volumes, the basement's Hive, then the way to the dome |
| 7 | `phase05` | `dome_hive` (80) | `enc_dolphin_dome_hive_dlc03` | the ground Hive, the Fallen of the hill and the hillside at their volumes |
| 8 | `phase06` | `dome_hive` (80) | `enc_dolphin_dome_hive_dlc03` | the witch, five doppelganger rounds with the adds' waves, the last boss |
| 9 | `phase07` | `dome_hive` (80) | none | `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions: the start is `dry_sea` (slice set 88), a reading of ours by the analogy of `cosmo_portal_2` (whose capture put the party there): `phase00`'s objective goes to dome C. The activity table's own start for this world is a stand-in (the first private slice set, `array`, 0), which is the region of `phase03_trans` here; the start here replaces it and has not been checked. `phase03_trans` plays in the array because its location row is the array (inferred); `phase04` plays in dome C (inferred: its trash volumes are in dome C's bundle), so a run that follows the order here leaves dome C for the array and comes back: whether `phase03_trans` really sits between `phase03` and `phase04` is **open**. A second open point from the capture of the original world (analogy only): there `phase04`'s objective is active in the array (slice set 0) and the party then goes to the Hive dome (80), not back to dome C (72), so `phase04` here playing in dome C is **open**, and is likely to be the array or a transit to 80.

Replay (script seconds, from the test): `phase00` begins at 0 s, `phase01` 23, `phase02` 192, `phase03` 298, `phase03_trans` 463, `phase04` 505, `phase05` 690, `phase06` 974, `phase07` 1254, `activity_complete` at about 1257 s with 65 assists; nearly all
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
- Which of the Hive and Fallen sets stands where in dome C is ours (the rows say neither): the basement's Hive is placed with `phase04`, the array's Hive with `phase03`.
- The witch's rounds: which squads come with which doppelganger, and the three waves of adds with the rounds (round 1, 3 and 5) and the thralls with round 4, are ours.

## Not written (open items)

- The Fallen dropships' flight (pilots, enter and exit control-point sets) and the Hive ship's commands; the lasers' and blocking grids' behaviour and nutblocks; the shrieker spawn objects; the pheromone and tendril clouds; the ammo drops.
- The squad groups (the rows list no children), the AI objectives (`obj_*` rows of type objective, the witch intro, battle and doppelganger ones among them), the firing areas, the kill volumes, the Ghost prefabs rows of the two scan consoles (`pf_strike_ghost01` in dome C and `pf_strike_ghost02` in the Hive dome: their console objects are written, offered with the objective; a console not used counts as used 45 s after its place is reached, ours).
- The phases' action points and nav points, the dialogue prefab of `phase04` (`pf_md_020_30`) and the dialogue triggers of the audio bundle, the flame sequences, the boss's invincibility and debuff-removal hop-ons, the Hive lock and arena door controller objects, the reinforcement timer, the skiff's four commands, the teleport.
- The boss chest bundle; the countdown-like encounter bindings and objective imports (row type 61) of `phase01` and `phase04`.
- Whether `phase03_trans` sits where it does and where `phase04` plays (above), and whether the strike starts in the dry sea.

## Run it

```sh
node --test test/strikes_last3.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `strike_dolphin_dlc03.json`. The test compiles the folder (no
errors), checks that every declared member is a row of its bundle with the row's type (334 members), then
replays from phase 0 with an assist of 20 s and expects the 9 phases once each, in order,
`activity_complete` and `ended`, no failed thread, no "is not a row" log line (0 in this replay) and every assist logged (65 in this replay). The same test file runs the other
other two strikes of the batch (`strike_oyster`, `strike_lobster`).

In the lab, the sidecar knob `D1_SCRIPTS_DIR_FOR=strike_dolphin_dlc03=<this folder>` (one world per run, set in the profile's `[sidecar]` section; the lab's extra-settings list is itself split on `;`, so pass one entry) and
`D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 561, the same way King's Fall and the Vault of
Glass are loaded; no profile knob names it. Whether it runs in game has not been tried.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phases 1, 4 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phases 2, 3, 4, 5 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Objects placed for a step (ours)

Written by `tools/script-host/tools/strike-gen/objects.mjs`. This replaces anything above that calls these rows not written. The
rows are the content's; that they are made and in which step is ours. Offline only: whether they appear, and whether the client
reports a destroyed one, has not been seen in the game.

- phase 2: `pf_base_siva_tendril_cloud[].o_siva_tendril_cloud` (10)
- phase 4: `pf_array_siva_tendril_cloud[].o_siva_tendril_cloud` (9)
- phase 7: `pf_siva_tendril_cloud[].o_siva_tendril_cloud` (7)

Left out:

- pheromone clouds: the Hive's (the rows of The Wretched Eye name them so) and no row ties one to the enemies a step places (17 rows)
- a laser's behaviour object and blocker: no row switches it off (2 rows)

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `strike_dolphin_dlc03_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `strike_dolphin_dlc03: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

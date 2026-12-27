<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# cosmo_portal_2: the project's own The Will of Crota script (build 56578)

BullShcript source for the strike The Will of Crota (world `cosmo_portal_2`; activity 79 and the weekly and nightfall strike activities that name the same world). It is **ours**: written for this
project from the rows of the content export and the order of the triggers in a live capture. It is not
Bungie's script and nothing here is copied from one (the existing `cosmo_portal_2` is a start-only
stub that names the world and its start slice and nothing else). It is the strike's own folder: load it
with `D1_SCRIPTS_DIR_FOR=cosmo_portal_2=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no
client and no player. Nothing here says the strike works in game.

## Layout

| Path | What it is |
|---|---|
| `es/cosmo_portal_2/cosmo_portal_2.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/cosmo_portal_2/cosmo_portal_2/cosmo_portal_2_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/cosmo_portal_2/cosmo_portal_2/enc_*_portal*.es` | one file per encounter bundle (squads, objects, the encounter's flow) |
| `es/cosmo_portal_2/*.esu` | small classes for rows that come in groups (the phase objective and its variants) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, the FNV-1 of `story_common`) holds the lifetime, the lifetime
timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`. No script of this folder is its script.
The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle
0x4786c0e0`. Nothing about the binder is stored in this repository, and no other file is needed to
load this folder (the shared binders of `D1_SCRIPTS_DIR` are not required, but harmless when set).

## Provenance of each thing

Labels: **row** = a row of the 56578 content export; **capture** = the Xbox 360 (51539) live capture as
already decoded in `ps4/fixtures/56578/activities/sequences/strike-the-will-of-crota.json` (times, slice sets and trigger
group/type/index only, never an incident id: those do not decode in 56578); **ours** = an arrangement we
chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row
or source gives, a placeholder of ours.

**No community source was consulted.** The brief for this script named Destinypedia for the mechanics; the
session that wrote it had no way to read it, so no mechanic or number is cited to the community. Every flow
below is read from row names and capture triggers and is labelled ours or inferred. A reviewer with the
D1 pages can compare the flows with the strike as it was played; where they differ, the pages win.

**Capture trigger indices decode here.** Each trigger marker in the capture is `group/type/index`. For this
strike all 16 trigger markers land, by `index` into the 56578 export's group, on a row of type 29
(a player trigger) whose name fits the order of events (for example an arrival volume right after a slice
change, a boss volume late in the run). That is strong enough to use the triggers' names and times as the
order; it is still a decoding by index of a different build's capture, so each use below says `capture`.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the
export's 53 bundle hashes; 33 match a name, and the rest (ambient, public-event and object bundles, the empty ones and one audio bundle at most) hold neither a phase row nor an encounter of the strike. Four are the strike's own:

| Bundle | Group id | What it holds |
|---|---|---|
| `cosmo_portal2_activity` | `0x7edbc161` | the eight phase rows (type 60), their objectives, triggers and volumes |
| `enc_dome_c_portal2` | `0x5485bb38` | Dome C: the Fallen squads, majors, array and drop squads (236 rows) |
| `enc_dome_hive_portal2` | `0x74d68dd5` | the Hive dome: hillside, the witch and her doppelgangers, the last boss (297 rows) |
| `cosmo_portal2_audio` | `0x63a7c9c8` | dialogue and audio sequences and their triggers (not scripted) |

The names follow the reference notes' own pattern (`cosmo_portal1_activity` / `_audio`, `enc_<region>_portal3`):
the number is the strike's portal number, and the region is the slice set's region name (cracked the same way:
`dry_sea`, `dome_c`, `dome_hive` are the FNV-1 of the names whose hashes the export gives as regions of slice
sets 88, 72 and 80). Each encounter bundle sits in the slice set of the region its name carries, which is the
check that the match is not a hash coincidence (a hit on a name list this size can be one). The remaining bundles are the ambient `enc_<region>_amb1` layers and their `_loot` and
`_materials` bundles, shared object bundles and the world binder; they are the public or ambient layers other
scripts own and are not scripted here.

## Phase to encounter mapping

Order is the number in the phase rows' names (the bundle lists them in no order), checked against the capture:
the phase rows' own triggers fire in this order (`phase01.pt_md_10_40` 88 s, `pt_cue3_start` 96 s,
`pt_objective_start01` and `pt_dome_c_central01` 396 s, `phase02.pt_dialog_70` 452 s,
`phase05..._player_trigger` 857 s, `phase06.pt_awaken_boss01` 1328 s).

| # | Phase row | Region (slice set) | Encounter bundle | The phase |
|---|---|---|---|---|
| 1 | `phase00` | `dry_sea` (88) | none | goto objective, ends in its volume (`_trigger_volume`) |
| 2 | `phase01` | `dome_c` (72) | `enc_dome_c_portal2` | the ground Fallen in four rounds, then the party upstairs and at the central console |
| 3 | `phase02` | `dome_c` (72) | `enc_dome_c_portal2` | the scan codes, the door, the phase-two squads, then the two majors |
| 4 | `phase03` | `dome_c` (72) | `enc_dome_c_portal2` | two ground squads and six drop squads (three Fallen dropships), then a goto bound to the `array` location |
| 5 | `phase04` | `dome_c` (72) | `enc_dome_c_portal2` | the last squad, the Hive and Fallen trash at the two trash volumes (capture 690 s, 740 s), then the dome |
| 6 | `phase05` | `dome_hive` (80) | `enc_dome_hive_portal2` | ground Hive, then the hillside at the capture's volumes (init 825 s, attack01 856 s, hill01 872 s, attack02 1022 s, final hillside 1043 s, boss fight 1052 s) |
| 7 | `phase06` | `dome_hive` (80) | `enc_dome_hive_portal2` | the witch and five doppelganger rounds, then the last boss |
| 8 | `phase07` | `dome_hive` (80) | none | `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions: each phase's `@phase` region is the region name of the slice set the capture shows the party in
when the phase's own triggers fire (stages 88 from 26 s, 72 from 64 s, 80 from 796 s). The start is `dry_sea`
(slice set 88), as the activity table and the capture say. Which of `phase02..phase04` run in 72 and whether
`phase04` already runs in 80 is **inferred**: the capture's slice change (796 s) comes 56 s after the second
trash volume and shows no phase trigger of `phase03` or `phase04`.

Replay (script seconds, from the test): `phase01` begins at 23 s, `phase02` 192, `phase03` 298, `phase04` 403,
`phase05` 549, `phase06` 752, `phase07` 1022, `activity_complete` at about 1025 s with 52 assists; nearly all
of it assist waits (20 s each) where a player would be the real wait.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective.esu`, `*_goto.esu`,
  `*_goto_area.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen
  standing does not hang a phase). Ours.
- 3 s: the pause before the last phase completes the activity. Ours.
- Half health: when the witch leaves at her first appearance. Open value, ours.
- The doors: `o_auto_door02` opens at the scan-code volume or after 60 s; `o_basement_door01`,
  opens when the last Dome C squad is down, or 180 s after it is placed; `o_dome_hive_gate01` and
  `o_arena_door01/02` stand shut until `phase05` starts, as one run of the live capture shows them (0.7 for the arena doors).
  The other two are stand-ins: neither their times nor which door stands where is in any row or source we have.
- `end_game(30)`: follows the #506 scripts' usage, unverified.
- Test budgets (assist 20 s, 7200 s limit) are ours.
- The order of the squads within a phase and which squads belong to which phase: ours (the rows say neither).
- No hard wipe is armed (`@hard_wipe()` appears nowhere): retail's flags for this strike are unknown, and a
  phase without the decorator is never wiped.

## Not written (open items)

- The Fallen dropships' flight (pilots, enter and exit control-point sets): the drop squads are placed
  directly. The lasers' and blocking grids' behaviour beyond standing until the ground floor is clear.
- The squad groups (`sqg_*`: the rows list no children), the AI objectives (`obj_*` rows) but `obj_witch_battle` of the boss rounds, the firing areas,
  the kill volumes and the Ghost prefabs (`pf_strike_ghost01`, `pf_strike_ghost02`).
- The flame sequences and their nav points, the fog horn and laugh cues, the reinforcement timer, the dialogue
  prefab (`pf_md_020_30`), the dialogue-volume triggers of the audio bundle.
- The scan: `phase01`'s objective has an object (its nav point is shown while it is active); we only announce it and wait for the central
  console's volume.
- `phase03`'s second objective has a player trigger and no volume row: it is bound to the phase's `array`
  location row from the phase's `user_import` (our reading; the reference notes for the Nexus bind a monitor to a
  location the same way).
- Whether `phase04` plays in Dome C or already in the Hive dome (above).

## Run it

```sh
node --test test/four_strikes.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `cosmo_portal_2.json`. The test compiles the folder (no
errors), checks that every declared member is a row of its bundle with the row's type (204 members), then
replays from phase 0 with an assist of 20 s and expects the eight phases once each, in order,
`activity_complete` and `ended`, no failed thread and every assist logged. The same test file runs the other
three strikes (`mars_portal_1`, `mars_portal_2`, `venus_portal_2`).

In the lab, the sidecar knob `D1_SCRIPTS_DIR_FOR=cosmo_portal_2=<this folder>` (one world per run, set in the profile's `[sidecar]` section; the lab's extra-settings list is itself split on `;`, so pass one entry) and
`D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 79, the same way King's Fall and the Vault of
Glass are loaded; no profile knob names it.

## The Ghost's consoles (ours)

The objectives of phase01 and phase04 that end at a place have a console each (rows `pf_strike_ghost01` in dome C,
`pf_strike_ghost02` in the Hive dome) whose object carries the identifier of the objective's own object. The script offers it
with the objective, and the scan finishes it. A stand-in (ours), so neither step is a
dead end: once the place is reached, the scan is waited on for 45 s at most. Nothing finishes before the place or the scan.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `cosmo_portal_2_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `cosmo_portal_2: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

## A party already past the spot (ours)

Ours: phases 1, 4 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phases 2, 3, 4 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- after `obj_r1_s2_strike2_phase04_m2.announce()` in `phase04`: `o_device_control_invisible`

## Volume switches taken from a recording of the original

Kill, damage and respawn zones (trigger groups), written by `tools/script-host/tools/strike-gen/recorded.mjs`, each with its
volume. The switch is recorded; the moment of ours that stands for it is ours. The host sends the volume in every activity
once its row settings are wanted (`D1_AH_SCRIPTS_HOP_ONS`).

- after `enc_dome_hive_portal2.begin_boss()` in phase 7: on `tg_strike_boss`

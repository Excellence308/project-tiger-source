<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# venus_portal_2: the project's own Winter's Run script (build 56578)

BullShcript source for the strike Winter's Run (world `venus_portal_2`; activity 86 and the weekly strike activities that name the same world). It is **ours**: written for this
project from the rows of the content export and the order of the triggers in a live capture. It is not
Bungie's script and nothing here is copied from one (the existing `venus_portal_2` is a start-only
stub that names the world and its start slice and nothing else). It is the strike's own folder: load it
with `D1_SCRIPTS_DIR_FOR=venus_portal_2=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no
client and no player. Nothing here says the strike works in game.

## Layout

| Path | What it is |
|---|---|
| `es/venus_portal_2/venus_portal_2.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/venus_portal_2/venus_portal_2/venus_portal_2_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/venus_portal_2/venus_portal_2/enc_*_portal*.es` | one file per encounter bundle (squads, objects, the encounter's flow) |
| `es/venus_portal_2/*.esu` | small classes for rows that come in groups (the phase objective and its variants) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, the FNV-1 of `story_common`) holds the lifetime, the lifetime
timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`. No script of this folder is its script.
The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle
0x4786c0e0`. Nothing about the binder is stored in this repository, and no other file is needed to
load this folder (the shared binders of `D1_SCRIPTS_DIR` are not required, but harmless when set).

## Provenance of each thing

Labels: **row** = a row of the 56578 content export; **capture** = the Xbox 360 (51539) live capture as
already decoded in `ps4/fixtures/56578/activities/sequences/strike-winters-run.json` (times, slice sets and trigger
group/type/index only, never an incident id: those do not decode in 56578); **ours** = an arrangement we
chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row
or source gives, a placeholder of ours.

**No community source was consulted.** The brief for this script named Destinypedia for the mechanics; the
session that wrote it had no way to read it, so no mechanic or number is cited to the community. Every flow
below is read from row names and capture triggers and is labelled ours or inferred. A reviewer with the
D1 pages can compare the flows with the strike as it was played; where they differ, the pages win.

**Capture trigger indices decode here.** Each trigger marker in the capture is `group/type/index`. For this
strike all 6 trigger markers land, by `index` into the 56578 export's group, on a row of type 29
(a player trigger) whose name fits the order of events (for example an arrival volume right after a slice
change, a boss volume late in the run). That is strong enough to use the triggers' names and times as the
order; it is still a decoding by index of a different build's capture, so each use below says `capture`.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the
export's 56 bundle hashes; 33 match a name, and the rest (ambient, public-event and object bundles, the empty ones and one audio bundle at most) hold neither a phase row nor an encounter of the strike. Five are the strike's own, and one more holds its audio:

| Bundle | Group id | What it holds |
|---|---|---|
| `portal_2_activity` | `0x8f025a50` | the eight phase rows (type 60), their objectives, triggers and volumes |
| `enc_thieves_den_portal2` | `0x53061783` | the Thieves' Den: fourteen squads (62 rows) |
| `enc_fallen_dock_portal2` | `0x95ea1a17` | the dock: Fallen and Vex squads, three waves, a second tier, cloud squads, the door terminal (106 rows) |
| `enc_baby_dock_portal2` | `0x27ae5a6d` | the back of the dock: nine squads (49 rows) |
| `enc_technogod_portal2` | `0xb51c3dae` | the Technogod: the Fallen, the Archon's squads, the soul coffin (135 rows) |
| `0x989f44bc` | no name found | 27 rows (sequences, one trigger `pt_vns02_010_40`, volumes, locations): by analogy with the other worlds' `_audio` bundles, the strike's dialogue; not scripted |

`portal_2_activity` is the only phase-bundle name that does not follow the reference notes' `<world>_activity`
pattern for the other portal strikes; it is the bundle that holds exactly the phase rows, and the FNV-1 of that
name is its group id. The encounter names follow the pattern `enc_<region>_portal2`, with the region the name
the export's slice sets carry (`baby_dock`, `thieves_den`, `technogod` are the FNV-1 of the names whose hashes
the export gives as regions of slice sets 8, 184 and 176). Each encounter bundle sits in the slice set of the
region its name carries, except `enc_fallen_dock_portal2` (slice set 48, region `dock`: `fallen_dock` is an area
name, not a region), which is the check that the matches are not hash coincidences (a hit on a name list this
size can be one). A bundle of slice set 32 hashes to the name `chokepoint_bf1d6e1a_portal3`; with that many
candidate names a coincidence is likely, and it is not used. The remaining bundles are the ambient
`enc_<region>_amb1` layers and their `_loot` and `_materials` bundles, shared object bundles and the world
binder; they are not scripted here.

## Phase to encounter mapping

The order is read from the capture, not from the names (the bundle lists the phases in no order, and the names
do not number them): the phase rows' own triggers fire in this order (`phase_thieves_den_goto.pt_thieves_den`
184 s, `phase_dock_goto.pt_dock_obj` 326 s, `phase_technogod_goto.pt_technogod_obj` 993 s, then the boss volume
`pt_summon_boss` at 1210 s). Within the dock and the Technogod the order of the rows' objectives is ours.

| # | Phase row | Region (slice set) | Encounter bundle | The phase |
|---|---|---|---|---|
| 1 | `phase_thieves_den_goto` | `baby_shat` (24) | none | a goto bound to the `thieves_den` location |
| 2 | `phase_dock_goto` | `dock` (48) | `enc_thieves_den_portal2` | the party fights through the den; a goto bound to the `dock` location; ends at its trigger, not at the den's end |
| 3 | `phase_dock_objective01` | `dock` (48) | `enc_fallen_dock_portal2` | clear the dock (Fallen, then Vex) |
| 4 | `phase_dock_defend` | `dock` (48) | `enc_fallen_dock_portal2` | the door terminal, then the Ghost's defence (three waves, a second tier, clouds) |
| 5 | `phase_technogod_goto` | `technogod` (176) | `enc_baby_dock_portal2` | the back of the dock; a goto bound to the `technogod` location; ends at its trigger, not at the fight's end |
| 6 | `phase_technogod_objective02` | `technogod` (176) | `enc_technogod_portal2` | kill the Fallen (ledges, shock squads, skiffs) |
| 7 | `phase_technogod_boss` | `technogod` (176) | `enc_technogod_portal2` | summon (the coffin, `pt_summon_boss`), then kill the Archon |
| 8 | `phase_technogod_outro` | `technogod` (176) | none | `set_activity_complete()`; `end_game(30)` |

Regions: the first phase plays in the start slice, `baby_shat` (slice set 24, as the activity table and the
capture say; the restored start-only stub says `archive`, slice set 0, "no capture covers it", which the
table's capture of the strike contradicts: this folder follows the table); each later phase in the slice set
where the capture first shows its own trigger (for the goto phases, the place they go to). The capture's stages
are 24 from 20 s, 72 (`fallen_caldera`) from 63 s, 184 (`thieves_den`) from 184 s, 48 (`dock`) from 325 s,
8 (`baby_dock`) from 752 s and 176 (`technogod`) from 992 s. That the den's fight is part of `phase_dock_goto`
(and not of the first phase, which ends at the den's volume) and that the back of the dock (slice set 8,
no phase trigger) is part of `phase_technogod_goto` are **inferred**; slice set 72 (`fallen_caldera`) holds no
encounter of the strike and no phase trigger.

A phase whose objective ends at a place (a player trigger row) ends when the party reaches that place and does not also wait for the fight beside it (the fight keeps running on its own thread); the rule is ours, inferred from the objective ending in a trigger row and from a tester's run of this strike. The figures below predate it (the goto phases now end earlier, so the later times are shorter) and are not recomputed.

Replay (script seconds, from the test): `phase_dock_goto` begins at 23 s, `phase_dock_objective01` 224,
`phase_dock_defend` 289, `phase_technogod_goto` 474, `phase_technogod_objective02` 578, `phase_technogod_boss`
721, `phase_technogod_outro` 847, `activity_complete` at about 850 s with 39 assists; nearly all of it assist
waits (20 s each) where a player would be the real wait.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective.esu`). Open value,
  placeholder of ours.
- 30 s: how long a boss's `is_alive()` (the clouds, the Archon) is waited on before its death is. Ours.
- 3 s: the pause before the last phase completes the activity. Ours.
- `end_game(30)`: follows the #506 scripts' usage, unverified.
- Test budgets (assist 20 s, 7200 s limit) are ours.
- The order of the squads within a phase and which dock squads answer the first objective and which the second:
  ours (the rows say neither). That `tg_boss_fight_respawn` is armed for the fight is our reading of its name.
- No hard wipe is armed (`@hard_wipe()` appears nowhere): retail's flags for this strike are unknown, and a
  phase without the decorator is never wiped.

## Not written (open items)

- The three `goto` triggers have no volume row; each is bound to the phase's location row (`thieves_den`,
  `dock`, `technogod`) in the phase file. `tv_clear_dock`, `tv_kill_fallen`, `tv_kill_archon` and
  `sv_boss_fight_respawn` are volumes with no trigger or monitor row and are not used.
- The objectives' objects (their nav points are shown: an objective whose bundle has a `_nav_point` row uses the `*_nav.esu` class of its kind, which shows the waypoint while the objective is active and clears it when it is done), the skiffs' flight (their members and enter and exit paths), the
  soul coffin's seat (a passenger row), the invincible hop-on, the filters, the explosive and dynamic props
  (about twenty per encounter), the kill volumes, the squad groups (`sqg_*`: the rows list no children) and
  the AI objectives (`obj_*` rows).
- The dock's engagement volume (`pm_engagement`) only starts the waves; `pm_bottom` and `tv_bottom_hydra` of the
  den are not used (the hydra comes on `pt_bottom_hydra`).
- The audio bundle (`0x989f44bc`, name unknown).

## Run it

```sh
node --test test/four_strikes.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `venus_portal_2.json`. The test compiles the folder (no
errors), checks that every declared member is a row of its bundle with the row's type (120 members),
then replays from phase 0 with an assist of 20 s and expects the 8 phases once each, in order,
`activity_complete` and `ended`, no failed thread and every assist logged. The same test file runs the other
three strikes (`cosmo_portal_2`, `mars_portal_1`, `mars_portal_2`).

In the lab, the sidecar knob `D1_SCRIPTS_DIR_FOR=venus_portal_2=<this folder>` (one world per run, set in the profile's `[sidecar]` section; the lab's extra-settings list is itself split on `;`, so pass one entry) and
`D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts, the same way King's Fall and the Vault of Glass are
loaded; no profile knob names it.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `venus_portal_2_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `venus_portal_2: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

## A party already past the spot (ours)

Ours: phase 1 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phases 2, 3 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Volume switches taken from a recording of the original

Kill, damage and respawn zones (trigger groups), written by `tools/script-host/tools/strike-gen/recorded.mjs`, each with its
volume. The switch is recorded; the moment of ours that stands for it is ours. The host sends the volume in every activity
once its row settings are wanted (`D1_AH_SCRIPTS_HOP_ONS`).

- phase 7, `main`: on `phase_technogod_boss.tg_boss_fight_respawn`

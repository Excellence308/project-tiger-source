<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mars_portal_2: the project's own Cerberus Vae III script (build 56578)

BullShcript source for the strike Cerberus Vae III (world `mars_portal_2`; activity 81 and the weekly strike activities that name the same world). It is **ours**: written for this
project from the rows of the content export and the order of the triggers in a live capture. It is not
Bungie's script and nothing here is copied from one (the existing `mars_portal_2` is a start-only
stub that names the world and its start slice and nothing else). It is the strike's own folder: load it
with `D1_SCRIPTS_DIR_FOR=mars_portal_2=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no
client and no player. Nothing here says the strike works in game. The order of the fights described below is
offline replay only, not seen in game.

## Layout

| Path | What it is |
|---|---|
| `es/mars_portal_2/mars_portal_2.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mars_portal_2/mars_portal_2/mars_portal_2_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mars_portal_2/mars_portal_2/enc_*_portal*.es` | one file per encounter bundle (squads, objects, the encounter's flow) |
| `es/mars_portal_2/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the console interaction) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, the FNV-1 of `story_common`) holds the lifetime, the lifetime
timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`. No script of this folder is its script.
The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle
0x4786c0e0`. Nothing about the binder is stored in this repository, and no other file is needed to
load this folder (the shared binders of `D1_SCRIPTS_DIR` are not required, but harmless when set).

## Provenance of each thing

Labels: **row** = a row of the 56578 content export; **capture** = the Xbox 360 (51539) live capture as
already decoded in `ps4/fixtures/56578/activities/sequences/strike-cerberus-vae-iii.json` (times, slice sets and trigger
group/type/index only, never an incident id: those do not decode in 56578); **ours** = an arrangement we
chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row
or source gives, a placeholder of ours.

**No community source was consulted.** The brief for this script named Destinypedia for the mechanics; the
session that wrote it had no way to read it, so no mechanic or number is cited to the community. Every flow
below is read from row names and capture triggers and is labelled ours or inferred. A reviewer with the
D1 pages can compare the flows with the strike as it was played; where they differ, the pages win.

**Capture trigger indices decode here.** Each trigger marker in the capture is `group/type/index`. For this
strike all 11 trigger markers land, by `index` into the 56578 export's group, on a row of type 29
(a player trigger) whose name fits the order of events (for example an arrival volume right after a slice
change, a boss volume late in the run). That is strong enough to use the triggers' names and times as the
order; it is still a decoding by index of a different build's capture, so each use below says `capture`.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the
export's 60 bundle hashes; 32 match a name, and the rest (ambient, public-event and object bundles, the empty ones and one audio bundle at most) hold neither a phase row nor an encounter of the strike. Five are the strike's own:

| Bundle | Group id | What it holds |
|---|---|---|
| `mars_portal2_activity` | `0x3637bb69` | the seven phase rows (type 60), their objectives, triggers and volumes |
| `enc_gatehouse_portal2` | `0x8f0e5f60` | the gatehouse cave: fifteen Cabal squads in six areas, the Mesa gatehouse door |
| `enc_gatehouse_outer_portal2` | `0x70def2b4` | the outer gatehouse: garage, outpost, drop and push squads, the arena (26 squads) and an outpost placement object (not used) |
| `enc_tank_portal2` | `0xa27c9787` | the tank: staging, the repair bay, the ultra gladiator and the danger zones (136 rows) |
| `mars_portal2_audio` | `0x83f52850` | dialogue and audio sequences and their triggers (not scripted) |

The names follow the reference notes' own pattern (`mars_portal3_activity` / `_audio`, `enc_<region>_portal3`):
the number is the strike's portal number, and the region is the name the export's slice sets carry
(`gatehouse`, `gatehouse_outer`, `tank`, `mesa` are the FNV-1 of the names whose hashes the export gives as
regions of slice sets 72, 80, 184 and 112). Each encounter bundle sits in the slice set of the region its name
carries, which is the check that the match is not a hash coincidence (a hit on a name list this size can be
one). The remaining bundles are the ambient `enc_<region>_amb1` layers and their `_loot` and `_materials`
bundles, shared object bundles and the world binder (the world `mars_portal_1` has most of the same ambient
bundles); they are not scripted here.

## Phase to encounter mapping

Order is the number in the phase rows' names (the bundle lists them in no order), checked against the capture:
the phase rows' own triggers fire in this order (`phase01..._goto._player_trigger` 414 s,
`phase02...pt_phalanx_objective` 493 s, `pt_cabal_outpost` 571 s, `phase04..._goto._player_trigger` 1117 s).

| # | Phase row | Region (slice set) | Encounter bundle | The phase |
|---|---|---|---|---|
| 1 | `phase00_mesa_garage` | `mesa` (112) | `enc_gatehouse_portal2` | the Mesa garage objective: the garage's console (`bundle_77e0c26a`, the mesa's own bundle), then the door and the cave's six areas |
| 2 | `phase01_gatehouse_outer_goto` | `gatehouse_outer` (80) | `enc_gatehouse_outer_portal2` | the garage squads, a goto bound to the `gatehouse_outer` location |
| 3 | `phase02_gatehouse_outer_outpost` | `gatehouse_outer` (80) | `enc_gatehouse_outer_portal2` | kill the three guards, counted 0 to 3: the outpost's first groups, the first guard among them, stand as the phase begins, the objective comes at `pt_phalanx_objective`, each later guard is placed when the one before falls |
| 4 | `phase03_gatehouse_outer_tank` | `gatehouse_outer` (80) | `enc_gatehouse_outer_portal2` | the arena: the major, drop ship, anchor and supports all from the start; ends when the major falls |
| 5 | `phase04_tank_goto` | `tank` (184) | none | a goto bound to the `tank` location |
| 6 | `phase05_tank_commander` | `tank` (184) | `enc_tank_portal2` | staging, then (at `pt_staging_repair_trans`) the repair bay: the ultra gladiator with the resident squads, the reinforcement waves each after the one before; ends when the gladiator falls, whatever is left |
| 7 | `phase06_postgame_wrapup` | `tank` (184) | none | the last objective, `set_activity_complete()`; `end_game(30)` |

Regions: the first phase plays in the start slice (`mesa`, slice set 112, as the activity table and the capture
say); each later phase in the slice set where the capture first shows its own trigger (for the two goto
phases, the place they go to: the capture's stages are 112 from 25 s, 72 from 207 s, 80 from 413 s, 208 from
1006 s, 184 from 1116 s). Slice sets 72 (the cave) and 208 (the valley) hold no phase trigger, so no phase
names them: that the cave belongs to `phase00` and not to `phase01` is **inferred** (the capture shows only
dialogue triggers between the slice change to the cave and the outer gatehouse's arrival volume).

Replay (script seconds, from the test): `phase01` begins at 148 s, `phase02` 171, `phase03` 260, `phase04` 283,
`phase05` 306, `phase06` 392, `activity_complete` at about 393 s with 19 assists; much of it is assist waits
(20 s each) where a player would be the real wait.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective.esu`,
  `*_goto_area.esu`, `*_objective_short.esu`). Open value, placeholder of ours.
- 3: the guard objective's total. The export's row carries no count; it is the number the original shows and the
  number of `major_phalanx` squads in the outpost.
- 30 s: how long a boss's `is_alive()` is waited on before its death is. Ours.
- The console (ours, so that it is no dead end): the mesa console starts by itself 45 s after the party is at the
  garage, or 180 s after the announce if the garage's monitor never reports. The 180 s also runs out while a working
  monitor has not seen anyone yet, so the cave can start before a slow party arrives.
- No wait on a squad, a guard or a boss has a limit, and the waits on the player walking somewhere have none
  either. A guard, the major and the gladiator are each alone in their squad, so each falls on his member's
  report or on the squad's count of 0 after it was reported alive (ours). Whether the gatehouse door is the cave's
  entrance or exit is not in the data.
- What the mesa console starts (the door, then the cave) is our reading: the export links no squad and no door to it.
- `end_game(30)`: follows the #506 scripts' usage, unverified.
- Test budgets (assist 20 s, 7200 s limit) are ours.
- The order of the squads within a phase and which other squads come with which guard: ours (the rows say
  neither). The guards are the three squads with a `major_phalanx` member: `sq_outpost_platform_anchor` first, then
  `sq_outpost_drop_anchor1`, then `sq_outpost_push_anchor2`; which of the last two is second is our reading. The
  first guard's wait reads the squad's count (no member row), the other two the member or the squad's count.
- The bundle's interact and loot objectives of the outpost are not used: they are not part of the strike in
  gameplay of the original; the rows exist and may belong to another mode.
- Orders: a squad whose spawn or room a task's area clearly is gets that objective and task as it is placed (ours;
  22 squads). The others get none from these scripts.
- The waves in the repair bay come after the gladiator and the residents are placed together; the bay's squads are
  placed only once the staging squads are dead and the party is at the bay.
- No hard wipe is armed (`@hard_wipe()` appears nowhere): retail's flags for this strike are unknown, and a
  phase without the decorator is never wiped.

## Not written (open items)

- The objectives' encounter-binding rows (type 61: `pf_obj_mesa_garage._object` and the like; the console's object carries
  the same identifiers) and the nav points that are not an objective's own (those are shown: an objective whose bundle has a `_nav_point` row uses the `*_nav.esu` class of its kind, which shows the waypoint while the objective is active and clears it when it is done), the cave's
  two reinforcement volumes (`tv_cave_center_reinf`, `tv_cave_exit_reinf`: volumes with no trigger or monitor
  row) and `phase03`'s volume (`tv_tank_objective`, the same).
- The outer gatehouse's three vehicles, the interceptor squads, the drop ship's flight (the harvester passenger
  and the enter and exit paths), the tank's sixteen danger-zone objects with their hop-ons, filters and
  volumes, the stim and the smoke, the anti-camp squads, the squad groups (`sqg_*`: the rows list no
  children) and the AI objectives (`obj_*` rows) beyond the orders above.
- The two goto triggers (`phase01`, `phase04`) have no volume row; each is bound to the phase's location row
  from the phase's `user_import` (our reading; the reference notes for the Nexus bind a monitor to a location the
  same way).
- The phalanx filter (`of_phalanx`).

## Run it

```sh
node --test test/four_strikes.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `mars_portal_2.json`. The test compiles the folder (no
errors), checks that every declared member is a row of its bundle with the row's type (108 members),
then replays from phase 0 with an assist of 20 s and expects the 7 phases once each, in order,
`activity_complete` and `ended`, no failed thread and every assist logged. The same test file runs other
strikes too. `test/cerberus_console.test.mjs` checks the console, the order of the fights and what ends each phase.

In the lab, the sidecar knob `D1_SCRIPTS_DIR_FOR=mars_portal_2=<this folder>` (one world per run, set in the profile's `[sidecar]` section; the lab's extra-settings list is itself split on `;`, so pass one entry) and
`D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts, the same way King's Fall and the Vault of Glass are
loaded; no profile knob names it.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mars_portal_2_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mars_portal_2: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

## A party already past the spot (ours)

Ours: phase 2 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phases 1, 3 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

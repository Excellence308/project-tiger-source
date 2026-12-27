<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# strike_starfish: the project's own Sepiks Perfected script (build 56578)

BullShcript source for the strike Sepiks Perfected (world `strike_starfish`; activity 91 and the weekly, nightfall and playlist strike activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with no live capture of this strike behind it (there is none). It is not
Bungie's script and nothing here is copied from one. There is no other script for this world: the
activity host starts it with its own start-only stub (the 'start-only stub; the scripts do not drive the lifetime' path in `tools/script-host`). It is the strike's own folder: load it
with `D1_SCRIPTS_DIR_FOR=strike_starfish=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no
client and no player. Nothing here says the strike works in game.

## Layout

| Path | What it is |
|---|---|
| `es/strike_starfish/strike_starfish.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/strike_starfish/strike_starfish/strike_starfish_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/strike_starfish/strike_starfish/enc_*.es`, `strike_*.es` | one file per encounter bundle, named for its bundle (squads, objects, the encounter's flow) |
| `es/strike_starfish/*.esu` | small classes for rows that come in groups (the phase objective and its variants) |

## The binder is written from the rows

The world's own group (`0xf29221f5` (a group of 20 rows; its name was not found among the names tried)) holds the lifetime, the lifetime
timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`. No script of this folder is its script.
The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle
0xf29221f5`. Nothing about the binder is stored in this repository, and no other file is needed to
load this folder (the shared binders of `D1_SCRIPTS_DIR` are not required, but harmless when set).

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = a live capture:
**none of this folder's content is labelled capture, because there is no live capture of this world**; **ours** = an arrangement we
chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row
or source gives, a placeholder of ours.

**The order is from row names only.** The eight phase rows are `phase00` to `phase07` and the order is their number. What each holds fixes its place: `phase00` goes from the rocket yard to the blast furnace (its volume is `tv_rocketyard_to_blast01`), `phase01` and `phase02` hold the refinery's triggers and an alarm, `phase04` has the ship-entry volume `tv_d9_ship_entry`, `phase05` the hangar door and the guards, `phase06` the boss kill objective and `phase07` only an objective. Which region and encounter each plays in (below) is read from those names and is **inferred**.

**No community source was consulted.** The brief for this script named no mechanic from the community and no page was read, so no mechanic or number is cited to the community. Every flow
below is read from row names and is labelled ours or inferred. A reviewer with the
D1 pages can compare the flows with the strike as it was played; where they differ, the pages win.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the
export's 52 bundle hashes; 11 match a name (the patterns tried and the hit rate are below), and the rest (ambient, public-event and object bundles, the empty ones and one audio bundle at most) hold neither a phase row nor an encounter of the strike. Five are the strike's own:

| Bundle | Group id | What it holds |
|---|---|---|
| `strike_starfish` | `0xaf096108` | the eight phase rows (type 60), their objectives, triggers and volumes (110 rows) |
| `enc_refinery_starfish` | `0xb7d71df3` | the refinery: the playfight, the trash and the objective's rounds, with their Hive variants (696 rows) |
| `enc_blast_starfish` | `0xe7a4c0c5` | the blast furnace: the ground Fallen, the shanks and the tank, with their Hive variants (366 rows) |
| `enc_ship_starfish` | `0x7e83354d` | the ship: the guards and the servitor boss fight with the three cannons (176 rows) |
| `strike_starfish_audio` | `0x85ecd423` | dialogue and audio sequences (44 rows, not scripted) |

The encounters are named `enc_<region>_<strike suffix>` (`enc_refinery_starfish`), the pattern of the first #506 strikes without the number, and the phase and audio bundles are `strike_<suffix>` and `strike_<suffix>_audio`. Hit rate for the strike's own bundles: 5 of 5 (the #506 scripts' `<world>_activity` pattern hit none); all names tried hit 11 of 52 bundles (the rest are the public-space bundles of the slice sets this world shares with its group, with names not found). Each encounter bundle sits in the slice set of the region its name carries (refinery 104, blast 0, ship 120), which is the check that the match is not a hash coincidence.

## Phase to encounter mapping

Order is the number in the phase rows' names (there is no capture to check it against). The region and encounter of each phase is inferred from what its rows are named.

| # | Phase row | Region (slice set) | Encounter bundle | The phase |
|---|---|---|---|---|
| 1 | `phase00` | `rocketyard` (112) | none | goto the blast furnace (`rocketyard_to_blast`) |
| 2 | `phase01` | `refinery` (104) | `enc_refinery_starfish` | goto the refinery, then the trash and the playfight, to the central volume |
| 3 | `phase02` | `refinery` (104) | `enc_refinery_starfish` | the alarm: three Fallen rounds with the captain major, then the Hive and the suppressors |
| 4 | `phase03` | `blast` (0) | none | goto the blast furnace (its volume) |
| 5 | `phase04` | `blast` (0) | `enc_blast_starfish` | eliminate the Fallen (ground, shanks, tank) with the door object, to the ship entry volume |
| 6 | `phase05` | `ship` (120) | `enc_ship_starfish` | goto the ship, kill the guards at the hangar door |
| 7 | `phase06` | `ship` (120) | `enc_ship_starfish` | the servitor boss fight and the three cannons |
| 8 | `phase07` | `ship` (120) | none | the closing objective; `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions: the start is `rocketyard`, a reading of ours: the compiler wants the start slice to be the slice of the first phase, and `phase00` goes from the rocket yard to the blast furnace. The activity table's own start for this world is a stand-in (the first private slice set, `blast`), which is the region of `phase03` and `phase04` here; the start here replaces it and has not been checked. That the refinery's phases (`phase01`, `phase02`) come before the blast furnace's (`phase03`, `phase04`) although `phase00` goes to the blast furnace is the order of the numbers and is **inferred**: the alternative reading (the refinery's triggers are the later phases) is not excluded by the rows.

Replay (script seconds, from the test): `phase00` begins at 0 s, `phase01` 23, `phase02` 132, `phase03` 241, `phase04` 263, `phase05` 368, `phase06` 413, `phase07` 497, `activity_complete` at about 502 s with 25 assists; nearly all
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
- Which variant of each fight a run gets: the refinery's and the blast furnace's squads exist twice (`_althive` for the Hive standing in), with no rule picking one. The plain set is placed, ours.

## Not written (open items)

- The `_althive` variants of the refinery and the blast furnace (including three ogres and their dropships at the blast furnace) and their objective rows (`obj_*_althive`).
- The laser webs, the Hive objects (95 in the refinery, 80 at the blast furnace), bone traps, tendril clouds, the seven seraph turrets and the interact turret, the ammo drops.
- The doors (devices) of the refinery and the hangar, the cheese-test monitors and volumes, the servitor's shield and invulnerability hop-ons, the soul effects, the boss teleport points, the kill volumes.
- The squad groups (the rows list no children), the firing areas, the phase's `ap_*` action points, the phase's dialogue triggers (`pt_play_s01_*`, `pt_s01_xx40`) and the dialogue lines `m02_x20` to `m02_x60`.
- The countdown's encounter binding of `phase02` (row type 61).
- Which region the refinery and blast phases play in (above).

## Run it

```sh
node --test test/strikes_ttk_b.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `strike_starfish.json`. The test compiles the folder (no
errors), checks that every declared member is a row of its bundle with the row's type (131 members), then
replays from phase 0 with an assist of 20 s and expects the 8 phases once each, in order,
`activity_complete` and `ended`, no failed thread, no "is not a row" log line (0 in this replay) and every assist logged (25 in this replay). The same test file runs the other
three strikes of the batch (`strike_tracker`, `strike_oath`, `strike_turtle_dlc03`).

In the lab, the sidecar knob `D1_SCRIPTS_DIR_FOR=strike_starfish=<this folder>` (one world per run, set in the profile's `[sidecar]` section; the lab's extra-settings list is itself split on `;`, so pass one entry) and
`D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 91, the same way King's Fall and the Vault of
Glass are loaded; no profile knob names it. Whether it runs in game has not been tried.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phases 1, 2, 4, 5 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phase 2 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Objects placed for a step (ours)

Written by `tools/script-host/tools/strike-gen/objects.mjs`. This replaces anything above that calls these rows not written. The
rows are the content's; that they are made and in which step is ours. Offline only: whether they appear, and whether the client
reports a destroyed one, has not been seen in the game.

- phase 2: `o_fallen_tripwire[]` (6), `o_fallen_tripwire_behavior[]` (4), `o_siva_cloud_train[].o_siva_tendril_cloud` (21)
- phase 5: `o_siva_cloud_blast[].o_siva_tendril_cloud` (11)
- phase 6: `o_siva_cloud_ship[].o_siva_tendril_cloud` (9)

Left out:

- bone traps: the rows name them the Hive's and no row ties one to the enemies a step places (62 rows)
- laser webs: no row switches one off, and whether a web can be passed is not known (23 rows)
- blockers beside the tripwires: nothing would remove them (8 rows)
- The nut blockers and pushers, the Hive objects, the turrets, the doors, the ammo drops.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `strike_starfish_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `strike_starfish: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

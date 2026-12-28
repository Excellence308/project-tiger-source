<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# strike_lobster: the project's own The Nexus script (build 56578)

BullShcript source for the strike The Nexus (world `strike_lobster`; activity 558 and the weekly, nightfall and playlist strike activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its phase order, start and slices taken from the live capture (Xbox 360, build 51539) of the original world of this strike (`venus_portal_1`) by analogy. It is not
Bungie's script and nothing here is copied from one. There is no other script for this world: the
activity host starts it with its own start-only stub (the 'start-only stub; the scripts do not drive the lifetime' path in `tools/script-host`). It is the strike's own folder: load it
with `D1_SCRIPTS_DIR_FOR=strike_lobster=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no
client and no player. Nothing here says the strike works in game.

## Layout

| Path | What it is |
|---|---|
| `es/strike_lobster/strike_lobster.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/strike_lobster/strike_lobster/strike_lobster_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/strike_lobster/strike_lobster/enc_*.es`, `strike_*.es` | one file per encounter bundle, named for its bundle (squads, objects, the encounter's flow) |
| `es/strike_lobster/*.esu` | small classes for rows that come in groups (the phase objective and its variants) |

## The binder is written from the rows

The world's own group (`0xf29221f5` (a group of 20 rows; its name was not found among the names tried)) holds the lifetime, the lifetime
timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`. No script of this folder is its script.
The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle
0xf29221f5`. Nothing about the binder is stored in this repository, and no other file is needed to
load this folder (the shared binders of `D1_SCRIPTS_DIR` are not required, but harmless when set).

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = a live capture:
the phase order, the start slice (the public slice set 120) and the slice sequence 120, 56, 40, 216 come from the live capture (Xbox 360, build 51539) of the **original** world of this strike, `venus_portal_1`, which has the same slice table and the same five phase names; the label is _capture of the original world (venus_portal_1), applied by analogy; the Taken King rework may differ_. Nothing is captured of this reworked world itself; **ours** = an arrangement we
chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row
or source gives, a placeholder of ours.

**The order and the start are `capture` of the original world, applied by analogy.** The five phase rows carry no number and the bundle lists them in no order: `ruins_phase`, `dig_site_phase`, `engineering_trans_phase`, `engineering_phase`, `end_phase`. The live capture (Xbox 360, build 51539) of the original world (`venus_portal_1`, the same slice table and the same five phase names) shows `engineering_phase`, then `engineering_trans_phase` (the walk from engineering to the dig site, whose location row is the dig site and whose bubble monitor is the dig site's), then `dig_site_phase`, then `ruins_phase`, with `end_phase` last: that order is used here. It is applied by analogy; the Taken King rework may differ. The earlier reading of this folder (the dig site first, from the row names) is replaced. The title in the activity table is the table's ("The Nexus"; the 2014 table named venus_portal_1 for it).

**No community source was consulted.** The brief for this script named no mechanic from the community and no page was read, so no mechanic or number is cited to the community. Every flow
below is read from row names and is labelled ours or inferred. A reviewer with the
D1 pages can compare the flows with the strike as it was played; where they differ, the pages win.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the
export's 56 bundle hashes; 33 match a name (the patterns tried and the hit rate are below), and the rest (ambient, public-event and object bundles, the empty ones and one audio bundle at most) hold neither a phase row nor an encounter of the strike. Five are the strike's own:

| Bundle | Group id | What it holds |
|---|---|---|
| `strike_lobster_activity` | `0x4b971033` | the five phase rows (type 60), their objectives, triggers and volumes (82 rows) |
| `enc_dig_site_lobster` | `0xf9e63eee` | the dig site: ten strike waves, the pad's counter squads, the carry prefab (193 rows) |
| `enc_engineering_lobster` | `0x022bd5c5` | engineering: the two floors' Fallen and the eight objective squads (208 rows) |
| `enc_ruins_lobster` | `0x0f9ce1f1` | the ruins (slice set 216, `vex_ruins`): the ledge, the warp storms, the strike waves, the ultra hydra and its guards, the relics and the wells of light (272 rows) |
| `strike_lobster_audio` | `0x2667ec3a` | dialogue and audio sequences (30 rows, not scripted) |

The encounters are named `enc_<region>_lobster` (`enc_dig_site_lobster`, `enc_engineering_lobster`, and `enc_ruins_lobster`: the ruins' region is `vex_ruins` but the bundle says `ruins`), the phase bundle is `strike_lobster_activity` (not the world's own name: the #506 scripts' `<world>_activity` pattern, with the `strike_` world name) and the audio bundle is `strike_lobster_audio`. Hit rate for the strike's own bundles: 5 of 5; 33 of the 56 bundles have a name in all. Each encounter bundle sits in the slice set of its region (dig site 40, engineering 56, vex ruins 216: the names whose FNV-1 equals the slice sets' region hashes), which is the check that the match is not a hash coincidence. the other bundles of the export are the public-space and ambient bundles of the slice sets this world shares with other strikes (their `enc_<region>_amb1`, `_loot` and `_materials` bundles and the unnamed encounters of regions this strike's phases never name); that reading is not checked bundle by bundle.

## Phase to encounter mapping

Order is `capture` of the original world (`venus_portal_1`, Xbox 360, build 51539), applied by analogy. Which squads belong to which objective of a phase is ours.

| # | Phase row | Region (slice set) | Encounter bundle | The phase |
|---|---|---|---|---|
| 1 | `engineering_phase` | `(public slice set)` (120) | `enc_engineering_lobster` | goto engineering (bound to the phase's location row), the floors' Fallen, kill the objective squads; the first phase, in the start slice |
| 2 | `engineering_trans_phase` | `engineering` (56) | none | the walk from engineering to the dig site: done when a player is in the dig site's bubble monitor |
| 3 | `dig_site_phase` | `dig_site` (40) | `enc_dig_site_lobster` | goto the dig site, the carry (use the interact object), the pad's counter squads, the strike waves |
| 4 | `ruins_phase` | `vex_ruins` (216) | `enc_ruins_lobster` | goto the ruins, the ledge, the warp storms and strike waves, kill the ultra hydra and its guards |
| 5 | `end_phase` | `vex_ruins` (216) | none | `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions: the start is the public slice set 120 (the region has no name found, so the script writes its region hash `0x1AD5E415`), and the party then moves 120, 56 (engineering), 40 (dig site), 216 (vex ruins): `capture` of the original world, applied by analogy. Which phase plays in which slice is **inferred** from that sequence: the first phase (its goto is active in 120 and ends in engineering) plays in the start slice, the transition in engineering, the dig site phase in the dig site, the ruins phase and the end phase in the ruins. The activity table's own start for this world is a stand-in (the first private slice set, `archive`, 0), which has no encounter of the strike; the start here replaces it.

Replay (script seconds, from the test): `engineering_phase` begins at 0 s, `engineering_trans_phase` 68, `dig_site_phase` 91, `ruins_phase` 198, `end_phase` 412, `activity_complete` at about 415 s with 24 assists; nearly all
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
- Which of the plain set and the Taken set (`_taken` squads) of each fight a run gets: the rows hold both and no rule picking one. The plain set is placed, ours.
- The carry prefab (`strike_lobster_carry.esu`): the objects are placed and the party is assumed to use the interact object once; how a carried object is held, moved and delivered to a receptacle is not written (the rows list the objects and a holder filter and nothing about the rules).
- What the ruins' `word_objective` and `relic_objective` ask beyond their names is not in the rows; they run the ledge's squads and the strike waves, ours.

## Not written (open items)

- The Taken variant of every fight (`_taken` squads) and of the objectives (`kill_squad_engineering_taken`, `obj_dig_site_taken`, the ruins' and engineering's Taken objectives); the Blight prefabs (Taken, polyps and tendril clouds) of all three encounters.
- The ruins' four relics (shatter and well hop-ons), three wells of light with their monitors and volumes, four Vex block doors, rings, aperture and steps, the quarantine and numbered monitors and volumes, the boss's invincibility, shield and void-mark hop-ons and the safe volume.
- The dig site's pad prefab (altar, volume, monitor), the Vex clouds, the door device and the music and shenanigans volumes; engineering's bubble monitor and the phase's portal end door.
- The mines, turret prefabs, ammo drops and candy objects of all three bundles, the squad groups (the rows list no children), the AI objectives, the firing areas and the kill volumes; the phases' action points and nav points; the audio bundle.
- Whether the reworked strike's order, start and slices differ from the original's (above: analogy only).

## Run it

```sh
node --test test/strikes_last3.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `strike_lobster.json`. The test compiles the folder (no
errors), checks that every declared member is a row of its bundle with the row's type (120 members), then
replays from phase 0 with an assist of 20 s and expects the 5 phases once each, in order,
`activity_complete` and `ended`, no failed thread, no "is not a row" log line (0 in this replay) and every assist logged (24 in this replay). The same test file runs the other
other two strikes of the batch (`strike_oyster`, `strike_dolphin_dlc03`).

In the lab, the sidecar knob `D1_SCRIPTS_DIR_FOR=strike_lobster=<this folder>` (one world per run, set in the profile's `[sidecar]` section; the lab's extra-settings list is itself split on `;`, so pass one entry) and
`D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 558, the same way King's Fall and the Vault of
Glass are loaded; no profile knob names it. Whether it runs in game has not been tried.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A fight already left behind (ours)

Ours: in phases 1, 3 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `strike_lobster_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `strike_lobster: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

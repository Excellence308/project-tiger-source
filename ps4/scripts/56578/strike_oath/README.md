<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# strike_oath: the project's own The Wretched Eye script (build 56578)

BullShcript source for the strike The Wretched Eye (world `strike_oath`; activity 90 and the weekly, nightfall and playlist strike activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with no live capture of this strike behind it (there is none). It is not
Bungie's script and nothing here is copied from one. There is no other script for this world: the
activity host starts it with its own start-only stub (the 'start-only stub; the scripts do not drive the lifetime' path in `tools/script-host`). It is the strike's own folder: load it
with `D1_SCRIPTS_DIR_FOR=strike_oath=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no
client and no player. Nothing here says the strike works in game.

## Layout

| Path | What it is |
|---|---|
| `es/strike_oath/strike_oath.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/strike_oath/strike_oath/strike_oath_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/strike_oath/strike_oath/enc_*.es`, `strike_*.es` | one file per encounter bundle, named for its bundle (squads, objects, the encounter's flow) |
| `es/strike_oath/*.esu` | small classes for rows that come in groups (the phase objective and its variants) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, the FNV-1 of `story_common`) holds the lifetime, the lifetime
timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`. No script of this folder is its script.
The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle
0x4786c0e0`. Nothing about the binder is stored in this repository, and no other file is needed to
load this folder (the shared binders of `D1_SCRIPTS_DIR` are not required, but harmless when set).

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = a live capture:
**none of this folder's content is labelled capture, because there is no live capture of this world**; **ours** = an arrangement we
chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row
or source gives, a placeholder of ours.

**The order is from row names only.** The eight phase rows are named for what they hold: `phase_gotobunker`, `phase_hubbunker`, `phase_gotosilo`, `phase_hubsilo`, `phase_gotoboss`, `phase_boss`, `phase_midboss`, `phase_outro`. The names fix the pairs (a goto phase before its hub, the boss after the boss door, the outro last). Where the mid-boss goes is **inferred**: the bunker hub's second objective is `pobj_gotomidboss`, so the mid-boss follows the bunker and comes before the silo; the silo hub's lock is `pt_oath_locked_boss`, so the boss follows the silo.

**No community source was consulted.** The brief for this script named no mechanic from the community and no page was read, so no mechanic or number is cited to the community. Every flow
below is read from row names and is labelled ours or inferred. A reviewer with the
D1 pages can compare the flows with the strike as it was played; where they differ, the pages win.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the
export's 50 bundle hashes; 10 match a name (the patterns tried and the hit rate are below), and the rest (ambient, public-event and object bundles, the empty ones and one audio bundle at most) hold neither a phase row nor an encounter of the strike. Four are the strike's own:

| Bundle | Group id | What it holds |
|---|---|---|
| `strike_oath` | `0xf58ad78e` | the eight phase rows (type 60), their objectives, triggers and volumes (44 rows) |
| `enc_oath_bridge` | `0xf5babc9e` | the bridge: the Fallen set and the Hive set (`sq_oath_h_*`) (72 rows) |
| `enc_oath_bunker` | `0xf71dac2a` | the bunker: outside, inside, the halls, the mid-boss and the Hive set (`_b`) of all of them (303 rows) |
| `enc_oath_silo` | `0xfa12681a` | the silo: four stages and their rooms, the boss (Korvik and the blind ogre), adds and the scan object (299 rows) |
| `strike_oath_audio` | `0x128a5b29` | dialogue and audio sequences (24 rows, not scripted) |

Here the encounters are named `enc_<strike suffix>_<region>` (`enc_oath_bridge`), not `<region>_<strike>` and not with a `_portalN` suffix, and the phase and audio bundles are `strike_<suffix>` and `strike_<suffix>_audio` (hit rate for the strike's own bundles: 5 of 5; the #506 scripts' `<world>_activity` pattern hit none). Candidate patterns tried: `<prefix><region>_<suffix><tail>`, `<prefix><suffix>_<region><tail>`, `<prefix><region><suffix>`, with prefix in {none, `enc_`, `strike_`, `act_`, `amb_`, `encounter_`} and tail in {none, `_activity`, `_audio`, `_amb1`, `_loot`, `_materials`, ...}; only the strike's own five, the world binder `story_common` and the shared names (a graveyard loot and materials bundle, `enc_foundry_amb1`, `public_common`) hit, 10 of 50 in all. The other 40 hold no phase row and no squad of the strike's three regions as far as the slice sets show (the strike's own regions bridge, bunker and silo each list one encounter bundle, all found), and are read as the public-space bundles of the slice sets this world shares with other strikes; that reading is not checked bundle by bundle. Each encounter bundle sits in the slice set of the region its name carries, which is the check that the match is not a hash coincidence.

## Phase to encounter mapping

Order is read from the names of the phase rows (there is no capture to check it against).

| # | Phase row | Region (slice set) | Encounter bundle | The phase |
|---|---|---|---|---|
| 1 | `phase_gotobunker` | `bridge` (24) | `enc_oath_bridge` | the Fallen hold the bridge, the reinforcement drop at its volume, to the bunker's dialogue trigger |
| 2 | `phase_hubbunker` | `bunker` (32) | `enc_oath_bunker` | outside, inside and the two halls' ambushes; then the way to the mid-boss (the inner door) |
| 3 | `phase_midboss` | `bunker` (32) | `enc_oath_bunker` | the mid-boss captain and his adds (the Fallen variant) |
| 4 | `phase_gotosilo` | `silo` (128) | none | goto the silo (the silo monitor) |
| 5 | `phase_hubsilo` | `silo` (128) | `enc_oath_silo` | four silo stages and their rooms, to the boss door's lock |
| 6 | `phase_gotoboss` | `silo` (128) | none | goto the boss room (the boss door's trigger) |
| 7 | `phase_boss` | `silo` (128) | `enc_oath_silo` | scan the ogre, kill Korvik and the blind ogre |
| 8 | `phase_outro` | `silo` (128) | none | `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions: each phase's `@phase` region is the region of the encounter it fights in (the goto phases of the silo and the boss play in the silo's slice, where their destination is). The start is `bridge`, a reading of ours: the compiler wants the start slice to be the slice of the first phase, and the first phase's fight is the bridge (the first encounter). The activity table's own start for this world is a stand-in (the first private slice set, `blast`), which has no encounter of the strike; the start here replaces it and has not been checked.

Replay (script seconds, from the test): `phase_gotobunker` begins at 0 s, `phase_hubbunker` 83, `phase_midboss` 232, `phase_gotosilo` 275, `phase_hubsilo` 295, `phase_gotoboss` 457, `phase_boss` 477, `phase_outro` 560, `activity_complete` at about 563 s with 27 assists; nearly all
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
- Which of the two variants of each fight a run gets: every encounter of the world has a Fallen set and a Hive set (`_b` or `_h_` squads; `pobj_midboss_fallen` and `_hive`, `pobj_gotosilo_fallen` and `_hive`). The rows carry both and no rule picking one. The Fallen set is placed, ours.
- The scan (`pobj_scanogre`): the scan object is placed with an interactable bound to it and the phase waits for one use; the scan's own rules are not in the rows.

## Not written (open items)

- The Hive variants of every fight (the `_b` squads, `sq_oath_h_*`), their objective rows (`pobj_midboss_hive`, `pobj_gotosilo_hive`) and the Hive mid-boss's wizard.
- The tripwires, bone traps, nanite colonies, pheromone clouds, the three seraph turrets with their destruction hop-ons, the punisher and the blocker, the ammo drops.
- The bunker doors and the silo's seventeen doors (devices), the final panel, the chains, the ogre's invulnerability hop-on, the boss's four action points, the quarantine volume.
- The squad groups (the rows list no children), the AI objectives, the phase's lock triggers (`pt_oath_locked_outer`, `pt_oath_locked_inner`), the getting-hivey trigger, the fake door's action point.
- The audio bundle; the first phase's player monitor (`pm_bunker`) and location row (`bunker`), the boss room's volume and monitor.
- Whether the strike starts on the bridge (above).

## Run it

```sh
node --test test/strikes_ttk_b.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `strike_oath.json`. The test compiles the folder (no
errors), checks that every declared member is a row of its bundle with the row's type (120 members), then
replays from phase 0 with an assist of 20 s and expects the 8 phases once each, in order,
`activity_complete` and `ended`, no failed thread, no "is not a row" log line (0 in this replay) and every assist logged (27 in this replay). The same test file runs the other
three strikes of the batch (`strike_tracker`, `strike_starfish`, `strike_turtle_dlc03`).

In the lab, the sidecar knob `D1_SCRIPTS_DIR_FOR=strike_oath=<this folder>` (one world per run, set in the profile's `[sidecar]` section; the lab's extra-settings list is itself split on `;`, so pass one entry) and
`D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 90, the same way King's Fall and the Vault of
Glass are loaded; no profile knob names it. Whether it runs in game has not been tried.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phases 1, 2 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phases 1, 2 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Objects placed for a step (ours)

Written by `tools/script-host/tools/strike-gen/objects.mjs`. This replaces anything above that calls these rows not written. The
rows are the content's; that they are made and in which step is ours. Offline only: whether they appear, and whether the client
reports a destroyed one, has not been seen in the game.

- phase 2: `nanite_colony_a[].o_siva_tendril_cloud` (3), `nanite_colony_b[].o_siva_tendril_cloud` (3), `nanite_colony_c[].o_siva_tendril_cloud` (3), `oath_bunker_tripwire[]` (10); the step also ends when the client reports all of `nanite_colony_a[].o_siva_tendril_cloud`, `nanite_colony_b[].o_siva_tendril_cloud`, `nanite_colony_c[].o_siva_tendril_cloud` destroyed (where the client's object reports are read, today only in the raids, so not here)
- phase 5: `nanite_colony_d[].o_siva_tendril_cloud` (3), `nanite_colony_e[].o_siva_tendril_cloud` (3), `nanite_colony_f[].o_siva_tendril_cloud` (3)

Left out:

- bone traps: the rows name them the Hive's and no row ties one to the enemies a step places (18 rows)
- pheromone clouds: the Hive's (the rows of The Wretched Eye name them so) and no row ties one to the enemies a step places (2 rows)
- The punisher, the blocker and the doors, the three seraph turrets, the ammo drops.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `strike_oath_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `strike_oath: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

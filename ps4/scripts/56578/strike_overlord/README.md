<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# strike_overlord: the project's own Shield Brothers script (build 56578)

BullShcript source for the strike Shield Brothers (world `strike_overlord`; activity 74 and the weekly and
nightfall strike activities that name the same world). It is **ours**: written for this project from the rows
of the content export. It is not Bungie's script and nothing here is copied from one (the existing
`strike_overlord` is a start-only stub that names the world and its start slice and nothing else). It is the
strike's own folder: load it with `D1_SCRIPTS_DIR_FOR=strike_overlord=<this folder>`. It is written the way
the four strikes of `cosmo_portal_2`, `mars_portal_1`, `mars_portal_2` and `venus_portal_2` were (see
`cosmo_portal_2/README.md` for the method).

Offline results only: the replay below is a unit test on the content export, with no emulator, no client and
no player. Nothing here says the strike works in game.

**The phase order, the start slice and the slice of each phase are from a live capture** (Xbox 360, build 51539) of
this same world, label `capture`; it is one run, so it gives an order and the slices the party moved through, not
timings or constants. Everything else (the flow inside a phase, which squads belong to which phase) is read from row
names and is labelled **ours** or **inferred**. An earlier version of this folder had the order from row names only;
where the capture disagreed, the capture won.

## Layout

| Path | What it is |
|---|---|
| `es/strike_overlord/strike_overlord.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/strike_overlord/strike_overlord/strike_overlord_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/strike_overlord/strike_overlord/enc_*_overlord.es` | one file per encounter bundle (squads, the encounter's flow) |
| `es/strike_overlord/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the boss interaction) |

## The binder is written from the rows

The world's own group (`0xf29221f5`, shared by the three Dreadnaught strikes) holds the lifetime, the
lifetime timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`. No script of this folder is its
script. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle
0xf29221f5`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, a count); **capture** = the live capture
(Xbox 360, build 51539) of this same world, one run: it is used for the phase order, the start slice and the
slice of each phase, and for nothing else (no timing is taken from it); **ours** = an arrangement we chose; **inferred**
= a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a
placeholder of ours.

**No community source was consulted.** Every flow below is read from row names and labelled ours or
inferred. A reviewer with the D1 pages can compare the flows with the strike as it was played; where they
differ, the pages win.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the export's
43 bundle hashes: 16 match a name (`strike_overlord`, `strike_overlord_audio`, `public_common`, and the
ambient `enc_<region>_amb` layers of seven regions, three of them with `_loot` and `_materials` bundles; the
block's, tower's and cell's ambient layers, `enc_block_amb` (552 rows, slice set 0), `enc_tower_amb` (113 rows,
slice set 136) and `enc_cell_amb` (88 rows, slice set 24), are the ones the sister strike `strike_pandora`
replaces with its own bundles). The strike's own encounter
bundles do **not** match `strike_<name>_<region>`, `enc_<region>_<name>`, `<region>_<name>` or any three- or
four-token `enc_`/`strike_` combination of the words of the rows (some millions of candidates, run for the
sister strike `strike_pandora`, which shares these regions); they are written by their group id and their
file names are ours:

| Bundle | Group id | Slice set (region) | What it holds |
|---|---|---|---|
| `strike_overlord` | `0xdb5602f1` | all | the seven phase rows (type 60), their objectives, triggers and locations |
| `enc_hold_overlord` (name not found) | `0xeff1b0c8` | 96 (`hold`) | the engine bay and hall squads, the firing line, the tank and its adds (179 rows) |
| `enc_deck_overlord` (name not found) | `0xce021118` | 88 (`deck`) | the performance, guard, fodder and rush squads, the lockdown and retreat volumes (120 rows) |
| `enc_crux_overlord` (name not found) | `0xfe74a4d7` | 80 (`crux`) | the Cabal rounds, the two bosses, the six device controls (102 rows) |
| `strike_overlord_audio` | `0xd1edbe7a` | all | dialogue and audio sequences (not scripted) |

The regions are the FNV-1 of `block`, `hold`, `deck` and `crux`, the names of the phase bundle's location
rows (all but `block`) and of slice sets 0, 96, 88 and 80. The tower's ambient layer (`enc_tower_amb`) and
the unnamed `0xe57d6be6` (slice set 136: a gateway, a cell door and an arena door) hold no phase's rows and
are not scripted. The
remaining bundles are the ambient layers shared by the Dreadnaught strikes, the world binder and object
bundles; they are the public or ambient layers other scripts own and are not scripted here.

## Phase order

The bundle lists the phases in no order and their names carry no numbers. The order is `capture` (Xbox 360, build 51539, this same
world; the row-name reading of the earlier version agreed with it): the party starts in the public slice set 152 (its
region name was not found, so the script writes its region hash `0x7DB16DB9`; slice set 0, `block`, is never visited) and
moves 152, 96 (`hold`), 88 (`deck`), 80 (`crux`). A goto objective is active in the slice before its destination and is done by a trigger volume in the destination, so a goto phase plays in the slice it leaves. In the crux the capture shows `pf_disable_turrets` going
active before `pf_kill_bosses` (the earlier version had the kill first, from row names).

| # | Phase row | Region (slice set) | Encounter bundle | The phase |
|---|---|---|---|---|
| 1 | `overlord_hold_goto_phase` | `0x7DB16DB9` (152, public) | `enc_hold_overlord` | the engine bay squads; a goto bound to the `hold` location, done on entering slice 96 |
| 2 | `overlord_hold_door_phase` | `hold` (96) | `enc_hold_overlord` | the hall squads and the firing line; a goto ending in its volume |
| 3 | `overlord_hold_tank_phase` | `hold` (96) | `enc_hold_overlord` | the tank's guards, the tank and its three rounds of adds (volume `pt_tank`) |
| 4 | `overlord_deck_goto_phase` | `hold` (96) | `enc_deck_overlord` | the deck's squads; a goto bound to the `deck` location |
| 5 | `overlord_crux_goto_phase` | `deck` (88) | none | a goto bound to the `crux` location, done on entering slice 80 |
| 6 | `overlord_crux_boss_phase` | `crux` (80) | `enc_crux_overlord` | the boss interaction, the arena volume, the six device controls (`pf_disable_turrets`), three Cabal rounds and the two bosses (`pf_kill_bosses`) |
| 7 | `overlord_crux_post_boss_phase` | `crux` (80) | none | `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions: the order and the slice sequence are `capture`; the slices of the goto phases follow from the goto rule and
are **inferred** where the capture does not show them directly. Open: the engine bay's squads (`enc_hold_overlord`,
slice set 96) are fought while the first phase is still in 152, and the boss wave starts with the controls
(ours: the capture gives the order of the two objectives, not what starts the wave).

Replay (script seconds, from the test): `overlord_hold_door_phase` begins at 44 s,
`overlord_hold_tank_phase` 110, `overlord_deck_goto_phase` 280, `overlord_crux_goto_phase` 403,
`overlord_crux_boss_phase` 426, `overlord_crux_post_boss_phase` 593, `activity_complete` at about 596 s with
29 assists; nearly all of it assist waits (20 s each) where a player would be the real wait. 113 declared
members, every one a row of its bundle with the row's type; no member is "not a row".

## Values that are not content rows

- Place triggers and phase ends: a scene script arms its place triggers when it starts, not after the fights before it; a trigger that is only polled and that nothing else resets is armed where its encounter begins; a phase whose only objective ends at its own place trigger ends on that trigger alone (the encounter keeps running on its own thread; the phases are marked in their `.esp`). All ours, inferred from the objective ending in a trigger row and from tester runs of 16 Dec (Winter's Run, The Sunless Cell).
- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective.esu`, `*_goto.esu`,
  `*_goto_area.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is. Ours.
- 3 s: the pause before the last phase completes the activity. Ours.
- `end_game(30)`: follows the #506 scripts' usage, unverified (e.g.
  `cosmo_portal_2`, which this folder follows).
- Test budgets (assist 20 s, 7200 s limit) are ours.
- The orders of the six engine bay and hall squads: the objective `objective_overlord_door_to_tank` has a task with each squad's
  own name, so they get that one. Offline only: not seen in game. The other squads of the hold get none from the script.
- The squads of each wave and their order, which squads answer which objective, and which of the plain and
  `_taken` variants the strike plays (the plain ones are placed): ours (the rows say none of it).
- That the six `o_device_control_*` objects are the controls of `pf_disable_turrets`, and that they are used
  after the bosses and not before: inferred from names.
- No hard wipe is armed (`@hard_wipe()` appears nowhere): retail's flags for this strike are unknown.

## Doors

The doors and vents are device rows (type 22), ordered only with `D1_AH_SCRIPTS_DEVICE_ROWS=1`. The positions and the
moments they change at are `capture` (one run); tying a moment inside a phase to our events is **inferred**. Offline only.

| Bundle (script) | Rows ordered |
|---|---|
| `0x3fb99687` (`enc_bow_overlord`) | the ship's bow door: open as the strike starts |
| `0x02a9932b` (`enc_doors_overlord`) | the wall door (hold goto), the engine bay and hangar doors (hall), the deck door (deck goto) |
| `0xeff1b0c8` (`enc_hold_overlord`) | the six vents: closed at the start, open for the hall, closed again when the tank is down |
| `0xf5e6b957` (`enc_hull_overlord`) | the hull door (deck goto), the crux door (crux goto) |
| `0x74c2d39e` (`enc_arena_overlord`) | the arena door and the boss door, open as the boss phase starts; the capture's shutting of the arena door is not written |

## Not written (open items)

- The `_taken` variants of the squads, the Taken turrets and goto-deck squads, the mines, the ammo
  squads and crates, the fx objects.
- The squad groups, the firing areas and their sets, the boss machines and safeguards, the central pillar and
  generator of the crux, the slippery and ultra-health hop-ons.
- The deck's retreat, hull and crux volumes (`pt_retreat01`, `pt_retreat02`, `pt_enter_hull`,
  `pt_enter_crux`), the dynamic objects and the racial loot.
- The objectives' own object rows (encounter bindings) and the `navigation` rows. (Waypoints are written:
  an objective's own nav point where it has one, and the phase's `_nav_point` for `pf_destroy_tank` and
  `pf_disable_turrets`, as the live capture carries it. `pf_kill_bosses` has none.)
  `pf_interact_boss_placement`'s object filter is declared and unused.
- The block's ambient layer (`enc_block_amb`, 552 rows: a blight and glyph encounter; no phase names it).

## Run it

```sh
node --test test/strikes_ttk_a.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `strike_overlord.json`. The test compiles the folder
(no errors), checks that every declared member is a row of its bundle with the row's type, then replays from
phase 0 with an assist of 20 s and expects the seven phases once each, in order, `activity_complete` and
`ended`, no failed thread and every assist logged. The same test file runs the other three strikes
(`strike_pandora`, `strike_reliquary`, `strike_kingpin`).

In the lab, the sidecar knob `D1_SCRIPTS_DIR_FOR=strike_overlord=<this folder>` (one world per run, set in the
profile's `[sidecar]` section) and `D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 74.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `strike_overlord_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `strike_overlord: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

## A party already past the spot (ours)

Ours: phase 2 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phases 1, 2, 4 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- after `pf_disable_turrets.finish()` in `overlord_crux_boss_phase`: `o_generator`

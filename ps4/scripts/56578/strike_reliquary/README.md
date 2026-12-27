<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# strike_reliquary: the project's own Fallen S.A.B.E.R. script (build 56578)

BullShcript source for the strike Fallen S.A.B.E.R. (world `strike_reliquary`; activity 72 and the strike
activities that name the same world). It is **ours**: written for this project from the rows of the content
export. It is not Bungie's script and nothing here is copied from one (the existing
`strike_reliquary` is a start-only stub that names the world and its start slice and nothing else). It is the
strike's own folder: load it with `D1_SCRIPTS_DIR_FOR=strike_reliquary=<this folder>`. It is written the way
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
| `es/strike_reliquary/strike_reliquary.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/strike_reliquary/strike_reliquary/strike_reliquary_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/strike_reliquary/strike_reliquary/enc_*_reliquary.es` | one file per encounter bundle (squads, the encounter's flow) |
| `es/strike_reliquary/*.esu` | small classes for rows that come in groups (the phase objective and its goto variants) |

## The binder is written from the rows

The world's own group (`0xf29221f5`, shared by the three Dreadnaught strikes' activity table entries) holds
the lifetime, the lifetime timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`. No script of this
folder is its script. The script host writes the binder in memory from the rows
(`synthesiseLifetimeBinders` in `tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a
lifetime binder for bundle 0xf29221f5`. No other file is needed to load this folder.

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
54 bundle hashes: 20 match a name (`strike_reliquary`, `strike_reliquary_audio`, `public_common`, and the
ambient `enc_<region>_amb1` layers of eleven regions with the `_loot` and `_materials` bundles of three).
The strike's own encounter bundles do **not** match `strike_<name>_<region>`, `enc_<region>_<name>`,
`<region>_<name>` or any three- or four-token `enc_`/`strike_` combination of the words of the rows (some
millions of candidates); they are written by their group id and their file names are ours:

| Bundle | Group id | Slice set (region) | What it holds |
|---|---|---|---|
| `strike_reliquary` | `0xcb4a0b0c` | all | the seven phase rows (type 60), their objectives, triggers and locations |
| `enc_hive_shore_reliquary` (name not found) | `0x3e36929d` | 120 (`hive_shore`) | the war satellite's waves (Hive, Taken and Fallen variants), the pod door, the private countdown prefab (244 rows) |
| `enc_mind_a_reliquary` (name not found) | `0x31978f1d` | 128 (`mind_a`) | Mind A: fodder, blight and Fallen squads, the arc hall, the carry (234 rows) |
| `enc_crypt_reliquary` (name not found) | `0xd420fc29` | 40 (`crypt`) | the crypt: three stages of Fallen fodder, the intro servitors, the boss squads (222 rows) |
| `strike_reliquary_audio` | `0x43d0e587` | all | dialogue and music sequences (not scripted) |

The regions are the FNV-1 of `hive_shore`, `mind_a` and `crypt`, the names of the phase bundle's location
rows and of slice sets 120, 128 and 40, and of `ball`, which is the activity table's start slice (set 8).
`ball` matches a short common word and no row names it, so it is the weakest of the names (it is used only
as the start region). The remaining bundles are ambient and public-event layers (the Dry Sea, the Delta,
the graveyard and the like: `amb_*` and `pf_event_*` prefabs), the dome A and dome C layers and the world
binder; they are the public or ambient layers other scripts own and are not scripted here.

## Phase order

The bundle lists the phases in no order and their names carry no numbers. The order is `capture` (Xbox 360, build 51539, this same
world; the row-name reading of the earlier version agreed with it): the party starts in the dry sea, slice set 88 (not
the activity table's start, `ball`, 8) and moves 88, 120 (`hive_shore`), 128 (`mind_a`), 40 (`crypt`). The objectives seen
going active, in order: `goto_drysea`, the war satellite's, the pod door and then the bubble to Mind A, then in Mind A the
destructible, `goto_carry_mind_a`, the contain objective and `goto_mind_a` (the earlier version had the goto first and
the contain objective before the destructible), then the crypt's fodder objective, `generic_objective_crypt_intro` and
`generic_objective_crypt`. A goto objective is active in the slice before its destination and is done by a trigger volume in the destination, so a goto phase plays in the slice it leaves.

| # | Phase row | Region (slice set) | Encounter bundle | The phase |
|---|---|---|---|---|
| 1 | `goto_drysea_phase` | `dry_sea` (88) | none | a goto ending in its volume, then the bubble bound to the `hive_shore` location |
| 2 | `warsat_hiveshore_phase` | `hive_shore` (120) | `enc_hive_shore_reliquary` | the war satellite's three waves |
| 3 | `goto_hiveshore_phase_reliquary` | `hive_shore` (120) | `enc_hive_shore_reliquary` | the pod door (an interaction), then the bubble bound to the `mind_a` location |
| 4 | `access_minda_phase` | `mind_a` (128) | `enc_mind_a_reliquary` | the destructible (blight squads), the carry (Fallen squads, a goto), contain (fodder), then a goto |
| 5 | `fodder_crypt_phase` | `mind_a` (128) | `enc_crypt_reliquary` | three stages of Fallen fodder, the catwalk volume, a goto ending on entering the crypt |
| 6 | `kill_crypt_phase` | `crypt` (40) | `enc_crypt_reliquary` | the intro servitors, then the Fallen and the boss squad |
| 7 | `cleanup_crypt_phase` | `crypt` (40) | none | `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions: the order, the start and the slice sequence are `capture`; that `fodder_crypt_phase` plays in 128 and ends on
entering 40 follows from the goto rule and is **inferred** (the capture shows the fodder objective and then slice 40).
Open: whether the last objective of Mind A, a goto into the place, is a goto or a marker of the end of that phase.

Replay (script seconds, from the test): `warsat_hiveshore_phase` begins at 45 s,
`goto_hiveshore_phase_reliquary` 111, `access_minda_phase` 178, `fodder_crypt_phase` 373, `kill_crypt_phase`
477, `cleanup_crypt_phase` 544, `activity_complete` at about 547 s with 25 assists; nearly all of it assist
waits (20 s each) where a player would be the real wait. 163 declared members, every one a row of its bundle
with the row's type; no member is "not a row".

## Values that are not content rows

- Place triggers and phase ends: a scene script arms its place triggers when it starts, not after the fights before it; a trigger that is only polled and that nothing else resets is armed where its encounter begins; a phase whose only objective ends at its own place trigger ends on that trigger alone (the encounter keeps running on its own thread; the phases are marked in their `.esp`). All ours, inferred from the objective ending in a trigger row and from tester runs of 16 Dec (Winter's Run, The Sunless Cell).
- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective.esu`, `*_goto.esu`,
  `*_goto_area.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is. Ours.
- 3 s: the pause before the last phase completes the activity. Ours.
- `end_game(30)`: follows the #506 scripts' usage, unverified (e.g.
  `cosmo_portal_2`, which this folder follows).
- Test budgets (assist 20 s, 7200 s limit) are ours.
- The squads of each wave and their order, which squads belong to which objective of `access_minda_phase`,
  and which of the three variants of the war satellite's waves the strike plays (the unprefixed ones are
  placed, not the `taken` or `fallen` ones): ours (the rows say none of it).
- That `test_squad_anchor` (with the bundle's only ultra) is the crypt's boss: inferred from its actor, and open.
- No hard wipe is armed (`@hard_wipe()` appears nowhere): retail's flags for this strike are unknown.

## Doors

The doors are device rows (type 22), ordered only with `D1_AH_SCRIPTS_DEVICE_ROWS=1`. The positions and the moments
they change at are `capture`; tying a moment inside a phase to our events is **inferred**. Offline only. The capture's
closing orders on the way (the Hive shore door to 0.45, the grenade blocker up) are not written, so nobody is shut out.

| Bundle (script) | Rows ordered |
|---|---|
| `0x3e36929d` (`enc_hive_shore_reliquary`) | the Hive shore door and its rumble |
| `0x31978f1d` (`enc_mind_a_reliquary`) | the story door, the two exits, the service tube door, the tubes, cores and arc lightning |
| `0xd420fc29` (`enc_crypt_reliquary`) | the transition door and the arena lights |

## Not written (open items)

- The Taken and Fallen variants of the squads, the private countdown prefab of the war satellite (its
  sequences, monitor and cover objects), the blight and polyp prefabs, the Taken mines, the ammo crates.
- The squad groups (`sqg_*`), the shank spawn machines, the firing areas, the kill volumes and the quarantine
  and spawn override volumes.
- Mind A's carry object and its receptacles (`specops_carry_seraph`), the destructible placement and the arc
  fences; the crypt's covers, shank doors, capacitors, arcs and slide and freeze hop-ons.
- The ghost scan (`ghost_scan_crypt`) and the two ghost lights of the pod door; the objectives' own object
  rows (encounter bindings), `pt_bubble` and the action points not used as waypoints. (Waypoints are
  written: an objective's own nav point where it has one, `ap_hiveshore_warsat` as the live capture
  carries it and `ap_contain_first` by analogy.)
- The audio bundle.

## Run it

```sh
node --test test/strikes_ttk_a.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `strike_reliquary.json`. The test compiles the folder
(no errors), checks that every declared member is a row of its bundle with the row's type, then replays from
phase 0 with an assist of 20 s and expects the seven phases once each, in order, `activity_complete` and
`ended`, no failed thread and every assist logged. The same test file runs the other three strikes
(`strike_pandora`, `strike_overlord`, `strike_kingpin`).

In the lab, the sidecar knob `D1_SCRIPTS_DIR_FOR=strike_reliquary=<this folder>` (one world per run, set in
the profile's `[sidecar]` section) and `D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 72.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `strike_reliquary_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `strike_reliquary: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

## A party already past the spot (ours)

Ours: phases 1, 3 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phase 2 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

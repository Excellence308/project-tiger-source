<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_cosmo_m2_dome_c: the project's own The Warmind script (build 56578)

BullShcript source for the story mission The Warmind (world `act_cosmo_m2_dome_c`; activity 170 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_cosmo_m2_dome_c=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the earlier story missions were (#515, #519, #520); the generator is `tools/script-host/tools/story-gen` (`warmind.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch3.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_cosmo_m2_dome_c/act_cosmo_m2_dome_c.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_cosmo_m2_dome_c/act_cosmo_m2_dome_c/act_cosmo_m2_dome_c_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_cosmo_m2_dome_c/act_cosmo_m2_dome_c/*.es` | one file per encounter bundle (the named one by its name, the others `bundle_<group id>.es`) |
| `es/act_cosmo_m2_dome_c/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the o1, o3a and o4b interactions) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire); **ours** =
an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice set 56** (`delta_s`), which matches the activity table's start.

**The slice sequence is `capture`:** one run of the live capture shows 56, 48, 88, 72 (`delta_s`, `delta_n`, `dry_sea`, `dome_c`). The objective order in that run is `capture`: `obj_m2_o1` (56), `obj_m2_o2a` and `obj_m2_o2b` (each active in 48 then 88), `obj_m2_o3` (88, announced again after 72), `obj_m2_o4a`, `obj_m2_o4b`, then the activity completes. Phase membership (row-name prefixes) gives, in that order, `phase00_delta_n`, `phase01_dry_sea`, `phase02_dome_c`, `phase03_dome_c`, `phase04_dome_c`. The trigger `obj_m2_o2a._player_trigger` and the monitor `pm_dry_sea` are served on entering 88, the monitor `pm_delta_n` on entering 48.

**The squads are the ones one run of the live capture serves, in the order it serves them.** The dome bundle `enc_dome_c_m2` (once 72 is entered): the first placement, the pipe room squads and the basement door (created open 1.3 s after both of the first pair are dead; the 56578 reference notes' timing, which waits for one of the two), the reinforcement, the guards with the early wave squads, the later guards, then the three waves (the first with `obj_m2_o4a`) and the second placement (with `obj_m2_o4b`); the first placement's console goes to device position 1 13.3 s after the last wave is dead (the 56578 reference notes' timing). Squads are pointed at the bundle's AI objective and given the task the 56578 reference notes give them, at its triggers and gaps (order and values only). The tier-2 twins of the second wave come with it (capture); their tasks are inferred from the squads they double. The tank and road bundles are served from the start until 72 is entered. The dry sea objects of `0x96268dc5` (the two antenna cages) are served by an area host and are in this world's export, so the script creates them as `obj_m2_o2b` starts (ours). Which objective each squad belongs to is ours. The sequence bundle `0x82945a01` is not written.

**One community source:** the basement door's opening (device position 1, 1.3 s after the pipe room's first pair is dead; ours waits for both squads, the reference for the second alone) and the first console's device position 1 (13.3 s after the last wave is dead) follow Blam Network's restored 56578 mission scripts (Fukugen Daihon, read from a local checkout; see THIRD_PARTY.md), as values, order and timing in our own words. Every other flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; one encounter matched a name (`enc_dome_c_m2`, found by hashing `enc_<region>_<mission>` candidates against the export's group ids); the road and dry sea bundles hold no name found, so their scripts are files named for their group id.

| Bundle | Group id | What it holds |
|---|---|---|
| `act_cosmo_m2_dome_c` | `0x79d97fdd` | the five phase rows (type 60), their objectives, triggers and volumes (59 rows) |
| `enc_dome_c_m2` | `0x85639451` | the dome's Fallen: pipe room, guards, waves, two placements (166 rows) |
| `bundle_51f665ba` | `0x51f665ba` | the road's tank and dropship tank, ambient squad prefabs (85 rows; no name found) |
| `bundle_6071a5f0` | `0x6071a5f0` | the road's Fallen and Hive squads, the Hive sea squads (62 rows; no name found) |
| `bundle_a2f66e1a` | `0xa2f66e1a` | a shared public bundle (the public Earth activities listed in `bubbles.tsv`): the vehicle grid placement `obj_placement_m2_o1` (no name found) |
| `bundle_96268dc5` | `0x96268dc5` | the dry sea: antenna cages, the o2b placement (169 rows; no name found) |

The regions `delta_n` 48, `delta_s` 56, `dome_c` 72 and `dry_sea` 88 each equal the region hash of that slice set, which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture`. The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `cosmo_m2_phase00_delta_n` | `delta_s` (56, the start) | o1 | `bundle_a2f66e1a`, road bundles | ready, the vehicle grid armed (inferred: the original mission script declares the placement but does not arm it), the road squads, done once a player has used the grid or is in `pm_delta_n`, whichever comes first (the area fallback is ours, kept so the mission cannot stall while the grid prompt is unverified in game) |
| 2 | `cosmo_m2_phase01_dry_sea` | `dry_sea` (88) | o2a (goto), o2b | `bundle_96268dc5` | o2a at its trigger; the antenna cages and the two amplifiers, then both scanned in either order (a net of ours of 180 s each) |
| 3 | `cosmo_m2_phase02_dome_c` | `dome_c` (72) | o3 | `enc_dome_c_m2` | the placement armed and the pipe room and guards placed; done once the placement is used (ours) |
| 4 | `cosmo_m2_phase03_dome_c` | `dome_c` (72) | o4a | `enc_dome_c_m2` | the three waves, done once they are dead (ours) |
| 5 | `cosmo_m2_phase04_dome_c` | `dome_c` (72) | o4b | `enc_dome_c_m2` | the Fallen tap destroyed (the client's `destructible_kill`; a net of ours of 180 s), `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: the first phase plays in the start slice (56), the dry sea phase in `dry_sea` (88) and the later three in `dome_c` (72), the slices their names carry; slice 48 is passed through and has no phase of its own.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`cosmo_m2_phase00_delta_n` begins at 0 s, `cosmo_m2_phase01_dry_sea` 23, `cosmo_m2_phase02_dome_c` 58, `cosmo_m2_phase03_dome_c` 80, `cosmo_m2_phase04_dome_c` 146, `activity_complete` at about 173 s with 12 assists. Most of it is assist waits where a player would be the real wait; the figures are the replay's own, not the mission's.
The test also checks that every declared member (64 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 180 s: the net on each amplifier's scan and on the Fallen tap's destruction, for a report that never comes. Ours.
- 9 s: an amplifier's scan, from its use to its end (one run of the live capture). The objective has one nav point, at the first amplifier: the host sends one per objective.
- Which squads each objective counts, and where and when each is placed, are ours (one run of the live capture serves them and says no more).

## Not observable (open)

Dialogue, music and cinematics (playback and state), trigger conditions and firing, counters, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: what completes `obj_m2_o1`, `obj_m2_o2b`, `obj_m2_o3` and `obj_m2_o4a/b` beyond our readings; how the capture's early wave 2 squads map to the rows (the tier-2 rows are only a and b); the o2b placement objects.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue and music sequences (the sequence bundle `0x82945a01`) and the objectives' own incoming and completion lines beyond waiting on them.
- The phase volumes `tv_obj_m2_o2b`, `tv_obj_m2_04a`, `tv_obj_m2_04b`, the action point `ap_m2_o4a`, the o2b placement objects (`obj_m2_o2b._objects`, `obj_m2_o2b_placement`) and the objectives' phase-side objects and nav points.
- The other tier-2 squads, the stairs ambush squad, the spawn monitors and triggers, the wave announce sequence and the firing areas of the dome bundle; the ambient squad prefabs of the tank bundle; the fourth sea cave squad and exploratory squad of the road bundle.
- The other slice bundles (patrols, chests, events, ambient squads of the world).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch3.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phase 2 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phase 1 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_cosmo_m2_dome_c_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_cosmo_m2_dome_c: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

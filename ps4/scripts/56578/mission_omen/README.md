<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_omen: the project's own Enemy of My Enemy script (build 56578)

BullShcript source for the story mission Enemy of My Enemy (world `mission_omen`; activity 254 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_omen=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`omen.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch6.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_omen/mission_omen.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_omen/mission_omen/mission_omen_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_omen/mission_omen/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for any) |
| `es/mission_omen/*.esu` | small classes for rows that come in groups (the phase objective and its variants, no other class) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 8**, which matches the fixture. It is a slice whose region name was not found, so the script writes its region hash `0x2C0A62EE`.

**The slice sequence is `capture`:** one run of the live capture shows 8, 96, 152 (`hold` is 96, `wall` 152). The objective order in that run is `capture`: weaken the Cabal and enter the ship in 8; use the computer in 8 and then 96; the goto to the Wall in 96 and then 152; scout the wall, scout the rupture, scan the first statue and scan the other statues in 152; approach, contain and enter the rupture in 152; defeat the gatekeeper in 152; then the activity completes. The activate-rupture phase's own approach, contain and enter objectives never activate in that run and are not scripted. The type-60 order of the phase rows in that run is `capture`.

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The Cabal ship's squads in the order that run shows them (the initial Cabal and Hive squads, the thralls, the drop troops, the dropship, the reinforcements, then the miniboss and advance fodder); the hold's squads, served on the entry to 96; the Wall's squads, served on the entry to 152, in the order that run shows them, split by us over the four objective groups. The boss fodder squads are read as the six `_sq_hive_boss_fodder_*` squads that do not name a Taken thrall (open).

**The doors and the gateway are ordered as one run of the live capture orders them;** where this script has no event of its own for an order (the stern door, the bow door's opening) the moment is inferred and the script says so. Closing orders on anything that blocks the way are not written, so that nobody is shut out. Most are device rows (type 22), sent only with `D1_AH_SCRIPTS_DEVICE_ROWS=1`.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; no name was found for the three squad bundles of the visited slices, so each is a file named for its group id. `0x9368148a` holds the mission's dialogue and music sequences (26 rows) and is not written; the bundles of the slices the party never visits (`0x9e35e180`, `0x92fe2532`, `0x7be54fcf`, `0x307f4d66`, `0xf5e6b957`, `0xe617722b`, `0xe57d6be6` and the ones beside them) are not used. `0x3fb99687`, served in 152, holds the bow door.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_omen` | `0xc4a08a41` | the six phase rows (type 60), their objectives, triggers and volumes (128 rows) |
| `bundle_66bd8c9f` | `0x66bd8c9f` | the Cabal ship: the Cabal and Hive squads, the dropship, the hop-ons (94 rows) |
| `bundle_1c988963` | `0x1c988963` | the hold: the front, mid and final room squads, the terminal (80 rows) |
| `bundle_14d44d70` | `0x14d44d70` | the Wall: the Rocksteady, the Hive squads, the statues, the echo boss, the gateway (298 rows) |
| `bundle_3fb99687` | `0x3fb99687` | the bow door (6 rows) |

The regions `hold` 96 and `wall` 152 each equal the region hash of that slice set, and `0x2C0A62EE` is that of slice set 8 (a slice whose name was not found).

## Phases and objectives

Order is `capture`. The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `goto_hold_phase` | `0x2C0A62EE` (8, the start) | weaken the Cabal, enter the ship | `bundle_66bd8c9f` | ready; the ship fight until the four initial Cabal squads are dead (ours), then the miniboss; the start-next-phase trigger |
| 2 | `use_hold_computer_phase` | `0x2C0A62EE` (8, then 96) | use the computer | `bundle_1c988963` | the hold's squads, done once they are dead (ours) |
| 3 | `goto_wall_phase` | `hold` (96, then 152) | goto the wall | none | the wall monitor's count; three triggers declared |
| 4 | `activate_rupture_phase` | `wall` (152) | scout the wall, scout the rupture, scan the first statue, scan the other statues | `bundle_14d44d70` | the wall squads; the entry and retreat triggers; the statue trigger; a wait (open value, ours) |
| 5 | `contain_rupture_phase` | `wall` (152) | approach, contain, enter the rupture | `bundle_14d44d70` | the gate trigger; the portal thralls, done once dead (ours); the enter trigger |
| 6 | `kill_gatekeeper_phase` | `wall` (152) | defeat the gatekeeper | `bundle_14d44d70` | the echo and the boss fodder, done once the echo is dead (ours); the echo's entrance performance (the content's key 0xD6EA3EF0, `boss_performance`); `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`use_hold_computer_phase` begins at 46 s, `goto_wall_phase` 70, `activate_rupture_phase` 93, `contain_rupture_phase` 175, `kill_gatekeeper_phase` 246, `activity_complete` at about 272 s with 11 assists (the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (119 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 300 s: the longest wait for the scan of the terminal and of each statue, so that a scan the game never reports does not stop the mission. Open value, placeholder of ours.
- 3 s: the wait before the activity completes. Open value, ours.
- Which squads each objective counts, which trigger ends which objective (read from the row names) and that the echo is the gatekeeper are ours.
- The two lines on the Cabal ship: `_seq_enter_cabal_ship` as its door is reached, `_seq_scan_cabal_terminal` once the terminal is scanned. The recording shows the rows starting; which moment each belongs to is inferred from the transcript (destinypedia) and the rows' lengths.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: what weakens the Cabal; what using the computer is; the three never-active objectives of the activate-rupture phase; the wall trigger and the Rocksteady's death trigger (no volume row); the open-breech-door trigger and the phase's other rows with no phase prefix; the conditions of every trigger.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The dialogue and music sequences (`0x9368148a`) and the objectives' own incoming and completion lines beyond waiting on them. The Wall bundle's own sequence row `seq_rupture_denial` (name hash 1986483010, in the content export) is not cued either: a recording of the original has the row, but no step of ours is its moment, so the scripts never play it.
- The hold-to-breach and hold-to-wall door devices, the taken lure object and device, the music score, the nav points and action points, the open-breech-door trigger and volume (no phase prefix).
- The ship's second-tier squads (`_t2`), the rearguard phalanx, the invulnerability and half-damage hop-ons and filters, the dropship's command scripts.
- The hold's front-room psions and nook fodder, the mid room's catwalk anchor, the room triggers.
- The Wall's gateway prefab's other objects (its device and object are written, and the push volumes a recording of the original has from the moment the wall's area loads: `_o_gateway_push_1`, `_o_gateway_push_2` and `_o_gateway_extended_push[0..3]`), the blight objects, the explosive thrall and the other Taken thralls, the cheese punish squads other than the one under the portal, the boss knights, the second-tier squads, the wall trigger, the Rocksteady's death trigger, the thrall trackers and the portal anchors' spawn information.
- The squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch6.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phase 1 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phase 1 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_omen_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_omen: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

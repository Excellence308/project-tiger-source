<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_pursuit: the project's own A Kell Rising script (build 56578)

BullShcript source for the story mission A Kell Rising (world `mission_pursuit`; activity 214 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_pursuit=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #524); the generator is `tools/script-host/tools/story-gen` (`pursuit.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch7.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_pursuit/mission_pursuit.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_pursuit/mission_pursuit/mission_pursuit_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_pursuit/mission_pursuit/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for any) |
| `es/mission_pursuit/*.esu` | small classes for rows that come in groups (the phase objective and its variants, no other class) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 8** (`baby_dock`), which matches the fixture.

**The slice sequence is `capture`:** one run of the live capture shows 8, 48, 184 (`baby_dock` is slice set 8, `dock` 48 and `thieves_den` 184). The objective order in that run is `capture`: the pike goto, the pool goto and the kill-tank objective in 8; the Skolas goto in 8 and then 48; damage Skolas, the summit goto and kill summit in 48; the ledge goto in 48 and then 184; the mesa and pit kills in 184; then the activity completes. The type-60 order of the phase rows in that run is `capture` for four of them (baby dock, dock, thieves den, thieves den boss); the fifth (`phase_thieves_den_end`) is **inferred** last.

**Overlapping objectives run one after the other here.** That run shows the mesa and pit kill objectives both active and both staying active until the activity completes, the mesa first. The script runs the mesa objective, then the pit objective, in that order (**ours**; the overlap is not written). In that run the pit's squads change before the mesa's, and the script places the mesa's first because it follows the objective order: which squads each objective counts is ours (open).

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The baby dock's squads (the pool skiff, the first-wave Dreg pairs, the second-wave Shank pairs, the deck servitor and the deck Shanks) in the kill-tank objective; the cliff's squads, served on the entry to 48, in the order that run shows them, split by us over the damage-Skolas and kill-summit objectives, with the laser web objects created for the last; the den's ledge squads, then the pit's three waves and the mesa's squads. The spider tank, the tunnel Dregs, the third pool wave, the Shank snipers of the cliff and the summit squads never change in that run and are not written.

**Trigger rows are `row`; what each gates is inferred.** The five objective triggers (pike, pool, Skolas, summit, ledge) are the goto objectives' own and end their objectives; the cliff's exploder and skiff triggers and the den's intro-spawn, ledge and Skolas-flee triggers are declared and the script waits on them where their names say what they place (inferred; trigger firing is never on the wire).

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`mission_pursuit`); no name was found for the three encounter bundles of the visited slices, so each is a file named for its group id. The phase bundle also holds the mission's dialogue and music sequences (not written); the bundles of the slices that run never visits are not used.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_pursuit` | `0x77151182` | the five phase rows (type 60), their objectives, triggers, volumes and the dialogue and music sequences (97 rows) |
| `bundle_6d57825c` | `0x6d57825c` | the baby dock: the pool, deck and tunnel squads, the spider tank, the firing areas (83 rows) |
| `bundle_53a9d3d7` | `0x53a9d3d7` | the cliff: the flat and cliff squads, the summit squads, the laser web objects, Skolas's flee performance (88 rows) |
| `bundle_a4930efa` | `0xa4930efa` | the thieves' den: Skolas's squad, the ledge, mesa and pit squads and triggers (76 rows) |

The regions `baby_dock` 8, `dock` 48 and `thieves_den` 184 each equal the region hash of that slice set.

## Phases and objectives

Order is `capture` except the last phase, which is inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_baby_dock_main` | `baby_dock` (8, the start) | pike (goto), pool (goto), kill the tank | `bundle_6d57825c` | ready; the two triggers; the seven squad steps, each done once dead (ours) |
| 2 | `phase_dock_main` | `baby_dock` (8, then 48) | Skolas (goto), damage Skolas, summit (goto), kill summit | `bundle_53a9d3d7` | the flat Dregs; the cliff squads behind two triggers; the last Dregs and the laser web objects |
| 3 | `phase_thieves_den_main` | `dock` (48, then 184) | ledge (goto) | `bundle_a4930efa` | the ledge squads behind the intro-spawn trigger; the ledge and Skolas-flee triggers |
| 4 | `phase_thieves_den_boss` | `thieves_den` (184) | kill the mesa, kill the pit (sequential here) | `bundle_a4930efa` | the mesa squads, then the pit's three waves, each done once dead (ours) |
| 5 | `phase_thieves_den_end` | `thieves_den` (184) | none | none | `set_activity_complete()` after a short wait (open value), the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`phase_dock_main` begins at 194 s, `phase_thieves_den_main` 368, `phase_thieves_den_boss` 471, `phase_thieves_den_end` 557, `activity_complete` at 560 s with 26 assists (the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (109 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- Squad tasks, their triggers and the gaps between steps follow the 56578 reference notes (values and order only; the code and words are ours). A wait on a trigger or a health reading that could hang is capped (the caps are ours). Not seen in game yet.
- 3 s: the wait before the activity completes. Open value, ours.
- Which squads each objective counts, that the objective steps are sequential, and what damages Skolas are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: what the kill-tank objective counts (the tank squad never changes in that run); what damages Skolas; the summit squads; the conditions of every trigger; the cinematics; the order of the overlapping mesa and pit objectives against their squads; the last phase.
A section that waits on an in-game trigger whose condition is inferred from its row name would stall the mission in game if that trigger never fires (open). Everything the scripts do about them is ours and labelled so above.

## Not written

- The dialogue and music sequences and the objectives' own incoming and completion lines beyond waiting on them.
- The phase bundle's block, tank, cove, baby-exit, dock-exit, Skolas-ambush, music-cue and second-reveal volumes (no phase prefix), the nav points and the dock's fallen door object.
- The baby dock's tunnel Dregs, spider tank and third pool wave; the skiff's entry and exit points; the cliff's Shank snipers, summit Vandals and captain, teleport point, kill volumes and dock monitor; the den's skiff entry and exit points and pit announce audio.
- Skolas's flee performance (declared, not driven). The cliff bundle's flee trigger is waited on; crossing it removes his squad (whether he visibly leaves is not yet seen in game).
- The firing areas and the squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch7.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_pursuit_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_pursuit: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

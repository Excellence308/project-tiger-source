<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_marathon_warlock: the project's own Bottle the Arc script (build 56578)

BullShcript source for the quest Bottle the Arc (world `mission_marathon_warlock`; activity 249). It is **ours**: written for this
project from the rows of the content export. It is not Bungie's script: the repo holds no script for this world.
The activity host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_marathon_warlock=<this folder>`. It is
written the way the strikes were (#506, `tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #530); the generator is
`tools/script-host/tools/story-gen` (`marathon_warlock.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch11.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## What the live capture backs, and what it does not

Two runs of the live capture (Xbox 360, build 51539) of this world exist, one of them complete (446 s). Its host served 199 distinct keys, all in this world (198 of 198 of our slice-0 keys), and the start slice was 1.

**No objective timeline was extracted from it.** The order of the phases and objectives, the squad assignments and every wait below are inferred from the row names (the way #530
did for King of the Mountain, The Plaguelands and The Iron Tomb), and the way to confirm them is a lab run. The capture backs the world's identity and its start slice, nothing else.

**Known difference, harmless:** our world table starts this world in slice 0 (`activities.txt`, activity 249: `start=0`); the capture starts in slice 1. The world's two slice sets share one region hash, so the script's `@start_slice` names the one region and holds either. Slice 1 serves only the phase bundle; the encounter bundles are served in slice 0.

## Layout

| Path | What it is |
|---|---|
| `es/mission_marathon_warlock/mission_marathon_warlock.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_marathon_warlock/mission_marathon_warlock/mission_marathon_warlock_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_marathon_warlock/mission_marathon_warlock/bundle_*.es` | one file per encounter bundle (three), named for its group id (no name found for any) |
| `es/mission_marathon_warlock/*.esu` | small classes for rows that come in groups (the cutscene class) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = the live capture (Xbox 360, build 51539) of this same world, for the world's identity and start slice only;
**inferred** = a reading of ours from the row names, the bundle structure and the slice sets the bundles are served in, with the way to confirm it (a lab run); **ours** = an arrangement we chose;
**open value** = a number that no row or source gives, a placeholder of ours (each is marked `# open value: ours` in the script).

**The start slice is 1 in the capture** (slice 0 in our table), in the one region the two slice sets share (`0xB5B5F1FE`; no name was found for it, so the script writes the hash).

**The phases** are the four type-60 rows (`cleanse_arc_01_phase`, `attune_arc_02_phase`, `attune_arc_cinematic_02a_phase`, `unleash_arc_03_phase`); their numbers give the order (the cinematic 02a after 02: inferred). The objectives are the three `pf_obj_*` rows (cleanse, attune, unleash), one per numbered phase.

**The squads and objects** are the three encounter bundles' (all served in slice 0): `0x89f003d7` (the meditation sites and the arc waves alpha, beta and gamma) with the cleanse and unleash phases, `0x5520742a` (the encounters, the infinite cycle and the seekers) and `0x81a527d2` (the lead objects) with the attune phase. Which belongs to which phase is inferred from the names, and the steps inside are ours.

The squad and object rows the scripts place are rows of the 56578 export, in bundles served in the world's own slice sets; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle's name was not found (`0x9b7e4984`), so the root names it by its group id; no name was found for the three encounter bundles either, so each is a file named for its group id.

| Bundle | Group id | What it holds |
|---|---|---|
| (`0x9b7e4984`) | `0x9b7e4984` | the phase rows (type 60), three objectives, the arc waves, the cinematic, sequences and monitors (75 rows) |
| `bundle_89f003d7` | `0x89f003d7` | slice 0: the meditation sites, ambient squads, arc wave objects (123 rows) |
| `bundle_5520742a` | `0x5520742a` | slice 0: the three encounters, the infinite cycle, the seekers (113 rows) |
| `bundle_81a527d2` | `0x81a527d2` | slice 0: the five lead sequence objects and a volume (6 rows) |

The region `0xB5B5F1FE` is the region hash of both slice sets (0 and 1).

## Phases and objectives

Order is inferred (above): the numbers in the phase names. The objectives of a phase are listed in the order of the phase files.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `cleanse_arc_01_phase` | `0xB5B5F1FE` (0 and 1, the start) | `pf_obj_cleanse_arc` | `bundle_89f003d7` | ready; the ambient squads; three meditation sites, each reached (inferred) and fought (ours) |
| 2 | `attune_arc_02_phase` | `0xB5B5F1FE` | `pf_obj_attune_arc` | `bundle_5520742a`, `bundle_81a527d2` | the linear arc waves; encounters 0, 1 and 2 one after the other (ours); the cycle, the seekers and the cycle waves; the cutscene trigger (inferred) |
| 3 | `attune_arc_cinematic_02a_phase` | `0xB5B5F1FE` | none | none | the cinematic `pf_135f_lit` |
| 4 | `unleash_arc_03_phase` | `0xB5B5F1FE` | `pf_obj_unleash_arc` | `bundle_89f003d7` | the arc waves alpha, beta and gamma; a 10 s wait (open value, ours); the sequences; `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: every phase is in the one region the world has (both slice sets).

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`attune_arc_02_phase` begins at 134 s, `attune_arc_cinematic_02a_phase` 257, `unleash_arc_03_phase` 277, `activity_complete` at about 318 s with 15 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (119 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice (and that the capture's start slice is one of the world's), that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance, including the elements of an array of class instances), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 10 s: what ends the unleashing; 5 s twice: the pause between the arc waves. Open values, ours.
- That the meditation monitors are bound to the objective volumes of the same number, which squads belong to which encounter and the order of the encounters are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives (the capture gives no timeline), failure and retry, checkpoints and rewards are in neither the rows nor the capture as it is used here.
Open: everything about the order (the way to confirm it is a lab run); what kills the Vex in the unleashing; the conditions of every trigger; the cycle's real end.
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger or a monitor whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

- The dialogue and music sequences (the music score row and the later meditation sequences), the objectives' own incoming and completion lines beyond waiting on them.
- The ambient lightning effect objects (22) and the lightning effect trigger, the nav points, the meditation progress monitors, volumes and effects.
- The respawn squads and dropships of the meditation sites and the pilots (squad members).
- The firing areas and influencer sets, the squad groups (the rows list no children), the infinite super hop-on and the cycle monitors.
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch11.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_marathon_warlock_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_marathon_warlock: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

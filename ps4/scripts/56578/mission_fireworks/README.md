<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_fireworks: the project's own Beauty in Delivery script (build 56578)

BullShcript source for the quest Beauty in Delivery (world `mission_fireworks`; activity 460). It is **ours**: written for this
project from the rows of the content export. It is not Bungie's script: the repo holds no script for this world.
The activity host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_fireworks=<this folder>`. It is
written the way the strikes were (#506, `tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #530); the generator is
`tools/script-host/tools/story-gen` (`fireworks.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch12.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## There is no capture behind this script

**No live capture of this world exists** (no run of the live capture, Xbox 360, build 51539, covers it). So nothing is taken from one: the order of the phases and objectives,
the start slice, the squad assignments and every wait below are inferred from the row names, the bundle structure and the slice sets (the way #530 did for King of the Mountain,
The Plaguelands and The Iron Tomb), and the way to confirm them is a lab run.

The world has one slice set (0) and one region, `pvp_cosmobattle`; the script starts there, as our world table does (`activities.txt`, activity 460: `start=0`). There is no known difference, and with no capture no unknown one either.

## Layout

| Path | What it is |
|---|---|
| `es/mission_fireworks/mission_fireworks.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_fireworks/mission_fireworks/mission_fireworks_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_fireworks/mission_fireworks/bundle_*.es` | one file per encounter bundle (one), named for its group id (no name found for any) |
| `es/mission_fireworks/*.esu` | small classes for rows that come in groups (the objective class) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **inferred** = a reading of ours from the row names, the bundle structure and the slice sets the bundles are served in, with the way to confirm it (a lab run);
**ours** = an arrangement we chose; **open value** = a number that no row or source gives, a placeholder of ours (each is marked `# open value: ours` in the script).
Nothing is labelled capture: there is none.

**The phases** are the three type-60 rows (`phase_approach`, `phase_defend`, `phase_finale`); the order is inferred from the names. **The objectives** are the five `pobj_*` rows (approach; locate and defend; Gjallarhorn and finale), in the order of the export's rows (inferred).

**The squads and objects** are the one encounter bundle's (`0x5a332d63`, 73 squads): the scouts, snipers, pikes and guards with the approach phase, the right, centre, centre melee and left waves (the export's four defend enemy objectives, in that order: ours) with the defend phase, and the spider tanks, pikes, tank-dropping skiffs and the tower's squads with the finale. The grouping is inferred from the names. The Ghost's forge and the Gjallarhorn are interactions (an object with an interactable bound to it, done once used: ours).

The squad and object rows the scripts place are rows of the 56578 export, in bundles served in the world's own slice sets; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`mission_fireworks`: the FNV-1 of that name is the bundle's group id); no name was found for the encounter bundle, so it is a file named for its group id. The region `pvp_cosmobattle` is the FNV-1 name of the region hash.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_fireworks` | `0x8dfd8722` | the phase rows (type 60), five objectives, two triggers and their volumes, the objects and sequences (45 rows) |
| (`0x331a99c2`) | `0x331a99c2` | the music (1 row); not written |
| `bundle_5a332d63` | `0x5a332d63` | the world's one slice set: 73 squads, the heavy ammunition and prop objects, path points and firing areas (297 rows) |

The region `pvp_cosmobattle` equals the region hash of the world's one slice set (0).

## Phases and objectives

Order is inferred (above): the phase names and the order of the export's rows. The objectives of a phase are listed in the order of the phase files.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_approach` | `pvp_cosmobattle` (0, the start) | `pobj_approach` | `bundle_5a332d63` | ready; the approach squads in three groups; the approach trigger (inferred) |
| 2 | `phase_defend` | `pvp_cosmobattle` | `pobj_locate`, `pobj_defend` | `bundle_5a332d63` | the locate trigger (inferred); the Ghost's forge used (ours); the hill objects, the heavy ammunition and four waves |
| 3 | `phase_finale` | `pvp_cosmobattle` | `pobj_gjallarhorn`, `pobj_finale` | `bundle_5a332d63` | the Gjallarhorn used (ours); the tanks, pikes and tower squads; a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: the world has one slice set.

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`phase_defend` begins at 64 s, `phase_finale` 195, `activity_complete` at about 286 s with 14 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (105 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the pause before the end. Open value, ours.
- The order of the four defend waves, that the defend starts on the Ghost's forge being used, which squads belong to the approach, defend and finale, are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives (there is no capture), failure and retry, checkpoints and rewards are in the rows only as names.
Open: everything about the order (the way to confirm it is a lab run); what the countdown hill and the circle do; the defend's progress and warning sequences; the conditions of the two triggers.
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger or a monitor whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

- The dialogue and music sequences, the objectives' own incoming and completion lines beyond waiting on them, the three nav points and the zone volume.
- The six enemy objectives, the squad members (the skiffs' pilots and the spider tanks) and the two skiff passengers, the path points of the skiffs.
- The firing areas and influencer sets, the four squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch12.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_fireworks_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_fireworks: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

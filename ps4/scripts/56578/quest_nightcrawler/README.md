<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# quest_nightcrawler: the project's own The Archon-Slayer script (build 56578)

BullShcript source for the quest The Archon-Slayer (world `quest_nightcrawler`; activity 222). It is **ours**: written for this
project from the rows of the content export. It is not Bungie's script: the repo holds no script for this world.
The activity host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=quest_nightcrawler=<this folder>`. It is
written the way the strikes were (#506, `tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #530); the generator is
`tools/script-host/tools/story-gen` (`nightcrawler.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch13.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## There is no capture behind this script

**No live capture of this world exists** (no run of the live capture, Xbox 360, build 51539, covers it). So nothing is taken from one: the order of the phases and objectives,
the start slice, the squad assignments and every wait below are inferred from the row names, the bundle structure and the slice sets (the way #530 did for King of the Mountain,
The Plaguelands and The Iron Tomb), and the way to confirm them is a lab run.

The world has 13 slice sets (8 to 112, in steps of 8). The script starts in `wormway` (slice set 112), the region of the first phase row in the export (inferred); our world table starts the world in slice set 24 (`ps4/fixtures/56578/scripts/activities.txt`, activity 222: `start=24`, a stand-in of the generated table, not a finding), which is not served by any phase, and that start is **not changed** here. The script's first phase is therefore in a slice set other than the table's; with no capture, which slice set a party really starts in is not known and a lab run is the way to find out.

## Layout

| Path | What it is |
|---|---|
| `es/quest_nightcrawler/quest_nightcrawler.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/quest_nightcrawler/quest_nightcrawler/quest_nightcrawler_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/quest_nightcrawler/quest_nightcrawler/bundle_*.es` | one file per encounter bundle (three), named for its group id (no name found for any) |
| `es/quest_nightcrawler/*.esu` | small classes for rows that come in groups (the objective classes, the dropship prefab class) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **inferred** = a reading of ours from the row names, the bundle structure and the slice sets the bundles are served in, with the way to confirm it (a lab run);
**ours** = an arrangement we chose; **open value** = a number that no row or source gives, a placeholder of ours (each is marked `# open value: ours` in the script).
Nothing is labelled capture: there is none.

**The phases** are the three type-60 rows (`phase_wormway`, `phase_lowercitadel`, `phase_lowercitadel_end`); the order is inferred from their names and the order of the export's rows. **The objectives** are `turret_trigger_volume_objective` and `kill_thrall_generic_objective` (wormway) and `ledge_trigger_volume_objective` and `kill_captain_generic_objective` (lowercitadel); each has an incoming and a completion line, and the two `trigger_volume` objectives have a volume and a player trigger of their own.

**The squads** are the three encounter bundles' of the two regions the phases play in: `0x94725a35` (wormway, slice set 112: ten squads and two dropship prefabs), `0x651ac41f` (the halls and the arena, slice set 40: 16 squads and eight player triggers) and `0x49082d24` (the deck and the captain's chamber, slice set 40: the captain's squads, two dropship prefabs and a skiff monitor). Which squad belongs to which step is inferred from the names: the wisdom and strength halls wait for the trigger of their name, as do the two dropship groups; the order inside a section (left and right before mid before the wizards, the deck before the chamber, the captain last) is ours.

The squad and object rows the scripts place are rows of the 56578 export, in bundles served in the world's own slice sets; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`quest_nightcrawler`: the FNV-1 of that name is the bundle's group id); no name was found for the three encounter bundles, so each is a file named for its group id. The regions `wormway` and `lowercitadel` are the FNV-1 names of the region hashes of slice sets 112 and 40; so are `hellmouth` (16), `strength` (88), `uppercitadel` (96) and `wisdom` (104), which no phase plays in.

| Bundle | Group id | What it holds |
|---|---|---|
| `quest_nightcrawler` | `0xed15ff26` | the phase rows (type 60), the four objectives, the dialogue and music sequences and the nav points (33 rows) |
| `bundle_94725a35` | `0x94725a35` | slice set 112 (wormway): the wormway squads and two dropship prefabs (74 rows) |
| `bundle_651ac41f` | `0x651ac41f` | slice set 40 (lowercitadel): the halls and the arena, 16 squads (103 rows) |
| `bundle_49082d24` | `0x49082d24` | slice set 40 (lowercitadel): the deck and the captain's chamber (72 rows) |

The region `wormway` equals the region hash of slice set 112 and `lowercitadel` that of slice set 40.

## Phases and objectives

Order is inferred (above): the phase names and the order of the export's rows. The objectives of a phase are listed in the order of the phase files.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_wormway` | `wormway` (112, the start) | `turret_trigger_volume_objective`, `kill_thrall_generic_objective` | `bundle_94725a35` | ready; the left and right squads while the party goes to the turret volume (inferred), then the mid squads, the wizards and the two dropships |
| 2 | `phase_lowercitadel` | `lowercitadel` (40) | `ledge_trigger_volume_objective`, `kill_captain_generic_objective` | `bundle_651ac41f`, `bundle_49082d24` | the wisdom and strength halls on their triggers (inferred) while the party goes to the ledge; then the arena, the deck and the captain's chamber, one after the other |
| 3 | `phase_lowercitadel_end` | `lowercitadel` | none | none | a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: the first phase is in wormway and the other two in lowercitadel, the two regions whose slice sets serve the encounter bundles; the other eleven slice sets of the world have no phase.

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`phase_lowercitadel` begins at 149 s, `phase_lowercitadel_end` 600, `activity_complete` at about 603 s with 39 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (78 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the pause before the end. Open value, ours.
- The order of the squads, which trigger each hall waits for, that the halls run while the party goes to the ledge and that the arena, the deck and the captain's chamber follow one another are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives (there is no capture), failure and retry, checkpoints and rewards are in the rows only as names.
Open: everything about the order and the slices (the way to confirm it is a lab run); which slice set the party starts in (the world table's 24 is a stand-in); what the door object does; the conditions of every trigger and monitor.
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger or a monitor whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

- The other eleven slice sets' bundles (slice sets 8 to 104 except 40: most of the world's 357 squad rows, among them the hellmouth, strength, upper citadel and wisdom slice sets): no phase plays in them, so nothing says what places them. They are not part of these scripts.
- The mission's dialogue and music (`landing_dialog`, `lowercitadel_enter_dialog`, `mission_done_dialog`, `music_intro`, `music_outro`), the lower citadel's entry volume and location, the phase's ledge nav point and the two nav points of the objectives.
- The wormway door object, the squad groups, the enemy objectives, the ten dynamic objects, the loot monitor and filter, the strike front and bouncers triggers, the kill volumes, the firing areas and influencer sets, the dropships' paths, and the three prefab objectives, monitors and volumes.
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch13.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## A fight already left behind (ours)

Ours: in phase 1 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `quest_nightcrawler_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `quest_nightcrawler: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

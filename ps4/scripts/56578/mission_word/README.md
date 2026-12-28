<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_word: the project's own Bad Blood script (build 56578)

BullShcript source for the quest Bad Blood (world `mission_word`; activity 457). It is **ours**: written for this
project from the rows of the content export. It is not Bungie's script: the repo holds no script for this world.
The activity host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_word=<this folder>`. It is
written the way the strikes were (#506, `tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #530); the generator is
`tools/script-host/tools/story-gen` (`word.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch13.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## There is no capture behind this script

**No live capture of this world exists** (no run of the live capture, Xbox 360, build 51539, covers it). So nothing is taken from one: the order of the phases and objectives,
the start slice, the squad assignments and every wait below are inferred from the row names, the bundle structure and the slice sets (the way #530 did for King of the Mountain,
The Plaguelands and The Iron Tomb), and the way to confirm them is a lab run.

The world has 25 slice sets (0 to 192, in steps of 8). The script starts in slice set 8 (region hash `0xD14405B8`, no name found), where the bundle of the start squads (`sq_word_start`, an `obj_start` objective) is served (inferred from the name of the first phase, `phase_foundry_start`); our world table starts the world in slice set 0 (`ps4/fixtures/56578/scripts/activities.txt`, activity 457: `start=0`, a stand-in of the generated table, not a finding), which holds a blast squad bundle no phase uses, and that start is **not changed** here. With no capture, which slice set a party really starts in is not known and a lab run is the way to find out.

## Layout

| Path | What it is |
|---|---|
| `es/mission_word/mission_word.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_word/mission_word/mission_word_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_word/mission_word/bundle_*.es` | one file per encounter bundle (five), named for its group id (no name found for any) |
| `es/mission_word/*.esu` | small classes for rows that come in groups (none: every objective of this world is a plain row of the phase bundle and the phase files carry the two helpers they use) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **inferred** = a reading of ours from the row names, the bundle structure and the slice sets the bundles are served in, with the way to confirm it (a lab run);
**ours** = an arrangement we chose; **open value** = a number that no row or source gives, a placeholder of ours (each is marked `# open value: ours` in the script).
Nothing is labelled capture: there is none.

**The phases** are the six type-60 rows (`phase_foundry_start`, `phase_tanker_key`, `phase_tanker_lock`, `phase_tanker_clues`, `phase_fortress_discovery`, `phase_fortress_end`); the order is inferred from their names, from the dialogue sequences' names (boots, goto tanker, key, opening, clues, goto fortress) and from the order of the export's objective rows. **The objectives** are 13 plain `player_objective` rows (`po_*`: the row itself, with no sub-rows): one in the start phase, four in the key phase, one in the lock phase, two in the clues phase and five in the discovery phase.

**The squads** are the five encounter bundles' of the phases' regions: `0x65551f79` (the start: the ten `sq_word_start` squads, slice set 8), `0xd1b72768` (the key, slice set 136), `0xead3eaca` (the dock, slice set 136), `0x6387377f` (the clues, slice set 136) and `0x7af7ed6c` (the fortress, slice set 48). Which squad belongs to which step is inferred from the names: the key phase's squads from `tanker`, `underdock` and `key_miniboss`; the dock's from the three dock triggers (near, mid, back) and the front and back dropships; the clues' nine from the nine container doors; the fortress's from the objective names (defenses, surprise). The order inside a step is ours.

The squad and object rows the scripts place are rows of the 56578 export, in bundles served in the world's own slice sets; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name (`mission_word`: the FNV-1 of that name is the bundle's group id); no name was found for the five encounter bundles, so each is a file named for its group id. The regions `tanker` and `fortress` are the FNV-1 names of the region hashes of slice sets 136 and 48; the same holds for `bridge` (24), `refinery` (104), `ship` (120), `silo` (128), `tomb` (152), `hangar` (80) and `grotto` (64), which no phase plays in. No name was found for the region of slice set 8.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_word` | `0x306305f0` | the phase rows (type 60), the 13 objectives, the five lock sequences, the triggers, monitors, volumes and action points (79 rows) |
| (`0x6830b9bc`) | `0x6830b9bc` | the dialogue sequences, the music and three triggers (27 rows); not written |
| `bundle_65551f79` | `0x65551f79` | slice set 8: the start squads (21 rows) |
| `bundle_d1b72768` | `0xd1b72768` | slice set 136 (tanker): the key, the underdock, the miniboss (108 rows) |
| `bundle_ead3eaca` | `0xead3eaca` | slice set 136 (tanker): the dock, the locks (134 rows) |
| `bundle_6387377f` | `0x6387377f` | slice set 136 (tanker): the containers and the clues (40 rows) |
| `bundle_7af7ed6c` | `0x7af7ed6c` | slice set 48 (fortress): the fortress (81 rows) |

The region `tanker` equals the region hash of slice set 136, `fortress` that of slice set 48 and `0xD14405B8` that of slice set 8.

## Phases and objectives

Order is inferred (above): the phase names, the dialogue sequence names and the order of the export's objective rows. The objectives of a phase are listed in the order of the phase files.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_foundry_start` | `0xD14405B8` (8, the start) | `po_start` | `bundle_65551f79` | ready; the ten start squads; done on the foundry-to-tanker trigger (inferred) |
| 2 | `phase_tanker_key` | `tanker` (136) | `po_start`, `po_key`, `po_key_miniboss`, `po_key_gather` | `bundle_d1b72768` | the tanker's squads and the skirmish trigger; the underdock; the miniboss and his posse; a 10 s open value for the key |
| 3 | `phase_tanker_lock` | `tanker` | `po_lock` | `bundle_ead3eaca` | the dock trigger; the dock's squads on its three triggers; the five locks created; done on the near-lock trigger (inferred) |
| 4 | `phase_tanker_clues` | `tanker` | `po_open`, `po_clues_collect` | `bundle_6387377f` | the near-crate trigger; the nine container squads |
| 5 | `phase_fortress_discovery` | `tanker` | `po_goto_fortress`, `po_discover`, `po_kill_defenses`, `po_surprise`, `po_info` | `bundle_7af7ed6c` | the fortress and lab triggers; the defenses and the miniboss; the dropship and the hive surprise; the intel and the hideout monitor |
| 6 | `phase_fortress_end` | `fortress` (48) | none | none | a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: the start phase is in slice set 8, the key, lock, clues and discovery phases in tanker and the end in fortress (the discovery phase walks from the tanker to the fortress, so it is placed where it starts: inferred).

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

`phase_tanker_key` begins at 21 s, `phase_tanker_lock` 157, `phase_tanker_clues` 322, `phase_fortress_discovery` 364, `phase_fortress_end` 586, `activity_complete` at about 589 s with 30 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (126 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the pause before the end. Open value, ours.
- 10 s: how long the gathering of the key holds its objective (what completes it is not in the rows). Open value, ours.
- The order of the squads, which trigger each step waits for and what completes each objective are ours (inferred from the names).

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives (there is no capture), failure and retry, checkpoints and rewards are in the rows only as names.
Open: everything about the order and the slices (the way to confirm it is a lab run); which slice set the party starts in (the world table's 0 is a stand-in); what completes the gathering of the key; the conditions of every trigger and monitor.
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger or a monitor whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

- The other slice sets' bundles (the bridge, hangar, ship, silo, refinery, grotto, tomb and the others: most of the world's squad rows): no phase plays in them, so nothing says what places them. They are not part of these scripts.
- The dialogue bundle (`0x6830b9bc`: 19 dialogue sequences and the music) and the five lock sequences, the five lock triggers, monitors, volumes and action points, the navigation-point triggers and monitors, the tanker-skirmish volumes beside the one used, the tanker volume and the phase's other volumes and action points.
- The key loot, the miniboss's loot and location and action point, the clue loot, the container doors (devices) and their action points, the explosion sequence, the ghost scan, axe and lock-interact objects, the ghost test object and device, the teleport sequence, the seraph turret prefab (squad, hop-on, filter and objects), the siva tendrils and hop-on and filter, the lava volumes (`0xbee35321`), the intel's global and the enemy objectives.
- The squad groups, the firing areas and influencer sets, the dropship paths and the squad members' own rows.
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch13.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phases 1, 3 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phases 2, 3, 4 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Objects placed for a step (ours)

Written by `tools/script-host/tools/strike-gen/objects.mjs`. This replaces anything above that calls these rows not written. The
rows are the content's; that they are made and in which step is ours. Offline only: whether they appear, and whether the client
reports a destroyed one, has not been seen in the game.

- phase 2: `siva_tendril_cloud[].o_siva_tendril_cloud` (3)
- phase 5: `siva_tendril_cloud[].o_siva_tendril_cloud` (3)

Left out:

- The seraph turrets, the container doors.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_word_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_word: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

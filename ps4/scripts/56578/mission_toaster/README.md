<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_toaster: the project's own Outbound Signal script (build 56578)

BullShcript source for the story mission Outbound Signal (world `mission_toaster`; activity 270 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_toaster=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`toaster.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch8.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_toaster/mission_toaster.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_toaster/mission_toaster/mission_toaster_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_toaster/mission_toaster/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for either) |
| `es/mission_toaster/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the objective class and its goto variant) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 8** (`breech`), which matches the fixture.

**The slice sequence is `capture`:** 8, 96, 88 (`breech` is slice set 8, `hold` 96, `deck` 88). The objective order in that run is `capture`: go to the hold (8 and then 96); kill the AI (96); go to the deck (96 and then 88); defend the Ghost (88); then the activity completes. The breech phase's one objective (`breech_hold`) never activates in that run and is not scripted (open).

**The phase order is `capture` for the three middle phases; the first and the last are inferred.** The type-60 rows are the breech, hold, deck and defend phases and the outro. The breech phase (`infiltrate_breech_phase`) is placed first from its name and ends at once (it holds the start); the outro phase (`phase_toaster_outro`) is placed last and completes the activity by our choice.

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The hold's squads in four steps in the order that run shows them after slice 96 is entered; the deck's squads in eleven steps in that order after slice 88 is entered (the guards and intruders, the Taken ultra, the three waves with the first Hive wave's summon). The squads are placed one step at a time, each once the one before is dead (ours). Public-instance content that the same slices serve is not part of the mission script and is not written, but for the landing zone device.

**The doors are ordered as one run of the live capture orders them** (the command and hull doors' moment is inferred). Closing orders on anything that blocks the way are not written, so that nobody is shut out. They are device rows (type 22), sent only with `D1_AH_SCRIPTS_DEVICE_ROWS=1`.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; no name was found for the other bundles written, so each is a file named for its group id. The dialogue and trigger bundle (`0x24360d4c`, whose triggers that run shows change: hold, deck, hold-to-deck and door-alarm) and the other slices' bundles are not written.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_toaster` | `0x6e899d7c` | the phase rows (type 60), their objectives, triggers and volumes (50 rows) |
| `bundle_438dbb7b` | `0x438dbb7b` | the hold: the guards, the Hive minions and anchors, the officers (114 rows) |
| `bundle_14ea3af7` | `0x14ea3af7` | the deck: the guards, the intruders, the Taken ultra, the three waves (138 rows) |
| `bundle_4e8d6ed0` | `0x4e8d6ed0` | public content of slice 8; the landing zone device alone (724 rows) |
| `bundle_6c4aec54` | `0x6c4aec54` | the stern door device (6 rows) |
| `bundle_02a9932b` | `0x02a9932b` | the breech, bay, hangar and deck doors (28 rows) |
| `bundle_f5e6b957` | `0xf5e6b957` | the command and hull doors (13 rows) |

The regions `breech` 8, `hold` 96 and `deck` 88 each equal the region hash of that slice set.

## Phases and objectives

Order is `capture` for the middle three phases, inferred for the first and the last (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `infiltrate_breech_phase` | `breech` (8, the start) | none (inferred; `breech_hold` never active) | none | ready; ends at once |
| 2 | `assassinate_hold_phase` | `breech` (8) | go to the hold, kill the AI | `bundle_438dbb7b` | the hold volume; the four squad steps one at a time (ours) |
| 3 | `infiltrate_deck_phase` | `hold` (96) | go to the deck | none | the deck volume |
| 4 | `defend_deck_phase` | `deck` (88) | defend the Ghost | `bundle_14ea3af7` | the eleven squad steps one at a time (ours) |
| 5 | `phase_toaster_outro` | `deck` (88) | none (inferred) | none | a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the the offline replay's assist release (20 s, ours, a test value); script seconds)

`assassinate_hold_phase` begins at 1 s, `infiltrate_deck_phase` 109, `defend_deck_phase` 132, `phase_toaster_outro` 360, `activity_complete` at about 364 s with 17 assists (the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (55 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts declare is placed (its rows change in the replay), and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the wait before the activity completes. Open value, ours.
- That the squad steps are sequential, which objective each squad belongs to and what counts as defending the Ghost are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: the breech phase and its objective; what the triggers of the dialogue bundle gate (hold, deck, hold-to-deck, door alarm); the conditions of every trigger; the terminal ghost link and console; the cinematics.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The dialogue and cue sequences (`0x24360d4c`), its music, triggers and volumes; the objectives' own incoming and completion lines beyond waiting on them.
- The breech phase's three triggers, navigation and stern door point; the hold phase's trigger and hold location; the deck phase's trigger, location, console object and terminal ghost link.
- The hold's third anchor, assassinate objective, monitors and triggers; the deck's blight objects and spawn points, the Taken effect object, the immune hop-on and filter, the defend objective and triggers, and the summon squads of the second and third Hive waves.
- The squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch8.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A fight already left behind (ours)

Ours: in phase 2 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- start of `infiltrate_breech_phase`: `cabal_screen_a`, `cabal_screen_b`, `hive_console_a`, `hive_console_b`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_toaster_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_toaster: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

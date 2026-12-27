<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_cosmo_m1_dome_a: the project's own The Dark Within script (build 56578)

BullShcript source for the story mission The Dark Within (world `act_cosmo_m1_dome_a`; activity 168 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_cosmo_m1_dome_a=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the earlier story missions were (#515, #519, #520); the generator is `tools/script-host/tools/story-gen` (`dark_within.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch3.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_cosmo_m1_dome_a/act_cosmo_m1_dome_a.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_cosmo_m1_dome_a/act_cosmo_m1_dome_a/act_cosmo_m1_dome_a_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_cosmo_m1_dome_a/act_cosmo_m1_dome_a/*.es` | one file per encounter bundle (the named one by its name, the two road bundles `bundle_<group id>.es`) |
| `es/act_cosmo_m1_dome_a/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the basement interaction) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire); **ours** =
an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice set 56** (`delta_s`), which matches the activity table's start (its private start, 8, is never seen in the capture; open).

**The slice sequence is `capture`:** one run of the live capture shows 56, 48, 64 (`delta_s`, `delta_n`, `dome_a`; 48 is a long travel). The objective order in that run is `capture`: `obj_m1_o1a` (announced in 56 and again on entering 64), `obj_m1_o1b`, `obj_m1_o1c`, then `obj_m1_o2` of the second phase, then the activity completes. Phase membership (row-name prefixes) gives `phase00_dome_a` and `phase01_dome_a`; `phase_end` is inferred last. Two trigger rows (`obj_m1_o1a._player_trigger`, `obj_m1_o1c._player_trigger`) and the monitor `pm_dome_a` are served on entering 64.

**The squads are the ones one run of the live capture serves, in the order it serves them.** The Hive bundle `enc_dome_a_m1` (once 64 is entered): the basement placement, the basement thrall and troopers, the door, the four scare squads, the second basement troopers, the upper front, back and wizard squads, then the rush squads. The tank and road bundles (`0x51f665ba`, `0x6071a5f0`) are served from the start until 64 is entered. Which objective each belongs to is ours. The basement's flow after the keypad is used follows the 56578 reference notes' order and timing (keypad device position 0.4, then 1, then the thrall and troopers, then the door's device position 1, then the scare squads in three steps); nothing in the basement is placed or opened before the keypad is used. Squads are pointed at the bundle's AI objective and given the task the 56578 reference notes give them, at its triggers and gaps (order and values only): the second troopers come at their own trigger, not when the basement is clear. Each wait on a trigger counts at most 300 s from the step before it (open value: ours).

**One community source:** the basement flow (the keypad, the console and door positions, the basement squads and their timing) and the Ghost's dialogue starts follow Blam Network's restored 56578 mission scripts (Fukugen Daihon, read from a local checkout; see THIRD_PARTY.md), as values and order in our own words. Those timings come from one retail capture. Every other flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; one encounter matched a name (`enc_dome_a_m1`, found by hashing `enc_<region>_<mission>` candidates against the export's group ids); the two road bundles hold no name found, so their scripts are files named for their group id.

| Bundle | Group id | What it holds |
|---|---|---|
| `act_cosmo_m1_dome_a` | `0xff4a0c1a` | the three phase rows (type 60), their objectives, triggers and volumes (36 rows) |
| `enc_dome_a_m1` | `0x41d61614` | the dome's Hive: basement, scare, upper and rush squads, placement, door (128 rows) |
| `bundle_51f665ba` | `0x51f665ba` | the road's tank and dropship tank, ambient squad prefabs (85 rows; no name found) |
| `bundle_6071a5f0` | `0x6071a5f0` | the road's Fallen and Hive squads, the Hive sea squads (62 rows; no name found) |

The regions `delta_n` 48, `delta_s` 56 and `dome_a` 64 each equal the region hash of that slice set, which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture` except the last phase, which is inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `cosmo_m1_phase00_dome_a` | `delta_s` (56, the start) | o1a (goto), o1b (the basement), o1c (goto) | road bundles, `enc_dome_a_m1` | ready, the road squads; o1a at its trigger; the basement squads and placement for o1b; o1c at its trigger |
| 2 | `cosmo_m1_phase01_dome_a` | `dome_a` (64) | o2 | `enc_dome_a_m1` | the upper and rush squads are placed; done 0.8 s after the Hive wizard appears and dies (the original mission script's flow and value) |
| 3 | `cosmo_m1_phase_end` | `dome_a` (64) | none (inferred) | none | a player is in the trigger volume on the upper floor's far side (`pt_upper_rush02_spawn`), or 5 s (ours), then 1.7 s (from the original mission script), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: the first phase plays in the start slice (56), the later two in `dome_a` (64), the slice their names carry; slice 48 is passed through and has no phase of its own.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`cosmo_m1_phase00_dome_a` begins at 0 s, `cosmo_m1_phase01_dome_a` 68, `cosmo_m1_phase_end` 155, `activity_complete` at about 158 s with 10 assists. Most of it is assist waits where a player would be the real wait; the figures are the replay's own, not the mission's.
The test also checks that every declared member (46 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 0.8 s (after the wizard's death, `cosmo_m1_phase01_dome_a`) and 1.7 s (after that trigger, `cosmo_m1_phase_end`): from the original mission script, not open values.
- The upper floor's order (the three front squads and the back squad as the party arrives, the wizard with the last rush once the front squads have fallen) and the 12 s between the Ghost's use and the next objective follow gameplay videos of the original. The wizard also comes once nothing in the front squads has changed for 180 s (no loss, no new body; ours), so an idle fight of three minutes goes on.
- Which squads each objective counts, and where and when each is placed, are ours (one run of the live capture serves them and says no more).

## Not observable (open)

Dialogue, music and cinematics (playback and state), trigger conditions and firing, counters, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: the activity table's private start (8, never seen); what completes `obj_m1_o1b` (the placement's use is ours); whether the original's ending stops (three lines and music cues) are needed here (not written); the `phase_end` row's place (inferred last); the sequences.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue and music sequences (the sequence bundle `0x8bd80dbe`) and the objectives' own incoming and completion lines beyond waiting on them.
- The `ap_o2_fallback` action point, the volume `tv_obj_m1_o2` and the objectives' phase-side objects and nav points.
- The first scare squad and the tier-2 squads of the Hive bundle, its spawn triggers and monitors, squad groups and firing areas; the ambient squad prefabs (`amb_smpl_*`) and the skiff passenger of the tank bundle; the fourth sea cave squad, the exploratory squad, the shore door device and the small cave ambient of the road bundle.
- The other slice bundles (patrols, chests, events, ambient squads of the world).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch3.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_cosmo_m1_dome_a_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_cosmo_m1_dome_a: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

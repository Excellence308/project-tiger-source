<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_moon_m6_reactor: the project's own Shrine of Oryx script (build 56578)

BullShcript source for the story mission Shrine of Oryx (world `act_moon_m6_reactor`; activity 182 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, objective order and slice sequence taken from the live capture (Xbox 360, build 51539) of this same world. It is not
Bungie's script and nothing here is copied from one (the 41375 reference notes of the Lower Citadel's ambush were read for the values named in the paragraph on the community source below). The activity
host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_moon_m6_reactor=<this folder>`. It is written the way the strikes were (#506, `tools/script-host/tools/strike-gen`); the generator is `tools/script-host/tools/story-gen`.

Offline results only: the replay below is a unit test (`tools/script-host/test/story_oryx_archive.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_moon_m6_reactor/act_moon_m6_reactor.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_moon_m6_reactor/act_moon_m6_reactor/act_moon_m6_reactor_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_moon_m6_reactor/act_moon_m6_reactor/enc_*.es` | one file per encounter bundle, named for its bundle (squads, triggers, the encounter's flow) |
| `es/act_moon_m6_reactor/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the interaction, the reactor prefab) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = the live capture (Xbox 360, build 51539) of this same world, one run
: its values are test targets, not constants, and no timing is taken from it; **ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it;
**open value** = a number that no row or source gives, a placeholder of ours.

**The start slice is `capture`: slice set 16 (`hellmouth`).** The activity table's `private_start` for this world is 24; one run of the live capture never shows it and starts in slice 16 (the table's public start agrees); the fixture is not edited and the script starts in `hellmouth`.

**The slice sequence is `capture`:** one run of the live capture shows 16, 96, 40, 104, 72 (`hellmouth`, `uppercitadel`, `lowercitadel`, `wisdom`, `reactor`). The objective order in that run is `capture`: the first goto is active in 16 and is done after the party enters 96; the wisdom goto is active in 40 and then 104; the reactor goto is served on 72. The trigger rows served on each entry agree with the phases they belong to. The group `fea07b4b` (`sq_slope_dreg_*`) is served only during the stretch from Wisdom to the reactor; the script places the slope's dregs after the exit objective for that reason (inferred). In the boss fight the knight ultra's intro (`per_knight_ultra_intro`) turns on at the start of the boss (`capture`): it plays as the boss is placed, with the content's performance key (`combat_rifle_any_ultra_intro`, `0x4873A8E5`, the only entrance in the boss's own sequence table, class 0x808013f3; `sq_foyer_knight`'s table has the same key and the row is for the ultra), that the row plays it inferred from the names, and `complete` so the scene releases the boss (#2519). The invincible hop-on (`ho_invincible_boss`), which turns on shortly after, is left out: nothing proves when it ends.

**The first phase is inferred.** `phase_hellmouth` carries no objective row; its dialogue rows (`seq_dialog_hellmouth_intro`, `seq_dialog_hellmouth_uppercitadel_transition`) and the transition volume `tv_hellmouth_uppercitadel_transition` suggest the intro, so it is placed first. The five other phases are in the capture's order. The bundle lists the phases in no order.

**One community source:** the Wisdom side of the Lower Citadel's ambush (the Wisdom transport, hall, two waves and the cutter's drop: their tasks, volumes, delays and order) follows the 41375 reference notes (credited in CREDITS.md; see THIRD_PARTY.md), as values, order and timings in our own words; the cutter flies through the Moon's one shared ship helper (`moon_ship.mjs`). Its waits are uncapped as the reference's are. Every other flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the export's bundle hashes (the phase bundle, the audio bundle, three encounters and the ambient, loot and materials bundles of the slice sets matched; 15 of the world's 28 bundles have a name in all, the rest are empty, public or object bundles that hold no phase row or squad of this mission):

| Bundle | Group id | What it holds |
|---|---|---|
| `act_moon_m6_reactor` | `0x32f2a74a` | the six phase rows (type 60), their objectives, triggers and volumes (72 rows) |
| `enc_uppercitadel_m6` | `0x502ef694` | the Upper Citadel (slice set 96): entry, hall, ledge and temple squads, two dropships (133 rows) |
| `enc_wisdom_m6` | `0xfea07b4b` | the Hall of Wisdom (slice set 104): hub, ledge, bridge, neck, slope and reactor-approach squads (80 rows) |
| `enc_reactor_m6` | `0x879f48fa` | the reactor (slice set 72): entry, foyer, storage, minions, chamber, the knight ultra, the button and the reactor prefab (154 rows) |
| `seq_act_moon_m6_reactor` | `0x917e8c7e` | music and dialogue sequences (25 rows, not scripted) |

The phase bundle is the world's own name; the audio bundle is `seq_<world suffix>`; the encounters are `enc_<region>_<mission suffix>`. Each encounter bundle sits in the slice set of the region its name carries
(uppercitadel 96, wisdom 104, reactor 72; hellmouth is 16 and lowercitadel 40), which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture` except the first phase, which is inferred (above). The objectives of a phase are listed in the order the capture shows them; which squads belong to which objective is ours.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_hellmouth` | `hellmouth` (16) | none | none | the start: ready, then the lifetime goes live; ends at once (open) |
| 2 | `phase_uppercitadel` | `uppercitadel` (96) | goto, kill | `enc_uppercitadel_m6` | goto (volume), kill: done when the hall's captain is dead (the baron, inferred: the only captain). Every group comes at its own volume from the phase's start, in any order |
| 3 | `phase_wisdom` | `wisdom` (104) | goto, exit | `enc_wisdom_m6` | goto (bound to the phase's location row), then the exit volume. The squads come at their own volumes; no kill is waited on |
| 4 | `phase_reactor` | `reactor` (72) | goto, kill, button | `enc_reactor_m6` | goto (volume), kill: the entry squads from the start, the foyer and storage squads each at its own volume in any order; the button (an interaction) |
| 5 | `phase_reactor_darkness` | `reactor` (72) | boss | `enc_reactor_m6` | the chamber's troopers, the minions and the knight ultra |
| 6 | `phase_reactor_final` | `reactor` (72) | destroy | `enc_reactor_m6` | the reactor prefab placed, the core broken by the players or 180 s (ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's `@phase` region is the slice its name carries, `hellmouth` for the first phase (the start, slice 16) and `reactor` for the three reactor phases. A goto objective plays one slice before its destination in the capture (the first goto is active in 16, the wisdom goto in 40); the script does not model that, the phase's region is where the phase's main part plays.

## Replay

Against the content export, with the lab assist (20 s) releasing the player-only waits: `phase_hellmouth` begins at 0 s, `phase_uppercitadel` 1, `phase_wisdom` 44, `phase_reactor` 89, `phase_reactor_darkness` 156, `phase_reactor_final` 232, `activity_complete` at about 248 s with 22 assists. Most of it is assist waits where a player would be the real wait.
The test also checks that every declared member (145 of them) is a row of its bundle with the row type of its native type, and that the objectives are announced in the capture's order.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 30 s: the longest the boss phase waits for the chamber's volume; the party may already stand in it. Ours.
- 180 s: how long the destroy objective waits for the players to break the core (`phase_reactor_final`), for a core that never reports its end. Ours.
- The order of the squads inside an encounter and the volume each comes at are ours (the rows list neither); the minions come with the boss.
- The Hall of Wisdom's and the reactor's doors stand shut until the exit and the boss objective are announced, as one run of the live capture shows them.
- The other route doors and gates (`o_door*`, `o_gate*`) go to device position 1 when the first phase that lists their encounter starts its objective (`open_doors`), and each encounter's squads are pointed at its one AI objective (`set_objective`), with a task when one task of that objective is named for the squad (`set_task`, FNV-1 of the squad's name without `sq_`). Stand-ins, ours: what opens a door and what gives a squad its objective is not in the rows.
- The Wisdom side of `enc_lowercitadel_amb1` (the Wisdom transport, hall, waves and drop) is placed as the Wisdom goto starts: ours, the capture of this mission does not show it.

## Not observable (open)

Dialogue and music sequences, any in-mission cinematic, what `phase_hellmouth` does do, completion conditions (counts, kills, interactions), squad spawn triggers and positions, checkpoints and rewards are not in the rows or the capture.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's dialogue and music sequences (the audio bundle's `seq_dialog_*` and `seq_music_*` rows) and the phase objectives' own incoming and completion lines beyond waiting on them.
- The invincible hop-ons and filters (`ho_invincible_boss`, `sp_specops_reactor.ho_invincible`, `ofi_invincible`); the reactor core's destruction object and what destroys the core; the capacitors; the boss and clear object filters.
- The squad groups (the rows list no children), the three minion attack objectives (rows of the prefab, not of the encounters' AI objectives), the firing areas, the kill volumes, the action points and nav points of the phases, the phase-side object of the button (row type 61) and the fallen trigger of Wisdom (`pt_wisdom_fallen`, a row outside any phase).
- The ambient, loot and materials bundles of the slice sets and the public-event bundles.
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_oryx_archive.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its sibling, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`. The sibling mission is `act_venus_m05_vault` (The Archive).

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phase 3 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. No timer, and no earlier fight or console wait is touched. Only waits in the phase scripts are covered, not those inside the encounter files. Offline results only: nothing here says how it plays in game.

## Opening orders taken from a recording of the original

Written by `tools/script-host/tools/strike-gen/recorded.mjs`. This replaces anything above that calls these rows not written. The
rows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts
again later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: `recorded_data.mjs`
(`LEFT_OUT`). In all worlds: 90 rows are written this way, in 35 worlds; of 1038 recorded rows, 447 are ordered by a script and 591 are left out.

- start of `phase_hellmouth`: `o_gate_rush`
- start of `phase_reactor`: `o_capacitor_a`

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_moon_m6_reactor_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_moon_m6_reactor: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

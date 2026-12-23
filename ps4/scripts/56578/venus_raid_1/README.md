<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# venus_raid_1: the project's own Vault of Glass script (build 56578)

BullShcript source for the Vault of Glass raid (world `venus_raid_1`; activities 12, 13, 14, 619 and
623). It is **ours**: written for this project from the rows of the content export, the order of the
encounters in the reference notes and the community's description of the raid. It is not Bungie's script and
nothing here is copied from one. It is the raid's own folder: load it with `D1_SCRIPTS_DIR_FOR=venus_raid_1=<this folder>`.

Seen in the game (build 56578, tester release 0.1.34 with a host that has the rows below, one player and lab bots): every part from
the opening to the Gatekeepers' last waves. Not seen: Atheon, the hard mode, and a fireteam of more than one person. The replay below
is a unit test on the content export.

The fights need what the host sends and reports only with its knobs on: `D1_AH_SCRIPTS_SQUAD_GENERATION`
(squads that are killed, taken away and placed again; how many stand at their task; who has seen somebody),
`D1_AH_SCRIPTS_HOP_ONS` (effects on players and squads, filters, zones), `D1_AH_SCRIPTS_OBJECT_STATES` (whether an
object stands, who carries it, the rings), `D1_AH_SCRIPTS_ABILITIES` (what a boss casts), `D1_AH_SCRIPTS_SQUAD_CELLS` (a
squad of several kinds comes as those kinds), `D1_AH_SCRIPTS_CARRIERS` (squads out of a transport) and the hard wipe
(`D1_AH_HARD_WIPE`). With them an object's timer goes out too (`D1_AH_SCRIPTS_OBJECT_COUNTDOWN` need not be on). The
full-game profile and the hosted sessions set them, all but the hard wipe on Our servers (without it a darkness zone holds
nobody, and the dead respawn by themselves), and `D1_AH_SCRIPTS_ROWS_ACTIVITIES` keeps them to this raid.

## Layout

| Path | What it is |
|---|---|
| `es/venus_raid_1/venus_raid_1.es` | the root: the ten phases in order, their slice regions, the lifetime start |
| `es/venus_raid_1/venus_raid_1/venus_raid_1_missionN.esp` | one file per phase (objective, triggers, the flow of the phase) |
| `es/venus_raid_1/venus_raid_1/enc_*.es` | one file per encounter bundle (squads, objects, the encounter's flow) |
| `es/venus_raid_1/*.esu` | small classes for rows that come in groups (objective, relic, oracle, conflux, teleport, ...) |

## The start slice is 224

The content (and the reference notes) start the raid in region `warp_ruins`, slice set 224, and
`ps4/fixtures/56578/scripts/activities.txt` has the same for the five activities. The root names
`@start_slice("warp_ruins", "landing_phase01")`.

## The binder is written from the rows

The world's own group (`0x4786c0e0`) holds the lifetime, the lifetime timer, the scoreboard,
`players[0..15]`, `hard_wipe_globals` and `new_user_experience`. No script of this folder is its script,
and there is none to restore. The script host writes the binder in memory from the rows
(`synthesiseLifetimeBinders` in `tools/script-host/src/scripts.mjs`); the sidecar logs
`synthesised a lifetime binder for bundle 0x4786c0e0`. Nothing about the binder is stored in this
repository.

## The phase bundle has no known name

The ten phase rows (type 60), the objectives, the relic prefab and the phase triggers are in bundle
`0x43e66b43`. It is not the FNV-1 of `venus_raid_1` (`0x9999443b`) or of any other name tried, so the root
names it by its group id: `@activity_bundle(0x43E66B43)`. The encounter bundles all resolve by name (the
FNV-1 of each name is the group id; checked in the test) but two, which are named by their group ids as well:
the corridor behind the Vault's door (`enc_raid_entrance.es`, `0x2e7a352e`) and the raid's cues
(`enc_raid_music.es`, `0xf5138a0a`). Those two file names are ours.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export; **notes** = the reference notes, of which
`ps4/fixtures/56578/activities/sequences/raid-vault-of-glass.json` holds the times, slice sets, group hashes and
trigger names (never an index: their row layout differs from 56578's for every group but the phase bundle); **community** = D1 community knowledge (Destinypedia),
unverified; **ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm
it; **open value** = a number that no row or source gives, a placeholder of ours.

| What | Source |
|---|---|
| Bundle names `enc_warp_ruins_amb1`, `enc_raid_bridge`, `enc_raid_bridge_defense`, `enc_raid_bridge_oracle`, `enc_raid_bridge_boss`, `enc_raid_cavern`, `enc_raid_blocks`, `enc_raid_throne`, `enc_raid_throne_boss`, `enc_raid_throne_relic` | row: each is the FNV-1 whose hash is the bundle's group id (checked in the test) |
| Region names `warp_ruins` (224), `baby_ruins` (16), `raid_bridge` (128), `raid_pit` (136), `raid_throne` (144) | row: FNV-1 of the names equals the slice sets' region hashes (checked in the test) |
| The ten phase rows, their objectives, triggers, monitors, member names | row |
| Run order landing, bridge_phase00 to 03, pit_phase01, pit_phase00, throne_phase00 to 02 | the bundle lists them alphabetically; order is inferred from the notes' trigger order (`bridge_phase01.pt_start` 395.8 s, `pt_cavern_floor` 1925.3 s, `pt_chasm` 2235.4 s, `pt_entrance_door` 2312 s), its hard-wipe windows and the bundle names. The `raid_phaseNN_objective` numbers are not the run order |
| Hard wipe armed in bridge_phase01, 02, 03, pit_phase00, throne_phase01, 02 | notes: its hard-wipe windows (386.6-996 s, 996-1537, 1537-1770.3, 1923.9-2244.2, 2361.8-2561, 2561-2751.7). The jump and the walks have none |
| bridge_phase00 plays in `baby_ruins` | inferred: the notes' client went 224, 16 (299.6 s), 128 (347.3 s), and no phase row has a region |
| Which encounter bundle belongs to which phase | inferred by name (defense: Confluxes, oracle: Oracles, boss: Templar, cavern: Gorgons, blocks: the jump) |
| Throne: 00 jump, 01 Gatekeepers (`enc_raid_throne_relic`), 02 Atheon (`enc_raid_throne_boss`), both in the room of `enc_raid_throne` | notes: the rows of each group change in those phases' windows |
| Confluxes: centre, then left and right, then all three; `lvl0` to `lvl2` within each stage; the lanes, the Fanatics, the death squads, the flood after a stage, the Templar's visits | row for the squads, tasks and objects; notes for the order and what follows what; ours for the numbers (`most_marching`, `wave_gap`, `approach_seconds`, `stragglers`, `fanatic_gap`, `deathsquad_gap`, `visit_gap`: open values) |
| A Vex that stands at a Conflux gives itself up; enough of them and the party dies | notes (the block's four positions, the member's own end); how many it takes is ours |
| Oracles: the intro in the order of the scale, rounds of 3, 3, 5, 5, 7, 7, 9, the Ritual after each, the well that cleanses | row for the seven, the well and the Hydra; community for the rounds; notes for the order of events; the order within a round is drawn anew each time (ours) |
| Templar: nothing begins before the relic is taken up; his shield, the circles that keep him from teleporting, an Oracle at a time, the enrage | row for the pieces; notes for what follows what; ours for the seconds (`enrage_seconds` and the rest: open values) |
| Gorgons: eight fly their paths, one that sees somebody gives the alarm and everybody dies unless it is killed in time; each kill gives the others a shield | row for the patrols, their paths and the shields; notes for the order; the seconds are open values |
| Jump: eight platforms round and round, two that lead nowhere, a second row of six | row; notes for the rhythm; the seconds are open values |
| Gatekeepers: the Hydra in the present, a pillar held for its time opens the two gates of one side, a Hydra behind each, a relic from each, the Praetorian that closes the past, the block and the last waves | row for the pieces; notes for what follows what; ours for the seconds |
| Atheon: sends some of the party to the past or the future, Oracles there, Time's Vengeance when they are gone, the other way round again | row for the pieces and the two abilities' names (FNV-1); notes for the order; ours for the seconds |
| What starts the Confluxes and the Oracles again after a wipe (somebody stands in the Well once more, or 20 s) and that Atheon's door stays open then | ours: the notes have no wipe there. `pt_start` and `pt_bridge02_encounter` are told once only: the client did not report them again after a wipe |
| Opening: the three plates are the party's as the raid begins, with nobody on them; a Praetorian who stands on one takes it; dead, a Guardian who stands there wins it back; the Spire grows while all three are the party's and goes back while one is not | notes (the plates' and the Spire's devices and timers, who stood where); ours for the seconds and rates (open values in `venus_raid_1_switch_pillar.esu`, `venus_raid_1_tower.esu`) |
| Opening: the waves, one side at a time, the three sides in an order of chance, a Praetorian and his escort in either order, out of a cloud; the six small encounters that stand there from the start | row for the squads, the tasks named for them, the clouds; notes for the order; the seconds and which wave comes without a cloud are ours |
| The corridor's chest, taken away once somebody opened it | row for the object; notes for when |
| Which cue starts where (`enc_raid_music.es`) | notes for the order; that they are the raid's music is our reading of the names |
| Where the party comes back after a wipe (`set_respawn_point`, missions 3 to 10): the middle Conflux from the Confluxes to the Templar, the labyrinth's start for the Gorgons, the chasm's edge for the jump, between the gates for the Gatekeepers and Atheon | row: the names are spawn points of the 56578 static world; notes for the Confluxes, the Oracles, the jump and the Gatekeepers; ours for the Templar, the Gorgons and Atheon, where the notes name none |
| A Conflux is lost (the Well's, or the one between the Gatekeepers): its blast takes the party, and the hard wipe sets the phase up again. Where none has come half a minute later (`D1_AH_HARD_WIPE` is off, or somebody outlived the blast) the stage, or the last stand, begins again by itself (`no_wipe_after`) | row for the blast (`ho_blast`); that it takes the party is the community's; the second way is ours, for a host without the wipe |
| A cue's switch (`set_switch_mask`): 1 as it starts, 2 at the Templar's end and late in Atheon's fight, 4 as he dies | the run's rows (below); when "late in the fight" is, is ours (the second Vengeance) |
| Every task of an objective counts a reset (`reset()`): the six small encounters as they are placed, Atheon's Harpies at each sending | notes |
| `end_game(300)` | the run's rows (below): how long the lifetime's own timer runs once Atheon is dead; an open value |
| An objective is announced, stands two seconds later and is taken off when its phase is done with it; its two lines are never started | notes; the seconds are an open value |

### Values read from the run's own rows

The written notes and the fixture do not list these. They were read from the rows that the live host sent in the very run the
fixture is made from (one run, five players, build 51539), by decoding them; none comes from another group's scripts. The times
are that run's. **One run on another build: how each is used here is a test target, not a fact about 56578.** The last column
says what 56578 itself has: "characters" are the tags of its own combatants, reached from the raid's bundles, whose lists of
temperaments, abilities and performances hold the hash.

| Value | Which rows | In 56578 |
|---|---|---|
| temperaments `0x8ED36756`, `0x8FBE64B1`, `0x61902440`, `temper_combat_no_teleport_path` (`0x7E155EE9`), with `temper_always_walk` | all of them, and `0xE41EE95C`, on every squad that marches on a Conflux (from 389.4 s) and on the block of the last stand (from 2479.2 s) | in its characters' lists (`0x61902440` in fewer of them) |
| temperament `0xE41EE95C` | the same squads, the opening's Praetorians as they go for a plate (99.2 s) and the one at the past's pillar (2435.8 s) | not found so far (its characters were searched in part) |
| temperament `temper_always_move` (`0xA0FAA3C6`) | the opening's Praetorians (99.2 s), the Harpies of the first flood (504.3 s) | in its characters' lists |
| temperament `temper_despawn` (`0x1FFF4789`) | the opening's six small encounters, from the raid's beginning (77.1 s) for some ten seconds | in its characters' lists |
| performance `0xFB33A641` over `0x3FE0B552` | `ultra_minotaur_state_machine`, as Atheon sends some of the party away (2607.8 s, 2680.0 s) | the first in a character behind Atheon's encounter; the second not found so far |
| ability `spell_casting`, `0xEB7EFDD5` | the first Gatekeeper's orders as he calls for Goblins (2364.9 s) | in his character's own list of abilities, beside `detain` |
| switch masks 1, 2, 4 | the cues (group `0xf5138a0a`): 1 as each starts; `cue2` 2 a tenth of a second later (1756.9 s); `cue5` 2 at 2735.4 s and 4 at 2745.5 s | not checked |
| `end_game(300)` | `lifetime_timer`, 300 s at rate 1, as Atheon falls (2751.4 s) | not checked |
| device positions | plates 0.1 and 0.2, then 0; tower, laser, portal gate, the bridge's door, a jump's block and a teleport circle 0 and 1; a Conflux's block 0, 0.1, 0.2 and 0.5; the wells 0.1 and 0.2; the pit's two chest doors 1, then 0; a pillar 0 and 0.1; a gate of time 0, 0.1 and 0.2; the throne's door 0 and 1, its glass 1, 0.1, 1, the plane 0.1, 1, Atheon's shape 0, 0.1, 0.2 | the plates, the Spire and the portal gate were seen to move in the game; nobody looked at the others for it |

The three names were found by their hash (FNV-1), from the words the game's own names use; the values without one have no known name.

## Phase to encounter mapping

| # | Phase row | Slice region | Encounter bundle (group) | Completes on |
|---|---|---|---|---|
| 1 | `landing_phase01` | warp_ruins | `enc_warp_ruins_amb1` (0x726e51de) | the Spire up and the door open; then somebody was before it (`pm_phase00_gate_open`) and nobody is any more, or somebody stands at the corridor's end already |
| 2 | `bridge_phase00` | baby_ruins (inferred) | `enc_raid_entrance` (0x2e7a352e) + `enc_raid_bridge` (0xef7f392e) | `pm_bridge00_encounter` |
| 3 | `bridge_phase01` | raid_bridge | `enc_raid_bridge_defense` (0x13dfffbf) | the three stages down |
| 4 | `bridge_phase02` | raid_bridge | `enc_raid_bridge_oracle` (0xeca3f46f) | the seven rounds sung |
| 5 | `bridge_phase03` | raid_bridge | `enc_raid_bridge_boss` (0xc2611d12) | the Templar falls |
| 6 | `pit_phase01` | raid_pit | `enc_raid_cavern` (0xdaff45ea) | everybody in `pm_cavern02_encounter` (the root watches it) |
| 7 | `pit_phase00` | raid_pit | `enc_raid_cavern` | somebody at the chasm (`pt_chasm`) |
| 8 | `throne_phase00` | raid_throne | `enc_raid_blocks` (0x40735c1f) | everybody in `pm_chasm_end` |
| 9 | `throne_phase01` | raid_throne | `enc_raid_throne` (0xe815dc7f) + `enc_raid_throne_relic` (0x51804887) | both relics home, the last waves down |
| 10 | `throne_phase02` | raid_throne | `enc_raid_throne` + `enc_raid_throne_boss` (0xe9b6f45d) | Atheon falls: `set_activity_complete()` |

## Run it

```sh
node --test test/venus_raid_1.test.mjs          # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `venus_raid_1.json`. The test compiles the folder, checks
that every declared member is a row of its bundle with the row's type, and lets a made-up client and party (`venus_raid_1_client.mjs`,
`venus_raid_1_parties.mjs`) play the raid from phase 0 to `activity_complete`, through a wipe in the Oracles.

## Not written (open items)

- Rows left unused: the hard mode's (`hard_mode_*`, `vog_hard_mode_push` x9, `oracle_h[0..5]`: the notes hold no
  hard mode), the Praetorians' shields and the leaders' filters in the opening, the patrol beacons, the volumes named
  quarantine, `of_relic`'s container, `final_relic`, the present's two Oracles, `pm_warp_ruins`, `pm_raid_pit`, `pm_temp`,
  the test rows (`pt_test`, `test_node`, `test_sound`). The chests and spirit blooms of the patrol zone the opening plays
  in are not the raid's.
- Names still written as a number (four temperaments, one ability, the performance over Atheon's fight): what they are called is not known.
- Checkpoints are server-side `insertion_point` incidents (pairs at each encounter start in the notes), not rows; none is
  written here.
- The host's array of a name can run past this bundle's rows when another bundle has more rows of that
  name (`dynamic_object_candy` has 18, 20, 20 and 10 rows in four bundles); the scripts index their arrays
  with their own `range`.

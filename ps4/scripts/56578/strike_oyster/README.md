<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# strike_oyster: the project's own The Shadow Thief script (build 56578)

BullShcript source for the strike The Shadow Thief (world `strike_oyster`; activity 555 and the weekly, nightfall and playlist strike activities that name the same world). It is **ours**: written for this
project from the rows of the content export (the live capture, Xbox 360, build 51539, of the original world of this strike, `strike_vampire`, is applied by analogy, see below). It is not
Bungie's script and nothing here is copied from one. There is no other script for this world: the
activity host starts it with its own start-only stub (the 'start-only stub; the scripts do not drive the lifetime' path in `tools/script-host`). It is the strike's own folder: load it
with `D1_SCRIPTS_DIR_FOR=strike_oyster=<this folder>`.

Offline results only: the replay below is a unit test on the content export, with no emulator, no
client and no player. Nothing here says the strike works in game.

## Layout

| Path | What it is |
|---|---|
| `es/strike_oyster/strike_oyster.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/strike_oyster/strike_oyster/strike_oyster_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/strike_oyster/strike_oyster/enc_*.es`, `strike_*.es` | one file per encounter bundle, named for its bundle (squads, objects, the encounter's flow) |
| `es/strike_oyster/*.esu` | small classes for rows that come in groups (the phase objective and its variants) |

## The binder is written from the rows

The world's own group (`0xf29221f5` (a group of 20 rows; its name was not found among the names tried)) holds the lifetime, the lifetime
timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`. No script of this folder is its script.
The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle
0xf29221f5`. Nothing about the binder is stored in this repository, and no other file is needed to
load this folder (the shared binders of `D1_SCRIPTS_DIR` are not required, but harmless when set).

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = a live capture:
the live capture (Xbox 360, build 51539) of the **original** world of this strike, `strike_vampire`, shows the same phase order and the start in slice set 24; it is applied here by analogy and is labelled _capture of the original world, applied by analogy_ (the Taken King rework may differ). Nothing is captured of this reworked world itself; **ours** = an arrangement we
chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row
or source gives, a placeholder of ours.

**The order is inferred from the rows, and the original world's capture agrees with it (analogy only).** The eight phase rows carry no number and the bundle lists them in no order: `phase_launchtubes_main`, `phase_moonthrone_main`, `phase_moonbay_eye`, `phase_moonbay_pretank`, `phase_moonbay_tank`, `phase_moonbay_chase`, `phase_moonbay_boss`, `phase_moonbay_end`. Only the first and the last are fixed by their names with any force (the launch tubes are where the world starts and `end` closes), so the order is **inferred**: the throne and its ketch follow the launch tubes (the only two phases with a location row of their own besides the bay's `tank` and `boss`), then the bay in the order eye, pre-tank, tank, chase, boss, which is how a bay with an entrance (`pretank`: its entrance door), a tank (`tank`), a chase to the depot (`chase`) and a boss reads. Whether the eye comes before the pre-tank, and whether the throne comes before the bay at all, is not in the rows; the live capture of the original world (`strike_vampire`) shows the same order and the same start (slice set 24), applied here by analogy only.

**No community source was consulted.** The brief for this script named no mechanic from the community and no page was read, so no mechanic or number is cited to the community. Every flow
below is read from row names and is labelled ours or inferred. A reviewer with the
D1 pages can compare the flows with the strike as it was played; where they differ, the pages win.

## Bundle names

Every group id of the export is the FNV-1 of a file name. Candidate names were hashed against the
export's 29 bundle hashes; 16 match a name (the patterns tried and the hit rate are below), and the rest (ambient, public-event and object bundles, the empty ones and one audio bundle at most) hold neither a phase row nor an encounter of the strike, except three encounter bundles (`0x6e792092` in the launch tubes, `0xcc212d95` at the moon throne and `0xf35bc347` in the moon bay), which hold the strike's squads and triggers and share no name with the patterns tried: they are scripted by their group ids. Five are the strike's own:

| Bundle | Group id | What it holds |
|---|---|---|
| `strike_oyster` | `0xd55d4686` | the eight phase rows (type 60), their objectives, triggers and volumes (107 rows) |
| `bundle_6e792092` | `0x6e792092` | the launch tubes (slice set 24): the gateway, the court, the tube and its objective squads, the pods, the siva turrets, the bone traps (259 rows; no name found; the file is named for the group id) |
| `bundle_cc212d95` | `0xcc212d95` | the moon throne (slice set 64): the captain and the guard, the ships' crews, the boss (181 rows; no name found; the file is named for the group id) |
| `bundle_f35bc347` | `0xf35bc347` | the moon bay (slice set 56): the eye, the bay, the tank, the chase, the boss fight and the end dregs, 82 anti-cheese objects (529 rows; no name found; the file is named for the group id) |
| `strike_oyster_audio` | `0x068f6111` | dialogue and audio sequences (11 rows, not scripted) |

The phase and audio bundles are `strike_oyster` and `strike_oyster_audio` (the world's own name), as in the other strikes of this generator (hit rate for the strike's own named bundles: 2 of 2; the #506 scripts' `<world>_activity` pattern hit none). The three encounter bundles were looked for under `enc_<region>_oyster`, `enc_oyster_<region>`, `strike_oyster_<region>`, `<region>_oyster` and the same with the other short names and prefixes of the earlier strikes (and with the pieces of the rows' own names), for the three regions the phases name (`launchtubes` 24, `moonthrone` 64, `moonbay` 56: the names whose FNV-1 equals the slice sets' region hashes) and none was found. 16 of the 29 bundles have a name in all (the strike's two, `public_common` and the ambient `enc_<region>_amb1`, `_loot` and `_materials` bundles of the slice sets); the other bundles of the export are the public-space and ambient bundles of the slice sets this world shares with other strikes (their `enc_<region>_amb1`, `_loot` and `_materials` bundles and the unnamed encounters of regions this strike's phases never name); that reading is not checked bundle by bundle. Each encounter bundle sits alone, beside its region's ambient bundle where there is one, in the slice set of the region it is scripted for (24, 64, 56), which is the check that the bundle is the region's.

## Phase to encounter mapping

Order is inferred from the names of the phase rows and agrees with the live capture of the original world (`strike_vampire`, Xbox 360, build 51539; analogy only). The encounter of each phase is the bundle of its region; which squads belong to which phase of the bay is ours.

| # | Phase row | Region (slice set) | Encounter bundle | The phase |
|---|---|---|---|---|
| 1 | `phase_launchtubes_main` | `launchtubes` (24) | `bundle_6e792092` | the gateway and court at their volumes; the kill-the-bowl objective with the pods, tube and objective squads; the exit volume |
| 2 | `phase_moonthrone_main` | `moonthrone` (64) | `bundle_cc212d95` | goto the ketch (volume), the teleporter opened once the first squads are down, the captain's guard and the ships' crews, the boss at the teleport entry |
| 3 | `phase_moonbay_eye` | `moonbay` (56) | `bundle_f35bc347` | goto the eye (volume), the eye's squads and its boss |
| 4 | `phase_moonbay_pretank` | `moonbay` (56) | `bundle_f35bc347` | goto the bay (volume), the hall, the overlook's snipers and the bay's squads |
| 5 | `phase_moonbay_tank` | `moonbay` (56) | `bundle_f35bc347` | kill the tank (the tank and its drop) |
| 6 | `phase_moonbay_chase` | `moonbay` (56) | `bundle_f35bc347` | goto the depot (volume), the chase's squads |
| 7 | `phase_moonbay_boss` | `moonbay` (56) | `bundle_f35bc347` | kill the bay: the boss's escorts, the boss's tank, then the final boss |
| 8 | `phase_moonbay_end` | `moonbay` (56) | `bundle_f35bc347` | the end dregs, then `set_activity_complete()`; the lifetime's `end_game(30)` |

Regions: each phase's `@phase` region is the region of its location row where it holds one (`launchtubes`, `moonthrone`, and `moonbay` for the tank and boss phases), and the moon bay's for the other four (they hold none, and a bay phase plays in the bay: inferred). The start is `launchtubes` (slice set 24), the region of the first phase, and the activity table also names slice set 24 for this world (as a stand-in: the first private slice set), so the two agree by chance; the live capture of the original world (`strike_vampire`) also starts in slice set 24, which supports the start by analogy only: whether this reworked strike starts there is not captured.

Replay (script seconds, from the test): `phase_launchtubes_main` begins at 0 s, `phase_moonthrone_main` 169, `phase_moonbay_eye` 350, `phase_moonbay_pretank` 372, `phase_moonbay_tank` 394, `phase_moonbay_chase` 431, `phase_moonbay_boss` 453, `phase_moonbay_end` 530, `activity_complete` at about 554 s with 40 assists; nearly all
of it assist waits (20 s each) where a player would be the real wait.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- 3 s: the pause before the last phase completes the activity. Ours.
- `end_game(30)`: follows the #506 scripts' usage, unverified (e.g. cosmo_portal_2, which this folder follows).
- Test budgets (assist 20 s, 7200 s limit) are ours.
- Place triggers and phase ends: a scene script arms its place triggers when it starts, not after the fights before it; a trigger that is only polled and that nothing else resets is armed where its encounter begins; a phase whose only objective ends at its own place trigger ends on that trigger alone (the encounter keeps running on its own thread; the phases are marked in their `.esp`). All ours, inferred from the objective ending in a trigger row and from tester runs of 16 Dec (Winter's Run, The Sunless Cell).
- The order of the squads within a phase and which squads belong to which phase: ours (the rows say neither).
- No hard wipe is armed (`@hard_wipe()` appears nowhere): retail's flags for this strike are unknown, and a
  phase without the decorator is never wiped.
- Which of the two variants of each fight a run gets: every squad of the launch tubes, the throne and the eye and bay of the moon bay also has an `_alt` copy, with no rule picking one in the rows. The plain set is placed, ours.
- What the `ketch` objective asks beyond reaching its volume, and where the boss of the throne stands relative to it, are ours.
- Which objects make the teleporter up to the ketch and when it opens (after the first throne squads), and its light's position 0.2: ours, read from the row names; not seen working in game.
- The launch tubes' gates, the bay and depot doors and the side door are created and opened as their phase or fight starts (stand-in, ours): nothing in the rows says what opens them.

## Not written (open items)

- The `_alt` variants of every fight and their AI objectives (`obj_launchtubes_hive_alt`, `obj_moonthrone_*_alt`, `obj_moonbay_tank_alt`).
- The launch tubes' three siva turrets (power nodes, generators, mounts, destruction hop-ons), the six tendril clouds, the eighteen bone traps, the two control-point sets and `o_gate_blocker`; the waypoint monitor and volume (`pm_waypoint`, `tv_waypoint`) and the phase's action points.
- The throne's non-combat boss, the two dropship squads with their enter and exit paths, the boss-flee performance, the boss teleport and non-combat states, the turret prefab, the five tendril clouds.
- The bay's two door devices and bubble shield, the 82 anti-cheese objects with their monitors and volumes, the teleports and their hop-ons, the damage and invulnerability hop-ons, the spider tank's state, the dropship passengers, the 28 tendril clouds, the control volume, the spawn-override volume and the kill volumes.
- The squad groups (the rows list no children), the AI objectives, the firing areas, the ammo drops, the music and dialogue volumes of the phase bundle (`tv_mns02_*`, `music_cue1_trigger_volume`, `first_boss_fight_trigger_volume`, `on_ketch_trigger_volume`, `final_fight_trigger_volume`) and the audio bundle.
- Whether the reworked strike's order and start differ from the original's (above: analogy only).

## Run it

```sh
node --test test/strikes_last3.test.mjs     # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `strike_oyster.json`. The test compiles the folder (no
errors), checks that every declared member is a row of its bundle with the row's type (210 members), then
replays from phase 0 with an assist of 20 s and expects the 8 phases once each, in order,
`activity_complete` and `ended`, no failed thread, no "is not a row" log line (0 in this replay) and every assist logged (40 in this replay). The same test file runs the other
other two strikes of the batch (`strike_dolphin_dlc03`, `strike_lobster`).

In the lab, the sidecar knob `D1_SCRIPTS_DIR_FOR=strike_oyster=<this folder>` (one world per run, set in the profile's `[sidecar]` section; the lab's extra-settings list is itself split on `;`, so pass one entry) and
`D1_AH_SCRIPTS_ASSIST=15` run the strike's own scripts for activity 555, the same way King's Fall and the Vault of
Glass are loaded; no profile knob names it. Whether it runs in game has not been tried.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phase 1 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phase 2 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `strike_oyster_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `strike_oyster: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# act_mars_m07_lowergarden: the project's own The Black Garden script (build 56578)

BullShcript source for the story mission The Black Garden (world `act_mars_m07_lowergarden`; activity 204 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=act_mars_m07_lowergarden=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519, #522); the generator is `tools/script-host/tools/story-gen` (`mars_m07.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch5.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/act_mars_m07_lowergarden/act_mars_m07_lowergarden.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/act_mars_m07_lowergarden/act_mars_m07_lowergarden/act_mars_m07_lowergarden_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/act_mars_m07_lowergarden/act_mars_m07_lowergarden/enc_*.es` | one file per encounter bundle, named for its bundle |
| `es/act_mars_m07_lowergarden/act_mars_m07_lowergarden/bundle_866b68df.es` | the valley bundle (no name found; shared by the mars valley worlds): the Vex gate's defenders only |
| `es/act_mars_m07_lowergarden/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the cutscene, the kiosk placement, the heart prefab) |

## The binder is written from the rows

The world's own group (`0x4786c0e0`, 21 rows: the lifetime, its timer, the scoreboard, `players[0..15]` and `hard_wipe_globals`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (`synthesiseLifetimeBinders` in
`tools/script-host/src/scripts.mjs`); the sidecar logs `synthesised a lifetime binder for bundle 0x4786c0e0`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
`# open value: ours` in the script).

**The start slice is `capture`: slice set 144** (`plains`).

**The slice sequence is `capture`:** one run of the live capture shows 144, 8, 24, 208, 32, 200, 104, 105 and back to 104 (`plains`, `battleground`, `cabal_checkpoint`, `valley`, `catacombs`, `uppergarden`, `lowergarden`; 105 shares the lower garden's region hash and is the detour of the cinematic). The objective order in that run is `capture`: the valley goto (144 to 208), the kill and the gate (208), the catacombs goto (208 to 32), the pit (32 to 200), the upper garden kill (200), the lower garden goto (200 to 104), the glyphs, the kiosk and the heart goto (104). The three final kills (hopdown, darkness, climax) appear in that run and never show active. Phase membership comes from the row-name prefixes. The type-60 order valley, catacombs, uppergarden, lowergarden, then hopdown, darkness and climax is `capture`.

**Three phases are inferred.** `phase_plains` (no objective, slice 144) is placed first; `phase_lowergarden_cinematic` (the 105 detour) is placed after the lower garden; `phase_lowergarden_final` is placed last. **The activation of the three final kills is inferred**: they are scripted in the order hopdown, darkness, climax (ours).

**The squads are the ones one run of the live capture shows activate; which objective each belongs to is ours.** The checkpoint ambush's two psions (served on the entry to 24; ambient, the valley kill does not count them); the Vex gate's defenders, the six squads `scp_vexcloud_gate._squad[0]` to `[5]` of the valley bundle `0x866b68df` (listed in slice set 208; picked by the pattern's name, ours: the rows give no objective for them; its dropship squad and pilot are not placed, and its respawn timer is not written; they are placed together, one wave, when the valley goto's trigger fires, and the kill is done once they are dead, or let go 90 s after placing them if the client reported none of them alive, open value: ours); the catacombs' hall, pit and foyer squads (served on the entry to 32); the upper garden's squads, the boss among them (served on the entry to 200); and the lower garden's foyer, glyph, centre and nexus squads (served on the entry to 104), its five minion waves (served in 105) and the three heart minotaurs of the heart prefab, which also appears in the phase bundle under the cinematic phase. Which trigger starts which group is read from the names (ours). The follow-on cinematic, A Hero's Return (activity 206), is a separate activity and is not part of this script.

**One community source:** the upper garden's door to the lower garden (device position 1, 1 s after the boss is dead) and the lower garden's devices (the two controls and ghost cages, the spire's scaffolding, eye and tower, the block, the kiosk's positions, the key and its lasers and the door to the heart, 27 s after the lasers appear; ours: the glyph and kiosk steps wait for the party reaching the glyph and the kiosk placement's use, where the reference waits for objects we do not write) follow Blam Network's restored 56578 mission scripts (Fukugen Daihon, read from a local checkout; see THIRD_PARTY.md), as values, order and timing in our own words. Every other flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; all four encounters matched a name (`enc_checkpoint_amb1`, `enc_catacombs_m07`, `enc_uppergarden_m07` and `enc_lowergarden_m07`); the other bundles of the world hold no name found (`0x866b68df`, the valley bundle, is written by its id for the gate's defenders only). `0xe44359c7` holds the mission's music sequences (46 rows) and is not written.

| Bundle | Group id | What it holds |
|---|---|---|
| `act_mars_m07_lowergarden` | `0xf937a69b` | the ten phase rows (type 60), their objectives, triggers, the cutscene and the heart prefab (116 rows) |
| `enc_checkpoint_amb1` | `0xdfdd0e7e` | the checkpoint ambush: the road, bunker and psion squads (51 rows) |
| `enc_catacombs_m07` | `0xc1c8a8ac` | the catacombs: the hall, pit and foyer squads and triggers (75 rows) |
| `enc_uppergarden_m07` | `0x975aff36` | the upper garden: the overlook, gulch, pit, stair and bottom squads, the boss (121 rows) |
| `enc_lowergarden_m07` | `0x369a44dd` | the lower garden: the foyer, glyph, centre, nexus and minion squads, the kiosk and glyph placements, the heart prefab (225 rows) |

The regions `plains` 144, `cabal_checkpoint` 24, `valley` 208, `catacombs` 32, `uppergarden` 200 and `lowergarden` 104 and 105 (one hash for both) each equal the region hash of that slice set, which is the check that a match is not a hash coincidence.

## Phases and objectives

Order is `capture` except the three phases marked inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_plains` | `plains` (144, the start) | none (inferred) | none | ready, then a wait (open value, ours) |
| 2 | `phase_valley` | `plains` (144, then 208) | goto, kill, gate | `enc_checkpoint_amb1`, `0x866b68df` | the psions as the goto starts (ambient); the gate's six defenders (`0x866b68df`) once the goto's trigger fires, the kill once they are dead or 90 s after placing them with none reported (ours); the gate trigger |
| 3 | `phase_catacombs` | `valley` (208, then 32) | goto the catacombs | none | the goto |
| 4 | `phase_uppergarden` | `catacombs` (32, then 200) | pit, kill | `enc_catacombs_m07`, `enc_uppergarden_m07` | the start trigger; the catacombs' squads behind their triggers and the pit; the upper garden's squads, dead (ours) |
| 5 | `phase_lowergarden` | `uppergarden` (200, then 104) | goto, glyphs, kiosk, heart goto | `enc_lowergarden_m07` | the goto; the foyer and glyph squads behind their triggers; the kiosk placement, used once; the heart goto |
| 6 | `phase_lowergarden_cinematic` | `lowergarden` (105, inferred) | none (inferred) | `enc_lowergarden_m07` | the cutscene, the five minion waves one after the other (ours), then the phase's heart squads |
| 7 | `phase_lowergarden_hopdown` | `lowergarden` (104) | kill (inferred activation) | `enc_lowergarden_m07` | the waves dead, then the first heart minotaur dead (ours) |
| 8 | `phase_lowergarden_darkness` | `lowergarden` (104) | kill (inferred activation) | `enc_lowergarden_m07` | the boss trigger, then the second heart minotaur dead (ours) |
| 9 | `phase_lowergarden_climax` | `lowergarden` (104) | kill (inferred activation) | `enc_lowergarden_m07` | the third heart minotaur dead (ours) |
| 10 | `phase_lowergarden_final` | `lowergarden` (104) | none (inferred) | none | a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run; the three final kills never show active there, so their region is the lower garden's by inference.

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

`phase_plains` begins at 0 s, `phase_valley` 4, `phase_catacombs` 72, `phase_uppergarden` 96, `phase_lowergarden` 248, `phase_lowergarden_cinematic` 413, `phase_lowergarden_hopdown` 433, `phase_lowergarden_darkness` 534, `phase_lowergarden_climax` 576, `phase_lowergarden_final` 598, `activity_complete` at about 601 s with 38 assists. Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (194 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- Squad tasks, their triggers and the gaps between steps follow the 56578 reference notes (values and order only; the code and words are ours). A wait on a trigger or a health reading that could hang is capped (the caps are ours). Not seen in game yet.
- 3 s (twice): the first phase's wait and the wait before the activity completes. Open value, ours.
- Which squads each objective counts, which trigger starts which group, which wave and heart squad belongs to which final kill, and how the phase's heart squads relate to the bundle's are ours.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: what the glyph placements and the heart do in the world; when the three final kills activate; the squads that run does not show change.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The mission's music sequences (the bundle `0xe44359c7`), the vex announcement sequences and the objectives' own incoming and completion lines beyond waiting on them.
- The glyph placements' object and filter arrays, the objective bindings of the glyphs and the kiosk, the monitors (`pm_valley`, `pm_catacombs`, `pm_ledge`, `pm_cabal_checkpoint`), the kill volumes, the nav points and the minion objectives.
- The heart prefab's objects (spectacle, heart, statues, minotaur stim, dumpling controls, collar light) and the three heart minotaurs' ultra members, the door prefab (tower, scaffolding, eye, door, key), the glyph, door and ghost-cage objects and devices, the boss row of type 62.
- The squads that run does not show change: the checkpoint's road and bunker legionaries and phalanx, the catacombs' pit minotaur and first foyer goblin, the upper garden's gulch minotaur and pit hobgoblins.
- The follow-on cinematic, A Hero's Return (activity 206), which is a separate activity.
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch5.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## Waypoints

Where an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of
the phase, as listed in `tools/script-host/tools/strike-gen/markers.mjs` (the live capture's, or ours by analogy). Those
rows are written, whatever the text above says of nav and action points.

## A party already past the spot (ours)

Ours: phases 2, 3 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. Offline results only: nothing here says how it plays in game.

## A fight already left behind (ours)

Ours: in phase 2 a wait on a fight, console or flag of an area also ends once every player has been in a later area, one the mission has not used before: the area's own scripts stop running when no player is left there, so the wait could never end. In a fireteam the fight goes on while one player has not been further, and its area's scripts keep running. A squad left behind is not removed. Not covered: bosses, hard-wipe rooms, ways the script itself keeps shut. Offline results only: nothing here says how it plays in game.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `act_mars_m07_lowergarden_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `act_mars_m07_lowergarden: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end unless it is written as squads_spent() (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (a last wait written as squads_spent() is not one of these) (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock ends a fight in which something still happens; the 180 s idle release above is the one time limit on a squad. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

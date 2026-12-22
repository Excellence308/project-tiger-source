<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# mission_topknot: the project's own Regicide script (build 56578)

BullShcript source for the story mission Regicide (world `mission_topknot`; activity 273 and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with `D1_SCRIPTS_DIR_FOR=mission_topknot=<this folder>`. It is written the way the strikes were (#506,
`tools/script-host/tools/strike-gen`) and the way the other story missions were (#515, #519); the generator is `tools/script-host/tools/story-gen` (`topknot.mjs`).

Offline results only: the replay below is a unit test (`tools/script-host/test/story_batch8.test.mjs`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| `es/mission_topknot/mission_topknot.es` | the root: the phases in order, their slice regions, the lifetime start |
| `es/mission_topknot/mission_topknot/mission_topknot_missionN.esp` | one file per phase (objectives, triggers, the flow of the phase) |
| `es/mission_topknot/mission_topknot/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for any) |
| `es/mission_topknot/*.esu` | small classes for rows that come in groups (the phase objective and its variants, the cutscene and the four patrol prefab shapes) |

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

**The slice sequence is `capture`:** 8, 152, 0, 136, 128, 104, 105 (`breech` is slice set 8, `wall` 152, `block` 0, `tower` 136, `shroud` 128, `orb` 104 and 105, which share one hash; 105 is the completion). The objective order in that run is `capture`: go to the wall (8 and then 152); assault the gateway and enter the gateway (152); go to the tower (0 and then 136); kill the AI, pursue Oryx and kill the henchmen (the henchmen objective announced only: scripted as reached, labelled so; 136); go to the shroud (136); go to the orb (136 and then 128); the opening stage (104); the closing stage (104 and then 105); then the activity completes.

**The tower objectives overlap in that run** (the kill-the-AI, pursue-Oryx, kill-the-henchmen and go-to-the-shroud objectives are active together): the script runs them one after another, in phase order (ours).

**The phase order is `capture`;** the outro phase (`phase_topknot_cri_outro`) is **inferred** last: that run plays a cinematic after the completion, so the script completes the activity as the outro starts and plays the cinematic after (the cinematic's identity is inferred from the phase's name and its cinematic row).

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The patrol bundle (`0x4e8d6ed0`: public-style patrol encounters, served on the mission host) on the entry to 8, the prefabs in the order that run shows; which squads of the Hive plateau patrol changed is not stated, so all four are placed (open). The wall's squads in eight steps; the courtyard's six squads (slice 0); the tower's door, visage, henchmen and arena squads; the shroud door's three minions (128); the orb's first-stage squads, the Dead King and the later stages (104). The mass change on entering 105 is not an activation and is not scripted. The squads are placed one step at a time, each once the one before is dead (ours). The wall's gateway prefab stands as the assault starts and is activated at the gateway trigger (inferred from the row names; that run shows neither). The wall's rapture hop-on and gateway look trigger are not written.

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. The phase bundle is the world's own name; no name was found for the seven encounter bundles of the visited slices, so each is a file named for its group id. `0xa8d24bcb` holds the Oryx spawn line trigger and its volume (served in every slice). The other slice bundles (`0xabd45f37`, `0x92fe2532`, `0x50e92c05`, `0x6c4aec54` and the rest) are not written.

| Bundle | Group id | What it holds |
|---|---|---|
| `mission_topknot` | `0x0e42addb` | the phase rows (type 60), their objectives, triggers and volumes (107 rows) |
| `bundle_4e8d6ed0` | `0x4e8d6ed0` | the patrols: the public-style patrol, champion and Taken blight prefabs (724 rows) |
| `bundle_71a2d9c5` | `0x71a2d9c5` | the wall: the Cabal, Hive and Taken squads, the gateway prefab (142 rows) |
| `bundle_9e35e180` | `0x9e35e180` | the courtyard: the summoners, sentries, shards, blight squads (552 rows) |
| `bundle_9caeadd0` | `0x9caeadd0` | the tower: the door, arena, gladiator, ogre and visage squads (184 rows) |
| `bundle_efe9269e` | `0xefe9269e` | the shroud door: the door minions (49 rows) |
| `bundle_d07a6888` | `0xd07a6888` | the orb: the Dead King, the four stages, the blight spawners (266 rows) |
| `bundle_a8d24bcb` | `0xa8d24bcb` | the Oryx spawn line trigger and the music (50 rows) |

The regions `breech` 8, `wall` 152, `block` 0, `tower` 136, `shroud` 128 and `orb` (104 and 105, one hash for both) each equal the region hash of those slice sets; the shroud region is not used by a phase.

## Phases and objectives

Order is `capture` except the outro phase, which is inferred (above). The objectives of a phase are listed in the order one run of the live capture shows them.

| # | Phase row | Region (slice set) | Objectives (row group) | Encounter | The phase |
|---|---|---|---|---|---|
| 1 | `phase_topknot_goto_wall` | `breech` (8, the start) | go to the wall | `bundle_4e8d6ed0` | ready; the patrols placed in that run's order; the wall volume |
| 2 | `phase_topknot_assault_wall` | `wall` (152) | assault the gateway, enter the gateway | `bundle_71a2d9c5` | the eight squad steps one at a time (ours); the gateway trigger activates the gateway (inferred); the gateway volume |
| 3 | `phase_topknot_goto_tower` | `block` (0) | go to the tower | `bundle_9e35e180` | the courtyard's six squads; the tower volume |
| 4 | `phase_topknot_assault_tower` | `tower` (136) | kill the AI | `bundle_9caeadd0` | the four door steps one at a time (ours) |
| 5 | `phase_topknot_henchmen_tower` | `tower` (136) | pursue Oryx, kill the henchmen (the second announced only) | `bundle_9caeadd0`, `bundle_a8d24bcb` | the visage, the Oryx spawn line trigger (inferred); the henchmen and arena steps one at a time (ours) |
| 6 | `phase_topknot_goto_shroud` | `tower` (136) | go to the shroud | none | the shroud volume |
| 7 | `phase_topknot_goto_orb` | `tower` (136) | go to the orb | `bundle_efe9269e` | the orb volume; then the shroud door's squads |
| 8 | `phase_topknot_deadking_opening_orb` | `orb` (104) | the opening stage | `bundle_d07a6888` | the first stage's squads and the Dead King; done once the stage is dead (ours) |
| 9 | `phase_topknot_deadking_closing_orb` | `orb` (104) | the closing stage | `bundle_d07a6888` | the later stages in six steps (ours); done once the Dead King's squad is dead (ours) |
| 10 | `phase_topknot_cri_outro` | `orb` (104) | none (inferred) | none | `set_activity_complete()`, then the cinematic, then the lifetime's `end_game(30)` |

Regions: a phase's region is the slice its first objective is served in in that run.

## Offline replay against the content export (synthetic, the the offline replay's assist release (20 s, ours, a test value); script seconds)

`phase_topknot_assault_wall` begins at 23 s, `phase_topknot_goto_tower` 236, `phase_topknot_assault_tower` 259, `phase_topknot_henchmen_tower` 342, `phase_topknot_goto_shroud` 448, `phase_topknot_goto_orb` 470, `phase_topknot_deadking_opening_orb` 492, `phase_topknot_deadking_closing_orb` 535, `phase_topknot_cri_outro` 659, `activity_complete` at about 660 s with 32 assists (the first phase begins at 0 s). Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (119 of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts declare is placed (its rows change in the replay), and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.
- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
- That the squad steps are sequential, which objective each squad belongs to, what counts as killing the henchmen and the Dead King's stages and that the Oryx spawn line trigger gates the pursuit are ours.
- Which turret squads the first stage's turrets are (read as the first two minions') and which Hive plateau patrol squads changed (all four placed): open.

## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
Open: the conditions of every trigger; what the rapture hop-on and the gateway's push objects do; whether the gateway trigger activates the gateway; the Oryx and henchmen performances; what the mass change on entering 105 is; the cinematics but the outro's.
Everything the scripts do about them is ours and labelled so above.

## Not written

- The dialogue and music sequences, the objectives' own incoming and completion lines beyond waiting on them.
- The patrol bundle's other prefabs (the other patrols, the champion encounters, the Taken blight sets, the beacons and screens, the champion summon terminals, the landing zone device).
- The wall's second Cabal anchor, fifth Hive minion, Taken major, second anchor and summoner, blight spawners, the gateway prefab's device row and push objects and the approach triggers; the rapture hop-on and filter, the wall monitor and the gateway look trigger and point.
- The courtyard's mezzanine, other sentry, door sentry, champion, shard and blight squads and objects; the tower's other door and arena squads, portal blight, lure, immune hop-ons, performances and triggers; the shroud door's defenders and bridge objects.
- The orb's other minions, anchors and nodes, the blight spawners, the veil and the Dead King's camouflage and teleport destinations, the intro prefab, the hop-ons and filters and the inner door device.
- The squad groups (the rows list no children).
- Checkpoints and rewards: not in the rows.

## Running it

```sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch8.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
```

The compile tests need only BullShcript; the replays skip, saying so, without `D1_BUNDLES_DIR`.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `mission_topknot_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap.
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `mission_topknot: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk or cloud; a name with pike, tank, cyclops, minion or anchor never is, nor is a boss that is not a skiff). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock completes a mission or an objective. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# moon_raid_1: the project's own Crota's End scripts (build 56578)

BullShcript source for the Crota's End raid (world `moon_raid_1`; activities 15, 16, 620 and 624). They are **ours**: written for this project from the rows of
the content export and what the content says of the characters and objects behind them, the order of the encounters in the reference notes and the community's
description of the raid. They are not Bungie's scripts and nothing here is copied from one. It is the raid's own folder: load it with
`D1_SCRIPTS_DIR_FOR=moon_raid_1=<this folder>`.

**What has been seen.** The replay below runs the scripts, on the content export and with a made-up client: no emulator, no game, no player. In the
game (56578) the bridge, the hall and Ir Yut's part have each been played to their end once, all with the scripts as
they were before the opening and the seconds below were taken from the live capture. What Ir Yut does when her song is over killed nobody there: open. Crota has
been fought and not beaten: he rises, goes from place to place, his Swordbearer comes, and the Oversoul is called when somebody falls. The three times it came down one
Guardian fell two or three seconds later, not the party: open.

## Layout

| Path | What it is |
|---|---|
| `es/moon_raid_1/moon_raid_1.es` | the root: the six phases in order, their slice regions, and what the two bosses' room needs from the root (crystal, throne, barriers, the Oversoul) |
| `es/moon_raid_1/moon_raid_1/moon_raid_1_missionN.esp` | one file per phase (objective, triggers, the flow of the phase) |
| `es/moon_raid_1/moon_raid_1/raid1_*.es` | one file per encounter bundle (squads, objects, the encounter's flow) |
| `es/moon_raid_1/moon_raid_1/moon_raid_1_audio.es` | the raid's cues, a bundle of its own |
| `es/moon_raid_1/*.esu` | small classes for rows that come in groups (objective, bridge pieces, plates with their totems, a totem, crystal, throne and Oversoul, barriers) |

Every file begins with what happens in it, what of that comes from the rows, what is ours and what is not written.

## The raid, phase by phase

| # | Phase row | Region (slice set) | Encounter bundle | What happens | Over when |
|---|---|---|---|---|---|
| 1 | `raid1_hellmouth_descent_phase` | hellmouth_raid (16) | none (rows of the root) | the bridge over the pit; its file says how much of it is written | `pt_bridge_complete` |
| 2 | `raid1_abyss_maze_phase` | abyss (0) | `raid1_abyss_maze` | the dark maze; its file says how much of it is written | `pt_phase_complete` |
| 3 | `raid1_lens_bridge_phase` | lens (32) | `raid1_lens_bridge` | plate and two totems hold the bridge; the Swordbearer's sword carries one over, who kills the Gatekeeper; again until nobody is left behind; two Ogres | somebody goes through the door (`pt_raid1_lens_bridge_complete`) |
| 4 | `raid1_lens_hall_phase` | lens (32) | `raid1_lens_hall` | thrall without end, two walls held by Shriekers, a chest behind a door that shuts | somebody is through (`pt_raid1_lens_hall_complete`) |
| 5 | `raid1_lens_council_phase` | lens (32) | `raid1_lens_council` | Ir Yut sings; two Wizards and two Shriekers shield her | she is dead |
| 6 | `raid1_lens_finale_phase` | lens (32) | `raid1_lens_finale` | Crota: swords, his shield, the Oversoul when somebody falls, the chalice | he is dead: `set_activity_complete()` |

Who falls in the hall gets up again. The bridge, Ir Yut's part and Crota's are darkness zones (`@hard_wipe()`): a wipe begins the phase again at its spawn
point (`set_respawn_point`). How the party gets from the Abyss to the bridge is not in the files from the bridge on.

**The host's part.** The scripts from the bridge on use what the Vault of Glass's do (hop-ons, squads that are taken away, object states, the hard wipe):
`D1_AH_SCRIPTS_ROWS_ACTIVITIES` has to name the four activities, as the full-game profile does. What the hall's chest pays (by the incident the chest names in the
content) and that the bridge is over when the hall begins stand in `activities/definitions/raids.json`, beside the raid's encounters.

## Where each thing comes from

**row** = a row of the 56578 content export, or what the content says of the thing a row names; **notes** = the reference notes in
`ps4/fixtures/56578/activities/sequences/raid-crotas-end.json` (times, slice sets, group hashes and trigger names of one run on another build);
**community** = Destinypedia and players' knowledge, unverified; **ours** = an arrangement we chose.

| What | Source |
|---|---|
| Bundle, region, phase and member names | row: the FNV-1 of each name is the hash there (checked in the test) |
| The phases' order | notes (the order of the triggers); the bundle lists them alphabetically |
| Which encounter belongs to which phase, and which squads, objects, volumes, timers and effects it has | row (by their names) |
| Where squads stand and what each of an objective's tasks is for | row: the places of the squads and of the tasks' firing areas |
| How many of a squad come | ours where a row has one cell and no count; `@member_counts` names the ones we set |
| The seconds between the pieces of the Hellmouth's and the Abyss' bridge, the Abyss knights' 22 s and 52 s, the two Wizards, Crota's rise, the shut room and his time at a place | one run of the live capture |
| Every other number of seconds, every "no more than so many" | ours: open values, named constants at the top of each file. One is read from the notes' times: that the hall takes seconds, not minutes |
| What the sword is, who leaves it, and that only it hurts a Gatekeeper | row: it is in those characters and in the sword itself; no script does it |
| Crota on his knee: `temper_shield_stun` (`0x1702F77D`) | row: his behaviour goes down (`ultra_knight_sword_stun`, `0x684F1494`) while his shield is at zero, and gets up once it is back, but that part of it is only read while this temperament is on. Both names were found by their hash. Of the raid's characters and squads only his behaviour has it. When the original switches it on is not known: ours does as he is placed |
| The Hellmouth and the Abyss | what the headers of their files say |
| The flow of the bridge, of Ir Yut's guards, of Crota's fight | community |
| Ir Yut is `sq_boss`, Crota is `sq_ultra_knight` | row: what they are made from |
| The two bosses' abilities by hash | the names `root` and `meteor_strike` are cracked; the one that ends Ir Yut's song (`0x0E4F575F`) is not |

## Open values worth a recording

In the order they would change the scripts most: what the Abyss' darkness snare does to a player, whether its lamps protect from it and what takes it off (not set
until that is seen); whether the far plate of the lens bridge answers to fewer than three; the length of Ir Yut's song and what starts it; whether the
original switches Crota's knee (`temper_shield_stun`) on from the start, and what the second temperament with the same knee (`0x32CD8801`, no name found) is for; the time between Swordbearers and what makes him enrage; how many of each squad come and when the next do.

## Not written

Each file ends its header with its own list. The larger things: the raid's last version (`sq_final_*`, `obj_finale`, `sq_ogres`, the Gatekeepers in Crota's room),
the Abyss' darkness snare (`ho_darkness_snare`),
Crota's performances (`perf_ultra_knight` has no names in the rows), the wall across the chasm (`o_nutblocker`), the `tv_no_rezzing_*` volumes, `o_ghost_hall_door`.

## Doors, bridges and the way to the third part

One run of the live capture hides and shows the bridges' pieces with the device's first channel, which we read as its power
(inferred from that run: 0 gone, 1 there); `set_device_power()` sends it. The Hellmouth's eight pieces are made as the phase
starts, hidden at the descent, powered one every 4 s from the plate and then raised to 1. The Abyss' seven are made unpowered
with the maze and powered one every 8.6 s from its plate. The lens bridge's seven are made unpowered, powered one every 3 s (ours)
from a held plate, raised once all are there and unpowered when it falls. The Abyss' exit door and sigil controller rise when
somebody is at the finale (ours: what that run waited for is not seen). The power needs the row knobs
(`D1_AH_SCRIPTS_ROWS_ACTIVITIES`); without them the pieces are seen from the start and only rise.

The Abyss ends at a wall. The server moves the party from there to the Bridge itself (`D1_AH_SCRIPTS_HOST_MOVES`), as the capture's server does.

The hall's chest door shuts a minute after the party came in in that run. Here it stays open, so nobody misses the chest or is shut in.

The Bridge asks for six, as in the original. With fewer in the party it asks for fewer (`near_hands`, `far_hands` in `raid1_lens_bridge.es`); that is ours.

## Run it

```sh
node --test test/moon_raid_1.test.mjs          # in tools/script-host; the replay needs D1_BUNDLES_DIR
```

`D1_BUNDLES_DIR` is the content export folder holding `moon_raid_1.json`. Without it the test compiles the folder and skips the replay with a note.

## The wait on a squad (ours)

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (`squads_dead()` and `fight()`) go through one shared rule, written in `moon_raid_1_squadwait.esu` and in the `carry_clock` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (`was_reported_alive()`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (`alive_count()`, or `count_at_firing_area()` when a named member keeps the roster up) has then held at 0 for 3 s (`held_down()`, measured by the host from the client's own reports; a count above 0 in that time starts the 3 s again). A squad reported alive has no cap.
- A squad the client has not reported alive (never reported, or reported only at 0) more than 60 s after ITS OWN placement is carried on: the wait ends and the script writes one line, `moon_raid_1: the client never reported <squad> alive within 60 s of placing it, carrying on`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the 60 s again. No squad is carried on until the client has reported at least one squad alive in this world (`reports_flowing()`); until then every wait holds and one line per 60 s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in `boss`, `boss_squad`, `miniboss` or `ultra`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end (computed by the generator from the phase scripts). They log what they wait for every 60 s. Also never carried on: the squads of the world's last kill wait(s) before its end (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The 3 s, 60 s and 60 s, the boss and transport rules and the carry-on itself are open values of ours. No clock completes a mission or an objective. A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.

## A party already past the spot (ours)

Ours: phases 1 and 2 ended on a spot on the way out. That wait now also ends when the client reports a later area past the spot (the host says which area bundles are active), so a party that ran or fell past the spot is not held. No timer, and no earlier fight or console wait is touched. Only waits in the phase scripts are covered, not those inside the encounter files. Offline results only: nothing here says how it plays in game.

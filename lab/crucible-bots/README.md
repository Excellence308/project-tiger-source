<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Crucible bots (lab, 56578)

Bot Guardians that play Crucible against you and each other, offline, on the project's local servers.
**Off unless you run it by hand.** Nothing here is part of a profile, the launcher or the servers: the
scripts attach to a running game and change only that game's memory, so closing the game undoes them.

Status: early. A 6v6 (you plus 11 bots) runs on Rusted Lands and the bots fight. Aim, navigation away from Rusted
Lands and grenade use are still weak, and every address below was found in live lab sessions on one PC. They are
56578 (01.33) addresses and need
re-deriving and review before anything here is trusted or wired into the launcher.

## How bots join a match

1. **Player record.** `phantom.add_bot` calls the client's own add-player function on the game thread
   (a short code cave, `phantom.call_live`) with a record built from player 0's (`build_record`).
2. **Character.** `phantom.dress` copies player 0's character data range into the bot's record and calls
   the game's set-definition function, so the bot wears your character's gear.
3. **Body.** `phantom.spawn_body` builds a biped for the record at a position (`at=`) or an offset from
   you. A dead bot's body is rebuilt the same way, **no sooner than about 6 s after death**: rebuilding at
   once crashed the client (0x65B7F2) in two lab runs.
4. **Teams.** `firetest.set_body_team` writes the body-team byte (array at `[eboot+0x25D9CC0]`, indexed by
   biped handle & 0x1FFF). You are team 0; bot *i* is `i % 2`. The game then blocks friendly fire itself.
5. **Localize.** A bot's record +0x620 set to the local identity (`firetest.localize`) is what lets bots
   damage each other, not only you.

## What drives them

- **Actions.** Each tick a cave copies player 0's action into every bot slot of the per-player update
  block (`eboot+0x26C70E0`, `+0x20 + i*0xE0`), then applies the bot's overrides (`actions.py`):
  - flags at +4: fire 0x800000, jump 0x10, crouch 0x1;
  - yaw +8 and pitch +0xC in radians (pitch positive is down);
  - move stick +0x20/+0x24;
  - weapon slot +0x80 (0 primary, 1 special, 2 heavy);
  - the bot's own eye position +0xA0..+0xAC, without which its shots come from your camera;
  - reload: +0x78 held about 0.5 s;
  - melee: byte +0x35;
  - grenade: byte +0x38;
  - super: byte +0x3A.
- **Brain** (`brain.py`, `Brain.step`, 15 Hz):
  - target choice and head aim with lead;
  - a fire gate, plus trigger pulsing for semi-automatic weapons;
  - reloads, switching primary and special, heavy about once a minute;
  - rushing to melee inside a few metres, grenades, crouch and jump.
  - Each bot gives up for 3–6 s on a target it has pulled at 10 times without a hit, assuming it is
    behind a wall.
- **Real ammo.** The held weapon (unit +0x83C) has its reserve at +0x2490 and its magazine at +0x2494.
  `firetest.refill` tops these up, so bots no longer dry-fire.
- **Hit feedback** (`dmghook.py`). The HUD's damage handlers (dealt: 0x73F3D0; received: 0x73F6B0) are
  patched to copy each damage event into a ring buffer. Each event carries:
  - hit position and direction;
  - damage;
  - precision multiplier (about 2.16 on a headshot, 1.0 on the body);
  - victim or attacker biped.

  `run_team` pairs these into (attacker, victim, crit).
- **Learning.**
  - `Learner`: an evolution strategy over the aim and fight knobs, scored on kills, hits, crits and
    deaths.
  - `AimCal`: a pitch-offset bandit for each range band.
  - Crit height: learned from precision hits by anyone, including you.
  - Learned state goes to `bodylab/brain-memory.json` (git-ignored).
- **Spawns** (`spawnmap.py`).
  - Learns spawn points (position and facing) from where real players respawn.
  - Bots pick spawns far from enemies and near friends.
  - At the start of a match each bot is dropped once, so they don't all begin in one spot.
  - `spawnscan.py N` finds a map's spawns quickly: it drops you N times and parks an enemy bot on each
    spawn already used.
- **`noafk.py`** turns off the inactivity kick. It also puts in a guard for a null component read
  (0x82C6D9) that crashed the game once bots fired real ammo.

## Private Matches (`matchbots.py`)

`matchbots.py` watches the client and fills each Private Match with bots, by game type:

1. **Game type.** When the client enters a `pvp_` world it reads the launched activity hash from the run
   folder's `launched-activity.txt` (the responder's activity follow writes it) and looks the playlist up in
   `ps4/fixtures/56578/activities/crucible.json`: teams, team size, players. Control gets 11 bots (6v6),
   Skirmish 5 (3v3), Rumble 5 (free-for-all).
2. **Map and limits.** The lobby's choice never reaches the servers (the game sends it to its fireteam over the
   platform session, which the emulator does not carry), so `pmmap.py` reads it from the client while the
   lobby is open: u16 pairs {game type, map} followed by the options as {option, value index} pairs, and the
   content's option value lists (score and time limits). Nothing is kept by address: each read finds them by
   value and structure. It writes `crucible-lobby.txt` (`HASH MAP score=N time=S` per game type) in the run
   folder. Nothing reads that file yet; an activity host that does can follow separately.
3. **Bots.** Then it turns the inactivity kick off (`noafk.py`), adds the bots (`bodylab.py --do bots:N`) and
   runs the brains for the time limit plus 10 minutes. It asks `brainsrun.py` for a free-for-all
   (`CB_TEAM_MODE=ffa`) and the map's routes (`map=`, `navscan.py`); with the brain on `main` those are not
   there yet, so Rumble plays as two teams and the bots walk without routes. A later pull request brings them.

`py -3 lab/crucible-bots/bodylab/matchbots.py` keeps watching; `matchbots.py once` handles one match.
`D1_RUN_STAGING` (run folders) and `D1_SHAD_LOG` (the emulator log) override the default locations.

The match HUD, clock and scores in a native Private Match come from the activity host (#1009), not from here,
and the `crucible-bot-join` / `crucible-bot-report` control lines only do something on a host with #1009.

This is a lab tool: every bot lives inside your one client, so a match simulates a 6v6 rather than exercising
Crucible matchmaking. Bots that join through `d1-mp`/shadnet matchmaking would test that, later.

## Running it

You need Windows, Python 3, the project's emulator build and the local servers, set up as in
`tools/ps4_setup/README.md`. The scripts read game memory through `tools/ps4_setup/d1-winguest.py`.

1. Start a session on local servers and load into a Crucible map. The lab used Rusted Lands (135).
2. Add the bots, then run a match:

   ```sh
   py -3 lab/crucible-bots/bodylab/bodylab.py --attach --do "bots:11"
   py -3 lab/crucible-bots/bodylab/brainsrun.py 900
   ```

   `brainsrun.py` localizes every bot and runs the brains for that many seconds. It writes
   `bodylab/brainsrun.txt`, which ends with hits, crits, kill credits, look error and the aim calibration.
   Writing `stop` to `bodylab/brain-control.txt` ends it early.
3. Optional: `py -3 lab/crucible-bots/bodylab/spawnscan.py 20` records the map's spawn points.

### In a strike (PvE)

`brainsrun.py SECONDS pveonly follow map=WORLD route=RUN[:T0:T1][+RUN2...]` puts the bots on one team with you
against the strike's enemies. `route=` names recordings of a player's run (`training/runs/RUN/track.csv`, one point
every 3 m, gaps filled from the nav mesh); the bots follow it ahead of you and respawn on the nav mesh beside it.
Options: `withyou` (you play alongside: your Guardian is never moved and nothing is used for you), `nosynth` (the
bots' shots never write enemy health; only the game's own damage counts), `unlimited` (every gun stays topped up),
`hitlog` (every hit to `bodylab/hitlog.csv`). The recordings come from a recorder that is not in this folder yet.
Optional lab files, each set by an environment variable and skipped when unset:

- `CB_BUNDLES_DIR`: a folder holding the lab's own content export `<world>.json`; the bots read squad row names from it
  to know which squads the script waits on. Unset = no lookup.
- `CB_HAZARDS_FILE`: a JSON file of no-go circles (metres) the bots steer around while phases 1 and 2 run, for example
  a world's laser webs: `{"<world>": [[x, y, radius], ...]}`. Unset or unreadable = no hazards.

When the script arms an interaction for the local Guardian, `brain.py` starts a helper, `useat.py`, which is not in this
folder yet; without it the brain logs that and does nothing.

### Matchmade activities and PvE fill (`matchbots.py`, `session.py`, `routes.py`)

Both parts below are off unless mod.json turns them on: `"pve_bots": true` (bots, `brainsrun.py` and `recorder.py`
in PvE worlds) and `"team_gap": true` (memory writes: the team byte, every 0.25 s while it holds). With neither set,
`matchbots.py` does what it did before: Crucible matches only, and no writes outside them.

`matchbots.py` can also fill matchmade playlists and PvE activities. `session.py` reads which activity the client launched
(the run folder's `launched-activity.txt`, else the activity host's own log line) and what kind it is (the world
table's activity types, then the world's name). In a raid or an arena the bots play on your team and stay with you: no route,
and they fight within `raid_leash_m` (40) or `arena_leash_m` (30) metres of you (mod.json; `"raid_route": true` gives a raid
its route back). One watcher runs at a time: a newer `matchbots.py` makes an older one quit. In a strike or Nightfall the
bots play on your team and follow a route from `routes.py`: `routes.json` beside it (`{"<world>": "RUN[:T0:T1][+...]"}`, by hand), else the longest walk in
that world among your own recordings (`training/runs/*/track.csv`). Recordings and routes stay on your own PC.
With a leash, a bot more than 35 m from you for 8 s is put beside you. The bots also learn which body part a hit lands on
and keep that in `lab/body-tags.txt` on your PC (`CB_LEARN_BODY_TAGS=0` turns it off). Plates are read from the script
host's call trace, which stops after 4000 calls: later in a long raid the bots no longer see a plate change.

In a raid the bots can also hold places for you, such as the three plates of the Vault of Glass opening (`holds.py`;
mod.json `holds` names the rows). It needs two things, and without them no bot holds anything:

- `D1_SCRIPTS_TRACE_CALLS=1` in the servers' environment before the session starts: the script host then logs which
  objects the script puts in the world, and a plate is held while its own object is there.
- The volumes' boxes from your own packages: `python3 tools/ps4_setup/d1-mission-objects.py venus_raid_1`.

### In the Vault of Glass (`raid.py`, `raid/`)

In `venus_raid_1` the bots know the raid itself and `holds.py` rests: one job per bot for each part's own mechanic. Two to a plate;
the lit Confluxes shared out; teams of two that stand where they see their Oracles (`eyes.py` asks the game's own rays); the
Templar's rings and his shield's moment; the pillars, the block and the two times behind the gates; Atheon's sendings. In the
Gorgons' Labyrinth and at the jump they wait and leave it to you (mod.json `raid_solo`, `["gorgons", "jump"]` unless set). When you
are down in a darkness zone, one gets you up. `coach.py` hears how each job went. The numbers in it are ours.

It needs "the whole Vault of Glass" (#1540) and the host that goes with it (#1539): the raid's scripts, `D1_AH_SCRIPTS_ROWS_ACTIVITIES`,
`D1_AH_HARD_WIPE_BY_SCRIPTS`, and a script bridge that takes `respawn_open` and `monitor_all` from the sidecar. A build without them has
no use for the way in below. And it needs:

- the raid's way in, set in the servers' environment before the session starts. It writes what stands where to
  `content/generated/raid.json`, counts the bots in the raid's volumes, and says when the party is dead (the client reports a bot's
  death as yours):

  ```
  D1_AH_SCRIPTS_SIDECAR=node <repository>/lab/crucible-bots/raid/sidecar.mjs
  D1_AH_HARD_WIPE_BY_SCRIPTS=1
  ```
- your own places and walking map, made from your own packages (game data: they stay on your PC, `.gitignore` keeps them out). `ORACLE`
  is `d1-oracle`, `EXPORT` the content export of the world:

  ```sh
  cd lab/crucible-bots/raid
  python3 bundletags.py ORACLE PACKAGES EBOOT CACHE EXPORT.json TAGS BUNDLE...            # the raid's bundles, by group id
  python3 raid_places.py TAGS EXPORT.json ../content/generated/bundles-export/venus_raid_1.places.json
  python3 point_sets.py TAGS ../content/generated/bundles-export/venus_raid_1.paths.json WRAPPED_TAG...     # the Gorgons' rounds
  python3 nav_from_packages.py ORACLE PACKAGES EBOOT CACHE ../../../tools/ps4_setup/d1-navmesh.py ../bodylab/navmesh-venus_raid_1.json ps4_venus_destination
  ```

Without the way in or without the places, `raid.py` gives nobody a job and `holds.py` has the plates, as in any other place.

### What came with the raid and changed for every mode

The Crucible, strikes and patrols use the same brains. These are not behind a setting unless one is named. They were seen in the raid
(one player with five bots, 56578); in the Crucible and in strikes they are not checked yet.

- Writes into bodies (`bodyops.c`, `bodyops.py`: put a bot somewhere, move it, its speed, its rounds) are made by the game's own thread
  between two frames: the game packs its memory while it runs, and a write from outside once hit memory that had just been used again.
  Without the brains' hook they are made from outside, as before.
- `guardcac.py` is installed with the other crash guards: a body with no type that leaves the world (0xCAC832) no longer ends the game.
- Aiming at the game's own enemies: the lock-on and the check of it read the same body part; one that reads as no place is left out for
  2 s, not for good; how high on each kind of enemy is learned from the damage done there; a bot that lost the lock-on has it back after
  5 s. A bot stays with its enemy unless another one is 8 m better (`CB_STAY_M`).
- The gun against the game's own enemies: by the damage a second each does to that kind of body at that range, the primary until another
  one has shown that it does better.
- Nobody shoots through a teammate (before: not through you), and no heavy goes off beside one.
- A bot that gets you up looks at your Ghost and holds the use; before, no bot ever got anybody up.
- Walking: a corner is passed at 0.5 m unless the straight way is floor; which way a step to the side goes is voted on by all bots
  together; standing where it was told to stand is not taken for being stuck; a reload is held for 0.9 s.
- What a life against the game's own enemies teaches no longer moves the Crucible's knobs (`_learn_pve` in `brain-memory.json`).
- Bots are put beside you only where there is floor.

Off unless you ask for them:

| Setting | What it does |
|---|---|
| `CB_DAMAGE_TEAMS=1` | A new bot's damage goes out with its team, so its shots spare its own side. Unset: in the raid only; `0`: nowhere |
| `CB_CRASHCATCH=1` | `crashcatch.py` keeps who called whom when the game ends (`_private/crashes`, the game's memory: it stays on your PC) |
| `CB_AIMLOG=1` | What every bot's aim did with the game's own enemies (`_private/tmp/aimlog-*.csv.gz`) |

All of it is 56578 only, unverified.

A two-team playlist started with one player stops at team selection (the activity host logs "1 players is outside
the 2 to 12 range"); `matchbots.py` then holds the player's team byte at 0 through the project's `d1-teams.py` layout
until the bots join (mod.json `team_gap`, off by default; `team_gap_after_s`). The pick's range (2 to 12) is the
mode's own, not the matchmaking minimum (6 in the captured Crucible configuration), so the test server's lower minimum
(#1263, `D1_MM_MIN_PLAYERS`) is not expected to replace it; not yet tried with #1263 in game.

How the bots follow a route (`brain.py`): each bot keeps its own place on the path and moves only along it, never across
a wall to a later leg; it aims a short way ahead, never past a bend or a point the game's rays saw behind a wall, and
walks straight there. The nav-mesh planner only takes a bot back to the path. A bot pressed against a wall backs off and
replans; one more than 40 points behind the front with no enemy seen for 10 s is put back near the front (lab cheat,
`teacher.py`). They sprint when travelling, jump only where the path rises, and deploy their Ghost at an armed console.
`routesim.py` runs `Brain.step()` offline against a mock wall, to compare changes without the game.

Known open (Devil's Lair): the Ghost deploy is not drawn for bots; bot sparrows; a super's tether can catch a teammate
(the object's team component is not set for bot casts: logged, not fixed).

`bodylab.py` without `--attach` would boot into the map through a script that needs the lab's enemy
content patch. That patch is built from game data, so it is not in the repository.

## Seen in the game

All runs: 56578 (01.33), project-tiger-shadps4 a5784ec, local servers, one PC, December 2026. Rusted Lands unless
a row says otherwise.

| Area | State |
|---|---|
| Private Match fill (`matchbots.py`) | Working (14 Dec, runs 20261214-141029 to 20261214-172514, with the brain from the later refresh and the activity host from #1009): Control 11 bots, Skirmish 5, Rumble 5 free-for-all, on The Anomaly and Bannerfall. Lobby map and limits read correctly (Control 20000 / 12:00, a Skirmish set to 2500). Not run with the brain on `main`. |
| Firing, reload, weapon switching (incl. heavy), melee, grenade | Working. A bot meleed the tester to death in 3.2 s. |
| Bots damage you and each other, teams, no friendly fire | Working. A 6v6 run gave about 104 kill credits in 6 minutes. |
| Precision hits | Working. Learned crit height 1.38 m over 18 hits. |
| Aim | Weak. About 0.5–0.8% of firing steps hit. Near range is best (about 4–6% at the best pitch offset); mid and long range are near 0. Per-pull look error is now logged to tell lag, lead and spread apart. |
| Supers | Input works (Golden Gun came out), but there is no reliable "super ready" signal, so it is off (`SUPER_SLOT=False`). |
| Spawn zones and flipping | Spawns are learned. Bots don't follow team zones or flips yet. |
| Health and shield fields | Not found yet. Damage numbers come from the hook instead. |
| PvE (strikes, Nightfalls, raids) | Early: bots target mission squads with per-enemy health offsets; not tuned. |
| Play away from Rusted Lands | Poor. No nav data was found on The Anomaly, so bots walk into walls and jump at ledges; grenades often hit themselves; reaction is slow (the aim waits to settle before firing). |
| Bot problems seen on 16 Dec | A friendly bot's grenade hurts you; your hit marker ticks when a bot hits someone; your super kills make orbs for every friendly bot; no bot revived you; bots carry your name and armour. Also: choosing The Anomaly in the lobby gave a different Moon map. |
| Floors and edges (`actions.py` ray cave, `raypulse.py`) | The brain asks the game's own ray cast (a down ray, and a shot-path ray before firing) instead of only its walked-cell map: bots turn at cliff edges, climb the ledges they can, stop firing into walls they cannot shoot through, and avoid floors that move (`raypulse.py` finds those). Lab runs on Twilight Gap and The Anomaly: climbs doubled with the edge turn; marking the moving floors cut stuck counts from 355 to 313 in one A/B (one run each, a test target, not a constant). |
| Matchmade Crucible (16 Dec) | A tester on release 0.1.22 (source `1e185823`, emulator `576a1ce`), running this branch's `matchbots.py` and brain: bots filled a **matchmade** Crucible match on the Moon for the first time, and in Private Matches the same day. The tester's verdict: they now play "like bad players, not the unusable ones they were". They still fire and kill, but react slowly after seeing you, rush often (mostly shotgun pushes) and miss a target that stands still by a little. One super was seen. |
| Crash guards (`guard*.py`) | Each patches a client crash seen after bot rebuilds or in PvE. Each checks the 7-12 bytes it replaces (exactly the bytes its jump overwrites) and that its 14-byte trampoline slot is empty, and refuses to install otherwise. Build 56578 only, unverified. |
| The Vault of Glass (`raid.py`) | One player with five bots, release 0.1.34 with a host of our own (22 Dec, emulator 0964f419): from the opening to the Gatekeepers' last waves. They hold the plates and the Confluxes, shoot Oracles, take part in the Templar's fight and carry the past's pillar. Still weak: slow at the Oracles, and they die more than a player would. Not seen: Atheon. |

## Where help is wanted

- **Aim.** Use the look-error log to separate turn lag, lead and spread, then add yaw/lead calibration
  from the hit tap.
- **Health and shield.** Find the fields, so bots can play around damage.
- **Movement.** Navigation from tester playtraces (`tools/playtrace`) instead of the bots' own steering.
- **PvE.** Bots fighting mission squads.
- **Opt-in toggle.** A clean launcher setting, once the addresses are re-derived and reviewed.

## Files

| Path | Role |
|---|---|
| `bodylab/matchbots.py`, `bodylab/pmmap.py` | Private Match companion: game type → bot count; the lobby's map and limits |
| `bodylab/session.py`, `bodylab/routes.py` | The live session, the launched activity and its kind; a strike's route from your recordings |
| `bodylab/teacher.py`, `bodylab/routesim.py` | Watches the bots on a route (put-back of a bot far behind); offline route simulator |
| `bodylab/coach.py` | With no route (raids, arenas): stars and marks per bot change its habits (how early it slows near a place to hold, how far it hunts from you), kept per world |
| `bodylab/holds.py` | Which places of a raid want holding now (mod.json `holds`), from the script host's call trace and your own volume tables |
| `bodylab/raid.py`, `bodylab/eyes.py` | The Vault of Glass: one job per bot for each part; where an Oracle can be seen from |
| `raid/sidecar.mjs`, `raid/raid_state.mjs`, `raid/raid_people.mjs` | The raid's way in: the project's script sidecar with the bots' view of the raid, the volumes' counts and the party's death |
| `raid/bundletags.py`, `raid/raid_places.py`, `raid/point_sets.py`, `raid/nav_from_packages.py`, `raid/bundle_volumes.py` | Your own places, patrol ways and walking map out of your packages |
| `bodylab/bodyops.c`, `bodylab/bodyops.py` | Writes into bodies, made by the game's own thread between two frames. The second carries the first compiled; `tests/test_crucible_bots_bodyops.py` runs both on a made-up world and compares |
| `bodylab/guardcac.py`, `bodylab/crashcatch.py` | A guard for a crash at an area change; who called whom when the game ends (`CB_CRASHCATCH=1`) |
| `bodylab/floorspot.py` | Where the bots are put beside you: only where there is floor |
| `bodylab/navmerge.py` | Scans the loaded world's nav mesh again when you are off the kept one (a raid's next region) and adds the new tiles |
| `bodylab/bodylab.py` | Command console (`--do "cmd;cmd"`): `bots N`, `localize`, `brains SECS` and probes |
| `bodylab/phantom.py` | Add, dress and spawn bot players |
| `bodylab/actions.py` | The action-override cave |
| `bodylab/brain.py` | Brain, learner, aim calibration and `run_team` (the match loop) |
| `bodylab/firetest.py` | Teams, localize, ammo, and the probes these were found with |
| `bodylab/dmghook.py` | Damage-event tap |
| `bodylab/spawnmap.py`, `bodylab/spawnscan.py` | Spawn map, and fast spawn discovery |
| `bodylab/brainsrun.py` | Runs a match on an open game |
| `bodylab/goto.py`, `bodylab/shot.py`, `bodylab/noafk.py` | Positions, window screenshots, the inactivity kick |
| `lab/lab.py`, `director/director.py`, `perf/sampler.py`, `unlock/unlock_crucible.py` | Shared helpers: the game attach, entity probes, frame timing, the memory reader loader |
| `bodylab/navscan.py`, `bodylab/navmesh.py` | The nav-data memory scan and routes (Rusted Lands only so far) |
| `bodylab/guard*.py` | Crash guards (code caves) for client crashes seen in bot sessions |
| `bodylab/godaim.py` | Lab-only aim probe: chains into the action cave, patches no game code itself |
| `bodylab/raypulse.py` | Down rays over a small square, repeated: finds the cells of a floor that moves |
| `bodylab/loadtrack.py` | Read-only load timer: seconds per world-controller state, with the emulator's disk reads and CPU, to trace slow loads |

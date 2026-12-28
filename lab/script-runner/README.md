<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# script-runner: a mission-script sidecar without BullShcript (lab, 56578)

`tools/script-host` runs the project's mission scripts on Blam Network's BullShcript compiler and VM. That repository
is no longer public, so the script host can no longer be built from source, and CI skips its tests. This folder is a
runner of our own that does BullShcript's part: **d1script**, a parser and interpreter for the same `.es` / `.esp` /
`.esu` scripts, with stand-ins for the 56578 natives the scripts call. It answers `d1-activity-host` over the same
protocol (`tools/script-host/PROTOCOL.md`, version 1), so the host does not know the difference.

It is offered as a lab tool and a starting point, not as a second script host: whether it replaces the BullShcript
layer, or its behaviour is ported into `tools/script-host`, is the maintainers' call (one implementation per format).

## Running it

Python 3 and Node 22. In the session profile:

```env
D1_AH_SCRIPTS=1
D1_AH_SCRIPTS_SIDECAR=node ${REPO}/lab/script-runner/sidecar.mjs
D1_BUNDLES_DIR=<your content exports>
```

`sidecar.mjs` starts `sidecar.py` with the host's stdin and stdout. Scripts come from the folders in
`D1_SCRIPTHOST_DIRS` first (your own, outside the repository; a file there replaces the project's file of the same path)
and then from `D1_SCRIPTS_DIR` (default: `ps4/scripts/56578`, in the repository). `simgame.py` and `offline.py` take
a scripts folder on the command line. The content exports (`<world>.json` and the files beside it, below) are game data: make them
from your own game files and keep them outside the repository.

Offline, with a simulated game (nothing here says anything works in game):

```sh
python3 lab/script-runner/simgame.py <SCRIPTS_FOLDER> <ACTIVITY> <D1_BUNDLES_DIR>/<ACTIVITY>.json
python3 -m pytest tests/test_script_runner.py      # the Devil's Lair replay skips without D1_BUNDLES_DIR and D1_DEVILS_LAIR_SCRIPTS
```

## What the runner does beyond the scripts (`D1S_*`, set by `sidecar.mjs`; `0` turns one off)

| Setting | Does | Why |
|---|---|---|
| `D1S_DEFAULT_ORDERS` | a placed squad its script gives no orders gets the task its own content names (`<world>.squadmap.json` high/medium answers, else `<world>.orders.json`) | a squad with no AI objective and task stays in its spawn room, where it cannot be hurt, and the phase that waits on it never ends |
| `D1S_ROSTER_NAMED` | a squad whose every cell is a named member (`sq_tank__tank`, a boss) is placed with one body per cell | three Sepiks / two Walkers from a three-body stand-in |
| `D1S_SQUAD_STATE` | a squad the client reports only by record state stands up on state 2/3 and falls on a later 1 | as the script host reads them |
| `D1S_SEQUENCE_CONTENT` | a sequence (a voice line) lasts its own length (`<world>.sequences.json`) | lines that wait for the one before |
| `D1S_OBJECTIVE_PROGRESS` | objectives send `progress: {current, total}` | the counter (#1151) |
| `D1S_DELETE_NEW_INCARNATION` | an object is destroyed as a new incarnation with present 0 | the way the original host destroys one (not confirmed here) |

A squad its script gives an objective but no task gets the task `known-orders.tsv` (`D1_SCRIPTS_KNOWN_ORDERS=1`), then
`nearest-orders.tsv` (`D1_SCRIPTS_NEAREST_ORDERS=1`) has for it, as in `tools/script-host`; that needs `<world>.orders.json`.

**Public areas** (`D1_AH_PUBLIC_AMBIENT=1`, `ps4/scripts/56578/ambient_*`): a world whose root has no phases runs only the
bundles the host names active before the start, so each public instance places its own area's enemies. `linux/d1-linux.sh`
sets this up with `D1_PATROL_ENEMIES=1` ([what was seen](../../notes/ps4-56578-patrol-enemies-2026-12-24.md)).

Their public events are in the event bundles' scripts (`tools/script-host/tools/story-gen/events.mjs`): an objective has a countdown
(`timer_activate(seconds)`, `timer_start()`, `timer_pause()`, `timer_clear()`, `timer_get_current()`, `timer_is_complete()`) and
`set_public_event_tier(tier)`, `drop_squad(squad, n)` asks for n bodies as `place(n)` does, and a sequence's `stop()` goes to the
game. What a player uses there (the Ghost at a Warsat) comes as `interaction`, as on a patrol,
and that a zone is captured as `capturable` (`capturable _zone`, bound to its object: `reset()`, `lock()`, `unlock()`, `is_captured()`).
What hangs from a ship (the Walker) sits in the ship's `passenger` row: `seat(member)` before the member is placed, `release()` to let it fall.
Its squad stands through it, without bodies of its own, and the member says how much health it has left (`get_health_fraction()`).
The target goes from place to place by `set_task(n)`, the number of an order; `count_at_firing_area()` is 1 once he is there, and the
objective's marker hangs on him (`nav_point_activate(member)`).
`count_lost()` is how many of an event's squad are gone since it was placed (`squad_lost`), and `<objective>.count_incident(name)` how often the
game said an incident of the event's: `vex_block_sacrifice` comes once for each Vex who gives himself up at a conflux (`event_incident`). A squad is told up to six
temperaments.
Enemies who are to go get `activate_temperament("temper_despawn")` and fade away; a mission's temperaments are not sent yet.
`<objective>.announce(name)` has the host say one of the game's own lines to everybody in the area (`announce`), by an incident's name or its hash. It
shows nothing of the objective itself.
When one comes, and which, is the host's to say (`event_times.rs`, by the clock): `public_event` names it and `<objective>.is_due()` is true once. An event
without an objective (the Pikes) has both on its squad.
LAB, on the activity host: `D1_SCRIPTHOST_EVENT_WAIT=60` has them come in turn, 60 s after the area starts and after one another;
`D1_SCRIPTHOST_EVENT_KIND=vex` with it only those whose rows' name has the word in it.

**Patrols** (`ps4/scripts/56578/patrol_*`): a patrol's own host gives the missions of the beacons. `D1_AH_PUBLIC_AMBIENT=1` has them too,
always on this runner (`python3`, which the host starts itself), also where the other activities run on `tools/script-host`. They need
this folder's own export, in `D1_AH_PUBLIC_PATROL_CONTENT`, else `D1_BUNDLES_DIR`; a patrol without one plays as before. To make it:

    python3 -I tools/worldexport.py <d1-oracle> <eboot.elf> <folder outside the repository> <base packages>:<update packages> \
        ambient_cosmo ambient_moon ambient_venus ambient_mars ambient_hiveship \
        patrol_deltas_com01 patrol_accel_com01 patrol_shat_com01 patrol_plains_com01

The `ambient_*` worlds are there for their chests and material nodes: the host puts them out itself, with no script, and an area
without `<world>.places.json` has none.

For them the runner has
`enemy_kills()` (from the host's `kill`), `emotes()`, `things_gathered()` and `orbs_made()` (from its `deed`), `missions_dropped()` (`mission_dropped`: a member dropped one), `announce_incident(hash)` (`announce`), `pay_patrol_mission(reputation, glimmer, xp, incident)`
(`patrol_mission`: the host pays every member and says `bounty_complete` with the incident of that kind), `user_class()` (the `class`
of the last `interaction`: 0 Titan, 1 Hunter, 2 Warlock, -1 not known), `show_complete()` of an
objective (`banner`: it stays on the screen as complete until it is cleared), `set_patrol(kind)` of one (`patrol`: the kind of patrol mission, for its picture), `set_directive(n)` of one (`directive`: which of the
texts in its content it shows), `forget()` of a player trigger (who went through before counts no more), `disable_all_players()` of an interactable, and
`set_icon(kind, number, faction)` of an object with a use prompt (`icon`: the kind of its marker, 0 to 31; `markerNumber`,
`markerFaction`), and
`show_marker(shown)` of one (`marker`: whether it is on the screen; it goes with what the interactable is told next). A `loot`
row (what enemies of a kind drop for a task) has `enable()`, `disable()` and `get_count()`, the pickups since it was enabled (the
host's `loot`; `D1_AH_SCRIPTS_LOOT_ROWS=1`, on in a patrol), and a squad's `place(n)` asks for n bodies over its cells instead of the stand-in's three.
A patrol's squad in neither order table takes its objective's first task, as a public area's does.
`def user_import()`, `enable_all_players()` and `disable_all_players()` work in a patrol's scripts only; missions and strikes run as before.

Waits have no time caps and nothing carries a script on: a squad the client never reports holds its phase, and the
log says which one. Lab-only settings (on-demand placement, live reload) are off unless set in a `lab.json` beside
`sidecar.mjs`.

Dropships (`members_from_actors`, `activate`, `command_script` with `snap_to` / `move_to` / `follow_path`, `execute`,
`script_done`, `retire`, passenger seats' `load` / `unload` / `holds`) need #1152 with `D1_AH_SCRIPTS_MEMBER_STATES=1`
and `D1_AH_SENSE_SCHEMAS` with `2:0x808005D9` and `0x25:0x8080228D` (lab-base.env lists both), and `<world>.paths.json`.
A declared `command_script name(...)` gives the same orders when it is called; one the runner has no atom for yet is reported as
missing. `member.drop_squad(squad)` has the unit put a squad down and `member.is_dropping()` says whether it still is, as in
`tools/script-host/src/carriers.mjs`: the public areas' ships and Vex clouds bring their squads with it (`D1_AH_SCRIPTS_CARRIERS=1`;
the host then passes on what the game says of them by itself).

## Content tools (`tools/`, code only; their output is game data)

| Tool | Writes, beside the export |
|---|---|
| `worldexport.py` | the export for whole worlds (`bundlexport.py`, `squadcells.py`, `squadorders.py`, `objectids.py`, `navpoints.py`, `lootplaces.py`), from the base game's and the update's packages together, and a check that the project's scripts find their squads in it |
| `bundlexport.py` | `<world>.json`: the rows by bundle (an exporter without tiger) |
| `squadcells.py` | `<world>.squads.json`: each squad row's cell count |
| `objectids.py` | `<world>.ids.json`: the identifier the client names a used object or a picked up loot row's piece by, and the row |
| `navpoints.py` | `<world>.navs.json`: where the world's nav points stand, which goes out with an objective's waypoint: the client itself knows it only while the nav point's area is loaded |
| `lootplaces.py` | `<world>.places.json`: where each chest and material node of the public areas can stand. The activity host itself reads it (`world_loot.rs`), from the same folder as the patrols' files |
| `squadorders.py` | `<world>.orders.json`: every AI objective's tasks |
| `squadmap.py` | `<world>.squadmap.json/.txt`: which squad takes which task, with the evidence (task names, firing areas, spawns) |
| `pathmap.py` | `<world>.paths.json`: every control path's points and marker times |
| `seqdurations.py` | `<world>.sequences.json`: each sequence row's length |
| `volumes.py`, `tagdump.py`, `tagwalk.py`, `interactions.py` | trigger volumes, raw tags, uses in recorded runs |

They read your own packages through `d1-oracle` (paths as arguments). `HOW-STRIKES-WORK.md` is what we learned about
how a strike works, with where each point comes from.

## Scripts

The runner reads the project's scripts in `ps4/scripts/56578`. **Devil's Lair** is `strike_starfish` there (Sepiks
Perfected). To play it on the 2014 world's content, port it by row names with your own exports into a folder outside
the repository (`port.py`, which also writes a `bundles.map` and a port report there), then name that folder in
`D1_SCRIPTHOST_DIRS` (or on the command line for `simgame.py`). The scripts, `bundles.map` and report of a port are
game material: keep them out of the repository. Rewrites of a port (the refinery fight behind the laser mesh with its
counter, the Walker brought by its skiff, #1152) belong in that folder too.

## Files

| File | |
|---|---|
| `sidecar.mjs`, `sidecar.py` | the entry points the host starts |
| `d1script/lang.py`, `interp.py` | the parser and the interpreter |
| `d1script/runtime.py`, `natives.py` | the session (protocol, rows, phases) and the 56578 natives |
| `d1script/port.py`, `port.py` | porting a world's scripts onto another world by row names |
| `fakehost.py`, `simgame.py`, `offline.py` | simulated games for offline replays |

<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# script-host: the mission-script sidecar

This is a Node 22 process that runs Destiny 1 build 56578's mission and activity scripts on Blam
Network's MIT [BullShcript](https://github.com/Blam-Network/tiger/tree/main/packages/bullshcript)
compiler and VM. `d1-activity-host` starts one per activity instance and talks to it over JSON
lines. [PROTOCOL.md](PROTOCOL.md) is the contract. The design and the current coverage are in
[notes/ps4-56578-script-sidecar-2026-11-05.md](../../notes/ps4-56578-script-sidecar-2026-11-05.md).

## Inputs, none of them in this repository

| Variable | What it points at |
|---|---|
| `D1_TIGER_DIR` or `D1_BULLSHCRIPT_DIR` | a built tiger checkout (`npm install && npm run build -w @blamnetwork/bullshcript`), or its `packages/bullshcript` folder. If neither is set, the sidecar looks for `third-party/Blam-Network_tiger` one or two folders above the repository. |
| `D1_SCRIPTS_DIR` | the 56578 script folder: Fukugen Daihon `destiny1/v56578_17_04_12_1251_evil`. These scripts are unlicensed: read them in place, and never copy them, quote them, or commit anything derived from them ([licensing](../../ps4/design/licensing.md), rule 2). |

## Use

```sh
node --test                              # unit tests; the 56578 ones skip without D1_SCRIPTS_DIR
node tools/coverage.mjs --seconds 600    # compile/run coverage for every activity (Markdown)
node src/sidecar.mjs                     # the sidecar itself: JSON lines on stdin and stdout
```

CI's `script-host` job builds BullShcript from the public tiger repository at a pinned commit and
runs `node --test`. It does not check out Fukugen Daihon, so the tests that need the 56578 scripts
skip there.

## The live view's state file (`D1_SCRIPTS_STATE=<folder>`; off when unset, and unset in every profile)

The sidecar writes `<folder>/<activity>.<process id>.json` (step, waits, placed and alive groups, objects, triggers, monitors,
objectives; no names, ids or keys of players) at most twice a second and only when it changed, for the
[mission sandbox](../../docs/SANDBOX.md)'s **Live** view.

## Recordings (`D1_SCRIPTS_RECORD=<folder>`; off when unset, on on our servers)

The sidecar writes all a mission was told to `<folder>/<activity>.<start>.<process id>.jsonl`, once a second, so a run that
is killed keeps all but its last second. The same input gives the same run ([PROTOCOL.md](PROTOCOL.md)), so that is enough to
play it again here, as fast as the computer can:

```sh
node tools/script-host/tools/recordings.mjs <recording>          # where it stood still, and whether these scripts get past it
node tools/script-host/tools/recordings.mjs all <folder>         # every recording: what goes on now, what stands still now
node tools/script-host/tools/recordings.mjs keep <recording>     # from now on a test (D1_RECORDINGS_DIR, test/recordings.test.mjs)
node tools/script-host/tools/recordings.mjs from-log <activity-host.log> <folder>   # recordings rebuilt from an older server log
```

`D1_REPLAY_SCRIPTS=<an older ps4/scripts/56578>` plays them against other scripts. `all` compares with its last round too
(`last-results.json` in the folder) and ends with 1 when something that went on stands still.

- **What is in it**: the reports of the game that the scripts read (enemies alive, doors, triggers, areas, deaths), the time, the
  random seed, the script knobs and a hash of the scripts. **Not in it**: who played (players are `p1`, `p2`, …), names, chat,
  addresses, keys, folders. A player's file still says when somebody played what: recordings are private, like the server's
  logs, and never go into the repository, an issue or a pull request.
- **Cost**, measured with real runs: 3 to 5 ms of processor time and 5 to 16 KB for each minute of a mission. Public areas' own
  runs (`ambient_*`) are not recorded.
- **Limits**: it plays the scripts and the script host, not `d1-activity-host` or the game. When changed scripts ask for something
  else than the recorded player did, the recording no longer fits; a simulated player then goes on, and the tool says which of
  the two got past the step. A file rebuilt from a log has a tick for each 0.1 s by assumption and lacks picked-up loot and a
  patrol's kills.

## Default task for placed squads (`D1_SCRIPTS_DEFAULT_TASK=1`; off when unset, and off in both profiles until a lab run shows squads moving)

The 56578 client moves a squad to firing areas only when its squad row carries the objective reference and a top-level task index with that
task's influencer; it never picks a task itself. A script gives one with `set_task()`, and most of ours call `set_objective()` and never
`set_task()`, so those squads leave the host with task -1 and stand at their spawn. With the knob on, a squad change that places bodies on a
squad that has an objective and no task is given one in `src/default_task.mjs` (one place, whichever script placed it). **This is ours, a
stand-in, not the original game's choice.** A script's own `set_task` always wins. Rules, in order, each logged once per squad per
placement as `default-task: <squad> -> task <i> "<name or hash>" (<rule>)`:

1. **name**: the squad's name (last dotted part, `[i]` dropped, a leading `sq_` removed; failing that trailing digits, then a trailing
   `_<letter>`, stripped one step at a time: `_a1` -> `_a` -> none, `01` -> none) is, by BullShcript's FNV-1, a task name of its objective;
   failing all of those, the same names in the plural (`sq_arena_a_trooper_c` -> `arena_a_troopers`).
2. **nearest**: the task whose option firing areas are nearest the squad's spawn centroid, skipping a task whose options all have a limit
   and whose summed `max_live` is below the squad's bodies. The content export carries no positions for squads, cells or firing areas
   (squad rows hold cells and member archetype hashes, firing areas are named rows), so the sidecar gives no geometry and this rule never
   fires. No coordinates are invented; the rule is implemented and tested on synthetic geometry for when a source exists.
3. **first**: the objective's lowest-index task with at least one option naming a firing area. An export without task options (made
   before #842) cannot say; task 0 is taken and the log line says "first, export has no option data". The session does not use it (`first: false`
   in `src/session.mjs`): where one objective spans several rooms it sent squads to the wrong room in four missions, and the live
   captures of two of them show those squads with task -1. A squad only this rule would settle is left as its script placed it, with
   neither a task nor a default objective.

A squad placed with no objective is left alone (a script or generator gap), unless `D1_SCRIPTS_DEFAULT_OBJECTIVE` is on (next section). `tools/task-report.mjs` (`D1_BUNDLES_DIR=<exports> node
tools/task-report.mjs [--only a,b] [--lines]`) runs every world folder under ps4/scripts/56578 offline and prints, per world, the squads
placed, those whose task came from the script, from each rule, none, and those with no objective. Offline: nothing here says a squad moves.

## Known orders (`D1_SCRIPTS_KNOWN_ORDERS=1`; off when unset)

`ps4/fixtures/56578/scripts/known-orders.tsv` holds, from 56578 reference notes (one source), the objective and task a squad is placed with,
as row indices; `-1` is "placed with none". It is the first rule after the script's own `set_objective` / `set_task`, needs no other knob,
and a squad placed with none gets no order from any later rule. A script that names another objective than the table's falls to the rules
of the other sections, except that a squad placed with none never gets a task from the nearest-area table. Only placement orders are listed, not later changes.
Some rows are not from the notes: they are the first order one or more live captures of the original (build 51539) show for a squad, taken where every
capture of it agrees and the order's influencer is that of the same task index in 56578. Offline: nothing here says a squad moves.

## Nearest-area orders (`D1_SCRIPTS_NEAREST_ORDERS=1` or a table path; off when unset, on in the full-game profile and on our servers)

A precomputed table fills only squads that the rules above and below leave without a task: `ps4/fixtures/56578/scripts/nearest-orders.tsv`, written by
`tools/nearest-orders.mjs <packages>` (`D1_TIGER` names the tiger checkout). It gives a squad the task whose firing areas are nearest its
spawn, on the objective the script or the name rules chose, else on the nearest objective. Row indices only. **Ours, a stand-in**; a
script's own `set_objective` / `set_task` always wins. The rule is in the tool's header. Seen in the lab (run 20261223-195505-sword178n, build 56578, emulator 481e51c2 with local changes): four groups of
The Sword of Crota's Gatehouse, which stood still before, walked to the table's areas and attacked. The other rows are offline only.

## Default objective for placed squads (`D1_SCRIPTS_DEFAULT_OBJECTIVE=1` or `base`; off when unset, and off in both profiles until a lab run shows squads moving)

A squad row with no objective stands at its spawn: the client registers a squad with an AI objective's task only when the row names the
objective, and the content export carries no squad -> objective reference at all (the `squads` field of an objective task lists trigger
volumes, never squads), so 3,491 of 4,997 placed squads in the offline report had none. With the knob on, a squad change that places bodies
on a squad whose script gave it **no objective** is given one by `src/default_objective.mjs`, hooked in `src/default_task.mjs` (the same
place as the default task). **This is ours, a stand-in for a link the original game made implicitly (a bundle's one objective, a prefab's
own `_objective`), derived from names in the 56578 content exports; never the original's choice.** A script's own `set_objective` or
`set_task` always wins and is never changed. The objective goes on the squad change in the very shape `set_objective` writes (the state
field `objective: {bundle, typeId, typeIndex}`), so the activity host's squad encoder and its `objective_due` announcement treat it like a
scripted one. **The objective knob implies the default task for the squads it gave an objective to**, with or without
`D1_SCRIPTS_DEFAULT_TASK` (an objective without a task leaves the squad standing); a squad whose script gave the objective still gets a
task only with `D1_SCRIPTS_DEFAULT_TASK=1`. Scope is the squad row's own bundle, and only objectives that have tasks. Rules, in order, first
hit wins, each logged once per squad per placement as `default-objective: <squad> -> <objective> (<rule>)`:

0. **task-name** (OURS): an objective in the bundle has a task named FNV-1 of the squad's stem (leading `sq_` removed, a trailing
   `_squadNN` stripped, then trailing digits / a trailing `_<letter>` one step at a time), and only one objective has. The objective **and
   that task** are given (not the first task). It beats the token rule where they disagree (an exact task name matched the original 14 of 14).
   When no objective has the name itself, its plural is tried the same way (it names a task for 143 more squads, in 18 worlds of the export).
1. **prefab-prefix** (OURS): the squad row's dotted prefix (`sp_x.sq_y` -> `sp_x`) equals the dotted prefix of exactly one objective.
2. **sole-objective** (OURS): the bundle has exactly one top-level objective (no `.` in its name, not `pf_*`).
3. **own-token** (OURS, among two or more top-level objectives): tokens of the objective's name that not every top-level objective shares
   (`obj`, `sq`, numbers, `m03` dropped, `wave0` = `w0`) all occur in the squad's name; one such objective, or the one with the most own
   tokens when several do. A tie is left open.
4. **base-objective** (OURS, only with `base`; **weak**: it disagreed with an exact task name 13 times out of 14): no token matched and
   exactly one top-level objective has no own token.

A squad no rule settles is left open and alone, logged once per placement as `default-objective: <squad> left open (several|none)`
(`several`: some rule found more than one candidate; `none`: no candidate, or the bundle has no objective with tasks). Offline coverage
over the 3,511 unlinked rows: about 54% with `1`, 62% with `base`; `tools/task-report.mjs --objective 1|base` prints the per-world counts
by rule and the squads left open. Failure cases: several objectives with no token in the squad name (the original chose by phase), an
`obj_x` / `obj_x_alt` pair, a sole objective that was really an ambient one, and every default task being ours (squads move to the wrong
firing area; in the original the task index 0 matched 1 call in 34). Offline, from static exports: nothing here says a squad moves in game.

## Places crossed early (`D1_SCRIPTS_EARLY_TRIGGERS=1`; on in ps4/profiles/full-game.env, off when unset)

The client reports a trigger volume on entry, armed or not, and BullShcript forgets a report older than 10 s when the script arms the
trigger: a player who ran ahead had to walk back. With the knob, a trigger's first arm keeps an earlier report of any age; later arms, and
triggers crossed before a hard wipe, ask for a new entry. Offline only so far.

A trigger bound to a location asks for a player anywhere in that area. Where the client never reports it (after a team wipe, or when
somebody joins inside), it counts as tripped once a client has been in the area for 30 s (ours) while it was armed
(`src/location_arrivals.mjs`, always on). Offline only so far.

## Darkness zones (`D1_SCRIPTS_DARKNESS_ZONES=1`; on in ps4/profiles/full-game.env and on our servers, off when unset)

`ps4/fixtures/56578/scripts/darkness-zones.tsv` names, per world, the phases the content flags as a darkness zone. In those the hard wipe
is armed as if the script said `@hard_wipe()`: once the whole team is dead the phase starts again (the host's `D1_AH_HARD_WIPE`, in every
activity with `D1_AH_HARD_WIPE_EVERYWHERE=1`). `test/hard_wipe_walk.test.mjs` wipes once in every one of them and checks that what an
earlier phase set up (objects, open doors, objectives) is still there. Seen in the lab (29 December 2026, build 56578): the refinery of
the Sepiks strike starts again; in a public area nobody is wiped.

## Recorded temperaments (`D1_SCRIPTS_RECORDED_TEMPERS=1`; off when unset, in no profile)

Some behaviour of an enemy is read only while one of its squad's temperaments is on. `src/recorded_temperaments.tsv` lists, per world
and squad, those the original switched on as it placed the squad and no script of ours does; with the knob they go out with the squad.
A temperament is in it only when more than half of the squads that have it in the recordings get it on the placing row and keep
it. Most rows rest on one recording (`m` = 1), and most temperaments have no known name or effect. Offline only so far.

## Kills derived from enemy status (`D1_SCRIPTS_KILLS_FROM_ALIVE=1`; on in ps4/profiles/full-game.env, off when unset)

The activity host never sends `squad_kill` or `kill` (PROTOCOL.md lists them; the client's own kill report is not wired), so a kill
objective bound to a squad's identifier (`kill_incident_listener.bind_squad_identifier`) never counts. With
`D1_SCRIPTS_KILLS_FROM_ALIVE=1` in the sidecar's environment the sidecar derives them from the `squad_alive` reports it does get: a
report whose count is lower than the last count for that squad row means members were lost, and for each lost member it does what the two
messages do, `reportSquadKill` with the squad row's import identifier when the content export gives it one, and `reportKill` with
`{assists: [], killer: {}, victim: {}}` (BullShcript's listeners need the count of kill incidents to cap a squad-scoped count and the
`any_kill` listeners need an incident; nothing else is supplied, so a listener filtered on a killer, a victim, a bubble or a combatant name
does not count these). A report that drops by several members credits each of them. Unset or any value but `1`: nothing changes.

**The gate (on whenever the derivation is on; `D1_SCRIPTS_KILLS_FROM_ALIVE_GATE=0` turns it off).** A count drop is credited only for as many
members as the client also reported kills: a `kill` incident that arrived up to 3 s before the drop, or arrives up to 1 s after it
(`KILLS_GATE` in `src/kills_from_alive.mjs`), one incident per member. The client's count and its kill incident are not in one frame, so
both orders are allowed. This is what keeps a squad that leaves the count without being killed (unloaded with its slice set, a boss that
blinks away, a despawn) from being credited as a kill. Limits: a death the client reports no kill incident for is not credited; a friendly
or world kill that produces an incident can be matched to an unrelated drop that falls inside the window. **Squads that share one import
identifier:** BullShcript's `reportSquadKill(ident)` cannot name the row without a position (the incident has none), so a drop on such a
row is credited to that row itself (`creditRowKill` in `src/kills_from_alive.mjs`: the row's `creditedKills`, which `alive_count()` reads
for a shared identifier, plus the identifier's count); the log line says `credited to the row (ident 0x... shared by N rows)`. Unique and
missing identifiers go the old way. The profile
knob is in the `[sidecar]` section, which the activity host passes on: the sidecar is spawned from the host's environment, so it inherits
the variable (the host adds only `D1_SCRIPT_*` variables). It does nothing unless the script bridge (`D1_AH_SCRIPTS`) is on.

**This is a derivation from the client's enemy-status reports, not the client's own kill report.** It never credits the first report for a
squad, a count that rises or repeats, a squad the script placed again (the count restarts: the next report is a first report), a squad the
script killed with `squad.kill()` (until it is placed again), or anything after a hard wipe or a phase reset. What can still make it wrong:
a member that leaves the count without dying (a despawn, a squad moved out of the sensed slice), a script that removes a squad by a way
other than `kill()`, a report that arrives before the squad's placement is noted (the count restarts too late), a death the client reports
before the first count reaches us (never credited), and kills that are not the party's (a friendly or the world's). Each credit is logged
(`kills-from-alive: <squad> -N (a -> b) credited ...`). The scoreboard rules that listen to kills (unscoped, all players) also see the
derived kill with no killer.

### Has the client reported this squad?

These two read-only calls work with kill credit on or off. They use only the client's `squad_alive` messages for this squad row.
The placed roster, kill incidents and tallies do not count as reports, and nor do the synthetic assist counts, except that the lab assist keeps a history of its own for the squads it stands in for (see Lab assist).

- `sq.has_report()` becomes true on the first report, even if the count is zero.
- `sq.was_reported_alive()` becomes true on the first count above zero and stays true when the count falls to zero.

Both start false for a fresh placement, including a repeat `place()` of the same roster or a respawn that adds bodies.
Clearing the row or resetting the phase on a hard wipe also clears its history.

For a wait that needs a squad to appear and then disappear, first require `sq.was_reported_alive()`, then check that
`sq.count_at_firing_area()` stays zero for three seconds. Only allow a labelled timeout while `sq.has_report()` is false.
A first report of zero proves neither a spawn nor a kill. Before any report the existing count calls can still return the
placed roster, and `alive_count()` can also reflect tallies and kill credits. Scripts own the wait and timeout.

## Lab assist (synthetic)

`D1_AH_SCRIPTS_ASSIST=SECONDS` (empty = off; never in a profile) lets a mission's scripts run from
phase 0 to completion with no player. A script thread that has waited longer than SECONDS in a
`sleep_until` on a condition that needs a player has the condition treated as met, and the sidecar
logs `⚠ ASSIST (lab, synthetic): <thread>:<line> <condition> after Ns`. `D1_AH_SCRIPTS_ASSIST_KINDS`
limits what may be assisted (default `squad,trigger,interactable,cinematic,ready`; `destructible` is only on when named):

| Kind | Reads that are overridden |
|---|---|
| `squad` | `alive_count()`, `current_in_combat_count()`, a kill listener's `get_count()`, a named squad member's `is_alive()` and `get_health_fraction()` (a fraction: tried as 0, 0.25, 0.5, 0.75, 1) |
| `trigger` | `is_triggered()`, `test_any_inside()`, `any_objects_are_inside()`, a player monitor's `get_count()`; and a wait on a script variable whose only writer thread is held back by `active_bundles` (see below) |
| `interactable` | `is_active()` on an interactable's object, and `get_count()` of an `interactable_incident_listener` bound by `import_only_bind` (an `interactable_objective`'s `is_complete()`) |
| `cinematic` | `is_done()` on a cinematic |
| `destructible` | Opt-in, not in the default set: `is_alive()` on a world object the player destroys (a Vex node, a chest), released as false. Name it in `D1_AH_SCRIPTS_ASSIST_KINDS` with the others. A fuse on the object in the script (`sleep_until_timeout`), shorter than the assist delay, wins over the assist |
| `ready` | `c_player_script_utilities.all_players_are_ready()` (the host's own ready signal is real; this covers a client that never sends it) |

A `trigger_volume_objective`'s `is_complete()` is a script method over its player trigger's `is_triggered()`, so it is the `trigger` kind; generic and server-completed objectives are never assisted. A gate that stays blocked is said once with the calls its condition made (`reads: ...`), including a condition that reads nothing assistable.

The condition is arbitrary script code, so once the wait is over SECONDS and the real condition is
still false it is run again with the assisted reads overridden: booleans true with counts 0, 1, 2,
3 ... 64, then booleans false with 0. The first override that makes the whole condition true
releases the wait, so `alive_count() > 0` is released by a count of 1 (the squad "spawned") and the
next `alive_count() == 0` by 0, each after its own SECONDS. A condition no single override
satisfies stays blocked and is said so once. Timers and sleeps, `Sequence.is_done()` (a duration),
objectives and completion are never touched. Heuristics to know: a `sleep_until_timeout` is
assisted like a `sleep_until`; two squads wanting opposite counts in one condition are not
released; the line number is the condition's own `lineDefined` in the compiled script, `?` if the
script carries none. When the release forced a squad count of 0 (or a named member not alive), the
sidecar's own squad state takes it too, through the same report path a client's would (alive count,
tally loss, 0 alive; a member's spent edge), for the squads the condition read: the line ends
`(sidecar state: <squads> reported dead)` and a plain `if` after the wait agrees. Placing the squad
again drops that report. A count above 0 stays a read override for the waiting condition only.
`src/assist.mjs`, tests in `test/assist.test.mjs` and `test/assist_listeners.test.mjs`.

The assist also answers `sq.has_report()` and `sq.was_reported_alive()` for the squads it stands in for (lab only, synthetic). A wait such as `was_reported_alive() and alive_count() == 0` is released by the assist with no client report: while it tries the overrides it reads both calls as true for a squad with no real report, and once the wait is released it keeps its own history for that squad, so both calls answer true afterwards and stay true when the assist reports the squad fallen. The assist history is separate from the client's (`squadReports` stays clean) and resets when the squad is placed again with new bodies, when its rows are cleared, and on a hard wipe, like the real one. A real client report for a squad always wins: once one has arrived the calls answer from it alone (a real count of 0 is still "not reported alive", so a boss wait then holds until the client reports it alive). With the assist off nothing is answered and synthetic counts still set neither call. With `D1_SCRIPTS_TRACE_CALLS=1` an answer the assist made reads `-> true (assist)`.

A wait that reads only script variables (`sleep_until(summit_clear)`) is released by the thread that
sets them, so the "reads nothing assistable" line also names the scripts that assign each variable
and what their threads are doing (`waits on <condition>`, `no live thread`, or `held back, bundle X
is not in active_bundles`). A held-back writer is the case where the host's `active_bundles`
follows the client's own slice-set reports and the client never walked to the writer's region: its
`@startup` threads never start. The assist then makes that bundle active (the `trigger` kind, the
region entry a player would make), logs `[trigger=bundle X active: ...]` (once per blocked wait), and
keeps it active across later `active_bundles` until the host stops that bundle. `not is_alive()` on a squad member is released by
the final "false" mode, and `is_alive()` by "true", each after its own SECONDS, so a wait for the
boss to stand comes before the wait for it to fall; a world object's `is_alive()` (a chest, a
node) is not assisted.

## Call trace (`D1_SCRIPTS_TRACE_CALLS=1`; off when unset, in no profile)

BullShcript notes every native call as a `lua ...` line, and those stay off the wire unless `D1_SCRIPT_HOST_LOG=lua`. With the knob on
(read once, when the sidecar starts) a short subset goes to stderr as `script-host: trace: <line>`, beside the `script-host: phase <name>`
line, so the host logs it as `sidecar: script-host: trace: ...`. It is never a protocol message. The subset: object create and destroy
(`<row> t4#N object present gen G` / `object absent gen G`), interact arm and disarm (`add_players_with_activity_flag`,
`interactable set_enabled_player_filter`, `activity flag 0x... set|cleared`, and the interactable's `_use:is_active() -> v`), squad place
(`<squad> t1#N bodies=B`), the raw count (`squad <bundle>:<index> alive N (reported)`), the two squad queries
(`squad <bundle>:<index>:has_report() -> true` and `was_reported_alive()`), and the `sleep_until` a script is held on
(`thread <t> has waited 20 ticks on "<condition>"`). A polled or counted
value is passed only when it differs from the last one passed for that subject: no line per tick, and at most 4000 lines a session.
`src/call_trace.mjs`, tests in `test/call_trace.test.mjs`.

## Mission sandbox

A world's mission scripts against a simulated player, with a page to watch, take apart and change them:
`node tools/sandbox.mjs` (from this folder). The guide is [docs/SANDBOX.md](../../docs/SANDBOX.md). The sidecar's script
settings are those of `ps4/profiles/full-game.env`.

The simulated client's own values: 7 m/s; a squad stands 0.3 s after its placement and, with fight on, loses a member
every 1.5 s (divided by the party size) while the player is within 40 m; a film lasts 2 s; a console takes 3 s within
4 m; a raid runs with six players. Its walk map has no jumps or drops, so it allows drops and jumps of 3 m up and 6 m
across, and teleports (counted) where there is still no way.

The lists and buttons follow the activity panel and mission graph of Sunrise (stanuwu); no code
of theirs is used.

## Layout

| Path | What it does |
|---|---|
| `src/sidecar.mjs` | the process: reads lines, handles `hello` and `end`, and hands everything else to the session |
| `src/session.mjs` | one activity instance: the runtime, the inputs, and the outputs as protocol messages |
| `src/assist.mjs` | the lab assist (`D1_AH_SCRIPTS_ASSIST`, synthetic): releases waits only a player would |
| `src/scripts.mjs` | the compiled script set, the script source the runtime reads, stand-in bundles, and area-bundle guesses |
| `src/types56578.mjs` | 56578's row type ids, the lifetime wire mapping, and the native type → row type table |
| `src/natives56578.mjs` | the 56578 native stubs (each one logs when called) and the missing-native checks |
| `src/incidents.mjs` | incident id ↔ name hash, from Codex's catalogue (`ps4/fixtures/56578/incidents-56578.tsv`) |
| `src/bullshcript.mjs` | finds and loads the BullShcript checkout |
| `src/sandbox_client.mjs` | the mission sandbox's simulated client, auto player and findings |
| `src/sandbox_mission.mjs` | the sandbox's drafts: take apart, compile, warnings, mod export |
| `tools/sandbox.mjs`, `sandbox/` | the mission sandbox: command line, page server and page (three.js in `sandbox/vendor/`) |
| `tools/coverage.mjs` | the coverage report |
| `tools/strike-gen/` | the generator behind `ps4/scripts/56578/strike_{tracker,oath,starfish,turtle_dlc03}` (below) |
| `tools/strike-gen/ttk-a/gen.mjs` | regenerates the script folders of `strike_pandora`, `strike_reliquary`, `strike_overlord` and `strike_kingpin` from the content export (`D1_BUNDLES_DIR` or `--bundles`) |
| `test/` | Node tests on synthetic scripts we wrote (`test/synthetic.mjs`) |

## Strike script generator

`tools/strike-gen/` wrote the four strikes of `ps4/scripts/56578/strike_*` from the content export: the
objective classes, the phase files, the encounter files and the READMEs. Each of `tracker.mjs`, `oath.mjs`,
`starfish.mjs` and `turtle.mjs` holds one world's spec (phase order, regions, flows, comments) and
`readme.mjs` writes the four READMEs. The export folder (`tools/export-bundles.mjs`) is the first argument
or `D1_BUNDLES_DIR`; only row names go into the output, and the files land in `ps4/scripts/56578`.

```sh
D1_BUNDLES_DIR=<export> node tools/strike-gen/gen.mjs      # all four worlds, then the four READMEs
D1_BUNDLES_DIR=<export> node tools/strike-gen/oath.mjs    # one world (its scripts only; readme.mjs writes the READMEs)
```

Running it on the committed export reproduces the committed files byte for byte (checked for all four worlds
and the READMEs). A hand edit to a generated file is lost on the next run: change the spec instead.

Objective nav points, rows paired as `<phase>.<objective>._nav_point` with the objective's `._player_objective`, are now
written: the generated `*_nav` objective classes bind the row, activate it before `set_active()` and clear it in
`finish()`. Standalone `np_*` rows and phase-level nav points are not written, and the per-world READMEs' "not written"
lists that mention nav points predate this. `test/objective_nav.test.mjs` replays every changed world on the export.

`readme.mjs` does not compute its numbers: the bundle counts, hit rates, phase start times, assist counts and
member counts in it are literals copied from the export and the test output when the specs were written. After
a change to a spec or the export, rerun `gen.mjs`, run `node --test test/strikes_ttk_b.test.mjs` (it prints
each world's phase times, assists and member count) and update the literals in `readme.mjs` by hand.

## Objects standing from the area load

A row the recordings make at a device position other than 0 (the Vex confluxes at 1, unseen without it) gets
`snap_device_position()` before each `create()` that no position order follows: `CREATE_POSITIONS` and, where the recordings disagree, only for the
worlds whose own recording gives it, `CREATE_POSITIONS_IN` in `recorded_area.mjs`, written by
`applyPositions()` after the other passes. A class member created inside its prefab class is not covered.

`tools/strike-gen/recorded_area.mjs` lists, per world, the loose scenery a recording of the original has from the
moment its area loads; `recorded.mjs` writes it as each bundle's `make_area()`, run at the start and again after a
hard wipe. 35 more script worlds have rows of the same scenery families and are left out, as a world is listed only on its
own recordings: 14 have no recording, and in the recordings of the other 21 those rows are never made.

## The Lua BullShcript emits (bs-to-lua)

`tools/bs-to-lua.mjs` writes the Lua BullShcript's compiler produces for the project's own 56578 scripts
(`ps4/scripts/56578/<world>/`), one `.lua` per declaration named after it, plus an `index.json` mapping each file
to its source file, declaration, line map, the globals it reads and any diagnostics. Each output is then checked
with BullShcript's `compileLua`. It loads a world the way the sidecar does (`ScriptSet.fromDir`) and needs only
the BullShcript checkout; the shared `.bs` binders are not needed (the Lua refers to them by name).

```sh
node tools/bs-to-lua.mjs ../../ps4/scripts/56578/act_cosmo_m0_highway --out <dir> [--keep-going] [--natives]
node tools/bs-to-lua.mjs --all --keep-going --natives --out <dir>      # every world, summary table
```

It exits non-zero on any compile error unless `--keep-going`. `--natives` lists the globals the generated Lua
reads and the `native.*` classes and enums it fetches (the surface a host must provide). The output is for
reading only: write it outside the repository and do not commit it.

Safety: `--out` is refused when it is a file, lies under the repository, equals, contains or sits inside the
world folder, or is a non-empty folder with no `index.json` from a previous run (with `--all` each world gets
its own subfolder of `--out`, checked the same way). A rerun removes only the files the previous `index.json`
listed, then rewrites them. A missing BullShcript checkout prints the lookup list and exits 2;
`D1_BULLSHCRIPT_DIR=` (set, empty) means "no checkout", for tests. A world that compiles to no
declarations prints a warning.

## Timer lint (timer-lint)

`tools/timer-lint.mjs` reports how each mission objective or phase step ends: on a predicate (`sleep_until` on
something other than a constant), a timeout race (`sleep_until_timeout`, the timeout may win), a timer (a `sleep(N)`
with no predicate) or nothing. An objective that ends on a timer completes without the player.

```sh
node tools/timer-lint.mjs ../../ps4/scripts/56578/act_moon_m5_strength [--json]
node tools/timer-lint.mjs --all ../../ps4/scripts/56578 [--top 15] [--json] [--fail-on-flag]
```

It parses with BullShcript's own parser (`parseBungieScript`; same checkout and lookup as the sidecar, exit 2 without
one). Any script folder can be passed, including a private set outside the repository: it only reads. A step starts
at `.announce()` / `.set_active()` (or `.start()` on a phase-named receiver) in a script method and ends at the next
finish / clear / set_complete, the next step start or the end of the method; the body is read in source order with
branches flattened, so it is a heuristic, not control flow. A def that starts a step and returns without waiting hands
the wait to its caller and is not counted, so a mission that waits after calling such a helper shows no step.

Flags: `timer-after-objective` (a timer step started by announce / set_active), `long-sleep` (a literal `sleep(N)`
with N >= 20, anywhere) and `open-value` (a line whose comment says "open value"; read from the raw lines because
comments are not in the AST). `--all` prints a table per world and exits 0; `--fail-on-flag` exits 1 when anything is
flagged (not wired into CI). Output carries file:line and the method and counts, never script text.

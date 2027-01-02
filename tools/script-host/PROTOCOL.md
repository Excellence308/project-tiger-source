<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Script sidecar protocol, version 1

`d1-activity-host` runs one sidecar process per activity instance:

```sh
node tools/script-host/src/sidecar.mjs
```

The host writes JSON lines to the sidecar's stdin and reads JSON lines from its stdout. Stderr is
a human log and carries nothing the host must parse. Each line is one object with a `type` field.
The sidecar owns script semantics only. The host keeps the whole wire: RSAT encoding, udt 5
framing, memberships, slices and BAP.

This follows section 4.3 of the Fukugen Daihon gap analysis (kept outside the repository, because
it names unlicensed paths). Where this document differs, the difference is marked **Differs from
§4.3** and says why.

## Clock and ordering

- **The host owns the clock.** The sidecar never reads wall time. One `tick` message advances the
  scripts by one script tick, which is `1 / tick_hz` seconds.
- **The tick rate is 10 Hz by default**, to match the udt 5 sensor stamp: the live host's
  10 Hz clock (#295). **Differs from §4.3**, which proposed a 30 Hz `tick` carrying 30 Hz activity
  ticks and a 1 s script beat. Send one `tick` per udt 5 stamp step.
- `tick.now` is the host's clock value, in whatever unit the host stamps rows with; the udt 5
  stamp is the intended one. The sidecar copies it into every state that records a time
  (`startedAt`, `armedAt`, `placedAt`). Script time (`tick_done.time`) is separate: it counts
  ticks / `tick_hz`.
- The sidecar handles messages strictly in order. Every output a message causes is written before
  the sidecar reads the next line. Event messages between two ticks apply before the next tick.
- **One run replays exactly.** The same input lines give the same output lines (the scripts' random
  numbers come from `seed`). A host log of the input stream is therefore enough to replay a run
  offline.
- **Recordings** (`D1_SCRIPTS_RECORD`, `src/recorder.mjs`) are that log: JSON lines. First `{"rec":1,"at","env"}`, then the
  host's messages as they came, except that player keys are `p1`, `p2`, …, folders in `hello` are left out, `farm_positions` and
  `wrath_companions` are not kept, and ticks are folded into `{"ticks":N,"now","step"}`. Lines with `out` are what the sidecar
  said (`phase`, `activity_complete`, `all_dead`, `hard_wipe_armed`, `ended`, `error`, and the `scripts`' hash), for comparing.
- Within one message's output, `rows` comes first. Then `phase`, `activity_complete`,
  `hard_wipe_armed`, `all_dead` and `ended` follow in that order. After a `tick`, `tick_done`
  comes last.

## Identifiers

- **A row** is `{bundle, typeId, typeIndex}`: BullShcript's `ItemRef`. `bundle` is the bundle's
  FNV-1 hash, `typeId` the row type (the `i8` of our name refs) and `typeIndex` the row's index
  (`sub`). The host keys its row table by `(group hash, i8, sub)`. Group 0's live hash is per
  load, so the host translates `bundle` into the live group hash, as it already does.
- Host-to-sidecar messages that name a row use `bundle` and `type_index`. `typeIndex` is also
  accepted.
- Hashes are unsigned 32-bit numbers. Inputs accept a number or a `"0x…"` string.
- Player keys (`key`) are strings. A u64 character id does not fit a JSON number.

## Host → sidecar

| `type` | Fields | When | Effect |
|---|---|---|---|
| `hello` | see below | first | loads and compiles the scripts, builds the session, answers `loaded` |
| `start` | none | after the join apply is built | binds rows, runs load-time code, starts every `@startup` thread and the first phase; answers `ready` |
| `tick` | `now`, `threads?` | every udt 5 stamp step | one script tick; answers rows etc., then `tick_done` |
| `active_bundles` | `bundles[]`, `passed[]` (hashes) | a player's slice set changes (udt 21), a host move, the start, a player leaves | only threads of `bundles` run (every present player's area); `bundles` answer `area_entered()`, `passed` (bundles every present player is in or beyond now: those it had first entered no later than the slice set it is in; it shrinks when somebody goes back, and a message replaces the one before) `area_passed()`. No `passed`: a lone player's, taken as `bundles` |
| `event_start` | `bundle`, `event_id` | a public bubble's host starts one event of its rotation (stream G's `BubbleScriptBridge::start_event`) | the event's bundle joins the active set (all loaded bundles until `active_bundles` names a set), so its threads run; answers `event` |
| `event_stop` | `bundle`, `event_id` | the event's time ran out or the instance goes away | the bundle leaves the active set, so its threads stop; its rows keep their values; answers `event` |
| `players` | `players[]`: `{key, slot?, power?, team?, ready?}` | the membership roster changes | the roster the scripts see; until it is sent, the sidecar assumes one player who becomes ready on `player_spawned` |
| `player_joined` / `player_left` | `key` | join / eviction | the host-synthesized `player_joined` / `player_left` incidents |
| `player_spawned` | `key?` | client incident `player_spawned` | marks the player ready; the scripts start waiting on players. `key`: whom the report names, a guest too; else who sent it |
| `player_died` / `player_respawned` | `key` | client incident `player_died` / player sense | dead players, for a hard wipe and for `is_down()`. `key`: as with `player_spawned` |
| `trigger` | `bundle, type_index, key?` | incident 3403 (`player_trigger`) | the player trigger fired; `key`: who tripped it (`<player_trigger>.tripped_by()`) |
| `cinematic_finished` | `bundle, type_index, key?` | incident 891 | In Wrath, a keyed finish counts alongside skips once per current player for the active playback. Leaving removes the player and their vote. 30 s after the first keyed finish it is over for everybody. An unkeyed finish remains authoritative for older hosts. |
| `cinematic_skipped` | `bundle, type_index, key` | incident 1726 | counted per player; the cinematic finishes once every listed player asked (one player: at once). The host may instead decide and send `cinematic_finished` |
| `incident` | `id` or `name_hash` or `name`; `bundle`/`type_index`/`key` where the name needs them | any other client incident (the bot router may annotate a real delivery with an optional `source_object` row name) | translated through the 56578 catalogue (below); `player_spawned`, `cinematic_finished` and `cinematic_skip` with a row go where the messages above go, and anything else goes to the scripts' incident listeners by name hash |
| `squad_alive` | `bundle, type_index, count` | udt 6, squad live count (`sense.rs`) | `alive_count()` |
| `squad_state` | `bundle, type_index, state` | udt 6, the squad record's state byte (B image `+0x19`) on a decoded change | only for a squad that never sent `squad_alive`: a `1` after a `2` or `3` counts as reported alive then at 0 (`held_down()`); a `2`/`3` after that stands it back up. Meaning of the states not established: one tester run (15 Dec). `<squad>.is_fighting()` is the state 3 |
| `squad_combat` | `…, count` | udt 6 | in-combat count |
| `squad_tally` | `…, tally[]` | udt 6, B image `+0x20` (`D1_AH_SCRIPTS_SQUAD_GENERATION`) | the bodies lost per cell since the squad's generation began; `squad_alive` is then what was asked for less these |
| `squad_lost` | `…, count` | udt 6, B image `+0x20`, of the squads of a public area's running event, and of those of the bundles with its events and invasions | `count_lost()`: how many are gone since the squad was placed |
| `public_event` | `name` | a public event of a public area is due (`event_times.rs`) | `<player_objective>.is_due()`: true once, on the objective of the event whose rows' names begin with `name` (`pf_event_patrol[1]`), or on its squad where it has none (`mini_taken_invasion_core`, an invasion of the Taken); the script begins it |
| `event_incident` | `…` (the event's objective)`, name_hash, count` | an incident of a public event's own (1412 `vex_block_sacrifice`) while it is on | `<player_objective>.count_incident(name)`: how often it was said since the area's run began |
| `squad_at_area` | `…, count` | udt 6, B image `+0xC` (`D1_AH_SCRIPTS_SQUAD_GENERATION`) | `count_at_firing_area()`: how many stand at the firing area of the squad's task |
| `squad_engaged` | `…, engaged` | udt 6, B image `+0x1A` (`D1_AH_SCRIPTS_SQUAD_GENERATION`) | `is_engaged()`: a member has seen somebody |
| `squad_drop_ack` | `…, drop_id, in_progress` | udt 6 kind 1, B image `+0x14` and `+0x18` (`D1_AH_SCRIPTS_SQUAD_GENERATION`) | the squad its members put down last (`<squad>.drop_squad(squad[, n])`), and whether they are still at it; at the end that squad stands by itself |
| `hop_on` | `…, active` | udt 6 kind 0x18, B image `+4` (`D1_AH_SCRIPTS_HOP_ONS`) | `is_active()`: the effect is on something |
| `ghost_scan` | `…, done, epoch` | udt 6 kind 0x3F, B image `+4` full, `+8` (`D1_AH_SCRIPTS_HOP_ONS`, every activity) | `is_scanned()`: a Ghost has scanned the ghost link since `start_scan()` |
| `squad_kill` | `ident, at?` | kill incidents | a kill credited to the squads with that identifier |
| `kill` | `details` (BullShcript's `KillFilterDetails`) | kill incidents | kill listeners |
| `object_alive` | `…, alive` | udt 6 kind 4, B image `+4`, of the incarnation the scripts last made (`D1_AH_SCRIPTS_OBJECT_STATES`) | `is_alive()` |
| `object_held` | `…, held, key?` | udt 6 kind 4, the carry component in B (`D1_AH_SCRIPTS_OBJECT_STATES`) | `is_held()`: somebody carries the object (`key`: which player) |
| `safe_zone` | `bundle, type_index, inside` | udt 6 kind 0x1B (B tag 0x8080077E), i32 at image +0, on a change (`D1_AH_SCRIPTS_OBJECT_STATES`) | `any_objects_are_inside()`: how many objects of its filter stand in the zone; `<safe_zone>.count_inside()` |
| `monitor_all` | `bundle, type_index, all` | udt 6 kind 0x1C (B tag 0x808005C3), bool at image +1, on a change (`D1_AH_SCRIPTS_OBJECT_STATES`) | `pm_*.test_all_inside()`: every player stands in the volume |
| `player_monitor` | `bundle, type_index, count` | udt 6 kind 0x1C (B tag 0x808005C3), count at image +4, on a decoded change only (`D1_AH_SCRIPTS_PLAYER_MONITOR`) | `pm_*.get_count()` / `test_any_inside()` |
| `farm_positions` | `sample, poses` | Optional local position adapter. The stock hosted bridge does not supply this stream. | Each complete snapshot maps roster keys to finite `[x,y,z]` positions. Use increasing capture times in seconds from one clock. Duplicate or older reports are ignored. A gap over 0.8 seconds in capture or script time interrupts a hold. Missing runners must leave and enter again. If a lone runner is on the target without a valid outside observation, the host logs `Server Farm reenter section N` once while that runner remains alone there. A local adapter can increment `farm_retry` for the matching display so the assigned bot repeats the jump. The deadline stays fixed. Guest keys outside the roster count only for the original solo operator in local bot mode. |
| `actor_state` | `bundle, type_index, generation, cookie, pc, heartbeat?, failed` | udt 6 kind 2 (B tag 0x808005D9) on a decoded change (`D1_AH_SCRIPTS_MEMBER_STATES`): the incarnation the member applied (+0), its command script's current order (+0xC; the order count once the script ended), the cookie it took (+0x10), creation failed (+0x44); `heartbeat` (+0x14, up every few seconds while an order runs) only where the row settings are on | a named member's command script progress (covers the planned `actor_command_script`) |
| `passenger_state` | `bundle, type_index, generation, passenger` | udt 6 kind 0x25 (B tag 0x8080228D) on a decoded change (`D1_AH_SCRIPTS_MEMBER_STATES`): the generation the seat committed and who it holds (`null`: none) | a seat's rider is aboard / dropped |
| `health` | `…, current, max` | udt 6 (later) | |
| `objective_count` | `…, slot?, count` | udt 6 (later) | objective slot counts |
| `actor_bound` | `…, flag7, flag8` | udt 6 (later) | |
| `actor_health` | `…, fraction` | udt 6 kind 2, B image `+0x3C`, on a change (the row settings) | `<squad_member>.get_health_fraction()` |
| `actor_shield` | `…, fraction` | udt 6 kind 2, B image `+0x40`, on a change (the row settings) | `<squad_member>.get_shield_fraction()`: what is left, 0 to 1, of its second health: a shield's, or that of a boss' part which can be hurt by itself. 1 until something is reported |
| `actor_events` | `…, counts[4], fired` | udt 6 kind 2, B image `+0x1C` and `+0x2C`, on a change (the row settings) | `<squad_member>.event_has_come(name)`: how often the unit has taken up each of the four events its row asks for, and a bit for each that has come since |
| `actor_drop_ack` | `…, drop_id, in_progress` | udt 6 kind 2, B image `+0x30` and `+0x34` (`D1_AH_SCRIPTS_SQUAD_GENERATION`, in a public area's run `D1_AH_SCRIPTS_CARRIERS`) | the drop a carrier took last, counted from 1 each time it is placed, and whether it is still at it: `is_dropping()`; with `D1_AH_SCRIPTS_CARRIERS` the end of a drop lets its squads go (`spawnMode` 3, then 2) |
| `actor_standing` | `…, epoch, standing` | udt 6 (later) | |
| `actor_command_script` | `…, cookie_running?, heartbeat?, pc_reached?` | udt 6 (later) | |
| `actor_state` | `bundle, type_index, generation, cookie, pc, failed` | named member report, when enabled by the host | updates command progress only when generation and cookie match a command issued to the current actor, creation succeeded and the program counter is in range |
| `passenger_state` | `bundle, type_index, generation, passenger` | seat report, when enabled by the host | logs a matching acknowledgement for the current seat/release generation. No script wait reads this report yet |
| `device` | `bundle, type_index, position, position_stamp` | udt 6 kind 0x16 (B tag 0x80803167: position +0, counter +4) and kind 4 (the component 0x80802A74 in B), on a new counter or an end reached (`D1_AH_SCRIPTS_DEVICE_ROWS`) | the next `set_device_position()` on the row goes above the counter the client holds: a door that opens by itself, a used switch and the other devices of a group count on too |
| `interactable` | `…, used, used_stamp` | udt 6 (later) | |
| `capturable` | `…, sense` (`{locked, lockStamp, owner, progressTenths?, resetStamp}`) | a mission's run: incident 1338 (`capture`), for the zone its scripts unlocked last, once. A public area's run: incident 1338 while its event is on, for the object the event's objective counts (`progressItem`), full (`progressTenths` 10), its owner not said (-1), `resetStamp` the scripts' last one; udt 6 later | `<capturable>.is_captured()` |
| `faction` | `…, faction` | udt 6 (later) | |
| `safe_zone` | `…, inside` | udt 6 (later) | |
| `interaction` | `names[]` (hashes), `key?`, `at?`, `class?` (the user's: 0 Titan, 1 Hunter, 2 Warlock) | interaction incidents | who used it, and where he stood; an object with no import identifier has the empty name, and is the one that is open to him (`<object>.next_user()`). Wrath also accepts an unnamed plate report within one metre of a single watched plate in the sibling `raid_promise.places.json`. Only an explicit identifier matching a single active actor can stun the boss. Public instances preserve the reported position and player for Wrath. The local Wrath team receives a `Wrath plate accepted` log when the host records the first valid plate activation in an open Aksis window. The router clears `plate_accepted` on window close, phase change or wipe. |
| `loot` | `materials[]` (hashes) | gather incidents | |
| `hard_wipe` | none | the membership hard-wipe handshake completed | the running phase resets (`resetCurrentPhase`) |
| `sandbox` | `args[]` (the words after `sandbox` in a control line) | `D1_SANDBOX=1` (#1150): `phase N`, `place SQUAD [COUNT]`, `clear SQUAD\|all`, `kill SQUAD`, `trigger NAME`, `event NAME [OBJECT]`, `reload [N]`, `list` | the named step, through BullShcript's own phase jump and row actions; a bad word logs one `sandbox:` line and changes nothing (`scale` stays in the host) |
| `snapshot` | none | debugging | answers `snapshot` with BullShcript's `debugSnapshot()` |
| `end` | none | the instance closes | answers `bye`; the process exits |

The activity host does not send `squad_kill` or `kill` today. With `D1_SCRIPTS_KILLS_FROM_ALIVE=1` in the sidecar's environment the sidecar derives them from `squad_alive` drops (a derivation from enemy status, not the client's kill report; see README.md, "Kills derived from enemy status"); with it unset, nothing is derived. The derivation is gated (on unless `D1_SCRIPTS_KILLS_FROM_ALIVE_GATE=0`): a drop is credited only when the client also reported a `kill` incident within 3 s before or 1 s after it, one incident per member. A death with no kill incident is not credited. A drop on a squad row whose import identifier other rows share is credited to that row itself (not through `squad_kill`, which cannot name a row).

**Differs from §4.3:**

- `eval` (debug evaluation) is not implemented; use `snapshot`.
- `hard_wipe` takes no `reset` field. Sending it is the reset.
- The `report*` messages marked "later" are wired to BullShcript's report functions, but nothing
  on our side decodes their sense yet.

### `hello`

| Field | Default | Meaning |
|---|---|---|
| `proto` | 1 | must be 1 |
| `build` | `"56578"` | must be 56578 |
| `wrath_cache` | false | the host accepts per-character Wrath cache reports for `raid_promise` |
| `activity` | required | the `@activity` name (`cine_reveal`, `act_cosmo_m0_highway`, …) |
| `scripts_dir` | `D1_SCRIPTS_DIR` | the 56578 script folder (Fukugen Daihon `v56578_17_04_12_1251_evil`) |
| `tiger_dir` / `bullshcript_dir` | `D1_TIGER_DIR` / `D1_BULLSHCRIPT_DIR`, then `../third-party/Blam-Network_tiger` and `../../third-party/Blam-Network_tiger` beside the repository | the built BullShcript checkout |
| `bundles` or `bundles_path` | `D1_BUNDLES_DIR/<activity>.json` if present, else stand-ins | the private content export: BullShcript's `ActivityBundleTag[]` (`{bundle, tag, rows:[{name?, nameHash, typeId, typeIndex, cells?, memberNames?, childScript?, …}]}`) |
| `extra_bundles` | `[]` | more bundles to load as stand-ins, by name or hash, or `"guess"` (see below) |
| `incidents_path` | `ps4/fixtures/56578/incidents-56578.tsv` if present | the incident catalogue |
| `phase_index` | 0 | start at a later phase (resume, debugging) |
| `tick_hz` | 10 | script ticks per second |
| `seed` | 1 | the scripts' random seed. The host sends a new one for each run and logs it (`random seed N`) |
| `week` | none | the week the content's calendar has for this activity, for the one that differs by it (Challenge of the Elders, 0 to 15): a script asks with `<member>.calendar_week()`, -1 without it |
| `log` | none | `"lua"` sends every Lua note as `log` |

**The content export.** `tools/export-bundles.mjs` writes one file per world into a private
`D1_BUNDLES_DIR` outside the repository: `{world, bundles: ActivityBundleTag[], slices}`. Either
that document or a bare `ActivityBundleTag[]` is accepted. Its rows carry the game's own type
ids and indices, the squad definitions' cells and member names, objective task lists, sequence
durations and each row's import identifier. Two things come from the scripts on top: an Encounter
row's archetype (`childScript`, by the row's name), and an alias for a restored member whose name
is a prefix of exactly one content row of its type in its own bundle (`thorium_dome` →
`thorium_dome_a`), said in `loaded.notes`. Neither changes an index.

**A world no script starts.** When no `@activity` names the activity but its content export is
there (`bundles`, `bundles_path` or `D1_BUNDLES_DIR/<activity>.json`), the sidecar answers with a
start-only stub, as the upstream stubs are: `stub: true`, no `phases`, an empty `start`, and a
`notes` line saying so. The content bundles load and their own scripts, if any, run; with none,
nothing moves the lifetime and the host decides. Without content it still refuses (`no script
starts activity …`): a stub on stand-in rows would have nothing to serve. This is how the bridge's
table can list every bound PvE activity, scripted or not (`tools/ps4_setup/d1-scripts-table.py`).

`§4.3`'s `fukugen_dir`, `compiled_dir` and `tick_hz:30` / `script_tick_s` are replaced by
`scripts_dir` and `tick_hz`. The folder compiles in memory in under half a second, so nothing
derived from the scripts is written to disk.

**Stand-in bundles.** Without `bundles`, the sidecar builds rows from the scripts' own member
declarations, named the way the activity bundles name them: `<phase>.<member>`, then
`<phase>.<member>.<archetype member>`. It builds them for the binder (`story_common`,
`portal_common` or `tower_common`, chosen by folder), the activity root, and every other bundle in
the root's own folder. Their `typeIndex` values are **ours, not the game's**, so the host must
never put a stand-in row on the wire. `loaded.stand_in` says which kind of bundle is in use. Area
encounters (`enc_*`) are separate bundles, and only content lists which ones an activity loads.
`extra_bundles: "guess"` loads those whose stem ends in the activity's mission tag (`m0`, `m01`,
`portal1`, …), and a guess is labelled as one wherever it is used.

## Sidecar → host

| `type` | Fields | Host action |
|---|---|---|
| `loaded` | `activity`, `proto`, `stand_in`, `stub` (no mission scripts), `drives_lifetime`, `compile_errors[]`, `phases[]` (`{index, name, name_hash, slice, slice_hash}`), `start` (`{start_slice, start_phase, spawn_transition, region_spawn_transitions, time_of_day}`), `bundles[]` (`{bundle, tag, path, rows}`), `script_tags[]`, `notes[]`, `extra_bundles[]`, `incidents`, `tick_hz` | check it; refuse a stand-in session on the wire; the start data can replace hand-written world-table values |
| `ready` | `unresolved[]`, `host_side[]`, `drives_lifetime`, `script_tags[]`, `stubs[]` | log; refuse if `unresolved` is non-empty and the host is strict. `host_side` lists the incident listeners, which BullShcript keeps host-side by design (no bundle has a row for one) |
| `rows` | `changes[]`: BullShcript's `ItemChange` exactly (`{item:{bundle,typeId,typeIndex}, kind, state, initial?}`), plus `wire` on lifetime changes (`{phase}`) and loot changes (`{material}`, what a pickup incident is matched against) | update the row table, encode the A/B images, and send the dirty entries in the next udt 5 frame |
| `rows_cleared` | `items[]` | those rows back to fresh/default (hard wipe) |
| `phase` | `index`, `name` (the phase row), `name_hash`, `decl` (the mission class), `slice`, `slice_hash` | the lifetime's mission fields (index, phase hash, bubble, resolved from content by `slice_hash`); the GAS state for that region; teleport if the slice changed |
| `activity_flag` | `hash`, `active`, `player?` | the player rows' flags; `player`: that player's only |
| `announce` | `name_hash`, `player?` | the host says the incident itself, to everybody: a line in the feed, an effect that waits for it (`<incident_listener>.announce(name[, player])`; a public area's goes to every member who is in it, and is about a player only if he used something in an arena) |
| `takes_part` | `player` | the player, who used an object of an arena (`ARENAS` in `public_events.rs`), takes part in the public area's fight from now on (`<incident_listener>.takes_part(player)`). How many do, the host says as `event_incident` `public_event_engaged`, its `count` how many now |
| `spend` | `item` (hash), `player` | the store takes one of the item from that player (`<incident_listener>.spend(item, player)`) |
| `reward` | `prize` (`court:1`), `player?` | that fight is won: everybody who takes part is paid (`rewards/arena.rs` in the responder), `player`, who called it, the most (`<incident_listener>.reward(prize, player)`). Said before the objective is complete: with that the host forgets who took part |
| `event` | `bundle`, `event_id`, `state` (`started`, `stopped` or `refused`), `reason?` | the answer to `event_start` / `event_stop`; `refused` when the activity loads no such bundle |
| `wrath_cache` | `player` (character key) | once per character after opening the optional cache, only if negotiated in hello. The host resolves a unique roster member during the final phase. The script stops recording claims at `activity_complete`, even if the chest is still visible or a character rejoins during results. A configured responder starts the first quest step if still due. |
| `activity_complete` | `id` (965), `name: "activity_complete"`, `name_hash` (`0x42660690`) | send host incident 965 (udt 18): the host sends the completion envelope (965 → 3235 → 2937 → 2009 → 614) with its `0x80800595` body, decoded in #318 (`d1-activity-host/src/completion.rs`) |
| `ended` | none; sent once | stop ticking; BAP completion through d1-responder |
| `hard_wipe_armed` | `armed` | Whether a hard wipe may start. Wrath disarms this and the client globals row when a fight clears, even while its reward phase is still running. A later fight can arm again. |
| `all_dead` | `dead` | with `armed`, start the membership hard-wipe handshake |
| `tick_done` | `now`, `ticks`, `time` (script seconds), `threads?` | the barrier for one tick |
| `log` | `text`, `stub?`, `missing?` | tracing. Lines starting `⚠ ASSIST (lab, synthetic):` (the lab assist, below) are always sent, and the host counts them in the status file. `stub` names a 56578 stub that ran; `missing` names a native nothing answered. Both are always sent; other Lua notes only with `log: "lua"` |
| `error` | `text`, `fatal?` | a fatal error means the session did not start |
| `snapshot` | `snapshot` | |
| `bye` | none | |

`ready` comes in reply to `start`, not to `hello`, because unresolved bindings are only known once
`start` has bound the rows. **Differs from §4.3** for that reason. Section 4.3 has no `loaded`
message; this protocol adds it as the reply to `hello`.

### What a row change can carry beyond BullShcript's state

Each is sent only where the scripts used the verb, or with the setting named, so a change without them reads as before. A squad's
`roster[]` goes out in every activity. The host writes the others only in the activities of `D1_AH_SCRIPTS_ROWS_ACTIVITIES`, the ones its row settings (`D1_AH_SCRIPTS_SQUAD_GENERATION`,
`_HOP_ONS`, `_OBJECT_STATES`, `_ABILITIES`, `_CARRIERS`) are for, and starts the sidecar of any other one with those
settings empty: there no verb of `row_reports.mjs` is installed but a bound trigger group's (`{ state, volume }`) and those of a hop-on and the filter it reads (all three in every activity), a player who spawns again does not change `all_dead`, and
BullShcript's scheduler is left as it is.

| `kind` | Field | From | Meaning |
|---|---|---|---|
| `squad` | `roster[]` | `D1_AH_SCRIPTS_SQUAD_CELLS` | the squad's bodies per cell, split as the content has them. BullShcript gives the split only for a squad whose script names its counts, and the sum alone (`bodies`) for every other one |
| `squad` | `bodies` | – (a public area's run) | after `place(n)`: n of them, not as many as the content's roster has kinds |
| `squad` | `spawnPoint` | a public area's run | after `place_at(point, n)`: the hash of the name of the one of its own spawn points the squad comes in at; that of no name after a `place()`: any |
| `squad` | `firingAreas` | a public area's run | after `set_firing_areas(beside)`: the reference of the `firing_area_set` (kind 42) in which a squad with no objective fights |
| `squad`, `actor` | `spawnMode` | `D1_AH_SCRIPTS_CARRIERS` | how the squad, and a named member of it, comes: 3 while a carrier has it (`drop_squad()`), 2 once it let go and after a `respawn()`; absent: placed. The host writes it with `D1_AH_SCRIPTS_SQUAD_GENERATION` |
| `object` | `capturable` | a public area's run | a zone to capture: `{icon, locked, lockStamp, resetStamp}` (`<capturable>.lock()`, `unlock()`, `reset()`); the client takes the lock and the reset only when their count goes up |
| `playerObjective` | `progressItem` | a public area's run | the object whose own count the objective shows (`progress_bind()`): of a zone to capture the HUD has the bar and how many players hold it |
| `playerObjective` | `countdown`, `tier` | a public area's run (`D1_AH_PUBLIC_AMBIENT`) | a public event's: `{at, duration, remaining, running}`, seconds with `at` a tick (`timer_activate()`, `timer_start()`, `timer_pause()`, `timer_clear()`), which the host turns to each member's own clock; `0` to `3`, none to gold (`set_public_event_tier()`). An objective that goes from incoming or active to complete with a tier ends the area's event: the host tells and pays who took part |
| `squad` | `drop` | `<squad>.drop_squad(squad[, n])` | `{id, squads[]}`: the squad its members are to put down, and which drop that is, counted from 1 |
| `actor` | `events[]` | `listen_for_event(name)`, `stop_listening(name)` | up to four `{name, count}`: the events of its own behaviour its unit is to report; the count goes up each time one is asked for anew |
| `actor` | `behaviour.awarenessFlags`, `awarenessMask` | `set_control_flag(8 or 16, on)` | the two flags go with BullShcript's own four, in the same words |
| `object` | `commands[]` | `make_carryable()`, `show_marker(which)`, `hide_marker(which)`, `snap_device_position(p)` | `{carry}`, `{marker: {shown, which}}`, `{device: {channels}}`: what the client is to do with the object besides making it |
| `device` | `snap` | `snap_device_position(p)` on a device row | the device is there at once; without it, it moves there |
| `object` | `place` | `set_object_place(n)` | which of the places its row has in content the object stands at, from 0; absent: as it was, the first for a new row |
| `object` | `objectTimer.total` | `activate(seconds)`, `add_time(seconds)` | the whole of its time, which is what the client draws the rest against |
| `machine` | `performance`, `cues[]` | `start_performance(name, over)`, `cue_performance(name[, of])`, `stop_performance()` | `{generation, name, override}`: a performance by name and the one that is to follow it, and the cues given since |
| `objectFilter` | `predicates[]` | `add_player`, `add_status`, `leave_out_status`, `leave_out(volume)`, `keep_in(volume)` | besides BullShcript's: `{kind: "player", item: {player}}`, `{kind: "status", statusNameHash, remove}`, `{kind: "volume", item, inside, remove}`, applied one after the other |
| `hopOn` | `players`, `volume`, `once` | `set_all_players()`, `keep_all_players()`, `set_volume(volume)`, `set_filter_once(filter)` | whom the effect goes on besides what a filter names; `once`: the client does not put it back on whoever has lost it |
| `music` | `sections` | `cue_music()` | an activity's own score (row type 11): the mask of the sections that may play (`D1_AH_SCRIPTS_MUSIC_ROWS`) |
| `ghostLink` | `enabled`, `epoch` | `start_scan()`, `stop_scan()` | what a Ghost scans: `epoch` is the number of the scan, one more with each start |
| `lifetime` | `quarantine` | `set_quarantine(slice_set, volume, name)`, `clear_quarantine()` | `{sliceSet, volume, name}`: where the party has to be; the client puts whoever stays out of the volume at the spawn points of that name. `null` = nowhere again; absent = as it was |
| `lifetime` | `respawnPoint` | `set_respawn_point(slice_set, name)`, `clear_respawn_point()` | `{sliceSet, name}`: the named spawn points the party comes back at. `null` = none again; absent = as it was |
| `objective` | `slots[]`, `unk1` | `reset()` | one value for every task the objective has (BullShcript changes the first one's) and the count of resets |
| `sequence` | `pairs[]` | `set_switch_mask(mask)` | a pair whose `value` is the empty name's hash is a switch mask, its `name` the mask; one pair a switch, up to three |

### The lifetime

A lifetime change keeps BullShcript's state, `{state, joinFlag, timeOfDay?}`, and adds
`wire: {phase}`. `phase` is the decoded value our lifetime record carries, the `@phase` of a
sensor list. The mapping is Codex's (#304):

| Runtime `state` | Meaning | `wire.phase` |
|---:|---|---:|
| 0 | pregame | 1 |
| 1 | countdown (the +1 shift only; never seen on 56578) | 2 |
| 2 | active | 3 |
| 3 | cinematic hold | 4 |
| 5 | results (`end_game`'s first write) | 6 |
| 6 | ended | 8 (a cinematic) or 7 (gameplay) |

The ended value depends on the activity's kind, not on the runtime: #318 recorded 6 → 8 for a
cinematic and 6 → 7 for gameplay (36 gameplay activities in the live captures, the 7 about 30 s
after the 6). The host's lifetime encoder (`row_encoders.rs`) picks it from the activity table's
`kind=`; the sidecar's `wire.phase` for 6 is the cinematic's 8.

Any other state gets `wire.phase: null`, and the host should refuse it. `ended` follows the
change to 6. **Differs from §4.3** (an addition): §4.3 left the 56578 numbering to the host.

### Incidents

The catalogue is Codex's `ps4/fixtures/56578/incidents-56578.tsv` (#306; columns `index`,
`name_hash`, `name`, …). Without it the sidecar still knows four 56578 ids, which #304 resolved from
the owned registry: 891 `cinematic_finished`, 965 `activity_complete`, 1726 `cinematic_skip` and 2681
`cinematic_started`. An `incident` the catalogue cannot resolve answers `error` and changes nothing.

## A session, end to end

```text
→ {"type":"hello","proto":1,"build":"56578","activity":"cine_reveal"}
← {"type":"loaded","stand_in":true,"phases":[{"index":0,"name":"cine_106_trv_phase",…},…],…}
→ {"type":"start"}
← {"type":"ready","unresolved":[],"stubs":["import_only_clear_slice_set_assignment"],…}
← {"type":"phase","index":0,"name":"cine_106_trv_phase","slice":"plaza",…}
→ {"type":"player_spawned","key":"1"}
→ {"type":"tick","now":1}
← {"type":"rows","changes":[{"kind":"lifetime","state":{"state":0,…},"wire":{"phase":1},…},
                            {"kind":"cinematic","state":{"playing":{"startedAt":1}},…},
                            {"kind":"lifetime","state":{"state":3,…},"wire":{"phase":4},…}]}
← {"type":"tick_done","now":1,"ticks":1,"time":0.1}
→ {"type":"cinematic_finished","bundle":…,"type_index":…}
→ {"type":"tick","now":2}
…
← {"type":"activity_complete","id":965,"name_hash":1113982608,…}
…
← {"type":"rows","changes":[…{"kind":"lifetime",…,"wire":{"phase":6}}]}
← {"type":"rows","changes":[…{"kind":"lifetime",…,"wire":{"phase":8}}]}
← {"type":"ended"}
→ {"type":"end"}
← {"type":"bye"}
```

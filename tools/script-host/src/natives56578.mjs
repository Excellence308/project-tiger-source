// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Sidecar squad queries and stubs for natives the 56578 scripts call that
// BullShcript's 01.29 host does not answer. Each stub stands in for a verb
// whose 56578 behaviour is unknown. A stub command
// does nothing and answers true (as BullShcript's own fallback does), a
// predicate answers false so the script holds where it is. Every call logs
// `stub56578 <path>:<verb>`, so a run says which stubs it leaned on.
//
// Registered into BullShcript's bound-object verb table (MIT) as an
// extension; nothing in the checkout is modified. A verb BullShcript already
// has is never replaced.

import { comeAndGo } from "./named_members.mjs";
import { readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";

// The verb table is shared. Each runtime has its own writer and report history.
const reportsByWriter = new WeakMap();
// The lab assist's own answers, kept apart so the real history stays clean (see Assist).
const assistByWriter = new WeakMap();
const SQUAD_QUERIES = ["has_report", "was_reported_alive"];
// What the generated squad waits (tools/strike-gen/carry.mjs) read besides the two queries: per writer, the squads' reported-at-0 times, the
// world's "a squad has been reported alive" flag and the script clock.
const waitStateByWriter = new WeakMap();
// was_away(): the longest pause between two looks of a running script at a squad (a sleep(1) stretched by a tick), in seconds
const AWAY_SECONDS = 3;
const lookedByWriter = new WeakMap(); // writer -> squad key -> when its script last asked
// How long a squad's count must stay at 0 before a named member of it that was never reported dead is. In the hosted sessions'
// logs of 22 Dec a boss or captain squad came back above 0 within a minute 25 times, after 17.9 s at most (a pooled captain's
// flapped to 0 for up to 14.2 s; BullShcript notes that a teleporting boss dips too). The logs do not tell a dip from a new wave.
const MEMBER_GONE_SECONDS = 30;

// The client's own word that a named member died: it last said of him, alive until then, that he has no unit, its last count of
// his squad is 0, and it counted the squad above 0 since the squad's latest placement. No kill has to be credited for it:
// BullShcript reads a one-man squad as placed less credited kills, and a kill incident can have gone to another squad's drop
// (kills_from_alive.mjs is first in, first out): The Summoning Pits' boss stood for the scripts after he died (24 Dec).
function memberDied(state, member, squad) {
  const said = state.members?.get(member);
  // 2 s after it, so that an area being left can still take it back.
  return said?.diedAt !== undefined && state.now() - said.diedAt >= 2 && said.diedAt >= (state.squadPlaced.get(squad) ?? 0) && state.up.has(squad) && (state.lastCounts.get(squad) === 0 || state.zeros.has(squad));
}

export function bindSquadReports(runtime, reports, itemKey, assistReports, waitState) {
  const { writer } = runtime;
  reportsByWriter.set(writer, reports);
  if (waitState) waitStateByWriter.set(writer, { ...waitState, now: () => runtime.now });
  if (assistReports) assistByWriter.set(writer, assistReports);
  // The emitted state only stamps placedAt when bodies increase. Observe this
  // writer's placement calls so a second place() of the same roster resets too.
  // A respawn with no missing members makes no write. A drop that keeps its
  // survivors sets carried without starting a new wave.
  const bodies = writer.bodies.bind(writer);
  writer.bodies = (row, count, change) => {
    if (count > 0) count = waitStateByWriter.get(writer)?.asks || count; // place(n) below
    // The script's own remove() or kill(), where it reaches the client (named_members.mjs comeAndGo): gone at once.
    if (waitState?.gone && comeAndGo()) {
      const key = itemKey(row.bundle, row.typeIndex);
      const members = (waitState.named?.squads.get(`${row.bundle >>> 0}:${row.typeIndex}`)?.members ?? [])
        .map((i) => [itemKey(row.bundle, i), `${row.bundle >>> 0}:${i}`]);
      if (count > 0) {
        waitState.gone.delete(key);
        // Placed anew: who left with the squad or was killed stands again.
        for (const [member] of members) {
          const m = waitState.goneMembers.get(member);
          if (m?.gone === "taken") m.gone = false;
        }
      } else if (runtime.context.state.squad(row).bodies > 0) {
        waitState.gone.add(key);
        // Its named members leave with it (named_members.mjs follow()).
        for (const [member, sidecarKey] of members) takeMember(waitState, member, sidecarKey);
      }
    }
    if (count > 0 && (!change?.carried || change.wave !== undefined)) {
      reports.delete(itemKey(row.bundle, row.typeIndex));
      assistReports?.delete(itemKey(row.bundle, row.typeIndex));
      waitState?.down.delete(itemKey(row.bundle, row.typeIndex));
      waitState?.zeros?.delete(itemKey(row.bundle, row.typeIndex));
      waitState?.up?.delete(itemKey(row.bundle, row.typeIndex));
      waitState?.memberDown?.delete(itemKey(row.bundle, row.typeIndex));
      waitState?.squadPlaced?.set(itemKey(row.bundle, row.typeIndex), runtime.now);
      waitState?.stateOnly?.delete(itemKey(row.bundle, row.typeIndex));
    }
    return bodies(row, count, change);
  };
  // The same for a named member: placed: false after he stood, or a kill of his own.
  const set = writer.set?.bind(writer);
  if (set && waitState?.goneMembers) writer.set = (row, change, label) => {
    if (change.kind === "actor" && comeAndGo()) noteMember(waitState, itemKey(row.bundle, row.typeIndex), `${row.bundle >>> 0}:${row.typeIndex}`, change.state);
    return set(row, change, label);
  };
}

// sidecarKey: the member as named_members.mjs keys it. gone: false, "removed" (his own placed: false) or "taken" (killed, or
// with his squad): an order still says placed: true of a taken one, so only a placement brings him back.
function memberOf({ goneMembers }, key) {
  const m = goneMembers.get(key) ?? { stood: false, epoch: 0, gone: false };
  goneMembers.set(key, m);
  return m;
}

// One held back before he ever stood is not gone: nobody took him away. (One named_members.mjs stands for the script never
// came through writer.set.)
function takeMember(state, key, sidecarKey, how = "taken") {
  const m = memberOf(state, key);
  if (m.gone === false && (m.stood || state.named?.members.get(sidecarKey)?.up)) m.gone = how;
  m.stood = false;
  // What the client last said of him is of one who is no more: it would hold his squad's count of 0 off (squadCount).
  if (m.gone !== false) state.named?.memberAlive.delete(sidecarKey);
}

function noteMember(state, key, sidecarKey, { placed, kill }) {
  const m = memberOf(state, key);
  if (placed === false) takeMember(state, key, sidecarKey, "removed");
  else if (kill?.epoch > m.epoch) {
    Object.assign(m, { gone: "taken", stood: false });
    state.named?.memberAlive.delete(sidecarKey);
  } else if (m.gone !== "taken") Object.assign(m, { gone: false, stood: true });
  // (a write without a kill says nothing of the last one)
  if (kill) m.epoch = kill.epoch;
}

// What the scripts read of a squad or a named member they took away themselves: gone, whatever the client last said.
function goneVerbs(bs) {
  const keyOf = (row) => bs.api.itemKey(row.bundle, row.typeIndex);
  // The squad's members by the content (named_members.mjs), which also knows the ones no script declares.
  const squadGone = (self) => {
    const state = waitStateByWriter.get(self.writer);
    if (!state?.gone || self.row === undefined) return false;
    const sq = state.named?.squads.get(`${self.row.bundle >>> 0}:${self.row.typeIndex}`);
    const members = (sq?.members ?? []).map((typeIndex) => bs.api.itemKey(self.row.bundle, typeIndex));
    if (state.gone.has(keyOf(self.row))) return true;
    // A squad of named members only, each of them taken away one by one.
    return !!sq && sq.cells > 0 && members.length >= sq.cells && members.every((m) => (state.goneMembers.get(m)?.gone ?? false) !== false);
  };
  // A member's own place() or respawn(): he stands again, and so does his squad. BullShcript's verb then runs.
  bs.nativeRegistry.rowVerb((self) => comeAndGo() && self.row?.typeId === self.types.Actor, (self, method) => {
    const state = method === "place" || method === "respawn" ? waitStateByWriter.get(self.writer) : undefined;
    if (!state?.gone) return undefined;
    memberOf(state, keyOf(self.row)).gone = false;
    const squad = state.named?.squadOf.get(`${self.row.bundle >>> 0}:${self.row.typeIndex}`);
    if (squad) state.gone.delete(bs.api.itemKey(self.row.bundle, Number(squad.split(":")[1])));
    return undefined;
  });
  bs.nativeRegistry.rowVerb((self) => comeAndGo() && self.row?.typeId === self.types.Actor, (self, method) => {
    if (method !== "is_alive" && method !== "alive_count") return undefined;
    const state = waitStateByWriter.get(self.writer);
    if (!state?.gone) return undefined;
    if ((state.goneMembers.get(keyOf(self.row))?.gone ?? false) === false) return undefined;
    return method === "is_alive" ? false : 0;
  });
  bs.nativeRegistry.rowVerb((self) => comeAndGo() && (self.children?.length > 0 || self.row?.typeId === self.types.Squad), (self, method) => {
    if (method !== "alive_count" && method !== "held_down" && method !== "count_at_firing_area") return undefined;
    const gone = self.children?.length > 0 ? self.children.every((c) => squadGone(c)) : squadGone(self);
    if (!gone) return undefined;
    return method === "held_down" ? true : 0;
  });
}

// A hard wipe puts a row back through the runtime's journal, which does not know the "device" kind: it would resend the old
// stamp (the client ignores a lower one) or drop the row, and leave the script's position. So each device row the journal hands
// the reset is given what to go back to: the position before the phase (at the host's start, for a restarted encounter's row;
// 0, the default, where none was sent) one stamp past the newest. What the reset then sends, the script's state takes.
export function bindDeviceReset(runtime) {
  const { context, journal } = runtime;
  const rows = journal.rows.bind(journal);
  journal.rows = (also) =>
    rows(also).map((row) => {
      if (row.kind !== "device" || row.current === row.origin) return row;
      const revision = Math.max(row.before?.state.revision ?? 0, row.current.state.revision) + 1;
      const back = (was) => ({ item: row.item, kind: "device", state: { position: was?.state.position ?? 0, revision } });
      return { ...row, before: back(row.before), origin: back(row.origin) };
    });
  const restored = journal.noteRestored.bind(journal);
  journal.noteRestored = (change) => {
    if (change.kind === "device") {
      const { bundle, typeId, typeIndex } = change.item;
      const state = context.objectStates.get(`${bundle}:${typeId}:${typeIndex}`);
      state.devicePosition = change.state.position;
      state.deviceRevision = change.state.revision;
    }
    return restored(change);
  };
}

// The recorded sequences' cues (tools/strike-gen/sequences.mjs). A cue's call is made once a run, and the journal is told of it
// as already sent: a hard wipe does not count the cue's script among those that wrote (no encounter is built again because of
// one), and the line is not made again. A looping piece whose stop has run is not started: the two hang on different events,
// and it would never end. A cue's thread is not paused with its bundle, so an event is followed when it happens.
const CUE_THREAD = /(^|\.)seq_cue_\d+$/;
const cuesByWriter = new WeakMap();

export function bindCues(runtime) {
  const { journal, writer } = runtime;
  const cues = {
    done: new Set(),
    quietly(call) {
      const note = journal.note;
      journal.note = (change) => journal.noteRestored(change);
      try {
        call();
      } finally {
        journal.note = note;
      }
    },
  };
  cuesByWriter.set(writer, cues);
  const start = runtime.start.bind(runtime);
  runtime.start = (...args) => {
    const out = start(...args);
    const runnable = runtime.scheduler.isRunnable;
    runtime.scheduler.isRunnable = (thread) => CUE_THREAD.test(thread.name) || !runnable || runnable(thread);
    return out;
  };
}

// The verbs, with what they answer and what is known. From the coverage
// report (tools/coverage.mjs): each was called by a 56578 activity and
// answered by nobody.
export const STUB_VERBS = Object.freeze({
  // Utility archetypes call it on their trigger volume at load time.
  // Command; no 56578 effect known (the name suggests it drops the volume's
  // slice-set assignment).
  import_only_clear_slice_set_assignment: {
    answer: true,
    why: "load-time wiring, effect unknown",
  },
});

// Per verb table (one per BullShcript checkout): the names registered and
// where their calls are logged. The table is a module singleton, so this is
// too; the latest session's log receives the calls.
const installs = new Map();

// Content's device row, type 22 (#945); the stand-in bundles bind `device` to the Object row instead.
const DEVICE_ROW_TYPE = 22;

// Register queries and stubs once per verb table. Return only the stub names
// for diagnostics. A verb the table already has is left to it.
export function installNatives56578(bs, log) {
  let entry = installs.get(bs.nativeRegistry);
  if (!entry) {
    entry = { log, names: new Set() };
    installs.set(bs.nativeRegistry, entry);
    for (const verb of SQUAD_QUERIES) {
      if (bs.nativeRegistry.lookup(verb)) continue;
      bs.nativeRegistry.verb(verb, (self) => {
        if (self.row?.typeId !== self.types.Squad) return false;
        const key = bs.api.itemKey(self.row.bundle, self.row.typeIndex);
        const history = reportsByWriter.get(self.writer)?.get(key);
        // A real client report wins; the lab assist answers only where there is none.
        const synthetic = history === undefined && assistByWriter.get(self.writer)?.has(key) === true;
        const answer = synthetic || (verb === "has_report" ? history !== undefined : history === true);
        self.writer.notePoll(`${key}:${verb}`, `squad ${key}:${verb}() -> ${answer}${synthetic ? " (assist)" : ""}`);
        return answer;
      });
    }
    // <squad>.count_lost(): of a public event's squad, how many are gone since it was placed (PROTOCOL.md squad_lost).
    bs.nativeRegistry.rowVerb((self) => self.row?.typeId === self.types.Squad, (self, method) => {
      if (method !== "count_lost") return undefined;
      return waitStateByWriter.get(self.writer)?.lost?.get(bs.api.itemKey(self.row.bundle, self.row.typeIndex))?.count ?? 0;
    });
    // <squad>.place(n) of a public area: n bodies, where BullShcript has as many as the content's roster (no number of bodies is in it).
    bs.nativeRegistry.rowVerb(
      (self) => self.row?.typeId === self.types.Squad && waitStateByWriter.get(self.writer)?.publicArea,
      (self, method, args) => {
        if (method !== "place" || !(Number(args[0]) > 0)) return undefined;
        const state = waitStateByWriter.get(self.writer);
        state.asks = Number(args[0]);
        try {
          return bs.nativeRegistry.lookup("place")(self, []);
        } finally {
          state.asks = 0;
        }
      },
    );
    // <player_objective>.is_due(), or a squad's of an event that has no objective: the host wants this public event to begin (public_event);
    // true once for each time it says so.
    bs.nativeRegistry.rowVerb((self) => [self.types.PlayerObjective, self.types.Squad].includes(self.row?.typeId), (self, method) => {
      if (method !== "is_due") return undefined;
      const calls = waitStateByWriter.get(self.writer)?.calls;
      const due = calls?.due != null && String(self.row.name).startsWith(`${calls.due}.`);
      if (due) calls.due = null;
      return due;
    });
    // <player_objective>.count_incident(name): how often the game has said that incident while an event of the area was on (event_incident).
    bs.nativeRegistry.rowVerb((self) => self.row?.typeId === self.types.PlayerObjective, (self, method, args) => {
      if (method !== "count_incident") return undefined;
      const said = waitStateByWriter.get(self.writer)?.said;
      return said?.get(`${bs.api.itemKey(self.row.bundle, self.row.typeIndex)}:${bs.api.fnv1(String(args[0])) >>> 0}`) ?? 0;
    });
    // A public event's marker can hang on an enemy of it: BullShcript has a place for a nav point, a squad or an object only, but
    // the client finds where one stands by its reference (56578 0x109880). Setting the tier it has sends the objective again.
    bs.nativeRegistry.rowVerb(
      (self) => self.row?.typeId === self.types.PlayerObjective && waitStateByWriter.get(self.writer)?.publicArea,
      (self, method, args) => {
        const on = method === "nav_point_activate" ? bs.boundObjectOf(args[0])?.row : undefined;
        if (on?.typeId !== self.types.Actor) return undefined;
        self.objective.navPoint = { ref: { bundle: on.bundle, typeId: on.typeId, typeIndex: on.typeIndex } };
        return bs.nativeRegistry.lookup("set_public_event_tier")(self, [self.objective.tier ?? 0], "set_public_event_tier");
      }
    );
    // #945 (D1_AH_SCRIPTS_DEVICE_ROWS): BullShcript writes a device command only to an Object row. On a device row the position
    // goes out as that row's own change, its stamp one up per command; snap_device_position() is there at once, without moving
    // to it. Off, or on any other row, the shared verb answers.
    bs.nativeRegistry.rowVerb(
      (self) => self.row?.typeId === DEVICE_ROW_TYPE && process.env.D1_AH_SCRIPTS_DEVICE_ROWS === "1",
      (self, method, args) => {
        if (method !== "set_device_position" && method !== "snap_device_position") return undefined;
        const { bundle, typeId, typeIndex } = self.row;
        // Creates the row's shared state if this is its first use.
        bs.nativeRegistry.lookup("get_device_position")(self, [], "get_device_position");
        const state = self.context.objectStates.get(`${bundle}:${typeId}:${typeIndex}`);
        state.devicePosition = Number(args[0]) || 0;
        // shortcut: ignores a client-reported stamp; take the newer of the two once the host sends a device sense.
        state.deviceRevision += 1;
        const { devicePosition: position, deviceRevision: revision } = state;
        const change = method === "snap_device_position" ? { position, revision, snap: true } : { position, revision };
        self.writer.set(self.row, { kind: "device", state: change }, `device position ${position} stamp ${revision}`);
        return true;
      }
    );
    for (const [verb, plain] of [["cue_start", "start"], ["cue_stop", "stop"], ["cue_mask", "set_switch_mask"]]) {
      if (bs.nativeRegistry.lookup(verb)) continue;
      bs.nativeRegistry.verb(verb, (self, args) => {
        const cues = cuesByWriter.get(self.writer);
        if (!cues || !self.row) return true;
        const row = `${self.row.bundle}:${self.row.typeIndex}`;
        const once = `${row}:${verb}:${args[0] ?? ""}`;
        if (cues.done.has(once)) return true;
        cues.done.add(once);
        if (plain === "start" && cues.done.has(`${row}:cue_stop:`) && self.rows.sequenceDuration?.(self.row) === 0) return true;
        cues.quietly(() => bs.nativeRegistry.lookup(plain)(self, args, plain));
        return true;
      });
    }
    // is_over() of the lifetime: a script called end_game(), so the activity shows its results (state 5) or has ended.
    if (!bs.nativeRegistry.lookup("is_over")) {
      bs.nativeRegistry.verb("is_over", (self) => self.row?.typeId === self.types.Lifetime && self.lifetime.state >= 5);
    }
    // #1290 Queen's Ransom can capture the captain while his squad still stands.
    if (!bs.nativeRegistry.lookup("capture_enabled")) {
      bs.nativeRegistry.verb("capture_enabled", () => process.env.D1_SCRIPTS_SKOLAS_CAPTURE === "1");
    }
    // was_away(): more than AWAY_SECONDS passed since this script last asked about this squad. Only the threads of bundles in a slice set
    // some present player is in run (active_bundles), so a pause means nobody was in the squad's area.
    if (!bs.nativeRegistry.lookup("was_away")) {
      bs.nativeRegistry.verb("was_away", (self) => {
        const state = waitStateByWriter.get(self.writer);
        if (!state || self.row?.typeId !== self.types.Squad) return false;
        const key = bs.api.itemKey(self.row.bundle, self.row.typeIndex);
        if (!lookedByWriter.has(self.writer)) lookedByWriter.set(self.writer, new Map());
        const looked = lookedByWriter.get(self.writer);
        const last = looked.get(key);
        looked.set(key, state.now());
        return last !== undefined && state.now() - last > AWAY_SECONDS;
      });
    }
    // held_down(seconds): the client reported the squad alive and then reported its count at 0, and that has held for `seconds`
    // (a count above 0 since then ends it; a new placement of the squad drops it). The host measures it from the client's own reports.
    if (!bs.nativeRegistry.lookup("held_down")) {
      bs.nativeRegistry.verb("held_down", (self, args) => {
        if (self.row?.typeId !== self.types.Squad) return false;
        const key = bs.api.itemKey(self.row.bundle, self.row.typeIndex);
        const state = waitStateByWriter.get(self.writer);
        const at = state?.down.get(key);
        const need = Number(Array.isArray(args) ? args[0] : args) || 0;
        const answer = at !== undefined && state.now() - at >= need;
        self.writer.notePoll(`${key}:held_down`, `squad ${key}:held_down(${need}) -> ${answer}`);
        return answer;
      });
    }
    // alive_count() of a squad the client reported alive and then at 0 for 3 s is 0 (D1_AH_SCRIPTS_SQUAD_COUNTS=1, where a named member
    // still reported alive keeps the count up: named_members.mjs). Without this a count of 0 with no tally reads as the placed body, and a
    // direct read such as a warp gate's destroyed() never passes (act_mars_m06_subway, a tester's run on b93c131).
    // Ahead of the client's counts below: the first answer holds.
    goneVerbs(bs);
    bs.nativeRegistry.rowVerb((self) => process.env.D1_AH_SCRIPTS_SQUAD_COUNTS === "1" && self.row?.typeId === self.types.Squad, (self, method) => {
      if (method !== "alive_count") return undefined;
      const state = waitStateByWriter.get(self.writer);
      const key = bs.api.itemKey(self.row.bundle, self.row.typeIndex);
      // A squad at 0 in which a named member died by the client's own word, and none is said to be alive, is at 0 at once.
      const mine = [...(state?.members ?? [])].filter(([, said]) => said.squad === key);
      if (mine.some(([member]) => memberDied(state, member, key)) && !mine.some(([, said]) => said.alive)) return 0;
      const at = state?.down.get(key);
      return at !== undefined && state.now() - at >= 3 ? 0 : undefined;
    });
    // is_alive() / alive_count() of a named member (D1_AH_SCRIPTS_SQUAD_COUNTS=1): false / 0 once the client has reported his
    // squad above 0 since his latest placement and then at 0 for MEMBER_GONE_SECONDS in an active area, unless it last said that
    // he himself is alive. A member of a squad with unnamed cells too has no row of his own go out, so the client never says that
    // he died, and BullShcript then has him standing for ever (the refinery's captain, strike_starfish phase02, 24 Dec).
    bs.nativeRegistry.rowVerb((self) => process.env.D1_AH_SCRIPTS_SQUAD_COUNTS === "1" && self.row?.typeId === self.types.Actor, (self, method) => {
      const state = waitStateByWriter.get(self.writer);
      if (!state?.members) return undefined;
      const member = bs.api.itemKey(self.row.bundle, self.row.typeIndex);
      const squad = self.rows.owningSquad(self.row);
      const key = squad && bs.api.itemKey(squad.bundle, squad.typeIndex);
      // The script places him: what was known of the one before goes, and BullShcript's own verb then runs.
      // A place() of a member who stands places nobody new, and must not put the counts so far before his placement.
      const stands = () => state.members.get(member)?.alive ?? state.lastCounts.get(key) > 0;
      if (method === "respawn" || (method === "place" && !stands())) state.members.set(member, { placed: state.now() });
      if ((method !== "is_alive" && method !== "alive_count") || !squad) return undefined;
      const [up, down, said] = [state.up.get(key), state.memberDown.get(key), state.members.get(member)];
      if (memberDied(state, member, key)) return method === "is_alive" ? false : 0;
      if (said?.alive || up === undefined || up < (said?.placed ?? 0)) return undefined;
      if (down?.at === undefined || state.now() - down.at < MEMBER_GONE_SECONDS) return undefined;
      self.writer.notePoll(`${key}:member_gone`, `squad ${key}: named member gone with it`);
      return method === "is_alive" ? false : 0;
    });
    // reports_flowing(): some squad of this world has been reported alive by the client (a hard wipe starts the world again). Proof that
    // the client's squad reports reach the host: a squad nobody ever reports is not then the same as a squad that is simply not reported.
    if (!bs.nativeRegistry.lookup("reports_flowing")) {
      bs.nativeRegistry.verb("reports_flowing", (self) => {
        if (self.row?.typeId !== self.types.Squad) return false;
        return waitStateByWriter.get(self.writer)?.flow.on === true;
      });
    }
    // set_spawn_squad(other): the squad comes to life at the other squad's spawn places (row_encoders.rs, squad state +0x50). Our name.
    // Quest and Taken fights keep them apart: squads with members and no place, and memberless "spawner" squads that are only a place.
    // Said before place(); it stays until another is named.
    if (!bs.nativeRegistry.lookup("set_spawn_squad")) {
      bs.nativeRegistry.verb("set_spawn_squad", (self, args) => {
        const other = bs.boundObjectOf(args[0])?.row;
        if (self.row?.typeId !== self.types.Squad || other?.typeId !== self.types.Squad) {
          self.writer.note(`${self.path}:set_spawn_squad() wants a squad`);
          return false;
        }
        waitStateByWriter.get(self.writer)?.spawnFrom?.set(bs.api.itemKey(self.row.bundle, self.row.typeIndex),
          { bundle: other.bundle, typeId: other.typeId, typeIndex: other.typeIndex });
        return true;
      });
    }
    // was_entered(): a player monitor the client has reported anyone in since the mission started (a hard wipe forgets it).
    // test_any_inside() is who is in it now, so a wait armed after the party ran through would never end.
    if (!bs.nativeRegistry.lookup("was_entered")) {
      bs.nativeRegistry.verb("was_entered", (self) => {
        if (self.row?.typeId !== self.types.PlayerMonitor) return false;
        const key = bs.api.itemKey(self.row.bundle, self.row.typeIndex);
        const answer = waitStateByWriter.get(self.writer)?.entered.has(key) === true;
        self.writer.notePoll(`${key}:was_entered`, `monitor ${key}:was_entered() -> ${answer}`);
        return answer;
      });
    }
    // area_entered(): the client has been in a slice set that loads this row's bundle (the host's active_bundles): proof the party reached
    // that area, whatever spot on the way it passed by. False until a host says which bundles are active.
    if (!bs.nativeRegistry.lookup("area_entered")) {
      bs.nativeRegistry.verb("area_entered", (self) => {
        if (!self.row) return false;
        const answer = waitStateByWriter.get(self.writer)?.areas?.has(self.row.bundle >>> 0) === true;
        self.writer.notePoll(`${self.row.bundle}:area_entered`, `bundle ${self.row.bundle}:area_entered() -> ${answer}`);
        return answer;
      });
    }
    // area_passed(): every player is now in or beyond the slice sets that load this row's bundle (active_bundles' `passed`, which
    // shrinks when somebody goes back): nobody is left behind it.
    if (!bs.nativeRegistry.lookup("area_passed")) {
      bs.nativeRegistry.verb("area_passed", (self) => {
        if (!self.row) return false;
        const answer = waitStateByWriter.get(self.writer)?.passed?.has(self.row.bundle >>> 0) === true;
        self.writer.notePoll(`${self.row.bundle}:area_passed`, `bundle ${self.row.bundle}:area_passed() -> ${answer}`);
        return answer;
      });
    }
    for (const [verb, { answer, why }] of Object.entries(STUB_VERBS)) {
      if (bs.nativeRegistry.lookup(verb)) {
        continue;
      }
      bs.nativeRegistry.verb(verb, (self, _args, method) => {
        entry.log(`stub56578 ${self.path}:${method} -> ${String(answer)} (${why})`);
        return answer;
      });
      entry.names.add(verb);
    }
  }
  entry.log = log;
  return entry.names;
}

// Row types whose verbs BullShcript answers per row type (rowVerb), which
// the verb table cannot list: a static check skips them.
const ROW_VERB_TYPES = new Set(["lifetime", "loot", "passenger", "scoreboard"]);
// The orders a command_script block takes, as BullShcript's command_script.ts
// builds them (names only).
const COMMAND_SCRIPT_ORDERS = new Set([
  "ability", "clear", "face", "follow_path", "move_to", "point_targeted_ability",
  "scripted_sequence", "set_channel_scalar", "set_flag", "sleep", "snap_to",
  "terminate_delay", "terminate_immediate",
]);
const COMMAND_SCRIPT_TYPES = new Set(["c_command_script", "command_script"]);
// The verbs BullShcript's encounter manager object answers in its own
// dispatcher (scheduling_threads.ts encounterManager), which the verb table
// does not list either. The ambient bundles that content loads call them.
const MANAGER_VERBS = new Set([
  "add_ambient_encounter", "add_exclusion", "add_unmanaged_encounter", "suppress_encounter",
]);
const MANAGER_TYPES = new Set(["encounter_manager"]);
const ARRAY_OF = /^(?:static|dynamic)_array<\s*([A-Za-z_]\w*)/;

// Every verb a set of scripts calls on a native-typed member (self.<field>:
// verb()) that BullShcript's verb table does not have: what a run could hit
// that nothing answers. `nativeTypes` is the set of native spellings.
// Returns [{method, type, calls, files}], by method.
export function staticMissingNatives(bs, scripts, paths) {
  const shape = bs.shape;
  const nativeTypes = new Set(bs.api.NATIVE_TYPES.map((t) => t.spelling));
  // A verb some script defines (a def or thread) is the script's, reached
  // through a handle: encounter_handle.boss_is_dead() and the like.
  const scriptDefined = new Set();
  for (const decl of scripts.compiled.decls) {
    for (const m of decl.schema?.members ?? []) {
      if (m.kind === "method" || m.kind === "thread") scriptDefined.add(m.name);
    }
  }
  const found = new Map();
  for (const path of paths) {
    for (const decl of scripts.declsByPath.get(path) ?? []) {
      if (!decl.chunk) continue;
      const types = new Map(
        (decl.schema?.members ?? []).map((m) => [m.name, ARRAY_OF.exec(m.type)?.[1] ?? m.type])
      );
      const chunk = bs.api.readBytecode(decl.chunk, path);
      for (const [field, methods] of shape.fieldMethodCalls(chunk)) {
        const type = types.get(field);
        if (!type || !nativeTypes.has(type) || type === "thread" || ROW_VERB_TYPES.has(type)) {
          continue;
        }
        for (const method of methods) {
          if (MANAGER_TYPES.has(type) && MANAGER_VERBS.has(method)) continue;
          if (COMMAND_SCRIPT_TYPES.has(type) ? COMMAND_SCRIPT_ORDERS.has(method) : scriptDefined.has(method)) {
            continue;
          }
          const stubbed = installs.get(bs.nativeRegistry)?.names.has(method) === true;
          if (bs.nativeRegistry.lookup(method) && !stubbed) continue;
          const entry = found.get(method) ?? { files: new Set(), method, stubbed, types: new Set() };
          entry.files.add(path);
          entry.types.add(type);
          found.set(method, entry);
        }
      }
    }
  }
  return [...found.values()]
    .map((e) => ({ files: e.files.size, method: e.method, stubbed: e.stubbed, types: [...e.types].sort() }))
    .sort((a, b) => a.method.localeCompare(b.method));
}

// Every name BullShcript's host answers somewhere, read off its built
// output: verb registrations and the string cases its dispatchers switch on
// (library methods, thread verbs, command-script orders, row verbs), plus
// its builtins and native base members. Generous on purpose: a name counts
// as answered if any receiver answers it.
let answeredCache;
export function answeredNames(bs) {
  if (answeredCache?.dir === bs.dir) return answeredCache.names;
  const names = new Set(SQUAD_QUERIES);
  const walk = (dir) => {
    for (const entry of readdirSync(dir, { withFileTypes: true })) {
      const path = join(dir, entry.name);
      if (entry.isDirectory()) {
        walk(path);
      } else if (path.endsWith(".js")) {
        const text = readFileSync(path, "utf8");
        for (const m of text.matchAll(/(?:case |=== |verb\(|\[)\s*"([a-z_][a-z0-9_]*)"/g)) {
          names.add(m[1]);
        }
        for (const m of text.matchAll(/verb\(\s*\[([^\]]*)\]/g)) {
          for (const n of m[1].matchAll(/"([a-z_][a-z0-9_]*)"/g)) names.add(n[1]);
        }
      }
    }
  };
  walk(join(bs.dir, "dist/host"));
  walk(join(bs.dir, "dist/hks/env"));
  const api = bs.api;
  for (const n of [...api.BUILTINS, ...api.NATIVE_BASE_METHODS, ...api.NATIVE_DELEGATES]) {
    names.add(n);
  }
  for (const base of api.NATIVE_BASES) for (const n of base.members) names.add(n);
  answeredCache = { dir: bs.dir, names };
  return names;
}

// Method-call names (`.name(`) in a set of script files that no script
// defines and BullShcript answers nowhere, with how many files call each.
// Reads the sources locally; only names leave.
export function unansweredByName(bs, scripts, paths) {
  const answered = answeredNames(bs);
  const defined = new Set();
  for (const decl of scripts.compiled.decls) {
    defined.add(decl.name);
    for (const m of decl.schema?.members ?? []) defined.add(m.name);
  }
  const found = new Map();
  for (const path of paths) {
    const text = scripts.byPath.get(path)?.text ?? "";
    for (const m of text.replace(/#.*$/gm, "").matchAll(/\.([a-z_][a-z0-9_]*)\s*\(/g)) {
      const name = m[1];
      if (answered.has(name) || defined.has(name)) continue;
      const entry = found.get(name) ?? { calls: 0, files: new Set() };
      entry.calls += 1;
      entry.files.add(path);
      found.set(name, entry);
    }
  }
  return [...found].map(([method, e]) => ({ calls: e.calls, files: e.files.size, method }));
}

// A runtime log line saying nothing answered a native, as BullShcript writes
// them: `<path>:<verb>(<args>) (unbound…)` or `(unknown, false)`.
const UNANSWERED =
  /^lua (.*?):([A-Za-z_]\w*)\((.*)\) \((unbound[^,)]*|unknown)(?:, [^)]*)?\)$/;

export function missingNativeOf(line) {
  const match = UNANSWERED.exec(line);
  if (!match) {
    return;
  }
  return { method: match[2], on: match[1], why: match[4] };
}

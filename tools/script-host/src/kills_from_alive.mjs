// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// OPT-IN (D1_SCRIPTS_KILLS_FROM_ALIVE=1): kills derived from the client's enemy-status reports.
//
// The activity host sends `squad_alive` (udt 6 live counts) but never the `squad_kill` / `kill` messages BullShcript's kill
// listeners count. With the knob on, a `squad_alive` whose count is lower than the last count for that squad is read as that many
// members lost, and each lost member is credited the way the two messages would have been. This is a DERIVATION, not the client's own
// kill report: it cannot tell who killed a member, and it can be wrong when a member leaves the count without being killed (a squad
// the script removes, a member that despawns, a report that skips a placement). What it never credits:
//   - the first report for a squad (there is nothing to compare with);
//   - a count going up or staying the same;
//   - a squad the script placed again (the count restarts: the next report is a first report);
//   - a squad the script killed with squad.kill() (the drop that follows is the script's own, not a player's), until it is placed again;
//   - anything after the rows were cleared (a hard wipe or a phase reset): every squad starts over.
// A drop of several members in one report credits each of them.
//
// A squad row whose import identifier several rows share cannot be named by `reportSquadKill(ident)` alone: BullShcript credits that
// to a row only with a position or when one row is left standing, and the incident has no position. The drop itself is per row, so
// with `sharedBy` and `creditRow` given (the session does) the kill is credited to the row that lost the member (creditRowKill below).

export class KillsFromAlive {
  // options: { identOf(key) -> import identifier or undefined, squadKill(ident), kill(details), log(text),
  //   sharedBy(ident) -> how many squad rows carry the identifier (optional), creditRow(key, ident) (optional) }
  // With both of the last two given, a drop on a row whose identifier 2 or more rows carry is credited to that row (creditRow) instead of
  // squadKill(ident); without them, or for a unique or missing identifier, nothing differs.
  // gate (optional): seconds {before, after}. When set, a drop is credited only for as many members as kill incidents ("kill" 1825)
  // arrived within `before` s before it, or arrive within `after` s after it (the client's count and its kill incident are not
  // in one frame: in the 14 Dec run the incident came 0.05-0.34 s before the count in 16 of 20 drops and 0.05-0.41 s after in 4).
  // A drop no kill incident goes with (a squad unloaded with its slice set, a boss that blinks away) is never credited.
  constructor({ identOf, squadKill, kill, log, gate, sharedBy, creditRow }) {
    this.sharedBy = sharedBy;
    this.creditRow = creditRow;
    this.gate = gate;
    this.tokens = []; // seconds of kill incidents not yet matched to a drop
    this.owed = []; // { key, ident, n, at } drops waiting for a kill incident
    this.identOf = identOf;
    this.squadKill = squadKill;
    this.kill = kill;
    this.log = log ?? (() => undefined);
    this.squads = new Map(); // key -> { last, placedAt, killed, muted }
  }

  state(key) {
    let s = this.squads.get(key);
    if (!s) {
      s = { killed: undefined, last: undefined, muted: false, placedAt: undefined };
      this.squads.set(key, s);
    }
    return s;
  }

  // Both queues use the same session clock. An event on either side advances
  // both windows, including alive reports which do not change the count.
  pruneGate(now) {
    this.tokens = this.tokens.filter((t) => now - t <= this.gate.before);
    this.owed = this.owed.filter((o) => now - o.at <= this.gate.after);
  }

  // A kill incident (the client reported a kill). `now` is seconds on the session clock.
  onKillIncident(now) {
    if (!this.gate) return 0;
    this.pruneGate(now);
    const o = this.owed[0];
    if (!o) {
      this.tokens.push(now);
      return 0;
    }
    o.n -= 1;
    if (o.n === 0) this.owed.shift();
    this.credit(o.key, o.ident, 1, "kill incident after the drop", o.from, o.to);
    return 1;
  }

  // The number of rows sharing `ident` when this drop is to be credited to its own row, else 0.
  sharedRows(ident) {
    if (ident === undefined || !this.sharedBy || !this.creditRow) return 0;
    const n = this.sharedBy(ident);
    return n >= 2 ? n : 0;
  }

  // from/to: the counts of the drop (only the shared-row log line names them).
  credit(key, ident, n, why, from, to) {
    const shared = this.sharedRows(ident);
    for (let i = 0; i < n; i += 1) {
      if (shared) this.creditRow(key, ident);
      else if (ident !== undefined) this.squadKill(ident);
      this.kill(minimalKillDetails());
    }
    if (shared) {
      this.log(
        `kills-from-alive: ${key} -${n} (${from} -> ${to}) credited to the row (ident 0x${ident.toString(16)} shared by ${shared} rows)`
      );
      return;
    }
    this.log(`kills-from-alive: ${key} -${n} credited (${why})`);
  }

  // A squad_alive report. Returns how many members it credited. `now` (seconds) is needed only with the gate.
  onAlive(key, count, now = 0) {
    if (this.gate) this.pruneGate(now);
    const s = this.state(key);
    const previous = s.last;
    s.last = count;
    if (previous === undefined || !(count < previous)) return 0;
    if (s.muted) {
      this.log(`kills-from-alive: ${key} -${previous - count} not credited (the script removed this squad)`);
      return 0;
    }
    const lost = previous - count;
    const ident = this.identOf(key);
    if (this.gate) {
      const n = Math.min(lost, this.tokens.length);
      this.tokens.splice(0, n);
      if (n > 0) this.credit(key, ident, n, "kill incident before the drop", previous, count);
      if (lost > n) this.owed.push({ at: now, from: previous, ident, key, n: lost - n, to: count });
      return n;
    }
    const shared = this.sharedRows(ident);
    for (let i = 0; i < lost; i += 1) {
      if (shared) this.creditRow(key, ident);
      else if (ident !== undefined) this.squadKill(ident);
      this.kill(minimalKillDetails());
    }
    if (shared) {
      this.log(
        `kills-from-alive: ${key} -${lost} (${previous} -> ${count}) credited to the row (ident 0x${ident.toString(16)} shared by ${shared} rows)`
      );
      return lost;
    }
    this.log(
      `kills-from-alive: ${key} -${lost} (${previous} -> ${count}) credited` +
        (ident === undefined ? " as kill (the squad row has no import identifier)" : ` as squad_kill 0x${ident.toString(16)} + kill`)
    );
    return lost;
  }

  // A row change the script made (from the runtime). Only squad rows matter: a new placedAt restarts the count, a new killed
  // value is the script removing the squad.
  onChange(change, squadTypeId) {
    if (change.kind !== "squad" || (change.item?.typeId !== undefined && change.item.typeId !== squadTypeId)) return;
    const key = keyOf(change.item);
    const s = this.state(key);
    const state = change.state ?? {};
    if (state.placedAt !== undefined && state.placedAt !== s.placedAt) {
      s.placedAt = state.placedAt;
      s.last = undefined;
      s.muted = false;
      s.killed = state.killed;
      this.owed = this.owed.filter((o) => o.key !== key);
    }
    if (state.killed !== undefined && state.killed !== s.killed) {
      s.killed = state.killed;
      s.muted = true;
      s.last = undefined;
      this.owed = this.owed.filter((o) => o.key !== key);
    }
  }

  // The runtime cleared rows (a hard wipe or a phase reset): the squads start over.
  onCleared(items) {
    for (const item of items ?? []) this.squads.delete(keyOf(item));
    this.owed = [];
  }

  reset() {
    this.squads.clear();
    this.tokens = [];
    this.owed = [];
  }
}

// Credits one kill to one squad row of a shared import identifier. BullShcript has no public entry for it: its own route,
// reportSquadKill(ident, at?) -> creditSharedKill(ident, at) (encounter_host.ts), picks the row by position or "only one standing" and
// otherwise leaves the kill owed. What creditSharedKill does once it has picked a row is `world.record(key).creditedKills += 1`, which is
// what alive_count()/kills read for a row of a shared identifier (squadIncidentDeaths, squadDeathsOf); reportSquadKill first adds one to
// `world.identKills` for the identifier (the count for scopes). This does both for the row we know, so it reads and writes those two
// internals. They are checked here and an unexpected shape throws, so an upstream change fails the first kill, not silently
// (and test/kills_from_alive_shared.test.mjs checks the shape against the real BullShcript).
// `key` is this file's keyOf form; BullShcript's itemKey writes the bundle in hex.
export function creditRowKill(runtime, key, ident) {
  const world = runtime?.world;
  if (typeof world?.record !== "function" || !(world.identKills instanceof Map)) {
    throw new Error("BullShcript changed: world.record()/world.identKills are gone (kills_from_alive.creditRowKill)");
  }
  const [bundle, typeIndex] = key.split(":");
  const record = world.record(`${Number(bundle).toString(16)}:${typeIndex}`);
  if (typeof record !== "object" || record === null) throw new Error("BullShcript changed: world.record() no longer returns a record");
  record.creditedKills = (record.creditedKills ?? 0) + 1;
  world.identKills.set(ident, (world.identKills.get(ident) ?? 0) + 1);
}

export const keyOf = (item) => `${Number(item.bundle) >>> 0}:${Number(item.typeIndex)}`;

// What the kill listeners of BullShcript need from a kill that nothing but a count tells us: no killer, no victim, no assists, and no
// incident names, bubble, dead combatant or object identifiers. Unscoped listeners with no such filter (any kill by any player
// audience) and squad-scoped listeners (capped by the number of kill incidents) count it; a listener filtered on a killer, a victim,
// a bubble or a combatant name does not.
export const minimalKillDetails = () => ({ assists: [], killer: {}, victim: {} });

// D1_SCRIPTS_KILLS_FROM_ALIVE=1 turns the derivation on; anything else (unset, empty, 0) leaves it off.
export const killsFromAliveEnv = (env = process.env) => (env.D1_SCRIPTS_KILLS_FROM_ALIVE ?? "").trim() === "1";

// With the knob above on, the gate is on too (credit a drop only when a kill incident goes with it); D1_SCRIPTS_KILLS_FROM_ALIVE_GATE=0
// turns the gate off. Unset or anything else leaves it on, so the two cannot be half-set by mistake.
export const killsGateEnv = (env = process.env) => (env.D1_SCRIPTS_KILLS_FROM_ALIVE_GATE ?? "").trim() !== "0";
export const KILLS_GATE = { after: 1.0, before: 3.0 }; // seconds; the 14 Dec run: incident 0.41 s after .. 2.3 s before the count

// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What the client reports of a row beyond what BullShcript keeps, and the
// verbs that read it (PROTOCOL.md: squad_at_area, squad_engaged, hop_on,
// object_held, monitor_all). The activity host sends these only behind its own knobs
// (D1_AH_SCRIPTS_SQUAD_GENERATION, D1_AH_SCRIPTS_HOP_ONS,
// D1_AH_SCRIPTS_OBJECT_STATES), and starts the sidecar of an activity that is not in
// D1_AH_SCRIPTS_ROWS_ACTIVITIES with all of them empty. With none of them (rowsOn)
// a session keeps nothing of this file: no verb of it is installed, and every row and
// every verb is BullShcript's as before.
//
//   <squad>.count_at_firing_area()  how many stand at the firing area of the squad's task
//   <squad>.is_engaged()            a member has seen somebody
//   <hop_on>.is_active()            the effect is on something
//   <object>.is_held()              somebody carries it
//   <player_monitor>.test_all_inside()   every player stands in its volume
//
// A named member that stood and then reported no unit is dead, and so is a squad of nothing but such members
// (<squad_member>.is_alive(), <squad>.alive_count()). BullShcript asks the kill incidents first when a squad's row carries
// an identifier, and several rows can share one (the twelve patrols of one encounter): a kill that is credited to none
// of them left the dead member standing for the scripts.
//
// And two targets the client knows (56578 types 0x80800E32 and 0x808008F2) that BullShcript has no verb for:
//
//   <hop_on>.set_all_players()      the hop-on goes on every player, once, with no filter (clear_filter() ends it)
//   <hop_on>.keep_all_players()     the same, and it is put back on whoever has it not (a zone's effect)
//   <object_filter>.add_all_players()
//
// And the hop-on's own bool (0x8080065C +0): set, the client puts the effect on what the filter names once, when the
// row changes, and leaves it off once something takes it off (a boss's shield that can be broken); clear, as
// set_filter() leaves it, it puts it back on every few updates.
//
//   <hop_on>.set_filter_once(filter)
//
// Three rows carry a field BullShcript's state leaves out: a trigger group its bound volume (0x8080040E +0: with none
// the group switches nothing), and a performance a second name beside its cue (0x80800538 +4, a boss's state machine
// runs its cue over another performance). stop_performance() ends one.
//
//   <performance>.start_performance(name, over)
//   <performance>.stop_performance()
//
// An object somebody can pick up and carry says so itself, with an empty command beside its others (0x8080063A); BullShcript
// has no verb for it. Before the object is made:
//
//   <object>.make_carryable()
//
// And a device that is at its position at once instead of moving there: the second value of the position's channel
// (0x8080279A), which set_device_position() leaves clear.
//
//   <object>.snap_device_position(position)
//
// Where the party comes back after a wipe, by the name the game's own spawn points have:
//
//   <lifetime>.set_respawn_point(slice_set, name)     <lifetime>.clear_respawn_point()

// A squad's value carries up to six temperaments in build 56578 (0x8080071E: the count at +0x10, u32s up to +0x2C).
// BullShcript stops at the four of its own build; the fifth and the sixth are added here.
const TEMPERAMENTS_56578 = 6;
const TEMPERAMENTS_BULLSHCRIPT = 4;

// A squad's bodies over its cells, as the content has them (largest remainder, the earlier cell on a tie). BullShcript
// does this for a squad whose script names the counts (@member_counts) and gives the sum alone for every other one; a sum
// alone goes out as bodies of the first cell, so of one kind.
export function overCells(cells, bodies) {
  const total = cells.reduce((sum, n) => sum + n, 0);
  if (total === 0) return cells.map((_, i) => (i === 0 ? bodies : 0));
  const exact = cells.map((n) => (bodies * n) / total);
  const out = exact.map(Math.floor);
  const order = exact.map((n, cell) => ({ cell, rest: n - Math.floor(n) })).sort((a, b) => b.rest - a.rest || a.cell - b.cell);
  for (let left = bodies - out.reduce((sum, n) => sum + n, 0), i = 0; left > 0; left--, i++) out[order[i].cell] += 1;
  return out;
}

// Whether any of the settings that D1_AH_SCRIPTS_ROWS_ACTIVITIES keeps to its activities is on in this one.
export const rowsOn = () =>
  ["SQUAD_GENERATION", "HOP_ONS", "OBJECT_STATES", "SQUAD_CELLS", "CARRIERS"].some((k) => process.env[`D1_AH_SCRIPTS_${k}`] === "1");

const byWriter = new WeakMap();
const installed = new WeakSet();

export class RowReports {
  // named: which squad a named member is of (named_members.mjs), when the session keeps that. cells: the bodies each
  // cell of a squad has in the content, by the squad's key, for the squads with more than one.
  constructor(runtime, types, itemKey, named, cells = new Map()) {
    this.runtime = runtime;
    this.types = types;
    this.itemKey = itemKey;
    this.named = named;
    this.cells = cells;
    this.clear();
    byWriter.set(runtime.writer, this);
  }

  clear() {
    this.atArea = new Map();
    this.engaged = new Map();
    this.hopOns = new Map();
    this.held = new Map();
    this.all = new Map();
    this.carryable = new Set();
    this.snapped = new Set();
    // Named members: true while one stands, false once it stopped.
    this.members = new Map();
    this.performances = new Map();
    // Per squad, what its last state said of its placement.
    this.placements = new Map();
    this.incarnations = new Map();
  }

  forget(row) {
    const key = this.itemKey(row.bundle, row.typeIndex);
    for (const map of [this.atArea, this.engaged, this.hopOns, this.held, this.all, this.members, this.placements, this.incarnations, this.carryable, this.snapped]) map.delete(key);
  }

  // A change as it goes out. An object: what can be carried has its command first, and a device that is to be at its
  // position at once has its own in place of the one that moves it there. A squad of several cells: its bodies split over
  // them. The lifetime: where the party comes back.
  outgoing(change) {
    if (change.kind === "lifetime") {
      this.lifetime = change;
      return this.respawnPoint === undefined ? change : { ...change, state: { ...change.state, respawnPoint: this.respawnPoint } };
    }
    if (change.kind === "squad") {
      const cells = this.cells.get(this.itemKey(change.item.bundle, change.item.typeIndex));
      const { bodies, roster } = change.state ?? {};
      return cells && bodies > 0 && roster === undefined ? { ...change, state: { ...change.state, roster: overCells(cells, bodies) } } : change;
    }
    if (change.kind !== "object" || !change.state?.present) return change;
    const key = this.itemKey(change.item.bundle, change.item.typeIndex);
    const commands = this.carryable.has(key) ? [{ carry: true }] : [];
    const { device } = change.state;
    if (device && this.snapped.has(key)) {
      commands.push({ device: { channels: [[0, 0, 1], [0, 0, 0], [device.revision, 1, device.position]] } });
    }
    if (commands.length === 0) return change;
    return { ...change, state: { ...change.state, commands: [...commands, ...(change.state.commands ?? [])] } };
  }

  // The keys of a squad's named members, if it has no other bodies.
  membersOf(row) {
    const squad = this.named?.squads.get(`${row.bundle >>> 0}:${row.typeIndex}`);
    if (!squad || squad.members.length === 0 || squad.cells > squad.members.length) return [];
    return squad.members.map((index) => this.itemKey(row.bundle, index));
  }

  // A named member's own report: it has a unit, or it has none any more.
  member(row, stands) {
    const key = this.itemKey(row.bundle, row.typeIndex);
    if (stands) this.members.set(key, true);
    else if (this.members.has(key)) this.members.set(key, false);
  }

  // A squad the client starts anew (killed, removed, placed again, a new wave) or an object made again: what was
  // reported of the one before says nothing of this one. A squad that is only refilled keeps its reports.
  changed(change) {
    const key = this.itemKey(change.item.bundle, change.item.typeIndex);
    const state = change.state ?? {};
    if (change.kind === "squad") {
      const now = { wave: state.wave ?? 0, killed: state.killed ?? 0, bodies: state.bodies ?? 0 };
      const last = this.placements.get(key);
      this.placements.set(key, now);
      const anew = last && (now.wave > last.wave || now.killed > last.killed || now.bodies < last.bodies || (last.bodies === 0 && now.bodies > 0));
      if (anew) for (const member of this.membersOf(change.item)) this.members.delete(member);
      if (!anew || !this.atArea.has(key)) return;
      this.atArea.set(key, 0);
      this.engaged.set(key, false);
      const record = this.runtime.world.at(key);
      if (record) {
        delete record.squadAlive;
        delete record.tally;
      }
    } else if (change.kind === "actor") {
      const now = state.placed === false ? undefined : (state.incarnation ?? 1);
      if (this.incarnations.has(key) && this.incarnations.get(key) !== now) this.members.delete(key);
      this.incarnations.set(key, now);
    } else if (change.kind === "object" && state.incarnation !== this.incarnations.get(key)) {
      this.incarnations.set(key, state.incarnation);
      this.held.delete(key);
      const record = this.runtime.world.at(key);
      if (record) delete record.objectAlive;
    }
  }

  // One host message; false if it is none of these.
  take(msg, row) {
    const key = this.itemKey(row.bundle, row.typeIndex);
    switch (msg.type) {
      case "squad_at_area":
        this.atArea.set(key, Number(msg.count));
        return true;
      case "squad_engaged":
        this.engaged.set(key, Boolean(msg.engaged));
        return true;
      case "hop_on":
        this.hopOns.set(key, Boolean(msg.active));
        return true;
      case "object_held":
        this.held.set(key, msg.held ? (msg.key ?? true) : undefined);
        return true;
      case "monitor_all":
        this.all.set(key, Boolean(msg.all));
        return true;
      default:
        return false;
    }
  }

  // A performance's next generation: the client starts what is new.
  performance(self, name, over) {
    const key = this.itemKey(self.row.bundle, self.row.typeIndex);
    const generation = (this.performances.get(key) ?? 0) + 1;
    this.performances.set(key, generation);
    self.writer.set(
      self.row,
      { kind: "machine", state: { performance: { generation, name, override: over }, cues: [] } },
      name === NO_NAME ? "stop_performance()" : `performance 0x${name.toString(16)} over 0x${over.toString(16)}`
    );
    return true;
  }

  answer(self, method) {
    const key = this.itemKey(self.row.bundle, self.row.typeIndex);
    switch (self.row.typeId) {
      case this.types.Squad:
        if (method === "count_at_firing_area") return this.atArea.get(key);
        if (method === "is_engaged") return this.engaged.get(key) === true;
        if (method === "alive_count") {
          const members = this.membersOf(self.row);
          return members.length > 0 && members.every((member) => this.members.get(member) === false) ? 0 : undefined;
        }
        return undefined;
      case this.types.Actor:
        return method === "is_alive" && this.members.get(key) === false ? false : undefined;
      case this.types.HopOn:
        return method === "is_active" ? this.hopOns.get(key) === true : undefined;
      case this.types.Object:
        return method === "is_held" ? this.held.get(key) !== undefined : undefined;
      case this.types.PlayerMonitor:
        return method === "test_all_inside" ? this.all.get(key) === true : undefined;
      default:
        return undefined;
    }
  }
}

// True when this added the temperament; undefined leaves it to BullShcript.
function moreTemperaments(bs, self, name) {
  const active = self.squad?.temperaments;
  if (typeof name !== "string" || !active) return undefined;
  if (active.size < TEMPERAMENTS_BULLSHCRIPT || active.size >= TEMPERAMENTS_56578) return undefined;
  active.add(nameHash(bs, name));
  self.writer.temperaments(self.row, [...active], `activate_temperament(${name})`);
  return true;
}

const NO_NAME = 0x811c9dc5;
const nameHash = (bs, name) => (/^0x[0-9a-f]+$/i.test(name) ? Number.parseInt(name, 16) : bs.api.fnv1(name)) >>> 0;

// An objective's reset() is for every one of its tasks: the live host changed all their bytes (0x808004FA: one byte a task,
// up to 24, and the count of resets at +0x18). BullShcript changes the first task's.
const OBJECTIVE_TASKS = 24;
function resetObjective(self) {
  const next = self.objective.slotValue === 1 ? 2 : 1;
  const tasks = Math.min(Math.max(self.row.tasks?.length ?? 0, 1), OBJECTIVE_TASKS);
  self.objective.slotValue = next;
  self.objective.generation = (self.objective.generation ?? 0) + 1;
  self.writer.set(
    self.row,
    { kind: "objective", state: { slots: new Array(tasks).fill(next), unk1: self.objective.generation } },
    `reset(): ${tasks} task(s) at ${next}`
  );
  return true;
}

// What a verb of a row says beyond BullShcript's own; undefined leaves it to BullShcript.
function moreOf(bs, self, method, args) {
  const reports = byWriter.get(self.writer);
  switch (self.row.typeId) {
    case self.types.Squad:
      if (method === "activate_temperament") return moreTemperaments(bs, self, args[0]);
      if (method === "place" || method === "respawn") reports.onPlacing?.(self.row, method);
      break;
    case self.types.TriggerGroup:
      if ((method === "activate" || method === "deactivate") && self.watched) {
        const { bundle, typeId, typeIndex } = self.watched;
        const state = { state: method === "activate" ? 1 : 0, volume: { bundle, typeId, typeIndex } };
        self.writer.set(self.row, { kind: "triggerGroup", state }, `trigger group ${method}()`);
        return true;
      }
      break;
    case self.types.Object:
      if (method === "set_device_position") reports.snapped.delete(reports.itemKey(self.row.bundle, self.row.typeIndex));
      break;
    case self.types.Objective:
      if (method === "reset") return resetObjective(self);
      break;
    case self.types.Machine:
      if (method === "stop_performance") return reports.performance(self, NO_NAME, NO_NAME);
      if (method === "start_performance" && typeof args[0] === "string" && typeof args[1] === "string") {
        return reports.performance(self, nameHash(bs, args[0]), nameHash(bs, args[1]));
      }
      break;
    default:
  }
  return reports.answer(self, method);
}

// Once per verb table (it is shared by every runtime of a BullShcript checkout). An undefined answer goes on to
// BullShcript's own verb.
export function installRowReportVerbs(bs) {
  if (installed.has(bs.nativeRegistry)) return;
  installed.add(bs.nativeRegistry);
  bs.nativeRegistry.rowVerb(
    (self) => self.row !== undefined && byWriter.has(self.writer),
    (self, method, args) => moreOf(bs, self, method, args)
  );
  if (!bs.nativeRegistry.verb) return;
  // set_respawn_point(slice_set, name): the named spawn points of that slice set the party comes back at, until another
  // is set or clear_respawn_point().
  const respawnAt = (self, point) => {
    const own = byWriter.get(self.writer);
    if (!own || self.row?.typeId !== self.types.Lifetime) return true;
    own.respawnPoint = point;
    self.writer.set(self.row, { kind: "lifetime", state: own.lifetime?.state ?? {} }, `respawn point ${point ? point.name.toString(16) : "none"}`);
    return true;
  };
  bs.nativeRegistry.verb("set_respawn_point", (self, args) => respawnAt(self, { sliceSet: Number(args[0]), name: nameHash(bs, args[1]) }));
  bs.nativeRegistry.verb("clear_respawn_point", (self) => respawnAt(self, null));
  bs.nativeRegistry.verb("set_all_players", (self) => {
    if (self.row?.typeId === self.types.HopOn) {
      self.writer.set(self.row, { kind: "hopOn", state: { once: true, players: true } }, "hop-on set_all_players()");
    }
    return true;
  });
  bs.nativeRegistry.verb("make_carryable", (self) => {
    if (self.row?.typeId === self.types.Object) byWriter.get(self.writer)?.carryable.add(byWriter.get(self.writer).itemKey(self.row.bundle, self.row.typeIndex));
    return true;
  });
  bs.nativeRegistry.verb("snap_device_position", (self, args) => {
    const own = byWriter.get(self.writer);
    if (self.row?.typeId === self.types.Object) own?.snapped.add(own.itemKey(self.row.bundle, self.row.typeIndex));
    return bs.nativeRegistry.lookup("set_device_position")(self, args, "set_device_position");
  });
  bs.nativeRegistry.verb("keep_all_players", (self) => {
    if (self.row?.typeId === self.types.HopOn) {
      self.writer.set(self.row, { kind: "hopOn", state: { once: false, players: true } }, "hop-on keep_all_players()");
    }
    return true;
  });
  bs.nativeRegistry.verb("set_filter_once", (self, args) => {
    const filter = bs.boundObjectOf(args[0])?.row;
    if (self.row?.typeId !== self.types.HopOn || filter?.typeId !== self.types.ObjectFilter) {
      self.writer.note(`${self.path}:set_filter_once() (not a hop-on and an object filter)`);
      return true;
    }
    const item = { bundle: filter.bundle, typeId: filter.typeId, typeIndex: filter.typeIndex };
    self.writer.set(self.row, { kind: "hopOn", state: { filter: item, once: true } }, `hop-on set_filter_once(${filter.name})`);
    return true;
  });
  bs.nativeRegistry.verb("add_all_players", (self) => {
    if (self.row?.typeId === self.types.ObjectFilter) {
      self.objectRow.filterPredicates.push({ kind: "allPlayers" });
      self.writer.set(
        self.row,
        { kind: "objectFilter", state: { predicates: [...self.objectRow.filterPredicates] } },
        `add_all_players() (${self.objectRow.filterPredicates.length} predicate(s))`
      );
    }
    return true;
  });
}

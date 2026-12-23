// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// How a squad comes into the world, and what a carrier brings: a Vex cloud, a warp gate, a drop ship
// (<squad_member>.drop_squad(squad), <squad_member>.is_dropping()). Build 56578's squad row says it at +0x75 and a named
// member's at +5 (client 0x102c10, 0x104380), and the live host set them so:
//
//   0   placed: place(), and a squad of nothing but named members whenever it is placed by itself
//   2   respawn() of a squad with unnamed bodies, and whatever a carrier has let go
//   3   a carrier has it: the client makes no body of it by itself
//
// BullShcript's drop_squad() places the squad as a carried one and names it in the carrier's drop (the actor's row, +0x8C0:
// how many squads, which, and the drop's number). The client says when it took a drop and when it is done (udt 6 kind 2,
// +0x30 and +0x34: actor_drop_ack); then the 3 becomes a 2. A drop the client never finishes lets its squads go after
// `patience` seconds, and the client makes the bodies itself.
//
// The live host counted a carrier's drops from 1 each time it was placed; the scripts' own number goes on, so what goes
// out is counted here, and the client's reports are turned back into the scripts' own (scriptsDrop).
//
// Only with D1_AH_SCRIPTS_CARRIERS=1 and a host that writes and reads these (row_encoders.rs, script_bridge.rs).

export const carriersOn = (env = process.env) => env.D1_AH_SCRIPTS_CARRIERS === "1";

const RESPAWNED = 2;
const CARRIED = 3;
const PATIENCE = 12;
const keyOf = (item) => `${item.bundle >>> 0}:${item.typeIndex}`;
const placementOf = (state) => `${state.wave ?? 0}/${state.killed ?? 0}`;
const stands = (state) => (state.bodies ?? 0) > 0 || Boolean(state.named) || (state.roster ?? []).some((n) => n > 0);

// BullShcript drops a squad nobody stands of as a new wave, and the client would put the squad's last members away for it.
// The live host only asked for as many more: the count runs on.
export function dropsRunOn({ writer, itemState }) {
  const bodies = writer.bodies.bind(writer);
  writer.bodies = (row, count, change) => {
    if (!change?.carried || change.wave === undefined) return bodies(row, count, change);
    const { wave: _wave, ...rest } = change;
    return bodies(row, (itemState.bodiesFor(row.bundle, row.typeIndex) ?? 0) + count, rest);
  };
}

export class Carriers {
  // named: the session's NamedMembers (which members a squad has); reset(item): a carrier's scripts count from the start
  // again, its last report is void.
  constructor(types, named, { reset = () => {}, patience = PATIENCE } = {}) {
    Object.assign(this, { types, named, reset, patience });
    this.modes = new Map(); // squad key -> { mode, placement }: how it came, for as long as it is that placement
    this.drops = new Map(); // carrier key -> { id, base, squads, incarnation, since, done }
    this.asked = new Map(); // carrier key -> { id, incarnation }: the scripts' last drop, also of a carrier that is gone
    this.heard = new Map(); // carrier key -> the last number of the scripts' the client reported
    this.last = new Map(); // squad and member key -> its last change
  }

  membersOf(squad) {
    const members = this.named?.squads.get(keyOf(squad))?.members ?? [];
    return members.map((typeIndex) => ({ bundle: squad.bundle, typeId: this.types.Actor, typeIndex }));
  }

  // Nothing but named members: placed by itself, such a squad is placed anew every time.
  onlyNamed(squadKey) {
    const squad = this.named?.squads.get(squadKey);
    return squad !== undefined && squad.cells > 0 && squad.members.length >= squad.cells;
  }

  // The script placed a squad by itself: place() or respawn().
  placed(row, verb) {
    const key = keyOf(row);
    if (verb === "respawn" && !this.onlyNamed(key)) this.modes.set(key, { mode: RESPAWNED });
    else this.modes.delete(key);
  }

  // One step's changes, in place, with everything else already done to them. now: script seconds.
  apply(changes, now) {
    for (const c of changes) if (c.kind === "actor" && c.item && c.state) this.old(c);
    // Several squads dropped at once are one drop, and the client takes a drop by its number: only the whole list goes out.
    for (let i = changes.length - 1, whole = new Set(); i >= 0; i--) {
      const { item, kind, state } = changes[i];
      if (kind !== "actor" || !item || !state?.drop) continue;
      const drop = `${keyOf(item)}/${state.incarnation ?? 1}/${state.drop.id}`;
      if (whole.has(drop)) changes.splice(i, 1);
      else whole.add(drop);
    }
    for (const c of changes) if (c.kind === "actor" && c.item) this.dropOf(c, now);
    for (const c of changes) {
      if (!c.item || (c.kind !== "squad" && c.kind !== "actor")) continue;
      const own = keyOf(c.item);
      const { carried, spawnMode, ...state } = c.state ?? {};
      if (c.kind === "squad") {
        const held = this.modes.get(own);
        if (held) held.placement ??= placementOf(state);
        // Killed, taken away or placed anew: it did not come that way any more.
        if (held && (held.placement !== placementOf(state) || !stands(state))) this.modes.delete(own);
      }
      const squadKey = c.kind === "squad" ? own : this.named?.squadOf.get(own);
      if (state.drop) state.drop = { ...state.drop, id: state.drop.id - (this.drops.get(own)?.base ?? 0) };
      c.state = this.marked(state, c.kind, squadKey);
      this.last.set(own, { item: c.item, kind: c.kind, state });
    }
    return changes;
  }

  marked(state, kind, squadKey) {
    const mode = squadKey === undefined ? undefined : this.modes.get(squadKey);
    // A member of a squad that was respawned came by itself; one a carrier brought carries the squad's own mark.
    return mode && (kind === "squad" || mode.carrier) ? { ...state, spawnMode: mode.mode } : state;
  }

  // A carrier that is placed again still has its last trip's drop in its state, until the scripts ask it for another.
  old(c) {
    const key = keyOf(c.item);
    const { drop, ...state } = c.state;
    if (!drop) return this.asked.delete(key);
    const incarnation = state.placed === false ? undefined : (state.incarnation ?? 1);
    const last = this.asked.get(key);
    if (last?.id !== drop.id) this.asked.set(key, { id: drop.id, incarnation });
    else if (last.incarnation !== incarnation) c.state = state;
  }

  // The drop a carrier's own change starts, if it is a new one.
  dropOf({ item, state = {} }, now) {
    const key = keyOf(item);
    const incarnation = state.placed === false ? undefined : (state.incarnation ?? 1);
    const was = this.drops.get(key);
    const same = was?.incarnation === incarnation;
    if (was && !same) this.drops.delete(key);
    const drop = incarnation === undefined ? undefined : state.drop;
    if (!drop?.squads?.length || (same && was.id === drop.id)) return;
    if (drop.id <= (this.heard.get(key) ?? 0)) {
      this.heard.delete(key);
      this.reset(item);
    }
    this.drops.set(key, { id: drop.id, base: same ? was.base : drop.id - 1, squads: [...drop.squads], incarnation, since: now });
    for (const squad of drop.squads) this.modes.set(keyOf(squad), { mode: CARRIED, carrier: key });
  }

  // The number the client reports of a carrier's drop, as the scripts count it.
  scriptsDrop(item, id) {
    return id > 0 ? id + (this.drops.get(keyOf(item))?.base ?? 0) : id;
  }

  // The client's report on a carrier's drop (the scripts' own number). Returns the changes it makes.
  ack(item, id, inProgress) {
    const key = keyOf(item);
    const drop = this.drops.get(key);
    if (!drop) return [];
    this.heard.set(key, id);
    return drop.id === id && !inProgress ? this.letGo(drop) : [];
  }

  // The drops nobody finished by script second now.
  overdue(now) {
    return [...this.drops.values()].filter((drop) => now - drop.since > this.patience).flatMap((drop) => this.letGo(drop));
  }

  letGo(drop) {
    if (drop.done) return [];
    drop.done = true;
    const out = [];
    for (const squad of drop.squads) {
      const held = this.modes.get(keyOf(squad));
      if (held?.mode !== CARRIED) continue;
      held.mode = RESPAWNED;
      for (const row of [squad, ...this.membersOf(squad)]) {
        const known = this.last.get(keyOf(row));
        if (known && known.state.placed !== false) out.push({ item: known.item, kind: known.kind, state: this.marked(known.state, known.kind, keyOf(squad)) });
      }
    }
    return out;
  }
}

// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// OPT-IN (D1_AH_SCRIPTS_ARENA_ASSIST=1): what Prison of Elders' twists and fights need from the host side and no native gives.
//
// 1. A twist's timed object (a defend twist's mine, row <twist>.o_twist_disarm_<x>; a destroy twist's object, <twist>._objects[i])
//    shows a countdown from the moment it is made (the object's `countdown` state, which the activity host writes as the
//    object's countdown command). Its length is ours (MINE_SECONDS: the original's rule is not in the data).
// 2. The twist scripts wait on such an object's is_alive(). The client never reports a mine's disarm or an object's destruction
//    for the row: it reports the incident (`capture` for a disarm, `destructible_kill` for a destroyed object) with no victim.
//    So an object counts as alive from its making, and such an incident while one is up marks the oldest one up as fallen
//    (object_alive false, as the client would report). `destructible_kill` while a mine is up is the mine's own and is not
//    counted for a destroy object. Ours: the pairing by "the oldest one up" (the twists show one at a time).
// 3. An objective's follow_player_task (row <objective>__follow_player_task, objective task type 36) counts up while its fight
//    lasts: the first step FOLLOW_FIRST_S after a squad of the objective is given that task, then every FOLLOW_EVERY_S while one
//    is alive (both ours). A placed squad still on another task (not boss_task or snipers) SWITCH_AFTER_S after its placement is
//    given its objective's follow task, so the squads come out of their rooms (ours).
// Every row is found by its name in the content export; nothing here applies to a world without such rows.

const MINE_SECONDS = 30; // ours
const FOLLOW_FIRST_S = 30; // ours
const FOLLOW_EVERY_S = 60; // ours
const SWITCH_AFTER_S = 25; // ours
const KEEP_TASKS = ["boss_task", "snipers"]; // tasks a squad keeps (the follow switch leaves them)

export class ArenaAssist {
  // options: { bundles, types, itemKey(bundle, typeIndex), fnv1(name), reportObjectAlive(item, alive), log(text) }
  constructor({ bundles, types, itemKey, fnv1, reportObjectAlive, log }) {
    this.key = itemKey;
    this.reportObjectAlive = reportObjectAlive;
    this.log = log ?? (() => undefined);
    this.mines = new Set();
    this.destroy = new Set();
    this.follow = new Map(); // objective key -> { bundle, row, task, influencer, keep: Set }
    for (const b of bundles) {
      for (const r of b.rows) {
        const name = String(r.name ?? "");
        if (r.typeId !== types.Object) continue;
        if (/\.o_twist_disarm_[a-z]$/.test(name)) this.mines.add(this.key(b.bundle, r.typeIndex));
        else if (/destroy[a-z_]*\._objects\[\d+\]$/.test(name)) this.destroy.add(this.key(b.bundle, r.typeIndex));
      }
      for (const r of b.rows) {
        const m = String(r.name ?? "").match(/^(.*)__follow_player_task$/);
        if (!m || r.typeId !== 36) continue;
        const objective = b.rows.find((o) => o.typeId === types.Objective && String(o.name) === m[1]);
        const tasks = objective?.tasks ?? [];
        const task = tasks.findIndex((t) => t.name >>> 0 === fnv1("follow_player_task") >>> 0);
        if (task < 0) continue;
        const keep = new Set(tasks.map((t, i) => (KEEP_TASKS.some((k) => t.name >>> 0 === fnv1(k) >>> 0) ? i : -1)).filter((i) => i >= 0));
        this.follow.set(this.key(b.bundle, objective.typeIndex), { bundle: b.bundle, row: r.typeIndex, task, influencer: tasks[task].influencer, keep });
      }
    }
    this.up = new Map(); // object key -> { item, at, mine }
    this.incarnation = new Map(); // object key -> the incarnation its countdown went out for
    this.counts = new Map(); // objective key -> { count, next, squads: Set }
    this.squads = new Map(); // squad key -> { item, state, placedAt, at, switched }
    this.alive = new Map(); // squad key -> the client's last count
    this.time = 0;
  }

  get active() {
    return this.mines.size + this.destroy.size + this.follow.size > 0;
  }

  // A wipe rebuilds the phase: what was up, placed or counted is gone.
  reset() {
    for (const m of [this.up, this.incarnation, this.counts, this.squads, this.alive]) m.clear();
  }

  // The script's item changes, before they go out: countdowns for new timed objects, the squads' tasks noted.
  apply(changes) {
    for (const c of changes) {
      const st = c.state;
      if (!c.item || !st) continue;
      const k = this.key(c.item.bundle, c.item.typeIndex);
      if (c.kind === "object" && (this.mines.has(k) || this.destroy.has(k))) {
        if (st.present === false) {
          this.up.delete(k);
        } else if (st.present === true && this.incarnation.get(k) !== st.incarnation) {
          this.incarnation.set(k, st.incarnation);
          c.state = { ...st, countdown: { seconds: MINE_SECONDS } };
          this.up.set(k, { item: c.item, at: this.time, mine: this.mines.has(k) });
          this.reportObjectAlive(c.item, true);
          this.log(`arena assist: ${k} made: countdown ${MINE_SECONDS} s`);
        }
      }
      if (c.kind === "squad" && st.placedAt !== undefined && st.placedAt !== null) {
        const was = this.squads.get(k);
        this.squads.set(k, {
          item: c.item,
          state: structuredClone(st),
          placedAt: st.placedAt,
          at: was?.placedAt === st.placedAt ? was.at : this.time,
          switched: was?.placedAt === st.placedAt ? was.switched : false,
        });
        if (was?.placedAt !== st.placedAt) this.alive.delete(k);
        this.noteFollow(k, st);
      }
    }
    return changes;
  }

  noteFollow(k, st) {
    const ob = st.objective && this.key(st.objective.bundle, st.objective.typeIndex);
    const f = ob && this.follow.get(ob);
    if (!f || st.task !== f.task) return;
    let s = this.counts.get(ob);
    if (!s) this.counts.set(ob, (s = { count: 0, next: undefined, squads: new Set() }));
    s.squads.add(k);
    if (s.next === undefined) s.next = this.time + FOLLOW_FIRST_S;
  }

  squadAlive(item, count) {
    this.alive.set(this.key(item.bundle, item.typeIndex), count);
  }

  // A client incident: a disarm or a destroyed object marks the oldest one up as fallen.
  incident(name) {
    if (name !== "capture" && name !== "destructible_kill") return;
    const minesUp = [...this.up.values()].some((u) => u.mine);
    const pool = [...this.up.entries()].filter(([, u]) => (name === "capture" ? u.mine : !u.mine && !minesUp));
    if (pool.length === 0) return;
    const [k, u] = pool.sort((a, b) => a[1].at - b[1].at)[0];
    this.up.delete(k);
    this.reportObjectAlive(u.item, false);
    this.log(`arena assist: ${name}: ${k} counted as fallen`);
  }

  // Each tick: the follow switch and the follow counters. Returns the changes to send.
  tick(time) {
    this.time = time;
    const out = [];
    for (const [k, s] of this.squads) {
      const st = s.state;
      const ob = st.objective && this.key(st.objective.bundle, st.objective.typeIndex);
      const f = ob && this.follow.get(ob);
      if (!f || s.switched || typeof st.task !== "number" || st.task === f.task || f.keep.has(st.task)) continue;
      if ((this.alive.get(k) ?? 1) <= 0 || time - s.at < SWITCH_AFTER_S) continue;
      s.switched = true;
      st.task = f.task;
      st.taskInfluencer = f.influencer;
      out.push({ item: s.item, kind: "squad", state: structuredClone(st) });
      this.noteFollow(k, st);
      this.log(`arena assist: squad ${k} to its objective's follow task ${f.task}`);
    }
    for (const [ob, s] of this.counts) {
      const up = [...s.squads].some((k) => (this.alive.get(k) ?? 1) > 0);
      if (!up || s.next === undefined || time < s.next) continue;
      s.count += 1;
      s.next = time + FOLLOW_EVERY_S;
      const f = this.follow.get(ob);
      out.push({ item: { bundle: f.bundle, typeId: 36, typeIndex: f.row }, kind: "objectiveTask", state: { count: s.count } });
      this.log(`arena assist: ${ob} follow_player_task -> ${s.count}`);
    }
    return out;
  }
}

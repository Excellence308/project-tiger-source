// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A made-up client for venus_raid_1.test.mjs: the script host with rows that answer as build 56578 does. Squads by generation and running
// total, members that walk to their task's firing area, objects, hop-ons on what their filters name, sequences that end, boss orders
// that finish, transports that let their squads out, a hard wipe. No model of the game: nobody shoots back, health and damage are made up.
import { readFileSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";

export const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578/venus_raid_1");
// the script host as the full-game profile and the hosted sessions start it for this raid
for (const k of [
  "D1_AH_SCRIPTS_MEMBER_STATES", "D1_AH_SCRIPTS_NAMED_SQUADS", "D1_AH_SCRIPTS_SQUAD_COUNTS", "D1_AH_SCRIPTS_PROGRESS",
  "D1_AH_SCRIPTS_ABILITIES", "D1_AH_SCRIPTS_SQUAD_GENERATION", "D1_AH_SCRIPTS_SQUAD_CELLS", "D1_AH_SCRIPTS_CARRIERS",
  "D1_AH_SCRIPTS_HOP_ONS", "D1_AH_SCRIPTS_OBJECT_STATES",
  "D1_SCRIPTS_DEFAULT_OBJECTIVE", "D1_SCRIPTS_DEFAULT_TASK", "D1_SCRIPTS_EARLY_TRIGGERS", "D1_SCRIPTS_KILLS_FROM_ALIVE",
]) process.env[k] = "1";
const { Sidecar } = await import("../src/sidecar.mjs");

const WALK_S = 25; // seconds a member walks to its task (made up: the export has no positions)
export const T = { squad: 1, member: 2, objective: 3, object: 4, sequence: 5, timer: 17, hopOn: 24, monitor: 28, trigger: 29, filter: 33 };

export class World {
  constructor({ file, log = false, seed = 1 }) {
    this.file = file;
    this.ex = JSON.parse(readFileSync(file, "utf8"));
    this.byName = new Map(); this.byKey = new Map(); this.objectives = new Map(); this.squadOf = new Map();
    for (const b of this.ex.bundles) for (const r of b.rows) {
      const key = `${b.bundle >>> 0}:${r.typeIndex}`;
      const row = { key, bundle: b.bundle >>> 0, typeIndex: r.typeIndex, typeId: r.typeId, name: r.name, cells: r.cells, tasks: r.tasks };
      this.byKey.set(key, row);
      const at = `${r.typeId}:${r.name}`;
      if (!this.byName.has(at)) this.byName.set(at, []);
      this.byName.get(at).push(row);
    }
    for (const row of this.byKey.values()) if (row.typeId === T.member) {
      const sq = row.name.slice(0, row.name.lastIndexOf("__"));
      const s = (this.byName.get(`1:${sq}`) ?? []).find((x) => x.bundle === row.bundle);
      if (s) { this.squadOf.set(row.key, s.key); (s.members ??= []).push(row.key); }
    }
    this.logOn = log;
    this.now = 0; this.queue = []; this.out = [];
    this.squads = new Map(); this.actors = new Map(); this.objects = new Map(); this.filters = new Map(); this.hopOns = new Map();
    this.seqs = new Map(); this.phase = undefined; this.lines = []; this.errors = []; this.rand = seed;
    this.sacrificeKills = true;    // a member that stood for its Conflux dies as the block takes it
    this.wiped = 0; this.lifetime = undefined; this.complete = false; this.deaths = 0;
    this.sidecar = new Sidecar({ write: (m) => this.onOut(m), logLua: true });
  }
  random() { this.rand = (this.rand * 1103515245 + 12345) & 0x7fffffff; return this.rand / 0x7fffffff; }
  row(kind, name, bundleName) {
    const list = this.byName.get(`${kind}:${name}`);
    if (!list) throw new Error(`no row ${kind}:${name}`);
    return bundleName ? list.find((r) => r.bundle === bundleName) : list[0];
  }
  t() { return (this.now / 10).toFixed(1).padStart(7); }
  say(what, text) { const line = `${this.t()} ${what.padEnd(46)} ${text}`; this.lines.push(line); if (this.logOn) console.log(line); }
  async start(phaseIndex = 0) {
    await this.sidecar.line(JSON.stringify({ type: "hello", proto: 1, build: "56578", activity: "venus_raid_1", bundles_path: this.file, scripts_dir: SCRIPTS, tick_hz: 10, phase_index: phaseIndex, seed: this.rand }));
    await this.send({ type: "start" });
    await this.send({ type: "players", players: [{ key: "a", slot: 0, ready: true }] });
    await this.send({ type: "player_spawned", key: "a" });
  }
  async send(m) { await this.sidecar.line(JSON.stringify(m)); }
  report(row, m) { this.queue.push({ ...m, bundle: row.bundle, type_index: row.typeIndex }); }
  onOut(m) {
    if (m.type === "error") { this.errors.push(m.text); return; }
    if (m.type === "log" && /failed|no such task|not a point|not an ObjectFilter|has no row|\(no row|not driveable|no objective\)/.test(m.text)) { const k = m.text.slice(0, 200); if (!(this.notes ??= new Set()).has(k)) { this.notes.add(k); if (/failed/.test(m.text)) this.errors.push(m.text); } }
    if (m.type === "log" && m.missing) { this.errors.push(m.text); return; }
    if (m.type === "phase") { this.phase = m.name; this.say("PHASE", m.name); }
    if (m.type === "activity_complete") { this.complete = true; this.say("ACTIVITY", "complete"); }
    if (m.type === "all_dead") this.allDead = m.dead;
    if (m.type === "hard_wipe_armed") { this.armed = m.armed; this.say("HARD WIPE", m.armed ? "armed" : "off"); }
    if (m.type === "rows_cleared") for (const i of m.items) {
      const key = `${i.bundle >>> 0}:${i.typeIndex}`;
      this.squads.delete(key); this.actors.delete(key); this.objects.delete(key); this.hopOns.delete(key); this.filters.delete(key);
      if (this.seqs.get(key)) { this.say(this.byKey.get(key)?.name ?? key, "SEQ stop (its row is gone)"); this.seqs.delete(key); }
    }
    if (m.type === "rows") {
      // one line per row and message: what the last state says after all of them (a frame carries only that)
      const said = new Map(); const say = this.say; this.say = (what, text) => { if (!said.has(what)) said.set(what, []); said.get(what).push(text); };
      try { for (const c of m.changes) this.change(c); } finally { this.say = say; }
      for (const [what, texts] of said) {
        const parts = [];
        for (const x of texts) for (const p of x.split(/ (?=temps |task |-> |bodies |DEV |TIMER |place |wave |REMOVE|KILL|FILTER )/)) {
          const k = p.split(" ")[0]; const i = parts.findIndex((q) => q.split(" ")[0] === k);
          if (i >= 0 && /^(temps|task|->|FILTER|bodies)$/.test(k)) parts.splice(i, 1);
          parts.push(p);
        }
        this.say(what, parts.filter((p) => p !== "SQUAD").join(" "));
      }
    }
  }
  change(c) {
    const key = `${c.item.bundle >>> 0}:${c.item.typeIndex}`;
    const row = this.byKey.get(key) ?? { name: key, key, bundle: c.item.bundle >>> 0, typeIndex: c.item.typeIndex };
    const st = c.state ?? {};
    const show = (text) => this.say(row.name, text);
    if (c.kind === "squad") return this.squadRow(row, st, show);
    if (c.kind === "actor") return this.actorRow(row, st, show);
    if (c.kind === "object") {
      const o = this.objects.get(key) ?? {};
      const d = [];
      if (st.present !== o.present || st.incarnation !== o.incarnation) d.push(`${st.present ? "MADE" : "GONE"} inc${st.incarnation}`);
      const dev = st.device?.position;
      if (dev !== o.dev && dev !== undefined) d.push(`DEV ${dev.toFixed(2)}`);
      const tm = st.objectTimer?.running ? `run ${st.objectTimer.running.seconds.toFixed(1)}s x${st.objectTimer.running.rate}` : st.objectTimer?.active ? "set" : undefined;
      if (tm !== o.tm) d.push(`TIMER ${tm ?? "off"}`);
      const was = o.present && o.incarnation === st.incarnation;
      this.objects.set(key, { present: st.present, incarnation: st.incarnation, dev, tm, alive: was ? o.alive : st.present, madeAt: was ? o.madeAt : this.now, openedAs: o.openedAs, row });
      if (st.present && !was) this.report(row, { type: "object_alive", alive: true });
      if (d.length) show(d.join(" "));
      return;
    }
    if (c.kind === "objectFilter") { this.filters.set(key, st.predicates ?? []); show(`FILTER ${(st.predicates ?? []).map((p) => (p.remove ? "-" : "+") + (p.item ? this.byKey.get(`${p.item.bundle >>> 0}:${p.item.typeIndex}`)?.name : p.kind)).join(" ") || "none"}`); return; }
    if (c.kind === "hopOn") { const was = this.hopOns.get(key) ?? {}; this.hopOns.set(key, { ...was, row, state: st, stripped: st.once ? was.stripped : false }); show(`HOPON ${st.players ? "every player" : st.filter ? (st.once ? "once, " : "") + "filter " + this.byKey.get(`${st.filter.bundle >>> 0}:${st.filter.typeIndex}`)?.name : "nothing"}`); return; }
    if (c.kind === "sequence") {
      const was = this.seqs.get(key);
      if (!!st.playing !== !!was) show(st.playing ? "SEQ play" : "SEQ stop");
      this.seqs.set(key, st.playing ? this.now : 0);
      return;
    }
    if (c.kind === "timer") { show(st.running ? `TIMER ${st.running.seconds}s` : "TIMER off"); return; }
    if (c.kind === "playerObjective") { show(`OBJECTIVE ${["none", "incoming", "active", "complete", "failed"][st.state ?? 0]}`); return; }
    if (c.kind === "lifetime") { if (this.lifetime !== st.state) show(`LIFETIME ${st.state}`); this.lifetime = st.state; return; }
    if (["playerTrigger", "playerMonitor", "scoreboard", "hardWipe", "hardWipeGlobals"].includes(c.kind)) return;
    show(`${c.kind} ${JSON.stringify(st).slice(0, 120)}`);
  }
  squadRow(row, st, show) {
    let s = this.squads.get(row.key);
    const cells = st.roster?.length ? st.roster : st.bodies > 0 ? [st.bodies] : (row.cells ?? [0]).map(() => 0);
    const asked = cells.reduce((a, n) => a + n, 0); // named members are bodies of their own rows (actorRow)
    const placed = (st.wave ?? 0) > 0 || (st.bodies ?? 0) > 0 || cells.some((n) => n > 0) || (st.placedAt ?? null) !== null || !!st.named;
    const d = [];
    if (!s) { s = { row, gen: 0, asked: 0, killed: 0, wave: 0, alive: [], lost: 0, named: false }; this.squads.set(row.key, s); }
    if (placed) {
      let anew = null;
      if (s.gen === 0) anew = "place";
      else if ((st.killed ?? 0) > s.killed) anew = "KILL";
      else if ((st.wave ?? 0) > s.wave || asked < s.asked) anew = asked === 0 ? "REMOVE" : "wave";
      else if (s.asked === 0 && asked > 0) anew = "place";
      else if (s.named && !st.named) anew = "REMOVE";
      if (anew) { s.gen += 1; s.alive = s.alive.filter((m) => m.member && m.born === this.now); s.lost = 0; d.push(`${anew} gen${s.gen}`); }
      if (asked !== s.asked) d.push(`bodies ${asked}`);
      s.asked = anew === "KILL" ? 0 : asked; s.killed = st.killed ?? 0; s.wave = st.wave ?? 0; s.named = !!st.named; s.cells = cells;
      const want = Math.max(0, s.asked - s.lost - s.alive.filter((m) => !m.member).length);
      // what a carrier brings is not there before the carrier has let it go (this.falls)
      if ((st.spawnMode === 3) !== s.carried && ((st.spawnMode === 3) || s.carried)) d.push(st.spawnMode === 3 ? "CARRIED" : "landed");
      s.carried = (st.spawnMode === 3); s.cargo = s.carried ? want : 0;
      if (!s.carried) for (let i = 0; i < want; i++) s.alive.push({ born: this.now, taskAt: this.now });
    }
    const ob = st.objective ? this.byKey.get(`${st.objective.bundle >>> 0}:${st.objective.typeIndex}`)?.name : undefined;
    s.objectiveKey = st.objective ? `${st.objective.bundle >>> 0}:${st.objective.typeIndex}` : undefined;
    if (ob !== s.objective) { s.objective = ob; d.push(`-> ${ob}`); }
    if (st.task !== s.task) { s.task = st.task; for (const m of s.alive) m.taskAt = this.now; if (st.task !== undefined) d.push(`task ${st.task}/${st.taskInfluencer}`); }
    const tp = (st.temperaments ?? []).map((h) => (h >>> 0).toString(16)).join(",");
    if (tp !== (s.temps ?? "")) { s.temps = tp; d.push(`temps ${tp === "e41ee95c,8ed36756,f6168772,8fbe64b1,7e155ee9,61902440" ? "MARCH" : tp || "none"}`); }
    s.dirty = true;
    if (d.length) show("SQUAD " + d.join(" "));
  }
  actorRow(row, st, show) {
    const a = this.actors.get(row.key) ?? { placed: false, inc: 0, cookie: undefined };
    const d = [];
    if (!!st.placed !== a.placed || (st.placed && (st.incarnation ?? 1) !== a.inc)) d.push(st.placed ? `placed inc${st.incarnation ?? 1}` : "removed");
    if (d.length) { a.atoms = undefined; a.cookie = undefined; }
    a.placed = !!st.placed; a.inc = st.incarnation ?? 1; a.dead = a.placed ? (d.length ? false : a.dead) : false;
    a.tempers = st.behaviour?.temperaments ?? [];
    if (d.length) {
      const sk = this.squadOf.get(row.key), sr = sk && this.byKey.get(sk);
      if (sr) {
        let s = this.squads.get(sk);
        if (!s) { s = { row: sr, gen: 0, asked: 0, killed: 0, wave: 0, alive: [], lost: 0, cells: [0] }; this.squads.set(sk, s); }
        s.alive = s.alive.filter((m) => m.member !== row.key);
        // slow to appear (this.late: seconds, by the member's name): until then the client says that the row has no unit
        a.lateUntil = a.placed && this.late?.[row.name] ? this.now + this.late[row.name] * 10 : undefined;
        a.waits = a.placed && (st.spawnMode === 3 || !!a.lateUntil);
        if (a.placed && !a.waits) s.alive.push({ born: this.now, taskAt: this.now, member: row.key });
        s.dirty = true;
      }
    }
    if (a.waits && !a.lateUntil && st.spawnMode !== 3) this.board(row.key);
    if (!a.placed) a.dropId = undefined;
    else if (st.drop?.id && st.drop.id !== a.dropId) {
      a.dropId = st.drop.id;
      const squads = st.drop.squads.map((q) => `${q.bundle >>> 0}:${q.typeIndex}`);
      show(`DROP #${st.drop.id} ${squads.map((k) => this.byKey.get(k)?.name).join(" ")}`);
      (this.falls ??= []).push({ row, id: st.drop.id, inc: a.inc, squads, at: this.now });
    }
    const cs = st.commandScript;
    if (cs && cs.cookie !== a.cookie) {
      a.cookie = cs.cookie; a.atoms = cs.atoms.length ? cs.atoms : undefined; a.csAt = this.now; a.len = undefined; a.beatAt = undefined;
      d.push(`orders ${cs.cookie}: ` + cs.atoms.map((x) => `${x.atom ?? x.kind}(${[x.name?.toString(16), x.argument?.toString(16), x.point ? this.byKey.get(`${x.point.bundle >>> 0}:${x.point.typeIndex}`)?.name + "#" + x.marker : undefined, x.path ? this.byKey.get(`${x.path.bundle >>> 0}:${x.path.typeIndex}`)?.name + "#" + x.marker : undefined, x.seconds].filter((v) => v !== undefined).join(",")})`).join("; ").slice(0, 200));
    }
    this.actors.set(row.key, a);
    if (d.length) { show("MEMBER " + d.join(" ")); if (a.placed) this.report(row, { type: "actor_state", generation: a.inc, cookie: a.cookie ?? 0, pc: 0, failed: !!a.dead || !!a.lateUntil }); }
  }
  // the members that were slow to appear stand now
  appear() {
    for (const [key, a] of this.actors) if (a.lateUntil && this.now >= a.lateUntil) {
      a.lateUntil = undefined;
      if (!a.placed) continue;
      const row = this.byKey.get(key);
      this.say(row.name, "(appears)");
      this.board(key);
      this.report(row, { type: "actor_state", generation: a.inc, cookie: a.cookie ?? 0, pc: 0, failed: false });
    }
  }
  // seconds a member still has to walk to its task
  toGo(s, m) {
    return s.task === undefined ? 0 : Math.max(0, WALK_S - (this.now - m.born) / 10);
  }
  // a named member that was carried stands now
  board(key) {
    const a = this.actors.get(key), s = this.squads.get(this.squadOf.get(key));
    if (!a?.waits || !a.placed || !s) return;
    a.waits = false; s.alive.push({ born: this.now, taskAt: this.now, member: key }); s.dirty = true;
  }
  // the carriers: a drop is taken after half a second and done after 6.4 s (as in play); a carrier taken away lets nobody out
  carry() {
    for (const f of this.falls ?? []) {
      const a = this.actors.get(f.row.key), t = (this.now - f.at) / 10;
      if (!a?.placed || a.dead || a.inc !== f.inc) { f.over = true; continue; }
      if (this.noDrops) continue;
      if (t >= 0.5 && !f.taken) { f.taken = true; this.report(f.row, { type: "actor_drop_ack", drop_id: f.id, in_progress: true }); }
      if (t < 6.4) continue;
      f.over = true;
      for (const k of f.squads) {
        const s = this.squads.get(k); if (!s) continue;
        for (let i = 0; i < (s.cargo ?? 0); i++) s.alive.push({ born: this.now, taskAt: this.now });
        s.cargo = 0; s.dirty = true;
        for (const [m, q] of this.squadOf) if (q === k) this.board(m);
      }
      this.report(f.row, { type: "actor_drop_ack", drop_id: f.id, in_progress: false });
    }
    this.falls = (this.falls ?? []).filter((f) => !f.over);
  }
  // one member of a squad dies
  killOne(s, m) {
    const i = s.alive.indexOf(m); if (i < 0) return;
    s.alive.splice(i, 1); s.alive.unshift(m); this.kill(s, 1);
  }
  // the squads' reports, as the host sends them
  squadReport(s) {
    const row = s.row;
    const onTask = s.alive.filter((m) => this.toGo(s, m) <= 0).length;
    const v = JSON.stringify([s.gen, onTask, s.alive.length, s.lost, !!s.engaged, s.mood]);
    if (v === s.sent) return;
    s.sent = v;
    this.report(row, { type: "squad_at_area", count: onTask });
    s.wasEngaged ||= !!s.engaged;                                    // (the client never takes it back)
    if (s.saidEngaged !== s.wasEngaged) this.report(row, { type: "squad_engaged", engaged: s.saidEngaged = s.wasEngaged });
    if (s.asked > 0) {
      const tally = []; let left = s.lost;
      for (const n of s.cells) { const x = Math.min(left, n); tally.push(x); left -= x; }
      this.report(row, { type: "squad_tally", tally });
    }
    this.report(row, { type: "squad_alive", count: s.alive.length });
    this.report(row, { type: "squad_state", state: !s.alive.length ? 1 : /harpy_patrol/.test(row.name) ? s.mood ?? 1 : 3 });
  }
  // A Gorgon that has seen somebody: it notices (state 2), fights 1.5 s later (3), and ten seconds after it saw him everybody is dead,
  // unless it is killed first. Only one with the temperament its script gives it does (FNV-1 of temper_gorgon); the others go on flying.
  gazes() {
    for (const s of this.squads.values()) {
      if (!/harpy_patrol/.test(s.row.name)) continue;
      if (!s.alive.length || !s.engaged) { if (!s.alive.length && s.engaged) { s.engaged = false; } if (!s.engaged && s.mood && s.mood !== 1) { s.mood = 1; s.dirty = true; } s.seenAt = undefined; continue; }
      s.seenAt ??= this.now;
      const mood = this.now - s.seenAt < 15 ? 2 : 3;
      if (s.mood !== mood) { s.mood = mood; s.dirty = true; }
      const temper = s.alive.some((m) => m.member && (this.actors.get(m.member)?.tempers ?? []).some((t) => (t >>> 0) === 0x68cf8d9d));
      s.gorgon = temper;
      if (temper && this.now - s.seenAt >= 100 && !this.dead) { this.say(s.row.name, "GAZE: everybody dies"); this.gazed = (this.gazed ?? 0) + 1; s.engaged = false; s.dirty = true; if (this.onGaze) this.onGaze(s.row.name); else this.dead = true; }
    }
  }
  kill(name, n = 1) {
    for (const s of this.squads.values()) if (s.row.name === name || s === name) {
      for (let i = 0; i < n && s.alive.length; i++) {
        const m = s.alive.shift(); s.lost += m.member ? 0 : 1; s.dirty = true; this.kills = (this.kills ?? 0) + 1;
        if (m.member) { const a = this.actors.get(m.member); a.dead = true; this.say(this.byKey.get(m.member).name, "(dead)"); this.report(this.byKey.get(m.member), { type: "actor_state", generation: a.inc, cookie: a.cookie ?? 0, pc: 0, failed: true }); }
      }
      return s;
    }
  }
  alive(filter = () => true) { return [...this.squads.values()].filter((s) => s.alive.length && filter(s.row.name, s)); }
  destroy(name) { for (const o of this.objects.values()) if (o.row?.name === name && o.present && o.alive) { o.alive = false; this.report(o.row, { type: "object_alive", alive: false }); this.say(name, "(destroyed)"); return true; } return false; }
  up(name) { for (const o of this.objects.values()) if (o.row?.name === name && o.present && o.alive) return o; }
  monitor(name, n, all = false, bundle) {
    const r = this.row(T.monitor, name, bundle); this.mon ??= new Map(); const v = `${n}/${all}`;
    if ((this.mon.get(r.key) ?? "0/false") === v) return;
    this.mon.set(r.key, v); this.say(name, `INSIDE ${n}${all ? " (everybody)" : ""}`);
    this.report(r, { type: "player_monitor", count: n }); this.report(r, { type: "monitor_all", all });
  }
  zone(name, inside, bundle) {
    const r = this.row(27, name, bundle); this.zones ??= new Map();
    if ((this.zones.get(r.key) ?? 0) === inside) return;
    this.zones.set(r.key, inside); this.say(name, `ZONE ${inside}`); this.report(r, { type: "safe_zone", inside });
  }
  engage(name, on = true) { for (const s of this.squads.values()) if (s.row.name === name && !!s.engaged !== on) { s.engaged = on; s.dirty = true; this.say(name, on ? "(sees somebody)" : "(calm)"); } }
  trigger(name) { this.say(name, "TRIGGER"); this.report(this.row(T.trigger, name), { type: "trigger" }); }
  strip(name) { for (const h of this.hopOns.values()) if (h.row.name === name && h.active) { h.stripped = true; this.say(name, "(broken)"); return true; } return false; }
  // somebody opens a chest: the client says so with an incident of the chest's own (and gather_material), as the host passes it on
  openChests(after = 50) {
    const own = { reward_entrance: [2731, 0xb24ef048], reward_hidden: [2732, 0xb24ef049], reward_obvious: [2733, 0xb24ef04a], reward_vault: [2734, 0xb24ef04b], treasure_chest_vex_1: [2402, 0x9c385120] };
    for (const o of this.objects.values()) {
      const i = own[o.row?.name];
      if (!i || !o.present || o.openedAs === o.incarnation || this.now - (o.madeAt ?? 0) < after) continue;
      o.openedAs = o.incarnation; this.say(o.row.name, "(opened)");
      this.queue.push({ type: "incident", id: 1851, name_hash: 0x7a0fd954 }, { type: "incident", id: i[0], name_hash: i[1] });
    }
  }
  hold(name, on) { for (const o of this.objects.values()) if (o.row?.name === name && o.present && !!o.held !== on) { o.held = on; this.say(name, on ? "(picked up)" : "(dropped)"); this.report(o.row, { type: "object_held", held: on, ...(on ? { key: "a" } : {}) }); } }
  async tick(party) {
    this.now += 1;
    // orders: 1 s each, the Ritual 7 to 18 s (it ended after that long in play), a heartbeat every 2.5 s while they run
    for (const [key, a] of this.actors) if (a.placed && !a.dead && a.atoms) {
      a.len ??= a.atoms.reduce((n, x) => n + (x.atom === "ability" && x.name === 0x18c23237 ? 7 + 11 * this.random() : x.seconds ?? (x.atom === "move_to" ? 3 : 1)), 0);
      const row = this.byKey.get(key), at = (this.now - a.csAt) / 10;
      if (at >= a.len) { this.report(row, { type: "actor_state", generation: a.inc, cookie: a.cookie & 0x7fffffff, pc: a.atoms.length, heartbeat: a.beat, failed: false }); a.atoms = undefined; a.len = undefined; this.say(row.name, `(orders ${a.cookie} done)`); }
      else if (at >= 0.5 && Math.floor(at / 2.5) !== a.beatAt) { a.beatAt = Math.floor(at / 2.5); a.beat = (a.beat ?? 0) + 1; this.report(row, { type: "actor_state", generation: a.inc, cookie: a.cookie & 0x7fffffff, pc: 0, heartbeat: a.beat, failed: false }); }
    }
    this.appear();
    this.carry();
    this.gazes();
    party?.(this);
    for (const s of this.squads.values()) this.squadReport(s);
    // hop-ons: on when their filter names somebody alive
    for (const [key, h] of this.hopOns) {
      const st = h.state; let on = !!st.players;
      if (!on && st.filter) for (const p of this.filters.get(`${st.filter.bundle >>> 0}:${st.filter.typeIndex}`) ?? []) {
        const k = p.item && `${p.item.bundle >>> 0}:${p.item.typeIndex}`;
        const hit = p.kind === "allPlayers" ? true : p.kind === "squadMembers" ? (this.squads.get(k)?.alive.length ?? 0) > 0 : this.actors.has(k) ? this.actors.get(k).placed && !this.actors.get(k).dead : !!this.objects.get(k)?.present;
        if (!p.remove) on ||= hit; else if (p.item && this.byKey.get(k)?.typeId === 58) on &&= !!this.inVolume?.(this.byKey.get(k).name); else if (hit) on = false;
      }
      if (h.stripped) on = false;
      if (!!h.active !== on) { h.active = on; this.say(h.row.name, on ? "(on something)" : "(on nothing)"); this.report(h.row, { type: "hop_on", active: on }); }
    }
    const q = this.queue; this.queue = [];
    for (const m of q) await this.send(m);
    await this.send({ type: "tick", now: this.now });
    // the hard wipe: everyone dead while it is armed; with `wipeOff` they respawn by themselves (D1_AH_HARD_WIPE empty)
    if (this.dead && this.armed) {
      this.deadFor = (this.deadFor ?? 0) + 1;
      if (this.deadFor === 1) { this.say("PARTY", "everyone is dead"); await this.send({ type: "player_died", key: "a" }); }
      if (this.deadFor === 70 && !this.wipeOff) { this.wiped += 1; this.say("HARD WIPE", `number ${this.wiped}`); this.squads.clear(); this.actors.clear(); this.mon?.clear(); this.zones?.clear(); await this.send({ type: "hard_wipe" }); }
      if (this.deadFor === 95) { this.dead = false; this.deadFor = 0; await this.send({ type: "player_respawned", key: "a" }); }
    }
  }
  async run(seconds, party, until) {
    for (let i = 0; i < seconds * 10; i++) { await this.tick(party); if (until?.(this)) return true; }
    return false;
  }
}

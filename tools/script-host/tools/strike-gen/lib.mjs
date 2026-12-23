// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { armScript, isScriptFile } from "./arm.mjs";
import { strikeRules } from "./goto-ends.mjs";
import { fnv1, load } from "./h.mjs";

// the committed scripts: <repo>/ps4/scripts/56578 (this file is <repo>/tools/script-host/tools/strike-gen/lib.mjs)
export const OUT = fileURLToPath(new URL("../../../../ps4/scripts/56578", import.meta.url));
export const HDR = "# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project\n# SPDX-License-Identifier: GPL-2.0-or-later\n";

export function write(file, text) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  const clean = text.replace(/\r/g, "");
  fs.writeFileSync(file, isScriptFile(file) ? strikeRules(file, armScript(clean)) : clean);
}
export const wrap = (text, width = 96) => {
  const out = [];
  for (const para of text.split("\n")) {
    let line = "";
    for (const w of para.split(/\s+/).filter(Boolean)) {
      if ((line + " " + w).trim().length > width) { out.push(line); line = w; } else line = (line + " " + w).trim();
    }
    out.push(line);
  }
  return out;
};
export const comment = (text) => wrap(text).map((l) => (l ? `# ${l}` : "#")).join("\n");

// the content export of one world, indexed by bundle name
export class World {
  constructor(world) {
    this.world = world;
    this.j = load(world);
  }
  bundle(name) {
    // a name (its FNV-1 is the group id) or, for a bundle no name was found for, the group id itself
    const id = typeof name === "number" ? name >>> 0 : fnv1(name);
    const b = this.j.bundles.find((x) => (x.bundle >>> 0) === id);
    if (!b) throw new Error(`no bundle ${name}`);
    return b;
  }
}

// rows of a bundle with array detection
export class Rows {
  constructor(bundle) {
    this.byName = new Map(bundle.rows.map((r) => [r.name, r]));
    this.arrays = new Map(); // base -> count
    for (const r of bundle.rows) {
      const m = /^(.*)\[(\d+)\]$/.exec(r.name);
      if (m) this.arrays.set(m[1], Math.max(this.arrays.get(m[1]) ?? 0, Number(m[2]) + 1));
    }
    this.rows = bundle.rows;
  }
  has(n) { return this.byName.has(n) || this.arrays.has(n); }
  type(n) { return this.byName.get(n)?.typeId ?? this.byName.get(`${n}[0]`)?.typeId; }
  bases(typeId, re) {
    const seen = new Set();
    for (const r of this.rows) {
      if (r.typeId !== typeId || r.name.includes(".")) continue;
      const base = r.name.replace(/\[\d+\]$/, "");
      if (!re || re.test(base)) seen.add(base);
    }
    return [...seen];
  }
}

// an encounter bundle's script
export class Enc {
  constructor(world, bundle, file) {
    this.world = world;
    this.bundle = bundle;
    this.rows = new Rows(world.bundle(bundle));
    this.file = file;
    this.decls = []; // [type, name]
    this.declared = new Set();
    this.bools = [];
  }
  decl(type, name) {
    if (this.declared.has(name)) return name;
    if (!this.rows.has(name)) throw new Error(`${this.bundle}: no row ${name}`);
    this.declared.add(name);
    this.decls.push([type, name]);
    return name;
  }
  sq(...pats) {
    const singles = [], arrays = [];
    for (const p of pats) {
      const names = typeof p === "string" ? [p] : this.rows.bases(1, p);
      if (names.length === 0) throw new Error(`${this.bundle}: nothing matches ${p}`);
      for (const n of names) {
        this.decl("squad", n);
        (this.rows.arrays.has(n) ? arrays : singles).push(n);
      }
    }
    return { singles, arrays };
  }
  list(l) { return `[${l.join(", ")}]`; }
  call(fn, pats) {
    const { singles, arrays } = this.sq(...pats);
    const plain = `${fn}(${this.list(singles)}, ${this.list(arrays)})`;
    if (fn === "squads_dead" || this.noArm) return plain;
    if (this.orders) return this.ordered(fn, singles, arrays) ?? plain;
    // A squad whose name matches a task of the bundle's AI objective is armed with it before it is placed (ours, name match). The
    // lines after the first start with \u0001: build.mjs gives them the indent of the line they sit in.
    const ts = singles.filter((n) => this.taskOf(n)), ta = arrays.filter((n) => this.taskOf(n));
    if (!ts.length && !ta.length) return plain;
    const parts = [];
    const rest = [singles.filter((n) => !ts.includes(n)), arrays.filter((n) => !ta.includes(n))];
    if (rest[0].length || rest[1].length) parts.push(`place_squads(${this.list(rest[0])}, ${this.list(rest[1])})`);
    for (const n of ts) parts.push(`arm_squad(${n})`, `${n}.set_task("${this.taskOf(n)}")  # ours (name match)`, `${n}.place()`);
    for (const n of ta) parts.push(`for sq in ${n}:`, "    arm_squad(sq)", `    sq.set_task("${this.taskOf(n)}")  # ours (name match)`, "    sq.place()");
    if (fn === "fight") parts.push(`sleep_until(squads_dead(${this.list(singles)}, ${this.list(arrays)}))`);
    return parts.join("\n\u0001");
  }
  // The same call for a bundle whose spec names its squads' orders (spec: orders, squad name -> [objective, task] or null; ours): each such
  // squad gets both before it is placed, the others are placed as they are. Null when none has an order.
  ordered(fn, singles, arrays) {
    const orders = singles.map((n) => [n, this.orderOf(n)]).filter(([, o]) => o);
    if (!orders.length) return null;
    const rest = singles.filter((n) => !orders.some(([m]) => m === n));
    const parts = rest.length || arrays.length ? [`place_squads(${this.list(rest)}, ${this.list(arrays)})`] : [];
    for (const [n, [objective, task]] of orders) parts.push(`${n}.set_objective(${objective})`, `${n}.set_task("${task}")`, `${n}.place()`);
    if (fn === "fight") parts.push(`sleep_until(squads_dead(${this.list(singles)}, ${this.list(arrays)}))`);
    return parts.join("\n\u0001");
  }
  // A squad's order by the spec. Its task must be one of the objective's, or the build throws.
  orderOf(name) {
    const order = this.orders(name);
    if (!order) return null;
    const [objective, task] = order;
    const row = this.rows.byName.get(objective);
    const h = /^0x/i.test(task) ? Number(task) >>> 0 : fnv1(task) >>> 0;
    if (row?.typeId !== 3 || !row.tasks?.some((t) => t.name >>> 0 === h)) throw new Error(`${this.bundle}: ${task} of ${name} is not a task of ${objective}`);
    this.decl("objective", objective);
    return order;
  }
  // The bundle's one AI objective (a kind-3 row of its own: no '.', not a phase's pf_ row), or null with none or several. It is only
  // declared when the bundle has squads to point at it.
  objective() {
    if (this._objective !== undefined) return this._objective;
    const os = this.rows.rows.filter((r) => r.typeId === 3 && !r.name.includes(".") && !r.name.startsWith("pf_"));
    this._objective = !this.noArm && os.length === 1 && this.decls.some(([t]) => t === "squad") ? os[0] : null;
    if (this._objective) this.decl("objective", this._objective.name);
    return this._objective;
  }
  // The task of the objective whose name is the FNV-1 of the squad's stem (its name without sq_ and any [i]), as "0x%08X", when
  // exactly one task has it. An entry of this.taskOverrides (squad name -> literal) wins and must be a task of the objective, or
  // the build throws. Null with no objective, no task data in the export, or no match.
  taskOf(name) {
    const o = this._objective ?? this.objective();
    if (!o || !Array.isArray(o.tasks)) return null;
    const names = o.tasks.map((t) => t.name >>> 0);
    const lit = (h) => `0x${(h >>> 0).toString(16).toUpperCase().padStart(8, "0")}`;
    const over = this.taskOverrides?.[name];
    if (over !== undefined) {
      const h = Number(over) >>> 0;
      if (!names.includes(h)) throw new Error(`${this.bundle}: task ${over} of ${name} is not a task of ${o.name}`);
      return lit(h);
    }
    const h = fnv1(name.replace(/\[\d+\]$/, "").replace(/^sq_/, ""));
    return names.filter((n) => n === h).length === 1 ? lit(h) : null;
  }
  // The route doors and gates of the bundle (kind-4 rows named o_door* / o_gate*, bar dummies, devices, chests and cages), declared
  // as objects.
  // `extra` names more door rows (an encounter's own spelling, e.g. o_m3_doors); each must be an object row of the bundle.
  doors(extra = []) {
    const names = this.rows.bases(4, /^o_(door|gate)/).filter((n) => !/_dummy|_device|chest|cage/.test(n));
    for (const n of extra) {
      if (this.rows.type(n) !== 4) throw new Error(`${this.bundle}: ${n} is not an object row`);
      if (!names.includes(n)) names.push(n);
    }
    names.forEach((n) => this.decl("object", n));
    return names;
  }
  F(...p) { return this.call("fight", p); }
  P(...p) { return this.call("place_squads", p); }
  D(...p) { return this.call("squads_dead", p); }
  member(name) { return this.decl("squad_member", name); }
  obj(...names) { names.forEach((n) => this.decl("object", n)); }
  mon(...names) { names.forEach((n) => this.decl("player_monitor", n)); }
  trig(...names) {
    for (const spec of names) {
      const [pt, tv0] = spec.split(":");
      const tv = tv0 ?? pt.replace(/^pt_/, "tv_");
      this.decl("trigger_volume", tv);
      this.decl("player_trigger", pt);
      this.bind ??= new Map();
      this.bind.set(pt, tv);
    }
  }
  emitDecls(extraLines = []) {
    const out = [];
    for (const b of this.bools) out.push(`bool ${b}`);
    for (const [type, name] of this.decls) {
      const n = this.rows.arrays.get(name);
      const t = n ? `static_array<${type}, ${n}>` : type;
      out.push(type === "player_trigger" ? `${t} ${name} bind(${this.bind.get(name)})` : `${t} ${name}`);
    }
    return out.concat(extraLines).join("\n");
  }
}

export const HELPERS = `def place_group(squads):
    for sq in squads:
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
            sq.place()

def place_squads(squads, groups):
    place_group(squads)
    place_arrays(groups)

def group_dead(squads):
    for sq in squads:
        if sq.alive_count() > 0:
            return false
    return true

def arrays_dead(groups):
    for group in groups:
        for sq in group:
            if sq.alive_count() > 0:
                return false
    return true

def squads_dead(squads, groups):
    return group_dead(squads) and arrays_dead(groups)

# Place a group (single squads and arrays of squads) and wait for it to be dead.
def fight(squads, groups):
    place_squads(squads, groups)
    sleep_until(squads_dead(squads, groups))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())`;

// HELPERS with the arming of a placed squad: place_group and place_arrays call arm_squad(sq) before sq.place(). arm_squad points the
// squad at the bundle's one AI objective, or does nothing (objective null: none, or several).
export function armedHelpers(objective, noTasks = false, kit = null) {
  const body = objective ? `    sq.set_objective(${objective.name})${noTasks ? "  # the export holds no task data: no task is set" : ""}` : "    pass";
  const armed = HELPERS.replace("        sq.place()", "        arm_squad(sq)\n        sq.place()").replace("            sq.place()", "            arm_squad(sq)\n            sq.place()");
  return `def arm_squad(sq):\n${body}\n\n${kit ? withKit(armed, kit) : armed}`;
}

// HELPERS with the shared wait on a squad (carry.mjs): the dead checks ask squad_gone() for every squad (every wait starts, none is
// skipped by an earlier one), and a placement is marked (carry_mark) so the never-reported clock counts from it.
export function withKit(text, kit) {
  const dead = (group) => `        if not squad_gone(sq):\n            ${group}ok = false`;
  return `${kit.defs}\n\n${text
    .replace(/^(\s+)sq\.place\(\)$/gm, "$1carry_mark(sq)\n$1sq.place()") // with or without arm_squad before it
    .replace(/def group_dead\(squads\):[\s\S]*?\n\ndef arrays_dead/, `def group_dead(squads):\n    ok = true\n    for sq in squads:\n        if not squad_gone(sq):\n            ok = false\n    return ok\n\ndef arrays_dead`)
    .replace(/def arrays_dead\(groups\):[\s\S]*?\n\ndef squads_dead/, `def arrays_dead(groups):\n    ok = true\n    for group in groups:\n        for sq in group:\n            if not squad_gone(sq):\n                ok = false\n    return ok\n\ndef squads_dead`)
    .replace("def squads_dead(squads, groups):\n    return group_dead(squads) and arrays_dead(groups)", "def squads_dead(squads, groups):\n    a = group_dead(squads)\n    b = arrays_dead(groups)\n    return a and b")}`;
}

// ---- phase side -------------------------------------------------------------
export class Phase {
  constructor(world, bundle, name) {
    this.rows = new Rows(world.bundle(bundle));
    this.name = name;
    this.decls = [];
  }
  has(sub) { return this.rows.byName.has(`${this.name}.${sub}`); }
  // feature flags of an objective row group
  flags(o) {
    return { inc: this.has(`${o}._incoming_sequence`), comp: this.has(`${o}._completion_sequence`), trig: this.has(`${o}._player_trigger`), vol: this.has(`${o}._trigger_volume`), nav: this.has(`${o}._nav_point`) };
  }
}

export const classKey = (f) => `${f.inc ? "i" : ""}${f.comp ? "c" : ""}${f.trig ? "t" : ""}${f.vol ? "v" : ""}`;
// An objective whose export holds the row <objective>._nav_point has a class of its own: the same text plus the nav point member and its calls.
export function classSuffix(f) {
  const k = classKey(f);
  const base = { ic: "objective", ictv: "goto", ict: "goto_area", i: "objective_short", "": "objective_bare" }[k] ?? `objective_${k}`;
  return `${base}${f.loot ? "_loot" : ""}${f.nav ? "_nav" : ""}`;
}

export function objectiveClass(world, f) {
  const cls = `${world}_${classSuffix(f)}`;
  const lines = [HDR.trim(), "#", `# es\\${world}\\${cls}.esu`, "#"];
  const what = [
    "player objective" + (f.inc ? ", its incoming line (sequence)" : "") + (f.comp ? ", its completion line (sequence)" : ""),
    f.trig ? "a player trigger" + (f.vol ? " and its volume" : " with no volume row of its own (the phase binds it to a location row it holds, bind_area)") : "",
    f.nav ? "a navigation point (the waypoint the objective shows while it is active)" : "",
  ].filter(Boolean).join("; ");
  lines.push(comment(`A phase objective as the bundle keeps it (rows <phase>.<objective>._player_objective${f.inc ? ", ._incoming_sequence" : ""}${f.comp ? ", ._completion_sequence" : ""}${f.trig ? ", ._player_trigger" : ""}${f.vol ? " and ._trigger_volume" : ""}${f.nav ? " and ._nav_point" : ""}): ${what}. The phase that owns it decides when it is done. Our name and our order; Bungie's are unknown. Open values: how long a line may hold the objective before it moves on is not known from the rows or any other source; 15 s is our placeholder.`));
  lines.push("");
  lines.push("player_objective _player_objective");
  if (f.inc) lines.push("sequence _incoming_sequence");
  if (f.comp) lines.push("sequence _completion_sequence");
  if (f.vol) lines.push("trigger_volume _trigger_volume");
  if (f.trig) lines.push(f.vol ? "player_trigger _player_trigger bind(_trigger_volume)" : "player_trigger _player_trigger");
  if (f.nav) lines.push("nav_point _nav_point");
  if (f.loot) lines.push("loot _loot  # the row <phase>.<objective>._loot; the client's content decides what drops");
  lines.push("");
  if (f.loot) lines.push("def bind_loot(material):\n    _loot.import_only_bind(material)\n");
  if (f.trig && !f.vol) lines.push("def bind_area(area):\n    _player_trigger.import_only_bind(area)\n");
  lines.push("def announce():");
  if (f.inc) {
    lines.push("    _incoming_sequence.start()", "    _player_objective.set_incoming()", "    sleep_until_timeout(_incoming_sequence.is_done(), 15)  # open value (see above)");
  } else lines.push("    _player_objective.set_incoming()");
  if (f.nav) lines.push("    _player_objective.nav_point_activate(_nav_point)");
  lines.push("    _player_objective.set_active()");
  // the originals' trigger objectives end objective_begin() with _player_trigger.reset(): the host writes the trigger armed and the client reports the party's arrival
  if (f.trig) lines.push("    _player_trigger.reset()");
  lines.push("");
  if (f.trig) lines.push("def reached():\n    return _player_trigger.is_triggered()\n");
  lines.push("def finish():", "    _player_objective.set_complete()");
  if (f.nav) lines.push("    _player_objective.nav_point_clear()");
  if (f.comp) lines.push("    _completion_sequence.start()", "    sleep_until_timeout(_completion_sequence.is_done(), 15)  # open value (see above)");
  lines.push("    _player_objective.clear()");
  return { cls, text: lines.join("\n") + "\n" };
}

export const CARRY_CLASS = (world, what) => `${HDR.trim()}
#
# es\\${world}\\${world}_carry.esu
#
${comment(`A carry prefab as the bundle keeps it (rows <name>.carry_object, .o_receptacle_start, .o_receptacle_end, .interact_object and .carry_holder_filter): the object the party carries, its two receptacles and the object the party uses to pick it up. ${what} The script places the objects and is done once a player has used the interact object (the interactable is bound to it). The carrying itself, the holder filter and the receptacles' effects are not written. Our name for the class.`)}

object carry_object
object o_receptacle_start
object o_receptacle_end
object interact_object
object_filter carry_holder_filter
interactable _use

def user_import():
    _use.import_only_bind(interact_object)

def arm():
    carry_object.create()
    o_receptacle_start.create()
    o_receptacle_end.create()
    interact_object.create()
    _use.enable_all_players()

def used():
    return _use.is_active()
`;

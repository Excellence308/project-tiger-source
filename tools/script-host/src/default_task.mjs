// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// OPT-IN (D1_SCRIPTS_DEFAULT_TASK=1): a default top-level task for a placed squad whose script gave it none.
//
// The 56578 client moves a squad to firing areas only when its squad row carries both the objective reference and a top-level task
// index with that task's influencer; it never picks a task itself. A script says which with set_task(). Most of our scripts call
// set_objective() and never set_task(), so their squads leave the host with task -1 and stand at their spawn. With the knob on, a
// squad change that places bodies (bodies > 0 after none) on a squad that has an objective and no task is given one. THIS IS OURS, a
// stand-in for whatever the original game chose, never the original's choice. A script's own set_task always wins (a change that
// already carries a task is never touched). Rules, in order:
//   known    D1_SCRIPTS_KNOWN_ORDERS: the objective and task the 56578 reference notes place this squad with (known-orders.tsv; needs no
//            other knob). A squad placed there with none (-1) is left as its script placed it: no later rule runs for it. A script
//            that names another objective than the table's falls to the rules below.
//   name     the squad's row name (last dotted part, trailing [i] dropped, a leading sq_ removed; failing that, trailing digits and
//            then a trailing _<letter> stripped one step at a time: _a1 -> _a -> none, 01 -> none) hashes (FNV-1) to a task name of
//            its objective; failing all of those, the same names in the plural (sq_arena_a_trooper_c -> arena_a_troopers).
//   table    D1_SCRIPTS_NEAREST_ORDERS: only for a squad that would get no task without it: the task precomputed from the packages'
//            own positions for this squad on this objective (tools/nearest-orders.mjs). It can also give a squad with no objective one.
//            (Not a rule: "the objective has one task, so take it". Ten squads of known-orders.tsv have that task, but 24 that the
//            rules put on such an objective are placed with none.)
//   nearest  needs positions for the squad's spawn points and for the firing areas of each task's options; picks the task whose areas
//            are nearest the squad's spawn centroid, skipping tasks whose areas cannot hold the squad (sum of max_live < bodies where
//            every option has a limit). The content export carries no positions today, so the host gives no geometry and this rule
//            never fires; it is here so it can once a source for positions exists. No coordinates are invented.
//   first    the objective's lowest-index task with at least one option that names a firing area. An export that has no option data at
//            all (older exports) cannot say, so its task 0 is taken and the log line says so. The session does not use it (first: false):
//            a squad only this rule would settle is left as its script placed it, with neither a task nor a default objective.
//            Where one objective spans several rooms it sent squads to the wrong room: testers saw The Dark Within's wizard and Shrine
//            of Oryx's baron in the first room (14-16 December 2026), and The Ruling House's Wolf Servitor and The Coming War's Taken
//            Knight spawn and then go to another room (17 December). In live captures of the last two those squads carry task -1.
// A squad with no objective at all is left alone, unless D1_SCRIPTS_DEFAULT_OBJECTIVE is on (src/default_objective.mjs): then a placed
// squad whose script gave it no objective is given one first and, whether or not D1_SCRIPTS_DEFAULT_TASK is on, the rules above run on
// it (the objective knob implies the task for the squads it gave an objective to; a squad whose script gave the objective still gets a
// task only with the task knob). Nothing changes when both knobs are off: apply() is not even constructed.

import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { pickObjective } from "./default_objective.mjs";

const nameOfRow = (row) => String(row.name ?? "");

// The squad's own name as a script member would be written: the last dotted part of the row name, [i] dropped, sq_ removed.
export function squadStem(rowName) {
  let s = String(rowName);
  s = s.slice(s.lastIndexOf(".") + 1);
  s = s.replace(/\[\d+\]$/, "");
  return s.replace(/^sq_/, "");
}

// The stem, then progressively shorter names: trailing digits off, else a trailing _<letter> off, until nothing is left.
export function stemCandidates(stem) {
  const out = [];
  let s = stem;
  while (s.length > 0 && !out.includes(s)) {
    out.push(s);
    if (/\d$/.test(s)) s = s.replace(/\d+$/, "");
    else if (/_[A-Za-z]$/.test(s)) s = s.slice(0, -2);
    else if (s.endsWith("_")) s = s.slice(0, -1);
    else break;
  }
  return out;
}

export const defaultTaskEnv = (env = process.env) => (env.D1_SCRIPTS_DEFAULT_TASK ?? "").trim() === "1";

// D1_SCRIPTS_NEAREST_ORDERS: "1" the committed table, else a path; empty or "0" off.
export const NEAREST_ORDERS_TABLE = fileURLToPath(new URL("../../../ps4/fixtures/56578/scripts/nearest-orders.tsv", import.meta.url));
export const nearestOrdersEnv = (env = process.env) => {
  const v = (env.D1_SCRIPTS_NEAREST_ORDERS ?? "").trim();
  if (v === "" || v === "0") return undefined;
  return v === "1" ? NEAREST_ORDERS_TABLE : v;
};

// D1_SCRIPTS_KNOWN_ORDERS=1: the committed table of the orders squads are placed with; one line per squad, -1 = none.
export const KNOWN_ORDERS_TABLE = fileURLToPath(new URL("../../../ps4/fixtures/56578/scripts/known-orders.tsv", import.meta.url));
export const knownOrdersEnv = (env = process.env) => ((env.D1_SCRIPTS_KNOWN_ORDERS ?? "").trim() === "1" ? KNOWN_ORDERS_TABLE : undefined);

// The table's lines (bundle, squad row, objective row, task) as "bundle:squad" -> Map(objective -> task). A squad's first
// line is the objective it gets when nothing else names one.
export function parseOrders(text) {
  const out = new Map();
  for (const line of text.split(/\r?\n/)) {
    if (!/^0x/i.test(line)) continue;
    const [bundle, squad, objective, task] = line.split("\t").map(Number);
    if (![bundle, squad, objective, task].every(Number.isInteger)) throw new Error(`orders table: bad line "${line}"`);
    const key = `${bundle >>> 0}:${squad}`;
    if (!out.has(key)) out.set(key, new Map());
    out.get(key).set(objective, task);
  }
  return out;
}

export const readOrders = (path) => parseOrders(readFileSync(path, "utf8"));

const hex = (n) => `0x${(n >>> 0).toString(16).toUpperCase().padStart(8, "0")}`;
const hasArea = (task) => (task.options ?? []).some((o) => o.firing_area !== undefined && o.firing_area !== null);
const sqDist = (a, b) => a.reduce((sum, v, i) => sum + (v - (b[i] ?? 0)) ** 2, 0);

export function pickNameTask(tasks, rowName, fnv1) {
  const byHash = new Map();
  tasks.forEach((t, i) => {
    if (!byHash.has(t.name >>> 0)) byHash.set(t.name >>> 0, i);
  });
  const cands = stemCandidates(squadStem(rowName));
  for (const cand of [...cands, ...cands.map((c) => `${c}s`)]) {
    const i = byHash.get(fnv1(cand) >>> 0);
    if (i !== undefined) return { index: i, label: cand };
  }
  return undefined;
}

// geometry: { squadCentroid(row) -> number[] | undefined, areaCentre(ref) -> number[] | undefined }
export function pickNearestTask(tasks, row, bodies, geometry) {
  const from = geometry?.squadCentroid?.(row);
  if (!from) return undefined;
  let best;
  tasks.forEach((task, index) => {
    const options = (task.options ?? []).filter((o) => o.firing_area);
    if (options.length === 0) return;
    if (bodies > 0 && options.every((o) => o.max_live >= 0)) {
      const room = options.reduce((sum, o) => sum + o.max_live, 0);
      if (room < bodies) return;
    }
    for (const o of options) {
      const at = geometry.areaCentre?.(o.firing_area);
      if (!at) continue;
      const d = sqDist(from, at);
      if (best === undefined || d < best.d) best = { d, index };
    }
  });
  return best && { index: best.index };
}

export function pickFirstTask(tasks) {
  const at = tasks.findIndex(hasArea);
  if (at >= 0) return { index: at };
  if (tasks.length > 0 && tasks.every((t) => t.options === undefined)) return { index: 0, noOptionData: true };
  return undefined;
}

export class DefaultTask {
  // options: { bundles, types, fnv1, log(text), geometry?, objectiveMode?: "1" | "base", tasks?: false }
  // objectiveMode set: squads with no objective get one (src/default_objective.mjs). tasks false: only a squad given an objective here gets a task.
  // orders: parseOrders() of the nearest-orders table (D1_SCRIPTS_NEAREST_ORDERS), or undefined.
  // known: parseOrders() of the known-orders table (D1_SCRIPTS_KNOWN_ORDERS), or undefined.
  // first false: rule "first" is not used (the session's setting); a squad it would have settled keeps exactly what its script gave it.
  constructor({ bundles, types, fnv1, log, geometry, objectiveMode, tasks = true, first = true, orders, known }) {
    this.orders = orders;
    this.known = known;
    this.first = first;
    this.types = types;
    this.objectiveMode = objectiveMode;
    this.tasksForAll = tasks;
    this.objectivesByBundle = new Map(); // bundle -> objective rows that have tasks
    this.fnv1 = fnv1;
    this.log = log ?? (() => undefined);
    this.geometry = geometry;
    this.rows = new Map();
    for (const tag of bundles) {
      for (const row of tag.rows) {
        if (row.typeId === types.Squad || row.typeId === types.Objective) {
          this.rows.set(`${row.typeId}:${tag.bundle >>> 0}:${row.typeIndex}`, row);
          if (row.typeId === types.Objective && (row.tasks ?? []).length > 0) {
            const at = this.objectivesByBundle.get(tag.bundle >>> 0) ?? [];
            at.push(row);
            this.objectivesByBundle.set(tag.bundle >>> 0, at);
          }
        }
      }
    }
    this.squads = new Map(); // key -> { bodies, wave, given: {task, taskInfluencer} | null, counted }
    this.stats = new Map(); // key -> { name, placements, how, task }: how it last got its task
  }

  stat(key, name) {
    let s = this.stats.get(key);
    if (!s) {
      s = { how: undefined, name, placements: 0, task: undefined };
      this.stats.set(key, s);
    }
    return s;
  }

  // A squad's rows were cleared (hard wipe or phase reset): every squad starts over.
  reset() {
    this.squads.clear();
  }

  // The change to forward: the same object when nothing applies, else a copy carrying the task.
  apply(change) {
    if (change?.kind !== "squad" || !change.state) return change;
    const { item, state } = change;
    const key = `${item.bundle >>> 0}:${item.typeIndex}`;
    const row = this.rows.get(`${this.types.Squad}:${key}`);
    if (!row) return change;
    let mem = this.squads.get(key);
    if (!mem) this.squads.set(key, (mem = { bodies: 0, decided: false, given: undefined, givenObjective: undefined, objDecided: false, wave: undefined }));
    const bodies = state.bodies ?? 0;
    const placing = bodies > 0 && (mem.bodies <= 0 || state.wave !== mem.wave);
    mem.bodies = bodies;
    mem.wave = state.wave;
    if (bodies <= 0) {
      mem.decided = false;
      mem.given = undefined;
      mem.givenObjective = undefined;
      mem.objDecided = false;
      return change;
    }
    const stat = this.stat(key, nameOfRow(row));
    if (placing) {
      stat.placements += 1;
      mem.decided = false;
      mem.given = undefined;
      mem.givenObjective = undefined;
      mem.objDecided = false;
    }
    if (typeof state.task === "number" && state.task >= 0) {
      if (!mem.decided) {
        mem.decided = true;
        stat.how = "script";
        stat.task = state.task;
      }
      return change; // the script's own set_task wins
    }
    const known = this.known?.get(key);
    const settled = known && this.applyKnown(known, change, row, stat, placing);
    if (settled) return settled;
    let objective = state.objective;
    if (objective && mem.givenObjective) {
      // The script named an objective after we gave one: its own wins, and the task is chosen again on it.
      mem.givenObjective = undefined;
      mem.decided = false;
      mem.given = undefined;
    }
    if (objective && !mem.objDecided) {
      mem.objDecided = true;
      stat.objective = "script";
    }
    if (!objective && (this.objectiveMode || this.orders?.has(key))) {
      if (!mem.objDecided) {
        mem.objDecided = true;
        mem.givenObjective = this.chooseObjective(row, item.bundle, stat, this.orders?.get(key));
      }
      objective = mem.givenObjective?.objective;
    }
    if (!objective) {
      if (!mem.decided) stat.how = stat.how === undefined ? "no-objective" : stat.how;
      return change;
    }
    // Table on: a task is chosen per objective, so a script that moves the squad to another gets one chosen again on it.
    const on = `${objective.bundle >>> 0}:${objective.typeIndex}`;
    if ((this.orders || known) && mem.decided && mem.on !== on) {
      mem.decided = false;
      mem.given = undefined;
    }
    mem.on = on;
    // The table names rows of the squad's own bundle only.
    const ordered = objective.bundle >>> 0 === item.bundle >>> 0 ? this.orders?.get(key)?.get(objective.typeIndex) : undefined;
    if (!this.tasksForAll && !mem.givenObjective && ordered === undefined) return change;
    if (!mem.decided) {
      mem.decided = true;
      // The name rule answers wherever it does without the table: for all squads with the task knob, else for those given
      // an objective by the objective knob.
      const named = mem.givenObjective ? mem.givenObjective.named : this.tasksForAll;
      mem.given = mem.givenObjective?.task !== undefined
        ? this.chosen(row, objective, mem.givenObjective.task, mem.givenObjective.label, stat)
        : this.choose(row, objective, bodies, stat, ordered, named);
      // Without rule "first" an objective of ours with no task is not sent either: the squad stays as its script placed it.
      if (!mem.given && !this.first) mem.givenObjective = undefined;
    }
    if (!mem.given && !mem.givenObjective) return change;
    const next = { ...state };
    if (mem.givenObjective) next.objective = mem.givenObjective.objective;
    if (mem.given) {
      next.task = mem.given.task;
      next.taskInfluencer = mem.given.taskInfluencer;
    }
    return { ...change, state: next };
  }

  // Rule "known": the change to forward, or undefined when the script put the squad on another objective than the table's.
  applyKnown(known, change, row, stat, placing) {
    const { item, state } = change;
    const [at, index] = known.entries().next().value;
    if (at < 0 && !state.objective) {
      stat.how = "known";
      if (placing) this.log(`default-task: ${row.name} left as placed (known: placed with no orders)`);
      return change;
    }
    const own = state.objective;
    if (own && (own.bundle >>> 0 !== item.bundle >>> 0 || own.typeIndex !== at)) return undefined;
    const objective = own || { bundle: item.bundle >>> 0, typeId: this.types.Objective, typeIndex: at };
    const obj = this.rows.get(`${this.types.Objective}:${objective.bundle >>> 0}:${at}`);
    const task = obj?.tasks?.[index];
    // An export without the row (not the table's content): the other rules answer.
    if (!obj || (index >= 0 && !task)) return undefined;
    stat.how = "known";
    stat.objective = own ? "script" : "known";
    if (index >= 0) stat.task = index;
    if (placing) this.log(`default-task: ${row.name} -> ${index >= 0 ? `task ${index} "${hex(task.name)}"` : "no task"} (known)`);
    if (index < 0) return own ? change : { ...change, state: { ...state, objective } };
    return { ...change, state: { ...state, objective, task: index, taskInfluencer: task.influencer } };
  }

  // The objective for a squad that has none (mode "1" or "base", or a table entry); logged once per placement.
  // The name rules answer first; with only the table on, their answer counts when the table has a task for it.
  chooseObjective(row, bundle, stat, orders) {
    const objectives = this.objectivesByBundle.get(bundle >>> 0) ?? [];
    let pick = pickObjective({ fnv1: this.fnv1, mode: this.objectiveMode ?? "1", objectives, rowName: row.name });
    if (!pick.objective && orders) {
      const first = orders.keys().next().value;
      const objective = objectives.find((o) => o.typeIndex === first);
      if (objective) pick = { objective, rule: "nearest-area" };
    }
    if (pick.objective && !this.objectiveMode && !orders?.has(pick.objective.typeIndex)) return undefined;
    if (!pick.objective) {
      stat.objective = `open-${pick.open}`;
      this.log(`default-objective: ${row.name} left open (${pick.open})`);
      return undefined;
    }
    stat.objective = pick.rule;
    this.log(`default-objective: ${row.name} -> ${pick.objective.name} (${pick.rule})`);
    return {
      label: pick.label,
      objective: { bundle: bundle >>> 0, typeId: this.types.Objective, typeIndex: pick.objective.typeIndex },
      // Without the table this squad has this objective only when the objective knob's name rules chose it.
      named: Boolean(this.objectiveMode) && pick.rule !== "nearest-area",
      task: this.objectiveMode ? pick.task : undefined,
    };
  }

  // A task the objective rule already named (rule 0): no further choice, the same log line the name rule writes.
  chosen(row, objective, index, label, stat) {
    const obj = this.rows.get(`${this.types.Objective}:${objective.bundle >>> 0}:${objective.typeIndex}`);
    const task = obj.tasks[index];
    stat.how = "name";
    stat.task = index;
    this.log(`default-task: ${row.name} -> task ${index} "${label}" (name)`);
    return { task: index, taskInfluencer: task.influencer };
  }

  // Precedence: the script's own set_task (apply), then the name rule, the table, and the rules after it.
  choose(row, objective, bodies, stat, ordered, named = true) {
    const obj = this.rows.get(`${this.types.Objective}:${objective.bundle >>> 0}:${objective.typeIndex}`);
    const tasks = obj?.tasks ?? [];
    if (tasks.length === 0) {
      stat.how = "none";
      return undefined;
    }
    let hit;
    let rule;
    let label;
    if (named && (hit = pickNameTask(tasks, row.name, this.fnv1))) {
      rule = "name";
      label = hit.label;
    } else if (tasks[ordered]) {
      hit = { index: ordered };
      rule = "nearest, table";
    } else if ((hit = pickNearestTask(tasks, row, bodies, this.geometry))) {
      rule = "nearest";
    } else if (!this.first) {
      this.log(`default-task: ${row.name} left as placed (rule first is off in this world)`);
    } else if ((hit = pickFirstTask(tasks))) {
      rule = hit.noOptionData ? "first, export has no option data" : "first";
    }
    if (!hit) {
      stat.how = "none";
      return undefined;
    }
    const task = tasks[hit.index];
    stat.how = rule.split(",")[0];
    stat.task = hit.index;
    this.log(`default-task: ${row.name} -> task ${hit.index} "${label ?? hex(task.name)}" (${rule})`);
    return { task: hit.index, taskInfluencer: task.influencer };
  }

  // Per-run summary for tools/task-report.mjs: one count per distinct squad placed, by how it got its task.
  summary() {
    const out = { known: 0, name: 0, first: 0, nearest: 0, none: 0, noObjective: [], objective: {}, placed: 0, placements: 0, script: 0 };
    for (const s of this.stats.values()) {
      out.placed += 1;
      out.placements += s.placements;
      // By how the squad last got its objective: script, a default rule, or open-several / open-none (D1_SCRIPTS_DEFAULT_OBJECTIVE).
      if (s.objective) out.objective[s.objective] = (out.objective[s.objective] ?? 0) + 1;
      if (s.how === "no-objective") out.noObjective.push(s.name);
      else if (s.how in out) out[s.how] += 1;
      else out.none += 1;
    }
    return out;
  }
}

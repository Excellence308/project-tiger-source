#!/usr/bin/env node
// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The nearest-orders table (D1_SCRIPTS_NEAREST_ORDERS, src/default_task.mjs): for every squad of build 56578, the task whose
// firing areas are nearest its spawn, per objective of its bundle. THIS IS OURS, a stand-in for the orders the original game
// gave. Read from the owned packages with gibbon; only row indices are written, no positions and no names.
//
//   node tools/script-host/tools/nearest-orders.mjs <packages> [out.tsv]     (D1_TIGER names the tiger checkout)
//
// The rule, per squad:
//   spawn      the squad definition's spawn points, else its spawn volumes' centres; none: no order.
//   areas      a task's areas: every option's firing-area set, entries with flag 0.
//   score      the mean over the spawn positions of the distance to the nearest area polygon (0 inside, z tolerance 2 m).
//   objective  the name rules' answer (src/default_objective.mjs), else the lowest score; two within 3 m are a tie, which
//              goes to the base objective (no own name token), else the lower score. Listed first for the squad.
//   task       among scores within 0.5 m of the best, the one whose mean area centre is nearest the spawn centroid. No
//              line when the best is over 25 m away, or 60 m on an objective the name rules gave: enemies that come out of a hole
//              or a side room start that far from their fight (The Archon Slayer's first room; they stood in the rock).
// Left out: a squad whose cells are all named actors (the scripts drive those themselves), turrets and snipers (by row name:
// they hold where they spawn), ships (strike-gen's transportTest(), or a row name with dropship or skiff), and the activities
// in PLAYS_RIGHT. A boss (boss or ultra as a word in its name) gets a task only within 5 m of its spawn. Every class is read
// from all parts of the dotted row name. The session uses a line only for a squad that would get no task without it.

import { readdirSync, readFileSync, writeFileSync } from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { BUILD, fnv1, hex, loadGibbon } from "../../ps4_setup/d1-worlds.mjs";
import { isTop, ownTokens, pickObjective } from "../src/default_objective.mjs";
import { NEAREST_ORDERS_TABLE } from "../src/default_task.mjs";
import { BundleReader, readScenarios } from "./export-bundles.mjs";
import { transportTest } from "./strike-gen/carry.mjs";

const SQUAD = 1;
const OBJECTIVE = 3;
// Block classes and entry sizes inside a firing-area set host definition.
const AREAS = 0x8080148c;
const SETS = 0x80801330;
const [NEAR_TIE, OBJECTIVE_TIE, TOO_FAR, NAMED_TOO_FAR, BOSS_TOO_FAR, Z_TOLERANCE] = [0.5, 3, 25, 60, 5, 2];
// Activities whose squads play right without the table, so their scripts' bundles get no line.
const PLAYS_RIGHT = {
  act_cosmo_m0_highway: "A Guardian Rises plays as the capture does with its squads as its scripts place them",
};
const SCRIPTS = fileURLToPath(new URL("../../../ps4/scripts/56578/", import.meta.url));

// The content bundles an activity's scripts bind.
export function scriptBundles(activity) {
  const dir = path.join(SCRIPTS, activity, "es");
  const out = new Set();
  for (const file of readdirSync(dir, { recursive: true })) {
    if (!/\.es[up]?$/.test(file)) continue;
    for (const m of readFileSync(path.join(dir, file), "utf8").matchAll(/^@activity_bundle\((?:"([^"]+)"|(0x[0-9a-fA-F]+))\)/gm)) {
      out.add(m[1] ? fnv1(m[1]) >>> 0 : Number(m[2]));
    }
  }
  return out;
}

// Why a squad takes no line, or how far its task may be.
export function squadClass(row) {
  const name = String(row.name);
  const parts = name.split(".");
  if (row.cells?.length > 0 && row.cells.every((n) => n === 0)) return { no: "named actors only" };
  if (/turret|sniper/i.test(name)) return { no: "turret or sniper" };
  if (/dropship|skiff/i.test(name) || parts.some((part) => transportTest()({ ...row, name: part }))) return { no: "ship" };
  const boss = parts.some((part) => /(^|_)(mini|m)?(boss|ultra)(?![a-z])/i.test(part) && !/cloud|trash|add|minion|wave/i.test(part));
  return { tooFar: boss ? BOSS_TOO_FAR : TOO_FAR };
}

const mean = (ps) => [0, 1, 2].map((d) => ps.reduce((s, p) => s + p[d], 0) / ps.length);

// Horizontal distance to an area's floor polygon (0 inside), with the height gap outside its z range.
export function areaDistance(p, a) {
  const q = a.points.length > 2 ? a.points : [a.min, [a.max[0], a.min[1]], a.max, [a.min[0], a.max[1]]];
  let inside = false;
  let best = Infinity;
  for (let i = 0, j = q.length - 1; i < q.length; j = i++) {
    const [x1, y1] = q[j];
    const [x2, y2] = q[i];
    if (y1 > p[1] !== y2 > p[1] && p[0] < ((x2 - x1) * (p[1] - y1)) / (y2 - y1) + x1) inside = !inside;
    const dx = x2 - x1;
    const dy = y2 - y1;
    const t = Math.max(0, Math.min(1, ((p[0] - x1) * dx + (p[1] - y1) * dy) / (dx * dx + dy * dy || 1)));
    best = Math.min(best, Math.hypot(p[0] - x1 - t * dx, p[1] - y1 - t * dy));
  }
  const dz = Math.max(0, a.min[2] - Z_TOLERANCE - p[2], p[2] - a.max[2] - Z_TOLERANCE);
  return Math.hypot(inside ? 0 : best, dz);
}

// The best task of one objective for these spawn positions. areasOf(task) -> [{min,max,points,centre}].
export function nearestTask(tasks, spawn, areasOf) {
  const scored = [];
  tasks.forEach((task, index) => {
    const areas = areasOf(task);
    if (!areas.length) return;
    const score = spawn.reduce((s, p) => s + Math.min(...areas.map((a) => areaDistance(p, a))), 0) / spawn.length;
    scored.push({ index, score, centre: mean(areas.map((a) => a.centre)) });
  });
  if (!scored.length) return undefined;
  const score = Math.min(...scored.map((s) => s.score));
  const from = mean(spawn);
  const d = (s) => Math.hypot(...s.centre.map((v, i) => v - from[i]));
  const near = scored.filter((s) => s.score <= score + NEAR_TIE).sort((a, b) => d(a) - d(b) || a.index - b.index);
  return { index: near[0].index, score };
}

// One squad: the lines [objective row, task] with the squad's own objective first, or { no: why }.
export function squadOrders(row, objectives, spawn, areasOf, tooFar = TOO_FAR) {
  if (!objectives.length) return { no: "no tasked objective" };
  if (!spawn.length) return { no: "no spawn position" };
  const ranked = objectives
    .map((o) => ({ o, best: nearestTask(o.tasks, spawn, areasOf) }))
    .filter((r) => r.best)
    .sort((a, b) => a.best.score - b.best.score || a.o.typeIndex - b.o.typeIndex);
  if (!ranked.length) return { no: "no task areas" };
  const named = pickObjective({ objectives, rowName: row.name, fnv1, mode: "1" }).objective;
  const limit = (o) => (o === named && tooFar === TOO_FAR ? NAMED_TOO_FAR : tooFar);
  let first = named;
  let tie = false;
  if (!first) {
    const near = ranked.filter((r, i) => i === 0 || r.best.score <= Math.min(ranked[0].best.score + OBJECTIVE_TIE, tooFar));
    tie = near.length > 1;
    const top = objectives.filter(isTop);
    const base = ownTokens(top).flatMap((own, i) => (own.size === 0 ? [top[i]] : []));
    first = (near.find((r) => base.includes(r.o)) ?? near[0]).o;
  }
  const lines = ranked
    .filter((r) => r.best.score <= limit(r.o))
    // one beyond the usual limit comes last: a group with a nearer fight keeps that one
    .sort((a, b) => Number(a.best.score > tooFar) - Number(b.best.score > tooFar) || Number(b.o === first) - Number(a.o === first) || a.o.typeIndex - b.o.typeIndex)
    .map((r) => [r.o.typeIndex, r.best.index]);
  const ordered = ranked.some((r) => r.o === first && r.best.score <= limit(r.o));
  if (ordered) return { lines, tie };
  return { lines, no: ranked.some((r) => r.o === first) ? `nearest area over ${limit(first)} m` : "no task areas" };
}

// The host definition's block of `cls`: its entry count and first entry.
function block(host, cls) {
  for (let o = 0; o + 16 <= host.length; o += 8) {
    if (host.readUInt32LE(o + 8) === cls && host.readUInt32LE(o + 12) === 0 && host.readUInt32LE(o + 4) === 0 && host.readUInt32LE(o) > 0) {
      return { n: host.readUInt32LE(o), at: o + 16 };
    }
  }
  return { n: 0, at: 0 };
}

// A relative array at `at`: u64 count, i64 offset.
function array(host, at) {
  const n = Number(host.readBigUInt64LE(at));
  return { n, at: n ? at + 8 + Number(host.readBigInt64LE(at + 8)) + 16 : 0 };
}

const vector = (host, at) => [0, 4, 8].map((i) => host.readFloatLE(at + i));

// One firing-area set host: its areas by row, and each set row's flag-0 areas.
function readFiringAreas(host, into) {
  const rows = [];
  const areas = block(host, AREAS);
  for (let i = 0; i < areas.n; i++) {
    const e = areas.at + i * 128;
    const poly = array(host, e + 48);
    const points = Array.from({ length: poly.n }, (_, k) => vector(host, poly.at + k * 16));
    const min = vector(host, e + 16);
    const max = vector(host, e + 32);
    const centre = points.length ? mean(points) : [0, 1, 2].map((d) => (min[d] + max[d]) / 2);
    rows.push(host.readUInt32LE(e + 8));
    into.areas.set(rows[i], { min, max, points, centre });
  }
  const sets = block(host, SETS);
  for (let i = 0; i < sets.n; i++) {
    const e = sets.at + i * 32;
    const list = array(host, e + 16);
    const own = [];
    for (let k = 0; k < list.n; k++) {
      if (host.readUInt32LE(list.at + k * 8) === 0) own.push(rows[host.readUInt32LE(list.at + k * 8 + 4)]);
    }
    into.sets.set(host.readUInt32LE(e + 8), own);
  }
}

// Every bundle of every world: its rows, firing areas and squad spawn positions, and which worlds load it.
export function readContent(g, set) {
  const reader = new BundleReader(g, set);
  const bundles = new Map();
  for (const world of readScenarios(g, set)) {
    for (const tag of new Set(world.slices.flatMap((s) => s.tags))) {
      const b = reader.bundle(tag);
      if (!b) continue;
      let have = bundles.get(b.bundle);
      const shape = b.rows.map((r) => `${r.typeId}:${r.name}:${r.tasks?.length ?? 0}`).join();
      if (have) {
        have.worlds.add(world.name);
        if (have.shape !== shape) have.conflict = true;
        continue;
      }
      have = { rows: b.rows, shape, worlds: new Set([world.name]), areas: new Map(), sets: new Map(), spawn: new Map() };
      bundles.set(b.bundle, have);
      const def = g.read_definition(set.read_tag(tag), g.s_activity_bundle);
      for (const { host, off } of reader.hosts(def, 4)) {
        const kind = host.readUInt32LE(off.definition - 4);
        if (kind === g.k_firing_area_set_definition_type) {
          readFiringAreas(host, have);
        } else if (kind === g.k_squad_sensor_definition_type) {
          const d = g.read_definition(host.subarray(off.definition), g.s_squad_sensor_host_definition);
          if (d.sensor.bundle >>> 0 !== b.bundle) continue;
          const data = set.try_read_tag(d.squad);
          if (!data) continue;
          const squad = g.read_definition(data, g.s_squad_definition);
          const points = squad.spawn_points.map((p) => [p.x, p.y, p.z]);
          have.spawn.set(d.sensor.index, points.length ? points : squad.spawn_volumes.map((v) => v.position_radius.slice(0, 3)));
        }
      }
    }
  }
  return bundles;
}

// The table's text and, for the report, one record per squad.
export function build(bundles) {
  const lines = [
    "# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project",
    "# SPDX-License-Identifier: GPL-2.0-or-later",
    `# GENERATED by tools/script-host/tools/nearest-orders.mjs from build ${BUILD}; do not edit`,
    "# Ours, not the original scripts' orders: per squad and objective, the task whose firing areas are nearest the squad's",
    "# spawn. A squad's first line is its objective when nothing else names one. Row indices only.",
    "bundle\tsquad\tobjective\ttask",
  ];
  const squads = [];
  const playsRight = new Set(Object.keys(PLAYS_RIGHT).flatMap((a) => [...scriptBundles(a)]));
  for (const [id, b] of [...bundles].sort((x, y) => x[0] - y[0])) {
    // Two row tables under one bundle hash: an index would not say which row, so none is written.
    if (b.conflict) continue;
    const objectives = b.rows.filter((r) => r.typeId === OBJECTIVE && r.tasks?.length);
    const areasOf = (task) => {
      const found = new Set();
      for (const { firing_area: fa } of task.options ?? []) {
        const at = fa && bundles.get(fa.bundle);
        for (const row of at?.sets.get(fa.index) ?? []) if (at.areas.has(row)) found.add(at.areas.get(row));
      }
      return [...found];
    };
    for (const row of b.rows) {
      if (row.typeId !== SQUAD) continue;
      const kind = playsRight.has(id) ? { no: "activity plays right" } : squadClass(row);
      const r = kind.no ? kind : squadOrders(row, objectives, b.spawn.get(row.typeIndex) ?? [], areasOf, kind.tooFar);
      // A squad whose own objective has no order still lists the others: a script may name one of them.
      for (const [objective, task] of r.lines ?? []) lines.push([hex(id), row.typeIndex, objective, task].join("\t"));
      squads.push({ bundle: id, squad: row.typeIndex, worlds: b.worlds, no: r.no, tie: r.tie === true });
    }
  }
  return { text: `${lines.join("\n")}\n`, squads };
}

function report(squads) {
  const count = (list) => {
    const why = {};
    for (const s of list) if (s.no) why[s.no] = (why[s.no] ?? 0) + 1;
    const ordered = list.filter((s) => !s.no).length;
    return `squads ${list.length}, ordered ${ordered}, refused ${list.length - ordered}, ties ${list.filter((s) => s.tie && !s.no).length} ${JSON.stringify(why)}`;
  };
  console.log(`all: ${count(squads)}`);
  const worlds = new Map();
  for (const s of squads) {
    for (const w of s.worlds) {
      if (!worlds.has(w)) worlds.set(w, []);
      worlds.get(w).push(s);
    }
  }
  for (const [w, list] of [...worlds].sort((a, b) => b[1].length - a[1].length).slice(0, 10)) console.log(`${w}: ${count(list)}`);
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const [packages, out = NEAREST_ORDERS_TABLE] = process.argv.slice(2);
  if (!packages) {
    console.error("usage: nearest-orders.mjs <packages> [out.tsv]");
    process.exit(2);
  }
  const g = loadGibbon(process.env.D1_TIGER ?? process.env.D1_TIGER_DIR);
  const { text, squads } = build(readContent(g, g.c_package_set.open_directory(packages)));
  writeFileSync(out, text);
  report(squads);
}

#!/usr/bin/env node
// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// How each squad a mission script places gets its top-level task (D1_SCRIPTS_DEFAULT_TASK, src/default_task.mjs). Every world folder
// under ps4/scripts/56578 is run offline on its content export the way the replay tests run it (from phase 0, the lab assist
// releasing the player-only waits, synthetic), with the default task on, and reported as one row: the distinct squads placed, how
// many got their task from the script (set_task), the known orders, each default rule (name, nearest, first), none, or had no objective at
// all (the script or generator never called set_objective: listed). With --objective 1|base (D1_SCRIPTS_DEFAULT_OBJECTIVE, src/default_objective.mjs)
// a second table counts, per world, the squads whose objective came from the script, from each default rule (task-name, prefab-prefix,
// sole-objective, own-token, and base-objective with "base") and those left open (several candidates / none). Offline, synthetic: nothing
// here says a squad moves in game.
//
//   D1_BUNDLES_DIR=<exports> node tools/task-report.mjs [--scripts DIR] [--seconds 3600] [--assist 20] [--only a,b] [--lines] [--objective 1|base] [--nearest-orders]
//
// D1_BUNDLES_DIR should be an export that carries task options (export-bundles.mjs since #842); on an older one rule `first`
// cannot see firing areas and takes task 0. Names and counts only leave this tool; no script text.

import { existsSync, readdirSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { KNOWN_ORDERS_TABLE, NEAREST_ORDERS_TABLE, readOrders } from "../src/default_task.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
export const SCRIPTS_ROOT = resolve(HERE, "../../../ps4/scripts/56578");
const KINDS = new Set(["squad", "trigger", "interactable", "cinematic", "ready"]);

export function worldFolders(root = SCRIPTS_ROOT) {
  return readdirSync(root, { withFileTypes: true })
    .filter((e) => e.isDirectory() && existsSync(join(root, e.name, "es")))
    .map((e) => e.name)
    .sort();
}

// One world, offline. Returns { error } or { messages, logs, summary, session }.
export async function runWorld({ bs, world, bundlesDir, root = SCRIPTS_ROOT, defaultTask = true, defaultObjective, nearestOrders, knownOrders, seconds = 3600, assistSeconds = 20, incidents }) {
  const path = bundlesPathFor(world, { D1_BUNDLES_DIR: bundlesDir });
  if (!path) return { error: "no content export" };
  let scripts;
  try {
    scripts = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(root, world)), readBundlesFile(path)).scripts;
  } catch (error) {
    return { error: `load: ${error.message}`.slice(0, 160) };
  }
  let session;
  try {
    session = await ActivitySession.create({
      activity: world,
      assist: assistSeconds > 0 ? { kinds: KINDS, seconds: assistSeconds } : undefined,
      bs,
      bundles: readBundlesFile(path),
      defaultObjective,
      defaultTask,
      nearestOrders,
      knownOrders,
      emit: () => undefined,
      incidents: incidents ?? IncidentTable.load(),
      phaseIndex: 0,
      scripts,
    });
  } catch (error) {
    return { error: `create: ${error.message}`.slice(0, 160) };
  }
  const messages = [];
  messages.push(...session.handle({ type: "start" }));
  messages.push(...session.handle({ key: "0", type: "player_spawned" }));
  const ticks = Math.round(seconds * session.tickHz);
  for (let t = 1; t <= ticks; t++) {
    const out = session.handle({ now: t, type: "tick" });
    messages.push(...out);
    if (out.some((m) => m.type === "ended")) break;
  }
  const logs = messages.filter((m) => m.type === "log").map((m) => m.text);
  return { logs, messages, session, summary: session.defaultTask?.summary() };
}

export function table(rows) {
  const lines = [
    "| world | squads placed | task from script | known order | default: name | default: nearest | default: first | none | no objective |",
    "|---|---:|---:|---:|---:|---:|---:|---:|---:|",
  ];
  const sum = { first: 0, known: 0, name: 0, nearest: 0, none: 0, noObjective: 0, placed: 0, script: 0 };
  for (const r of rows) {
    if (r.error) {
      lines.push(`| ${r.world} | not run: ${r.error.replaceAll("|", "/")} | | | | | | |`);
      continue;
    }
    const s = r.summary;
    lines.push(`| ${r.world} | ${s.placed} | ${s.script} | ${s.known} | ${s.name} | ${s.nearest} | ${s.first} | ${s.none} | ${s.noObjective.length} |`);
    for (const k of ["first", "known", "name", "nearest", "none", "placed", "script"]) sum[k] += s[k];
    sum.noObjective += s.noObjective.length;
  }
  lines.push(`| total | ${sum.placed} | ${sum.script} | ${sum.known} | ${sum.name} | ${sum.nearest} | ${sum.first} | ${sum.none} | ${sum.noObjective} |`);
  return lines.join("\n") + "\n";
}

export const OBJECTIVE_RULES = ["script", "task-name", "prefab-prefix", "sole-objective", "own-token", "base-objective", "open-several", "open-none"];

// Per world: squads placed, by how each got its objective (D1_SCRIPTS_DEFAULT_OBJECTIVE). A squad with no objective and no knob is in no column.
export function objectiveTable(rows) {
  const lines = [
    `| world | squads placed | ${OBJECTIVE_RULES.join(" | ")} | no objective left |`,
    `|---|---:|${OBJECTIVE_RULES.map(() => "---:").join("|")}|---:|`,
  ];
  const sum = Object.fromEntries(OBJECTIVE_RULES.map((k) => [k, 0]));
  let placed = 0;
  let left = 0;
  for (const r of rows) {
    if (r.error) continue;
    const o = r.summary.objective ?? {};
    lines.push(`| ${r.world} | ${r.summary.placed} | ${OBJECTIVE_RULES.map((k) => o[k] ?? 0).join(" | ")} | ${r.summary.noObjective.length} |`);
    for (const k of OBJECTIVE_RULES) sum[k] += o[k] ?? 0;
    placed += r.summary.placed;
    left += r.summary.noObjective.length;
  }
  lines.push(`| total | ${placed} | ${OBJECTIVE_RULES.map((k) => sum[k]).join(" | ")} | ${left} |`);
  return lines.join("\n") + "\n";
}

const self = process.argv[1]?.replaceAll("\\", "/");
if (self && import.meta.url.endsWith(self.slice(self.lastIndexOf("/")))) {
  const argv = process.argv.slice(2);
  const opt = (k, d) => (argv.indexOf(k) < 0 ? d : argv[argv.indexOf(k) + 1]);
  const bundlesDir = process.env.D1_BUNDLES_DIR;
  if (!bundlesDir) {
    console.error("usage: D1_BUNDLES_DIR=<exports> task-report.mjs [--scripts DIR] [--seconds N] [--assist N] [--only a,b] [--lines] [--objective 1|base] [--nearest-orders] [--known-orders]");
    process.exit(2);
  }
  const root = opt("--scripts", SCRIPTS_ROOT);
  const only = opt("--only")?.split(",");
  const defaultObjective = opt("--objective");
  const nearestOrders = argv.includes("--nearest-orders") ? readOrders(NEAREST_ORDERS_TABLE) : undefined;
  const knownOrders = argv.includes("--known-orders") ? readOrders(KNOWN_ORDERS_TABLE) : undefined;
  const bs = await loadBullshcript();
  const incidents = IncidentTable.load();
  const rows = [];
  const detail = [];
  for (const world of worldFolders(root)) {
    if (only && !only.includes(world)) continue;
    const r = await runWorld({ assistSeconds: Number(opt("--assist", 20)), bs, bundlesDir, defaultObjective, incidents, knownOrders, nearestOrders, root, seconds: Number(opt("--seconds", 3600)), world });
    rows.push({ world, ...r });
    console.error(`${world}: ${r.error ?? JSON.stringify({ ...r.summary, noObjective: r.summary.noObjective.length })}`);
    if (!r.error) {
      detail.push(`\n## ${world}`);
      if (r.summary.noObjective.length > 0) detail.push(`no objective (${r.summary.noObjective.length}): ${[...new Set(r.summary.noObjective)].join(", ")}`);
      if (argv.includes("--lines")) detail.push(...r.logs.filter((l) => l.startsWith("default-task:") || l.startsWith("default-objective:")));
    }
  }
  process.stdout.write(table(rows) + (defaultObjective ? "\nobjective, by how each placed squad got it (--objective " + defaultObjective + ")\n\n" + objectiveTable(rows) : "") + detail.join("\n") + "\n");
}

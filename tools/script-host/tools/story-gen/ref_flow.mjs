// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
// A flow table for the Venus mission encounters: each encounter is a list of lanes (one thread each), a lane is a list of steps, and
// this file renders the table into scripts. The values in a table (task hashes, gaps, which trigger or kill a step waits on) are the
// ones the 56578 reference notes give; the names, the lane split and the wording are ours.
import { fnv1 } from "../strike-gen/h.mjs";

const hex = (h) => `0x${(h >>> 0).toString(16).toUpperCase().padStart(8, "0")}`;

// The FNV-1 of a task name (or a literal hash), checked against the tasks of the objective row it is for: the build throws if it is not one.
export function taskHash(e, objective, name) {
  const h = typeof name === "number" ? name : fnv1(name);
  const row = e.rows.rows.find((r) => r.typeId === 3 && r.name === objective);
  if (!row?.tasks?.some((t) => (t.name >>> 0) === (h >>> 0))) throw new Error(`${e.bundle}: ${name} is not a task of ${objective}`);
  return hex(h);
}

// The members of a squad array of the bundle ("base[0]", "base[1]", ...).
export function arr(e, base) {
  e.sq(base);
  return Array.from({ length: e.rows.arrays.get(base) }, (_, i) => `${base}[${i}]`);
}

// Steps (a lane is a list of them):
//   5                              wait 5 s
//   "text"                         a script line as it is
//   { put: [squads], task, verb }  send the squads to a task and place them (task null: place only; verb "respawn" to re-place)
//   { set: [squads], task }        change the task of squads already placed
//   { on: "pt_x" }                 wait for a trigger
//   { dead: [squads] }             wait for the squads to be dead (written by name)
//   { cap: n, wait: "expr" }       wait for expr for at most n s (open value, ours)
//   { mark: "flag" }               raise a flag (the flow answers it as is_<flag>())
// objective: the objective row the lane's squads belong to (the flow's default if a step has none of its own).
export function renderStep(e, objective, st) {
  const obj = st.objective ?? objective;
  if (typeof st === "number") return `sleep(${st})`;
  if (typeof st === "string") return st;
  if (st.on) return `sleep_until(${st.on}.is_triggered())`;
  if (st.dead) return `sleep_until(squads_dead([${[...st.dead].sort().join(", ")}], []))`;
  if (st.cap !== undefined) return `sleep_until_timeout(${st.wait}, ${st.cap})  # open value: ours`;
  if (st.mark) return `${st.mark} = true`;
  if (st.set) return st.set.map((q) => `${q}.set_task("${taskHash(e, obj, st.task)}")`).join("\n    ");
  return st.put.map((q) => `${q}.set_objective(${obj})\n    ${st.task === null || st.task === undefined ? "" : `${q}.set_task("${taskHash(e, obj, st.task)}")\n    `}${q}.${st.verb ?? "place"}()`).join("\n    ");
}

// The text of an encounter's flow: `def <entry>()` wakes every lane; each lane is a script <entry>_<n>; each flag a lane raises is declared
// and answered by is_<flag>().
export function flow(e, { entry, objective, lanes }) {
  const flags = [...new Set(lanes.flatMap((l) => l.filter((s) => s.mark).map((s) => s.mark)))];
  for (const f of flags) e.bools.push(`${f} = false`);
  const scripts = lanes.map((steps, i) => `script ${entry}_${i}():\n    ${steps.map((s) => renderStep(e, objective, s)).join("\n    ")}`);
  const wake = lanes.map((_, i) => `    ${entry}_${i}.wake()`).join("\n");
  const answers = flags.map((f) => `def is_${f}():\n    return ${f}`);
  return [`def ${entry}():\n${wake}`, ...scripts, ...answers].join("\n\n");
}

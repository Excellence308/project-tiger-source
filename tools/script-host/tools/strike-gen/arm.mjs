// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Arming player triggers in generated scripts. Every generator's script writer (strike-gen/lib.mjs `write`, ttk-a/lib.mjs
// `write`, and the batch writers that rewrite a file after it) runs `armScript`; the objective class templates
// (`objectiveClass`, ttk-a/common.mjs) carry the same arm in announce(). Worlds with no generator in this folder (the portal
// worlds) are brought in line with `node arm.mjs <scripts folder>`, which applies the same pass in place. The static scan in
// test/arm_tree.test.mjs fails when any committed script bypasses it.
//
// What the restored 56578 scripts do (read in place from the private restored set; the counts below were taken by hand
// from it and cannot be reproduced from this repository):
//   1. An objective that waits on a trigger arms it as it goes active: trigger_bubble_objective and trigger_volume_objective
//      (utility_scripts) end objective_begin() with `_player_trigger.reset()`, and dialog_trigger does the same.
//   2. A beat that waits on a trigger of its own arms it just before the wait (e.g. the mission_touchdown nodes and kickoffs,
//      enc_plains_m01, act_moon_m5_strength's gate). Most encounter waits in the originals carry no arm at all; arming them is
//      our choice, made because the host writes the trigger row armed only on reset().
//   3. A second fire is asked for by arming again after the first (enc_blast_dlc01, enc_strength_m3): only where the script
//      wants another fire. Waiting again on a trigger that already fired is not re-armed.
// The host writes the trigger row armed on reset() (incident_natives.armTrigger) and the client fires it once per arm, so a
// wait on a trigger nobody armed never sees the party arrive. `armTriggerWaits` puts `<trigger>.reset()` on the line before the
// first `sleep_until(...)` / `sleep_until_timeout(...)` that reads a trigger the file declares, once per trigger per file.
//
// A trigger read only inside a polled `def` is armed as the activity starts (`armPolledTriggers`).
//
// Known gap: a trigger waited on in two threads of
// one file is armed only at its first textual wait.

import { readFileSync, readdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { fileURLToPath } from "node:url";

const ARM_RE = /^(\s*)sleep_until(?:_timeout)?\(/;

export function armTriggerWaits(text) {
  const declared = new Set([...text.matchAll(/^player_trigger[ \t]+(\w+)/gm)].map((m) => m[1]));
  if (declared.size === 0) return text;
  // a script that already arms one keeps its own call
  const armed = new Set([...text.matchAll(/^\s*(\w+)\.reset\(\)/gm)].map((m) => m[1]));
  const out = [];
  for (const line of text.split("\n")) {
    const m = ARM_RE.exec(line);
    if (m) {
      for (const [, name] of line.matchAll(/\b(\w+)\.is_triggered\(\)/g)) {
        if (declared.has(name) && !armed.has(name)) {
          out.push(`${m[1]}${name}.reset()`);
          armed.add(name);
        }
      }
    }
    out.push(line);
  }
  return out.join("\n");
}

// A thread that waits on one spot after another arms them all in front of the first wait: a client fires a trigger only while it is armed, so
// a party that had run through the next spot while the fight before it went on was never seen there, and the step waited for ever. A fire
// is kept until the next reset(). Ours. An arm with a comment of its own stays where it is.
export function armChains(text) {
  return text.split(/^(?=\S)/m).map((block) => {
    if (!/^(?:script|def) /.test(block)) return block;
    const arms = [...block.matchAll(/^    (\w+)\.reset\(\)\n(?=    sleep_until\(\1\.is_triggered\(\)\))/gm)];
    if (arms.length < 2) return block;
    const later = arms.slice(1).map((m) => m[0]);
    for (const l of later) if (block.split(l).length !== 2) return block; // armed more than once: it wants another fire
    return later.reduce((b, l) => b.replace(l, ""), block).replace(arms[0][0], arms[0][0] + later.join(""));
  }).join("");
}

// An objective class that binds `_player_trigger` arms it first in announce() (rule 1, but in front of the wait
// for the incoming line, which is ours: whoever runs through the spot while it plays has arrived).
export function armObjectiveClass(text) {
  if (!/^player_trigger[ \t]+_player_trigger\b/m.test(text) || !/^def announce\(\):/m.test(text)) return text;
  const lines = text.split("\n");
  const at = lines.findIndex((l) => /^def announce\(\):/.test(l));
  let end = lines.findIndex((l, i) => i > at && /^\S/.test(l));
  if (end < 0) end = lines.length;
  if (lines.slice(at, end).some((l) => /^\s+_player_trigger\.reset\(\)/.test(l))) return text;
  let set = -1;
  for (let i = at; i < end; i++) if (/^\s+_player_objective\.set_active\(\)/.test(lines[i])) set = i;
  if (set < 0) return text;
  lines.splice(at + 1, 0, lines[set].replace(/_player_objective\.set_active\(\)/, "_player_trigger.reset()"));
  return lines.join("\n");
}

// A trigger read only inside a `def` (`return pt.is_triggered()`), which the scripts poll: a reset() there would arm it again on
// every poll, so a bundle arms it once, as the activity starts.
export function armPolledTriggers(text) {
  if (/^# es\\.*\.esu$/m.test(text)) return text; // a class: who uses it arms it
  const armed = new Set([...text.matchAll(/^\s*(\w+)\.reset(?:_for_new_entry)?\(\)/gm)].map((m) => m[1]));
  const code = text.replace(/#.*/g, "");
  const names = [...text.matchAll(/^player_trigger[ \t]+(\w+)/gm)].map((m) => m[1])
    .filter((n) => !armed.has(n) && n !== "_player_trigger" && new RegExp(`\\b${n}\\.is_triggered\\(\\)`).test(code));
  if (!names.length) return text;
  return `${text.replace(/\n*$/, "\n")}\n# read in a def, so armed once here\n@startup()\nscript arm_polled_triggers():\n${names.map((n) => `    ${n}.reset()\n`).join("")}`;
}

export const armScript = (text) => armPolledTriggers(armChains(armTriggerWaits(armObjectiveClass(text))));

export const isScriptFile = (file) => /\.(es|esp|esu)$/.test(file);

function* walk(dir) {
  for (const e of readdirSync(dir, { withFileTypes: true })) {
    const p = join(dir, e.name);
    if (e.isDirectory()) yield* walk(p);
    else if (isScriptFile(e.name)) yield p;
  }
}

// node arm.mjs <scripts folder>: the pass in place, over every .es/.esp/.esu under it; prints the files changed.
if (process.argv[1] === fileURLToPath(import.meta.url) && process.argv[2]) {
  for (const file of walk(process.argv[2])) {
    const text = readFileSync(file, "utf8");
    const next = armScript(text);
    if (next !== text) {
      writeFileSync(file, next);
      console.log(file);
    }
  }
}

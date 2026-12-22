// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Sidecar squad queries and stubs for natives the 56578 scripts call that
// BullShcript's 01.29 host does not answer. Each stub stands in for a verb
// whose 56578 behaviour is unknown. A stub command
// does nothing and answers true (as BullShcript's own fallback does), a
// predicate answers false so the script holds where it is. Every call logs
// `stub56578 <path>:<verb>`, so a run says which stubs it leaned on.
//
// Registered into BullShcript's bound-object verb table (MIT) as an
// extension; nothing in the checkout is modified. A verb BullShcript already
// has is never replaced.

import { readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";

// The verb table is shared. Each runtime has its own writer and report history.
const reportsByWriter = new WeakMap();
// The lab assist's own answers, kept apart so the real history stays clean (see Assist).
const assistByWriter = new WeakMap();
const SQUAD_QUERIES = ["has_report", "was_reported_alive"];
// What the generated squad waits (tools/strike-gen/carry.mjs) read besides the two queries: per writer, the squads' reported-at-0 times, the
// world's "a squad has been reported alive" flag and the script clock.
const waitStateByWriter = new WeakMap();

export function bindSquadReports(runtime, reports, itemKey, assistReports, waitState) {
  const { writer } = runtime;
  reportsByWriter.set(writer, reports);
  if (waitState) waitStateByWriter.set(writer, { ...waitState, now: () => runtime.now });
  if (assistReports) assistByWriter.set(writer, assistReports);
  // The emitted state only stamps placedAt when bodies increase. Observe this
  // writer's placement calls so a second place() of the same roster resets too.
  // A respawn with no missing members makes no write. A drop that keeps its
  // survivors sets carried without starting a new wave.
  const bodies = writer.bodies.bind(writer);
  writer.bodies = (row, count, change) => {
    if (count > 0 && (!change?.carried || change.wave !== undefined)) {
      reports.delete(itemKey(row.bundle, row.typeIndex));
      assistReports?.delete(itemKey(row.bundle, row.typeIndex));
      waitState?.down.delete(itemKey(row.bundle, row.typeIndex));
      waitState?.stateOnly?.delete(itemKey(row.bundle, row.typeIndex));
    }
    return bodies(row, count, change);
  };
}

// The verbs, with what they answer and what is known. From the coverage
// report (tools/coverage.mjs): each was called by a 56578 activity and
// answered by nobody.
export const STUB_VERBS = Object.freeze({
  // Utility archetypes call it on their trigger volume at load time.
  // Command; no 56578 effect known (the name suggests it drops the volume's
  // slice-set assignment).
  import_only_clear_slice_set_assignment: {
    answer: true,
    why: "load-time wiring, effect unknown",
  },
});

// Per verb table (one per BullShcript checkout): the names registered and
// where their calls are logged. The table is a module singleton, so this is
// too; the latest session's log receives the calls.
const installs = new Map();

// Register queries and stubs once per verb table. Return only the stub names
// for diagnostics. A verb the table already has is left to it.
export function installNatives56578(bs, log) {
  let entry = installs.get(bs.nativeRegistry);
  if (!entry) {
    entry = { log, names: new Set() };
    installs.set(bs.nativeRegistry, entry);
    for (const verb of SQUAD_QUERIES) {
      if (bs.nativeRegistry.lookup(verb)) continue;
      bs.nativeRegistry.verb(verb, (self) => {
        if (self.row?.typeId !== self.types.Squad) return false;
        const key = bs.api.itemKey(self.row.bundle, self.row.typeIndex);
        const history = reportsByWriter.get(self.writer)?.get(key);
        // A real client report wins; the lab assist answers only where there is none.
        const synthetic = history === undefined && assistByWriter.get(self.writer)?.has(key) === true;
        const answer = synthetic || (verb === "has_report" ? history !== undefined : history === true);
        self.writer.notePoll(`${key}:${verb}`, `squad ${key}:${verb}() -> ${answer}${synthetic ? " (assist)" : ""}`);
        return answer;
      });
    }
    // #1290 Queen's Ransom can capture the captain while his squad still stands.
    if (!bs.nativeRegistry.lookup("capture_enabled")) {
      bs.nativeRegistry.verb("capture_enabled", () => process.env.D1_SCRIPTS_SKOLAS_CAPTURE === "1");
    }
    // held_down(seconds): the client reported the squad alive and then reported its count at 0, and that has held for `seconds`
    // (a count above 0 since then ends it; a new placement of the squad drops it). The host measures it from the client's own reports.
    if (!bs.nativeRegistry.lookup("held_down")) {
      bs.nativeRegistry.verb("held_down", (self, args) => {
        if (self.row?.typeId !== self.types.Squad) return false;
        const key = bs.api.itemKey(self.row.bundle, self.row.typeIndex);
        const state = waitStateByWriter.get(self.writer);
        const at = state?.down.get(key);
        const need = Number(Array.isArray(args) ? args[0] : args) || 0;
        const answer = at !== undefined && state.now() - at >= need;
        self.writer.notePoll(`${key}:held_down`, `squad ${key}:held_down(${need}) -> ${answer}`);
        return answer;
      });
    }
    // reports_flowing(): some squad of this world has been reported alive by the client (a hard wipe starts the world again). Proof that
    // the client's squad reports reach the host: a squad nobody ever reports is not then the same as a squad that is simply not reported.
    if (!bs.nativeRegistry.lookup("reports_flowing")) {
      bs.nativeRegistry.verb("reports_flowing", (self) => {
        if (self.row?.typeId !== self.types.Squad) return false;
        return waitStateByWriter.get(self.writer)?.flow.on === true;
      });
    }
    // was_entered(): a player monitor the client has reported anyone in since the mission started (a hard wipe forgets it).
    // test_any_inside() is who is in it now, so a wait armed after the party ran through would never end.
    if (!bs.nativeRegistry.lookup("was_entered")) {
      bs.nativeRegistry.verb("was_entered", (self) => {
        if (self.row?.typeId !== self.types.PlayerMonitor) return false;
        const key = bs.api.itemKey(self.row.bundle, self.row.typeIndex);
        const answer = waitStateByWriter.get(self.writer)?.entered.has(key) === true;
        self.writer.notePoll(`${key}:was_entered`, `monitor ${key}:was_entered() -> ${answer}`);
        return answer;
      });
    }
    for (const [verb, { answer, why }] of Object.entries(STUB_VERBS)) {
      if (bs.nativeRegistry.lookup(verb)) {
        continue;
      }
      bs.nativeRegistry.verb(verb, (self, _args, method) => {
        entry.log(`stub56578 ${self.path}:${method} -> ${String(answer)} (${why})`);
        return answer;
      });
      entry.names.add(verb);
    }
  }
  entry.log = log;
  return entry.names;
}

// Row types whose verbs BullShcript answers per row type (rowVerb), which
// the verb table cannot list: a static check skips them.
const ROW_VERB_TYPES = new Set(["lifetime", "loot", "passenger", "scoreboard"]);
// The orders a command_script block takes, as BullShcript's command_script.ts
// builds them (names only).
const COMMAND_SCRIPT_ORDERS = new Set([
  "ability", "clear", "face", "follow_path", "move_to", "point_targeted_ability",
  "scripted_sequence", "set_channel_scalar", "set_flag", "sleep", "snap_to",
  "terminate_delay", "terminate_immediate",
]);
const COMMAND_SCRIPT_TYPES = new Set(["c_command_script", "command_script"]);
// The verbs BullShcript's encounter manager object answers in its own
// dispatcher (scheduling_threads.ts encounterManager), which the verb table
// does not list either. The ambient bundles that content loads call them.
const MANAGER_VERBS = new Set([
  "add_ambient_encounter", "add_exclusion", "add_unmanaged_encounter", "suppress_encounter",
]);
const MANAGER_TYPES = new Set(["encounter_manager"]);
const ARRAY_OF = /^(?:static|dynamic)_array<\s*([A-Za-z_]\w*)/;

// Every verb a set of scripts calls on a native-typed member (self.<field>:
// verb()) that BullShcript's verb table does not have: what a run could hit
// that nothing answers. `nativeTypes` is the set of native spellings.
// Returns [{method, type, calls, files}], by method.
export function staticMissingNatives(bs, scripts, paths) {
  const shape = bs.shape;
  const nativeTypes = new Set(bs.api.NATIVE_TYPES.map((t) => t.spelling));
  // A verb some script defines (a def or thread) is the script's, reached
  // through a handle: encounter_handle.boss_is_dead() and the like.
  const scriptDefined = new Set();
  for (const decl of scripts.compiled.decls) {
    for (const m of decl.schema?.members ?? []) {
      if (m.kind === "method" || m.kind === "thread") scriptDefined.add(m.name);
    }
  }
  const found = new Map();
  for (const path of paths) {
    for (const decl of scripts.declsByPath.get(path) ?? []) {
      if (!decl.chunk) continue;
      const types = new Map(
        (decl.schema?.members ?? []).map((m) => [m.name, ARRAY_OF.exec(m.type)?.[1] ?? m.type])
      );
      const chunk = bs.api.readBytecode(decl.chunk, path);
      for (const [field, methods] of shape.fieldMethodCalls(chunk)) {
        const type = types.get(field);
        if (!type || !nativeTypes.has(type) || type === "thread" || ROW_VERB_TYPES.has(type)) {
          continue;
        }
        for (const method of methods) {
          if (MANAGER_TYPES.has(type) && MANAGER_VERBS.has(method)) continue;
          if (COMMAND_SCRIPT_TYPES.has(type) ? COMMAND_SCRIPT_ORDERS.has(method) : scriptDefined.has(method)) {
            continue;
          }
          const stubbed = installs.get(bs.nativeRegistry)?.names.has(method) === true;
          if (bs.nativeRegistry.lookup(method) && !stubbed) continue;
          const entry = found.get(method) ?? { files: new Set(), method, stubbed, types: new Set() };
          entry.files.add(path);
          entry.types.add(type);
          found.set(method, entry);
        }
      }
    }
  }
  return [...found.values()]
    .map((e) => ({ files: e.files.size, method: e.method, stubbed: e.stubbed, types: [...e.types].sort() }))
    .sort((a, b) => a.method.localeCompare(b.method));
}

// Every name BullShcript's host answers somewhere, read off its built
// output: verb registrations and the string cases its dispatchers switch on
// (library methods, thread verbs, command-script orders, row verbs), plus
// its builtins and native base members. Generous on purpose: a name counts
// as answered if any receiver answers it.
let answeredCache;
export function answeredNames(bs) {
  if (answeredCache?.dir === bs.dir) return answeredCache.names;
  const names = new Set(SQUAD_QUERIES);
  const walk = (dir) => {
    for (const entry of readdirSync(dir, { withFileTypes: true })) {
      const path = join(dir, entry.name);
      if (entry.isDirectory()) {
        walk(path);
      } else if (path.endsWith(".js")) {
        const text = readFileSync(path, "utf8");
        for (const m of text.matchAll(/(?:case |=== |verb\(|\[)\s*"([a-z_][a-z0-9_]*)"/g)) {
          names.add(m[1]);
        }
        for (const m of text.matchAll(/verb\(\s*\[([^\]]*)\]/g)) {
          for (const n of m[1].matchAll(/"([a-z_][a-z0-9_]*)"/g)) names.add(n[1]);
        }
      }
    }
  };
  walk(join(bs.dir, "dist/host"));
  walk(join(bs.dir, "dist/hks/env"));
  const api = bs.api;
  for (const n of [...api.BUILTINS, ...api.NATIVE_BASE_METHODS, ...api.NATIVE_DELEGATES]) {
    names.add(n);
  }
  for (const base of api.NATIVE_BASES) for (const n of base.members) names.add(n);
  answeredCache = { dir: bs.dir, names };
  return names;
}

// Method-call names (`.name(`) in a set of script files that no script
// defines and BullShcript answers nowhere, with how many files call each.
// Reads the sources locally; only names leave.
export function unansweredByName(bs, scripts, paths) {
  const answered = answeredNames(bs);
  const defined = new Set();
  for (const decl of scripts.compiled.decls) {
    defined.add(decl.name);
    for (const m of decl.schema?.members ?? []) defined.add(m.name);
  }
  const found = new Map();
  for (const path of paths) {
    const text = scripts.byPath.get(path)?.text ?? "";
    for (const m of text.replace(/#.*$/gm, "").matchAll(/\.([a-z_][a-z0-9_]*)\s*\(/g)) {
      const name = m[1];
      if (answered.has(name) || defined.has(name)) continue;
      const entry = found.get(name) ?? { calls: 0, files: new Set() };
      entry.calls += 1;
      entry.files.add(path);
      found.set(name, entry);
    }
  }
  return [...found].map(([method, e]) => ({ calls: e.calls, files: e.files.size, method }));
}

// A runtime log line saying nothing answered a native, as BullShcript writes
// them: `<path>:<verb>(<args>) (unbound…)` or `(unknown, false)`.
const UNANSWERED =
  /^lua (.*?):([A-Za-z_]\w*)\((.*)\) \((unbound[^,)]*|unknown)(?:, [^)]*)?\)$/;

export function missingNativeOf(line) {
  const match = UNANSWERED.exec(line);
  if (!match) {
    return;
  }
  return { method: match[2], on: match[1], why: match[4] };
}

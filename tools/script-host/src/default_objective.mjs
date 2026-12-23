// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// OPT-IN (D1_SCRIPTS_DEFAULT_OBJECTIVE=1 | base): a default AI objective for a placed squad whose script gave it none. THIS IS OURS, a
// stand-in for the link the original game made implicitly; the content export carries no squad -> objective reference, so the link is
// derived from names (offline analysis of the 56578 exports, 3,511 unlinked squad rows). A script's own set_objective always wins.
// Scope is the squad row's own bundle, and only objectives that have tasks (an objective without tasks gives a squad nothing to do).
// Rules, in order, first hit wins (src/default_task.mjs then gives the task; rule 0 names the task itself):
//   task-name        an objective of the bundle has a task whose name is FNV-1 of the squad's stem (leading sq_ removed, a trailing
//                    _squadNN stripped, then trailing digits / a trailing _<letter> stripped one step at a time) or, failing that, of
//                    one of those in the plural; exactly one objective.
//   prefab-prefix    the squad row's dotted prefix (sp_x.sq_y -> sp_x) is an objective's dotted prefix; exactly one objective.
//   sole-objective   the bundle has exactly one top-level objective (no '.', not pf_*).
//   own-token        among two or more top-level objectives, the ones whose own name tokens (tokens every top-level objective shares
//                    removed; sq/obj/wave numbers and the like dropped; wave0 and w0 unified) all occur in the squad's name; one hit, or
//                    the one with the most own tokens when several hit.
//   base-objective   (mode "base" only; weak, wrong in 13 of 14 offline disagreements with an exact task name) no token matched and
//                    exactly one top-level objective has no own token.
// A squad no rule settles is left open: "several" if some rule found more than one candidate, else "none".

export const defaultObjectiveEnv = (env = process.env) => {
  const v = (env.D1_SCRIPTS_DEFAULT_OBJECTIVE ?? "").trim().toLowerCase();
  return v === "1" || v === "base" ? v : undefined;
};

const GENERIC = new Set(["obj", "o", "amb", "objective", "sq", "pf", "squad", "squads", "ai", "enemy"]);

// The last dotted part of a row name, [i] dropped.
const lastPart = (name) => String(name).slice(String(name).lastIndexOf(".") + 1).replace(/\[\d+\]$/, "");
export const prefixOf = (name) => (String(name).includes(".") ? String(name).slice(0, String(name).lastIndexOf(".")) : "");

export function tokens(text) {
  const out = [];
  for (let t of String(text).split(/[_\W]+/)) {
    if (!t || GENERIC.has(t) || /^m\d+$/.test(t)) continue;
    t = t.replace(/^wave(\d+)$/, "w$1");
    if (!/^w\d+$/.test(t)) t = t.replace(/\d+$/, "");
    if (t && !GENERIC.has(t)) out.push(t);
  }
  return out;
}

// The squad's stem as the task-name rule reads it: [i] and the dotted prefix dropped, a leading [_]sq_ removed.
export const stemOf = (name) => lastPart(name).replace(/^_?sq_/, "");

// The stem, a trailing _squadNN stripped when there is one, then digits / a trailing _<letter> off one step at a time.
export function objectiveStemCandidates(stem) {
  const out = [];
  let s = stem;
  const noSquad = s.replace(/_?squad\d*$/, "");
  if (noSquad && noSquad !== s) s = noSquad;
  while (s && !out.includes(s)) {
    out.push(s);
    if (/\d$/.test(s)) s = s.replace(/\d+$/, "");
    else if (/_[A-Za-z]$/.test(s)) s = s.slice(0, -2);
    else break;
  }
  return out;
}

// Per top-level objective, its own name tokens: the ones every top-level objective shares removed. None = the base objective.
export function ownTokens(top) {
  const toks = top.map((o) => new Set(tokens(lastPart(o.name))));
  let common = new Set(toks[0]);
  for (const s of toks) common = new Set([...common].filter((t) => s.has(t)));
  return toks.map((s) => new Set([...s].filter((t) => !common.has(t))));
}

export const isTop = (o) => !o.name.includes(".") && !o.name.startsWith("pf_");

// objectives: the rows (typeId Objective, with a non-empty tasks) of the squad's bundle. mode: "1" | "base".
// Returns { objective: row, rule, task?: index } or { open: "several" | "none" }.
export function pickObjective({ objectives, rowName, fnv1, mode }) {
  if (objectives.length === 0) return { open: "none" };
  let several = false;
  const stems = objectiveStemCandidates(stemOf(rowName));
  // The exact names settle it when any objective has one; only then the plural, as pickNameTask.
  for (const cands of [stems, stems.map((c) => `${c}s`)]) {
    const hashes = cands.map((c) => fnv1(c) >>> 0);
    const named = objectives.filter((o) => o.tasks.some((t) => hashes.includes(t.name >>> 0)));
    if (named.length === 1) {
      const o = named[0];
      for (const h of hashes) {
        const at = o.tasks.findIndex((t) => (t.name >>> 0) === h);
        if (at >= 0) return { label: cands[hashes.indexOf(h)], objective: o, rule: "task-name", task: at };
      }
    }
    if (named.length > 1) {
      several = true;
      break;
    }
  }
  const pf = prefixOf(rowName);
  if (pf) {
    const same = objectives.filter((o) => prefixOf(o.name) === pf);
    if (same.length === 1) return { objective: same[0], rule: "prefab-prefix" };
    if (same.length > 1) several = true;
  }
  const top = objectives.filter(isTop);
  if (top.length === 1) return { objective: top[0], rule: "sole-objective" };
  if (top.length >= 2) {
    const own = ownTokens(top);
    const squadToks = new Set(tokens(lastPart(rowName)));
    const hits = [];
    own.forEach((s, i) => {
      if (s.size > 0 && [...s].every((t) => squadToks.has(t))) hits.push(i);
    });
    if (hits.length === 1) return { objective: top[hits[0]], rule: "own-token" };
    if (hits.length > 1) {
      const most = Math.max(...hits.map((i) => own[i].size));
      const best = hits.filter((i) => own[i].size === most);
      if (best.length === 1) return { objective: top[best[0]], rule: "own-token" };
      return { open: "several" };
    }
    if (mode === "base") {
      const base = own.map((s, i) => (s.size === 0 ? i : -1)).filter((i) => i >= 0);
      if (base.length === 1) return { objective: top[base[0]], rule: "base-objective" };
      if (base.length > 1) several = true;
    }
  }
  return { open: several ? "several" : "none" };
}

// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Plays the dialogue, sounds and music of the original at their cues (sequences.tsv: one line per recorded sequence row and
// operation, with the event it follows or why it is left out). Each cue is a small script of its own, in the class file that
// declares the event's handle, waiting for what our scripts already ask of that handle. The mission never waits on one, a cue
// orders nothing but sequences, and a row any of our scripts already names gets none. A cue asks with cue_start(), cue_stop()
// and cue_mask(), which the host (src/natives56578.mjs, bindCues) does once a run and keeps through a hard wipe; its threads
// are not paused with their bundle, so nothing is said late by whoever comes back to an area. Every generator calls applySequences() last; it also edits the hand-written worlds. It
// removes what it wrote before (the lines marked below and the files marked as its own) and writes it again.

import { existsSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { fnv1 } from "./h.mjs";

const SCRIPTS = fileURLToPath(new URL("../../../../ps4/scripts/56578", import.meta.url));
const HDR = "# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project\n# SPDX-License-Identifier: GPL-2.0-or-later\n";
export const TAG = "  # recorded sequences";
export const OPEN = "# recorded sequences (tools/strike-gen/sequences.tsv)";
export const CLOSE = "# end of recorded sequences";
const OWN = "# This file is written by tools/strike-gen/sequences.mjs.";
export const COLUMNS = ["world", "bundle", "row", "op", "event", "event_row", "delay", "recordings", "left_out"];

export function lines(file = fileURLToPath(new URL("sequences.tsv", import.meta.url))) {
  return readFileSync(file, "utf8").replace(/\r/g, "").split("\n").filter((l) => l && !l.startsWith("#")).slice(1)
    .map((l) => Object.fromEntries(l.split("\t").map((v, i) => [COLUMNS[i], v])));
}

// the text without what this writer put into it
const strip = (text) => text
  .replace(new RegExp(`\\n*^${OPEN.replace(/[()]/g, "\\$&")}\\n[\\s\\S]*?^${CLOSE}\\n?`, "gm"), "\n")
  .split("\n").filter((l) => !l.endsWith(TAG)).join("\n");

const base = (part) => part.replace(/\[.*$/, "");

function parse(file, text) {
  const members = new Map();
  const defs = new Map();
  let def;
  for (const line of text.split("\n")) {
    const code = line.split("#")[0].trimEnd();
    const head = /^(?:def|script)\s+(\w+)\(/.exec(code);
    if (head) { def = []; defs.set(head[1], def); continue; }
    if (/^\s/.test(code)) { def?.push(code.trim()); continue; }
    if (code) def = undefined;
    const array = /^(?:static|dynamic)_array<\s*(\w+)[^>]*>\s+(\w+)/.exec(code);
    const decl = array ?? /^(\w+)\s+(\w+)(?:\s|$)/.exec(code);
    if (decl) members.set(decl[2], { type: decl[1] });
  }
  const id = /^@activity_bundle\(\s*(0x[0-9a-fA-F]+|"[^"]+")/m.exec(text)?.[1];
  return {
    file, text, members, defs, stem: path.basename(file).replace(/\.es[pu]?$/, ""), ext: path.extname(file).slice(1),
    bundle: id === undefined ? undefined : id.startsWith("0x") ? Number(id) >>> 0 : fnv1(id.slice(1, -1)),
  };
}

const walk = (dir) => readdirSync(dir, { withFileTypes: true }).flatMap((e) => (e.isDirectory() ? walk(path.join(dir, e.name)) : [path.join(dir, e.name)]));

// One folder of scripts (a world's variant), as it stands without this writer's work.
export class Variant {
  constructor(top, variant) {
    this.top = top;
    this.name = variant;
    this.files = new Map();
    this.drop = [];
    for (const file of walk(top).filter((f) => /\.es[pu]?$/.test(f))) {
      const raw = readFileSync(file, "utf8");
      if (raw.includes(OWN)) { this.drop.push(file); continue; }
      const f = parse(file, strip(raw.replace(/\r\n/g, "\n")));
      f.crlf = raw.includes("\r\n");
      f.raw = raw;
      this.files.set(f.stem, f);
    }
    this.root = this.files.get(variant);
    for (const [, cls, phase] of this.root.text.matchAll(/^(\w+) (\w+)$/gm)) {
      const f = this.files.get(cls);
      if (f?.ext === "esp") Object.assign(f, { phase, bundle: this.root.bundle });
    }
    this.cues = new Map(); // file -> Map(wait lines joined -> { wait, steps })
    this.scripts = [...this.files.values()].filter((f) => f.ext !== "esu" && f.bundle !== undefined);
    this.named = new Set(); // every name our scripts use, apart from declaring a sequence
    for (const f of this.files.values()) {
      for (const line of f.text.split("\n")) {
        if (/^(sequence|static_array<sequence\b|dynamic_array<sequence\b)/.test(line)) continue;
        for (const [word] of line.split("#")[0].matchAll(/\b[A-Za-z_]\w*/g)) this.named.add(word);
      }
    }
    this.calls = new Map(); // "bundle:row" -> Set of start | stop | set_switch_mask our scripts make
    for (const f of this.scripts) {
      for (const [, expr, verb] of f.text.matchAll(/(?<![\w.#])([A-Za-z_][\w.[\]]*)\.(start|stop|set_switch_mask)\(/g)) {
        const at = this.rowOf(f, expr);
        for (const name of at?.names ?? []) {
          const key = `${at.bundle}:${name}`;
          (this.calls.get(key) ?? this.calls.set(key, new Set()).get(key)).add(verb);
        }
      }
    }
  }

  // what `expr`, written in the file `from`, names: the bundle and row name(s), and the member's type
  rowOf(from, expr) {
    const parts = expr.split(".");
    let cur = from;
    let bundle = from.bundle;
    let chain = [];
    for (let i = 0; i < parts.length; i++) {
      const member = cur.members.get(base(parts[i]));
      if (member?.type === "encounter_handle" || (!member && i === 0 && this.files.get(parts[i])?.ext === "es")) {
        cur = this.files.get(base(parts[i]));
        if (!cur) return undefined;
        bundle = cur.bundle;
        chain = [];
        continue;
      }
      if (!member) return undefined;
      chain.push(parts[i]);
      const cls = this.files.get(member.type);
      if (i === parts.length - 1) {
        const name = chain.join(".");
        return { bundle, names: cur.phase || (cur !== from && from.phase && cls) ? [`${cur.phase ?? from.phase}.${name}`, name] : [name], type: member.type, cls: cls?.ext === "esu" ? cls : undefined, owner: cur };
      }
      if (cls?.ext !== "esu") return undefined;
      cur = cls;
    }
    return undefined;
  }

  // the script files declaring a row: [{ file, expr }]; `bundle` is preferred, or required with `only`
  declared(row, bundle, only = false) {
    const found = [];
    for (const f of this.scripts) {
      const expr = f.phase && row.startsWith(`${f.phase}.`) ? row.slice(f.phase.length + 1) : row;
      const at = this.rowOf(f, expr);
      if (at && (at.names.includes(row) || at.names.includes(expr))) found.push({ file: f, expr, bundle: at.bundle, at });
    }
    const mine = found.filter((x) => x.bundle === bundle);
    if (only || mine.length) return mine;
    return new Set(found.map((x) => x.bundle)).size === 1 ? found : [];
  }

  // The file the event is asked in and the conditions, one sleep_until each; a string says why there is none.
  event(kind, row, bundle) {
    if (kind === "start") return { file: this.root, wait: ["c_player_script_utilities.all_players_are_ready()"] };
    if (kind === "lifetime6") return { file: this.root, wait: ["c_lifetime_script_utilities.get_lifetime_sensor().is_over()"] };
    if (kind === "report" || kind === "monitor") return this.asked(kind, row, bundle);
    const found = this.declared(row, bundle);
    if (kind === "objective_up" || kind === "objective_done") {
      const obj = row.replace(/\._(player_objective|meta_objective)$/, "");
      const [verb, mark] = kind === "objective_up" ? ["announce", "set_active"] : ["finish", "set_complete"];
      const phases = this.scripts.filter((x) => x.phase);
      let own = phases.filter((x) => obj.startsWith(`${x.phase}.`));
      // a row with no phase in its name (goto_selection_objective): the one mission that shows or ends it
      if (!own.length && !obj.includes(".")) own = phases.filter((x) => x.members.has(obj) && x.text.includes(`${obj}.${verb}()`));
      if (own.length > 1) own = [];
      for (const f of own) {
        const ref = obj.startsWith(`${f.phase}.`) ? obj.slice(f.phase.length + 1) : obj;
        const cls = this.files.get(f.members.get(ref)?.type);
        if (!cls?.defs.get(verb)?.some((l) => l === `_player_objective.${mark}()`)) continue;
        if (!f.text.includes(`${ref}.${verb}()`)) continue;
        return { file: f, wait: [`${ref}.seq_is_${kind === "objective_up" ? "up" : "done"}()`], flag: { cls, mark, name: kind === "objective_up" ? "up" : "done" } };
      }
      // a plain player_objective the mission ends with its own done() (Fist of Crota): a mark right after that line
      const plain = phases.filter((x) => obj.startsWith(`${x.phase}.`) && x.members.get(obj.slice(x.phase.length + 1))?.type === "player_objective" && x.text.includes(`\n    done(${obj.slice(x.phase.length + 1)})\n`));
      if (kind === "objective_done" && plain.length === 1) {
        const ref = obj.slice(plain[0].phase.length + 1);
        return { file: plain[0], wait: [`seq_${ref}_done`], mark: { file: plain[0], line: `    done(${ref})`, name: `seq_${ref}_done` } };
      }
      return "no objective of ours puts that row up";
    }
    if (!found.length) return "the event's row is not in our scripts";
    if (kind === "fallen" || kind === "placed") {
      const hit = found.find(({ file, expr }) => new RegExp(`(?<![\\w.])${base(expr).replace(/\./g, "\\.")}(?![\\w])`).test(
        file.text.split("\n").filter((l) => !/^(squad|static_array|dynamic_array)\b/.test(l)).join("\n")));
      if (!hit) return "a squad our scripts do not place";
      const wait = [`${hit.expr}.was_reported_alive()`];
      if (kind === "fallen") wait.push(`${hit.expr}.alive_count() == 0`);
      return { file: hit.file, wait };
    }
    if (kind === "order") {
      for (const { file, expr } of found) {
        const to = new Set([...file.text.matchAll(new RegExp(`(?<![\\w.])${expr.replace(/[.[\]]/g, "\\$&")}\\.(?:set|snap)_device_position\\((-?[\\d.]+)\\)`, "g"))].map((m) => Number(m[1])).filter((v) => v !== 0));
        if (to.size === 1) return { file, wait: [`${expr}.get_device_position() == ${[...to][0]}`] };
      }
      return "an order our scripts give no one position for (nothing to ask)";
    }
    return "no question on our host";
  }

  // an object's or monitor's report: what one of our scripts already asks of that row
  asked(kind, row, bundle) {
    const hits = [];
    for (const f of this.scripts) {
      for (const [, not, expr, verb] of f.text.matchAll(/^\s*(?:sleep_until(?:_timeout)?\(|return |if )(not )?([A-Za-z_][\w.[\]]*)\.(used|is_active|was_entered|is_alive|reached|test_any_inside|entered)\(\)/gm)) {
        // an object that is there says nothing of a report; one that was and is no longer does
        if (verb === "is_alive" && !not) continue;
        const at = this.rowOf(f, expr);
        if (!at) continue;
        let names = at.names;
        if (at.cls) {
          // a class's own question (def used(): return _use.is_active()) is about the member it reads, and the object bound to it
          const read = at.cls.defs.get(verb)?.map((l) => /^return (\w+)\.\w+\(\)$/.exec(l)?.[1]).find(Boolean);
          if (!read || !at.cls.members.has(read)) continue;
          const bound = new RegExp(`^\\s*${read}\\.import_only_bind\\((\\w+)\\)`, "m").exec(at.cls.text)?.[1];
          names = [read, bound].filter(Boolean).flatMap((m) => at.names.map((n) => `${n}.${m}`));
        }
        if (names.includes(row)) hits.push({ file: f, expr, verb, not: Boolean(not), bundle: at.bundle });
      }
    }
    const hit = hits.find((h) => h.bundle === bundle && !h.not) ?? hits.find((h) => !h.not) ?? hits[0];
    if (hit) {
      const ask = `${hit.expr}.${hit.verb}()`;
      // destroyed: it has to have been there first
      return { file: hit.file, wait: hit.not ? [ask, `not ${ask}`] : [ask] };
    }
    // any monitor answers was_entered() once a player has walked in
    const found = kind === "monitor" ? this.declared(row, bundle).find((x) => x.at.type === "player_monitor") : undefined;
    if (found) return { file: found.file, wait: [`${found.expr}.was_entered()`] };
    return "a report our scripts do not wait for";
  }

  // How the cue in `file` names the sequence row, declaring it where need be; a string says why it cannot.
  handle(file, bundle, row) {
    const known = this.declared(row, bundle, true);
    const here = known.find((x) => x.file === file);
    if (here) return { expr: here.expr, edits: [] };
    const hex = bundle.toString(16).padStart(8, "0");
    const via = (target, expr) => ({ expr: `${target.stem}.${expr}`, edits: target === file ? [] : [[file, `encounter_handle ${target.stem}`]] });
    const there = known.find((x) => x.file.ext === "es" && x.file !== this.root);
    if (there) return via(there.file, there.expr);
    const phase = [...this.files.values()].find((f) => f.phase && row.startsWith(`${f.phase}.`));
    if (phase && phase !== file) return "a row of another phase";
    const name = phase ? row.slice(phase.phase.length + 1) : row;
    let target = file;
    if (bundle === this.root.bundle && !phase && file !== this.root) {
      // a mission file's own members are its phase's rows: the activity's own rows are the root's, which a mission names by handle
      if (file.ext !== "esp") return "a row of the activity's own bundle, out of reach of a bundle's script";
      target = this.root;
    } else if (bundle !== file.bundle) {
      target = this.scripts.find((f) => f.ext === "es" && f.bundle === bundle);
      if (!target) {
        const dir = path.join(this.top, this.name);
        if (!existsSync(dir)) return "a world with no folder for bundle scripts";
        target = parse(path.join(dir, `bundle_${hex}.es`), `${HDR}#\n# es\\${this.name}\\${this.name}\\bundle_${hex}.es\n#\n${OWN}\n\n@activity_bundle(0x${hex})\n`);
        Object.assign(target, { created: true, crlf: false });
      }
    }
    const dot = name.indexOf(".");
    if (/[[\]]/.test(name) || name.split(".").length > 2) return "inside a prefab we do not declare";
    const edits = [];
    if (dot >= 0) {
      const prefix = name.slice(0, dot);
      const leaf = name.slice(dot + 1);
      const type = target.members.get(prefix)?.type ?? `${this.name}_rec_${prefix}`;
      let cls = this.files.get(type);
      if (!cls) {
        cls = parse(path.join(this.top, `${type}.esu`), `${HDR}#\n# es\\${this.name}\\${type}.esu\n#\n${OWN}\n`);
        Object.assign(cls, { created: true, crlf: false });
      }
      if (!target.members.has(prefix)) edits.push([target, `${type} ${prefix}`]);
      if (!cls.members.has(leaf)) edits.push([cls, `sequence ${leaf}`]);
    } else if (!target.members.has(name)) edits.push([target, `sequence ${name}`]);
    else if (target.members.get(name).type !== "sequence") return "the name is taken by another row";
    if (target === file) return { expr: name, edits };
    const out = via(target, name);
    return { expr: out.expr, edits: [...edits, ...out.edits] };
  }

  declare(edits) {
    for (const [file, line] of edits) {
      const [type, name] = line.split(" ");
      if (file.created && !this.files.has(file.stem)) {
        this.files.set(file.stem, file);
        if (file.ext === "es") this.scripts.push(file);
      }
      if (file.members.has(name)) continue;
      file.members.set(name, { type });
      (file.adds ??= []).push(line);
    }
  }

  // the script of `file` whose lines before its calls are `head`: each step of its own delay has its own
  cue(file, head, calls) {
    const cues = this.cues.get(file) ?? this.cues.set(file, new Map()).get(file);
    const key = head.join("\n");
    (cues.get(key) ?? cues.set(key, { head, calls: [] }).get(key)).calls.push(...calls);
  }

  mark({ file, line, name }) {
    (file.marks ??= new Map()).set(name, line);
  }

  flag({ cls, mark, name }) {
    (cls.flags ??= new Map()).set(name, mark);
  }

  write() {
    for (const file of this.drop) rmSync(file);
    for (const f of this.files.values()) {
      let text = f.text;
      const all = text.split("\n");
      for (const line of f.adds ?? []) {
        // after the last declaration, so that a comment stays with what it describes
        // (a file's @hard_wipe() stays above them)
        const code = all.findIndex((l) => /^(def|script|@startup)\b/.test(l));
        let at = code < 0 ? all.length : code;
        const last = all.slice(0, at).findLastIndex((l) => /^(static_array<|dynamic_array<|[a-z_]\w* +\w+( |$))/.test(l));
        if (last >= 0) at = last + 1;
        else while (at > 0 && all[at - 1].trim() === "") at -= 1;
        all.splice(at, 0, `${line}${TAG}`);
      }
      const block = [];
      for (const [name, line] of f.marks ?? []) {
        all.splice(all.indexOf(line) + 1, 0, `    ${name} = true${TAG}`);
        all.splice(all.findIndex((l) => /^(def|script)\b/.test(l)), 0, `bool ${name} = false${TAG}`);
      }
      for (const [name, mark] of f.flags ?? []) {
        const verb = mark === "set_active" ? "announce" : "finish";
        let at = all.findIndex((l) => l.startsWith(`def ${verb}():`));
        while (all[at].trim() !== `_player_objective.${mark}()`) at += 1;
        all.splice(at + 1, 0, `${all[at].match(/^\s*/)[0]}seq_${name} = true${TAG}`);
        const code = all.findIndex((l) => /^(def|script)\b/.test(l));
        all.splice(code, 0, `bool seq_${name} = false${TAG}`);
        block.push(`def seq_is_${name}():\n    return seq_${name}`);
      }
      let n = 0;
      for (const { head, calls } of this.cues.get(f)?.values() ?? []) {
        block.push(`@startup()\nscript seq_cue_${++n}():\n${[...head, ...calls].map((l) => `    ${l}`).join("\n")}`);
      }
      text = all.join("\n");
      if (block.length) text = `${text.replace(/\n+$/, "")}\n\n${OPEN}\n${block.join("\n\n")}\n${CLOSE}\n`;
      const out = f.crlf ? text.replace(/\n/g, "\r\n") : text;
      if (out !== f.raw) writeFileSync(f.file, out);
    }
  }
}

// why a line is left out whatever our scripts hold
const UNUSABLE = (line, meta) => line.left_out && line.left_out !== "-" ? line.left_out : !meta ? "not a row of the export" : meta.sequenceHasBlueprint === false ? "no blueprint: the client has nothing to play" : "";

const callOf = (expr, op) => (op.startsWith("mask:") ? `${expr}.cue_mask(${op.slice(5)})` : `${expr}.cue_${op}()`);
const leafOf = (row) => base(row.split(".").at(-1));

// Plans one world's lines against its scripts: adds the cues to the variants and returns Map line -> "" or why it is not written.
export function plan(variants, list, meta) {
  const why = new Map();
  const made = new Map(); // "bundle:row" -> the cue that starts it
  const keyOf = (l) => `${parseInt(l.bundle, 16)}:${l.row}`;
  const loops = (key) => meta.get(key)?.sequenceDurationSeconds === 0;
  const partAtStart = new Map(); // "bundle:row" -> the line of the part it starts with
  const todo = [];
  for (const line of list) {
    const reason = UNUSABLE(line, meta.get(keyOf(line)));
    if (reason) why.set(line, reason);
    else if (variants.some((v) => v.named.has(leafOf(line.row)))) why.set(line, "our scripts name it: left to them");
    else if (line.event === "with_start") partAtStart.set(keyOf(line), line);
    else todo.push(line);
  }
  const site = (variant, line) => {
    const bundle = parseInt(line.bundle, 16);
    if (line.event === "after") {
      const chain = made.get(`${bundle}:${line.event_row}`);
      if (chain?.variant === variant) return { file: chain.file, wait: [`sleep_until(${chain.expr}.is_done())`] };
      const other = variant.declared(line.event_row, bundle).find((x) => variant.calls.get(`${x.bundle}:${line.event_row}`)?.has("start"));
      return other ? { file: other.file, wait: [`sleep_until(${other.expr}.is_done())`] } : "follows a piece nothing here plays";
    }
    const at = variant.event(line.event, line.event_row, bundle);
    return typeof at === "string" ? at : { ...at, wait: at.wait.map((w) => `sleep_until(${w})`) };
  };
  const reachable = (variant, line) => {
    const at = site(variant, line);
    if (typeof at === "string") return at;
    const seq = variant.handle(at.file, parseInt(line.bundle, 16), line.row);
    return typeof seq === "string" ? seq : { at, seq };
  };
  const add = (line, dry) => {
    let reason = "not in our scripts";
    const key = keyOf(line);
    for (const variant of variants) {
      const found = reachable(variant, line);
      if (typeof found === "string") { reason = found; continue; }
      if (dry) return "";
      const { at, seq } = found;
      variant.declare(seq.edits);
      if (at.flag) variant.flag(at.flag);
      if (at.mark) variant.mark(at.mark);
      const delay = Math.max(0, Number(line.delay) || 0);
      const head = [...at.wait, ...(delay >= 0.3 ? [`sleep(${Math.round(delay * 10) / 10})`] : [])];
      const part = line.op === "start" ? partAtStart.get(key) : undefined;
      if (part) why.set(part, "");
      // the part first: the piece starts with it
      variant.cue(at.file, head, [...(part ? [callOf(seq.expr, part.op)] : []), callOf(seq.expr, line.op)]);
      if (line.op === "start") made.set(key, { variant, file: at.file, expr: seq.expr });
      return "";
    }
    return reason;
  };
  // a looping piece is started only with a stop that does not hang on a squad: a squad that is skipped or carried on would leave it playing
  const stoppable = new Set(todo.filter((l) => l.op === "stop" && l.event !== "fallen" && l.event !== "placed" && variants.some((v) => typeof reachable(v, l) !== "string")).map(keyOf));
  // (what plays over the results ends with the activity)
  for (const l of todo) if (l.op === "start" && l.event !== "lifetime6" && loops(keyOf(l)) && !stoppable.has(keyOf(l))) why.set(l, "loops, and no stop of it that is sure to come can be ordered");
  const starts = todo.filter((l) => l.op === "start" && !why.has(l));
  // chains: a line that follows another cue waits until that one is planned
  for (let more = true; more; ) {
    more = false;
    for (const l of starts) {
      if (why.get(l) === "" || add(l, true)) continue;
      why.set(l, add(l));
      more = true;
    }
  }
  for (const l of starts) if (why.get(l) !== "") why.set(l, add(l, true));
  for (const l of todo.filter((x) => x.op !== "start")) why.set(l, made.has(keyOf(l)) ? add(l) : "nothing here starts the piece");
  for (const l of partAtStart.values()) if (!why.has(l)) why.set(l, "its start is not written");
  return why;
}

export function sequenceMeta(exports, world) {
  const file = path.join(exports ?? "", `${world}.json`);
  if (!existsSync(file)) return undefined;
  return new Map((JSON.parse(readFileSync(file, "utf8")).bundles ?? []).flatMap((b) => b.rows.filter((r) => r.typeId === 5).map((r) => [`${b.bundle >>> 0}:${r.name}`, r])));
}

export const variantsOf = (out, world) => readdirSync(path.join(out, world, "es")).filter((v) => v.startsWith(world) && existsSync(path.join(out, world, "es", v, `${v}.es`)))
  .map((v) => new Variant(path.join(out, world, "es", v), v));

// Writes every list line under `out`; returns Map line -> "" or why it is not written (worlds without an export are left alone).
export function applySequences(out = process.env.D1_STRIKE_GEN_OUT ?? SCRIPTS, list = lines()) {
  const exports = process.env.D1_BUNDLES_DIR;
  const why = new Map();
  for (const world of new Set(list.map((l) => l.world))) {
    const meta = sequenceMeta(exports, world);
    if (!meta || !existsSync(path.join(out, world, "es"))) continue;
    const variants = variantsOf(out, world);
    for (const [line, reason] of plan(variants, list.filter((l) => l.world === world), meta)) why.set(line, reason);
    for (const variant of variants) variant.write();
  }
  return why;
}

if (process.argv[1] && fileURLToPath(import.meta.url) === path.resolve(process.argv[1])) applySequences();

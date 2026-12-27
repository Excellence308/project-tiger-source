// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Writes into the scripts the opening orders a recording of the original gives that nothing else in them gave (SITES in
// recorded_data.mjs): each row is created and set to position 1 at the start of its phase, and is never set back. Every
// generator calls applyRecorded() after writing, as with arrival.mjs; it also edits the hand-written worlds, and running it
// again changes nothing. Needs the content export (D1_BUNDLES_DIR) for the row kinds; a world without one is left alone.
// It writes the volume switches of ZONE_SITES the same way: each trigger group bound to its volume, on or off at its moment.

import { existsSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { fnv1 } from "./h.mjs";
import { AREA_OBJECTS, CREATE_POSITIONS, CREATE_POSITIONS_IN } from "./recorded_area.mjs";
import { ENTRANCES, AT_AREA, AT_ZERO, LEFT_OUT, RECORDED, SITES, VALUES, ZONE_LEFT_OUT, ZONE_SITES, ZONES } from "./recorded_data.mjs";

const SCRIPTS = fileURLToPath(new URL("../../../../ps4/scripts/56578", import.meta.url));
const HDR = "# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project\n# SPDX-License-Identifier: GPL-2.0-or-later\n";
const note_ = (moment) => `# recorded opening orders: the rows and that the original opens them are recorded; the moment (${moment}) is ours`;
const NOTE = note_("this start");
const README_HEAD = "## Opening orders taken from a recording of the original";

// reads a script as LF, writes it back with the line endings it had
export function edit(file, change) {
  const raw = readFileSync(file, "utf8");
  const crlf = raw.includes("\r\n");
  const out = change(raw.replace(/\r\n/g, "\n"));
  const text = crlf ? out.replace(/\n/g, "\r\n") : out;
  if (text !== raw) writeFileSync(file, text);
}

const bundleOf = (text) => {
  const m = /^@activity_bundle\(\s*(0x[0-9a-fA-F]+|"[^"]+")\s*\)/m.exec(text);
  return !m ? undefined : m[1].startsWith("0x") ? Number(m[1]) >>> 0 : fnv1(m[1].slice(1, -1));
};

// why a recorded row is not ordered, or undefined
export const reason = (world, name) =>
  LEFT_OUT.worlds[world] ??
  Object.entries(LEFT_OUT.rows).find(([, list]) => list.split(" ").includes(`${world}:${name}`))?.[0] ??
  LEFT_OUT.names.find(([re]) => re.test(name))?.[1];

function counts() {
  const rows = Object.entries(RECORDED).flatMap(([w, b]) => Object.values(b).flatMap((names) => names.split(" ").map((n) => reason(w, n))));
  const sent = SITES.reduce((n, [, , , names]) => n + names.split(" ").length, 0);
  const left = rows.filter(Boolean).length;
  return `In all worlds: ${sent} rows are written this way, in ${new Set(SITES.map(([w]) => w)).size} worlds; of ${rows.length} recorded rows, ${rows.length - left} are ordered by a script and ${left} are left out.`;
}

// declarations go after the last one of their kind of line, or after the header comment
export function declare(text, line, name) {
  if (new RegExp(`^(static_array<\\w+, \\d+>|[a-z_0-9]+) ${name}( |$)`, "m").test(text)) return text;
  const lines = text.split("\n");
  // @hard_wipe() ends the declarations only right before a script; where it heads them it stays first
  const code = lines.findIndex((l, i) => /^(def|script|@startup)\b/.test(l) || l.startsWith("@hard_wipe") && /^(def|script)\b/.test(lines[i + 1] ?? ""));
  let at = code < 0 ? lines.length : code;
  while (at > 0 && lines[at - 1].trim() === "") at -= 1;
  lines.splice(at, 0, line);
  return lines.join("\n");
}

const make = (refs, indent) => refs.map(([ref]) => `${indent}${ref}.create()`);
const open_ = (refs, indent) => refs.map(([ref, value]) => `${indent}${ref}.set_device_position(${value})`);
const orders = (refs, indent) => refs.flatMap((r) => [...make([r], indent), ...open_([r], indent)]);

// The orders of one bundle and phase, as a method of the bundle's script file.
export function method(text, name, lines, comment) {
  const block = `${comment}\ndef ${name}():\n${lines.join("\n")}\n`;
  // these very orders, kept by hand under a "# recorded:" note of their own, stay as they are
  const kept = text.indexOf(`\ndef ${name}():\n${lines.join("\n")}\n`);
  if (kept >= 0 && text.slice(text.lastIndexOf("\n", kept - 1) + 1, kept).startsWith("# recorded: ")) return text;
  // a row declared since can stand between make_area()'s comment and its def, which would leave the old comment behind
  if (name === "make_area") text = text.replace(/^# objects a recording.*\n/gm, "");
  const had = new RegExp(`(?:^# (?:recorded opening orders|objects a recording|objects of the area).*\\n)?^def ${name}\\(\\):\\n(?:    .*\\n?)+`, "m");
  return had.test(text) ? text.replace(had, () => block) : `${text.replace(/\n+$/, "")}\n\n${block}`;
}

// puts `lines` first in `script <name>():`, before any wait, so nothing is made shut and then opened
export function atStart(text, script, lines) {
  const all = text.split("\n");
  let at = all.findIndex((l) => l.startsWith(`script ${script}():`)) + 1;
  if (at === 0) throw new Error(`no script ${script}`);
  const missing = lines.filter((l) => !all.includes(l));
  if (missing.length) all.splice(at, 0, ...missing);
  return all.join("\n");
}

// puts `lines` after the line `anchor` of `script <name>():`, the step of ours that is the recorded moment
export function afterStep(text, script, anchor, lines) {
  const all = text.split("\n");
  const start = all.findIndex((l) => l.startsWith(`script ${script}():`));
  const at = start < 0 ? -1 : all.findIndex((l, i) => i > start && l.trim() === anchor);
  if (at < 0) throw new Error(`no ${anchor} in script ${script}`);
  const missing = lines.filter((l) => !all.includes(l));
  if (missing.length) all.splice(at + 1, 0, ...missing);
  return all.join("\n");
}

// `lines` first in main(), or after the step `after`
const inMain = (text, after, lines) => (after ? afterStep(text, "main", after, lines) : atStart(text, "main", lines));

export function addHandle(text, handle) {
  if (new RegExp(`^encounter_handle ${handle}$`, "m").test(text)) return text;
  const handles = [...text.matchAll(/^encounter_handle \w+$/gm)];
  if (handles.length) {
    const at = handles.at(-1).index + handles.at(-1)[0].length;
    return `${text.slice(0, at)}\nencounter_handle ${handle}${text.slice(at)}`;
  }
  return text.replace(/\n*(?=(@hard_wipe\(\)\n)?[^\n]*script init\(\))/, `\nencounter_handle ${handle}\n\n`);
}

// declares a row in a script's text, giving a prefab's row (`prefix.leaf`) its class
function writers(top, variant, bundle, rows) {
  const kind = (full) => (rows.get(`${bundle}:${full}`) === 22 ? "device" : "object");
  const declaration = (full, leaf) => {
    const array = /^(.*)\[\d+\]$/.exec(leaf);
    if (!array) return [`${kind(full)} ${leaf}`, leaf];
    const stem = full.replace(/\[\d+\]$/, "");
    let size = 0;
    while (rows.has(`${bundle}:${stem}[${size}]`)) size += 1;
    return [`static_array<${kind(full)}, ${size}> ${array[1]}`, array[1]];
  };
  // a prefab's row (`prefix.leaf`): the prefab's class gets the member, and `text` an instance of the class
  const prefabMember = (text, ref, full) => {
    const dot = ref.lastIndexOf(".");
    const prefix = ref.slice(0, dot);
    const cls = new RegExp(`^(\\w+) ${prefix}$`, "m").exec(text)?.[1] ?? `${variant}_rec_${prefix}`;
    const esu = path.join(top, `${cls}.esu`);
    if (!existsSync(esu)) writeFileSync(esu, `${HDR}#\n# es\\${variant}\\${cls}.esu\n#\n# The rows ${prefix}.* that are written only to be opened.\n`);
    edit(esu, (member) => `${declare(member.replace(/\n+$/, ""), ...declaration(full, ref.slice(dot + 1))).replace(/\n+$/, "")}\n`);
    return declare(text, `${cls} ${prefix}`, prefix);
  };
  return { declaration, prefabMember };
}

const bundleFile = (dir, files, bundle, variant, why) => {
  let file = files.get(bundle);
  if (!file) {
    const hex = bundle.toString(16).padStart(8, "0");
    file = path.join(dir, `bundle_${hex}.es`);
    writeFileSync(file, `${HDR}#\n# es\\${variant}\\${variant}\\bundle_${hex}.es\n#\n# The bundle 0x${hex}, written only for ${why}.\n\n@activity_bundle(0x${hex})\n`);
    files.set(bundle, file);
  }
  return file;
};

// removes every other `<ref>.create()` of a script: a second create() makes the object anew, which the party would see
function makeOnce(text, ref) {
  const lines = text.split("\n");
  let inside = "";
  for (let i = 0; i < lines.length; i++) {
    const head = /^(?:def|script) (\w+)\(/.exec(lines[i]);
    if (head) inside = head[1];
    if (inside === "make_area" || lines[i].split("#")[0].trim() !== `${ref}.create()`) continue;
    const indent = lines[i].length - lines[i].trimStart().length;
    const sibling = (l) => l !== undefined && l.trim() !== "" && l.length - l.trimStart().length >= indent;
    if (sibling(lines[i - 1]) && !lines[i - 1].trimEnd().endsWith(":") || sibling(lines[i + 1])) lines.splice(i--, 1);
    else lines[i] = `${" ".repeat(indent)}pass`;
  }
  return lines.join("\n");
}

// every index of a "name[]" the export has
const indices = (rows, bundle, name) => {
  if (!name.endsWith("[]")) return [name];
  const out = [];
  while (rows.has(`${bundle}:${name.slice(0, -2)}[${out.length}]`)) out.push(`${name.slice(0, -2)}[${out.length}]`);
  if (!out.length) throw new Error(`no rows ${name}`);
  return out;
};

// Areas whose make_area() the root calls as the mission starts, when the area isn't loaded: that call makes nothing, the rows stay
// `present: false` and the way stays free. Made by the areas' own threads (from 26 December) they shut the way on; the runs of Our
// servers that got past the spot, before and since: The Wakening's Strength 7 of 8 and 2 of 4, The Buried City's atrium 6 of 7 and
// 0 of 3. That the original has them made, at 1, is recorded; why ours then shut the way is open.
const BY_ROOT = new Set(["act_moon_m7_selection enc_strength_m7", "act_mars_m03_penthouse enc_atrium_m03"]);

// AT_AREA and AREA_OBJECTS: a bundle's make_area(), run by the bundle's own startup thread (the activity bundle's: by the root's)
function applyArea(top, variant, sites, rows, files, missions) {
  const dir = path.join(top, variant);
  const main = path.join(top, `${variant}.es`);
  const bundles = new Map();
  for (const [, bundle, shut, open = ""] of sites) {
    const at = bundles.get(bundle) ?? bundles.set(bundle, { shut: [], open: [] }).get(bundle);
    at.shut.push(...shut.split(" ").filter(Boolean).flatMap((n) => indices(rows, bundle, n)));
    at.open.push(...open.split(" ").filter(Boolean));
  }
  for (const [bundle, { shut, open }] of bundles) {
    const file = bundleFile(dir, files, bundle, variant, "the objects made when its area first loads");
    edit(file, (text) => text.replace("written only for the objects made as the mission starts", "written only for the objects made when its area first loads"));
    const { declaration, prefabMember } = writers(top, variant, bundle, rows);
    const all = [...new Set([...shut, ...open])].sort();
    const prefabs = new Set();
    edit(file, (text) => {
      for (const full of all) {
        // a row of the activity bundle that a phase holds ("phase.row"): made through the root's handle on the phase
        const phase = missions.find((m) => full.startsWith(`${m.phase}.`));
        if (phase && file === main) {
          const rest = full.slice(phase.phase.length + 1);
          edit(path.join(dir, `${phase.cls}.esp`), (mission) => {
            mission = rest.includes(".") ? prefabMember(mission, rest, full) : declare(mission, ...declaration(full, rest));
            const cls = new RegExp(`^(\\w+) ${rest.split(".")[0]}$`, "m").exec(mission)?.[1];
            if (rest.includes(".") && cls) prefabs.add(`${cls}\n${rest.slice(rest.lastIndexOf(".") + 1)}`);
            return makeOnce(mission, rest);
          });
          continue;
        }
        text = full.includes(".") ? prefabMember(text, full, full) : declare(text, ...declaration(full, full));
        const dot = full.lastIndexOf(".");
        if (dot > 0) {
          const cls = new RegExp(`^(\\w+) ${full.slice(0, dot).replace(/[[\]]/g, "\\$&")}$`, "m").exec(text)?.[1];
          if (cls) prefabs.add(`${cls}\n${full.slice(dot + 1)}`);
        }
        text = makeOnce(text, full);
      }
      const lines = all.flatMap((full) => [`    ${full}.create()`, ...(open.includes(full) ? [`    ${full}.set_device_position(1)`] : [])]);
      return method(text, "make_area", lines, "# objects a recording of the original has from the moment the area loads: made when it first does");
    });
    for (const [cls, leaf] of [...prefabs].map((p) => p.split("\n"))) edit(path.join(top, `${cls}.esu`), (text) => makeOnce(text, leaf));
    if (file === main) {
      edit(main, (root) => {
        const startup = /^@startup\(\)\nscript (\w+)\(\):/m.exec(root);
        if (startup) return atStart(root, startup[1], ["    make_area()"]);
        return `${root.replace(/\n+$/, "")}\n\n@startup()\nscript sc_recorded():\n    make_area()\n`;
      });
      continue;
    }
    if (BY_ROOT.has(`${variant} ${path.basename(file, ".es")}`)) {
      const call = `${path.basename(file, ".es")}.make_area()`;
      edit(file, (text) => text.replace(/\n+@startup\(\)\nscript sc_area\(\):\n {4}make_area\(\)\n/, "\n"));
      edit(main, (root) => (root.includes(call) ? root : `${declare(root, `encounter_handle ${path.basename(file, ".es")}`, path.basename(file, ".es")).replace(/\n+$/, "")}\n\n@startup()\nscript sc_recorded():\n    ${call}\n`));
      continue;
    }
    // The bundle's own startup thread, not a call from the root: a hard wipe starts the bundle's script again with its rows as the
    // host started them, and only its own startup threads run then.
    edit(file, (text) => (text.includes("script sc_area():") ? text : `${text.replace(/\n+$/, "")}\n\n@startup()\nscript sc_area():\n    make_area()\n`));
    // a hand-kept root may still hold the call
    edit(main, (root) => root.replace(new RegExp(`\n@startup\\(\\)\nscript sc_recorded\\(\\):\n    ${path.basename(file, ".es")}\\.make_area\\(\\)\n(?!    )`), "").replace(new RegExp(`^    ${path.basename(file, ".es")}\\.make_area\\(\\)\n`, "gm"), ""));
  }
}

function applyWorld(out, world, variant, sites, rows, area) {
  const top = path.join(out, world, "es", variant);
  const dir = path.join(top, variant);
  const root = readFileSync(path.join(top, `${variant}.es`), "utf8").replace(/\r\n/g, "\n");
  // the root lists the phases' mission files in the order they are played
  const missions = [...root.matchAll(/^(\w+) (\w+)$/gm)].filter((m) => m[1].startsWith(variant) && /_mission\d+$/.test(m[1])).map((m) => ({ cls: m[1], phase: m[2] }));
  const files = new Map(); // bundle id -> the bundle's script file
  if (existsSync(dir)) {
    for (const f of readdirSync(dir).filter((x) => x.endsWith(".es")).sort()) {
      const id = bundleOf(readFileSync(path.join(dir, f), "utf8"));
      if (id !== undefined && !files.has(id)) files.set(id, path.join(dir, f));
    }
  }
  // the activity's own bundle is the root's: what no phase holds is opened by its startup script
  files.set(bundleOf(root), path.join(top, `${variant}.es`));
  for (const [, num, bundle, names, after] of sites) {
    const inPhase = []; // [mission file, row name]: rows of the phase itself
    const inBundle = [];
    for (const full of names.split(" ")) {
      const dot = full.indexOf(".");
      const own = missions.findIndex((m) => m.phase === full.slice(0, dot));
      if (dot > 0 && own >= 0) {
        if (own + 1 !== num) throw new Error(`${variant}: ${full} is phase ${own + 1}, not ${num}`);
        inPhase.push([own, full.slice(dot + 1), `${missions[own].phase}.`]);
      }
      else inBundle.push(full);
    }
    const { declaration, prefabMember } = writers(top, variant, bundle, rows);
    for (const m of new Set(inPhase.map(([k]) => k))) {
      const mine = inPhase.filter(([k]) => k === m);
      const leaves = mine.map(([, leaf, prefix]) => [leaf, VALUES[`${world}:${prefix}${leaf}`] ?? 1]);
      edit(path.join(dir, `${missions[m].cls}.esp`), (text) => {
        for (const [, leaf, prefix] of mine) {
          const dot = leaf.indexOf(".");
          if (dot < 0) text = declare(text, ...declaration(prefix + leaf, leaf));
          else text = prefabMember(text, leaf, prefix + leaf);
        }
        const zero = AT_ZERO[world]?.[`0x${bundle.toString(16).padStart(8, "0")}`]?.split(" ") ?? [];
        const made = after ? leaves.filter(([leaf]) => zero.includes(mine.find(([, l]) => l === leaf)[2] + leaf)) : [];
        const lines = [`    ${after ? note_("this step") : NOTE}`, ...leaves.flatMap((r) => (made.includes(r) ? open_([r], "    ") : orders([r], "    ")))];
        return inMain(made.length ? atStart(text, "main", make(made, "    ")) : text, after, lines);
      });
    }
    if (!inBundle.length) continue;
    const hex = bundle.toString(16).padStart(8, "0");
    const file = bundleFile(dir, files, bundle, variant, "the opening orders below");
    const stem = path.basename(file, ".es");
    const open = num ? `open_recorded_${num}` : "open_recorded";
    let early = [];
    edit(file, (text) => {
      const refs = [];
      for (const full of inBundle) {
        text = full.includes(".") ? prefabMember(text, full, full) : declare(text, ...declaration(full, full));
        refs.push([full, VALUES[`${world}:${full}`] ?? 1]);
      }
      const atZero = AT_ZERO[world]?.[`0x${hex}`]?.split(" ") ?? [];
      early = after ? refs.filter(([full]) => atZero.includes(full)) : [];
      // opened at a step: a row the recordings have at 0 is made first, as the phase starts, so that a door stands shut until then;
      // one they first have open is made and opened at the step
      if (after) {
        if (early.length) text = method(text, `make_recorded_${num}`, make(early, "    "), "# recorded opening orders: made as the phase starts, opened at the step below");
        const atStep = refs.flatMap((r) => (early.includes(r) ? open_([r], "    ") : orders([r], "    ")));
        text = method(text, open, atStep, note_("this step"));
      } else text = method(text, open, orders(refs, "    "), NOTE);
      if (num) return text;
      const startup = /^@startup\(\)\nscript (\w+)\(\):/m.exec(text);
      if (startup) return atStart(text, startup[1], [`    ${open}()`]);
      return `${text.replace(/\n+$/, "")}\n\n@startup()\nscript sc_recorded():\n    ${open}()\n`;
    });
    if (!num) continue;
    const mission = missions[num - 1];
    if (!mission) throw new Error(`${variant}: no phase ${num}`);
    edit(path.join(dir, `${mission.cls}.esp`), (text) => {
      const made = early.length ? atStart(addHandle(text, stem), "main", [`    ${stem}.make_recorded_${num}()`]) : addHandle(text, stem);
      return inMain(made, after, [`    ${stem}.${open}()`]);
    });
  }
  applyArea(top, variant, area, rows, files, missions);
  return missions;
}

// the volume of each recorded row of a world: row -> "volume", and the states the recording switched it to
export const zonesOf = (world) => new Map(Object.values(ZONES[world] ?? {}).flatMap((list) => list.split(" ").map((entry) => {
  const [row, rest] = entry.split("=");
  const [volume, states] = rest.split(":");
  return [row, { volume, states }];
})));

// why a recorded switch is not ordered, or undefined
export const zoneReason = (world, row, state) =>
  Object.entries(ZONE_LEFT_OUT).find(([, list]) => list.split(" ").includes(`${world}:${row}:${state}`))?.[0];

// declares `group` bound to `volume`, taking the place of a declaration that names no volume
function bound(text, group, volume) {
  const withVolume = new RegExp(`^trigger_volume ${volume}$`, "m").test(text) ? "" : `trigger_volume ${volume}\n`;
  const plain = new RegExp(`^trigger_group ${group}$`, "m");
  if (plain.test(text)) return text.replace(plain, `${withVolume}trigger_group ${group} bind(${volume})`);
  if (new RegExp(`^trigger_group ${group} bind\\(`, "m").test(text)) return text;
  if (withVolume) text = declare(text, `trigger_volume ${volume}`, volume);
  return declare(text, `trigger_group ${group} bind(${volume})`, group);
}

// puts the statements `lines` after the line `after` of the script or method `name` (none: first), unless it has them; a
// method that is not there is written
function inBody(text, name, after, lines) {
  const all = text.split("\n");
  let start = all.findIndex((l) => new RegExp(`^(def|script) ${name}\\(`).test(l));
  if (start < 0) {
    if (name === "main" || after) throw new Error(`no script ${name}`);
    return `${text.replace(/\n+$/, "")}\n\n# volume switches as a recording of the original does them\ndef ${name}():\n${lines.map((l) => `    ${l}`).join("\n")}\n`;
  }
  let end = start + 1;
  while (end < all.length && (all[end].trim() === "" || /^\s/.test(all[end]))) end += 1;
  const body = all.slice(start + 1, end).map((l) => l.trim());
  const found = after ? body.indexOf(after) : -1;
  if (after && found < 0) throw new Error(`no ${after} in ${name}`);
  const indent = found < 0 ? "    " : /^\s*/.exec(all[start + 1 + found])[0];
  all.splice(start + 2 + found, 0, ...lines.filter((l) => !body.includes(l)).map((l) => indent + l));
  return all.join("\n");
}

// ENTRANCES: the command script among the file's declarations, and the member given it after our step
function applyEntrances(out, world, variant) {
  for (const [, file, script, after, member, sequence, seconds] of ENTRANCES.filter(([w]) => w === world)) {
    edit(path.join(out, world, "es", variant, variant, `${file}.es`), (text) => {
      const name = `cs_entrance_${member.slice(member.indexOf("__") + 2)}`;
      if (text.includes(`command_script ${name}():`)) return text;
      const all = declare(text, `\n# his entrance, as a recording of the original orders it\ncommand_script ${name}():\n    scripted_sequence("${sequence}")`, name).split("\n");
      const start = all.findIndex((l) => l.startsWith(`script ${script}():`));
      const at = start < 0 ? -1 : all.findIndex((l, i) => i > start && l.trim() === after);
      if (at < 0) throw new Error(`no ${after} in script ${script}`);
      all.splice(at + 1, 0, `    sleep(${seconds})`, `    ${member}.execute(${name}())`);
      return all.join("\n");
    });
  }
}

// ZONE_SITES: binds each row to its volume and writes the switches, in one folder of scripts of a world
function applyZones(out, world, variant) {
  const top = path.join(out, world, "es", variant);
  const rows = zonesOf(world);
  for (const [, file, script, after, on, off, call] of ZONE_SITES.filter(([w]) => w === world)) {
    const mission = typeof file === "number";
    const target = path.join(top, variant, mission ? `${variant}_mission${file}.esp` : `${file}.es`);
    const list = (names, verb) => names.split(" ").filter(Boolean).map((row) => [row, mission ? row.slice(row.indexOf(".") + 1) : row, verb]);
    const orders_ = [...list(on, "activate"), ...list(off, "deactivate")];
    edit(target, (text) => {
      for (const [row, ref] of orders_) {
        const { volume } = rows.get(row);
        const dot = ref.lastIndexOf(".");
        if (dot < 0) {
          text = bound(text, ref, volume);
          continue;
        }
        // a prefab's row: its class gets the two members
        const prefix = ref.slice(0, dot);
        const cls = new RegExp(`^(\\w+) ${prefix}$`, "m").exec(text)?.[1] ?? `${variant}_rec_${prefix}`;
        const esu = path.join(top, `${cls}.esu`);
        if (!existsSync(esu)) writeFileSync(esu, `${HDR}#\n# es\\${variant}\\${cls}.esu\n#\n# The rows ${prefix}.* that are written only to be switched.\n`);
        edit(esu, (member) => `${bound(member.replace(/\n+$/, ""), ref.slice(dot + 1), volume).replace(/\n+$/, "")}\n`);
        text = declare(text, `${cls} ${prefix}`, prefix);
      }
      return inBody(text, script, after, orders_.map(([, ref, verb]) => `${ref}.${verb}()`));
    });
    if (!call) continue;
    const [num, anchor] = call;
    edit(path.join(top, variant, `${variant}_mission${num}.esp`), (text) => inBody(addHandle(text, file), "main", anchor, [`${file}.${script}()`]));
  }
}

const ZONE_HEAD = "## Volume switches taken from a recording of the original";

function zoneNote(out, world) {
  const file = path.join(out, world, "README.md");
  const sites = ZONE_SITES.filter(([w]) => w === world);
  if (!sites.length || !existsSync(file)) return;
  edit(file, (text) => {
    const code = (names) => names.split(" ").map((n) => `\`${n}\``).join(", ");
    const lines = sites.map(([, f, script, after, on, off, call]) => {
      const where = call ? `after \`${call[1]}\` in phase ${call[0]}`
        : `${typeof f === "number" ? `phase ${f}` : `\`${f}\``}, \`${script}\`${after ? ` after \`${after}\`` : ""}`;
      return `- ${where}: ${[on && `on ${code(on)}`, off && `off ${code(off)}`].filter(Boolean).join("; ")}`;
    });
    const left = Object.entries(ZONE_LEFT_OUT).flatMap(([why, list]) => {
      const mine = list.split(" ").filter((e) => e.startsWith(`${world}:`)).map((e) => e.split(":"));
      return mine.length ? [`- not ordered, ${why}: ${mine.map(([, row, state]) => `\`${row}\` ${state === "1" ? "on" : "off"}`).join(", ")}`] : [];
    });
    const block = `${ZONE_HEAD}\n\nKill, damage and respawn zones (trigger groups), written by \`tools/script-host/tools/strike-gen/recorded.mjs\`, each with its\nvolume. The switch is recorded; the moment of ours that stands for it is ours. The host sends the volume in every activity\nonce its row settings are wanted (\`D1_AH_SCRIPTS_HOP_ONS\`).\n\n${[...lines, ...left].join("\n")}\n`;
    const at = text.indexOf(ZONE_HEAD);
    if (at < 0) return `${text.replace(/\n+$/, "")}\n\n${block}`;
    const next = text.indexOf("\n## ", at + ZONE_HEAD.length);
    return text.slice(0, at) + block + (next < 0 ? "" : text.slice(next));
  });
}

function note(out, world, sites, missions) {
  const file = path.join(out, world, "README.md");
  if (!existsSync(file)) return;
  edit(file, (text) => {
    const when = (num, after) => {
      if (!num) return missions.length ? "start of the activity" : "start of the patrol";
      return after ? `after \`${after}\` in \`${missions[num - 1].phase}\`` : `start of \`${missions[num - 1].phase}\``;
    };
    const lines = sites.map(([, num, , names, after]) => `- ${when(num, after)}: ${names.split(" ").map((n) => `\`${n}\``).join(", ")}`);
    const block = `${README_HEAD}\n\nWritten by \`tools/script-host/tools/strike-gen/recorded.mjs\`. This replaces anything above that calls these rows not written. The\nrows and their opening are recorded; the phase or step they are given in is ours. None is closed again: a door the original shuts\nagain later stays open, as an open door blocks nothing. Recorded rows that are not ordered, and why: \`recorded_data.mjs\`\n(\`LEFT_OUT\`). ${counts()}\n\n${lines.join("\n")}\n`;
    // only this section is replaced: another writer's sections may stand before or after it
    const at = text.indexOf(README_HEAD);
    if (at < 0) return `${text.replace(/\n+$/, "")}\n\n${block}`;
    const next = text.indexOf("\n## ", at + README_HEAD.length);
    return text.slice(0, at) + block + (next < 0 ? "" : text.slice(next));
  });
}

export function applyRecorded(out = process.env.D1_STRIKE_GEN_OUT ?? SCRIPTS) {
  const exports = process.env.D1_BUNDLES_DIR ?? process.argv[2];
  const areas = [...AT_AREA, ...AREA_OBJECTS];
  for (const world of new Set([...SITES, ...areas, ...ZONE_SITES, ...ENTRANCES].map(([w]) => w))) {
    const file = path.join(exports ?? "", `${world}.json`);
    if (!existsSync(path.join(out, world, "es")) || !existsSync(file)) continue;
    const rows = new Map(JSON.parse(readFileSync(file, "utf8")).bundles.flatMap((b) => b.rows.map((r) => [`${b.bundle >>> 0}:${r.name}`, r.typeId])));
    const sites = SITES.filter(([w]) => w === world);
    let missions = [];
    // Prison of Elders has a folder of scripts for each of its levels
    for (const variant of readdirSync(path.join(out, world, "es")).filter((v) => v.startsWith(world))) {
      if (sites.length || areas.some(([w]) => w === world)) missions = applyWorld(out, world, variant, sites, rows, areas.filter(([w]) => w === world));
      applyZones(out, world, variant);
      applyEntrances(out, world, variant);
    }
    if (sites.length) note(out, world, sites, missions);
    zoneNote(out, world);
  }
}

if (process.argv[1] && fileURLToPath(import.meta.url) === path.resolve(process.argv[1])) applyRecorded();

// CREATE_POSITIONS: every create() of a listed row, in a generated script or a hand-kept one, gets the position first, unless
// the next line orders one
const POSITIONS = new Map(Object.entries(CREATE_POSITIONS).flatMap(([bundle, at]) =>
  Object.entries(at).flatMap(([value, names]) => names.split(" ").map((name) => [`${Number(bundle)}:${name}`, value]))));

// `files` is a world's scripts as [path, text]; a row is named in its bundle's own script, or as `<that script>.<row>`
export function withPositions(files, world) {
  const own = CREATE_POSITIONS_IN[world] ?? {};
  const bundles = new Map(files.map(([file, text]) => [path.basename(file).replace(/\.\w+$/, ""), bundleOf(text)]));
  return files.map(([file, text]) => {
    const out = [];
    const lines = text.split("\n");
    for (const [n, line] of lines.entries()) {
      const [, indent, ref] = /^(\s*)([\w.[\]]+)\.create\(\)/.exec(line) ?? [];
      const [first, ...rest] = ref?.split(".") ?? [];
      const [bundle, name] = bundles.get(first) !== undefined ? [bundles.get(first), rest.join(".")] : [bundleOf(text), ref];
      const value = ref && (POSITIONS.get(`${bundle}:${name}`) ?? own[`0x${bundle?.toString(16).padStart(8, "0")}:${name}`]);
      const snap = value && `${indent}${ref}.snap_device_position(${value})`;
      // a position ordered right after the create goes out with it: no second write before it
      const ordered = snap && lines[n + 1]?.trim().startsWith(`${ref}.set_device_position(`);
      if (ordered && out.at(-1) === snap) out.pop();
      if (snap && !ordered && out.at(-1) !== snap) out.push(snap);
      out.push(line);
    }
    return [file, out.join("\n")];
  });
}

export const worldScripts = (world) => readdirSync(path.join(SCRIPTS, world, "es"), { recursive: true })
  .filter((f) => /\.es[pu]?$/.test(f)).map((f) => path.join(SCRIPTS, world, "es", f));

export function applyPositions() {
  for (const world of readdirSync(SCRIPTS).filter((w) => existsSync(path.join(SCRIPTS, w, "es")))) {
    const files = worldScripts(world).map((file) => [file, readFileSync(file, "utf8").replace(/\r\n/g, "\n")]);
    for (const [i, [file, text]] of withPositions(files, world).entries()) if (text !== files[i][1]) edit(file, () => text);
  }
}

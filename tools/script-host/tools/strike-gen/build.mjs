// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import fs from "node:fs";
import path from "node:path";
import { flyShips, shipDecls } from "./ships.mjs";
import { EXEMPT_WORLDS, bundleKit, className, finalSquads, hasMembers, idleSquads, registerIdle, registerWorld, slotMode, NAMED_TARGETS, waitClass, waitedSquads } from "./carry.mjs";
import { clearMarkers, mark } from "./markers.mjs";
import { flagDecls, flagStartup } from "./player_flags.mjs";
import { AT_REST } from "./recorded_data.mjs";
import { CARRY_CLASS, Enc, HDR, HELPERS, armedHelpers, withKit, OUT, Phase, Rows, World, classKey, classSuffix, comment, objectiveClass, write } from "./lib.mjs";

const ind = (text, n = 4) => text.split("\n").map((l) => (l ? " ".repeat(n) + l : l)).join("\n");

const rg = (r) => (/^0x/i.test(r) ? r : `"${r}"`); // a region whose name was not found is its hash

// What the shared wait decided per world (carry.mjs): read by the tests and printed by the generators' summary
export const SLOT_LOG = new Map();
const noteSlots = (world, bundle, slots) => {
  if (!SLOT_LOG.has(world)) SLOT_LOG.set(world, []);
  for (const s of slots) SLOT_LOG.get(world).push({ bundle, ref: s.ref, mode: s.mode, why: s.why });
};

// spec: see the world files
export function build(spec) {
  const world = new World(spec.world);
  const base = path.join(OUT, spec.world, "es");
  const root = path.join(base, spec.world);
  const sub = path.join(root, spec.world);
  const classes = new Map(); // suffix -> text
  let bossOf;
  const stats = { phases: spec.phases.length, bundles: spec.encounters.length, rows: {} };

  // A world whose own scripts already drive doors or point squads at an objective is left as it is (hand-tuned): the generic
  // rules below (doors, squad objective and task) are stand-ins for the worlds that do neither.
  const probe = spec.encounters.map((e) => { const p = new Enc(world, e.id ?? e.bundle); p.noArm = true; return e.body(p); });
  const handTuned = !spec.generic && probe.some((b) => /set_device_position|set_objective|set_task/.test(b));
  const listed = new Set(spec.phases.flatMap((p) => p.encs ?? []));
  const doorsOf = new Set(); // bundles whose script has open_doors()
  const opened = new Set();
  const deletes = new Set(); // of those, the encounters that also delete a door
  const lateOf = new Set(); // of those, the encounters whose spec says lateDoors: the phase script opens them itself

  // encounters first (their decls are registered while their text is built): every text is built before any is written, because the
  // squads of the world's last kill wait (carry.mjs finalSquads) are found from the encounters' and the phases' texts together
  const built = [];
  for (const e of spec.encounters) {
    const enc = new Enc(world, e.id ?? e.bundle);
    enc.noArm = handTuned;
    enc.taskOverrides = e.tasks;
    enc.orders = e.orders;
    let body = e.body(enc);
    // the lines of a multi-line call (see Enc.call) take the indent of the line they sit in
    let indent = "";
    body = body.split("\n").map((l) => {
      if (!l.startsWith("\u0001")) { indent = /^\s*/.exec(l)[0]; return l; }
      return indent + l.slice(1);
    }).join("\n");
    built.push({ e, enc, body: flyShips(enc, world.bundle(e.id ?? e.bundle).bundle, body) });
  }
  const finals = finalSquads(spec.phases, new Map(built.map(({ e, enc, body }) => [e.bundle, { body, arrays: enc.rows.arrays }])));
  const worldIdle = built.some(({ body }) => /\b(?:squads_spent|fight_idle)\(/.test(body));
  if (worldIdle) registerIdle(spec.world);
  for (const { e, enc, body: built0 } of built) {
    let body = built0;
    const idle = idleSquads(body, enc.rows.arrays);
    // The shared wait on a squad (carry.mjs): every squad the bundle's script waits on gets a wait instance, and a placement of it is marked.
    const slots = waitedSquads(body, enc.rows.arrays).filter((n) => enc.rows.has(n)).map((ref) => ({ ref, row: enc.rows.byName.get(ref) })).filter((x) => hasMembers(x.row))
      .map((x) => ({ ...x, ...slotMode(x, idle.has(x.ref) ? undefined : finals.get(e.bundle), NAMED_TARGETS[spec.world]) }));
    if (!EXEMPT_WORLDS.has(spec.world)) noteSlots(spec.world, e.bundle, slots);
    const kit = slots.length && !EXEMPT_WORLDS.has(spec.world) ? bundleKit(spec.world, slots, e.clockAfter, idle.size > 0) : null;
    if (kit) {
      // A squad without members is a place others appear at: placed, never alive, so a wait on it would have no end.
      const empty = waitedSquads(body, enc.rows.arrays).filter((n) => enc.rows.has(n) && !hasMembers(enc.rows.byName.get(n)));
      kit.defs = kit.defs.replace("def squad_gone(sq):\n", (m) => m + empty.map((ref) => `    if sq == ${ref}:\n        return true  # no members in the content: nothing to wait for\n`).join(""));
      const marked = new Set(slots.map((x) => x.ref));
      body = body.replace(/^(\s*)((?:\w+)(?:\[\d+\])?)\.place\(\)$/gm, (m, ind, ref) => (marked.has(ref) || ref === "sq" ? `${ind}carry_mark(${ref})\n${m}` : m));
      // A squad that is only placed through one named member (`<squad>__<member>.place()`) is marked there.
      body = body.replace(/^(\s*)(\w+?)__\w+\.place\(\)$/gm, (m, ind, ref) => (marked.has(ref) && !built0.includes(`${ref}.place()`) && !body.includes(`carry_mark(${ref})\n    ${ref}__`) ? `${ind}carry_mark(${ref})\n${m}` : m));
      classes.set(className(spec.world), waitClass(spec.world));
      registerWorld(spec.world);
    }
    const obj = enc.objective();
    const noTasks = !!obj && !Array.isArray(obj.tasks);
    let doorText = "";
    if (!handTuned && listed.has(e.bundle)) {
      const doors = enc.doors(e.doors).filter((n) => !new RegExp(`\\b${n}(\\[[^\\]]*\\])?\\.(create|set_device_position)\\(`).test(body));
      if (doors.length) {
        doorsOf.add(e.bundle);
        if (/o_gate\w*\.delete_object\(|o_\w*door\w*\.delete_object\(/.test(body)) deletes.add(e.bundle);
        const lines = doors.map((n) => (enc.rows.arrays.has(n)
          ? `    for door in ${n}:\n        door.create()\n        door.set_device_position(1)`
          : [`    ${n}.create()`, ...(AT_REST[`${spec.world}/${e.bundle}`]?.split(" ").includes(n) ? [] : [`    ${n}.set_device_position(1)`])].join("\n")));
        doorText = `\n\n# stand-in (ours): opened when the area's objective starts; the trigger is not in the rows\ndef open_doors():\n${lines.join("\n")}`;
        if (e.lateDoors) {
          lateOf.add(e.bundle);
          doorText = `\n\n# ${e.lateDoors}\ndef shut_doors():\n${doors.map((n) => `    ${n}.create()`).join("\n")}\n\ndef open_doors():\n${doors.map((n) => `    ${n}.set_device_position(1)`).join("\n")}`;
        }
      }
    }
    const header = `${HDR.trim()}\n#\n# es\\${spec.world}\\${spec.world}\\${e.bundle}.es\n#\n${comment(e.header)}\n`;
    if (handTuned) body = body.replace(/^ *arm_squad\(\w+\)\n/gm, "");
    if (!kit) body = body.replace(/^ *carry_mark\(\w+\)\n/gm, "");
    const helpers = e.plain ? "" : handTuned ? (kit ? withKit(HELPERS, kit) : HELPERS) : armedHelpers(obj, noTasks, kit);
    const text = `${header}\n@activity_bundle(${e.id === undefined ? `"${e.bundle}"` : `0x${(e.id >>> 0).toString(16).padStart(8, "0")}`})\n${enc.emitDecls([...(e.extraDecls ?? []), ...shipDecls(body), ...(kit ? [kit.decls] : [])])}${helpers && `\n\n${helpers}`}${doorText}\n\n${body.trim()}${e.after ? `\n\n${e.after}` : ""}\n`;  // e.after stays out of handTuned's probe
    write(path.join(sub, `${e.bundle}.es`), text);
    stats.rows[e.bundle] = enc.rows.rows.length;
    stats.decls ??= {};
    stats.decls[e.bundle] = enc.decls.length;
  }

  // phases
  spec.phases.forEach((p, i) => {
    const ph = new Phase(world, spec.phaseBundle, p.name);
    if (!ph.rows.byName.has(p.name)) throw new Error(`no phase row ${p.name}`);
    const lines = [];
    for (const o of p.objectives ?? []) {
      const f = ph.flags(o);
      if (!ph.has(`${o}._player_objective`)) throw new Error(`${p.name}: no objective ${o}`);
      // p.loot: objectives whose _loot row the body enables; the material is the one on the objective's _squad row.
      f.loot = p.loot?.includes(o);
      f.count = p.count?.[o];  // the HUD counter x/total the recording shows
      if (f.loot) {
        const material = ph.rows.byName.get(`${p.name}.${o}._squad`)?.importIdent;
        if (!ph.has(`${o}._loot`) || !material) throw new Error(`${p.name}: ${o} has no loot row and material`);
        p.userImport = [...(p.userImport ?? []), `${o}.bind_loot("0x${material.toString(16).toUpperCase().padStart(8, "0")}")`];
      }
      const { cls, text } = objectiveClass(spec.world, f);
      classes.set(cls, text);
      lines.push(`${cls} ${o}`);
      if (f.trig && !f.vol) {
        const area = p.areas?.[o];
        if (!area) throw new Error(`${p.name}: ${o} needs an area`);
        p.userImport = [...(p.userImport ?? []), `${o}.bind_area(${area})`];
      }
    }
    for (const b of p.bare ?? []) {
      if (!ph.has(b)) throw new Error(`${p.name}: no row ${b}`);
      lines.push(`player_objective ${b}`);
    }
    for (const [type, n] of p.decls ?? []) {
      if (!ph.has(n) && !ph.has(`${n}[0]`)) throw new Error(`${p.name}: no row ${n}`);  // an array by its first row
      lines.push(`${type} ${n}`);
    }
    for (const [cls, n] of p.instances ?? []) {
      lines.push(`${cls} ${n}`);
    }
    // handles: a bundle the phase only calls (a console), whose doors it must not open
    for (const e of [...(p.encs ?? []), ...(p.handles ?? [])]) lines.push(`encounter_handle ${e}`);
    const trigLines = [];
    for (const pt of p.trigs ?? []) {
      const tv = pt.replace(/^pt_/, "tv_");
      if (!ph.has(pt) || !ph.has(tv)) throw new Error(`${p.name}: no ${pt} / ${tv}`);
      trigLines.push(`trigger_volume ${tv}`, `player_trigger ${pt} bind(${tv})`);
    }
    for (const m of p.monitors ?? []) {
      if (!ph.has(m)) throw new Error(`${p.name}: no ${m}`);
      trigLines.push(`player_monitor ${m}`);
    }
    for (const s of p.seqs ?? []) {
      if (!ph.has(s)) throw new Error(`${p.name}: no sequence ${s}`);
      trigLines.push(`sequence ${s}`);
    }
    // the first phase that lists an encounter with doors opens them, right after the phase's first announce()
    let pbody = p.body.trim();
    for (const en of p.encs ?? []) {
      if (!doorsOf.has(en)) continue;
      if (opened.has(en)) {
        // a hard wipe builds the encounter again and drops the doors an earlier phase opened: a zone phase opens them again
        // not where the encounter takes a door away again: opening them once more would put it back
        if (p.hardWipe && !lateOf.has(en) && !deletes.has(en)) pbody = `${en}.open_doors()  # opened in an earlier phase: again after a hard wipe\n${pbody}`;
        continue;
      }
      opened.add(en);
      const ls = pbody.split("\n");
      let at = ls.findIndex((l) => /\.announce\(\)/.test(l));
      if (at < 0) at = ls.findIndex((l) => /set_state\(e_activity_lifetime_state\.active\)/.test(l));
      const ind0 = at >= 0 ? /^\s*/.exec(ls[at])[0] : "";
      ls.splice(at + 1, 0, lateOf.has(en) ? `${ind0}${en}.shut_doors()  # stands shut until the step of the recorded opening` : `${ind0}${en}.open_doors()  # stand-in (ours): opened when the area's objective starts`);
      pbody = ls.join("\n");
    }
    const head = `${HDR.trim()}\n#\n# es\\${spec.world}\\${spec.world}\\${spec.world}_mission${i + 1}.esp\n#\n${comment(`Phase ${i + 1}, ${p.name}: ${p.comment}`)}\n`;
    const ui = p.userImport?.length ? `\ndef user_import():\n${ind(p.userImport.join("\n"))}\n` : "";
    const text = `${head}\n${p.hardWipe ? "@hard_wipe()\n" : ""}${[...lines, ...trigLines].join("\n")}\n\nscript init(): pass\n\n${p.outro ? "script complete():\n    c_lifetime_script_utilities.get_lifetime_sensor().end_game(30)  # the #506 scripts' usage (e.g. cosmo_portal_2), unverified" : "script complete(): pass"}\n${ui}${p.defs ? `\n${p.defs.trim()}\n` : ""}\nscript main():\n${ind(pbody)}\n`;
    write(path.join(sub, `${spec.world}_mission${i + 1}.esp`), text, (t) => mark(spec.world, p.name, t, ph.rows.byName));
  });

  clearMarkers(spec.world, spec.phases.map((p, i) => ({ phase: p.name, file: path.join(sub, `${spec.world}_mission${i + 1}.esp`) })), new Rows(world.bundle(spec.phaseBundle)).byName);
  for (const [cls, text] of classes) write(path.join(root, `${cls}.esu`), text);
  for (const [cls, text] of spec.extraClasses ?? []) write(path.join(root, `${cls}.esu`), text);
  // a class of the spec that holds wait instances (a prefab class, story-gen/batch9_common.mjs) needs the world's wait class and README note
  if ((spec.extraClasses ?? []).some(([, text]) => text.includes(`${className(spec.world)} cw_`))) {
    write(path.join(root, `${className(spec.world)}.esu`), waitClass(spec.world));
    registerWorld(spec.world);
  }
  if (spec.carry) write(path.join(root, `${spec.world}_carry.esu`), CARRY_CLASS(spec.world, spec.carry));

  // root
  const rootText = `${HDR.trim()}
#
# es\\${spec.world}\\${spec.world}.es
#
${comment(spec.rootComment)}
#
${spec.phases.map((p, i) => `#   ${spec.world}_mission${i + 1}.esp  ${p.name.padEnd(spec.pad ?? 28)} ${p.short}`).join("\n")}
#
${comment(spec.encountersComment ?? `The encounters are the strike's own bundles, each in the file named for its bundle (the FNV-1 of the file name is the bundle's group id; the export's bundle names were recovered that way).`)}

@activity_bundle("${spec.phaseBundle}")
${comment(spec.regionsComment)}
${spec.sliceNote ? `${spec.sliceNote}\n` : ""}@activity("${spec.world}")
@start_slice(${rg(spec.start[0])}${spec.start[1] ? `, "${spec.start[1]}"` : ""})
${spec.phases.map((p) => `@phase("${p.name}", ${rg(p.region)})`).join("\n")}

${spec.phases.map((p, i) => `${spec.world}_mission${i + 1} ${p.name}`).join("\n")}

${spec.rootDoors ? `# doors of the activity's own bundle that no phase holds (stand-in: opened at the start, never shut)\n${spec.rootDoors.map((d) => `object ${d}`).join("\n")}\n\n` : ""}${spec.rootDecls ? `${spec.rootDecls}\n\n` : ""}${flagDecls(spec.world)}@startup()
script ss_${spec.world}():
    print("script startup")
${flagStartup(spec.world)}${(spec.rootDoors ?? []).map((d) => `    ${d}.create()\n    ${d}.set_device_position(1)\n`).join("")}    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)
${spec.rootDefs ? `\n${spec.rootDefs}\n` : ""}`;
  write(path.join(root, `${spec.world}.es`), rootText);
  return stats;
}

export const READY = `sleep_until(c_player_script_utilities.all_players_are_ready())
c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.active)`;


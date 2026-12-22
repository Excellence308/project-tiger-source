// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The World's Grave (act_moon_m3_lowercitadel): the door object o_m3_doors is moved with the four gates, and the scan console
// o_m3_console_scan goes out as a device: created as the guards go in and again when they are dead, then moved to 0.3, and to 1 as the
// reference's scan timeline ends. The door and the console follow the 56578 reference notes; the gates are a stand-in, ours. The text tests need nothing private; the replay needs
// the content export (D1_BUNDLES_DIR) and skips without it. Offline: the host's object rows in a script replay with the lab
// assist. Nothing here says a door opens or a console shows in game.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const W = "act_moon_m3_lowercitadel";
const DIR = resolve(HERE, "../../../ps4/scripts/56578", W);
const read = (f) => readFileSync(join(DIR, "es", W, W, f), "utf8");
const ENC = "enc_strength_m3";

describe("script text", () => {
  it("o_m3_doors is created and moved to 1 as the guards go in, and created again (not moved) when they are dead", () => {
    const t = read(`${ENC}.es`);
    const kill = t.slice(t.indexOf("script open_fight():"), t.indexOf("script at_intro():"));
    assert.ok(kill.indexOf("o_m3_doors.set_device_position(1)") > kill.indexOf("o_m3_doors.create()"), "moved after the create");
    const open = t.slice(t.indexOf("def open_doors():"), t.indexOf("\ndef ", t.indexOf("def open_doors():") + 5));
    assert.ok(!open.includes("o_m3_doors"), "the gates' stand-in leaves the door to the script");
    const scan = t.slice(t.indexOf("script wake_console():"), t.indexOf("def begin_defend():"));
    assert.ok(scan.includes("o_m3_doors.create()") && !scan.includes("o_m3_doors.set_device_position"), "created again, not moved");
  });
  it("the scan console is created, moved to 0.3 and then 1 by the defence script, begun once the placement object is used", () => {
    const t = read(`${ENC}.es`);
    assert.match(t, /def begin_interact\(\):\n    wake_console\.wake\(\)/);
    assert.match(t, /script wake_console\(\):\n    pt_bubble\.reset\(\)\n    o_m3_console_scan\.create\(\)/);
    assert.match(t, /def begin_defend\(\):\n    scan_run\.wake\(\)/);
    assert.match(t, /script scan_run\(\):[\s\S]*\n    o_m3_console_scan\.set_device_position\(0\.3\)[\s\S]*\n    o_m3_console_scan\.set_device_position\(1\)\n/);
    const p = read(`${W}_mission4.esp`);
    assert.ok(p.indexOf(`${ENC}.begin_defend()`) > p.indexOf("pf_obj_strength_interact_place.used()"), "after the use");
    assert.ok(p.indexOf(`${ENC}.begin_defend()`) > p.indexOf("pf_obj_strength_interact.finish()"));
  });
  it("the first phase that lists the encounter still calls open_doors() once", () => {
    const p = read(`${W}_mission3.esp`);
    assert.equal(p.split(`${ENC}.open_doors()`).length, 2);
  });
});

const exportPath = bundlesPathFor(W, process.env);
const skip = exportPath ? false : "no content export (set D1_BUNDLES_DIR)";
if (skip) console.log(`# skipped: ${skip}`);

describe("The World's Grave on the content export", { skip }, () => {
  it("sends o_m3_doors at position 1 and the scan console at position 0 then 1, and still completes", async () => {
    const bs = await loadBullshcript();
    const bundles = readBundlesFile(exportPath);
    const index = new Map(); // "bundle:typeIndex" -> row name
    for (const b of bundles.bundles) for (const r of b.rows) if (r.typeId === 4) index.set(`${b.bundle}:${r.typeIndex}`, r.name);
    const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, DIR), bundles);
    const session = await ActivitySession.create({
      activity: W,
      assist: { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds: 20 }, // ours
      bs,
      bundles,
      emit: () => undefined,
      incidents: IncidentTable.load(),
      phaseIndex: 0,
      scripts: synth.scripts,
    });
    const out = [...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })];
    for (let tick = 1; tick <= 1500 * session.tickHz; tick++) {
      const o = session.handle({ now: tick, type: "tick" });
      out.push(...o);
      if (o.some((m) => m.type === "activity_complete")) break;
    }
    const positions = new Map(); // row name -> device positions in the order sent
    for (const m of out) {
      if (m.type !== "rows") continue;
      for (const c of m.changes) {
        if (c.kind !== "object" || c.state?.device === undefined) continue;
        const n = index.get(`${c.item.bundle}:${c.item.typeIndex}`);
        if (!positions.has(n)) positions.set(n, []);
        positions.get(n).push(c.state.device.position);
      }
    }
    assert.ok(positions.get("o_m3_doors").length >= 1 && positions.get("o_m3_doors").every((p) => p === 1), "the door object is moved to 1 and never back");
    const scan = positions.get("o_m3_console_scan");
    assert.equal(scan[0], Math.fround(0.3), "the scan console starts at 0.3 when the console is used");
    assert.equal(scan.at(-1), 1, "and ends scanned");
    assert.deepEqual(scan, [...scan].sort((x, y) => x - y), "its position only rises");
    for (const g of ["rush", "intro", "selection", "selection_b"]) assert.deepEqual(positions.get(`o_gate_${g}`), [1], `gate ${g}`);
    assert.ok(out.some((m) => m.type === "activity_complete"), "activity_complete");
  });
});

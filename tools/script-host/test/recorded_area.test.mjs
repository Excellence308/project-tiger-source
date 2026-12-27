// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Objects and orders a recording of the original has earlier or later than the scripts had them (tools/strike-gen/
// recorded_area.mjs and SITES): the listed rows are made as the mission starts, Winter's Run's hatch opens after the
// defence, and Eye of a Gate Lord's pillar shows its charge. The text tests need nothing private; the replays need the
// content export (D1_BUNDLES_DIR) and skip without it. Offline: nothing here says anything is seen in game.

import assert from "node:assert/strict";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { basename, join } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { overlaySet } from "../tools/replay-generated.mjs";
import { withPositions, worldScripts } from "../tools/strike-gen/recorded.mjs";
import { fnv1 } from "../tools/strike-gen/h.mjs";
import { AREA_OBJECTS, CREATE_POSITIONS, CREATE_POSITIONS_IN } from "../tools/strike-gen/recorded_area.mjs";
import { POSITIONS } from "../tools/strike-gen/recorded_positions.mjs";

const SCRIPTS = fileURLToPath(new URL("../../../ps4/scripts/56578", import.meta.url));
const WORLDS = [...new Set(AREA_OBJECTS.map(([w]) => w))];
const read = (w, file) => readFileSync(join(SCRIPTS, w, "es", w, file), "utf8").replace(/\r/g, "");

describe("script text", () => {
  it("no object a recording makes away from position 0 is created without that position", () => {
    let conflux = 0;
    for (const world of readdirSync(SCRIPTS).filter((w) => existsSync(join(SCRIPTS, w, "es")))) {
      const files = worldScripts(world).map((file) => [file, readFileSync(file, "utf8").replace(/\r/g, "")]);
      for (const [i, [file, text]] of withPositions(files, world).entries()) assert.equal(text, files[i][1], `${file}: regenerate`);
      for (const [file, text] of files) {
        const lines = text.split("\n").map((l) => l.trim());
        lines.forEach((line, n) => {
          const at = /(?:^|\.)(o_vex_(?:network_block|block_network)_a|\w+_vexblock_a)\.create\(\)$/.exec(line);
          if (!at) return;
          assert.equal(lines[n - 1], `${line.slice(0, -".create()".length)}.snap_device_position(1)`, file);
          conflux++;
        });
      }
    }
    assert.ok(conflux >= 39, `${conflux} confluxes`);
  });
  it("every listed world has scripts that make its area objects, and none of them is explosive", () => {
    for (const [world, , names] of AREA_OBJECTS) {
      assert.ok(existsSync(join(SCRIPTS, world, "es")), world);
      assert.ok(areaRows(world).length, world);
      assert.ok(!/explosive/.test(names), `${world}: ${names}`);
    }
  });
  it("Winter's Run's hatch opens after the defence, in both worlds", () => {
    for (const world of ["venus_portal_2", "venus_portal_2_redux"]) {
      const text = read(world, join(world, `${world}_mission4.esp`));
      assert.equal(text.split("o_fallen_door.set_device_position(1)").length, 2, world);
      assert.ok(text.indexOf("o_fallen_door.set_device_position(1)") > text.indexOf("pf_defend_ghost.finish()"), world);
    }
  });
});

const dir = process.env.D1_BUNDLES_DIR;

// The bundle a script file is for, and the positions a world's scripts order, each for one row: "bundle:name". A row is named
// in its bundle's own script, or as `<that script>.<row>`.
const bundleOf = (text) => {
  const id = /^@activity_bundle\(\s*(0x[0-9a-fA-F]+|"[^"]+")/m.exec(text)?.[1];
  return id === undefined ? undefined : id.startsWith("0x") ? Number(id) >>> 0 : fnv1(id.slice(1, -1));
};
function ordersOf(files) {
  const bundles = new Map(files.map(([file, text]) => [basename(file).replace(/\.\w+$/, ""), bundleOf(text)]));
  return files.flatMap(([file, text]) => [...text.matchAll(/([\w.[\]]+)\.set_device_position\(\s*([\d.]+)/g)].map((m) => {
    const [first, ...rest] = m[1].split(".");
    const [bundle, name] = bundles.get(first) !== undefined ? [bundles.get(first), rest.join(".")] : [bundleOf(text), m[1]];
    return { row: `${bundle}:${name}`, position: Number(m[2]), file, index: m.index };
  }));
}

// a round that starts over: the script has made the row before, so this pose is the next round's
const again = (text, ref, index) => { const i = text.indexOf(`${ref}.create()`); return i >= 0 && i < index; };

it("a listed row the recording moves on from its first pose is ordered later by its script", () => {
  const stays = [];
  for (const world of readdirSync(SCRIPTS).filter((w) => existsSync(join(SCRIPTS, w, "es")))) {
    const files = worldScripts(world).map((file) => [file, readFileSync(file, "utf8").replace(/\r/g, "")]);
    const orders = ordersOf(files);
    for (const [file, text] of files) {
      const bundle = bundleOf(text);
      for (const snap of text.matchAll(/([\w.[\]]+)\.snap_device_position\(([\d.]+)\)/g)) {
        const [, ref, value] = snap;
        if (/(^|\.)o_vex_(network_block|block_network)_a$/.test(ref)) continue;  // a scan takes a conflux down
        // The Dark Beyond's gate: this snap repeats its open order after the film, it is not the pose the gate is made with
        if (bundle === 0x43f9e8c0 && ref === "o_gate_intro") continue;
        const others = Object.entries(POSITIONS).filter(([b]) => Number(b) === bundle).flatMap(([, sets]) =>
          Object.entries(sets).filter(([, names]) => names.split(" ").includes(ref)).flatMap(([set]) => set.split(",").map(Number)))
          .filter((p) => p !== Number(value));
        // later: after the create in its own file, or in another file of the world
        const given = orders.filter((o) => o.row === `${bundle}:${ref}` && (o.file !== file || o.index > snap.index || again(text, ref, snap.index)));
        if (others.length && !given.some((o) => others.includes(o.position))) stays.push(`${world} ${bundle?.toString(16)}:${ref} ${value} -> ${[...new Set(others)]}`);
      }
    }
  }
  assert.deepEqual(stays, []);
});

// the object rows a world's replay makes and orders, up to `seconds` of script time
async function replay(bs, world, seconds, phaseIndex = 0, pastEnd = false) {
  const top = join(SCRIPTS, world);
  const bundles = readBundlesFile(bundlesPathFor(world, process.env));
  const session = await ActivitySession.create({ activity: world, assist: { seconds: 20, kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]) },
    bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex, scripts: overlaySet(bs.api, top, top) });
  const names = new Map(bundles.bundles.flatMap((b) => b.rows.map((r) => [`${b.bundle >>> 0}:${r.typeId}:${r.typeIndex}`, r.name])));
  const events = [];
  let done = false;
  const take = (messages, t) => {
    for (const m of messages) {
      if (m.type === "activity_complete") done = true;
      for (const c of m.type === "rows" ? m.changes : []) {
        const name = names.get(`${c.item.bundle >>> 0}:${c.item.typeId}:${c.item.typeIndex}`);
        if (!c.initial) events.push({ t, name, bundle: c.item.bundle >>> 0, state: c.state, objective: c.kind === "playerObjective" });
      }
    }
  };
  take(session.handle({ type: "start" }), 0);
  take(session.handle({ key: "0", type: "player_spawned" }), 0);
  for (let i = 1; i <= seconds * session.tickHz && (pastEnd || !done); i++) take(session.handle({ now: i, type: "tick" }), i / session.tickHz);
  return { events, bundles, done };
}

describe("replays", { skip: dir ? false : "D1_BUNDLES_DIR is not set (the content export)" }, () => {
  it("every listed row is made as the mission starts, in all listed worlds", async () => {
    const bs = await loadBullshcript();
    const late = [];
    for (const world of WORLDS) {
      const { events, bundles } = await replay(bs, world, 5);
      const made = new Set(events.filter((e) => e.state.present).map((e) => `${e.bundle}:${e.name}`));
      for (const [, bundle, names] of AREA_OBJECTS.filter(([w]) => w === world)) {
        const rows = bundles.bundles.find((b) => b.bundle >>> 0 === bundle).rows;
        for (const name of names.split(" ")) {
          const want = name.endsWith("[]") ? rows.filter((r) => r.name.startsWith(`${name.slice(0, -1)}`)).map((r) => r.name) : [name];
          assert.ok(want.length, `${world}: ${name}`);
          late.push(...want.filter((n) => !made.has(`${bundle}:${n}`)).map((n) => `${world}: ${n}`));
        }
      }
    }
    assert.deepEqual(late, []);
  });
  it("every world with a Vex conflux in its export makes it when its area loads", async () => {
    const bs = await loadBullshcript();
    const missing = [];
    for (const world of readdirSync(SCRIPTS).filter((w) => !w.startsWith("patrol_") && existsSync(join(SCRIPTS, w, "es", w, `${w}.es`)) && existsSync(bundlesPathFor(w, process.env) ?? ""))) {
      const rows = readBundlesFile(bundlesPathFor(world, process.env)).bundles.flatMap((b) => b.rows.filter((r) => /^(o_vex_(network_block|block_network)_a|\w+_vexblock_a)$/.test(r.name)).map((r) => `${b.bundle >>> 0}:${r.name}`));
      if (!rows.length) continue;
      const { events } = await replay(bs, world, 5);
      const made = new Set(events.filter((e) => e.state.present).map((e) => `${e.bundle}:${e.name}`));
      missing.push(...rows.filter((r) => !made.has(r)).map((r) => `${world} ${r}`));
    }
    assert.deepEqual(missing, []);
  });
  // A film moves the party's list to another slice set of the phase's region; a row of a bundle that set does not list stays on
  // the client, which then ignores what is ordered for it (seen in the lab). Read from the scripts' text: a phase is a film's
  // when its mission file holds one, and what a phase calls is followed by name.
  it("no row made before a film that drops its bundle is deleted or moved after it", () => {
    // Chamber of Night's gates are made open and only ordered open again, so it does not matter that the film leaves them deaf
    // (seen open after it in the lab, 26 December).
    const known = ["blocker", "exit", "intro"].map((n) => `act_moon_m5_strength 43f9e8c3:o_gate_${n}`);
    const late = [];
    for (const world of readdirSync(SCRIPTS)) {
      const exported = bundlesPathFor(world, process.env);
      if (!existsSync(join(SCRIPTS, world, "es", world, `${world}.es`)) || !existsSync(exported ?? "")) continue;
      const root = read(world, `${world}.es`);
      const phases = [...root.matchAll(/^(\w+_mission\d+) (\w+)$/gm)];
      if (!phases.length) continue;
      const region = new Map([...root.matchAll(/^@phase\("([^"]+)",\s*"([^"]+)"/gm)].map((m) => [m[1], fnv1(m[2])]));
      const { slices } = JSON.parse(readFileSync(exported, "utf8"));
      const units = new Map(worldScripts(world).map((file) => {
        const text = readFileSync(file, "utf8").replace(/\r/g, "").replace(/#.*$/gm, "");
        const found = [...text.matchAll(/^((?:@\w+\(\)\n)?)(?:def|script) (\w+)\(.*\n((?:(?:[ \t].*)?\n)*)/gm)];
        return [basename(file).replace(/\.\w+$/, ""), { text, bundle: bundleOf(text), blocks: new Map(found.map((m) => [m[2], m[3]])),
          startup: found.filter((m) => m[1].startsWith("@startup")).map((m) => m[2]) }];
      }));
      // the creates, deletes and position orders reached from these blocks
      const reach = (entries) => {
        const seen = new Set();
        const ops = [];
        const visit = (stem, block) => {
          const unit = units.get(stem);
          const body = unit?.blocks.get(block);
          if (body === undefined || seen.has(`${stem}:${block}`)) return;
          seen.add(`${stem}:${block}`);
          for (const [, ref, op] of body.matchAll(/([\w.[\]]+)\.(create|delete_object|set_device_position)\(/g)) {
            const [first, ...rest] = ref.split(".");
            const other = units.get(first)?.bundle;
            const [bundle, name] = other !== undefined ? [other, rest.join(".")] : [unit.bundle, ref];
            if (bundle !== undefined) ops.push({ row: `${bundle.toString(16)}:${name}`, bundle, op });
          }
          for (const [, owner, called] of body.matchAll(/(?<![\w.])(?:(\w+)\.)?(\w+)(?:\.wake)?\(/g)) visit(units.has(owner) ? owner : stem, units.has(owner) || !owner ? called : owner);
        };
        for (const [stem, block] of entries) visit(stem, block);
        return ops;
      };
      const load = reach([...units].flatMap(([stem, u]) => u.startup.map((block) => [stem, block])));
      const inPhase = phases.map(([, cls]) => reach([...units.get(cls).blocks.keys()].map((block) => [cls, block])));
      const sets = phases.map(([, , phase]) => slices.filter((s) => s.region_hash === region.get(phase)));
      const film = phases.map(([, cls]) => /(?:_cutscene|_cinematic) \w+|cine\w*\.play\(/.test(units.get(cls).text));
      for (const [row, { bundle }] of new Map([...load, ...inPhase.flat()].map((o) => [o.row, o]))) {
        const creates = (ops) => ops.some((o) => o.row === row && o.op === "create");
        const made = creates(load) ? sets.findIndex((ss) => ss.some((s) => s.bundles.includes(bundle))) : inPhase.findIndex(creates);
        if (made < 0) continue;
        let dropped = false;
        for (let k = made; k < phases.length; k++) {
          const again = k > made && creates(inPhase[k]);
          dropped = !again && (dropped || (film[k] && sets[k].some((s) => !s.bundles.includes(bundle))));
          if (dropped && inPhase[k].some((o) => o.row === row && o.op !== "create")) {
            late.push(`${world} ${row}`);
            break;
          }
        }
      }
    }
    assert.deepEqual(late.sort(), known);
  });
  // The conflux rows of every world's export, by the bare names they have. Left out: a patrol's host shares the public area,
  // whose script (ambient_mars, ambient_venus) makes it; the others have no console beside them in any script and no recording shows them as
  // one: the Undying Mind's arena blocks move through partial positions with the fight, the two others are never recorded.
  it("every world's conflux rows are made by its scripts", () => {
    const leftOut = ["patrol_plains_com01:o_vex_block_network_a", "patrol_shat_com01:o_vex_network_block_a", "quest_rock:o_vex_block",
      ...["mars_portal_3", "mars_portal_3_com01"].flatMap((w) => ["o_vex_block", "o_vex_block_1"].map((n) => `${w}:${n}`)),
      ...[1, 2, 3, 4].map((n) => `strike_lobster:o_vex_block_${n}`)];
    const missing = [];
    let rows = 0;
    for (const world of readdirSync(SCRIPTS).filter((w) => existsSync(join(SCRIPTS, w, "es")) && existsSync(bundlesPathFor(w, process.env) ?? ""))) {
      const text = worldScripts(world).map((file) => readFileSync(file, "utf8")).join("\n");
      for (const { name, typeId } of readBundlesFile(bundlesPathFor(world, process.env)).bundles.flatMap((b) => b.rows)) {
        if (typeId !== 4 || !/^o_(vex_(network_block|block_network)_a|\w*vexblock_a|vex_block(_\d)?|block)$/.test(name)) continue;
        rows++;
        if (!new RegExp(`(^|[\\s.])${name}\\.create\\(`, "m").test(text)) missing.push(`${world}:${name}`);
      }
    }
    assert.ok(rows >= 40, `${rows} conflux rows`);
    assert.deepEqual(missing.sort(), leftOut.sort());
  });
  it("A Rising Tide's last conflux stands from the start and goes about 10 s after the closing scan", async () => {
    // the party stays for the end-of-game countdown, so the replay runs past the completion
    const { events } = await replay(await loadBullshcript(), "act_mars_m06_subway", 900, 0, true);
    const of = (name) => events.filter((e) => e.name === name && e.state.device).map((e) => [e.t, Math.round(e.state.device.position * 10) / 10]);
    const conflux = of("o_m06_subway_vexblock_a");
    const scanned = of("phase_m06_subway_close.pf_placement_subway_interact._object").find(([, p]) => p === 1);
    assert.equal(conflux[0]?.[1], 1, String(conflux));
    assert.equal(conflux.at(-1)[1], 0, String(conflux));
    assert.ok(Math.abs(conflux.at(-1)[0] - scanned[0] - 10) < 1, `${scanned} then ${conflux.at(-1)}`);
  });
  it("The Black Garden's Heart stands from the start and moves at the fight's steps", async () => {
    const { events } = await replay(await loadBullshcript(), "act_mars_m07_lowergarden", 3600, 0, true);
    const of = (n) => events.filter((e) => e.name === `sp_specops_heart.o_${n}` && e.state.present);
    // a create without a position stands at 0: the positions ordered after it, without repeats
    const steps = (n) => of(n).map((e) => Math.round((e.state.device?.position ?? 0) * 10) / 10).filter((p, i, all) => p !== all[i - 1]);
    for (const [n, want] of [["heart", [0, 1]], ["spectacle", [0, 1]], ["collar_illum", [0, 1]], ["statue_a", [0, 0.3]], ["statue_b", [0, 0.3]], ["statue_c", [0, 0.3]],
      ["dumpling_control", [0, 1, 0]], ["dumpling_control_notrans", [0, 1, 0]]]) {
      assert.ok(of(n)[0]?.t < 1, `${n} from the start: ${of(n)[0]?.t}`);
      assert.deepEqual(steps(n), want, n);
    }
  });
  it("sends every listed create with its position, with no row setting on", async () => {
    for (const key of Object.keys(process.env)) if (key.startsWith("D1_AH_SCRIPTS_")) delete process.env[key];
    const bs = await loadBullshcript();
    const at = (table) => Object.entries(table).flatMap(([bundle, values]) => Object.entries(values).flatMap(([value, names]) => names.split(" ").map((n) => [`${Number(bundle)}:${n}`, Number(value)])));
    const wrong = new Set();
    const sent = new Set();
    for (const world of readdirSync(SCRIPTS).filter((w) => existsSync(join(SCRIPTS, w, "es")) && existsSync(bundlesPathFor(w, process.env) ?? ""))) {
      const text = worldScripts(world).map((file) => readFileSync(file, "utf8")).join("\n");
      const orders = ordersOf(worldScripts(world).map((file) => [file, readFileSync(file, "utf8").replace(/\r/g, "")]));
      if (!text.includes(".snap_device_position(")) continue;
      const listed = new Map([...at(CREATE_POSITIONS), ...Object.entries(CREATE_POSITIONS_IN[world] ?? {}).map(([k, v]) => [`${Number(k.slice(0, 10))}${k.slice(10)}`, Number(v)])]);
      for (let phase = 0; phase < Math.max(1, (text.match(/^@phase\(/gm) ?? []).length); phase++) {
        // a new object's first write holds its components back; the position comes with the next one of that incarnation
        const made = new Map();
        const { events, done } = await replay(bs, world, 5, phase);
        for (const e of events) {
          const value = listed.get(`${e.bundle}:${e.name}`);
          if (value === undefined || !e.state.present) continue;
          const once = `${e.bundle}:${e.name}:${e.state.incarnation}`;
          const at = made.get(once) ?? made.set(once, { row: `${e.bundle}:${e.name}`, name: e.name, value }).get(once);
          at.device ??= e.state.device;
          sent.add(`${world}:${e.bundle}:${e.name}`);
        }
        for (const { row, name, value, device } of made.values()) {
          if (device === undefined && done) continue;  // the activity was over before the next write
          // the script may already have ordered another position: then it is one the script gives this row
          const moved = orders.some((o) => o.row === row && o.position !== value && Math.abs(device?.position - o.position) <= 1e-6);
          if (device === undefined || (!moved && Math.abs(device.position - value) > 1e-6)) wrong.add(`${world} ${name} ${JSON.stringify(device)}`);
        }
      }
    }
    assert.deepEqual([...wrong], []);
    assert.ok([...sent].filter((s) => /:o_vex_(network_block|block_network)_a$/.test(s)).length >= 38, "confluxes sent");
    console.log(`# ${sent.size} listed rows sent`);
  });
  it("Eye of a Gate Lord's pillar shows its charge and ends at 0", async () => {
    const { events } = await replay(await loadBullshcript(), "act_venus_m07_northern_tides", 3600);
    const pillar = events.filter((e) => e.name?.endsWith("pf_boss_pillar.o_altar") && e.state.device).map((e) => Math.round(e.state.device.position * 10) / 10);
    assert.ok(pillar.includes(0.1), String(pillar));
    assert.equal(pillar.at(-1), 0);
  });
});

// Every make_area() of a world: "bundle:name" of the rows it makes, from the scripts that hold one.
function areaRows(world) {
  const top = join(SCRIPTS, world, "es", world);
  const files = [join(top, `${world}.es`), ...readdirSync(join(top, world)).filter((f) => f.endsWith(".es")).map((f) => join(top, world, f))];
  return files.flatMap((file) => {
    const text = readFileSync(file, "utf8").replace(/\r/g, "");
    const body = /^def make_area\(\):\n((?: {4}.*\n|\n)+)/m.exec(text)?.[1];
    if (!body) return [];
    const at = /^@activity_bundle\(("?)(\w+)\1\)/m.exec(text)[2];
    const bundle = at.startsWith("0x") ? Number(at) >>> 0 : [...at].reduce((h, c) => (Math.imul(h, 0x01000193) ^ c.charCodeAt(0)) >>> 0, 0x811c9dc5);
    return [...body.matchAll(/^ {4}(.+)\.create\(\)$/gm)].map((m) => `${bundle}:${m[1]}`);
  });
}

// the phases (by index) a world's party can wipe in
function wipePhases(world) {
  const root = read(world, `${world}.es`);
  return [...root.matchAll(/^(\w+_mission\d+) \w+$/gm)].flatMap((m, i) => (/^@hard_wipe\(\)$/m.test(read(world, join(world, `${m[1]}.esp`))) ? [i] : []));
}

describe("hard wipes", { skip: dir ? false : "D1_BUNDLES_DIR is not set (the content export)" }, () => {
  it("leave every row a make_area() makes standing as it stood, in every phase that can wipe", async () => {
    const bs = await loadBullshcript();
    const lost = [];
    let wiped = 0;
    for (const world of readdirSync(SCRIPTS).filter((w) => existsSync(join(SCRIPTS, w, "es", w, `${w}.es`)))) {
      const rows = areaRows(world);
      if (!rows.length) continue;
      const bundles = readBundlesFile(bundlesPathFor(world, process.env));
      const names = new Map(bundles.bundles.flatMap((b) => b.rows.map((r) => [`${b.bundle >>> 0}:${r.typeId}:${r.typeIndex}`, r.name])));
      // ready only: the phase stays at its first step; all kinds: it goes on, and its encounters write, which restarts them at a wipe
      for (const [phaseIndex, kinds] of wipePhases(world).flatMap((i) => [[i, ["ready"]], [i, ["squad", "trigger", "interactable", "cinematic", "ready"]]])) {
        const top = join(SCRIPTS, world);
        const session = await ActivitySession.create({ activity: world, assist: { seconds: 2, kinds: new Set(kinds) }, bs, bundles, emit: () => undefined,
          incidents: IncidentTable.load(), phaseIndex, scripts: overlaySet(bs.api, top, top) });
        const now = new Map(); // "bundle:name" -> [present, device position]
        const take = (messages) => {
          for (const m of messages) {
            for (const c of m.type === "rows" ? m.changes : []) {
              if (c.kind === "object") now.set(`${c.item.bundle >>> 0}:${names.get(`${c.item.bundle >>> 0}:${c.item.typeId}:${c.item.typeIndex}`)}`, [c.state.present, c.state.device?.position ?? 0]);
            }
          }
        };
        let tick = 0;
        const run = (seconds) => {
          for (const end = tick + seconds * session.tickHz; tick < end; ) take(session.handle({ now: ++tick, type: "tick" }));
          return new Map(rows.map((r) => [r, String(now.get(r))]));
        };
        take(session.handle({ type: "start" }));
        take(session.handle({ key: "0", type: "player_spawned" }));
        const before = run(20); // long enough for the phase's encounters to write, which is what restarts them
        if (!session.runtime.hardWipeArmed) continue; // the assist has carried the script past the phases that can wipe
        take(session.handle({ type: "hard_wipe" }));
        const after = run(10);
        wiped += 1;
        lost.push(...rows.filter((r) => before.get(r) !== after.get(r)).map((r) => `${world} phase ${phaseIndex + 1} ${r}: ${before.get(r)} -> ${after.get(r)}`));
      }
    }
    console.log(`# hard wipes replayed: ${wiped}`);
    assert.ok(wiped > 0);
    assert.deepEqual(lost, []);
  });
});

// Gates and doors that shut the way on once they stand (hosted runs, 26 and 27 December 2026), so nothing makes them.
for (const [title, world, file, area, phases] of [
  ["The Wakening's Strength gates", "act_moon_m7_selection", "enc_strength_m7", 0x7da1d57c, [0, 1]],
  ["The Buried City's atrium doors", "act_mars_m03_penthouse", "enc_atrium_m03", 0x338ed9cb, [2, 3]],
]) {
  it(`${title} are never made, before or after the area loads`, { skip: dir ? false : "D1_BUNDLES_DIR is not set (the content export)" }, async () => {
    const bs = await loadBullshcript();
    const top = join(SCRIPTS, world);
    // the rows of the area's make_area(); the atrium's other doors were always made
    const doors = [.../^def make_area\(\):\n((?: {4}.*\n)+)/m.exec(read(world, join(world, `${file}.es`)))[1].matchAll(/(\w+)\.create\(\)/g)].map((m) => m[1]);
    assert.ok(doors.length >= 4);
    const names = new Map(readBundlesFile(bundlesPathFor(world, process.env)).bundles.find((b) => b.bundle >>> 0 === area).rows.map((r) => [`${r.typeId}:${r.typeIndex}`, r.name]));
    for (const phaseIndex of phases) {
      const session = await ActivitySession.create({ activity: world, bs, bundles: readBundlesFile(bundlesPathFor(world, process.env)), emit: () => undefined,
        incidents: IncidentTable.load(), phaseIndex, scripts: overlaySet(bs.api, top, top) });
      const made = [];
      const take = (messages) => made.push(...messages.flatMap((m) => (m.type === "rows" ? m.changes : []))
        .filter((c) => c.kind === "object" && c.item.bundle >>> 0 === area && c.state.present).map((c) => names.get(`${c.item.typeId}:${c.item.typeIndex}`)).filter((n) => doors.includes(n)));
      let tick = 0;
      const run = (seconds) => { for (const end = tick + seconds * session.tickHz; tick < end; ) take(session.handle({ now: ++tick, type: "tick" })); };
      take(session.handle({ bundles: [1], type: "active_bundles" }));
      take(session.handle({ type: "start" }));
      take(session.handle({ key: "0", type: "player_spawned" }));
      run(6);
      take(session.handle({ bundles: [1, area], type: "active_bundles" }));
      run(6);
      assert.deepEqual([...new Set(made)], [], `started in phase ${phaseIndex + 1}`);
    }
  });
}

// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The dialogue, sounds and music written from tools/strike-gen/sequences.tsv. The text checks run anywhere; the writer's plan
// and the replay need the private content export (D1_BUNDLES_DIR) and skip without it. Offline: the host's sequence rows in a
// script replay with synthetic assists. Nothing here says a line is heard in game.

import assert from "node:assert/strict";
import { appendFileSync, cpSync, existsSync, mkdtempSync, readFileSync, readdirSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { CLOSE, OPEN, applySequences, lines, sequenceMeta } from "../tools/strike-gen/sequences.mjs";

const SCRIPTS = fileURLToPath(new URL("../../../ps4/scripts/56578", import.meta.url));
const read = (f) => readFileSync(f, "utf8").replace(/\r/g, "");
const scriptsOf = (dir) => readdirSync(dir, { recursive: true }).map(String).filter((f) => /\.es[pu]?$/.test(f));
const list = lines();
const written = list.filter((l) => l.left_out === "-");
const callOf = (l) => (l.op.startsWith("mask:") ? `cue_mask(${l.op.slice(5)})` : `cue_${l.op}()`);
const escape = (s) => s.replace(/[()[\].]/g, "\\$&");
const leafOf = (l) => l.row.split(".").at(-1).replace(/\[.*$/, "");

const blocks = (text) => [...text.matchAll(new RegExp(`^${OPEN.replace(/[()]/g, "\\$&")}\\n([\\s\\S]*?)^${CLOSE}$`, "gm"))].map((m) => m[1]);
const cues = new Map(); // world -> the text of its cue scripts
for (const world of new Set(list.map((l) => l.world))) {
  const dir = join(SCRIPTS, world, "es");
  if (existsSync(dir)) cues.set(world, scriptsOf(dir).flatMap((f) => blocks(read(join(dir, f)))).join("\n"));
}

describe("recorded sequences in the scripts", () => {
  it("every line of the list has its call in a cue of its world, or a reason", () => {
    assert.ok(written.length > 100, `${written.length} lines written`);
    assert.deepEqual(list.filter((l) => !l.left_out), []);
    const missing = written.filter((l) => {
      return !new RegExp(`(?<![\\w])${escape(l.row.split(".").at(-1))}\\.${escape(callOf(l))}`).test(cues.get(l.world) ?? "");
    });
    assert.deepEqual(missing.map((l) => `${l.world} ${l.row} ${l.op}`), []);
  });

  it("every world with a cue still compiles", async () => {
    const bs = await loadBullshcript();
    // the patrols are for lab/script-runner, whose dialect has more than this one (tests/test_patrol_enemies.py runs them)
    const bad = [...cues.keys()].filter((w) => !w.startsWith("patrol_")).flatMap((w) => [...ScriptSet.fromDir(bs.api, join(SCRIPTS, w)).errorsByPath].map(([f, e]) => `${w} ${f}: ${e[0]}`));
    assert.deepEqual(bad, []);
  });

  it("a cue only waits and plays: it orders nothing else and arms nothing", () => {
    const bad = [...cues].flatMap(([world, text]) => text.split("\n")
      .filter((l) => !/^(|@startup\(\)|script seq_cue_\d+\(\):|def seq_is_(up|done)\(\):| {4}return seq_(up|done)| {4}sleep_until\(.+\)| {4}sleep\([\d.]+\)| {4}[\w.[\]]+\.(cue_start\(\)|cue_stop\(\)|cue_mask\(\d+\)))$/.test(l))
      .map((l) => `${world}: ${l}`));
    assert.deepEqual(bad, []);
  });

  it("each step has its own delay: a cue waits, then plays, and waits no more", () => {
    const bad = [...cues].flatMap(([world, text]) => [...text.matchAll(/^script (seq_cue_\d+)\(\):\n((?: {4}.*\n?)+)/gm)]
      .filter(([, , body]) => /\.(?:cue_)?(?:start|stop|mask)\(.*\n(?: {4}.*\n)*? {4}sleep/.test(body))
      .map(([, name]) => `${world} ${name}`));
    assert.deepEqual(bad, []);
  });

  it("no line is played twice: no script names a cued row outside its cue", () => {
    const bad = [];
    for (const world of cues.keys()) {
      const dir = join(SCRIPTS, world, "es");
      const named = new Set();
      for (const f of scriptsOf(dir)) {
        const rest = read(join(dir, f)).replace(new RegExp(`^${escape(OPEN)}\\n[\\s\\S]*?^${escape(CLOSE)}$`, "gm"), "");
        for (const line of rest.split("\n")) {
          if (/^(sequence|static_array<sequence\b|dynamic_array<sequence\b)/.test(line)) continue;
          for (const [word] of line.split("#")[0].matchAll(/\b[A-Za-z_]\w*/g)) named.add(word);
        }
      }
      bad.push(...written.filter((l) => l.world === world && named.has(leafOf(l))).map((l) => `${world} ${l.row} ${l.op}`));
    }
    assert.deepEqual(bad, []);
  });

  it("music that starts at a part is given the part first, in the same cue", () => {
    const parts = written.filter((l) => l.event === "with_start");
    assert.ok(parts.length > 3, `${parts.length} pieces start at a part`);
    assert.deepEqual(parts.filter((l) => {
      const leaf = escape(l.row.split(".").at(-1));
      return !new RegExp(`${leaf}\\.cue_mask\\(${l.op.slice(5)}\\)\\n {4}[\\w.]*${leaf}\\.cue_start\\(\\)`).test(cues.get(l.world));
    }).map((l) => `${l.world} ${l.row}`), []);
  });
});

// A replay of one world: the plays and stops of its sequence rows as [name, "play"|"stop", part, script seconds, wiped].
async function replay(world, { seconds, wipeAt, assist = true, script = () => undefined, scripts = SCRIPTS, phaseIndex = 0 }) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world, process.env));
  const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(scripts, world)), bundles);
  const session = await ActivitySession.create({
    activity: world,
    assist: assist ? { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds: 10 } : undefined,
    bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex, scripts: synth.scripts,
  });
  const rows = new Map(); // "bundle:typeIndex" -> row
  const all = [];
  for (const b of bundles.bundles ?? bundles) {
    for (const r of b.rows ?? []) {
      all.push({ ...r, bundle: b.bundle });
      if (r.typeId === 5) rows.set(`${b.bundle}:${r.typeIndex}`, r);
    }
  }
  const seen = [];
  const playing = new Map(); // row -> the playing id: a part change keeps it
  let wiped = false;
  let tick = 0;
  let completeAt;
  const send = (message) => {
    for (const m of session.handle(message)) {
      if (m.type === "activity_complete") completeAt ??= tick / session.tickHz;
      if (m.type !== "rows") continue;
      for (const c of m.changes) {
        if (c.kind !== "sequence") continue;
        const key = `${c.item.bundle}:${c.item.typeIndex}`;
        const id = c.state.playing?.id;
        const what = id === undefined ? (playing.has(key) ? "stop" : undefined) : playing.get(key) === id ? undefined : "play";
        if (what) seen.push([rows.get(key)?.name, what, c.state.pairs?.[0]?.name, tick / session.tickHz, wiped]);
        if (id === undefined) playing.delete(key);
        else playing.set(key, id);
      }
    }
  };
  send({ type: "start" });
  send({ key: "0", type: "player_spawned" });
  for (tick = 1; tick <= seconds * session.tickHz; tick++) {
    if (wipeAt && tick === Math.round(wipeAt * session.tickHz)) {
      wiped = true;
      playing.clear();
      send({ type: "hard_wipe" });
    }
    script({ tick, hz: session.tickHz, send, rows: all });
    send({ now: tick, type: "tick" });
  }
  return { seen, rows, completeAt, plays: (name) => seen.filter((s) => s[0] === name && s[1] === "play") };
}

const world = "act_mars_m01_valley";
const skip = bundlesPathFor(world, process.env) ? false : "no content export (set D1_BUNDLES_DIR)";
if (skip) console.log(`# skipped: ${skip}`);

describe("the recorded sequences writer on the content export", { skip }, () => {
  it("writes every unreasoned line, and writing again changes nothing", () => {
    const copy = mkdtempSync(join(tmpdir(), "sequences-"));
    try {
      cpSync(SCRIPTS, copy, { recursive: true });
      const why = applySequences(copy);
      assert.deepEqual([...why].filter(([l, w]) => (l.left_out === "-") !== (w === "")).map(([l, w]) => `${l.world} ${l.row} ${l.op}: ${l.left_out} / ${w}`), []);
      assert.deepEqual(scriptsOf(SCRIPTS).filter((f) => !existsSync(join(copy, f)) || read(join(SCRIPTS, f)) !== read(join(copy, f))), []);
      assert.equal(scriptsOf(copy).length, scriptsOf(SCRIPTS).length);
    } finally {
      rmSync(copy, { recursive: true, force: true });
    }
  });

  it("starts a looping piece only with a stop that does not hang on a squad", () => {
    const meta = new Map();
    const loops = written.filter((l) => l.op === "start" && l.event !== "lifetime6").filter((l) => {
      if (!meta.has(l.world)) meta.set(l.world, sequenceMeta(process.env.D1_BUNDLES_DIR, l.world));
      return meta.get(l.world).get(`${parseInt(l.bundle, 16)}:${l.row}`)?.sequenceDurationSeconds === 0;
    });
    assert.ok(loops.length > 3, `${loops.length} loops`);
    assert.deepEqual(loops.filter((l) => !written.some((s) => s.op === "stop" && s.world === l.world && s.row === l.row && !["fallen", "placed"].includes(s.event)))
      .map((l) => `${l.world} ${l.row}`), []);
  });

  it("replay: cues on the start, on an objective, on a fallen squad, a chain", async () => {
    const { seen, rows } = await replay(world, { seconds: 900, wipeAt: 100 });
    const first = (name, what = "play") => seen.find((s) => s[0] === name && s[1] === what);
    for (const name of ["seq_music_intro", "seq_dialog_plains_intro", "seq_dialog_plains_dunes", "seq_dialog_plains_base_arrive"]) assert.ok(first(name), `${name} plays`);
    const intro = first("seq_dialog_plains_intro");
    const duration = [...rows.values()].find((r) => r.name === "seq_dialog_plains_intro").sequenceDurationSeconds;
    assert.ok(first("seq_dialog_plains_dunes")[3] >= intro[3] + duration, "the second line waits for the first one's end");
    // finished before the wipe: not said again when the phase is built again
    assert.deepEqual(seen.filter((s) => s[4] && s[0] === "seq_dialog_plains_intro" && s[1] === "play"), []);
  });

  it("replay: what closes a strike plays once it is complete", async () => {
    for (const [name, phaseIndex, closing] of [
      ["cosmo_portal_1", 7, ["s01_x125", "s01_x130"]],
      ["moon_portal_2", 5, ["mns01_040_030_trigger._dialog_sequence", "seq_music_ascent"]],
    ]) {
      const { plays, completeAt } = await replay(name, { seconds: 60, phaseIndex });
      assert.ok(completeAt > 0, `${name} completes`);
      for (const row of closing) {
        assert.equal(plays(row).length, 1, `${name} ${row}`);
        assert.ok(plays(row)[0][3] >= completeAt && plays(row)[0][3] < completeAt + 10, `${name} ${row} at ${plays(row)[0][3]}, complete at ${completeAt}`);
      }
    }
  });

  it("replay: a line follows an objective whose row names no phase, and one the mission ends with done()", async () => {
    for (const [name, phaseIndex, row] of [
      ["mission_paradox", 5, "dialog_110_sequence"],
      ["quest_bonzo_dlc01", 1, "seq_bonzo_dialog_kill_knight"],
    ]) {
      const { plays, completeAt } = await replay(name, { seconds: 400, phaseIndex });
      assert.equal(plays(row).length, 1, `${name} ${row}`);
      assert.ok(completeAt === undefined || plays(row)[0][3] <= completeAt + 1, `${name} ${row} at ${plays(row)[0][3]}, complete at ${completeAt}`);
    }
  });

  it("replay: after a wipe a line already said is not said again", async () => {
    // the wipe falls while the cues of the first phase are still coming: this line was said 6 s before it
    const { plays } = await replay("act_moon_m3_lowercitadel", { seconds: 200, wipeAt: 70 });
    assert.deepEqual(plays("seq_d_o2_s01").map((s) => s[4]), [false]);
  });

  it("replay: a line one of our own scripts starts is played once", async () => {
    const { plays } = await replay("act_venus_m01_engineering", { seconds: 130 });
    assert.equal(plays("md_vn01_010_90").length, 1);
  });

  it("replay: music that starts at a part starts there, and is stopped", async () => {
    const { seen, plays } = await replay("act_cosmo_m1_dome_a", { seconds: 200 });
    assert.equal(plays("seq_m_cue1")[0]?.[2], 3);
    assert.ok(seen.some((s) => s[0] === "seq_m_cue1" && s[1] === "stop"), "and it is stopped");
  });

  // The stop of a looping piece and its start hang on different events: here the stop comes first, then the squad falls.
  for (const [name, row, handle, squadName] of [
    ["act_mars_m05_warbase", "seq_music_warbase", "bundle_3d68033c", "sq_preboss2"],
    ["act_moon_m4_uppercitadel", "seq_m_climax_s01", "bundle_861cc3e2", "sq_chainroom_support1"],
  ]) {
    it(`replay: looping music whose stop has run is not started (${name})`, async () => {
      const falls = (squads) => ({ tick, hz, send, rows }) => {
        squads.row ??= rows.find((r) => r.name === squadName);
        const item = { bundle: squads.row.bundle, type_index: squads.row.typeIndex };
        if (tick === 2 * hz) send({ type: "squad_alive", ...item, count: 1 });
        if (tick === 3 * hz) send({ type: "squad_alive", ...item, count: 0 });
      };
      const inOrder = await replay(name, { seconds: 10, assist: false, script: falls({}) });
      assert.equal(inOrder.plays(row).length, 1, "the squad's fall starts it");
      const copy = mkdtempSync(join(tmpdir(), "sequences-"));
      try {
        cpSync(join(SCRIPTS, name), join(copy, name), { recursive: true });
        appendFileSync(join(copy, name, "es", name, `${name}.es`), `\n@startup()\nscript stop_first():\n    ${handle}.${row}.cue_stop()\n`);
        const stopped = await replay(name, { seconds: 10, assist: false, script: falls({}), scripts: copy });
        assert.deepEqual(stopped.plays(row), []);
      } finally {
        rmSync(copy, { recursive: true, force: true });
      }
    });
  }

  it("replay: a line is not held back by another step's delay", async () => {
    const { plays } = await replay("act_cosmo_m6_rasputin", { seconds: 60 });
    assert.ok(plays("seq_dialog_delta_sea_transition")[0]?.[3] < 16, `at ${plays("seq_dialog_delta_sea_transition")[0]?.[3]} s`);
  });

  it("replay: a squad that falls while nobody is in its area is followed then, not when somebody comes back", async () => {
    let squad;
    const { plays } = await replay(world, {
      seconds: 10,
      assist: false,
      script: ({ tick, hz, send, rows }) => {
        squad ??= rows.find((r) => r.name === "sq_base_legionary_c");
        const item = { bundle: squad.bundle, type_index: squad.typeIndex };
        if (tick === hz) send({ type: "active_bundles", bundles: [] });
        if (tick === 2 * hz) send({ type: "squad_alive", ...item, count: 1 });
        if (tick === 4 * hz) send({ type: "squad_alive", ...item, count: 0 });
      },
    });
    assert.ok(plays("seq_dialog_plains_base_arrive")[0]?.[3] < 6);
  });
});

// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Pretender to the Throne (mission_rook): the Ghost's four lines of the block (seq_hsm_rok_010_40,
// _50, _70 and _80 of bundle_e4fea749), as helpers the block's phase calls. The text checks run
// anywhere; the replay needs the private content export (D1_BUNDLES_DIR) and skips without it.
// Nothing here says a line is heard in game.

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
const SCRIPTS = resolve(HERE, "../../../ps4/scripts/56578");
const world = "mission_rook";
const DIR = join(SCRIPTS, world, "es", world, world);

const FOUR = ["seq_hsm_rok_010_40", "seq_hsm_rok_010_50", "seq_hsm_rok_010_70", "seq_hsm_rok_010_80"];
// the other four lines start from the recorded cues (recorded_sequences.test.mjs)
const CUES = ["seq_hsm_rok_010_20", "seq_hsm_rok_010_30", "seq_hsm_rok_010_60", "seq_hsm_rok_010_90"];

describe("Pretender to the Throne's dialogue script text", () => {
  const phase = readFileSync(join(DIR, `${world}_mission2.esp`), "utf8");
  const voice = readFileSync(join(DIR, "bundle_e4fea749.es"), "utf8");
  const founts = readFileSync(join(DIR, "bundle_bdff5892.es"), "utf8");
  it("the block's phase calls the two helpers, between the steps they belong to", () => {
    const at = (s, from = 0) => {
      const i = phase.indexOf(s, from);
      assert.ok(i >= 0, `has ${s}`);
      return i;
    };
    const main = at("script main():");
    const order = [
      "bundle_bdff5892.begin_block()",
      "bundle_e4fea749.begin_block_lines()",
      "sleep_until(bundle_bdff5892.block_cleared())",
      "bundle_bdff5892.begin_malok()",
      "bundle_e4fea749.begin_malok_lines()",
      "bundle_bdff5892.begin_waves()",
    ].map((s) => at(s, main));
    assert.deepEqual(order, [...order].sort((a, b) => a - b));
    assert.ok(!phase.includes("sequence "), "the phase file declares no sequence: its members must be rows of its own bundle");
  });
  it("the helpers declare and start the four lines, at their recorded delays", () => {
    for (const n of FOUR) assert.match(voice, new RegExp(`sequence ${n}`), `${n} declared`);
    const block = voice.slice(voice.indexOf("script sc_block_lines():"));
    const malok = voice.slice(voice.indexOf("script sc_malok_lines():"));
    assert.match(block, /sleep\(24\.9\)\n {4}seq_hsm_rok_010_40\.start\(\)/, "the first nudge 24.9 s after the block is taken (recorded)");
    assert.match(block, /sleep_until\(seq_hsm_rok_010_40\.is_done\(\)\)\n {4}seq_hsm_rok_010_50\.start\(\)/, "the second nudge after the first has ended (ours)");
    assert.match(malok, /seq_hsm_rok_010_80\.start\(\)\n {4}sleep\(2\.6\)\n {4}seq_hsm_rok_010_70\.start\(\)/, "one line right on the music, the second 2.6 s in (recorded)");
    for (const n of ["sc_block_lines", "sc_malok_lines"]) assert.match(voice, new RegExp(`def begin_${n.replace("sc_", "")}\\(\\):\\n {4}${n}\\.wake\\(\\)`), `${n} runs on its own thread`);
  });
  it("the fight's effect object is the cue the first nudge hangs on", () => {
    assert.match(founts, /encounter_handle bundle_e4fea749/);
    assert.match(founts, /o_block_taken_effect\.create\(\)\n {4}o_block_taken_effect\.set_device_position\(1\)/);
  });
  it("none of the four is started by a recorded cue of its own", () => {
    for (const n of FOUR) assert.ok(!voice.includes(`${n}.cue_start()`), `${n} has no cue of its own`);
    for (const n of CUES) assert.ok(!phase.includes(`${n}.start()`), `${n} stays with its recorded cue`);
  });
});

describe("Pretender to the Throne's safeguard", () => {
  const founts = readFileSync(join(DIR, "bundle_bdff5892.es"), "utf8");
  it("Malok leaves behind the content's safeguard: on only as he gets away, the clock alone ends it", () => {
    assert.match(founts, /^hop_on ho_boss_safeguard$/m, "the hop-on declared");
    assert.match(founts, /^object_filter of_boss_safeguard$/m, "its filter declared");
    const malok = founts.slice(founts.indexOf("script sc_malok():"));
    const at = (re, what) => {
      const m = malok.match(re);
      assert.ok(m, what);
      return m.index;
    };
    const threshold = at(/get_health_fraction\(\) < 0\.05/, "the wait for the end of his health");
    const on = at(/of_boss_safeguard\.clear\(\)\n {4}of_boss_safeguard\.add\(sq_boss\)\n {4}ho_boss_safeguard\.set_filter\(of_boss_safeguard\)\n {4}sq_boss\.activate_temperament\("temper_combat_flee"\)/, "the safeguard on him, with the flee temperament");
    const off = at(/sleep\(8\)\n {4}sq_boss\.remove\(\)\n {4}ho_boss_safeguard\.clear_filter\(\)/, "he is gone and the safeguard is off");
    assert.ok(on > threshold, "the safeguard never goes on while he fights");
    assert.ok(off > on, "nothing but the clock between on and off");
  });
});

const skip = bundlesPathFor(world, process.env) ? false : "no content export (set D1_BUNDLES_DIR)";
if (skip) console.log(`# skipped: ${skip}`);

async function replay(seconds) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world, process.env));
  const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles);
  const session = await ActivitySession.create({
    activity: world,
    assist: { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds },
    bs,
    bundles,
    emit: () => undefined,
    incidents: IncidentTable.load(),
    phaseIndex: 1,
    scripts: synth.scripts,
  });
  const names = new Map(); // "bundle:typeIndex" -> name, for the Sequence rows
  for (const b of bundles.bundles ?? bundles) {
    for (const r of b.rows ?? []) if (r.typeId === 5) names.set(`${b.bundle}:${r.typeIndex}`, r);
  }
  const played = []; // { name, t } the first time each row goes to the playing state
  const seen = new Set();
  const record = (list, t) => {
    for (const m of list) {
      if (m.type !== "rows") continue;
      for (const c of m.changes) {
        if (c.kind !== "sequence" || !c.state?.playing) continue;
        const row = names.get(`${c.item.bundle}:${c.item.typeIndex}`);
        if (!row || seen.has(row.name)) continue;
        seen.add(row.name);
        played.push({ name: row.name, t: t / session.tickHz, row });
      }
    }
  };
  const first = [...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })];
  record(first, 0);
  for (let tick = 1; tick <= seconds * session.tickHz; tick++) record(session.handle({ now: tick, type: "tick" }), tick);
  return played;
}

describe("Pretender to the Throne's dialogue on the content export", { skip }, () => {
  it("with assisted triggers: the two nudges reach the playing state at their delays (Malok's two hang on the fight, which the assist does not fight)", async () => {
    const played = await replay(200);
    console.log(`# timeline (script seconds): ${played.map((p) => `${p.name}@${p.t.toFixed(1)}`).join(" ")}`);
    const t = Object.fromEntries(played.map((p) => [p.name, p.t]));
    assert.ok(t.seq_hsm_rok_010_40 !== undefined, "the first nudge plays");
    assert.ok(t.seq_hsm_rok_010_50 > t.seq_hsm_rok_010_40, "the second nudge after the first");
    for (const p of played.filter((x) => FOUR.includes(x.name))) assert.ok(p.row.sequenceHasBlueprint && p.row.sequenceDurationSeconds > 0, `${p.name} has a blueprint and a duration`);
  });
});

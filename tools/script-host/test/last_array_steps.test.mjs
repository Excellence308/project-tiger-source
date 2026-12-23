// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Last Array's squads, skiff, Hive ships and Ghost lines. The ships are scenery: the drop from a ship is not sent yet, so every squad is
// placed. The order in the committed scripts, and, against the private content
// export (D1_BUNDLES_DIR), that an offline replay with the lab assist places every ship and starts every line.
// Offline: no emulator, no client. Nothing here says a ship flies or a line is heard in game.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const W = "act_cosmo_m4_dome_c";
const FOLDER = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578", W);
const text = (file) => readFileSync(join(FOLDER, "es", W, W, file), "utf8");
const enc = text("enc_dome_c_m4.es");
const lines = text("bundle_f9e600a7.es");

describe("The Last Array's ships and lines: script text", () => {
  const waves = [...["first1", "first2"].map((n) => `thrall_${n}`), "heavy01a", "trooper02a", "trooper02b", "heavy02a", "trooper03a", "trooper03b", "trooper03c", "heavy03a"].map((n) => `sq_hive_assault_${n}`);
  it("places every Hive wave squad and the landing squad itself, and asks no ship to lower anything", () => {
    const run = enc.slice(enc.indexOf("script run_hive_waves():"), enc.indexOf("def party_at_exit"));
    for (const sq of [...waves, "sq_hive_assault_thrall[0]", "sq_hive_assault_thrall[1]"]) assert.ok(run.includes(`${sq}.place()`), `${sq} is placed`);
    assert.ok(enc.includes("sq_fallen_landing01.place()"));
    assert.doesNotMatch(enc, /drop_squad|drop_from/);
  });
  it("holds the last wave's wait on squads that are placed", () => {
    const last = enc.match(/def assault_cleared\(\):\n {4}return squads_dead\(\[([^\]]*)\]/)[1].split(", ");
    assert.equal(last.length, 4);
    for (const sq of last) assert.ok(enc.includes(`carry_mark(${sq})\n    ${sq}.place()`), `${sq} is placed and its wait told`);
  });
  it("does not hold the corridors for ever on a flank squad the client never reports", () => {
    assert.match(enc, /sq_fallen_flank01\.alive_count\(\) <= 1\) or squad_gone\(sq_fallen_flank01\)\)/);
  });
});

const skip = !findBullshcript() ? "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)" : !bundlesPathFor(W) ? "no content export (set D1_BUNDLES_DIR)" : false;
if (skip) console.log(`# ${W} ships and lines replay skipped: ${skip}`);

describe("The Last Array's ships and lines on the content export", { skip }, () => {
  it("places the four ship squads and starts every declared line by the end of the activity", async () => {
    const bs = await loadBullshcript();
    const bundles = readBundlesFile(bundlesPathFor(W));
    const session = await ActivitySession.create({
      activity: W,
      assist: { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds: 20 }, // ours
      bs,
      bundles,
      emit: () => undefined,
      incidents: IncidentTable.load(),
      phaseIndex: 0,
      scripts: synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, FOLDER), bundles).scripts,
    });
    const out = [...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })];
    // on past the completion: the last lines start in the seconds after it
    for (let tick = 1, last = 900 * session.tickHz; tick <= last; tick++) {
      const got = session.handle({ now: tick, type: "tick" });
      out.push(...got);
      if (got.some((m) => m.type === "activity_complete")) last = tick + 60 * session.tickHz;
    }
    assert.ok(out.some((m) => m.type === "activity_complete"));

    const changed = new Set(out.filter((m) => m.type === "rows").flatMap((m) => m.changes).map((c) => `${c.item.bundle >>> 0}:${c.item.typeIndex}`));
    const key = (name) => {
      for (const b of bundles.bundles) {
        const r = b.rows.find((x) => x.name === name);
        if (r) return `${b.bundle >>> 0}:${r.typeIndex}`;
      }
      assert.fail(`a row ${name}`);
    };
    for (const n of ["fallen_landing01", "hive_assault01", "hive_assault02", "hive_assault03"]) assert.ok(changed.has(key(`sq_ds_${n}__dropship`)), `${n}: the ship is written`);
    const declared = [...lines.matchAll(/^sequence (\w+)$/gm)].map((m) => m[1]);
    assert.equal(declared.length, 19);
    for (const n of declared) assert.ok(changed.has(key(n)), `${n} is started`);
  });
});

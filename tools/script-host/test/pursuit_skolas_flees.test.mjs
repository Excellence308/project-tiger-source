// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A Kell Rising (mission_pursuit): "Attack Skolas" ends when the party reaches his flee volume, though he still stands. A hosted run
// fired that trigger 9 s after Skolas's and the objective never ended. The client here reports every placed squad alive and none ever
// falls. Offline and synthetic: nothing here says Skolas leaves in game. Needs BullShcript and the private content export.

import assert from "node:assert/strict";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { clientReporter } from "../tools/test-support/client_reports.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const W = "mission_pursuit";
const skip = !findBullshcript() ? "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)" : !bundlesPathFor(W, process.env) ? "no content export (set D1_BUNDLES_DIR)" : false;
if (skip) console.log(`# Skolas flees replay skipped: ${skip}`);

const ARRIVE = 10; // script seconds (ours)

describe("A Kell Rising, Skolas flees (replay, assist off)", { skip }, () => {
  // 9 s after arriving is the hosted run's gap; -5 is a party that crossed the flee volume first.
  for (const gap of [9, -5]) {
    it(`goes on to the summit when the flee volume is crossed ${gap} s after Skolas is reached`, async () => {
      const bs = await loadBullshcript();
      const bundles = readBundlesFile(bundlesPathFor(W, process.env));
      const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, W)), bundles);
      const session = await ActivitySession.create({ activity: W, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 1, scripts: synth.scripts });
      const find = (name, group) => {
        const b = bundles.bundles.find((x) => x.bundle >>> 0 === group >>> 0);
        return { bundle: b.bundle, type_index: b.rows.find((r) => r.name === name).typeIndex };
      };
      const phase = bs.api.fnv1(W);
      const reach = find("phase_dock_main.skolas_trigger_volume_objective._player_trigger", phase);
      const flee = find("skolas_flee_player_trigger", 0x53a9d3d7);
      const summit = find("phase_dock_main.summit_trigger_volume_objective._player_objective", phase);
      const reporter = clientReporter(session, bundles, { fall: Infinity, skip: () => false });
      let summitAt;
      const take = (out) => {
        reporter.observe(out);
        for (const m of out) {
          if (m.type !== "rows") continue;
          for (const c of m.changes) {
            if (c.kind === "playerObjective" && c.item.bundle >>> 0 === summit.bundle >>> 0 && c.item.typeIndex === summit.type_index) summitAt ??= session.runtime.now;
          }
        }
      };
      take(session.handle({ type: "start" }));
      take(session.handle({ key: "0", type: "player_spawned" }));
      for (let tick = 1; tick <= 120 * session.tickHz; tick++) {
        take(session.handle({ now: tick, type: "tick" }));
        if (tick === ARRIVE * session.tickHz) take(session.handle({ type: "trigger", ...reach }));
        if (tick === (ARRIVE + gap) * session.tickHz) take(session.handle({ type: "trigger", ...flee }));
      }
      assert.ok(reporter.reported.some((r) => r.name === "skolas_squad"), "Skolas was placed and reported alive");
      assert.ok(summitAt !== undefined, "the summit objective starts");
      assert.ok(summitAt >= ARRIVE + Math.max(gap, 0) - 1, `not before the volumes are crossed (at ${summitAt})`);
    });
  }
});

// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Walls Come Down, hosted, 28 December 2026: the rocketyard's list of two Hive squads also held the refinery's third to ninth, which
// has a list of the same name, and the fight never ended.

import assert from "node:assert/strict";
import { it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const world = "mission_beagle";
const path = bundlesPathFor(world);
const skip = !findBullshcript() ? "no built BullShcript" : !path && "no content export (set D1_BUNDLES_DIR)";

it("a list holds as many rows as its script declares, not another area's of the same name", { skip }, async () => {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(path);
  const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, fileURLToPath(new URL(`../../../ps4/scripts/56578/${world}`, import.meta.url))), bundles);
  const s = await ActivitySession.create({
    activity: world, assist: { kinds: new Set(["squad", "ready"]), seconds: 1 }, bs, bundles, emit: () => undefined, incidents: new IncidentTable(), phaseIndex: 5, scripts,
  });
  s.handle({ type: "start" });
  s.handle({ key: "1", type: "player_spawned" });
  for (let i = 0; i < 60 * s.tickHz; i++) s.handle({ now: s.ticks + 1, type: "tick" });
  const hive = s.runtime.objects.filter((o) => /(^|\.)sq_hive\[\d+\]$/.test(o.path ?? o.name ?? ""));
  assert.deepEqual(hive.map((o) => (o.row.bundle >>> 0).toString(16)), ["9cf102d4", "9cf102d4"]);
});

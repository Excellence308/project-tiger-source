// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Dreadnaught's three nodes, replayed on the content export (D1_BUNDLES_DIR; skips without it): each shell goes once
// its own node is reached, whatever the order, and the core falls after the third.
// Offline: nothing here says a blight can be damaged in game.
import assert from "node:assert/strict";
import { dirname, join, resolve } from "node:path";
import { it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const W = "mission_touchdown";
const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const file = process.env.D1_BUNDLES_DIR && bundlesPathFor(W);

it("takes the Dreadnaught's nodes in any order", { skip: !file && "D1_BUNDLES_DIR is not set" }, async () => {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(file);
  const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, W)), bundles);
  const s = await ActivitySession.create({ activity: W, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 2, scripts });
  const sent = [];
  const take = (out) => sent.push(...out);
  take(s.handle({ type: "start" }));
  take(s.handle({ key: "0", type: "player_spawned" }));
  const advance = (seconds) => { for (let i = 0; i < seconds * s.tickHz; i++) take(s.handle({ now: s.ticks + 1, type: "tick" })); };
  const row = (name) => {
    for (const b of bundles.bundles) for (const r of b.rows) if (r.name === `phase_touchdown_disable_core.${name}` || r.name === name) return { bundle: b.bundle, ...r };
    assert.fail(`row ${name}`);
  };
  const reach = (name) => take(s.handle({ type: "trigger", bundle: row(name).bundle, type_index: row(name).typeIndex, players: 1 }));
  const gone = (node) => sent.filter((m) => m.type === "rows").flatMap((m) => m.changes)
    .filter((c) => c.item.bundle === row(`${node}_shell`).bundle && c.item.typeIndex === row(`${node}_shell`).typeIndex).at(-1)?.state.present === false;
  const nextPhase = () => sent.some((m) => m.type === "phase" && m.name === "phase_touchdown_goto_breech");
  advance(2);
  reach("view_trigger");
  advance(15); // the objective changes first
  for (const [node, seconds] of [["breech", 50], ["wall", 15], ["passage", 20]]) {
    assert.ok(!gone(node) && !nextPhase(), `${node} still stands`);
    reach(`${node}_node_capture_trigger`);
    advance(seconds);
    assert.ok(gone(node), `${node}'s shell goes`);
  }
  advance(20);
  assert.ok(nextPhase(), "the breech is next");
});

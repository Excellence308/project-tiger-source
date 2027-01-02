// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// For going_on.rs' test: what a synthetic player's game says in a mission, one `[tick, message]` a line.
//   node going_on_player.mjs WORLD SECONDS     (D1_TIGER_DIR, D1_BUNDLES_DIR)
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
const host = new URL("../../../../../../tools/script-host/", import.meta.url);
const { drive } = await import(new URL("tools/mission-player.mjs", host));
const { loadBullshcript } = await import(new URL("src/bullshcript.mjs", host));
const { IncidentTable } = await import(new URL("src/incidents.mjs", host));
const { ScriptSet, synthesiseLifetimeBinders } = await import(new URL("src/scripts.mjs", host));
const { ActivitySession, bundlesPathFor, readBundlesFile } = await import(new URL("src/session.mjs", host));

const [world, seconds] = process.argv.slice(2);
const bs = await loadBullshcript();
const bundles = readBundlesFile(bundlesPathFor(world, process.env));
const dir = join(dirname(fileURLToPath(host)), "script-host/../../ps4/scripts/56578", world);
const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, dir), bundles);
const session = await ActivitySession.create({ activity: world, bs, bundles, emit: () => {}, incidents: IncidentTable.load(), phaseIndex: 0, scripts });
const handle = session.handle.bind(session);
let tick = 0;
session.handle = (msg) => {
  if (msg.type === "tick") tick = msg.now;
  else if (msg.type !== "start" && msg.type !== "player_spawned") console.log(JSON.stringify([tick, msg]));
  return handle(msg);
};
drive(session, "fast", Number(seconds), bundles);

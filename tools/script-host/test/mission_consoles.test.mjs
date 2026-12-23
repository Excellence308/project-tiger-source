// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The consoles whose objectives a timer used to finish, replayed whole on the content export (D1_BUNDLES_DIR; skips without
// it): each console is offered, and the mission ends both when it is used and when its use is never reported. The lab assist
// releases the other player-only waits; every other console is answered by its objective's identifier.
// Offline: nothing here says a prompt shows or a mission works in game.
import assert from "node:assert/strict";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");

// [world, the console's placement, its bundle, the shortest wait in seconds when its use is never reported (180 if not given), the place trigger that offers the finish (the strikes)]
const CONSOLES = [
  ["act_mars_m05_warbase", "pf_placement_button", 0x77e0c26a],
  ["act_mars_m01_valley", "scp_placement_monitor", 0x866b68df],
  ["act_mars_m03_penthouse", "pf_placement_m03_button", 0x4b13d95c],
  ["act_mars_m06_subway", "pf_placement_m06_interact", 0x61f2c2cd],
  ["act_moon_m1_launchtubes", "pf_placement_m1_terminal", 0xc4e501ec],
  ["mars_portal_2_com01", "pf_obj_mesa_garage_placement", 0x77e0c26a, 45],
  ["strike_turtle_dlc03", "pf_i_door_placement", 0xa576c04e, 45, "pt_objective_door"],
  ["strike_dolphin_dlc03", "pf_strike_ghost01", 0x7c0c3adf, 45, "pt_dome_c_central01"],
  ["strike_dolphin_dlc03", "pf_strike_ghost02", 0xf4ebf7bc, 45, "pt_strike2_phase04"],
  ["cosmo_portal_2", "pf_strike_ghost01", 0x5485bb38, 45, "pt_dome_c_central01"],
  ["cosmo_portal_2", "pf_strike_ghost02", 0x74d68dd5, 45, "pt_strike2_phase04"],
  ["mission_mutt", "mutt_tomb_start_destruct_placement", 0xeff29b22],
  ["mission_pitbull", "pitbull_penthouse_terminal_placement", 0x88fb49f0],
  ["mission_pitbull", "pitbull_atrium_open_door_placement", 0xe45dbdc3],
  ["mars_portal_2_com01", "pf_obj_gatehouse_outer_outpost_placement", 0x0d4148af],
  ["act_moon_m1_launchtubes", "phase_3_launchtubes.pf_placement_button_false", 0x7029bd3d],
  ["act_moon_m1_launchtubes", "phase_launchtubes_complete.pf_placement_button_ghost", 0x7029bd3d],
];

// Replays the world from its first phase. Returns when the console was offered and when its flag was cleared again. With
// `nobodyAt` (a place trigger's name), every other player trigger is reported here and that one never is; the replay
// stops 900 s after the offer.
async function replay(world, placement, bundle, used, nobodyAt) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world));
  const rows = bundles.bundles.flatMap((b) => b.rows.map((r) => ({ ...r, bundle: b.bundle >>> 0 })));
  const object = rows.find((r) => r.bundle === bundle && r.name === `${placement}._object`);
  const filter = rows.find((r) => r.bundle === bundle && r.name === `${placement}._object_filter`);
  assert.ok(object && filter, `rows of ${placement}`);
  // a button whose object carries no identifier is bound to its objective object's (the same name, "objective" for "placement")
  const ident = object.importIdent ?? rows.find((r) => r.bundle === bundle && r.name === `${placement.replace("pf_placement", "pf_objective")}._object`)?.importIdent;
  assert.ok(ident, `an identifier for ${placement}`);
  // the identifiers of every other object and objective object
  const others = [...new Set(rows.filter((r) => (r.typeId === 61 || r.typeId === 4) && r.importIdent && r.importIdent !== ident).map((r) => r.importIdent))];
  const places = nobodyAt ? rows.filter((r) => r.typeId === 29 && !r.name.endsWith(nobodyAt)) : [];
  if (nobodyAt) assert.ok(rows.some((r) => r.typeId === 29 && r.name.endsWith(nobodyAt)), `row ${nobodyAt}`);
  const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles);
  const session = await ActivitySession.create({
    activity: world, bs, bundles, scripts, phaseIndex: 0, emit: () => undefined, incidents: IncidentTable.load(),
    assist: { kinds: new Set(["squad", ...(nobodyAt ? [] : ["trigger"]), "cinematic", "ready", "destructible"]), seconds: 5 },
  });
  let offered, cleared, complete = false;
  const take = (out) => {
    for (const m of out) {
      if (m.type === "activity_complete") complete = true;
      if (m.type === "rows" && offered === undefined && m.changes.some((c) => (c.item.bundle >>> 0) === bundle && c.item.typeIndex === filter.typeIndex)) offered = session.runtime.now;
      if (m.type === "activity_flag" && !m.active && offered !== undefined) cleared ??= session.runtime.now;
    }
  };
  take(session.handle({ type: "start" }));
  take(session.handle({ key: "0", type: "player_spawned" }));
  for (let tick = 1; tick <= 7200 * session.tickHz && !complete; tick++) {
    take(session.handle({ now: tick, type: "tick" }));
    if (nobodyAt && offered !== undefined && session.runtime.now > offered + 900) break;
    if (tick % (5 * session.tickHz) === 0) for (const r of places) take(session.handle({ bundle: r.bundle, type: "trigger", type_index: r.typeIndex }));
    if (tick % (10 * session.tickHz)) continue;
    const names = used && offered !== undefined ? [...others, ident] : others;
    take(session.handle({ names, type: "interaction" }));
  }
  return { offered, cleared, complete };
}

describe("consoles that finish their objective", () => {
  for (const [world, placement, bundle, unreported = 180, place] of CONSOLES) {
    const skip = !bundlesPathFor(world) && `D1_BUNDLES_DIR is not set to the content export folder holding ${world}.json`;
    it(`${world}: ${placement} is offered, and its use finishes the wait`, { skip }, async () => {
      const r = await replay(world, placement, bundle, true);
      assert.ok(r.offered !== undefined, "the console is offered");
      assert.ok(r.cleared - r.offered <= 25, `cleared on use (${r.cleared - r.offered} s)`);
      assert.ok(r.complete, "the mission ends");
    });
    it(`${world}: ${placement} never reported does not stop the mission`, { skip }, async () => {
      const r = await replay(world, placement, bundle, false);
      const waited = r.cleared - r.offered;
      assert.ok(waited >= unreported - 1, `waited for the use (${waited} s)`);
      if (unreported < 180) assert.ok(waited <= unreported + 30, `not longer than the limit (${waited} s)`);
      assert.ok(r.complete, "the mission ends");
    });
    if (!place) continue;
    it(`${world}: ${placement} does not finish while nobody is at ${place}`, { skip }, async () => {
      const r = await replay(world, placement, bundle, false, place);
      assert.ok(r.offered !== undefined, "the console is offered");
      assert.equal(r.cleared, undefined, "and stays offered");
      assert.ok(!r.complete);
    });
  }
});

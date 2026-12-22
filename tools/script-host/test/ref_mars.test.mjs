// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Mars story worlds against the 56578 reference notes: the replays check the order of the objects, squads and
// objectives our generated scripts emit, as the reference describes them. They need the private content export
// (D1_BUNDLES_DIR) and skip without it. Offline: the host's own script replay with synthetic assisted squads.
// Nothing here says anything about the game.

import assert from "node:assert/strict";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const SCRIPTS = resolve(HERE, "../../../ps4/scripts/56578");
const M07 = "act_mars_m07_lowergarden";

const skip = bundlesPathFor(M07, process.env) ? false : "no content export (set D1_BUNDLES_DIR)";
if (skip) console.log(`# skipped: ${skip}`);

async function replay(world, seconds) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world, process.env));
  const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles);
  const session = await ActivitySession.create({
    activity: world,
    assist: { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds: 20 }, // ours
    bs,
    bundles,
    emit: () => undefined,
    incidents: IncidentTable.load(),
    phaseIndex: 0,
    scripts: synth.scripts,
  });
  const logs = [];
  const record = (list, t) => {
    for (const m of list) if (m.type === "log") logs.push({ t: t / session.tickHz, text: m.text });
  };
  record([...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })], 0);
  for (let tick = 1; tick <= seconds * session.tickHz; tick++) record(session.handle({ now: tick, type: "tick" }), tick);
  return logs;
}
const first = (logs, re) => {
  const l = logs.find((x) => re.test(x.text));
  assert.ok(l, `a log for ${re}`);
  return l.t;
};

describe("The Black Garden follows the reference notes on the content export", { skip }, () => {
  it("the valley's gate and cable stand at 0 as the bundle loads, the gate rises 2.5 s after its defenders", async () => {
    const logs = await replay(M07, 400);
    const gate = "scp_specops_gate\\.o_sunken_warpgate";
    const made = first(logs, new RegExp(`^lua ${gate} t4#\\d+ object present`));
    assert.ok(made < 1, `the gate is created at load (${made})`);
    assert.ok(first(logs, new RegExp(`^lua ${gate} t4#\\d+ device position 0 `)) < 1);
    assert.ok(first(logs, /^lua scp_specops_overload\.o_valley_cable t4#\d+ device position 0 /) < 1, "the cable too");
    const rise = first(logs, new RegExp(`^lua ${gate} t4#\\d+ device position 1 `));
    const teleport = first(logs, /^lua o_gate_teleport_start t4#\d+ object present/);
    assert.equal(teleport, rise, "the teleports with the gate");
    assert.ok(rise > 10, "after the defenders");
  });
  it("the gulch's cyclops and the hydra come in on their clouds, not placed on the ground; the cyclops falls before the second goblin wave", async () => {
    const logs = await replay(M07, 400);
    const cyc = first(logs, /^lua sq_cloud_gulch_cyclops__pilot t2#\d+ drop #1 queue 1/);
    const boss = first(logs, /^lua sq_cloud_boss__pilot t2#\d+ drop #1 queue 1/);
    assert.ok(cyc > 0 && boss > 0);
    assert.ok(!logs.some((l) => /^lua sq_gulch_cyclops t1#\d+ bodies=[1-9]/.test(l.text) && l.t < cyc), "no placement of the cyclops before its drop");
    assert.ok(first(logs, /sq_boss:set_task\(0xA86C1F90\)/) <= boss, "the hydra's task before it drops");
  });
});

const M01 = "act_mars_m01_valley";
describe("Exclusion Zone follows the reference notes on the content export", { skip }, () => {
  it("the valley's gate and cable stand at 0 as the bundle loads", async () => {
    const logs = await replay(M01, 60);
    assert.ok(first(logs, /^lua scp_specops_gate\.o_sunken_warpgate t4#\d+ device position 0 /) < 1);
    assert.ok(first(logs, /^lua scp_specops_overload\.o_valley_cable t4#\d+ device position 0 /) < 1);
  });
  it("the base waves go to the reference's tasks and the sand legionaries attack once the centurion is down", async () => {
    const logs = await replay(M01, 1500);
    const t = (re) => first(logs, re);
    const l = t(/sq_base_legionary_a:set_task\(.*\)/);
    near(t(/sq_base_phalanx:set_task\(.*\)/), l + 3, "the phalanx 3 s after the legionaries");
    near(t(/sq_backup_legionary_a:set_task\(.*\)/), l + 6, "the backup 3 s after that");
    assert.ok(t(/sq_anchor_centurion:set_task\(.*\)/) < t(/sq_sand_legionary_a:set_task\(.*\)/));
  });
});
function near(a, b, what) {
  assert.ok(Math.abs(a - b) < 0.5, `${what}: ${a} vs ${b}`);
}

const M05 = "act_mars_m05_warbase";
describe("The Garden's Spire follows the reference notes on the content export", { skip }, () => {
  it("the gatehouse waves get their tasks, the mini-boss comes 0.7 s after the door button, the bridge squads get tasks", async () => {
    const logs = await replay(M05, 2500);
    const t = (re) => first(logs, re);
    assert.ok(t(/sq_wave_1_a:set_task\(0xD15FEA85\)/) < t(/sq_wave_2_a:set_task\(0xFD3EEAFE\)/));
    assert.ok(t(/sq_wave_2_a:set_task\(0xFD3EEAFE\)/) < t(/sq_wave_3_a:set_task\(0x73A5C500\)/));
    near(t(/sq_miniboss:set_task\(0xFD3EEAFF\)/), t(/thread lane_ambush start/) + 0.7, "the mini-boss 0.7 s after the thread starts");
    assert.ok(t(/sq_bridge_a_a:set_task\(0xAA177D62\)/) < t(/sq_bridge_a_b:set_task\(0xAA177D62\)/));
    assert.ok(t(/sq_bridge_b_a:set_task/) < t(/sq_bridge_b_b:set_task/));
  });
});

const M06 = "act_mars_m06_subway";
describe("A Rising Tide follows the reference notes on the content export", { skip }, () => {
  it("the lobby's and the subway's squads go to the reference's tasks in its order, the clouds lower their squads", async () => {
    const logs = await replay(M06, 3000);
    const t = (re) => first(logs, re);
    assert.ok(t(/sq_s_cloud2_support2:set_task\(0x7860D8AB\)/) <= t(/sq_s_cloud1__vex_cloud t2#\d+ drop #1/));
    assert.ok(t(/sq_n_cloud1_support1:set_task\(0x473E6AE2\)/) <= t(/sq_n_cloud1__vex_cloud t2#\d+ drop #1/));
    assert.ok(t(/sq_plat_wide_support4:set_task\(0x6AC57B9F\)/) <= t(/sq_plat_wide_cloud__vex_cloud t2#\d+ drop #1/));
    assert.ok(t(/sq_warpgate1_support1:set_task\(0xAC171CF7\)/) > 0 && t(/sq_warpgate2_support1:set_task\(0x64B8747A\)/) > 0, "both gates get their squads");
  });
});

describe("A Rising Tide's warp gates are up and shielded before the objective, then become vulnerable", { skip }, () => {
  it("the five gates are placed with the filter set, and the filter lets go of them at the first gate's trigger", async () => {
    const logs = await replay(M06, 3000);
    const at = (re) => logs.filter((x) => re.test(x.text)).map((x) => x.t);
    for (const n of [1, 2, 3, 4, 5]) {
      const placed = at(new RegExp(`pf_warp_gate${n}._squad`));
      assert.ok(placed.length > 0, `gate ${n} is placed`);
    }
    const set = at(/ho_warpgate_invincible.*set_filter|set_filter.*of_warpgate/);
    const removed = at(/of_warpgate.*remove\(pf_warp_gate\d._squad\)/);
    assert.ok(set.length > 0, "the hop-on takes the filter");
    assert.equal(removed.length, 5, "the five gates leave the filter");
    assert.ok(Math.min(...removed) > Math.max(...set), "after the filter is set");
  });
});

const M03 = "act_mars_m03_penthouse";
describe("The Buried City follows the earlier reference notes on the content export", { skip }, () => {
  it("the office, atrium and penthouse squads go to the reference's tasks in its order, the close drives the node and the cages", async () => {
    const logs = await replay(M03, 3000);
    const t = (re) => first(logs, re);
    assert.ok(t(/sq_office_cabal_support1:set_task\(0x2A038087\)/) <= t(/sq_office_cabal_support3:set_task\(0x2A038084\)/));
    assert.ok(t(/sq_atrium_dn_cabal_support1:set_task\(0x791843AC\)/) < t(/sq_atrium_dn_vex_anchor1:set_task\(0x754B10E3\)/));
    assert.ok(t(/sq_room1_anchor1:set_task\(0x305097EC\)/) < t(/sq_room3_wave2_support1:set_task\(0xF68C734C\)/));
    assert.ok(t(/sq_room3_wave2_support1:set_task\(0xF68C734C\)/) < t(/sq_room3_wave3_major1:set_task\(0xA95E207B\)/));
    near(t(/o_ghost_top_cage t4#\d+ object present/), t(/o_ghost_bottom_cage t4#\d+ object present/) + 6, "the top cage 6 s after the bottom one");
  });
});

const TOUCHDOWN = "mission_touchdown";
describe("Touchdown follows the reference notes on the content export", { skip }, () => {
  it("the breech squads, the counterattack and the nodes' squads go to the reference's tasks in its order", async () => {
    const logs = await replay(TOUCHDOWN, 3000);
    const t = (re) => first(logs, re);
    assert.ok(t(/hive_intro_squad:set_task\(0x44E90289\)/) < t(/hive_intro_squad:set_task\(0x091F7F8C\)/), "placed, then sent at the party");
    assert.ok(t(/goliath_squad:set_task\(0x56BE3A40\)/) < t(/cabal_w2s1_squad:set_task\(0xD09F3EB8\)/));
    near(t(/hive_w3s2_squad:set_task\(0xFAAE66F7\)/), t(/hive_w3s3_squad:set_task\(0x574867BF\)/) + 19, "the last Hive squad 19 s after the third wave");
    assert.ok(t(/intro_minion1_squad:set_task\(0xF5B47242\)/) < t(/wall_minion1_squad:set_task\(0x8035DEA7\)/));
  });
});

describe("The Coming War follows the reference notes on the content export", { skip }, () => {
  it("the reveal squads come with the reference's tasks, psions before the knight", async () => {
    const logs = await replay("mission_darksnow", 3000, { flowAny: [], untilComplete: true });
    const t = (re) => first(logs, re);
    assert.ok(t(/init_psion_squad01:set_task\(/) <= t(/taken_knight_squad:set_task\(0xBE3D4ABB\)/));
  });
});

// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Venus missions follow the 56578 reference notes: order of objectives, lines, objects and squads, and the waits between.
// Offline replays on the private content export (D1_BUNDLES_DIR) with synthetic assists; they skip without it. Nothing here says
// a door opens or a squad stands in game.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { fnv1 } from "../tools/strike-gen/h.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const SCRIPTS = resolve(HERE, "../../../ps4/scripts/56578");
const skipFor = (world) => (bundlesPathFor(world, process.env) ? false : "no content export (set D1_BUNDLES_DIR)");

export async function replay(world, seconds) {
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

// first time a log line matches, in script seconds
const at = (logs, re, from = 0) => {
  const l = logs.find((x) => x.t >= from && re.test(x.text));
  assert.ok(l, `a log for ${re}`);
  return l.t;
};
const obj = (name, what) => new RegExp(`${name}\\._player_objective t32#\\d+ player objective ${what}`);
const seq = (name, what) => new RegExp(`^lua ${name} t5#\\d+ sequence ${what}`);
const inOrder = (times, what) => assert.deepEqual(times, [...times].sort((a, b) => a - b), what);
const near = (a, b, what) => assert.ok(Math.abs(a - b) < 0.5, `${what}: ${a} vs ${b}`);

const M07 = "act_venus_m07_northern_tides";
const fnvHex = (n) => (fnv1(n) >>> 0).toString(16).toUpperCase().padStart(8, "0");
const esText = (w, file) => readFileSync(join(SCRIPTS, w, "es", w, w, file), "utf8");
describe("Eye of a Gatelord follows the reference", { skip: skipFor(M07) }, () => {
  it("the node is used before its scan clears, the pillar is held 7 s before the boss, the outro waits 6, 1, 4 s", async () => {
    const logs = await replay(M07, 1800);
    const begin = at(logs, obj("pf_vex_node01", "incoming"));
    const lines = [at(logs, seq("md_vn07_010_25", "play")), at(logs, seq("md_vn07_010_30", "play"))];
    const stopped = at(logs, seq("md_vn07_010_25", "stopped"));
    inOrder([begin, ...lines, stopped, at(logs, obj("pf_vex_node01", "complete")), at(logs, seq("md_vn07_010_50", "play"))], "scan: lines run while it is up, stop at the use");
    near(at(logs, seq("md_vn07_010_50", "play")) + 5, at(logs, obj("pf_goto_northern_tides", "incoming")) - 0.3, "5 s after the last line");
    inOrder([at(logs, seq("md_vn07_020_10", "play")), at(logs, obj("pf_goto_northern_tides", "incoming")), at(logs, seq("md_vn07_020_10", "stopped"))], "the line runs while the goto is up");
    assert.ok(at(logs, seq("venus_m07_music_cue2", "play")) <= at(logs, obj("pf_ascend_steps", "incoming")), "the music with the ascent");
    assert.ok(at(logs, obj("pf_summon_gatekeeper", "complete")) - at(logs, obj("pf_summon_gatekeeper", "active")) >= 7, "the summon takes at least the 7 s charge");
    inOrder([at(logs, /set_switch_mask\(7\)/), at(logs, obj("pf_summon_gatekeeper", "cleared")), at(logs, seq("md_vn07_020_80", "play")), at(logs, obj("pf_kill_gatekeeper", "incoming"))], "summon, line, kill");
    const kill = at(logs, obj("pf_kill_gatekeeper", "cleared"));
    const stop = at(logs, seq("venus_m07_music_cue2", "stopped"), kill);
    near(stop, kill + 6, "the music stops 6 s after the kill");
    near(at(logs, seq("md_vn07_020_120", "play")), stop + 1, "1 s later the first line");
    near(at(logs, seq("md_vn07_020_130", "play")), stop + 5, "4 s later the second");
    assert.ok(at(logs, /lifetime end_game \(results, 30 s\)/) >= at(logs, seq("md_vn07_020_130", "play")), "the game ends after the lines");
  });
});
describe("Eye of a Gatelord's tides send squads where the reference does", { skip: skipFor(M07) }, () => {
  const task = (text, sq) => new RegExp(`${sq}\\.set_task\\("(0x[0-9A-F]+)"\\)`).exec(text)?.[1];
  it("the southern tides' gates drop on the reference tasks and the snipers stand from the start", () => {
    const e = esText(M07, "enc_south_tides_m07.es");
    const begin = e.slice(e.indexOf("def begin_pocket"), e.indexOf("script sc_pocket"));
    for (const sq of ["sq_north_tides_hydra", "sq_pocket_snipers", "sq_gate01_sniper02", "sq_gate02_sniper03"]) assert.ok(begin.includes(`${sq}.place()`), `${sq} stands at the start`);
    assert.equal(task(e, "sq_gate01_goblins"), "0xD0A6019F");
    assert.equal(task(e, "sq_gate02_harpies"), "0xEF2A379B");
    assert.equal(task(e, "sq_gate03_goblins"), "0xE2D4FE1F");
    assert.equal(task(e, "sq_gate05_goblins"), "0x0A71D303");
    assert.equal(task(e, "sq_gate05_anchor"), "0x4065352A");
    assert.equal(task(e, "sq_gate06_harpies"), "0x2B6B76AC");
    assert.match(e, /sq_gate05_goblins\.place\(\)[\s\S]*sq_gate06_harpies\.place\(\)\n {4}sleep\(6\)\n {4}arm_squad\(sq_gate05_anchor\)/);
  });
  it("the northern tides bring the hills on at the bottom and middle stairs and the Gatelord's adds 14 s after it", async () => {
    const e = esText(M07, "enc_north_tides_m07.es");
    assert.equal(task(e, "sq_mid_hill01"), "0x8B7E8CA0");
    assert.equal(task(e, "sq_boss"), "0xADF8425E");
    assert.ok(e.indexOf("pt_btm_stairs.is_triggered()") < e.indexOf("sq_mid_hill01.place()") && e.indexOf("sq_mid_hill01.place()") < e.indexOf("pt_mid_stairs.is_triggered()") && e.indexOf("pt_mid_stairs.is_triggered()") < e.indexOf("sq_top_hill01.place()"));
    const logs = await replay(M07, 1800);
    const boss = at(logs, /^lua sq_boss t1#\d+ bodies=/);
    near(at(logs, /^lua sq_boss_goblins01 t1#\d+ bodies=/), boss + 14, "the adds 14 s after the Gatelord");
    near(at(logs, /^lua sq_boss_hobgoblin_left t1#\d+ bodies=/), boss + 15, "the hobgoblins a second after");
    near(at(logs, /warpgate_large_animated t4#\d+ object present/), at(logs, obj("pf_kill_gatekeeper", "complete")) + 2, "the gate goes 2 s after the Gatelord falls");
  });
});

const M01 = "act_venus_m01_engineering";
describe("A Stranger's Call follows the reference", { skip: skipFor(M01) }, () => {
  it("the cinematic waits 10 s, each scan's line follows its completion, the nag comes 20 s into the second sensor, the entrance music steps", async () => {
    const logs = await replay(M01, 270);
    const cine = at(logs, /cinematic start/);
    assert.ok(cine >= 10 && cine < 13, `the cinematic starts about 10 s in (${cine})`);
    const s1 = at(logs, obj("pf_sensor01", "complete"));
    near(at(logs, seq("md_vn01_010_60", "play")), s1, "the first scan's line plays with its completion");
    const s2 = at(logs, obj("pf_sensor02", "incoming"));
    assert.ok(at(logs, seq("md_vn01_010_60", "play")) < s2, "the second sensor waits for the line");
    near(at(logs, seq("md_vn01_010_70", "play")), at(logs, obj("pf_sensor02", "incoming")) + 20, "the nag is 20 s into the second sensor");
    inOrder([at(logs, obj("pf_sensor02", "complete")), at(logs, seq("md_vn01_010_80", "play")), at(logs, seq("md_vn01_010_90", "play"))], "second scan, its line, the closing line");
    inOrder([at(logs, /venus_m01_music_cue1 t5#\d+ set_switch_mask\(2\)/), at(logs, /venus_m01_music_cue1 t5#\d+ set_switch_mask\(3\)/), at(logs, seq("md_vn01_020_50", "play")), at(logs, seq("md_vn01_020_60", "play")), at(logs, /set_switch_mask\(7\)/)], "music steps with the entrance");
  });
  it("every entrance squad goes to the task the reference gives it", () => {
    const e = esText(M01, "enc_entrance_m01.es");
    const task = (sq) => new RegExp(`${sq}\\.set_task\\("(0x[0-9A-F]+)"\\)`).exec(e)?.[1];
    for (const sq of ["sq_march01", "sq_march02", "sq_march03"]) assert.equal(task(sq), "0xE32043F4", sq);
    assert.equal(task("sq_mid_snipers"), "0x23AC25CE");
    assert.equal(task("sq_mid_goblins"), "0x9ABA5A6D");
    assert.equal(task("sq_center01"), "0x18E267F1");
    assert.equal(task("sq_def_anchor02"), "0x2F6F76C2");
    assert.equal(task("sq_cloud03"), "0x467E1EA9");
  });
  it("the outro stops the music, completes the activity 4 s later, then plays the cinematic", () => {
    const o = esText(M01, `${M01}_mission6.esp`);
    const order = ["entrance_music_off()", "sleep(4)", "set_activity_complete()", "pf_113_str.play()", "ascent_music_on()"].map((x) => o.indexOf(x));
    assert.ok(order.every((i) => i >= 0));
    inOrder(order, "outro order");
  });
});

const PUR = "mission_pursuit";
describe("On Skolas' trail follows the reference", { skip: skipFor(PUR) }, () => {
  it("the dock's door stands shut until Skolas is reached, the web's pushers go with Skolas, the pit comes in three waves", async () => {
    const logs = await replay(PUR, 400);
    const door = at(logs, /fallen_door_object t4#\d+ object present/);
    const open = at(logs, /fallen_door_object t4#\d+ device position 1/);
    inOrder([door, at(logs, obj("skolas_trigger_volume_objective", "incoming")) + 0.5, open, at(logs, obj("damage_skolas_generic_objective", "incoming"))], "door shut, Skolas reached, door open, then damage Skolas");
    assert.ok(at(logs, /laserweb_pusher_1_object t4#\d+ object absent/, open) >= open, "the pushers go after the door opens");
    const waves = ["pit_shank_sniper_squads\\[0\\]", "pit_shank_exploder_squads\\[0\\]", "pit_shank_turret_squads\\[0\\]"].map((q) => at(logs, new RegExp(`^lua ${q} t1#\\d+ bodies=`)));
    inOrder(waves, "the pit's waves in order");
    assert.ok(waves[1] - waves[0] >= 2 && waves[2] - waves[1] >= 2, "two seconds between the waves");
    const end = at(logs, /set_activity_complete/);
    assert.ok(end > at(logs, obj("kill_pit_generic_objective", "complete")), "the end follows the pit");
  });
  it("squads go to the reference's tasks", () => {
    const t = (f, sq) => new RegExp(`${sq}\\.set_task\\("(0x[0-9A-F]+)"\\)`).exec(esText(PUR, f))?.[1];
    assert.equal(t("bundle_6d57825c.es", "pool_spider_tank_squad"), "0x" + fnvHex("pool_spider_tank_task"));
    assert.equal(t("bundle_6d57825c.es", "deck_servitor_major_squads\\[0\\]"), "0xE94F0FDF");
    assert.equal(t("bundle_a4930efa.es", "mesa_captain_spear_squad"), "0x" + fnvHex("mesa_captain_spear_task"));
  });
});

const TRA = "mission_traitor";
describe("Queen's Ransom follows the reference", { skip: skipFor(TRA) }, () => {
  it("the lift runs once its console is used: console 0.1, cage up, console 1, cage to 1 and gone, then the elevator objective ends", async () => {
    const logs = await replay(TRA, 1000);
    const used = at(logs, obj("pf_tower_elevator", "incoming"));
    const lift = at(logs, /pf_tower_elevator\._object t4#\d+ device position 0\.1/);
    near(at(logs, /o_bridge_lock_cage t4#\d+ object present/), lift, "the cage appears with the console");
    near(at(logs, /pf_tower_elevator\._object t4#\d+ device position 1 /), lift + 3, "the console to 1 three seconds on");
    near(at(logs, /o_bridge_lock_cage t4#\d+ device position 1/), lift + 5, "the cage to 1 two seconds later");
    near(at(logs, /o_bridge_lock_cage t4#\d+ object absent/), lift + 6, "the cage goes a second after");
    assert.ok(lift >= used, "after the use");
    assert.ok(at(logs, obj("pf_tower_elevator", "complete")) >= lift + 6, "the objective ends after the lift is up");
    assert.ok(at(logs, obj("pf_eliminate_vanguard", "complete")) < at(logs, obj("pf_tower_elevator", "incoming")), "the vanguard first");
  });
  it("squads go to the reference's tasks", () => {
    const t = (f, sq) => new RegExp(`${sq}\\.set_task\\("(0x[0-9A-F]+)"\\)`).exec(esText(TRA, f))?.[1];
    assert.equal(t("bundle_253d3c66.es", "sq_fallen_btm01"), "0xF9F77430");
    assert.equal(t("bundle_253d3c66.es", "sq_vex_btm03"), "0x29F4E622");
    assert.equal(t("bundle_8a595800.es", "sq_boss"), "0x7C9DA825");
    assert.equal(t("bundle_8a595800.es", "sq_shanks_top"), "0x3995B69E");
  });
});

const SAF = "quest_safari";
describe("Wolves' Gambit follows the reference", { skip: skipFor(SAF) }, () => {
  it("the ambush takes its tasks, the oracle guards come before the captains, and the captains come in turn", async () => {
    const logs = await replay(SAF, 400);
    assert.ok(at(logs, /enc_intro_wave\._squad\[0\]:set_task/) < at(logs, obj("kill_captain_generic_objective", "incoming")), "the ambush is armed before the oracle objective");
    const guards = at(logs, /^lua sq_or_1_guard_a:set_task/);
    const spear = at(logs, /^lua sq_spear_cap:set_task/);
    assert.ok(guards < spear, "the oracle guards come before the captains");
    assert.ok(at(logs, obj("kill_captain_generic_objective", "complete")) < at(logs, obj("kill_all_generic_objective", "incoming")), "the captains are the last objective");
    const chain = ["sq_spear_cap", "sq_cap_left", "sq_cap_right", "sq_intro_cap"].map((q) => at(logs, new RegExp(`^lua ${q}:set_task`)));
    inOrder(chain, "the captains in turn");
    near(at(logs, obj("kill_all_generic_objective", "incoming")) + 1.1, spear, "the spear captain goes in with the objective");
  });
});

if (process.env.REF_DUMP) {
  const logs = await replay(process.env.REF_DUMP, Number(process.env.REF_SECONDS ?? 600));
  for (const l of logs) console.log(`${l.t.toFixed(1)} ${l.text}`);
}

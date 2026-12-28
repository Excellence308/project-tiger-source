// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The waypoints of objectives with no row <objective>._nav_point (tools/strike-gen/markers.mjs). Needs the private content
// export (D1_BUNDLES_DIR) and skips without it. Offline: nothing here says a waypoint draws in game.

import assert from "node:assert/strict";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { ANALOGY, CAPTURE } from "../tools/strike-gen/markers.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const NAV_POINT = 0x2c;
const OTHERS = new Set(["moon_raid_1", "raid_epiphany", "venus_raid_1"]); // raid scripts kept by hand

// Objectives in a phase with point rows that show none: neither a capture nor the names say which point, or the world has
// no generator here. "<phase row>/<objective>". Remove an entry when it gets a waypoint.
const UNMARKED = {
  act_cosmo_m1_dome_a: ["cosmo_m1_phase01_dome_a/obj_m1_o2"],
  act_cosmo_m6_rasputin: ["phase_rasputin_boss/sp_objective_kill"],
  arena_champion: ["phase_prison_main/airlock_objective", "phase_prison_main/round_1_objective", "phase_prison_main/round_2_objective", "phase_prison_main/round_3_objective", "phase_prison_main/round_4_objective", "phase_prison_main/round_5_objective", "phase_prison_treasure_room/treasure_room"],
  cosmo_portal_1: ["phase06/obj_s1_phase06_m1"],
  cosmo_portal_2: ["phase02/obj_r1_s2_strike2_phase02_m1", "phase03/obj_r1_s2_strike2_phase03_m1", "phase06/obj_r1_s2_strike2_phase05_m2"],
  mars_portal_1: ["phase01/pf_killsquads_atrium1", "phase03/pf_killsquads_atrium2", "phase06/pf_killsquads_preboss"],
  mars_portal_1_com01: ["phase01/pf_killsquads_atrium1", "phase03/pf_killsquads_atrium2", "phase06/pf_killsquads_preboss"],
  mars_portal_2: ["phase05_tank_commander/pf_obj_kill_commander"],
  mars_portal_2_com01: ["phase03_gatehouse_outer_tank_com01/pf_obj_gatehouse_arena_boss", "phase03_gatehouse_outer_tank_com01/pf_obj_gatehouse_arena_scan", "phase05_tank_commander_com01/pf_obj_kill_commander"],
  mars_portal_3: ["phase_lowergarden/pf_objective_lower", "phase_lowergarden/pf_objective_lower_gate", "phase_upper_uppergarden/pf_objective_cyclops"],
  mars_portal_3_com01: ["phase_boss/pf_objective_kill_a", "phase_lowergarden/pf_objective_lower", "phase_lowergarden/pf_objective_lower_gate", "phase_lowergarden/pf_objective_lower_taken_boss", "phase_lowergarden/pf_objective_lower_taken_kill", "phase_lowergarden/pf_objective_lower_taken_polyps", "phase_upper_uppergarden/pf_objective_cyclops"],
  mission_beagle: ["phase_rocketyard_boss/obj_kill_hive", "phase_scan_graveyard/obj_scannables", "phase_siva_reveal/obj_clear_out_hostiles"],
  mission_darksnow: ["taken_reveal_base_phase/kill_taken_objective"],
  mission_deja: ["strength_escape_b_phase/escape_objective"],
  mission_elevator: ["gantry_ball_phase/elevator_objective"],
  mission_fireworks: ["phase_defend/pobj_defend", "phase_finale/pobj_finale"],
  mission_hound: ["phase_bunker_takedown/bunker_destroy_generators_generic_obj", "phase_bunker_takedown/bunker_goto_shield_obj", "phase_foundry_arrival/foundry_interior_enter_plaguelands_generic_objective", "phase_foundry_arrival/foundry_interior_kill_ai_generic_objective", "phase_trenches_infiltrate/trenches_destroy_aaguns_generic_obj"],
  mission_marathon_hunter: ["phase_longshot_kill/pf_obj_kill_vex"],
  mission_marathon_warlock: ["cleanse_arc_01_phase/pf_obj_cleanse_arc"],
  mission_memory: ["phase_combatbreach/pobj_combatbreach", "phase_combatbreach/pobj_stashbreach", "phase_hintbreach/pobj_goto_breach", "phase_hintbreach/pobj_hintbreach", "phase_hintgraveyard/pobj_chasecaptain", "phase_hintgraveyard/pobj_gotograveyard", "phase_hinthangar/pobj_hinthangar", "phase_hinthighway/pobj_gotorail", "phase_hinthighway/pobj_storm_ketch"],
  mission_paradox: ["bridge_phase/destroy_taken_objective", "goto_baby_ruins_phase/explore_vault_objective"],
  mission_pitbull: ["pitbull_atrium_defend_phase/pitbull_atrium_clear_again_objective", "pitbull_atrium_get_data_phase/pitbull_atrium_clear_objective"],
  mission_pug: ["phase_gondola/obj_ride_the_gondola", "phase_gondola/obj_start_gondola", "phase_mountain_top/obj_kill_worshippers", "phase_mountain_top/obj_mountain_clear"],
  mission_pursuit: ["phase_baby_dock_main/kill_tank_generic_objective"],
  mission_research: ["phase_prep/pobj_defend"],
  mission_souvenir: ["lens_bridge_phase/goto_lens_objective", "lens_bridge_phase/lens_get_key_objective", "lens_bridge_phase/lens_summon_bridge_objective", "lens_hallway_phase/lens_goto_funeral_objective"],
  mission_topknot: ["phase_topknot_deadking_closing_orb/closing_stage", "phase_topknot_deadking_opening_orb/opening_stage"],
  mission_touchdown: ["phase_touchdown_disable_core/disable_shroud", "phase_touchdown_disable_core/goto_core_fallback"],
  mission_traitor: ["phase_tower_kill/pf_kill_boss"],
  mission_word: ["phase_fortress_discovery/po_discover", "phase_fortress_discovery/po_info", "phase_fortress_discovery/po_kill_defenses", "phase_fortress_discovery/po_surprise", "phase_foundry_start/po_start", "phase_tanker_clues/po_clues_collect", "phase_tanker_clues/po_open", "phase_tanker_key/po_key", "phase_tanker_key/po_key_gather", "phase_tanker_key/po_key_miniboss", "phase_tanker_key/po_start", "phase_tanker_lock/po_lock"],
  quest_apollo: ["uppergarden_scan_phase/scan_gate_objective"],
  quest_bonzo_dlc01: ["kill_bonzo_phase01/po_fight"],
  quest_infidel: ["phase_highway/final_wave"],
  quest_nightcrawler: ["phase_lowercitadel/kill_captain_generic_objective", "phase_wormway/kill_thrall_generic_objective"],
  quest_rock: ["phase_dig_site_goto/pf_obj_find_sunbreakers", "phase_dig_site_kill_vex/pf_obj_kill_vex"],
  quest_safari: ["phase_raid_bridge/kill_captain_generic_objective", "phase_raid_bridge_boss/kill_all_generic_objective"],
  quest_screw_dlc01: ["screw_boss_phase02/screw_phase02_endure_objective", "screw_boss_phase02/screw_phase02_objective"],
  raid_promise: ["guard_caves_phase/po_guard_caves"],
  strike_dolphin_dlc03: ["phase02/obj_r1_s2_strike2_phase02_m1", "phase03/obj_r1_s2_strike2_phase03_m1"],
  strike_kingpin: ["scan_wormway_phase/pf_obj_cabal", "scan_wormway_phase/pf_obj_destroy_goliath", "scan_wormway_phase/pf_obj_scan"],
  strike_lobster: ["dig_site_phase/carry_objective", "ruins_phase/relic_objective", "ruins_phase/word_objective"],
  strike_oath: ["phase_hubbunker/pobj_gotomidboss", "phase_hubbunker/pobj_hubbunker"],
  strike_overlord: ["overlord_crux_boss_phase/pf_kill_bosses"],
  strike_oyster: ["phase_moonbay_boss/kill_bay_generic_objective", "phase_moonbay_tank/kill_tank_generic_objective"],
  strike_pandora: ["pandora_cell_boss_phase/pf_generic_kill_watcher"],
  strike_starfish: ["phase06/obj_s1_phase06_m1"],
  strike_tracker: ["fallen_northerntides_phase/pf_tracker_door_obj", "gates_southerntides_phase/pf_bring_charge", "gates_southerntides_phase/pf_get_charge"],
  strike_turtle_dlc03: ["phase01/po_kill_reinforcements"],
  strike_vampire: ["phase_moonbay_boss/kill_bay_generic_objective", "phase_moonbay_tank/kill_tank_generic_objective"],
  venus_portal_2: ["phase_dock_defend/pf_defend_ghost", "phase_dock_goto/pf_goto_dock", "phase_dock_objective01/pf_clear_dock", "phase_technogod_boss/pf_kill_archon", "phase_technogod_boss/pf_summon_boss", "phase_technogod_goto/pf_goto_technogod", "phase_technogod_objective02/pf_kill_fallen", "phase_thieves_den_goto/pf_goto_thieves_den"],
  venus_portal_2_redux: ["phase_dock_defend_redux/pf_defend_ghost", "phase_dock_goto_redux/pf_goto_dock", "phase_dock_objective1_redux/pf_clear_dock", "phase_technogod_boss_redux/pf_kill_archon", "phase_technogod_boss_redux/pf_kill_taken_boss", "phase_technogod_boss_redux/pf_summon_boss", "phase_technogod_boss_redux/pf_summon_taken_boss", "phase_technogod_goto_redux/pf_goto_technogod", "phase_technogod_objective_redux/pf_kill_fallen", "phase_technogod_objective_redux/pf_kill_taken", "phase_thieves_den_goto_redux/pf_goto_thieves_den"],
};

const skip = bundlesPathFor("act_venus_m06_ketch", process.env) ? false : "no content export (set D1_BUNDLES_DIR)";
if (skip) console.log(`# skipped: ${skip}`);

const rowsOf = (bundles) => (Array.isArray(bundles.bundles) ? bundles.bundles : Object.values(bundles.bundles ?? {})).flatMap((t) => t.rows.map((r) => ({ ...r, bundle: t.bundle })));
const read = (path) => readFileSync(path, "utf8").replace(/\r/g, "");

function unmarked(world) {
  const dir = join(SCRIPTS, world, "es", world);
  const sub = join(dir, world);
  if (!existsSync(sub) || !bundlesPathFor(world, process.env)) return [];
  const names = new Map(rowsOf(readBundlesFile(bundlesPathFor(world, process.env))).map((r) => [r.name, r]));
  const classes = new Map(readdirSync(dir).filter((f) => f.endsWith(".esu")).map((f) => [f.slice(0, -4), read(join(dir, f))]));
  const root = existsSync(join(dir, `${world}.es`)) ? read(join(dir, `${world}.es`)) : "";
  const out = [];
  for (const file of readdirSync(sub).filter((f) => f.endsWith(".esp"))) {
    const phase = new RegExp(`^${file.slice(0, -4)} (\\S+)$`, "m").exec(root)?.[1];
    if (!phase) continue;
    const points = [...names.values()].filter((r) => r.typeId === NAV_POINT && r.name.startsWith(`${phase}.`));
    if (!points.length) continue;
    const text = read(join(sub, file));
    for (const [, cls, name] of text.matchAll(/^(\w+) (\w+)$/gm)) {
      const body = classes.get(cls) ?? "";
      if (cls !== "player_objective" && !/^player_objective /m.test(body)) continue;
      if (names.has(`${phase}.${name}._nav_point`) || body.includes("nav_point_activate")) continue;
      if (!new RegExp(`\\b${name}(\\._player_objective)?\\.nav_point_activate`).test(text)) out.push(`${phase}/${name}`);
    }
  }
  return out.sort();
}

describe("no objective of a phase with point rows is silently without a waypoint", { skip }, () => {
  it("every unmarked one is in the list, and the list holds no marked one", () => {
    const found = {};
    for (const world of readdirSync(SCRIPTS)) {
      const list = OTHERS.has(world) ? [] : unmarked(world);
      if (list.length) found[world] = list;
    }
    assert.deepEqual(found, UNMARKED);
  });
});

// Every line that ends a marked objective, in its own phase or a later one, follows the call that clears its waypoint.
describe("a marked objective's waypoint is cleared wherever a phase ends it", { skip }, () => {
  it("every entry", () => {
    const bad = [];
    for (const world of new Set([...Object.keys(CAPTURE), ...Object.keys(ANALOGY)])) {
      const dir = join(SCRIPTS, world, "es", world);
      const root = read(join(dir, `${world}.es`));
      const names = new Set(rowsOf(readBundlesFile(bundlesPathFor(world, process.env))).map((r) => r.name));
      const files = readdirSync(join(dir, world)).filter((f) => f.endsWith(".esp")).map((f) => ({ phase: new RegExp(`^${f.slice(0, -4)} (\\S+)$`, "m").exec(root)?.[1], lines: read(join(dir, world, f)).split("\n").map((l) => l.trim()) }));
      for (const key of Object.keys({ ...CAPTURE[world], ...ANALOGY[world] })) {
        const [phase, name] = key.split("/");
        const shared = !names.has(`${phase}.${name}`) && !names.has(`${phase}.${name}._player_objective`);
        let ends = 0;
        for (const file of files) {
          const declares = file.lines.some((l) => new RegExp(`^\\S+ ${name}$`).test(l));
          const refs = [...(file.phase === phase || (shared && declares) ? [name] : []), ...(file.phase === phase ? [] : [`get_outer().${phase}.${name}`])];
          file.lines.forEach((line, i) => {
            const ref = refs.find((r) => [`${r}.finish(`, `${r}.set_complete(`, `done(${r})`].some((call) => line.startsWith(call)));
            if (!ref) return;
            ends++;
            const before = file.lines[i - 1];
            if (![`${ref}._player_objective.nav_point_clear()`, `${ref}.nav_point_clear()`].some((c) => before.startsWith(c))) bad.push(`${world} ${key}: ${file.phase} ends it without a clear`);
          });
        }
        if (!ends) bad.push(`${world} ${key}: nothing ends it`);
      }
    }
    assert.deepEqual(bad, []);
  });
});

async function replay(world) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world, process.env));
  const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles);
  const session = await ActivitySession.create({
    activity: world,
    assist: { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds: 20 },
    bs,
    bundles,
    emit: () => undefined,
    incidents: IncidentTable.load(),
    phaseIndex: 0,
    scripts: synth.scripts,
  });
  const messages = [...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })];
  for (let tick = 1; tick <= 7200 * session.tickHz; tick++) {
    const out = session.handle({ now: tick, type: "tick" });
    messages.push(...out);
    if (out.some((m) => m.type === "ended")) break;
  }
  const rows = rowsOf(bundles);
  const name = (ref) => rows.find((r) => r.bundle === ref.bundle && r.typeId === ref.typeId && r.typeIndex === ref.typeIndex)?.name;
  // objective row name -> the waypoint rows (or undefined) it carried while announced, then whether it was cleared after
  const seen = new Map();
  for (const change of messages.filter((m) => m.type === "rows").flatMap((m) => m.changes)) {
    if (change.kind !== "playerObjective") continue;
    const key = name(change.item);
    const entry = seen.get(key) ?? { points: new Set(), cleared: false, announced: false };
    seen.set(key, entry);
    const ref = change.state.navPoints?.[0]?.ref;
    if ([1, 2].includes(change.state.state)) entry.announced = true;
    if (ref) entry.points.add(name(ref));
    entry.cleared = entry.points.size > 0 && !ref;
  }
  return seen;
}

describe("offline replay: a marked objective shows its waypoint when announced", { skip }, () => {
  it("Scourge of Winter: all six objectives of its four phases, each cleared at finish", async () => {
    const seen = await replay("act_venus_m06_ketch");
    const want = {
      "phase_thieves_den_hunt_kell.pf_goto_thieves_den": "ap_thieves_den",
      "phase_thieves_den_hunt_kell.pf_kill_kell": "ap_thieves_den",
      "phase_ketch_infiltrate.pf_goto_dock": "ap_dock",
      "phase_ketch_infiltrate.pf_infiltrate_ketch": "ap_ketch",
      "phase_ketch_goto_throne.pf_goto_throne": "ap_throne",
      "phase_ketch_kill_captain.pf_kill_captain": "ap_boss",
    };
    for (const [objective, point] of Object.entries(want)) {
      const entry = seen.get(`${objective}._player_objective`);
      assert.ok(entry?.announced, `${objective} is announced`);
      assert.deepEqual([...entry.points], [`${objective.split(".")[0]}.${point}`], objective);
      assert.ok(entry.cleared, `${objective}: cleared`);
    }
  });

  for (const world of new Set([...Object.keys(CAPTURE), ...Object.keys(ANALOGY)])) {
    it(world, async () => {
      const seen = await replay(world);
      const entries = Object.entries({ ...CAPTURE[world], ...ANALOGY[world] });
      let reached = 0;
      for (const [key, point] of entries) {
        const [phase, objective] = key.split("/");
        // a bare objective is its own row, without the ._player_objective suffix
        const entry = [`${phase}.${objective}._player_objective`, `${objective}._player_objective`, `${phase}.${objective}`].map((n) => seen.get(n)).find(Boolean);
        if (!entry?.announced) continue; // the replay does not get that far
        reached++;
        const row = point.includes(".") ? `${phase}.${point}` : point;
        assert.ok(entry.points.has(row) || entry.points.has(`${phase}.${point}`), `${key}: shows ${point}, saw ${[...entry.points]}`);
      }
      console.log(`# ${world}: ${reached} of ${entries.length} marked objectives announced`);
    });
  }
});

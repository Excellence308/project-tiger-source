// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Restoration, The Dark Within and The Last Array follow the 56578 reference script: the order of the objects, tasks and waits in our
// generated scripts. Offline text checks of the committed scripts; nothing here says a squad moves in game.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const text = (w, file) => readFileSync(join(SCRIPTS, w, "es", w, w, file), "utf8");
const inOrder = (t, parts) => {
  let at = -1;
  for (const p of parts) {
    const i = t.indexOf(p, at + 1);
    assert.ok(i > at, `${p} follows the one before it`);
    at = i;
  }
};

describe("The Dark Within", () => {
  const e = text("act_cosmo_m1_dome_a", "enc_dome_a_m1.es");
  it("points the squads at the bundle's objective and tasks the basement squads from the party's triggers, each wait counted from the step before", () => {
    assert.match(e, /sq_hive_basement_thrall01\.set_objective\(obj_hive_dome_a01\)/);
    inOrder(e, ['sq_hive_basement_thrall01.set_task("0x0A52BC0C")', "place_squads([sq_hive_basement_thrall01, sq_hive_basement_troopers01]", "o_door01.set_device_position(1)"]);
    // three lanes woken together, each released by its own trigger alone
    inOrder(e, ["lane_first_arrival.wake()", "lane_second_arrival.wake()", "lane_force_arrival.wake()"]);
    const lane = (n) => e.slice(e.indexOf(`script ${n}():`)).split("\n\n")[0];
    inOrder(lane("lane_first_arrival"), ["sleep_until(pt_spawn_hive_intro01.is_triggered())", 'sq_hive_basement_thrall01.set_task("0xC0A49850")']);
    inOrder(lane("lane_second_arrival"), ["sleep_until(pt_spawn_hive_intro02.is_triggered())", 'sq_hive_basement_troopers01.set_task("0x2B7C8518")']);
    inOrder(lane("lane_force_arrival"), ["sleep_until(pt_spawn_hive_intro02_force.is_triggered())", 'sq_hive_basement_troopers02.set_task("0x8F0587DE")', "sleep(3.4)", 'sq_hive_basement_troopers01.set_task("0x2B7C8512")']);
    assert.doesNotMatch(e, /sleep_until_timeout\((?!boss\.is_alive)|\bor pt_spawn/);
  });
  it("tasks the wizard before it is placed and the rush after it falls", () => {
    const u = e.slice(e.indexOf("script run_upper():"));
    inOrder(u, ["sleep_until(pt_thrall_unfreeze.is_triggered())", 'sq_hive_upper_wizard01.set_task("0x8F0587D6")', "place_squads([sq_hive_upper_wizard01], [])", "sleep(0.4)", 'sq_hive_upper_front02.set_task("0xA422EB12")', "sleep(0.8)", 'set_task("0x8F0587D9")', 'sq_hive_upper_rush01.set_task("0x185D6C4D")', "squads_dead([sq_hive_upper_wizard01]", 'sq_hive_upper_rush02.set_task("0x8F0587DA")', "place_squads([sq_hive_upper_rush02"]);
  });
});

describe("The Last Array", () => {
  const w = "act_cosmo_m4_dome_c";
  it("tasks every Fallen and Hive squad before placing it, a party wait counted from the step before and ending when the party is past it", () => {
    const c = text(w, "enc_dome_c_m4.es");
    assert.match(c, /sq\.set_objective\(obj_dome_c_m4_fallen\)/);
    assert.match(c, /sq\.set_objective\(obj_dome_c_m4_hive\)/);
    inOrder(c, ['sq_fallen_corridor01a.set_task("0x3063824D")', "sleep_until(pm_corridor01c_spawn", 'sq_fallen_corridor01c1.set_task("0xE8837089")', "sq_fallen_flank01.place()", 'sq_fallen_ctrlambush01.set_task("0x796C857D")',
      "script run_hive_waves()", 'sq_hive_assault_thrall_first1.set_task("0x35D0A469")', 'sq_hive_assault_heavy03a.set_task("0x2B7C851D")']);
    assert.match(c, /sleep_until\(pm_corridor01c_spawn\.was_entered\(\) or pm_corridor01d_spawn/, "the step the reference gives past_corridor01() also ends when the party is past it");
    assert.match(c, /sleep_until\(pm_refresh_outdoor_enc01\.was_entered\(\) or pm_outdoor_enc_start\.was_entered\(\)\)\n/, "the outdoor step waits on the exact monitors");
    assert.match(c, /sleep_until\(pm_outdoor_enc_wave02\.test_any_inside\(\)\)/, "wave02 is crossed on the way in: only who is there now counts");
    assert.doesNotMatch(c, /sleep_until_timeout\((?!boss\.is_alive)/, "no wait of ours ends a step early");
    assert.doesNotMatch(c, /def outside|def past_corridor|def bring_in|def place_on_task/);
    const a = text(w, "enc_dome_a_m4.es");
    inOrder(a, ["sleep_until(pm_players_domea_upper02.was_entered())", 'sq_hive_upper01.set_task("0x185D6C4D")', "sq_hive_upper03.place()"]);
  });
  it("lets the console be used without clearing the corridors first", () => {
    const m = text(w, `${w}_mission2.esp`);
    inOrder(m, ["begin_corridors()", "arm_o2()"]);
    assert.doesNotMatch(m, /corridors_cleared/);
  });
});

describe("The Warmind", () => {
  it("tasks the pipe room, the guards (from the party's triggers) and the waves before moving them on", () => {
    const e = text("act_cosmo_m2_dome_c", "enc_dome_c_m2.es");
    assert.match(e, /sq\.set_objective\(obj_fallen_dome_c_m2_piperoom\)/);
    assert.match(e, /sq\.set_objective\(obj_fallen_dome_c_m2_guards\)/);
    inOrder(e, ["script run_pipe_room()", "o_basement_door01.set_device_position(1)", 'sq_fallen_piperoom02a.set_task("0x8F0587D9")', "script sc_guards_trigger01()", "sleep_until(pt_fallen_guards_spawn01.is_triggered())", "script sc_guards_trigger02()", 'sq_fallen_guards02a.set_task("0x8F0587DD")', "sleep_until(sq_fallen_guards02d.alive_count() > 0)", "sleep(1)", 'sq_fallen_guards01.set_task("0x92058C9E")',
      "seq_fallen_wave_announce.start()", "script run_waves()", 'sq_fallen_wave01a.set_task("0x043EEF51")', 'sq_fallen_wave03b.set_task("0x2C9B98FD")', "sleep(13.3)"]);
    assert.match(e, /place_squads\(\[sq_t2_fallen_wave02a, sq_t2_fallen_wave02b, sq_fallen_wave02c/);
    assert.match(e, /sq_t2_fallen_wave02a\.set_task\("0x043EEF53"\)/);
  });
});

// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Undying Mind (world mars_portal_3; activity 306 and the strike activities that name the same world). Names and types are the
// content export's. The start and the region order (lowergarden, uppergarden, hypogeum) are those of the live capture of this
// strike (Xbox 360, build 51539; notes/d1-live-captures-2026-11-05.md). Which squad takes which step, every delay and every time
// limit are stand-ins, not seen in the game's data.
import { READY, build } from "./build.mjs";
import { HDR, comment } from "./lib.mjs";
import { ownReadme } from "./own.mjs";

const W = "mars_portal_3";
const LOWER = "enc_lowergarden_portal3";
const UPPER = "enc_uppergarden_portal3";
const HYPO = "enc_hypogeum_portal3";

// A wave prefab (rows <name>._squad[0] and <name>._objective, and its own dropship, monitor and volume): only the squad is placed,
// directly, on the prefab's own objective.
const WAVE = `${W}_wave`;
const WAVE_CLASS = `${HDR.trim()}
#
# es\\${W}\\${WAVE}.esu
#
${comment("A wave prefab as the bundle keeps it (rows <name>._squad[0] and <name>._objective). The script points the squad at the objective and places it directly; the prefab's transport squad, monitor and volume are not written. Our name for the class.")}

static_array<squad, 1> _squad
objective _objective

def arm():
    _squad[0].set_objective(_objective)
`;

// A wave: placed, then the next comes when it is down or after 90 s (pacing, ours). A sequence ends on finish(), the shared wait on every
// squad of it (carry.mjs), which also goes on once nothing in them changed for 180 s.
const WAVE_DEF = `def wave(squads):
    for sq in squads:
        sq.place()
    sleep(8)
    sleep_until_timeout(group_dead(squads), 90)  # pacing, ours: it only brings the next wave`;

const refs = (names) => names.map((n) => `${n}._squad[0]`).join(", ");
const finish = (groups) => {
  const names = groups.flat(), boss = names.filter((n) => n === "wave_boss");
  const rest = `sleep_until(squads_spent([${refs(names.filter((n) => !boss.includes(n)))}], []))`;
  return boss.length ? `${rest}\n    # the boss: no time limit\n    sleep_until(squads_dead([${refs(boss)}], []))` : rest;
};
const waves = (...names) => `${names.map((n) => `${n}.arm()\n    `).join("")}wave([${names.map((n) => `${n}._squad[0]`).join(", ")}])`;
const classes = (...names) => names.map((n) => `${WAVE} ${n}`);
const nn = (stem, ...n) => n.map((x) => `${stem}${x}`);

const LOWER_WAVES = [
  [...nn("smp_lower", 1, 2, 3, 4, 5)],
  [...nn("cloud_sniper", 1, 2, 3, 4, 5), "vexcloud_lowgarden"],
  ["wave_1_back", "wave_1_front", "wave_1_front_1"],
  ["wave_2_front", "wave_2_top", "wave_2_top_1", "wave_2_harpy1", "wave_2_harpy2"],
  ["wave_3_back", "wave_3_harpy1", "wave_3_harpy2"],
  nn("cloud_hydra_", "top", "left", "right", "front"),
  ["wave_boss"],
];
// one group at the start of the fight, then one at each of the five trigger volumes
const UPPER_WAVES = [["a1", "a2", "a3"], ["b1", "b2", "b3"], ["c1", "c2"], ["d1", "d2"], ["e1", "e2", "e3"], ["f1", "f2", "f3"]].map((g) => nn("vexcloud_upper_", ...g));
const ADDS_2 = nn("vexcloud_adds_", "2a", "2b", "2c");
const ADDS_3 = nn("vexcloud_adds_", "3a", "3b");
const BOSS_ADDS = ["vexcloud_adds1", "vexcloud_adds2", "vexcloud_adds1_1", "vexcloud_adds2_1"];

const spec = {
  world: W,
  phaseBundle: "mars_portal3_activity",
  start: ["lowergarden", "phase_lowergarden"],
  pad: 24,
  generic: true,  // doors are opened by build.mjs and squads are pointed at their bundle's one objective
  rootComment: `The Undying Mind (world mars_portal_3; activity 306 and the strike activities that name the same world). The root starts nothing of its own: it declares the six phase rows of its bundle in the order they are played. The order of the regions is that of the live capture of this strike (Xbox 360, build 51539); the order inside a phase and every delay are stand-ins.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: lowergarden is slice set 104, uppergarden 200, hypogeum 88). The capture starts in slice set 104.`,
  rootDoors: ["o_lowergarden_door"],
  phases: [
    {
      name: "phase_lowergarden",
      region: "lowergarden",
      short: "the lower garden: its waves, the gate and the way up",
      comment: `the lower garden. Once the party is ready the activity goes live. Its Vex fight in waves, then the gate (done at its volume, or after 120 s, ours), then the way to the upper garden (done in the location the row holds). The lower garden's Vex barrier stays down.`,
      objectives: ["pf_objective_lower", "pf_objective_lower_gate", "pf_objective_upper"],
      areas: { pf_objective_upper: "uppergarden" },
      decls: [["location", "uppergarden"]],
      encs: [LOWER],
      body: `${READY}
pf_objective_lower.announce()
${LOWER}.begin_lower()
sleep_until(${LOWER}.lower_cleared())
pf_objective_lower.finish()
pf_objective_lower_gate.announce()
${LOWER}.open_doors()
sleep_until_timeout(${LOWER}.at_gate(), 120)  # open value: ours
pf_objective_lower_gate.finish()
pf_objective_upper.announce()
sleep_until(pf_objective_upper.reached())
pf_objective_upper.finish()`,
    },
    {
      name: "phase_uppergarden",
      region: "uppergarden",
      short: "the upper garden: the climb to its gate",
      comment: `the climb. The upper garden's doors are opened as its objective starts (stand-in). Done at the gate's volume or when the climb's squads are dead.`,
      objectives: ["pf_objective_gate"],
      encs: [UPPER],
      body: `pf_objective_gate.announce()
${UPPER}.begin_climb()
sleep_until(pf_objective_gate.reached() or ${UPPER}.climb_cleared())
pf_objective_gate.finish()`,
    },
    {
      name: "phase_upper_uppergarden",
      region: "uppergarden",
      short: "the top of the garden: the waves and the cyclops",
      comment: `the top of the garden: the waves, then the turret's cyclops.`,
      objectives: ["pf_objective_kill", "pf_objective_cyclops"],
      encs: [UPPER],
      body: `pf_objective_kill.announce()
${UPPER}.begin_waves()
sleep_until(${UPPER}.waves_cleared())
pf_objective_kill.finish()
pf_objective_cyclops.announce()
${UPPER}.begin_cyclops()
sleep_until(${UPPER}.cyclops_dead())
pf_objective_cyclops.finish()`,
    },
    {
      name: "phase_hypogeum",
      region: "hypogeum",
      short: "into the Hypogeum",
      comment: `the way into the Hypogeum. Done at the gate's volume or when the entry's squads are dead.`,
      objectives: ["pf_objective_gate"],
      encs: [HYPO],
      body: `pf_objective_gate.announce()
${HYPO}.begin_entry()
sleep_until(pf_objective_gate.reached() or ${HYPO}.entry_cleared())
pf_objective_gate.finish()`,
    },
    {
      name: "phase_boss",
      region: "hypogeum",
      short: "the Undying Mind",
      comment: `the boss (pf_objective_kill_a). The phase ends when it is dead.`,
      objectives: ["pf_objective_kill_a"],
      encs: [HYPO],
      body: `pf_objective_kill_a.announce()
${HYPO}.begin_boss()
sleep_until(${HYPO}.boss_dead())
pf_objective_kill_a.finish()`,
    },
    {
      name: "phase_end",
      region: "hypogeum",
      short: "the end of the strike",
      outro: true,
      comment: `the end of the strike. The phase row holds no other row.`,
      body: `sleep(9)
set_activity_complete()`,
    },
  ],
  extraClasses: [[WAVE, WAVE_CLASS]],
  encounters: [
    {
      bundle: LOWER,
      doors: ["o_lowergarden_door"],
      header: `The lower garden: the encounter of phase_lowergarden. The harpies and snipers, then the wave prefabs in the order of their names, the last wave_boss. Order, grouping and limits are stand-ins.`,
      extraDecls: classes(...LOWER_WAVES.flat()),
      body(e) {
        e.bools.push("lower_done = false");
        e.trig("pt_gate:tv_gate");
        return `${WAVE_DEF}

def begin_lower():
    sc_lower.wake()

script sc_lower():
    ${e.F("sq_harpy_right", "sq_harpy_left", "sq_sniper_right", "sq_sniper_left")}
    ${LOWER_WAVES.map((g) => waves(...g)).join("\n    ")}
    ${finish(LOWER_WAVES)}
    lower_done = true

def lower_cleared():
    return lower_done

def at_gate():
    return pt_gate.is_triggered()`;
      },
    },
    {
      bundle: UPPER,
      header: `The upper garden: the encounter of phase_uppergarden and phase_upper_uppergarden. The climb's squads, the upper waves (the first at once, then one at each trigger volume b to f, or after 30 s) and the cyclops with its adds. Order, grouping and limits are stand-ins.`,
      extraDecls: classes(...UPPER_WAVES.flat(), ...ADDS_2, ...ADDS_3),
      body(e) {
        e.bools.push("climb_done = false", "waves_done = false", "cyclops_done = false");
        e.trig("pt_stair:tv_stair", "pt_upper_stair:tv_upper_stair", ...["b", "c", "d", "e", "f"].map((n) => `pt_trigger_${n}:tv_trigger_${n}`));
        e.member("sq_turret__cyclops");
        const upper = UPPER_WAVES.map((g, i) => (i ? `sleep_until_timeout(pt_trigger_${"bcdef"[i - 1]}.is_triggered(), 30)  # open value: ours\n    ` : "") + waves(...g));
        return `${WAVE_DEF}

def begin_climb():
    sc_climb.wake()

script sc_climb():
    sleep_until_timeout(pt_stair.is_triggered(), 60)  # open value: ours
    ${e.F("sq_hypo", "sq_ledge", "sq_pit", "sq_annex", "sq_stair_a", "sq_stair_b", "sq_stair_c", "sq_stair_d")}
    sleep_until_timeout(pt_upper_stair.is_triggered(), 60)  # open value: ours
    ${e.F("sq_bottom", "sq_bottom_1", "sq_harpy1", "sq_stair_upper")}
    climb_done = true

def climb_cleared():
    return climb_done

def begin_waves():
    sc_waves.wake()

script sc_waves():
    ${upper.join("\n    ")}
    ${finish(UPPER_WAVES)}
    waves_done = true

def waves_cleared():
    return waves_done

def begin_cyclops():
    sc_cyclops.wake()

script sc_cyclops():
    ${e.F("sq_turret_minions")}
    ${waves(...ADDS_2)}
    ${e.P("sq_turret")}
    ${ADDS_3.map((n) => `${n}.arm()\n    ${n}._squad[0].place()`).join("\n    ")}
    wait_fall(sq_turret__cyclops)
    cyclops_done = true

def cyclops_dead():
    return cyclops_done`;
      },
    },
    {
      bundle: HYPO,
      header: `The Hypogeum: the encounter of phase_hypogeum and phase_boss. The entry's Vex, then the boss's two intro squads and the boss with its four add prefabs. The warp gate, the confluxes and the containment wall are not written. Order and limits are stand-ins.`,
      extraDecls: classes(...BOSS_ADDS),
      body(e) {
        e.bools.push("entry_done = false", "boss_done = false");
        e.trig("pt_start_boss:tv_start_boss");
        e.member("sq_boss__ultra_hydra");
        const vex = ["sq_vex_warped", ...nn("sq_vex_warped_", 1, 2, 3, 4, 5)];
        return `def begin_entry():
    sc_entry.wake()

script sc_entry():
    ${e.F("sq_entry_probe", "sq_entry_anchor", "sq_entry_upper")}
    ${e.F("sq_bouncer360", "sq_initial_sac", "sq_sac_1", "sq_sac_2", "sq_ammo", "sq_ammo_1")}
    ${e.F(...vex, "sq_back_bouncer")}
    entry_done = true

def entry_cleared():
    return entry_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    ${e.F("sq_boss_intro01", "sq_boss_intro02")}
    sleep_until_timeout(pt_start_boss.is_triggered(), 60)  # open value: ours
    ${e.P("sq_boss")}
    sc_adds.wake()
    wait_fall(sq_boss__ultra_hydra)
    sc_adds.kill()
    boss_done = true

script sc_adds():
    ${BOSS_ADDS.map((n) => `sleep(30)  # open value: ours\n    ${n}.arm()\n    ${n}._squad[0].place()`).join("\n    ")}

def boss_dead():
    return boss_done`;
      },
    },
  ],
};

console.log(JSON.stringify(build(spec)));

ownReadme(W, "The Undying Mind", "activity 306", "mars_portal_3.mjs",
  "The order of the regions is that of the live\ncapture of this strike (Xbox 360, build 51539). The order inside a phase, the doors' open times and every time limit are stand-ins\nuntil a run of ours confirms them. Not written: the dialogue, the transports of the wave prefabs, the warp gate, the containment\nwall, a hard wipe.");

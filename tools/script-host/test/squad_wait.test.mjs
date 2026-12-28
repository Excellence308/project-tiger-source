// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The shared wait on a squad (tools/strike-gen/carry.mjs): what the generated scripts' squads_dead() and fight() do with a squad the
// client reports and with one it never reports. A synthetic project (no game data) with the generator's own helper text, then the
// pinned rule's cases on it, offline: the clock here is the script host's tick, not a game's.
//
// The rule: a squad is fallen only when it was reported alive and its reported count has read 0 for 3 s (a count above 0 starts the 3 s
// again). A squad never reported alive (or reported only at 0) is carried on 60 s after ITS OWN placement, with one script line naming it,
// never earlier, never for a squad that is not placed, never twice; a new placement starts the 60 s again; and none is carried on until the
// client has reported at least one squad alive in the world. A boss (or a squad of the last fight) is never carried on and says what it waits
// for every 60 s. A transport squad is not waited on. No clock completes anything but the wait on a squad. With the lab assist's squad kind
// on, these waits are released by it as before.

import assert from "node:assert/strict";
import { describe, it } from "node:test";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet } from "../src/scripts.mjs";
import { ActivitySession } from "../src/session.mjs";
import { bossTest, bundleKit, finalSquads, hasMembers, slotMode, transportTest, waitClass, waitLists, waitedSquads } from "../tools/strike-gen/carry.mjs";
import { HELPERS, withKit } from "../tools/strike-gen/lib.mjs";
import { SYNTHETIC_FILES } from "./synthetic.mjs";

const skip = findBullshcript() ? false : "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)";
const WORLD = "test_world";
const phasePath = "es/testland/test_cine/test_cine_mission2.esp";
const squads = ["sq_a", "sq_b", "sq_boss", "sq_idle", "sq_ship"];
const modes = { sq_boss: { mode: "never", why: "a boss" }, sq_ship: { mode: "transport", why: "a transport" } };
const kit = bundleKit(WORLD, squads.map((ref) => ({ ref, row: { name: ref }, ...(modes[ref] ?? { mode: "plain", why: "" }) })));

function files(main) {
  return [
    ...SYNTHETIC_FILES.map((file) => (file.path !== phasePath ? file : {
      path: phasePath,
      text: `${kit.decls}
@member_counts({grunt: 2})
squad sq_a
@member_counts({grunt: 2})
squad sq_b
@member_counts({grunt: 1})
squad sq_boss
@member_counts({grunt: 1})
squad sq_idle
@member_counts({grunt: 1})
squad sq_ship

script init():
    pass

script complete():
    pass

${withKit(HELPERS, kit)}

script main():
${main.split("\n").map((l) => `    ${l}`).join("\n")}
`,
    })),
    { path: `es/utility_scripts/${WORLD}_squadwait.esu`, text: waitClass(WORLD) },
  ];
}

async function start(main, assist) {
  const bs = await loadBullshcript();
  const scripts = new ScriptSet(bs.api, files(`sq_b.place()\n${main}`)); // sq_b: the squad whose reports open the world's flow
  const s = await ActivitySession.create({ activity: "test_cine", assist, bs, emit: () => undefined, incidents: new IncidentTable(), phaseIndex: 1, scripts });
  assert.deepEqual(s.loaded().compile_errors, []);
  const logs = [];
  const take = (out) => { for (const m of out) if (m.type === "log") logs.push({ t: s.ticks / s.tickHz, text: m.text }); };
  take(s.handle({ type: "start" }));
  take(s.handle({ key: "1", type: "player_spawned" }));
  const row = (name) => {
    const o = s.runtime.objects.find((x) => x.row?.typeId === s.types.Squad && x.path?.endsWith(name));
    assert.ok(o, `squad ${name}`);
    return o.row;
  };
  const advance = (seconds) => { for (let i = 0; i < Math.round(seconds * s.tickHz); i++) take(s.handle({ now: s.ticks + 1, type: "tick" })); };
  const report = (name, count) => take(s.handle({ bundle: row(name).bundle, count, type: "squad_alive", type_index: row(name).typeIndex }));
  const lines = (re) => logs.filter((l) => re.test(l.text));
  const now = () => s.ticks / s.tickHz;
  for (let i = 0; i < s.tickHz; i++) take(s.handle({ now: s.ticks + 1, type: "tick" })); // the squads exist once the first tick has run
  return { advance, lines, logs, now, report, s };
}

const carried = (name) => new RegExp(`${WORLD}: the client never reported ${name} alive within 60 s of placing it, carrying on$`);
const done = "T released";
const released = (t) => t.lines(/T released/).length;

describe("the squads a script waits on", () => {
  it("lists them, an array by its elements and an indexed element as it is", () => {
    const arrays = new Map([["wave", 2]]);
    assert.deepEqual(waitedSquads("sleep_until(squads_dead([sq_a], [wave]))\nfight([sq_b], [])", arrays), ["sq_a", "wave[0]", "wave[1]", "sq_b"]);
    assert.deepEqual(waitedSquads("sleep_until(squads_dead([sq_a, wave[0], wave[1]], []))", arrays), ["sq_a", "wave[0]", "wave[1]"]);
    assert.deepEqual(waitedSquads("fight([sq_x, other[2]])", new Map()), ["sq_x", "other[2]"]);
    assert.deepEqual(waitedSquads("def squads_dead(squads, groups):\n    a = group_dead(squads)", new Map()), []);
  });
  it("reads every list of a call, nested brackets included", () => {
    assert.deepEqual(waitLists("sleep_until(squads_dead([a, b[0]], [c, d[1], e]))"), [["a", "b[0]"], ["c", "d[1]", "e"]]);
  });
});

describe("what the rules make of a squad's row", () => {
  const hash = (n) => { let h = 0x811c9dc5; for (const c of Buffer.from(n)) { h = Math.imul(h, 0x01000193) >>> 0; h ^= c; } return h >>> 0; };
  const row = (name, ...members) => ({ name, memberNames: members.map((m) => (typeof m === "string" ? hash(m) : m)) });
  it("a squad of transport archetypes only is a transport", () => {
    const t = transportTest();
    assert.ok(t(row("sq_fallen_dropship1", "pilot")));
    assert.ok(t(row("sq_x", "dropship")));
    assert.ok(t(row("sq_skiff", "skiff", "pilot")));
    assert.ok(t(row("sq_ambush_cloud05", "cloud")));
    assert.ok(t(row("sq_plat_wide_cloud", 0xf4ade490)), "the Vex clouds whose archetype has no known name");
    assert.ok(!t(row("sq_mixed", "pilot", "dreg")), "one other archetype makes it a fight");
    // pilot alone is not enough: a pike rider is an enemy that is killed; a vehicle by archetype or by name is
    assert.ok(!t(row("sq_rider", "pilot")), "pilot alone, no vehicle name");
    assert.ok(!t(row("sq_pike", "pilot")));
    assert.ok(!t(row("sq_drop_pike", "pilot")) && !t(row("sq_drop_tank", "pilot")), "nor beside pike or tank");
    // a ship is a ship whatever it brings: the last fight of mission_fireworks waited for sq_skiff_tank_dropper_1 (28 December 2026)
    for (const [name, kind] of [["sq_pike_a", "skiff"], ["sq_dropship_tank", "dropship"], ["sq_skiff_tank", "pilot"], ["sq_skiff_tank_dropper_1", "pilot"], ["sq_array_hive_ship", "pilot"], ["sq_warsat_cutter", "cutter"], ["sq_arena_dropship", "harvester"]]) assert.ok(t(row(name, kind)), name);
    assert.ok(!t(row("sq_shipyard", "pilot")) && !t(row("sq_ship_left", "dreg")), "a fight at a ship is not a ship");
    for (const name of ["sq_cloud_gulch_cyclops", "sq_cloud_minions", "sq_final_anchor_cloud01", "sq_cloud_boss"]) assert.ok(t(row(name, "cloud")), `${name}: a cloud, whatever it brings`);
    assert.ok(!t(row("sq_cloud_minions", "cloud", "dreg")), "an enemy in it is waited on");
    assert.ok(!t(row("sq_boss", "skiff")), "a boss is not a transport");
    assert.ok(t(row("sq_boss_skiff01", "skiff", "pilot")), "except a boss skiff, shown cycling in the capture");
    assert.ok(t(row("sq_boss_dropship_1", "pilot")), "and a boss's dropship");
    assert.ok(t(row("sq_drop_strength_cutter", "pilot")) && t(row("sq_hawk_1", "pilot")), "a vehicle by its name");
    assert.ok(!t(row("sq_empty")), "no archetype is not a transport");
  });
  it("a squad with no member archetype is not tracked", () => {
    assert.ok(!hasMembers(row("encounter_d_spawn_owner_squad")));
    assert.ok(hasMembers(row("sq_a", "dreg")));
  });
  it("a boss is one archetype named for it, and not the things that come with it", () => {
    const b = bossTest();
    assert.ok(b(row("sq_boss", "ogre")));
    assert.ok(b(row("sq_miniboss", "ogre")));
    assert.ok(b(row("boss_squad", "ogre")));
    assert.ok(!b(row("sq_boss_add_wave1", "ogre")));
    assert.ok(!b(row("sq_fallen_trash_boss02", "ogre")));
    assert.ok(!b(row("sq_cloud_boss", "ogre")));
    assert.ok(!b(row("sq_boss", "ogre", "dreg")), "two archetypes is a group");
  });
  it("the last kill wait of a world is found from its phases and encounter, never from a trigger", () => {
    const enc = new Map([["bundle_a", { arrays: new Map(), body: "def kill_cleared():\n    return kill_done\n\nscript sc_kill():\n    place_squads([sq_1], [])\n    sleep_until(squads_dead([sq_1], []))\n    place_squads([sq_2], [])\n    sleep_until(squads_dead([sq_2], []))\n    place_squads([sq_3], [])\n    sleep_until(squads_dead([sq_3], []))\n    kill_done = true\n" }]]);
    const finals = finalSquads([{ body: "x.announce()" }, { body: "bundle_a.begin()\nsleep_until(bundle_a.kill_cleared())" }, { body: "sleep(3)\nset_activity_complete()" }], enc);
    assert.deepEqual([...finals.get("bundle_a")].sort(), ["sq_2", "sq_3"], "the last two kill waits of the thread that sets the flag");
    // a world that ends on a trigger, a cinematic or an interaction closes on the last kill wait before it
    const back = finalSquads([{ body: "sleep_until(bundle_a.kill_cleared())\nsleep_until(pt_exfil.is_triggered())" }, { body: "sleep_until(cine.finished())\nsleep_until(console.used())" }], enc);
    assert.deepEqual([...back.get("bundle_a")].sort(), ["sq_2", "sq_3"], "the last kill wait, whatever ends the later phases");
    assert.equal(finalSquads([{ body: "sleep_until(pt_exfil.is_triggered())" }], enc).size, 0, "no kill wait at all: nothing is final");
    assert.equal(slotMode({ ref: "sq_2", row: row("sq_2", "dreg") }, new Set(["sq_2"])).mode, "never");
    assert.equal(slotMode({ ref: "sq_9", row: row("sq_9", "dreg") }, new Set(["sq_2"])).mode, "plain");
  });
});

describe("the shared wait on a squad (synthetic)", { skip }, () => {
  it("carries a squad the client never reported on 60 s after its own placement, once the game has reported a squad, never earlier, once", async () => {
    const t = await start(`sq_a.place()\ncarry_mark(sq_a)\nsleep_until(squads_dead([sq_a], []))\nprint("${done}")\nsleep(200)\nsleep_until(squads_dead([sq_a], []))`);
    t.advance(2);
    t.report("sq_b", 1); // the game's reports flow (some other squad)
    t.advance(48);
    assert.equal(t.lines(carried("sq_a")).length, 0);
    assert.equal(released(t), 0, "not at 50 s");
    t.advance(15);
    assert.equal(t.lines(carried("sq_a")).length, 1);
    assert.equal(released(t), 1);
    assert.ok(t.lines(carried("sq_a"))[0].t >= 60, `${t.lines(carried("sq_a"))[0].t}`);
    t.advance(300);
    assert.equal(t.lines(carried("sq_a")).length, 1, "the line is written once");
    assert.equal(t.lines(/waiting for sq_a to be reported alive/).length, 1, "the wait logs its start once");
    assert.equal(t.lines(/sq_a has not been reported alive yet/).length, 0, "a squad that is not a boss writes no held line");
  });

  it("carries nothing until the client has reported some squad alive, and says so every 60 s; then the carry-on is not late", async () => {
    const t = await start(`sq_a.place()\ncarry_mark(sq_a)\nsleep_until(squads_dead([sq_a], []))\nprint("${done}")`);
    t.advance(400);
    assert.equal(released(t), 0, "a silent client completes nothing by time alone");
    assert.equal(t.lines(/never reported/).length, 0);
    assert.ok(t.lines(/no squad report from the game yet in this world: waits hold/).length >= 5, "a line every 60 s");
    t.report("sq_b", 1);
    t.advance(3);
    assert.equal(released(t), 1, "the squad has been placed for far more than 60 s: carried at the first step");
    assert.equal(t.lines(carried("sq_a")).length, 1);
  });

  it("carries a squad reported only at 0 the same way", async () => {
    const t = await start(`sq_a.place()\nsleep_until(squads_dead([sq_a], []))\nprint("${done}")`);
    t.advance(2);
    t.report("sq_b", 1);
    t.advance(3);
    t.report("sq_a", 0);
    t.advance(40);
    assert.equal(released(t), 0, "a first 0 is neither a spawn nor a kill");
    t.advance(30);
    assert.equal(t.lines(carried("sq_a")).length, 1);
    assert.equal(released(t), 1);
  });

  it("never carries on a squad that is not placed, and no clock completes its wait", async () => {
    const t = await start(`sleep_until(squads_dead([sq_idle], []))\nprint("${done}")`);
    t.report("sq_b", 1);
    t.advance(400);
    assert.equal(released(t), 0);
    assert.equal(t.lines(/never reported sq_idle/).length, 0);
  });

  it("holds a squad reported alive for as long as it stands (no cap), then releases 3 s after its count reads 0", async () => {
    const t = await start(`sq_a.place()\ncarry_mark(sq_a)\nsleep_until(squads_dead([sq_a], []))\nprint("${done}")`);
    t.advance(3);
    t.report("sq_a", 2);
    t.advance(400);
    assert.equal(released(t), 0, "400 s of standing does not release it");
    assert.equal(t.lines(/never reported sq_a/).length, 0);
    assert.ok(t.lines(/sq_a was reported alive and has not fallen yet/).length >= 6, "a line every 60 s");
    t.report("sq_a", 0);
    t.advance(2);
    assert.equal(released(t), 0, "2 s at 0 is not enough");
    t.advance(2.5); // the clock looks once a second: released within the 3 s and the next step
    assert.equal(released(t), 1);
    assert.equal(t.lines(/sq_a fell \(reported alive, its count held at 0 for 3 s\)/).length, 1);
  });

  it("a single 0 reading of a real client does not release before 3 s, however soon after its 1", async () => {
    const t = await start(`sq_a.place()\nsleep_until(squads_dead([sq_a], []))\nprint("${done}")`);
    t.advance(1);
    t.report("sq_a", 1);
    t.report("sq_a", 0);
    t.advance(2);
    assert.equal(released(t), 0, "1 then 0 in one tick");
    t.advance(2.5); // the clock looks once a second: released within the 3 s and the next step
    assert.equal(released(t), 1);
  });

  it("a reading above 0 starts the 3 s again: 3 s after a 0 it is not released when the count has risen since", async () => {
    const t = await start(`sq_a.place()\ncarry_mark(sq_a)\nsleep_until(squads_dead([sq_a], []))\nprint("${done}")`);
    t.report("sq_a", 2);
    t.advance(5);
    t.report("sq_a", 0);
    t.advance(2);
    t.report("sq_a", 2);
    t.advance(10);
    assert.equal(released(t), 0, "the squad stands again: 12 s after the 0 it has not fallen");
    assert.equal(t.lines(/sq_a fell/).length, 0);
  });

  it("starts the 60 s again when the squad is placed again (a hard wipe and a new placement)", async () => {
    const t = await start(`sq_a.place()\ncarry_mark(sq_a)\nsleep(40)\ncarry_mark(sq_a)\nsq_a.place()\nsleep_until(squads_dead([sq_a], []))\nprint("${done}")`);
    t.report("sq_b", 1);
    t.advance(70);
    assert.equal(released(t), 0, "60 s after the first placement is not 60 s after the second");
    t.advance(35);
    assert.equal(released(t), 1);
    assert.ok(t.lines(carried("sq_a"))[0].t >= 100, `carried ${t.lines(carried("sq_a"))[0].t} s in, 60 s after the second placement`);
  });

  it("never carries on a boss: it says what it waits for every 60 s, and no clock completes it", async () => {
    const t = await start(`sq_boss.place()\ncarry_mark(sq_boss)\nsleep_until(squads_dead([sq_boss], []))\nprint("${done}")`);
    t.report("sq_b", 1);
    t.advance(400);
    assert.equal(released(t), 0);
    assert.equal(t.lines(/never reported sq_boss/).length, 0);
    assert.ok(t.lines(/sq_boss has not been reported alive yet \(never carried on: a boss/).length >= 5);
    assert.equal(t.lines(/waiting for sq_boss.*never carried on: a boss/).length, 1, "the start of the wait is logged");
    t.report("sq_boss", 1);
    t.advance(10);
    assert.equal(released(t), 0, "reported alive, standing");
    t.report("sq_boss", 0);
    t.advance(5);
    assert.equal(released(t), 1);
  });

  it("says a transport is not waited on once per run, not once per placement", async () => {
    const t = await start(`sq_ship.place()\ncarry_mark(sq_ship)\nsleep_until(squads_dead([sq_ship], []))\nsleep(5)\ncarry_mark(sq_ship)\nsq_ship.place()\nsleep_until(squads_dead([sq_ship], []))\nprint("${done}")`);
    t.advance(30);
    assert.equal(released(t), 1);
    assert.equal(t.lines(/sq_ship not waited on \(transport\)/).length, 1);
  });

  it("does not wait on a transport squad: it is placed, the wait ends at once and says so once", async () => {
    const t = await start(`sq_ship.place()\ncarry_mark(sq_ship)\nsleep_until(squads_dead([sq_ship], []))\nprint("${done}")\nsleep_until(squads_dead([sq_ship], []))`);
    t.advance(3);
    assert.equal(released(t), 1);
    assert.equal(t.lines(/sq_ship not waited on \(transport\)/).length, 1);
    t.advance(100);
    assert.equal(t.lines(/sq_ship not waited on \(transport\)/).length, 1, "once");
  });
});

describe("the wait with the lab assist's squad kind on", { skip }, () => {
  const assist = { kinds: new Set(["squad"]), seconds: 20 };
  it("releases a squad the client never reported, as before the rule", async () => {
    const t = await start(`sq_a.place()\ncarry_mark(sq_a)\nsleep_until(squads_dead([sq_a], []))\nprint("${done}")`, assist);
    t.advance(15);
    assert.equal(released(t), 0, "the assist waits its own seconds");
    t.advance(15);
    assert.equal(released(t), 1);
    assert.ok(t.lines(/ASSIST \(lab, synthetic\)/).length >= 1);
    assert.equal(t.lines(/never reported/).length, 0, "released by the assist, not by the carry-on");
  });
  it("releases a boss too", async () => {
    const t = await start(`sq_boss.place()\ncarry_mark(sq_boss)\nsleep_until(squads_dead([sq_boss], []))\nprint("${done}")`, assist);
    t.advance(35);
    assert.equal(released(t), 1);
    assert.ok(t.lines(/ASSIST \(lab, synthetic\)/).length >= 1);
  });
  it("releases a squad and a boss that were reported, fell and are placed and waited on again (the reports start over with the placement)", async () => {
    const t = await start(`sq_a.place()\ncarry_mark(sq_a)\nsleep_until(squads_dead([sq_a], []))\nprint("a first wait ended")\ncarry_mark(sq_a)\nsq_a.place()\nsleep_until(squads_dead([sq_a], []))\nprint("${done}")`, assist);
    t.advance(1);
    t.report("sq_a", 2);
    t.advance(2);
    t.report("sq_a", 0);
    t.advance(5);
    assert.equal(t.lines(/a first wait ended$/).length, 1, "the first wait ended on the client's reports");
    t.advance(30);
    assert.equal(released(t), 1, "the second wait is released by the assist");
  });
  it("releases a boss that was reported, fell and is placed and waited on again (the reports start over with the placement)", async () => {
    const t = await start(`sq_boss.place()\ncarry_mark(sq_boss)\nsleep_until(squads_dead([sq_boss], []))\nprint("a first wait ended")\ncarry_mark(sq_boss)\nsq_boss.place()\nsleep_until(squads_dead([sq_boss], []))\nprint("${done}")`, assist);
    t.advance(1);
    t.report("sq_boss", 2);
    t.advance(2);
    t.report("sq_boss", 0);
    t.advance(5);
    assert.equal(t.lines(/a first wait ended$/).length, 1, "the first wait ended on the client's reports");
    t.advance(30);
    assert.equal(released(t), 1, "the second wait is released by the assist");
  });
  it("leaves a real client's single 0 its 3 s", async () => {
    const t = await start(`sq_a.place()\ncarry_mark(sq_a)\nsleep_until(squads_dead([sq_a], []))\nprint("${done}")`, assist);
    t.advance(1);
    t.report("sq_a", 2);
    t.advance(2);
    t.report("sq_a", 0);
    t.advance(2);
    assert.equal(released(t), 0, "2 s at 0, the assist not yet acting");
    t.advance(2.5); // the clock looks once a second: released within the 3 s and the next step
    assert.equal(released(t), 1);
    assert.equal(t.lines(/ASSIST/).length, 0);
  });
});

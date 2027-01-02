// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Arming player triggers in generated scripts: the generators' shared pass puts the arm (reset()) before the first
// wait on a trigger, the host writes the trigger row armed, and only the client's trigger report releases the wait.
// Synthetic scripts; skips when no built BullShcript checkout is found.

import assert from "node:assert/strict";
import { describe, it } from "node:test";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet } from "../src/scripts.mjs";
import { ActivitySession } from "../src/session.mjs";
import { armChains, armTriggerWaits } from "../tools/strike-gen/arm.mjs";
import { objectiveClass } from "../tools/strike-gen/lib.mjs";
import { SYNTHETIC_FILES } from "./synthetic.mjs";

const skip = findBullshcript() ? false : "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)";

describe("armChains", () => {
  const wait = (n) => [`    ${n}.reset()`, `    sleep_until(${n}.is_triggered())`];
  it("arms every spot of a thread in front of the first wait, not those of another thread, and only once", () => {
    const text = ["script a():", ...wait("pt_a"), "    fight()", ...wait("pt_b"), "script b():", ...wait("pt_c"), ""].join("\n");
    const armed = ["script a():", "    pt_a.reset()", "    pt_b.reset()", "    sleep_until(pt_a.is_triggered())", "    fight()",
      "    sleep_until(pt_b.is_triggered())", "script b():", ...wait("pt_c"), ""].join("\n");
    assert.equal(armChains(text), armed);
    assert.equal(armChains(armed), armed);
  });
});

describe("armTriggerWaits", () => {
  it("arms before the first wait on a declared trigger, once, and only there", () => {
    const text = [
      "player_trigger pt_a",
      "player_trigger pt_b bind(tv_b)",
      "player_trigger pt_c",
      "def polled():",
      "    return pt_c.is_triggered()",
      "script main():",
      "    sleep_until(pt_a.is_triggered())",
      "    sleep_until_timeout(pt_a.is_triggered() or pt_b.is_triggered(), 60)",
      "    sleep_until(other.is_triggered())",
      "",
    ].join("\n");
    assert.equal(
      armTriggerWaits(text),
      [
        "player_trigger pt_a",
        "player_trigger pt_b bind(tv_b)",
        "player_trigger pt_c",
        "def polled():",
        "    return pt_c.is_triggered()",
        "script main():",
        "    pt_a.reset()",
        "    sleep_until(pt_a.is_triggered())",
        "    pt_b.reset()",
        "    sleep_until_timeout(pt_a.is_triggered() or pt_b.is_triggered(), 60)",
        "    sleep_until(other.is_triggered())",
        "",
      ].join("\n")
    );
  });

  it("leaves a script that arms the trigger itself, and one with no trigger, alone", () => {
    const own = "player_trigger pt_a\nscript main():\n    pt_a.reset()\n    sleep_until(pt_a.is_triggered())\n";
    assert.equal(armTriggerWaits(own), own);
    const none = "script main():\n    sleep_until(x.is_triggered())\n";
    assert.equal(armTriggerWaits(none), none);
  });

  it("the shared objective class arms its trigger before it waits for its line", () => {
    for (const vol of [false, true]) {
      const { text } = objectiveClass("w", { comp: true, inc: true, trig: true, vol });
      assert.match(text, /def announce\(\):\n    _player_trigger\.reset\(\)\n    _incoming_sequence\.start\(\)/);
    }
    assert.doesNotMatch(objectiveClass("w", { comp: true, inc: true, trig: false, vol: false }).text, /reset\(\)/);
  });
});

const GATE = `player_trigger pt_gate

script init():
    pass

script complete():
    pass

script main():
    sleep_until(pt_gate.is_triggered())
    set_activity_complete()
`;

async function gateSession(esp, options = {}) {
  const files = SYNTHETIC_FILES.filter((f) => f.path.includes("story_common") || f.path.includes("test_cine/test_cine.es")).map((f) =>
    f.path.endsWith("test_cine.es") ? { ...f, text: f.text.replace(/test_cine_mission2 test_phase_b\n/, "").replace(/@phase\("test_phase_b".*\n/, "") } : f
  );
  files.push({ path: "es/testland/test_cine/test_cine_mission1.esp", text: esp });
  const bs = await loadBullshcript();
  return ActivitySession.create({ ...options, activity: "test_cine", bs, emit: () => undefined, incidents: new IncidentTable(), scripts: new ScriptSet(bs.api, files) });
}

const tickAll = (s, n) => {
  const all = [];
  for (let i = 0; i < n; i++) all.push(...s.handle({ now: s.ticks + 1, type: "tick" }));
  return all;
};
const rowsOf = (msgs, kind) => msgs.filter((m) => m.type === "rows").flatMap((m) => m.changes).filter((c) => c.kind === kind);

describe("a trigger wait on synthetic scripts", { skip }, () => {
  it("holds unarmed, writes the arm row once armed, and the client's report releases it", async () => {
    // unarmed: the wait holds and no trigger row is ever written, so the client has nothing to fire
    let s = await gateSession(GATE);
    s.handle({ type: "start" });
    s.handle({ key: "7", type: "player_spawned" });
    let out = tickAll(s, 60);
    assert.equal(rowsOf(out, "playerTrigger").length, 0);
    assert.equal(out.some((m) => m.type === "activity_complete"), false);

    // armed by the shared pass: the row is written armed, the wait still holds, then the report advances it
    s = await gateSession(armTriggerWaits(GATE));
    s.handle({ type: "start" });
    s.handle({ key: "7", type: "player_spawned" });
    out = tickAll(s, 60);
    const armed = rowsOf(out, "playerTrigger");
    assert.ok(armed.length > 0, "the arm row is written");
    assert.equal(armed.at(-1).state.enabled, true);
    assert.equal(out.some((m) => m.type === "activity_complete"), false, "holds until the client reports");
    const c = armed.at(-1);
    s.handle({ bundle: c.item.bundle, type: "trigger", type_index: c.item.typeIndex });
    out = tickAll(s, 60);
    assert.ok(out.some((m) => m.type === "activity_complete"), "advances after the trigger report");
  });

  it("a trigger crossed long before its first arm counts only with D1_SCRIPTS_EARLY_TRIGGERS, and not across a wipe", async () => {
    // Armed 40 s in; the player crosses it at the start. The session ticks 30 times a second.
    const late = GATE.replace("    sleep_until(pt", "    sleep(40)\n    pt_gate.reset()\n    sleep_until(pt");
    const probe = await gateSession(armTriggerWaits(GATE));
    probe.handle({ type: "start" });
    probe.handle({ key: "7", type: "player_spawned" });
    const { item } = rowsOf(tickAll(probe, 60), "playerTrigger").at(-1);
    const run = async (options, wipe) => {
      const s = await gateSession(late, options);
      s.handle({ type: "start" });
      s.handle({ key: "7", type: "player_spawned" });
      tickAll(s, 10);
      s.handle({ bundle: item.bundle, type: "trigger", type_index: item.typeIndex });
      if (wipe) s.handle({ type: "hard_wipe" });
      const out = tickAll(s, 30 * 60);
      assert.ok(rowsOf(out, "playerTrigger").length > 0, "the trigger was armed");
      return out.some((m) => m.type === "activity_complete");
    };
    assert.equal(await run({}, false), false, "off: the early report is forgotten");
    assert.equal(await run({ earlyTriggers: true }, false), true, "on: it counts");
    assert.equal(await run({ earlyTriggers: true }, true), false, "a report from before a wipe does not");
  });
});

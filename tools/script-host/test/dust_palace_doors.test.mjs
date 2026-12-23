// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Dust Palace's door consoles, both versions, replayed on the content export (D1_BUNDLES_DIR; skips without it) with no
// lab assist, on the script clock: phase 0 ends without the first door's volume, each console is offered and its use
// leads to its fight and its door, no console blocks the strike, and no fight or walk is cut short.
// Offline: nothing here says a prompt shows or the strike works in game.
import assert from "node:assert/strict";
import { readdirSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");

async function start(world, phaseIndex = 0, assist) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world));
  const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles);
  const s = await ActivitySession.create({ activity: world, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex, scripts, assist });
  const sent = [];
  const take = (out) => sent.push(...out);
  take(s.handle({ type: "start" }));
  take(s.handle({ key: "0", type: "player_spawned" }));
  const advance = (seconds) => { for (let i = 0; i < seconds * s.tickHz; i++) take(s.handle({ now: s.ticks + 1, type: "tick" })); };
  advance(1);
  // the console and its object are in the encounter's bundle; the phase bundle has an objective of the same name
  const rows = bundles.bundles.flatMap((b) => b.rows.map((r) => ({ ...r, bundle: b.bundle })));
  const row = (name, typeId) => {
    const r = rows.find((x) => x.name === name && (typeId === undefined || x.typeId === typeId));
    assert.ok(r, `row ${name}`);
    return r;
  };
  const changes = (name, typeId) => sent.filter((m) => m.type === "rows").flatMap((m) => m.changes)
    .filter((c) => c.item.bundle === row(name, typeId).bundle && c.item.typeIndex === row(name, typeId).typeIndex);
  const placed = (squad) => changes(squad).some((c) => c.kind === "squad");
  const use = (door) => take(s.handle({ names: [row(`${door}._object`, 4).importIdent], type: "interaction" }));
  const offered = (door) => changes(`${door}._object_filter`).length > 0;
  const phases = () => sent.filter((m) => m.type === "phase").map((m) => m.name);
  return { advance, changes, offered, phases, placed, use };
}

for (const world of ["mars_portal_1", "mars_portal_1_com01"]) {
  it(`${world}: only an unused console and phase 0's two arrival volumes have a limit`, () => {
    const dir = join(SCRIPTS, world, "es", world, world);
    const limits = readdirSync(dir).filter((f) => /^enc_|_mission\d+\.esp$/.test(f)).sort()
      .flatMap((f) => readFileSync(join(dir, f), "utf8").match(/sleep_until_timeout\(.*$/gm) ?? [])
      .map((l) => l.replace(/^sleep_until_timeout\(\w+\.(\w+)\(\), (\d+)\).*/s, "$1 $2"));
    assert.deepEqual(limits, ["is_triggered 30", "is_triggered 30", "door1_used 180", "door2_used 180", "door3_used 180", "door4_used 180"]);
  });

  const file = bundlesPathFor(world);
  describe(`${world}'s door consoles`, { skip: !file && `D1_BUNDLES_DIR is not set to the content export folder holding ${world}.json` }, () => {
    it("leaves phase 0 without the first door's volume and offers the first console before its fight", async () => {
      const alone = await start(world);
      alone.advance(600);
      assert.ok(!alone.phases().some((n) => n.startsWith("phase01")), "nobody at the entrance: phase 0 waits");
      const t = await start(world, 0, { kinds: new Set(["trigger"]), seconds: 2 });
      t.advance(100);
      assert.ok(t.phases().some((n) => n.startsWith("phase01")), "phase 0 is over");
      assert.ok(t.offered("pf_io_door1"), "the console is offered");
      assert.ok(t.changes("pf_io_door1._object", 4).length > 0);
    });

    it("starts the first fight from the console and removes it only when the fight is won", async () => {
      const t = await start(world, 1);
      const won = await start(world, 1, { kinds: new Set(["squad"]), seconds: 2 });
      t.advance(30);
      const squad = world.endsWith("com01") ? "sq_office_intro_faction_fight_cabal" : "sq_office_cabal01";
      assert.ok(t.offered("pf_io_door1"));
      assert.ok(!t.placed(squad), "no fight before the use");
      const before = t.changes("pf_io_door1._object", 4).length;
      t.use("pf_io_door1");
      t.advance(10);
      assert.ok(t.placed(squad), "the fight starts");
      assert.equal(t.changes("pf_io_door1._object", 4).length, before, "the console's object stays during the fight");
      t.advance(600);
      assert.equal(t.changes("pf_io_door1._object", 4).length, before, "no fight ends while its enemies live");
      won.advance(30);
      won.use("pf_io_door1");
      won.advance(120);
      assert.ok(won.changes("pf_io_door1._object", 4).length > before, "the console's object goes");
    });

    // doors 2, 3 and 4, each from its own phase: the lab assist answers the volumes and squads, never a console
    for (const [door, phase, next] of [["pf_io_door2", 3, "phase04"], ["pf_io_door3", 4, "phase05"], ["pf_io_door4", 6, "phase07"]]) {
      it(`offers ${door}, and its use takes the console away and the strike goes on`, async () => {
        const t = await start(world, phase, { kinds: new Set(["squad", "trigger"]), seconds: 2 });
        for (let i = 0; i < 1200 && !t.offered(door); i++) t.advance(1);
        assert.ok(t.offered(door), "the console is offered");
        const before = t.changes(`${door}._object`, 4).length;
        const dummy = door === "pf_io_door3" ? t.changes("o_dummy_door3").length : 0;
        t.use(door);
        t.advance(60); // well inside the 180 s limit
        assert.ok(t.changes(`${door}._object`, 4).length > before, "the console's object goes");
        if (door === "pf_io_door3") assert.ok(t.changes("o_dummy_door3").length > dummy, "and o_dummy_door3");
        assert.ok(t.phases().some((n) => n.startsWith(next)), `${next} starts`);
      });
    }

    it("goes on 180 s after a console nobody uses", async () => {
      const t = await start(world, 1);
      const squad = world.endsWith("com01") ? "sq_office_intro_faction_fight_cabal" : "sq_office_cabal01";
      t.advance(170);
      assert.ok(!t.placed(squad), "not just before");
      t.advance(30);
      assert.ok(t.placed(squad), "just after");
    });
  });
}

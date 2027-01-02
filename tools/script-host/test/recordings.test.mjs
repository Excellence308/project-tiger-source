// SPDX-FileCopyrightText: Copyright 2027 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Recordings (src/recorder.mjs) and their replay (tools/recordings.mjs). The first tests need no game data. The last plays every
// recording kept in D1_RECORDINGS_DIR (private, `recordings.mjs keep`), and skips without it.

import assert from "node:assert/strict";
import { mkdtempSync, readdirSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { after, describe, it } from "node:test";
import { inputs, knobsOf, readRecording, Recorder } from "../src/recorder.mjs";
import { eventsOf, missionsOf, parseHostLog } from "../src/recording_from_log.mjs";
import { replayAll, verdict } from "../tools/recordings.mjs";

const dir = mkdtempSync(join(tmpdir(), "d1-recordings-"));
after(() => rmSync(dir, { recursive: true, force: true }));
const one = () => join(dir, readdirSync(dir).find((f) => f.endsWith(".jsonl")));

describe("recordings", () => {
  it("give back what the scripts were told, without saying who played or where", () => {
    const record = new Recorder(dir, { env: { D1_AH_SCRIPTS_MEMBER_STATES: "1", D1_SCRIPTS_DIR: "/srv/someone/scripts", D1_KEY: "secret" }, now: () => 90_000_000 });
    const key = "02000a4e00030000";
    const told = [
      { type: "hello", activity: "some_world", seed: 7, bundles_path: "/srv/someone/x.json" },
      { type: "players", players: [{ key, slot: 0, ready: true }] },
      { type: "start" },
      ...[1, 2, 3, 7, 8].map((now) => ({ type: "tick", now })),
      { type: "player_died", key },
      { type: "tick", now: 9 },
    ];
    for (const msg of told) record.input(msg);
    record.output({ type: "error", text: "tick: no such row\n at file:///srv/someone/scripts/a.es:3" });
    record.flush(true);
    const text = readFileSync(one(), "utf8");
    assert.doesNotMatch(text, /someone|secret|02000a4e/);
    const { head, lines } = readRecording(one());
    assert.deepEqual(head, { rec: 1, at: 90_000, env: { D1_AH_SCRIPTS_MEMBER_STATES: "1" } });
    assert.deepEqual([...inputs(lines)], [
      { type: "hello", activity: "some_world", seed: 7 },
      { type: "players", players: [{ key: "p1", slot: 0, ready: true }] },
      { type: "start" },
      ...told.slice(3, 8),
      { type: "player_died", key: "p1" },
      { type: "tick", now: 9 },
    ]);
  });

  it("never stop a mission", () => {
    const said = [];
    const record = new Recorder("/dev/null/no", { env: {}, say: (t) => said.push(t) });
    record.input({ type: "hello", activity: "w" });
    record.input({ type: "start" });
    record.flush(true);
    assert.equal(said.length, 1);
  });

  it("keep only knobs, never folders", () => {
    assert.deepEqual(knobsOf({ D1_SCRIPTS_MOD: "", D1_SCRIPTS_STATE: "C:\\x", D1_SCRIPTS_KNOWN_ORDERS: "1", PATH: "a" }), { D1_SCRIPTS_KNOWN_ORDERS: "1" });
  });

  it("are rebuilt from a server log, of the mission's own players only", () => {
    const at = (s, conn, from, text) => `2027-01-02T10:00:${String(s).padStart(2, "0")}.000000Z  INFO conn{s=${conn} p=?}: d1_activity_host::${from}: ⭐ ${text}`;
    const log = parseHostLog([
      at(0, 1, "state", "shared instance 0xa: slot 0, physics host Some(0), peers []"),
      at(0, 1, "state", "connection 1 is account 0xd1"),
      at(0, 2, "state", "connection 2 is account 0xd1"),
      at(0, 3, "state", "connection 3 is account 0xd2"),
      at(0, 1, "script_bridge", "script bridge: activity 5 is some_world (1 rows); starting its sidecar"),
      at(1, 1, "script_bridge", "script bridge: some_world: random seed 42"),
      at(2, 1, "script_bridge", "script bridge: some_world scripts start (+1 s after the full list)"),
      at(3, 2, "sense", "squad 0x000000ff/0x1/4 live members 0 -> 2"),
      at(3, 3, "sense", "squad 0x000000ff/0x1/4 live members 0 -> 9"),
      at(4, 1, "script_bridge", 'script bridge: some_world mission phase 0 "a_phase" (region None)'),
      at(5, 1, "listener", "AH connection from there closed by the client"),
      at(6, 2, "sense", "squad 0x000000ff/0x1/4 live members 2 -> 0"),
    ].join("\n"));
    const [run] = missionsOf(log);
    const events = eventsOf(log, run, { bundles: new Set([255]) });
    assert.equal(events.seed, 42);
    assert.deepEqual([...events], [
      { t: 1, squad: { bundle: 255, type_index: 4 }, live: 2 },
      { t: 2, said: { type: "phase", index: 0, name: "a_phase" } },
    ]);
  });
});

describe("the verdict", () => {
  const course = (...steps) => ({ steps: steps.map(([name, from, to]) => ({ name, from, to, wipes: 0 })), errors: [], end: null });
  const was = course(["a", 0, 50], ["b", 50, 900]);
  const say = (now, recorded, w = was) => verdict({ was: w, now, atEnd: { steps: recorded, end: null } });
  it("says whether a run that stood still goes on", () => {
    assert.equal(say(course(["a", 0, 50], ["b", 50, 99], ["c", 99, 900]), 3).now, "goes on");
    assert.equal(say(course(["a", 0, 50], ["b", 50, 900], ["c", 900, 999]), 2).now, "goes on with a simulated player");
    assert.deepEqual(say(was, 2), { then: "stood", step: "b", seconds_there: 850, now: "stands", at: "b" });
  });
  it("says whether a run that went on stands still", () => {
    const left = course(["a", 0, 50], ["b", 50, 60]);
    assert.equal(say(left, 2, left).now, "goes on");
    assert.deepEqual(say(course(["a", 0, 900]), 1, left), { then: "went on", step: "b", seconds_there: 10, now: "stands", at: "a" });
  });
});

const KEPT = process.env.D1_RECORDINGS_DIR;
describe("kept recordings", { skip: KEPT && process.env.D1_BUNDLES_DIR ? false : "D1_RECORDINGS_DIR and D1_BUNDLES_DIR are not set" }, () => {
  it("all go on", async () => {
    const results = await replayAll(KEPT);
    assert.ok(Object.keys(results).length > 0, "no recordings there");
    const bad = Object.entries(results).filter(([, r]) => r.now === "stands" || r.now === "failed").map(([f, r]) => `${f}: ${r.now} ${r.at ?? r.error}`);
    assert.deepEqual(bad, []);
  });
});

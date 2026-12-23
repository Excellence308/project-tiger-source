// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { join } from "node:path";
import { pathToFileURL } from "node:url";
import { it } from "node:test";
import { stopKilledThreads } from "../src/session.mjs";

const dir = process.env.D1_BULLSHCRIPT_DIR;
const scheduler = dir && join(dir, "dist/hks/scheduler/scheduler.js");

// A list of made-up threads in BullShcript's own scheduler: two wake in the same tick and the first kills the second.
it("runs no thread that was killed earlier in the same tick", { skip: scheduler && existsSync(scheduler) ? false : "needs D1_BULLSHCRIPT_DIR" }, async () => {
  const { LuaScheduler, gateUntilTime } = await import(pathToFileURL(scheduler).href);
  const run = (fix) => {
    const s = new LuaScheduler({ createThread: (fn) => ({ resume: () => { fn(); return { status: "yielded" }; } }) });
    if (fix) stopKilledThreads(s);
    const ran = [];
    let second;
    s.spawn("first", () => { ran.push("first"); s.remove(second); s.suspend(gateUntilTime(9)); });
    second = s.spawn("second", () => { ran.push("second"); s.suspend(gateUntilTime(9)); });
    s.threads.forEach((t) => { t.gate = gateUntilTime(1); });
    s.tick({ tick: 1, time: 1 });
    s.tick({ tick: 2, time: 2 });
    return { ran, left: s.threads.length };
  };
  assert.deepEqual(run(false), { ran: ["first", "second"], left: 1 }, "BullShcript alone (if this fails, it no longer needs the fix)");
  assert.deepEqual(run(true), { ran: ["first"], left: 1 });
});

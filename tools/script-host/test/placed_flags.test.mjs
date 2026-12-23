// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
// A generated encounter that keeps a placed_<squad> flag has a wait on that squad. If nothing ever sets the flag, the squad never appears
// and the wait passes it by without a word. The same goes for a squad placed through one named member and never marked: its wait has no limit.
import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync, readdirSync } from "node:fs";

const ROOT = new URL("../../../ps4/scripts/56578/", import.meta.url);
const files = readdirSync(ROOT, { recursive: true }).map(String).filter((f) => f.endsWith(".es")).map((f) => f.replaceAll("\\", "/"));

test("every squad with a placed flag is placed, and one placed by a member is marked", () => {
  const never = [], unmarked = [];
  for (const f of files) {
    const t = readFileSync(new URL(f, ROOT), "utf8");
    for (const [, sq] of t.matchAll(/^bool placed_(\w+) = false/gm)) if (!t.includes(`placed_${sq} = true`)) never.push(`${f}: ${sq}`);
    for (const [, sq] of t.matchAll(/^\s+(\w+?)__\w+\.place\(\)/gm)) if (t.includes(`if sq == ${sq}:`) && !t.includes(`carry_mark(${sq})`)) unmarked.push(`${f}: ${sq}`);
  }
  assert.ok(files.length > 100, "the generated scripts are there");
  assert.deepEqual({ never, unmarked }, { never: [], unmarked: [] });
});

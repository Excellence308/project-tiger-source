// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Echo's entrance: the content gives squad `_sq_echo`'s table of sequences (class 0x808013f3)
// the key 0xD6EA3EF0 turing_taken_ultra_knight_spawn, the only entrance in it; that the row
// `boss_performance` is for it is inferred from the names (the bundle's one performance row, and
// the wall's boss is the Echo). "complete" ends the scene, without which it never lets go of
// him (#2519). Offline: the generated script's text.

import assert from "node:assert/strict";
import { fileURLToPath } from "node:url";
import { join } from "node:path";
import { readFileSync } from "node:fs";
import test from "node:test";

const SCRIPT = fileURLToPath(new URL("../../../ps4/scripts/56578/mission_omen/es/mission_omen/mission_omen/bundle_14d44d70.es", import.meta.url));

test("the Wall starts the Echo's entrance performance as he is placed", () => {
  const text = readFileSync(SCRIPT, "utf8").replaceAll("\r\n", "\n");
  assert.match(text, /^performance boss_performance$/m, "the performance row is not declared");
  const placed = text.indexOf("    place_squads([_sq_echo], [])");
  assert.notEqual(placed, -1, "the Echo is never placed");
  const start = text.indexOf('    boss_performance.start_performance("0xD6EA3EF0", "complete")');
  assert.notEqual(start, -1, "the entrance performance is never started");
  assert.ok(start > placed, "the entrance starts before the Echo is placed");
});

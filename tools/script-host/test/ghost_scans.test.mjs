// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

import assert from "node:assert/strict";
import { it } from "node:test";
import { GhostScans, installGhostScanVerbs } from "../src/ghost_scans.mjs";

it("knows a Ghost's scan by its number: one of before is not one of now", () => {
  const commands = {}, sent = [];
  installGhostScanVerbs({ nativeRegistry: { verb: (name, handler) => (commands[name] = (self, ...args) => handler(self, args, name)) } });
  const writer = { note: () => {}, set: (row, change) => sent.push([row.typeIndex, change.kind, change.state.enabled, change.state.epoch]) };
  const bundles = [{ bundle: 9, rows: [{ typeId: 4, typeIndex: 1, name: "gl" }, { typeId: 63, typeIndex: 5, name: "gl" }, { typeId: 63, typeIndex: 6, name: "list[2]" }] }];
  const scans = new GhostScans({ writer }, bundles, (bundle, index) => `${bundle}:${index}`);
  const gl = { path: "gl", types: { GhostLink: 63 }, writer };
  commands.start_scan(gl);
  assert.equal(commands.is_scanned(gl), false, "no row yet");
  commands.bind_scan(gl, "0x9", "gl");
  const say = (done, epoch) => scans.take({ done, epoch }, { bundle: 9, typeIndex: 5 });
  commands.start_scan(gl);
  assert.equal(commands.is_scanned(gl), false);
  say(true, 1);
  assert.equal(commands.is_scanned(gl), true);
  commands.start_scan(gl);
  assert.equal(commands.is_scanned(gl), false, "the last run's");
  say(true, 2);
  assert.equal(commands.is_scanned(gl), true);
  commands.stop_scan(gl);
  assert.deepEqual(sent, [[5, "ghostLink", true, 1], [5, "ghostLink", true, 2], [5, "ghostLink", false, 2]]);
  commands.bind_scan(gl, "0x9", "list", 2);
  assert.equal(gl.row.typeIndex, 6);
});

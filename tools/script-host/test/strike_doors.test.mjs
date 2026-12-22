// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Doors on a strike's way are created before they are written: a position written to a device that was never created
// does not open it. Static (no content export needed). Nothing here says a door opens in game.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const file = (world, name) => readFileSync(resolve(SCRIPTS, world, "es", world, world, name), "utf8");

const DOORS = [
  ["venus_portal_2", "venus_portal_2_mission4.esp", ["o_fallen_door"]],
  ["venus_portal_2_redux", "venus_portal_2_redux_mission4.esp", ["o_fallen_door"]],
  ["strike_reliquary", "enc_crypt_reliquary.es", ["o_crypt_entrance_door"]],
  ["mars_portal_3_com01", "enc_uppergarden_portal3_com01.es", ["o_door_lowergarden", "o_door_hypogeum", "o_door_x1", "o_door_y1"]],
];

describe("strike doors", () => {
  for (const [world, name, doors] of DOORS) {
    it(`${world} creates and opens ${doors.join(", ")}`, () => {
      const text = file(world, name);
      for (const door of doors) {
        const made = text.indexOf(`${door}.create()`);
        assert.ok(made >= 0 && text.indexOf(`${door}.set_device_position(1)`) > made, `${door} is created, then opened`);
      }
    });
  }
});

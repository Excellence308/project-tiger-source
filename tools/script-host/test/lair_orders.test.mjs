// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Devils' Lair (cosmo_portal_1) and Sepiks Perfected (strike_starfish): every squad that fights gets an AI objective and a task of it
// before it is placed (tools/strike-gen/lair_orders.mjs). The first reads the
// committed scripts; the second checks the tasks against the private content export and skips without D1_BUNDLES_DIR, saying so.
// Offline: nothing here says a strike works in game.

import assert from "node:assert/strict";
import { existsSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { lairOrders } from "../tools/strike-gen/lair_orders.mjs";
import { fnv1 } from "../tools/strike-gen/h.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const WORLDS = {
  cosmo_portal_1: ["enc_refinery_portal1", "enc_blast_portal1", "enc_ship_portal1"],
  strike_starfish: ["enc_refinery_starfish", "enc_blast_starfish", "enc_ship_starfish"],
};
const NO_ORDERS = /^sq_(dropship_|(arc|solar|void)_cannon|bossbattle_cannon_support_)/; // transports and cannons
const read = (world, file) => readFileSync(join(SCRIPTS, world, "es", world, world, file), "utf8");

describe("the orders of the Devils' Lair squads", () => {
  for (const [world, bundles] of Object.entries(WORLDS)) {
    it(`${world}: every squad that fights has an objective and a task before it is placed`, () => {
      for (const bundle of bundles) {
        const text = read(world, `${bundle}.es`);
        const squads = [...text.matchAll(/^squad (\w+)$/gm)].map((m) => m[1]);
        assert.ok(squads.length > 0, bundle);
        for (const sq of squads) {
          const order = lairOrders(sq);
          if (NO_ORDERS.test(sq)) { assert.equal(order, null, `${sq} takes no order`); continue; }
          assert.ok(order, `${bundle}: ${sq} has no order`);
          const [objective, task] = order;
          assert.match(text, new RegExp(`^objective ${objective}$`, "m"));
          assert.match(text, new RegExp(`${sq}\\.set_objective\\(${objective}\\)\\n\\s+${sq}\\.set_task\\("${task}"\\)\\n(\\s+carry_mark\\(${sq}\\)\\n)?\\s+${sq}\\.place\\(\\)`), `${bundle}: ${sq}`);
        }
      }
    });
  }

  for (const world of Object.keys(WORLDS)) {
    const file = process.env.D1_BUNDLES_DIR && join(process.env.D1_BUNDLES_DIR, `${world}.json`);
    const skip = file && existsSync(file) ? false : `D1_BUNDLES_DIR is not set to the content export folder holding ${world}.json`;
    it(`${world}: each task is one of its objective's`, { skip }, () => {
      const { bundles } = JSON.parse(readFileSync(file, "utf8"));
      for (const bundle of WORLDS[world]) {
        const rows = bundles.find((b) => b.bundle >>> 0 === fnv1(bundle)).rows;
        const ordered = rows.filter((r) => r.typeId === 1 && lairOrders(r.name));
        assert.ok(ordered.length > 0, bundle);
        for (const { name } of ordered) {
          const [objective, task] = lairOrders(name);
          const tasks = rows.find((r) => r.typeId === 3 && r.name === objective)?.tasks.map((t) => t.name >>> 0);
          assert.ok(tasks?.includes(/^0x/i.test(task) ? Number(task) : fnv1(task)), `${bundle}: ${name} ${objective} ${task}`);
        }
      }
    });
  }
});

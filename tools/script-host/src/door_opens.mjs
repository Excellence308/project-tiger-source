// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Doors on the way that no script orders: they would stay shut. door_opens.tsv says at which step each opens.

import { readFileSync } from "node:fs";

export const DOOR_TYPE = 22;

export const doorRows = () => readFileSync(new URL("./door_opens.tsv", import.meta.url), "utf8")
  .split(/\r?\n/).filter((l) => l && !l.startsWith("#")).map((l) => {
    const [world, bundle, doors, phase, after, within] = l.split("\t");
    return {
      world, phase, bundle: Number.parseInt(bundle, 16),
      doors: doors.split(",").map((d) => ({ typeIndex: Number(d.split(":")[0]), name: d.slice(d.indexOf(":") + 1) })),
      after: after === "-" ? [] : after.split(","),
      within: within === "-" ? 0 : Number(within),
    };
  });

export class DoorOpens {
  constructor(bs, runtime, bundles, types, world, log, rows = doorRows()) {
    this.bs = bs;
    this.runtime = runtime;
    this.log = log;
    this.revisions = new Map();
    this.waiting = [];
    this.rows = rows.filter((r) => r.world === world).map((r) => {
      const content = bundles.find((b) => b.bundle >>> 0 === r.bundle)?.rows ?? [];
      const has = (d) => content.some((c) => c.typeId === DOOR_TYPE && c.typeIndex === d.typeIndex && c.name === d.name);
      const keys = r.after.flatMap((p) => content.filter((c) => c.typeId === types.Object && c.name?.replace(/\[\d+\]/, "[]") === p)
        .map((c) => `${r.bundle}:${types.Object}:${c.typeIndex}`));
      return { ...r, doors: r.doors.filter(has), keys };
    }).filter((r) => r.doors.length);
  }

  phase(name) {
    this.waiting = this.waiting.filter((w) => w.row.phase !== name);
    for (const row of this.rows) if (row.phase === name) this.waiting.push({ row, from: this.runtime.now, seen: new Set() });
  }

  done(key, seen) {
    const handles = [...this.runtime.objects].filter((o) => o.row && `${o.row.bundle >>> 0}:${o.row.typeId}:${o.row.typeIndex}` === key);
    if (this.runtime.context?.objectStates.get(key)?.present) seen.add(key); // not there yet is not destroyed
    if (!seen.has(key)) return false;
    return handles.some((o) => o.objectRow?.interacted || !this.bs.nativeRegistry.lookup("is_alive")(o, [], "is_alive"));
  }

  // After the scripts' tick, so the step's objects are placed; from the step's second tick on, so the host knows the step.
  tick() {
    this.waiting = this.waiting.filter(({ row, from, seen }) => {
      const done = row.keys.filter((k) => this.done(k, seen)).length === row.keys.length;
      if (this.runtime.now === from || (this.runtime.now < from + row.within && !(row.keys.length && done))) return true;
      for (const door of row.doors) {
        const key = `${row.bundle}:${door.typeIndex}`;
        const revision = (this.revisions.get(key) ?? 0) + 1;
        this.revisions.set(key, revision);
        const target = { bundle: row.bundle, typeId: DOOR_TYPE, typeIndex: door.typeIndex };
        this.runtime.writer.set(target, { kind: "device", state: { position: 1, revision } }, `door ${door.name} opens (src/door_opens.tsv)`);
      }
      this.log(`doors: ${row.doors.map((d) => d.name).join(", ")} opened${row.keys.length ? (done ? ", its objects are done" : `, ${row.within} s passed`) : ""}`);
      return false;
    });
  }
}

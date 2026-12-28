// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What a Ghost scans: a ghost link, a row of type 63 (gl_*, *_ghost_link). In every activity, whatever the row settings.
// No script type names such a row, so a member is given it by bundle and name. Declare it as an interactable_incident_listener
// il_*: BullShcript takes any other member with no row of its own name for a mistake.
//
//   <il_*>.bind_scan("0x36F21793", name)   the bundle as text: a script's own numbers are too coarse for it
//   <il_*>.bind_scan("0x14D44D70", list, n)      the n-th of a list
//   <il_*>.start_scan()      it can be scanned, once
//   <il_*>.stop_scan()       it cannot
//   <il_*>.is_scanned()      somebody's Ghost has scanned it since start_scan()

const byWriter = new WeakMap();
const installed = new WeakSet();

export class GhostScans {
  constructor(runtime, bundles, itemKey) {
    this.bundles = bundles;
    this.itemKey = itemKey;
    // Per row the number of its last start_scan(), never set back: a scan of before a wipe is not one of after it.
    this.epochs = new Map();
    this.said = new Map();
    // The members bind_scan() gave their row.
    this.bound = new Set();
    byWriter.set(runtime.writer, this);
  }

  // The host's ghost_scan: what the client says of the row.
  take(msg, row) {
    this.said.set(this.itemKey(row.bundle, row.typeIndex), { done: Boolean(msg.done), epoch: Number(msg.epoch) });
  }
}

export function installGhostScanVerbs(bs) {
  if (installed.has(bs.nativeRegistry)) return;
  installed.add(bs.nativeRegistry);
  const keyOf = (self) => byWriter.get(self.writer).itemKey(self.row.bundle, self.row.typeIndex);
  const isScan = (self) => self.row !== undefined && self.row.typeId === self.types.GhostLink;
  bs.nativeRegistry.verb("bind_scan", (self, args) => {
    const [bundle, name] = [Number(args[0]) >>> 0, args[2] === undefined ? String(args[1]) : `${args[1]}[${Number(args[2])}]`];
    const row = byWriter.get(self.writer).bundles?.find((b) => b.bundle >>> 0 === bundle)?.rows.find((r) => r.typeId === self.types.GhostLink && r.name === name);
    if (row) {
      self.row = { bundle, name, typeId: row.typeId, typeIndex: row.typeIndex };
      byWriter.get(self.writer).bound.add(self.path);
    }
    self.writer.note(`${self.path}:bind_scan(${name}) ${row ? `-> t${row.typeId}#${row.typeIndex}` : "(no such ghost link)"}`);
    return true;
  });
  const scan = (enabled) => (self, _args, method) => {
    if (!isScan(self)) {
      self.writer.note(`${self.path}:${method}() (not a ghost link)`);
      return true;
    }
    const { epochs } = byWriter.get(self.writer), key = keyOf(self);
    if (enabled) epochs.set(key, (epochs.get(key) ?? 0) + 1);
    self.writer.set(self.row, { kind: "ghostLink", state: { enabled, epoch: epochs.get(key) ?? 0 } }, `ghost link ${method}()`);
    return true;
  };
  bs.nativeRegistry.verb("start_scan", scan(true));
  bs.nativeRegistry.verb("stop_scan", scan(false));
  bs.nativeRegistry.verb("is_scanned", (self) => {
    if (!isScan(self)) return false;
    const { said, epochs } = byWriter.get(self.writer), key = keyOf(self);
    return said.get(key)?.done === true && said.get(key).epoch === epochs.get(key);
  });
}

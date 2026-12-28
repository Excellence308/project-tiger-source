// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

import assert from "node:assert/strict";
import { it } from "node:test";
import { namedCommandAtoms } from "../src/command_atoms.mjs";

const point = { bundle: 9, typeId: 56, typeIndex: 74 };
const actor = (atoms) => ({
  item: { bundle: 9, typeId: 2, typeIndex: 6 },
  kind: "actor",
  state: { placed: true, commandScript: { cookie: 1, atoms } },
});

it("sends BullShcript's numbered atoms by the names the host encodes", () => {
  const atoms = [
    { kind: 0, point, index: 0, end: { kind: 0 } },
    { kind: 5, which: 3, value: 3, end: { kind: 0 } },
    { kind: 9, name: 1, argument: 2, slot: -1, index: 0, end: { kind: 0 } },
    { kind: 3, point, index: 4, stop: true, end: { kind: 0 } },
    { kind: 8, point, index: 0, end: { kind: 0 } },
    { kind: 2, seconds: 1.5, end: { kind: 2, seconds: 1.5 } },
    { kind: 7, channel: 11, values: [1, 1, 1, 1], end: { kind: 0 } },
    { kind: 1, name: 12, end: { kind: 0 } },
  ];
  const before = JSON.stringify(atoms);
  const out = namedCommandAtoms(actor(atoms));
  assert.deepEqual(out.state.commandScript.atoms, [
    { atom: "snap_to", path: point, marker: 0, end: { kind: 0 } },
    { atom: "sleep", seconds: 0, end: { kind: 0 } },
    { atom: "sleep", seconds: 0, end: { kind: 0 } },
    { atom: "move_to", path: point, marker: 4, flag: true, end: { kind: 0 } },
    { atom: "face", target: point, marker: 0, end: { kind: 0 } },
    { atom: "sleep", seconds: 1.5, end: { kind: 2, seconds: 1.5 } },
    { atom: "set_channel", channel: 11, values: [1, 1, 1, 1], end: { kind: 0 } },
    { kind: 1, name: 12, end: { kind: 0 } },
  ]);
  assert.equal(out.state.commandScript.cookie, 1, "the cookie stays");
  assert.equal(out.state.commandScript.atoms.length, atoms.length, "the atom count (the client's pc) stays");
  assert.equal(JSON.stringify(atoms), before, "the runtime's own atoms are not changed");
});

it("leaves changes without numbered atoms as they are", () => {
  const byName = actor([{ atom: "sleep", seconds: 1, end: { kind: 0 } }]);
  assert.equal(namedCommandAtoms(byName), byName);
  const sequence = actor([{ kind: 1, name: 12, end: { kind: 0 } }]);
  assert.equal(namedCommandAtoms(sequence), sequence);
  const squad = { item: { bundle: 9, typeId: 1, typeIndex: 5 }, kind: "squad", state: { wave: 1 } };
  assert.equal(namedCommandAtoms(squad), squad);
  const noScript = { ...actor([]), state: { placed: true } };
  assert.equal(namedCommandAtoms(noScript), noScript);
});

it("sends an ability by name only with D1_AH_SCRIPTS_ABILITIES", () => {
  const atoms = [
    { kind: 9, name: 1, argument: 2, slot: -1, index: 0, end: { kind: 0 } },
    { kind: 9, name: 3, argument: 4, slot: -1, index: 5, point, end: { kind: 1 } },
    // spell_casting: aimed at the actor's first target, unless the script names one.
    { kind: 9, name: 0x18c23237, argument: 6, slot: -1, index: 0, end: { kind: 0 } },
    { kind: 9, name: 0x18c23237, argument: 6, slot: 2, index: 0, end: { kind: 0 } },
  ];
  const before = process.env.D1_AH_SCRIPTS_ABILITIES;
  try {
    process.env.D1_AH_SCRIPTS_ABILITIES = "1";
    assert.deepEqual(namedCommandAtoms(actor(atoms)).state.commandScript.atoms, [
      { atom: "ability", name: 1, argument: 2, slot: -1, end: { kind: 0 } },
      { atom: "ability", name: 3, argument: 4, point, marker: 5, slot: -1, end: { kind: 1 } },
      { atom: "ability", name: 0x18c23237, argument: 6, slot: 0, end: { kind: 0 } },
      { atom: "ability", name: 0x18c23237, argument: 6, slot: 2, end: { kind: 0 } },
    ]);
  } finally {
    if (before === undefined) delete process.env.D1_AH_SCRIPTS_ABILITIES;
    else process.env.D1_AH_SCRIPTS_ABILITIES = before;
  }
});

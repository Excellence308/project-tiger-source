// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// An actor's command script as the activity host takes it.
//
// BullShcript's command_script native writes each atom by number with its own field names: {kind: 0, point, index}
// snap_to, {kind: 2, seconds} sleep, {kind: 3, point, index, stop} move_to, {kind: 7, channel, values} the channel
// set, {kind: 8, point, index} face, {kind: 1, name} the scripted sequence, {kind: 5, which, value} set_flag and
// {kind: 9, name, argument, ...} ability. The host's encoder (row_encoders.rs command_atom) takes the orders by name
// ({atom: "snap_to", path, marker}, {atom: "move_to", path, marker, flag}, {atom: "face", target, marker},
// {atom: "sleep", seconds}, {atom: "set_channel", channel, values}) and kind 1 by number; any other atom refuses the
// whole script ("atom kind 0 has no 56578 layout yet"), so a dropship's script was never sent and the skiff stayed
// where it spawned. The numbers are the same orders (the host's ATOM_* constants: 0 snap_to, 2 sleep, 3 move_to,
// 7 set_channel, 8 face), so here they go by name.
//
// set_flag (5) has no 56578 layout in the host yet: it goes as a sleep of 0 s, so the script keeps its atom count and the
// client's reported pc still counts the script's own atoms (session.mjs actorCommands). So does an ability (9), unless
// D1_AH_SCRIPTS_ABILITIES is 1: then it goes as {atom: "ability", name, argument, point, marker, slot}, a spell aimed at the
// actor's first target.
//
// Seen in game: Devil's Lair (56578, emulator bec4647): the Walker's skiff flew in on its
// entry path, dropped the Walker and flew out on its exit path, the client's reports stepping through both scripts.

const abilities = () => process.env.D1_AH_SCRIPTS_ABILITIES === "1";

// fnv1("spell_casting"): the abilities that are cast at somebody (Atheon's teleport_past, the Templar's expulsion).
const SPELL_CASTING = 0x18c23237;
// The ability atom's i8 names whom it is aimed at (56578 0x14FE90): -1 nobody, 0 to 2 the actor's own list of
// targets, 4 the actor itself. A spell aimed at nobody ends at once and is never cast,
// so one the script gives no target is aimed at the actor's first; other abilities (a dropship's flight) stay at -1.
const target = (a) => ((a.slot ?? -1) < 0 && a.name >>> 0 === SPELL_CASTING ? 0 : a.slot ?? -1);

const named = (a) => {
  const end = a.end ?? { kind: 0 };
  switch (a.kind) {
    case 0:
      return { atom: "snap_to", path: a.point, marker: a.index ?? 0, end };
    case 2:
      return { atom: "sleep", seconds: a.seconds ?? 0, end };
    case 3:
      return { atom: "move_to", path: a.point, marker: a.index ?? 0, flag: Boolean(a.stop), end };
    case 7:
      return { atom: "set_channel", channel: a.channel, values: a.values ?? [], end };
    case 8:
      return { atom: "face", target: a.point, marker: a.index ?? 0, end };
    case 9:
      if (!abilities()) return { atom: "sleep", seconds: 0, end: { kind: 0 } };
      return {
        atom: "ability",
        name: a.name,
        argument: a.argument,
        ...(a.point ? { point: a.point, marker: a.index ?? 0 } : {}),
        slot: target(a),
        end,
      };
    case 1:
      return a; // the host takes the scripted sequence by number
    default:
      return { atom: "sleep", seconds: 0, end: { kind: 0 } };
  }
};

// A copy of the change with its command script's atoms by name (the runtime's own atoms are never changed: an atom
// sent under a cookie stays as it was). Changes without numbered atoms come back as they are.
export function namedCommandAtoms(change) {
  const atoms = change.kind === "actor" ? change.state?.commandScript?.atoms : undefined;
  if (!Array.isArray(atoms) || !atoms.some((a) => a.atom === undefined && typeof a.kind === "number" && a.kind !== 1)) {
    return change;
  }
  const commandScript = {
    ...change.state.commandScript,
    atoms: atoms.map((a) => (a.atom !== undefined || typeof a.kind !== "number" ? a : named(a))),
  };
  return { ...change, state: { ...change.state, commandScript } };
}

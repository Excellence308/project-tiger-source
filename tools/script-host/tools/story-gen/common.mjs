// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What the story-mission specs share: the interaction class (an object, its filter and an interactable bound to
// the object), written for rows named <instance>._object and <instance>._object_filter, and the lookup that binds a
// placement without an identifier to its objective's listener.
import { HDR, World, comment } from "../strike-gen/lib.mjs";

const hex = (n) => `0x${(n >>> 0).toString(16).toUpperCase().padStart(8, "0")}`;

// An interaction placement is bound to the identifier of the objective listener the export pairs it with: the row
// <phase>.<listener>._object, an interaction listener (the pairing is read from the row names, ours). Returns { ident, line } where
// line is the phase's user_import line. The placement's object has the same identifier of its own in a full export (one made since
// 23 Dec 2026; older ones lack it, and scripts must run on both): when it differs, the pairing is wrong and this throws.
// Read from the export when the generator runs; nothing is copied from a note.
// placementBundle: the bundle that holds the placement when it is not the phase's (its rows carry no phase prefix there).
export function listenerBind(world, phaseBundle, phase, placement, listener, placementBundle) {
  const w = new World(world);
  const rows = w.bundle(phaseBundle).rows;
  const row = (n) => rows.find((r) => r.name === n);
  const obj = placementBundle === undefined ? row(`${phase}.${placement}._object`) : w.bundle(placementBundle).rows.find((r) => r.name === `${placement}._object`);
  const lis = row(`${phase}.${listener}._object`);
  if (!obj) throw new Error(`${phase}: no row ${placement}._object`);
  if (!lis?.importIdent) throw new Error(`${phase}: the listener ${listener}._object has no import identifier`);
  if (obj.importIdent && obj.importIdent !== lis.importIdent) throw new Error(`${phase}: ${placement} and ${listener} carry different identifiers`);
  return { ident: hex(lis.importIdent), line: `${placement}.bind_listener("${hex(lis.importIdent)}")` };
}

// opts.disarm: the comment says the script clears the flag after the use (the worlds whose generators do so); opts.listener: the class also
// has bind_listener (and says so). The other worlds' text is unchanged.
// A console in a bundle that is not the phase's own: the instance and what the mission calls on it (the mission does the
// waiting: a bundle's threads stop when the party leaves its slice).
export const consoleEncounter = (world, bundle, id, placement, header) => ({
  bundle, id, header,
  extraDecls: [`${world}_interact ${placement}`],
  body: () => consoleDefs(placement),
});
export const consoleDefs = (placement) => `def arm_console():
    ${placement}.arm()

def console_used():
    return ${placement}.used()

def disarm_console():
    ${placement}.disarm()`;
export const consoleWait = (bundle, cap = 180) => `${bundle}.arm_console()
sleep_until_timeout(${bundle}.console_used(), ${cap})  # stand-in, ours: an unreported use never stops the mission
${bundle}.disarm_console()`;

// The same for a console at a place the phase used to end on. Nothing finishes while nobody is there: the wait for the place
// (or an early use) has no limit; once there, the use is waited on 45 s at most.
export const consoleAtPlace = (bundle, place) => `${bundle}.arm_console()
sleep_until(${bundle}.console_used() or ${place})
sleep_until_timeout(${bundle}.console_used(), 45)  # stand-in, ours: at most this long when no prompt shows
${bundle}.disarm_console()`;

export const INTERACT_CLASS = (world, what, opts = {}) => `${HDR.trim()}
#
# es\\${world}\\${world}_interact.esu
#
${comment(`An interaction as the bundle keeps it (rows <name>._object and <name>._object_filter): an object with an interactable bound to it, usable by the players holding an activity flag the class raises when it arms, and used once a player has used it. ${what} What using it does in the world (a door, a panel, a console) is not written. Our name for the class.${opts.disarm || opts.listener ? " The script clears the flag (disarm) once it has seen the use, as the objectives in the reference notes clear theirs, so the Ghost's scan ends." : ""}${opts.listener ? " A placement whose object has no import identifier is bound by bind_listener to the identifier of its objective's listener (ours: the pairing is read from the row names), so its flag and its interaction carry that identifier and not a name of ours." : ""}`)}

object _object
object_filter _object_filter
activity_flag _activity_flag
interactable _use

def user_import():
    _use.import_only_bind(_object)
    _activity_flag.import_only_bind("${world}_interact")
    _activity_flag.import_only_bind(_object.import_identifier())

${opts.listener ? `def bind_listener(identifier):
    _object.import_only_bind(identifier)
    _use.import_only_bind(identifier)
    _activity_flag.import_only_bind(identifier)

` : ""}def arm():
    _object.create()
    _object_filter.add_players_with_activity_flag(_activity_flag)
    _use.set_enabled_player_filter(_object_filter)
    _activity_flag.activate()

def disarm():
    _activity_flag.clear()

def used():
    return _use.is_active()
`;

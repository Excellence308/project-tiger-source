// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { sections } from "./batch14_common.mjs";

const world = "mission_rook";
const note = "Pretender to the Throne (339). The way is destinypedia's (Pretender to the Throne): from the Mausoleum to the Founts, the Taken there, then Malok, who gets away. Which rows belong to which step and the order of the waves are ours, inferred from the names and the slice membership.";
const BLOCK = "bundle_bdff5892"; // slice set 0, block

const BOW = "bundle_3fb99687"; // slice set 152, the start
const GATE = "bundle_92fe2532"; // slice set 0, block

// A bundle whose only written row is a door on the way.
export const door = (bundle, id, device, what) => ({
  bundle, id,
  header: `${what} Written: its device, opened as recordings of other Dreadnaught missions show it.`,
  body(e) {
    e.decl("device", device);
    return `def open_door():
    ${device}.set_device_position(1)`;
  },
});

export const spec = {
  world,
  phaseBundle: world,
  start: ["0x7db16db9", "phase_rook_goto_block"],
  rootComment: note,
  encountersComment: note,
  regionsComment: "The region hashes and the start slice are the world table's: slice set 152 is the start, block is 0.",
  phases: [
    {
      name: "phase_rook_goto_block",
      region: "0x7db16db9",
      short: "investigate the Taken threat (the start)",
      comment: "the way through the Mausoleum. Done when the objective's own trigger has fired.",
      objectives: ["objective_goto_block"],
      decls: [["location", "block"]],
      areas: { objective_goto_block: "block" },
      handles: [BOW, GATE],
      body: `${READY}
${BOW}.open_door()
${GATE}.open_door()
objective_goto_block.announce()
sleep_until(objective_goto_block.reached())
objective_goto_block.finish()`,
    },
    {
      name: "phase_block_malok",
      region: "block",
      short: "eliminate the Taken, subdue Malok",
      comment: "the Founts: the groups one after the other, then Malok. He is not killed: his safeguard row (ho_boss_safeguard) and the source say that he gets away, so he leaves at the end of his health.",
      objectives: ["objective_empty_block", "objective_destroy_malok"],
      encs: [BLOCK],
      body: `objective_empty_block.announce()
${BLOCK}.begin_block()
sleep_until(${BLOCK}.block_cleared())
objective_empty_block.finish()
objective_destroy_malok.announce()
${BLOCK}.begin_malok()
sleep_until(${BLOCK}.malok_cleared())
objective_destroy_malok.finish()`,
    },
    {
      name: "phase_block_post_boss",
      region: "block",
      short: "Malok is gone, the end",
      outro: true,
      comment: "the end. The row says nothing of what the phase does.",
      objectives: [],
      body: `sleep(3)  # ours, as in other quests
set_activity_complete()`,
    },
  ],
  encounters: [
    door(BOW, 0x3fb99687, "bow_door_device", "The bow door, out of the Mausoleum."),
    door(GATE, 0x92fe2532, "catacomb_gate_device", "The catacomb gate, on the way into the Cellblock."),
    {
      bundle: BLOCK,
      id: 0xbdff5892,
      header: `${note} The Founts (slice set 0). Each group comes as a player crosses its volume, or once the group before is dead (ours). Not written: the turret, the ten polyps with their blights, the triggers pt_final, pt_herewego and pt_nosign, the effect object.`,
      extraDecls: ["squad_member sq_boss__knight"],
      body(e) {
        e.trig("pt_initial:tv_initial", "pt_first:tv_first", "pt_second:tv_second", "pt_third:tv_third");
        return sections(e, {
          block: [
            { x: ["sleep_until(pt_initial.is_triggered() or pt_first.is_triggered())"] }, { p: [/^sq_initial/] },
            { x: [`sleep_until(pt_first.is_triggered() or pt_second.is_triggered() or ${e.D(/^sq_initial/)})`] }, { p: ["sq_first"] },
            { x: [`sleep_until(pt_second.is_triggered() or pt_third.is_triggered() or ${e.D("sq_first")})`] }, { p: ["sq_second", "sq_snipers"] },
            { x: [`sleep_until(pt_third.is_triggered() or ${e.D("sq_second")})`] }, { p: ["sq_third"] },
            { w: [/^sq_initial/, "sq_first", "sq_second", "sq_third", "sq_snipers"] },
          ],
          malok: [
            { p: ["sq_boss"] },
            { x: ["sleep_until_timeout(sq_boss__knight.is_alive(), 30)", "sleep_until(sq_boss__knight.get_health_fraction() < 0.05 or squads_dead([sq_boss], []))  # he gets away: he cannot be killed", "sq_boss.remove()"] },
          ],
        });
      },
    },
  ],
};

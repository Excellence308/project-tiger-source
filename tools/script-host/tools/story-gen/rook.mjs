// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { AWAY_SECONDS, malokGetsAway } from "../strike-gen/safeguard.mjs";
import { sections } from "./batch14_common.mjs";

const world = "mission_rook";
const note = "Pretender to the Throne (339). The way is destinypedia's (Pretender to the Throne): from the Mausoleum to the Founts, the Taken there, then Malok, who gets away. That Malok comes once the first group is dead, and the other groups during his fight, is what footage of the original shows (one run). Which rows those groups are and what calls the second and the third are ours, inferred from the names. All eight of the dialogue bundle's lines play now: four at their recorded cues (tools/strike-gen/sequences.tsv), four as helpers the block's phase calls (the two nudges of the fight and two on Malok's music).";
const BLOCK = "bundle_bdff5892"; // slice set 0, block

const BOW = "bundle_3fb99687"; // slice set 152, the start
const GATE = "bundle_92fe2532"; // slice set 0, block
const VOICE = "bundle_e4fea749"; // the Ghost's lines and the music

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

// Nobody comes once Malok is gone.
const unlessGone = (...arrays) => ["if not malok_done:", `    place_squads([], [${arrays.join(", ")}])`];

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
      comment: "the Founts: the first group, then Malok, with more Taken during his fight. He is not killed: his safeguard row (ho_boss_safeguard) and the source say that he gets away, so he leaves at the end of his health.",
      objectives: ["objective_empty_block", "objective_destroy_malok"],
      encs: [BLOCK, VOICE],
      body: `objective_empty_block.announce()
${BLOCK}.begin_block()
${VOICE}.begin_block_lines()
sleep_until(${BLOCK}.block_cleared())
objective_empty_block.finish()
objective_destroy_malok.announce()
${BLOCK}.begin_malok()
${VOICE}.begin_malok_lines()
${BLOCK}.begin_waves()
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
      header: `${note} The Founts (slice set 0). The first group comes as a player crosses its volume, and Malok once it is dead. The next group comes with him; the second and the third as a player crosses their volume, once the group before is dead, or as his health falls to 0.7 and 0.3 (ours: about where the two marks on his bar are). Nothing waits on these groups: he may be beaten before they come or with them standing. Written: the effect object (o_block_taken_effect), created and ordered as the fight begins (ours: no recording of the original shows it change), the cue the Ghost's first nudge hangs on. The boss safeguard (ho_boss_safeguard with its filter of_boss_safeguard) takes every kind of damage times 0, so it goes on him only as he gets away at the end of his health (the threshold is ours), and off as he is gone (safeguard.mjs). That the filter names him is ours (the rows pair them). Not written: the turret, the ten polyps with their blights, the triggers pt_final, pt_herewego and pt_nosign.`,
      extraDecls: ["squad_member sq_boss__knight", ...malokGetsAway.decls],
      body(e) {
        e.trig("pt_initial:tv_initial", "pt_first:tv_first", "pt_second:tv_second", "pt_third:tv_third");
        e.D("sq_snipers");
        e.D("sq_third");
        e.obj("o_block_taken_effect");
        return sections(e, {
          block: [
            { x: ["o_block_taken_effect.create()", "o_block_taken_effect.set_device_position(1)  # the Taken take the block: its effect stands (ours, no recording of the original shows it change)"] },
            { x: ["sleep_until(pt_initial.is_triggered() or pt_first.is_triggered())"] }, { p: [/^sq_initial/] },
            { w: [/^sq_initial/] },
          ],
          malok: [
            { p: ["sq_boss"] },
            { x: ["sleep_until_timeout(sq_boss__knight.is_alive(), 30)", "sleep_until(sq_boss__knight.get_health_fraction() < 0.05 or squads_dead([sq_boss], []))  # he gets away: he cannot be killed",
              "# He gets away: nobody can hurt him meanwhile (the content's safeguard); the clock alone ends it (safeguard.mjs)",
              ...malokGetsAway.on, `sleep(${AWAY_SECONDS})`, ...malokGetsAway.off] },
          ],
          waves: [
            { x: ["sleep_until_timeout(sq_boss__knight.is_alive(), 30)", ...unlessGone("sq_first")] },
            { x: [`sleep_until(malok_done or pt_second.is_triggered() or sq_boss__knight.get_health_fraction() <= 0.7 or ${e.D("sq_first")})`, ...unlessGone("sq_second", "sq_snipers")] },
            { x: [`sleep_until(malok_done or pt_third.is_triggered() or sq_boss__knight.get_health_fraction() <= 0.3 or ${e.D("sq_second")})`, ...unlessGone("sq_third")] },
          ],
        });
      },
    },
    {
      bundle: VOICE,
      id: 0xe4fea749,
      header: "The Ghost's lines of the block, with their cues, as helpers the phase calls. The bundle name is ours. The other four lines of the bundle (seq_hsm_rok_010_20, _30, _60 and _90) start from the recorded cues (tools/strike-gen/sequences.tsv).",
      body(e) {
        for (const n of [40, 50, 70, 80]) e.decl("sequence", `seq_hsm_rok_010_${n}`);
        return `# The first nudge of the block's fight comes 24.9 s after the block is taken (recorded), the second
# after the first has ended (ours: nothing recorded shows it). Malok's fight: one line right on his
# music and the second 2.6 s in (recorded; the music's order is ours, as the fight begins). Each
# pair runs on its own thread: nothing in the phase waits on a line.
def begin_block_lines():
    sc_block_lines.wake()

script sc_block_lines():
    sleep(24.9)
    seq_hsm_rok_010_40.start()
    sleep_until(seq_hsm_rok_010_40.is_done())
    seq_hsm_rok_010_50.start()

def begin_malok_lines():
    sc_malok_lines.wake()

script sc_malok_lines():
    seq_hsm_rok_010_80.start()
    sleep(2.6)
    seq_hsm_rok_010_70.start()`;
      },
    },
  ],
};

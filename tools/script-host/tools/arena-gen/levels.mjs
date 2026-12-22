// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The four captured levels of Prison of Elders (world arena_champion), one spec each. What a spec holds is order and row identity,
// read from live captures (Xbox 360, build 51539; used only for the order of the rounds, which faction, twist and boss each one has,
// which squads come in which wave, and about when) and mapped to the rows of the 56578 content export by name. No byte layout of the
// captures is used. Every number marked "ours" in build.mjs (waits, thresholds, offsets) is an open value of this project.
//
// A round is { faction, twist?, pre?, waves, boss?, final?, intro? }:
//   faction  hive | vex | cabal | fallen (the faction bundle that holds the round's squads)
//   twist    destroy | defend | vip, started with wave 2 (never in round 1); a boss round's twist starts late (boss.twist)
//   pre      squads placed with the music cue, before wave 1 (a lone sniper in the capture)
//   waves    [[squad refs], [..], [..]]: wave 1, 2 and 3 as the capture places them (an element of an array is name[i])
//   twistSquads  the squads the vip twist places (they are not a wave)
//   boss     the boss round: { cinematic, seq, squad, adds, fade }  (no waves)
//   final    the last round of the level: its sequence is seq_round_final and it has no faction line or salutation
//   roundSeq the sequence that opens the round when it is not seq_round_<n> (Skolas' round has none in the capture)
// `faction line` = seq_<faction> and seq_salutation (a round has them unless it is final or says intro: false).

export const LEVELS = [
  {
    level: 28,
    title: "Prison of Elders",
    row: 27,
    hash: 0xca475a4c,
    dest: "arena_champion",
    played: true, // #1345: the one level played; only it takes the doors, pregame intro and steps.mjs
    capture: "level 28",
    rounds: [
      { faction: "hive", waves: [
        ["thrall_squads[0]", "thrall_squads[1]", "thrall_squads[2]", "thrall_squads[3]", "acolyte_squads[0]", "acolyte_squads[1]", "knight_squads[0]"],
        ["thrall_squads[4]"],
        ["exploder_thrall_squads[0]", "wizard_squads[0]"]] },
      { faction: "vex", twist: "vip", pre: ["hobgoblin_sniper_squads[2]"],
        waves: [
          ["goblin_squads[0]", "goblin_squads[1]", "goblin_squads[2]", "goblin_squads[3]", "hobgoblin_squads[0]", "hobgoblin_major_squads[0]", "hobgoblin_major_squads[1]", "harpy_squads[0]", "minotaur_squads[0]", "cloud_center_squad"],
          ["hobgoblin_squads[1]"],
          ["minotaur_squads[1]"]],
        twistSquads: ["vip_vex_major", "vip_vex_cloud"] },
      { faction: "cabal", twist: "destroy", pre: ["centurion_sniper_squads[0]"], waves: [
        ["legionary_squads[0]", "legionary_squads[1]", "legionary_squads[2]", "legionary_squads[3]", "psion_squads[0]", "psion_squads[1]", "phalanx_squads[0]", "phalanx_major_squads[0]", "centurion_squads[0]"],
        ["phalanx_squads[1]"],
        ["psion_major_squads[0]", "phalanx_major_squads[1]", "centurion_squads[1]", "centurion_major_squads[0]"]] },
      { faction: "fallen", twist: "defend", waves: [
        ["dreg_squads[0]", "dreg_squads[1]", "dreg_squads[2]", "vandal_squads[0]", "vandal_squads[1]", "vandal_blade_squads[0]", "servitor_squads[0]", "servitor_squads[1]", "servitor_major_squads[0]", "captain_major_squads[0]"],
        ["vandal_blade_squads[1]", "vandal_major_squads[0]", "captain_major_squads[1]"],
        ["servitor_major_squads[1]", "captain_major_squads[2]"]] },
      { faction: "cabal", final: true, boss: {
        cinematic: "cabal_intro", seq: "seq_cabal_boss", squad: "sq_boss",
        adds: ["legionary_squads[0]", "legionary_squads[1]", "psion_squads[0]", "psion_squads[1]", "phalanx_squads[0]", "phalanx_squads[1]", "centurion_squads[0]", "centurion_squads[1]", "centurion_squads[2]", "centurion_major_squads[0]", "centurion_major_squads[1]"] } },
    ],
  },
  {
    level: 32,
    title: "The Forever Eater",
    row: 28,
    hash: 0x7ba82b47,
    dest: "arena_champion_l32",
    capture: "level 32",
    rounds: [
      { faction: "vex", pre: ["hobgoblin_sniper_squads[2]"], boss: {
        cinematic: "vex_intro", seq: "seq_vex_boss", squad: "sq_boss_1",
        adds: ["goblin_squads[0]", "goblin_squads[1]", "goblin_squads[2]", "hobgoblin_squads[0]", "hobgoblin_squads[1]", "hobgoblin_major_squads[0]", "hobgoblin_major_squads[1]", "hobgoblin_major_squads[2]", "harpy_squads[0]"] } },
      { faction: "vex", twist: "defend", waves: [
        ["goblin_squads[0]", "goblin_squads[1]", "goblin_squads[2]", "goblin_squads[3]", "goblin_major_squads[0]", "hobgoblin_squads[0]", "harpy_squads[0]", "harpy_squads[1]", "cloud_center_squad"],
        ["hobgoblin_squads[1]", "hobgoblin_major_squads[0]", "hobgoblin_major_squads[1]", "hobgoblin_major_squads[2]"],
        ["harpy_major_squads[0]", "harpy_major_squads[1]", "harpy_major_squads[2]", "hobgoblin_sniper_squads[2]"]] },
      { faction: "fallen", boss: {
        cinematic: "fallen_intro", seq: "seq_fallen_boss", squad: "sq_boss",
        adds: ["dreg_squads[0]", "dreg_squads[1]", "shank_squads[0]", "vandal_squads[0]", "vandal_squads[1]", "servitor_major_squads[0]", "servitor_major_squads[1]", "servitor_major_squads[2]", "captain_squads[0]", "captain_squads[1]", "captain_blade_squads[0]", "captain_blade_squads[1]"] } },
      { faction: "vex", twist: "vip", waves: [
        ["minotaur_squads[0]", "minotaur_squads[1]", "minotaur_squads[2]", "cloud_center_squad", "goblin_squads[0]", "goblin_squads[1]", "goblin_squads[2]", "goblin_squads[3]", "hobgoblin_squads[0]", "hobgoblin_squads[1]"],
        ["minotaur_major_squads[0]"],
        ["minotaur_major_squads[1]", "harpy_squads[0]"]],
        twistSquads: ["vip_vex_major", "vip_vex_cloud"] },
      { faction: "vex", final: true, boss: {
        cinematic: "vex_intro", seq: "seq_minotaur_boss", squad: "sq_boss_qodron",
        adds: ["add_boss_squads[0]", "goblin_squads[0]", "goblin_squads[1]", "goblin_squads[2]", "hobgoblin_squads[0]", "hobgoblin_squads[1]", "hobgoblin_major_squads[0]", "hobgoblin_major_squads[1]", "hobgoblin_major_squads[2]", "harpy_squads[0]"] } },
    ],
  },
  {
    level: 34,
    title: "Machine Wrath",
    row: 33,
    hash: 0x4801f56f,
    dest: "arena_champion_l34",
    capture: "level 34",
    rounds: [
      { faction: "cabal", pre: ["centurion_sniper_squads[0]"], waves: [
        ["legionary_squads[0]", "legionary_squads[1]", "psion_squads[0]", "psion_squads[1]", "phalanx_squads[0]", "phalanx_squads[1]", "centurion_squads[0]"],
        ["centurion_squads[1]"],
        ["centurion_squads[2]"]] },
      { faction: "fallen", twist: "destroy", waves: [
        ["dreg_squads[0]", "dreg_squads[1]", "dreg_squads[2]", "dreg_squads[3]", "vandal_squads[0]", "vandal_squads[1]", "vandal_squads[2]", "servitor_major_squads[0]", "captain_squads[0]"],
        ["vandal_stealth_squads[0]"],
        ["servitor_major_squads[1]", "captain_blade_squads[0]"]] },
      { faction: "fallen", waves: [
        ["captain_major_squads[0]", "captain_major_squads[1]", "shank_exploder_squads[0]", "vandal_squads[0]", "vandal_squads[1]", "vandal_squads[2]", "vandal_blade_squads[0]", "vandal_sniper_squads[0]", "servitor_major_squads[0]"],
        ["vandal_stealth_squads[0]", "vandal_major_squads[0]", "servitor_major_squads[1]"],
        ["captain_major_squads[2]"]] },
      { faction: "fallen", twist: "defend", waves: [
        ["captain_major_squads[0]", "captain_major_squads[1]", "dreg_squads[0]", "dreg_squads[1]", "dreg_squads[2]", "vandal_squads[0]", "vandal_squads[1]", "vandal_squads[2]", "servitor_squads[0]", "servitor_squads[1]"],
        ["vandal_major_squads[0]", "servitor_major_squads[0]"],
        ["captain_major_squads[2]", "servitor_major_squads[1]", "captain_squads[0]"]] },
      { faction: "fallen", final: true, boss: {
        cinematic: "fallen_intro", seq: "seq_servitor_boss", squad: "sq_boss_valik", twist: "vip", twistSquads: ["vip_fallen_major"],
        adds: ["dreg_boss_squads[0]", "dreg_boss_squads[1]", "dreg_boss_squads[2]", "shank_squads[0]", "shank_squads[1]", "vandal_squads[0]", "vandal_stealth_squads[0]", "captain_squads[0]", "captain_squads[1]"] } },
    ],
  },
  {
    level: 35,
    title: "Skolas's Revenge",
    row: 38,
    hash: 0x8aa7cde7,
    dest: "arena_champion_l35",
    capture: "level 35",
    rounds: [
      { faction: "hive", waves: [
        ["thrall_squads[0]", "thrall_squads[1]", "thrall_squads[2]", "acolyte_squads[0]", "acolyte_squads[1]", "acolyte_squads[2]", "ogre_squad_c", "ogre_squad_d"],
        ["wizard_squads[0]", "knight_squads[0]"],
        ["wizard_major_squads[0]", "knight_squads[1]"]] },
      { faction: "vex", twist: "destroy", pre: ["hobgoblin_sniper_squads[2]"], waves: [
        ["goblin_squads[0]", "goblin_squads[1]", "goblin_squads[2]", "goblin_squads[3]", "hobgoblin_squads[0]", "hobgoblin_major_squads[0]", "hobgoblin_major_squads[1]", "harpy_squads[0]", "minotaur_squads[0]", "cloud_center_squad"],
        ["hobgoblin_squads[1]"],
        ["minotaur_squads[1]"]] },
      { faction: "cabal", twist: "defend", pre: ["centurion_sniper_squads[0]"], waves: [
        ["legionary_squads[0]", "legionary_squads[1]", "legionary_squads[2]", "psion_squads[0]", "psion_squads[1]", "phalanx_squads[0]", "phalanx_major_squads[0]", "centurion_squads[0]", "centurion_major_squads[0]"],
        ["psion_major_squads[0]", "centurion_squads[1]"],
        ["phalanx_major_squads[1]"]] },
      { faction: "fallen", twist: "vip", waves: [
        ["dreg_squads[0]", "dreg_squads[1]", "dreg_squads[2]", "shank_squads[0]", "shank_squads[1]", "vandal_blade_squads[0]", "captain_squads[0]", "captain_squads[1]", "captain_squads[2]", "captain_major_squads[0]", "captain_major_squads[1]"],
        ["vandal_stealth_squads[0]", "vandal_major_squads[0]", "servitor_major_squads[0]", "servitor_major_squads[1]", "captain_blade_squads[0]"],
        ["captain_stealth_squads[0]", "captain_stealth_squads[1]", "captain_major_squads[2]"]],
        twistSquads: ["vip_fallen_major"] },
      { faction: "fallen", final: true, boss: {
        cinematic: "fallen_intro", seq: "seq_fallen_boss", squad: "sq_boss",
        adds: ["dreg_squads[0]", "dreg_squads[1]", "shank_squads[0]", "vandal_squads[0]", "vandal_squads[1]", "servitor_major_squads[0]", "servitor_major_squads[1]", "servitor_major_squads[2]", "captain_squads[0]", "captain_squads[1]", "captain_blade_squads[0]", "captain_blade_squads[1]"] } },
      { faction: "fallen", intro: false, roundSeq: null, last: true, boss: {
        cinematic: "skolas_intro", seq: "seq_skolas", squad: "sq_skolas", machine: "skolas_machine", twist: "defend", first: ["servitor_boss_squads[0]", "servitor_boss_squads[1]"],
        bossAt: 4.3, fadeAt: 11.8, addsAt: 31.9,
        adds: ["dreg_squads[0]", "dreg_squads[1]", "shank_squads[0]", "vandal_squads[0]", "vandal_squads[1]", "vandal_squads[2]", "captain_squads[0]", "captain_blade_squads[0]"] } },
    ],
  },
];

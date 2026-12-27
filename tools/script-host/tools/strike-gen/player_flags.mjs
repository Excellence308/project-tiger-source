// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Activity flags the recordings have in every player row from the join to the end, by world. No name is known for them, so they are
// numbers. The Black Garden's is what its valley gate asks a player for. Door filters of the two strikes name theirs (our scripts move
// those doors themselves); what the others do is open. Left out: The Coming War's 0x7C8FE02D. With it (from 26 December) the big door
// before the Taken reveal stood shut in all four runs of Our servers that came there; without it the five before all got through.
export const PLAYER_FLAGS = {
  act_mars_m07_lowergarden: ["0x530DB6CC"],
  act_moon_m4_uppercitadel: ["0x1C26B3D9"],
  mission_deja: ["0xBDD1A3EA"],
  mission_elevator: ["0x785D7FBE"],
  mission_marathon_warlock: ["0xF24FAF96"],
  mission_omen: ["0x4DB745E9"],
  mission_souvenir: ["0xF7FE486F"],
  mission_topknot: ["0xC92E4063"],
  mission_touchdown: ["0x5283DFE9"],
  mission_turing: ["0x68AFFAE7"],
  quest_apollo: ["0x1364ECDD"],
  strike_overlord: ["0x3C81E9DB", "0x4413DDF2"],
  strike_pandora: ["0x7A4E6BD0"],
};

// The declarations before the activity's startup script, and that script's lines.
const name = (i) => `player${i + 1}_activity_flag`;
export const flagDecls = (world) => {
  const own = PLAYER_FLAGS[world] ?? [];
  return own.length ? `# flags every player holds for the whole activity (recorded; no name found for them)\n${own.map((_, i) => `activity_flag ${name(i)}\n`).join("")}\n` : "";
};
export const flagStartup = (world) =>
  (PLAYER_FLAGS[world] ?? []).map((h, i) => `    ${name(i)}.import_only_bind("${h}")\n    ${name(i)}.activate()\n`).join("");

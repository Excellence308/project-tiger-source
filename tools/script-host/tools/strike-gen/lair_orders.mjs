// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The orders of the squads of the Devils' Lair (cosmo_portal_1) and of Sepiks Perfected (strike_starfish), which hold the same squads and
// objectives: squad name -> [AI objective, task]. The client moves a squad only by a task of its objective: one without any stands where it
// was placed, in the pipes and side rooms the squads of these two strikes come from. Their bundles hold several AI objectives each, so the
// rule for a bundle with one (lib.mjs, Enc.taskOf) gives nobody an order.
// The objectives and the tasks are the rows'. Where the 56578 reference notes (one source) name the task a squad is placed with, it is that
// one (the first block below); they do so for the Devils' Lair, and Sepiks Perfected takes the same by name.
// Elsewhere which squad takes which is OURS (the second block): the task with the squad's own name where there
// is one, else the one whose name says the same, else, written as a hash where its name was not found, the one whose firing areas are
// nearest the squad's spawn (ps4/fixtures/56578/scripts/nearest-orders.tsv).
// Nearest picks among ours: anticheese01 (ground), sweeper01 and the ship's anticheese01 and 02.
// The transports (sq_dropship_*) and the cannons take none.
const table = (objective, orders) => Object.entries(orders).map(([squad, task]) => [squad, [objective, task]]);
const under = (prefix, orders) => Object.fromEntries(Object.entries(orders).map(([n, task]) => [`${prefix}${n}`, task]));

const ORDERS = new Map([
  // from the 56578 reference notes
  ...table("obj_refinery_objective", under("sq_objective_", {
    fallen01a: "0x10F523DB", fallen01b: "0x10F523DC", fallen01c: "0x10F523D8", fallen02b: "0x54B63915",
    fallen02c: "wave02a", fallen02d: "wave02_rush", fallen02e: "0xE85AA53A", fallen03a: "0xC50F8E40",
    fallen03b: "0x0EF520F2", hive01: "0x0EF520F0", hive02: "0x8BF42CC3", hive03: "0x8BF42CC0",
    hive04: "0x8BF42CC1", suppressors01: "0x8BF42CC6", suppressors02: "0xCFA272AD",
    suppressors03: "suppression", suppressors04: "0xCFA272A9", suppressors05: "0xCFA272AC",
  })),
  ...table("obj_trash", under("sq_trash01_", {
    hive01: "0xB4EF6164", hive02: "0xFE049731", hive03: "0xAB7A7F89", fallen01: "0x7B0A0B67",
  })),
  ...table("obj_refinery_trash", under("sq_trash02_", {
    fallen01: "0x86F5772D", fallen02: "0xC8966C13", fallen03: "0xC8966C10",
  })),
  ...table("obj_refinery_playfight", under("sq_playfight_", {
    fallen01: "ground_fallen", fallen02: "snipers", hive01: "hive01", hive02: "hive02",
  })),
  ...table("obj_tank", under("sq_", {
    tank: "tank",
  })),
  ...table("obj_ground", under("sq_fallen_", {
    mid01: "0x87A968D3", mid02: "0xD140B329", mid03: "0x87A968D0", mid04: "0x344DBB10", mid05: "mid03",
    rear01: "0x87A968D5", door01: "0xA422EB12",
  })),
  ...table("obj_bossbattle_fallen", under("sq_bossbattle_", {
    boss01: "0x0898CE74", reinf01: "0x0898CE72", reinf02: "0x0898CE73", shanks01: "0x05CFCE11",
    shanks02: "0x05CFCE12", shanks03: "0xC2BCD7F6", shanks04: "0x6D774F02",
  })),
  ...table("obj_ship_trash", under("sq_bossbattle_", {
    fallen01: "0x160337B3", fallen02: "0x08B00B68", fallen03: "0x08B00B6B", fallen04: "0xEB1A8062",
  })),
  // ours
  ...table("obj_refinery_objective", under("sq_objective_", {
    fallen01d: "wave01d", fallen01e: "wave01e", fallen02a: "wave02a", fallen03c: "wave03c",
  })),
  ...table("obj_ground", under("sq_fallen_", {
    left01: "left01", left02: "left02", right01: "right01", right02: "right02", shanks01: "shanks01",
    shanks02: "shanks02", anticheese01: "right02",
  })),
  ...table("obj_bossbattle_fallen", under("sq_bossbattle_", {
    dropsquad01: "dropsquad01", dropsquad02: "dropsquad02", sweeper01: "shanks02", anticheese01: "reinf01",
    anticheese02: "shanks03",
  })),
]);

export const lairOrders = (squad) => ORDERS.get(squad) ?? null;

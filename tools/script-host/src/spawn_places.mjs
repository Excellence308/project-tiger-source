// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Squads with members and no spawn place of their own, and the squad whose places they use (spawn_places.tsv, tools/spawn-places.mjs).
// Without one the game never makes their members. A script's set_spawn_squad() comes before the table.

import { readFileSync } from "node:fs";

export const spawnPlaceRows = () => readFileSync(new URL("./spawn_places.tsv", import.meta.url), "utf8")
  .split(/\r?\n/).filter((l) => /^[0-9a-f]{8}\t/.test(l)).map((l) => {
    const [bundle, squad, place, squadName, placeName] = l.split("\t");
    return { bundle: Number.parseInt(bundle, 16), squad: Number(squad), place: Number(place), squadName, placeName };
  });

let rows;
export const spawnPlaces = (itemKey, typeId) =>
  new Map((rows ??= spawnPlaceRows()).map((r) => [itemKey(r.bundle, r.squad), { bundle: r.bundle, typeId, typeIndex: r.place }]));

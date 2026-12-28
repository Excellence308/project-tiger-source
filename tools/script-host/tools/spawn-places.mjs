// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Writes src/spawn_places.tsv: for every squad with members and no spawn place of its own, the memberless squad of its bundle that is
// one ("spawn owner"; the game takes the places of the squad named at +0x50 of the squad's state).
//   node tools/spawn-places.mjs <gibbon folder> <the game's packages folder> > src/spawn_places.tsv
// The split is the content's. Which squad belongs to which place is ours: the names that share the most words, in turn when several do.

import { loadGibbon } from "../../ps4_setup/d1-worlds.mjs";
import * as eb from "./export-bundles.mjs";

const words = (name) => new Set(name.split(/[^a-z0-9]+|(?<=[a-z])(?=\d)/).filter(Boolean).map((w) => (/^\d+$/.test(w) ? String(Number(w)) : w)));
const shared = (a, b) => [...words(a)].filter((w) => words(b).has(w)).length;

const [gibbon, packages] = process.argv.slice(2);
const g = loadGibbon(gibbon);
const set = g.c_package_set.open_directory(packages);
const reader = new eb.BundleReader(g, set);
const seen = new Set();
const lines = [];
for (const world of eb.readScenarios(g, set)) {
  if (/^(ambient_|patrol_|pvp_)/.test(world.name)) continue;
  for (const tag of world.slices.flatMap((s) => [...s.tags])) {
    const bundle = seen.has(tag) ? undefined : reader.bundle(tag);
    seen.add(tag);
    if (!bundle || lines.some((l) => l.id === bundle.bundle >>> 0)) continue;
    const names = new Map(bundle.rows.filter((r) => r.typeId === 1).map((r) => [r.typeIndex, String(r.name)]));
    if (!names.size) continue;
    const squads = [];
    const places = [];
    for (const { host, off } of reader.hosts(g.read_definition(set.read_tag(tag), g.s_activity_bundle), 4)) {
      if (host.readUInt32LE(off.definition - 4) !== g.k_squad_sensor_definition_type) continue;
      const sensor = g.read_definition(host.subarray(off.definition), g.s_squad_sensor_host_definition);
      const template = set.try_read_tag(sensor.squad);
      const row = { index: sensor.sensor.index, name: names.get(sensor.sensor.index) };
      if (!template || !row.name) continue;
      const squad = g.read_definition(template, g.s_squad_definition);
      const place = squad.spawn_points.length + squad.spawn_volumes.length > 0;
      if (squad.members.length && !place) squads.push(row);
      if (!squad.members.length && place) places.push(row);
    }
    const turns = new Map();
    for (const squad of places.length ? squads.sort((a, b) => a.index - b.index) : []) {
      const best = Math.max(...places.map((p) => shared(squad.name, p.name)));
      const fits = places.filter((p) => shared(squad.name, p.name) === best).sort((a, b) => a.index - b.index);
      const key = fits.map((p) => p.index).join();
      const place = fits[(turns.get(key) ?? 0) % fits.length];
      turns.set(key, (turns.get(key) ?? 0) + 1);
      lines.push({ id: bundle.bundle >>> 0, text: [(bundle.bundle >>> 0).toString(16).padStart(8, "0"), squad.index, place.index, squad.name, place.name].join("\t") });
    }
  }
}
console.log("# Written by tools/spawn-places.mjs. A squad without a spawn place, and the memberless squad whose places it uses.");
console.log(["bundle", "squad", "place", "squad_name", "place_name"].join("\t"));
for (const l of lines.sort((a, b) => a.id - b.id)) console.log(l.text);

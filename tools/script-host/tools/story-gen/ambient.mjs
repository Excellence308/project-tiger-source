// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The ambient worlds (the ones a public instance runs, D1_AH_PUBLIC_AMBIENT): every bundle's squad groups, written from
// the rows of the content export. A group is `<group>._squad[..]` with its own `<group>._objective` and, mostly, a
// monitor over a volume. No row gives a wait or a count, so WAIT and RETURN are ours. Written with fs, not the strike
// builder's write(): its arming rules are for mission scripts.
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { fnv1 } from "../strike-gen/h.mjs";
import { HDR, OUT, World, comment } from "../strike-gen/lib.mjs";

export const WAIT = 20; // open value (ours): seconds to wait for a player before placing anyway
export const RETURN = 120; // open value (ours): seconds a whole group stays dead before it may be placed again

export const AMBIENT_WORLDS = {
  ambient_cosmo: "the Cosmodrome",
  ambient_moon: "the Moon",
  ambient_venus: "Venus",
  ambient_mars: "Mars",
  ambient_hiveship: "the Dreadnaught",
  ambient_cosmo_plaguelands: "the Plaguelands",
};

// Groups that are not ordinary enemies, by their own names. First match wins.
const EXCLUDED = [
  [/strike/, "strike"],
  [/boss|followup/, "public event"],
  [/blight|^bl_|ring_of_blood/, "public event (blight, ring of blood)"],
  [/vip/, "patrol mission target"],
  [/toaster|_m2_/, "mission"],
  [/^ba_/, "open: name not understood (13-14 squads a group, like the public events)"],
  [/^sp_pow_/, "open: name not understood (a second layer beside sp_enc_)"],
];

// A bundle's groups: {squads in index order, objective, monitor}, and what was left out.
export function groupsOf(bundle) {
  const names = new Set(bundle.rows.map((r) => r.name));
  const hashes = new Set(bundle.rows.map((r) => r.nameHash));
  const prefixes = new Map(); // prefix -> squad rows
  let loose = 0;
  for (const r of bundle.rows.filter((x) => x.typeId === 1)) {
    const dot = (r.name ?? "").indexOf(".");
    if (dot < 0) { loose++; continue; }
    const g = r.name.slice(0, dot);
    if (!prefixes.has(g)) prefixes.set(g, []);
    prefixes.get(g).push(r.name.slice(dot + 1));
  }
  const groups = [];
  const excluded = [];
  for (const [name, members] of [...prefixes].sort(([a], [b]) => (a < b ? -1 : 1))) {
    const squads = members.filter((m) => /^_squad(\[\d+\])?$/.test(m));
    const why = EXCLUDED.find(([re]) => re.test(name))?.[1]
      // BullShcript looks `_squad` up by hash under the group's own namespace before it builds the array: a row
      // whose hash is that of <g>.<g>._squad would be placed instead (one FNV-1 collision in the Dreadnaught's export)
      ?? (hashes.has(fnv1(`${name}.${name}._squad`)) ? "another row's hash hides this group's _squad array" : undefined)
      ?? (!names.has(`${name}._objective`) ? "no objective of its own" : !squads.length ? "no _squad rows" : undefined);
    if (why) { excluded.push({ name, squads: members.length, why }); continue; }
    const single = squads[0] === "_squad";
    if (!single && !squads.every((_, i) => squads.includes(`_squad[${i}]`))) throw new Error(`${name}: gap in _squad`);
    if (!/^\w+$/.test(name)) throw new Error(`${name}: not an identifier`);
    const watched = names.has(`${name}._player_monitor`) && names.has(`${name}._trigger_volume`);
    groups.push({ name, squads: squads.length, single, watched, others: members.length - squads.length });
  }
  return { groups, excluded, loose };
}

const kind = (world, g) => `${world}_group_${g.single ? "single" : g.squads}${g.watched ? "" : "_unwatched"}`;

const HEAD = (file) => `${HDR}#\n# ${file}\n#\n`;
const LABELS = `Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts. Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours: place on a player or after ${WAIT} s, and again once the whole group has been dead ${RETURN} s (a group with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.`;

function classText(world, g) {
  const each = (line) => (g.single ? `    ${line("_squad")}` : `    for sq in _squad:\n        ${line("sq")}`);
  const dead = g.single
    ? `    if not _squad.held_down(${RETURN}):\n        return false`
    : `    for sq in _squad:\n        if not sq.held_down(${RETURN}):\n            return false`;
  const cls = kind(world, g);
  return `${HEAD(`es\\${world}\\${cls}.esu`)}${comment(`One ambient squad group (rows <group>._squad, ._objective${g.watched ? ", ._trigger_volume, ._player_monitor" : "; no monitor row"}). ${LABELS}`)}

${g.single ? "squad _squad" : `static_array<squad, ${g.squads}> _squad`}
objective _objective
${g.watched ? "trigger_volume _trigger_volume\nplayer_monitor _player_monitor bind(_trigger_volume)\n" : ""}
def arm():
${each((s) => `${s}.set_objective(_objective)`)}

def reached():
    return ${g.watched ? "_player_monitor.test_any_inside()" : "false"}

def start():
${each((s) => `${s}.place()`)}

def back():
${dead}
    return ${g.watched ? "not reached()" : "true"}
`;
}

function bundleText(world, place, id, groups, regions) {
  const hex = id.toString(16).padStart(8, "0");
  const scripts = groups.map((g) => `script sc_${g.name}():
    sleep_until_timeout(${g.name}.reached(), ${WAIT})  # open value, ours
    ${g.name}.start()
    while true:
        sleep_until(${g.name}.back())  # dead ${RETURN} s (open value, ours); monitored: no player in its volume
        ${g.name}.start()
`);
  return `${HEAD(`es\\${world}\\${world}\\bundle_${hex}.es`)}${comment(`${place[0].toUpperCase()}${place.slice(1)}, slice set ${regions.join(", ")}: ambient bundle 0x${hex}, ${groups.length} groups, ${groups.reduce((n, g) => n + g.squads, 0)} squads. ${LABELS}`)}

@activity_bundle(0x${hex})
${groups.map((g) => `${kind(world, g)} ${g.name}`).join("\n")}

@startup()
script sc_ambient():
${groups.map((g) => `    ${g.name}.arm()`).join("\n")}
${groups.map((g) => `    sc_${g.name}.wake()`).join("\n")}

${scripts.join("\n")}`;
}

function rootText(world, place) {
  return `${HEAD(`es\\${world}\\${world}.es`)}${comment(`The ambient world of ${place}, run by a public instance when D1_AH_PUBLIC_AMBIENT is on (public_host.rs ambient_world_of; it names no world for the Plaguelands yet). The root starts nothing and has no phases: each bundle file beside this one starts itself. Generated; not Bungie's script.`)}

@activity("${world}")
`;
}

// The public destination of each world (public_host.rs ambient_world_of); runs start only in its listed regions.
const PUBLIC = { ambient_cosmo: "earth", ambient_moon: "moon", ambient_venus: "venus", ambient_mars: "mars", ambient_hiveship: "dreadnaught" };
const PUBLIC_DIR = fileURLToPath(new URL("../../../../ps4/fixtures/56578/public", import.meta.url));

function unlisted(world, bundles) {
  const listed = fs.readdirSync(PUBLIC_DIR).flatMap((f) => f.match(new RegExp(`^public-${PUBLIC[world]}-r(\\d+)\\.txt$`))?.[1] ?? []).map(Number);
  const written = [...new Set(bundles.filter((b) => b.groups.length).flatMap((b) => b.regions))].sort((a, b) => a - b);
  const none = written.filter((r) => !listed.includes(r));
  return `A run starts only in a region that has a public list. Written regions with one: ${written.length - none.length} of ${written.length}.${none.length ? ` Without one, so not run yet: ${none.join(", ")}.` : ""}`;
}

function readme(world, place, bundles) {
  const count = (b) => b.groups.reduce((n, g) => n + g.squads, 0);
  const row = (b) => `| ${b.regions.join(", ")} | \`0x${b.hex}\` | ${b.groups.map((g) => `${g.name} ${g.squads}`).join(", ")} | ${count(b)} |`;
  const out = bundles.flatMap((b) => b.excluded.map((x) => `| ${b.regions.join(", ")} | ${x.name} | ${x.squads} | ${x.why} |`));
  const loose = bundles.reduce((n, b) => n + b.loose, 0);
  const others = bundles.reduce((n, b) => n + b.groups.reduce((m, g) => m + g.others, 0), 0);
  return `<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ${world}

Ambient squads of ${place} (world \`${world}\`), generated by \`tools/script-host/tools/story-gen/ambient.mjs\` from the
row names of the content export. It is not Bungie's script.${world === "ambient_cosmo_plaguelands" ? "\nThe host does not run it yet: `ambient_world_of` (public_host.rs) names no world for the Plaguelands, and there is no public region list for them." : ""}

${unlisted(world, bundles)}

| What | Label |
| --- | --- |
| The groups, their bundles, slice sets and squad counts | row |
| Each group's squads take the group's objective; a player in its volume (monitor) opens it | inferred from row names |
| Placing a group on a player or after ${WAIT} seconds; a group with no monitor row only after the wait | ours |
| Placing a group again once every squad has been reported dead for ${RETURN} seconds (a group with a monitor row: and no player is in its volume) | ours |
| ${WAIT} and ${RETURN} seconds (no row names a count or a time; the \`_respawn_timer\` rows carry no value) | open value (ours) |
| Firing areas, squad groups, dropships and their paths, respawn timer rows | not written |

The return needs the client's own squad reports (\`held_down\`): the activity host passes each member's udt 6 squad and
monitor counts to the instance's ambient run.

## Written

| Slice set | Bundle | Groups and their squads | Squads |
| --- | --- | --- | --- |
${bundles.filter((b) => b.groups.length).map(row).join("\n")}

## Left out

${loose} squads with no group (no objective of their own: mission, strike and public-event squads), ${others} other squads of
the written groups (dropships), and:

| Slice set | Group | Squads | Why |
| --- | --- | --- | --- |
${out.join("\n") || "| | none | | |"}

Checked offline only (\`tools/script-host/test/ambient_cosmo.test.mjs\`). Nothing here is seen in the game yet.
`;
}

export function ambient() {
  const stats = {};
  for (const [world, place] of Object.entries(AMBIENT_WORLDS)) {
    const j = new World(world).j;
    const base = path.join(OUT, world);
    const root = path.join(base, "es", world);
    const put = (file, text) => {
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, text);
    };
    fs.rmSync(path.join(base, "es"), { recursive: true, force: true });
    const classes = new Map();
    const bundles = [];
    for (const b of j.bundles) {
      const id = b.bundle >>> 0;
      const regions = j.slices.filter((s) => s.bundles.some((x) => x >>> 0 === id)).map((s) => s.slice_set);
      const found = { ...groupsOf(b), regions, hex: id.toString(16).padStart(8, "0") };
      if (!found.groups.length && !found.excluded.length && !found.loose) continue;
      bundles.push(found);
      if (!found.groups.length) continue;
      for (const g of found.groups) classes.set(kind(world, g), classText(world, g));
      put(path.join(root, world, `bundle_${found.hex}.es`), bundleText(world, place, id, found.groups, regions));
    }
    bundles.sort((a, b) => a.regions[0] - b.regions[0]);
    for (const [name, text] of classes) put(path.join(root, `${name}.esu`), text);
    put(path.join(root, `${world}.es`), rootText(world, place));
    put(path.join(base, "README.md"), readme(world, place, bundles));
    const groups = bundles.flatMap((b) => b.groups);
    stats[world] = {
      regions: new Set(bundles.filter((b) => b.groups.length).flatMap((b) => b.regions)).size,
      groups: groups.length,
      squads: groups.reduce((n, g) => n + g.squads, 0),
      excludedGroups: bundles.reduce((n, b) => n + b.excluded.length, 0),
      looseSquads: bundles.reduce((n, b) => n + b.loose, 0),
    };
  }
  return stats;
}

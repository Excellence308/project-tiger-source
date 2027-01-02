// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The ambient worlds (the ones a public instance runs, D1_AH_PUBLIC_AMBIENT): every bundle's squad groups, written from
// the rows of the content export. A group is `<group>._squad[..]` with its own `<group>._objective` and, mostly, a
// monitor over a volume. Most groups have two kinds of places: where they stand as the area loads, and a door, cave or ledge for whoever
// comes later (the squad definition's spawn volumes, client 0x179fb0). place() takes the first, respawn() the second: so a group is placed
// as its area loads, and from then on it respawns. No row gives a wait or a count, so WAIT and RETURN are ours. Written with fs, not the strike
// builder's write(): its arming rules are for mission scripts.
import fs from "node:fs";
import path from "node:path";
import { fnv1 } from "../strike-gen/h.mjs";
import { HDR, OUT, World, comment } from "../strike-gen/lib.mjs";
import { FADES, FADING, eventBundles, eventFiles, isWritten } from "./events.mjs";
import { invasionFiles, isInvasion } from "./invasions.mjs";

export const WAIT = 20; // open value (ours): seconds a transport waits for a player before it comes anyway
export const STAY = 5; // open value (ours): so many squads, about a dozen enemies, stay where a public event is on
// Seconds a whole group stays dead before it is placed again. Project Golden Age's notes have 10 s for the game's own waves of this kind;
// that every group of these areas takes as long is ours. A player near it doesn't stop it: who stays would be left with an empty area.
export const RETURN = 10;
// So many enemies of an area's groups stand at a time; a group with a player near comes all the same. The game has 40 enemies out at
// a time, the dead that still lie there among them, and takes those away first when there are too many; 26 leaves them room: both
// from Project Golden Age, which saw it in the running game.
// shortcut: a group that comes to a player doesn't send another away; do that if an area is still full in the game.
export const FIELD = 26;

export const AMBIENT_WORLDS = {
  ambient_cosmo: "the Cosmodrome",
  ambient_moon: "the Moon",
  ambient_venus: "Venus",
  ambient_mars: "Mars",
  ambient_hiveship: "the Dreadnaught",
  ambient_cosmo_plaguelands: "the Plaguelands",
};

// The groups a transport brings, by world, bundle and name: `<group>._dropship_squad` with its `__pilot`, mostly with a way in
// and one out (`_dropship_entry_path`, `_dropship_exit_path`). Read from the content: which transport the squad is, and the
// last marker of each way (0: one place only, over which the transport stands).
const [SKIFF, HARVESTER, TOMB_SHIP, CLOUD] = ["skiff", "harvester", "tomb_ship", "cloud"];
const by = (transport, ways) => Object.fromEntries(Object.entries(ways).map(([g, [enter, exit]]) => [g, { transport, enter, exit }]));
const clouds = (...groups) => by(CLOUD, Object.fromEntries(groups.map((g) => [g, [0, 0]])));
const SHIPS = {
  ambient_cosmo: by(SKIFF, {
    amb_dropship_crashedship_1: [1, 1], amb_dropship_hangar_1: [1, 1], amb_dropship_shack_1: [1, 1],
    amb_dropship_crossroads: [2, 1], amb_dropship_patrol_tank_yard: [4, 1],
  }),
  ambient_moon: {
    ...by(SKIFF, { pf_dropship_ledge: [0, 0], pf_dropship_village: [1, 2], sp_dropship_tower: [1, 1] }),
    ...by(TOMB_SHIP, { pf_dropship_henge: [0, 0] }),
  },
  ambient_venus: {
    ...by(SKIFF, { dropship_entrance: [3, 3], dropship_outpost: [2, 1], dropship_fallen_center_hill: [7, 2], dropship_fallen_cliff_ruins: [6, 2] }),
    ...clouds("vex_dropship_middle_support", "vex_dropship_cliff_support", "vex_dropship_gate_steps", "vexcloud_bridge_ambient",
      "vexcloud_bridge_guardians", "vexcloud_hydra_bridge"),
  },
  ambient_mars: {
    ...by(HARVESTER, {
      pf_encounter_dropship_bunker: [2, 3], pf_dropship_cmd_a: [0, 0], pf_dropship_cmd_c: [0, 0], pf_dropship_dunes_cabal: [0, 0],
      pf_dropship_trenchmid: [0, 0], sp_dropship_grotto: [0, 0], sp_dropship_lz_east: [0, 0], sp_dropship_lz_path: [0, 0], sp_dropship_lz_west: [0, 0],
    }),
    ...clouds("cloud_d_dropship_encounter", "pf_cloud_dunes_vex", "pf_cloud_pressure_a", "pf_cloud_pressure_b", "pf_cloud_pressure_c",
      "scp_vexcloud_gate"),
  },
};
// The way a ship comes and goes by itself, before and after its path: the "dropship" ability's names, as the 56578 reference
// gives them to a Skiff over a path (the accelerator's west ship, the landing's), to one with a single place (the
// accelerator's second east ship) and to a Hive ship (moon_ship.mjs). A Harvester's own content has the same names as a Skiff's.
const MOVES = {
  [SKIFF]: { path: ["enter_45", "exit_25"], place: ["enter_45_stop", "0x63C56F3B"], doors: true },
  [TOMB_SHIP]: { place: ["enter_1", "exit_1"] },
  [HARVESTER]: { path: ["enter_45", "exit_25"], place: ["enter_45_stop", "0x63C56F3B"] },
};
export const FLIGHT = 40; // open value (ours): the longest wait for a ship's orders to end; the longest way is 18 s
export const DROP = 12; // open value (ours, carriers.mjs): the longest wait for a transport to let its squad out
export const APART = 15; // open value (ours): each of an area's transports waits this much longer than the one before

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
export function groupsOf(bundle, world) {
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
    const ship = members.includes("_dropship_squad") ? SHIPS[world]?.[name] : undefined;
    const bodies = bundle.rows.filter((r) => r.typeId === 1 && squads.some((q) => r.name === `${name}.${q}`)).flatMap((r) => r.cells).reduce((a, n) => a + n, 0);
    groups.push({ name, bodies, squads: squads.length, single, watched, ship, transport: members.includes("_dropship_squad"), others: members.length - squads.length - (ship ? 1 : 0) });
  }
  return { groups, excluded, loose };
}

// A public area's patrol beacons: rows `patrol_beacons[0..]`, one array.
export function beaconsOf(bundle) {
  const found = bundle.rows.filter((r) => r.typeId === 4 && /^patrol_beacons\[\d+\]$/.test(r.name ?? "")).map((r) => r.name);
  if (!found.every((_, i) => found.includes(`patrol_beacons[${i}]`))) throw new Error("gap in patrol_beacons");
  return found.length;
}

const way = ({ transport, enter, exit }) => (transport === CLOUD ? "" : enter || exit ? `_${enter}_${exit}` : "_place");
const kind = (world, g) => `${world}_group_${g.single ? "single" : g.squads}${g.watched ? "" : "_unwatched"}${g.ship ? `_${g.ship.transport}${way(g.ship)}` : ""}`;

const HEAD = (file) => `${HDR}#\n# ${file}\n#\n`;
const LABELS = `Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts. Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours: placed as the area loads (a transport comes on a player or after ${WAIT} s), and back at its later places once the whole group has been dead ${RETURN} s, also with a player near. Open: both numbers. Not Bungie's script.`;

// A group's transport: its rows, and start(), which returns when it is gone.
function shipText(g, room) {
  const { transport, enter, exit } = g.ship;
  const drop = (squad) => `_dropship_squad__pilot.drop_squad(${squad})`;
  const wait = `sleep_until_timeout(not _dropship_squad__pilot.is_dropping(), ${DROP})`;
  if (transport === CLOUD) {
    return { rows: "squad_member _dropship_squad__pilot\n", text: `
# A Vex cloud: it stands, lets one squad out after the other, and goes.
def start():
${room ? "    away = false\n" : ""}    _dropship_squad__pilot.place()
    sleep(1)
${g.single ? `    ${drop("_squad")}\n    ${wait}` : `    for sq in _squad:\n        ${drop("sq")}\n        ${wait}`}
    sleep(1)
    _dropship_squad__pilot.remove()
` };
  }
  const { path: over, place, doors } = MOVES[transport];
  const [comes, goes] = enter || exit ? over : place;
  const hops = (set, from, last, stop) => Array.from({ length: Math.max(0, last - from + 1) }, (_, i) => `    move_to(${set}, ${from + i}, ${stop && from + i === last})\n`).join("");
  const gone = room ? `    if away:  # a public event came in between
        _dropship_squad__pilot.remove()
        return
` : "";
  return { rows: "squad_member _dropship_squad__pilot\ncontrol_point_set _dropship_entry_path\ncontrol_point_set _dropship_exit_path\n", text: `
command_script cs_ship_comes():
    snap_to(_dropship_entry_path, 0)
${comes ? `    ability("dropship", "${comes}")\n` : ""}${hops("_dropship_entry_path", 1, enter, true)}${doors ? '    set_channel_scalar("doors", 1)\n' : ""}
command_script cs_ship_goes():
${doors ? '    set_channel_scalar("doors", 0)\n' : ""}${hops("_dropship_exit_path", 0, exit, false)}${goes ? `    ability("dropship", "${goes}")\n` : ""}
def ship_is_flying():
    return _dropship_squad__pilot.get_command_script_state() == e_command_script_state.executing

# The ship flies in, lets the squads out all at once and flies off.
def start():
${room ? "    away = false\n" : ""}    _dropship_squad__pilot.place()
    _dropship_squad__pilot.execute(cs_ship_comes())
    sleep(2)
    sleep_until_timeout(not ship_is_flying(), ${FLIGHT})
${gone}${g.single ? `    ${drop("_squad")}` : `    for sq in _squad:\n        ${drop("sq")}`}
    sleep(2)
    ${wait}
    sleep(2)
    _dropship_squad__pilot.execute(cs_ship_goes())
    sleep(2)
    sleep_until_timeout(not ship_is_flying(), ${FLIGHT})
    _dropship_squad__pilot.remove()
` };
}

// `room`: the world has public events, which its groups make room for (bundleText()).
function classText(world, g, room) {
  const each = (line) => (g.single ? `    ${line("_squad")}` : `    for sq in _squad:\n        ${line("sq")}`);
  const dead = g.single
    ? `    if not _squad.held_down(${RETURN}):\n        return false`
    : `    for sq in _squad:\n        if not sq.held_down(${RETURN}):\n            return false`;
  const cls = kind(world, g);
  const ship = g.ship && shipText(g, room);
  const start = ship?.text ?? `
# later: after the area has loaded, somebody may be looking, so they come in by the door the content has for it.
def start(later):
${room ? "    away = false\n" : ""}${each((s) => [`${s}.remove()  # a dead squad asked for again as it was sends the game nothing`, "if later:", `    ${s}.respawn()`, "else:", `    ${s}.place()`].join(g.single ? "\n    " : "\n        "))}
`;
  const what = ship ? ` Its transport brings it (._dropship_squad, its pilot${ship.rows.includes("_path") ? ", ._dropship_entry_path, ._dropship_exit_path" : ""}); which one it is and the markers of its ways are the content's, the seconds and the longest waits (${FLIGHT} s for a flight, ${DROP} s for the drop) are ours: open values.` : "";
  return `${HEAD(`es\\${world}\\${cls}.esu`)}${comment(`One ambient squad group (rows <group>._squad, ._objective${g.watched ? ", ._trigger_volume, ._player_monitor" : "; no monitor row"}).${what} ${LABELS}`)}

${g.single ? "squad _squad" : `static_array<squad, ${g.squads}> _squad`}
objective _objective
${g.watched ? "trigger_volume _trigger_volume\nplayer_monitor _player_monitor bind(_trigger_volume)\n" : ""}${ship?.rows ?? ""}${room ? "bool away = false  # it made room for a public event\n" : ""}
def arm():
${each((s) => `${s}.set_objective(_objective)`)}

def reached():
    return ${g.watched ? "_player_monitor.test_any_inside()" : "false"}
${start}${room ? `
def size():
    return ${g.squads}

def leaves():
    away = true
${each((s) => `${s}.activate_temperament("${FADES}")`)}

def is_gone():
    if away:
${each((s) => `${s}.remove()\n${g.single ? "    " : "        "}${s}.deactivate_temperament("${FADES}")`).replace(/^/gm, "    ")}
` : ""}
def back():
${room ? "    if away:\n        return true\n" : ""}${dead}
    return true
`;
}

const each = (n, line) => Array.from({ length: n }, (_, i) => line(i)).join("\n");
const beaconText = (n) => `static_array<object, ${n}> patrol_beacons

@startup()
script sc_patrol_beacons():
${each(n, (i) => `    patrol_beacons[${i}].create()`)}
`;
const BEACONS = "The beacons are there from the start, as the original's were in recorded missions of these areas (act_mars_m01_valley). They are the posts alone: what a player uses at one is the patrol's own (patrol_*).";

function bundleText(world, place, id, groups, regions, beacons, room) {
  const hex = id.toString(16).padStart(8, "0");
  const ships = groups.filter((g) => g.ship);
  const wait = (g) => WAIT + APART * ships.indexOf(g);
  const full = groups.reduce((n, g) => n + g.bodies, 0) > FIELD;
  const comes = (g, pad) => {
    const n = Math.min(g.bodies, FIELD);
    return full ? `${pad}sleep_until(${room ? "not held and " : ""}(${g.name}.reached() or out <= ${FIELD - n}))\n${pad}out = out + ${n}\n` : "";
  };
  // Who has to wait for room, or for the end of an event, comes later than the area.
  const waits = (g) => [full && `out > ${FIELD - Math.min(g.bodies, FIELD)}`, room && "held"].filter(Boolean).join(" or ") || "false";
  const scripts = groups.map((g) => `script sc_${g.name}():
${g.ship ? `    sleep_until_timeout(${g.name}.reached(), ${wait(g)})  # open value, ours` : `    later = ${waits(g)}`}
${full ? comes(g, "    ") : room ? "    if held:\n        sleep_until(not held)\n" : ""}    ${g.name}.start(${g.ship ? "" : "later"})
    while true:
        sleep_until(${room ? "not held and " : ""}${g.name}.back())  # dead ${RETURN} s (open value, ours)
${full ? `        out = out - ${Math.min(g.bodies, FIELD)}\n` : ""}${comes(g, "        ")}        ${g.name}.start(${g.ship ? "" : "true"})
`);
  return `${HEAD(`es\\${world}\\${world}\\bundle_${hex}.es`)}${comment(`${place[0].toUpperCase()}${place.slice(1)}, slice set ${regions.join(", ")}: ambient bundle 0x${hex}, ${groups.length} groups, ${groups.reduce((n, g) => n + g.squads, 0)} squads${beacons ? `, ${beacons} patrol beacons` : ""}. ${LABELS}${beacons ? ` ${BEACONS}` : ""}`)}

@activity_bundle(0x${hex})
${groups.map((g) => `${kind(world, g)} ${g.name}`).join("\n")}
${beacons ? beaconText(beacons) : ""}${full ? `int out = 0  # enemies of the groups that stand: no more than ${FIELD}, but for a group with a player near (Project Golden Age's number)\n` : ""}${room ? `bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make ${STAY} squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [${groups.map((g) => g.name).join(", ")}]
    staying = 0
    for group in groups:
        if group.reached():
            staying = staying + group.size()
    for group in groups:
        if not group.reached():
            staying = staying + group.size()
            if staying > ${STAY}:
                group.leaves()
    making_room = true

# They fade away; whoever is still there then is taken away.
script sc_makes_room():
    while true:
        sleep_until(making_room)
        making_room = false
        sleep(${FADING})
        for group in [${groups.map((g) => g.name).join(", ")}]:
            group.is_gone()

def event_is_over():
    held = false
` : ""}
@startup()
script sc_ambient():
${groups.map((g) => `    ${g.name}.arm()`).join("\n")}
${groups.map((g) => `    sc_${g.name}.wake()`).join("\n")}${room ? "\n    sc_makes_room.wake()" : ""}

${scripts.join("\n")}`;
}

function rootText(world, place) {
  return `${HEAD(`es\\${world}\\${world}.es`)}${comment(`The ambient world of ${place}, run by a public instance when D1_AH_PUBLIC_AMBIENT is on (public_host.rs ambient_world_of). The root starts nothing and has no phases: each bundle file beside this one starts itself. Generated; not Bungie's script.`)}

@activity("${world}")
`;
}

// Worlds whose enemies a tester saw in the game.
const SEEN = ["ambient_cosmo", "ambient_moon", "ambient_venus", "ambient_mars"];
const seen = (world) =>
  SEEN.includes(world)
    ? "Checked offline (`tools/script-host/test/ambient_cosmo.test.mjs`) and seen in the game on 24 December 2026, by one player on This PC\n([notes](../../../../notes/ps4-56578-patrol-enemies-2026-12-24.md))."
    : "Checked offline only (`tools/script-host/test/ambient_cosmo.test.mjs`). Nothing here is seen in the game yet.";

function readme(world, place, bundles) {
  const count = (b) => b.groups.reduce((n, g) => n + g.squads, 0);
  const row = (b) => `| ${b.regions.join(", ")} | \`0x${b.hex}\` | ${b.groups.map((g) => `${g.name} ${g.squads}`).join(", ")} | ${count(b)} | ${b.beacons} |`;
  const out = bundles.flatMap((b) => b.excluded.map((x) => `| ${b.regions.join(", ")} | ${x.name} | ${x.squads} | ${isWritten(world, b.hex, x.name) ? "a public event: written, in the bundle's own script (events.mjs)" : isInvasion(world, b.hex, x.name) ? "the Taken's invasion: written, in the bundle's own script (invasions.mjs)" : x.why} |`));
  const loose = bundles.reduce((n, b) => n + b.loose, 0);
  const others = bundles.reduce((n, b) => n + b.groups.reduce((m, g) => m + g.others, 0), 0);
  const all = bundles.flatMap((b) => b.groups);
  const ships = all.filter((g) => g.ship).map((g) => g.name);
  const unwritten = all.filter((g) => !g.ship && g.transport).map((g) => g.name);
  return `<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ${world}

Ambient squads of ${place} (world \`${world}\`), generated by \`tools/script-host/tools/story-gen/ambient.mjs\` from the
row names of the content export. It is not Bungie's script.

A run starts in every region: one without a recorded public list has the list the host makes from the world tables (\`add_unrecorded\`).

| What | Label |
| --- | --- |
| The groups, their bundles, slice sets and squad counts | row |
| Each group's squads take the group's objective; a player in its volume (monitor) opens it | inferred from row names |
| Placing a group as its area loads, at the places the content has for that | place: content (the squad definition's spawn volumes); when: ours |
| Bringing a group back once every squad has been reported dead for ${RETURN} seconds, also with a player near, at the door, cave or ledge the content has for later enemies | place: content; when: ours, after the 10 seconds Project Golden Age's notes have for the game's own waves |
| ${RETURN} seconds${ships.length ? `, and ${WAIT} for a transport` : ""} (no row names a count or a time; the \`_respawn_timer\` rows carry no value) | open value (ours) |
${eventBundles(world).length ? `| While a public event is on, the groups with a player near them stay, and of the others as many as make ${STAY} squads; the rest go, and nobody comes back before it is over | ours: the game has 40 enemies out at a time in an area (seen in the game), and the groups ask for more than that |\n` : ""}| The patrol beacons (\`patrol_beacons[..]\`), there from the start | row; the original created them so in recorded missions of these areas |
| No more than ${FIELD} enemies of an area's groups at a time, as the rows count them; a group with a player near comes all the same, the others wait until some have fallen | the number is Project Golden Age's: the game has 40 enemies out at a time, its dead among them |
| A beacon's terminal, what a player uses at the post | not here: the patrol's own world has it (\`patrol_*\`) |
${ships.length ? `| Which groups a transport brings (${ships.join(", ")}), and its way in and out | row and content (\`_dropship_squad\`, \`_dropship_entry_path\`, \`_dropship_exit_path\`) |
| When it comes (on a player or after ${WAIT} seconds, each transport of an area ${APART} seconds after the one before when nobody is near), how long it waits | ours |
` : ""}| Firing areas, squad groups, ${unwritten.length ? `the transports of ${unwritten.join(", ")}` : "other dropships"}, respawn timer rows | not written |

The return needs the client's own squad reports (\`held_down\`): the activity host passes each member's udt 6 squad and
monitor counts to the instance's ambient run.

## Written

| Slice set | Bundle | Groups and their squads | Squads | Beacons |
| --- | --- | --- | --- | --- |
${bundles.filter((b) => b.groups.length).map(row).join("\n")}

## Left out

${loose} squads with no group (no objective of their own: mission, strike and public-event squads), ${others} other squads of
the written groups (dropships), and:

| Slice set | Group | Squads | Why |
| --- | --- | --- | --- |
${out.join("\n") || "| | none | | |"}

${seen(world)}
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
    const slicesOf = (hex) => j.slices.filter((s) => s.bundles.some((x) => x >>> 0 === parseInt(hex, 16))).map((s) => s.slice_set);
    const events = eventBundles(world);
    const shares = (hexes, regions) => hexes.some((hex) => slicesOf(hex).some((s) => regions.includes(s)));
    const classes = new Map();
    const bundles = [];
    for (const b of j.bundles) {
      const id = b.bundle >>> 0;
      const regions = j.slices.filter((s) => s.bundles.some((x) => x >>> 0 === id)).map((s) => s.slice_set);
      const found = { ...groupsOf(b, world), beacons: beaconsOf(b), regions, hex: id.toString(16).padStart(8, "0") };
      if (!found.groups.length && !found.excluded.length && !found.loose) continue;
      bundles.push(found);
      if (!found.groups.length) continue;
      for (const g of found.groups) classes.set(kind(world, g), classText(world, g, events.length > 0));
      put(path.join(root, world, `bundle_${found.hex}.es`), bundleText(world, place, id, found.groups, regions, found.beacons, shares(events, regions)));
    }
    bundles.sort((a, b) => a.regions[0] - b.regions[0]);
    for (const [name, text] of classes) put(path.join(root, `${name}.esu`), text);
    put(path.join(root, `${world}.es`), rootText(world, place));
    const regionsOf = (hex) => bundles.find((b) => b.hex === hex).regions;
    const patrolOf = (hex) => bundles.filter((b) => b.groups.length && shares([hex], b.regions)).map((b) => b.hex);
    for (const [file, text] of [...eventFiles(world, place, regionsOf, patrolOf), ...invasionFiles(world, place, regionsOf)]) put(path.join(root, file), text);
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

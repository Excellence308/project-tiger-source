// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The wait on a squad that the generated scripts share (strike-gen's squads_dead() / fight() and every generator that builds on them).
// The pinned rule, one implementation:
//   - A squad is fallen only when the client reported it alive (was_reported_alive(): a count above 0 for this placement, true for
//     good once it was) and its count (alive_count(), or count_at_firing_area()) has read 0 for HOLD seconds (held_down(): a host read of the client's own
//     reports; a reading above 0 starts the hold again). A squad reported alive has no cap.
//   - A squad the client has not reported alive (no report, or only a 0) NEVER_REPORTED seconds after ITS OWN placement is carried on:
//     the wait ends with one script line naming it, never earlier, never for a squad that is not placed, never twice. A new placement
//     (a hard wipe and a place() again) starts the NEVER_REPORTED seconds again. BUT no squad is carried on in a world until the client
//     has reported at least one squad alive in this world (reports_flowing(): proof that reports reach the host); until then every wait
//     holds and one line per LOG_EVERY seconds says so.
//   - A squad is NEVER carried on when it is a boss (bossTest()) or in the last kill wait before the world's end (finalSquads()): the
//     script says what it waits for every LOG_EVERY seconds.
//   - A squad whose members are all transport archetypes (transportTest(): dropship, pilot, skiff, cloud) is not waited on: it is
//     placed as before, never held by a wait, and the script says so once. A squad with no member archetype in the export is not
//     tracked: it keeps the plain count (released at once, as before).
//   - Every wait writes a line when it starts and one naming what released it. ${idleWorlds.has(world) ? `No clock ends a fight in which something still happens; the idle release above (${OV.idle} s, ${OV.idleLast} s with one body left) is the one time limit on a squad.` : "No clock completes a mission or an objective."}
// Every number here is an open value of ours, and so is the whole carry-on: nothing in the 56578 data says how the original handled a
// squad the client never senses.
//
// How it is built: one class per world (<world>_squadwait.esu) holds the state of ONE squad and the rule; a bundle declares one
// instance per squad it waits on (squads named in its squads_dead() / fight() lists) and one thread, carry_clock, that lets every
// instance look at its squad once a second. The helpers squads_dead() and place_group() keep their names and arguments.
import fs from "node:fs";
import path from "node:path";
import { fnv1 } from "./h.mjs";
import { HDR, OUT, comment } from "./lib.mjs";

export const OV = {
  hold: 3, // s (open value, ours; the Sword of Crota ogre's pattern): a count at 0 must hold this long (a squad spawned in stages dips to 0)
  neverReported: 60, // s (open value, ours): how long after its placement a squad the client has not reported alive is waited on
  idle: 180, // s (open value, ours): a fight that had a clock before goes on once nothing in it changed for this long
  idleLast: 240, // s (open value, ours) with one body left: 600 until a player gave up on a sniper on a ledge after 210 (27 December)
  logEvery: 60, // s (open value, ours): how often a wait that is still holding (a standing squad, a boss never seen, no reports yet) writes a line
};

// act_venus_m01_engineering keeps its own implementation of the wait (PR #1055: it waits on what the original waits on and says so); the
// shared rule does not touch it.
export const EXEMPT_WORLDS = new Set(["act_venus_m01_engineering"]);
// The raids have no idle release at all: their waits stay as they are without it (ours). Not EXEMPT_WORLDS, which drops the whole
// shared wait and would change them.
export const NO_IDLE_WORLDS = new Set(["venus_raid_1", "moon_raid_1", "raid_epiphany", "raid_promise"]);

export const className = (world) => `${world}_squadwait`;

// The members of a transport squad, by archetype: the export names a member by the FNV-1 hash of its archetype's name, and the hash of these
// four plain words is what the dropship squads (sq_*_dropship*, <prefab>._dropship_squad), their pilots (sq_*_pilot), skiffs and clouds carry.
// Ours: the live captures (51539) show these squads never reach a terminal state in the original (Queen's Ransom's cloud squads and
// sq_boss_skiff01/02 cycle their members and never end; Enemy of My Enemy's sq_cabal_dropship; Ishtar Collective's vex clouds) and some were
// never placed there (Ishtar Collective sq_fallen_dropship1/2, The Coming War's dropship_squad, Fear of the Pact's sq_ds_fallen_entrance01).
export const TRANSPORT_ARCHETYPES = Object.freeze(["dropship", "pilot", "skiff", "cloud"]);
// The archetype of the Vex clouds of The Buried City and A Rising Tide, whose name is not known: the eight squads of the export that have it
// are all named *cloud*, one member each. The client never reports them gone after their drop (hosted sessions, 22 December 2026): the
// station fight of A Rising Tide waited for its cloud forever.
const VEX_CLOUD = 0xf4ade490;
const TRANSPORT_HASHES = new Set([...TRANSPORT_ARCHETYPES.map((n) => fnv1(n)), VEX_CLOUD]);
const TRANSPORT_VEHICLES = new Set([...["dropship", "skiff", "cloud"].map((n) => fnv1(n)), VEX_CLOUD]);

// A transport squad: it has members, every one is a transport archetype, and the squad is a vehicle: its archetypes include a dropship, a skiff
// or a cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester. `pilot` alone is not enough (a pike rider is an enemy that is
// killed). Whatever the archetype, a name with pike, tank, cyclops, boss, minion or anchor is never a transport (no evidence that those are
// not waited on in the original); the exceptions are a name that holds cloud, and a boss squad that is a skiff (sq_boss_skiff01/02, shown cycling in the capture) or, ours by
// the same reading, a dropship (King of the Mountain's sq_boss_dropship_1 to _4, whose only member is the pilot).
export const transportTest = () => (row) => {
  if (!row || (row.memberNames ?? []).length === 0 || !row.memberNames.every((h) => TRANSPORT_HASHES.has(h >>> 0))) return false;
  const name = row.name.split(".").pop();
  // a cloud is the Vex's transport whatever it brings (sq_cloud_minions): a hosted run of 27 December 2026 has it reported standing and never
  // gone, and the last fight of The Black Garden waited for it
  if (/cloud/i.test(name)) return true;
  // a Harvester is the Cabal's dropship, and its only member is the pilot: sq_harvester_tank is the one that brings the tank
  if ((/pike|tank|cyclops|minion|anchor/i.test(name) && !/harvester/i.test(name)) || (/boss/i.test(name) && !/skiff|dropship/i.test(name))) return false; // sq_boss_skiff01/02: the capture shows their members cycling
  return row.memberNames.some((h) => TRANSPORT_VEHICLES.has(h >>> 0)) || /dropship|drop|skiff|cutter|hawk|cloud|harvester/i.test(name);
};

// A squad the rules track at all: it has at least one member archetype in the export. A squad without any (a spawn owner, an empty set) keeps the
// plain count and is released at once, as before.
export const hasMembers = (row) => !!row && (row.memberNames ?? []).length > 0;

// A boss: the squad row is ONE member (the export's memberNames holds one archetype) and the row's own name ends in boss (sq_boss,
// boss_squad, sq_miniboss, sq_x_mboss01) and holds none of cloud, trash, add, minion or wave (what comes with a boss, not the boss). Ours.
// The export carries no boss flag. A boss this misses is still never carried on when it is in the world's last kill wait (finalSquads()).
export function bossTest() {
  return (row) => {
    if (!row || (row.memberNames ?? []).length !== 1) return false;
    const name = row.name.split(".").pop();
    return /(^|_)(mini|m)?(boss|ultra)(_squad)?\d*$/i.test(name) && !/cloud|trash|add|minion|wave/i.test(name);
  };
}

// Named targets: squads that are the subject of a "kill X" step of their own (a named boss with a health bar) and are not the world's last fight.
// Ours, from footage of the original (order and presence only); the export has no boss flag and no structural rule found them without taking
// in a room's lone squads (a rule "the only squad of a kill wait, one archetype" would add some 80 squads across 25 worlds: swarms, anchors,
// hydras, turrets), so the list is explicit: world -> squads.
export const NAMED_TARGETS = {
  mission_darksnow: ["taken_knight_squad"], // Syrok, Word of Oryx: "Survive the attack" ends when it dies
  cosmo_portal_1: ["sq_tank"], // the Devil Walker, The Devils' Lair: its phase ends when it dies
  mars_portal_3: ["wave_boss._squad[0]"], // the Undying Mind's lower garden: the last wave, a boss by its name
  mission_omen: ["_sq_echo"], // the echo of the last fight, a named mini-boss
  // by name and the objective they close (ours, from review)
  mars_portal_1: ["sq_gate04_flayer3"], // the last boss
  mars_portal_1_com01: ["sq_gate04_flayer3", "sq_atrium_named_major"],
  // several bodies under a named squad that may be a boss: held, as before (ours)
  strike_reliquary: ["sq_mind_a_fodder_1_named"],
  mars_portal_3_com01: ["sq_int_named"],
  mars_portal_2_com01: ["sq_tank_taken_middle_center_hold_named"],
  mission_hound: ["hound_trenches_reinforce_captain_squad"],
  quest_nightcrawler: ["captain_squad"],
  quest_safari: ["sq_cap_right", "sq_intro_cap"],
};

// A squad of the last fight that is itself a boss, a tank or a named mini-boss by its name (bossTest() asks for one member too, and
// several bosses of a last fight have more). Never released; every other squad of a last fight goes on once the fight is idle. Ours.
export function bossName(ref) {
  const name = ref.replace(/\[\d+\]$/, "").replace(/\._squad$/, "");
  // named bosses and targets whose row names say neither boss nor ultra (ours, read from the names)
  if (/^(sq_sepiks_final|deadking_squad|goliath_squad|kraken_squad|sq_skolas|sq_inconcievable|vip_fallen_major|sq_vip)$/.test(name)) return true;
  if (/(^|_)(mini_?|m|final)?(boss|ultra)(_taken)?(_squads?)?(_?\d+)?$|final_ogre|^sq_tank$/i.test(name)) return !/cloud|trash|minion|(^|_)add(_|$)/i.test(name);
  return /^(sq_)?ultra_(?!add)|^sq_boss_(devils|kings|qodron|valik|wolves)$|^boss_(shadow|quest)_squad$/i.test(name);
}

// How a slot is held: { mode: "transport" | "never" | "plain", why }. finals: the set of refs in the world's last kill wait; named: the refs of the
// world's NAMED_TARGETS.
// Ordinary squads whose wait stays pure all the same: the guards of The Devils' Lair, after whom Sepiks comes. Idle guards let the boss
// appear with nobody there (a player report and the lab's run of 26 December).
export const PURE_WAITS = { cosmo_portal_1: [1, 2, 3, 4].map((i) => `sq_bossbattle_fallen0${i}`) };

// A squad the content declares with one member (cells; the script's rows do not carry the count). By name, for the hand-kept scripts:
// any row of that name with one member counts. Such a squad is never let go, since it may be a target; a sniper is none, and
// one on a ledge nobody looks at held a strike's last room for good (27 December).
export const isLone = (row) => row?.cells?.reduce((a, b) => a + Number(b), 0) === 1 && !/sniper/i.test(row.name ?? "");
const loneNames = new Map(); // world -> { lone, all }
export function loneSquad(world, label) {
  if (!loneNames.has(world)) {
    // (the arena levels have no export of their own: their generator reads the rows of the slot instead)
    const file = path.join(process.env.D1_BUNDLES_DIR ?? "", `${world}.json`);
    const rows = fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, "utf8")).bundles.flatMap((x) => x.rows) : [];
    loneNames.set(world, { lone: rows.filter(isLone).map((row) => row.name), all: rows.filter((row) => row.cells).map((row) => row.name) });
  }
  // the whole name, or its tail after a "."; a script's label may name its bundle first (a prefab's "x._squad[0]" is never cut short)
  const name = label.replace(/^(?:enc|bundle)_\w+\./, "");
  const { lone, all } = loneNames.get(world);
  const is = (tail) => (n) => n === tail || n.endsWith(`.${tail}`);
  const head = name.slice(0, name.indexOf(".") + 1);
  if (!head || all.some((n) => n.startsWith(head) || n.includes(`.${head}`))) return lone.some(is(name));
  // the label names a prefab's class, the content its instances: one instance with a lone squad of that name is enough to hold it
  return lone.some(is(name.slice(head.length)));
}

export function slotMode(slot, finals, named, isBoss = bossTest(), isTransport = transportTest()) {
  if (isTransport(slot.row)) return { mode: "transport", why: "a transport" };
  // a squad that refills (by its name) is carried on like any other, and no wait on it is left without an end (the script's own limit): ours
  if (/infinite|respawn|endless|refill/i.test(slot.row?.name ?? "")) return { mode: "plain", why: "", late: true };
  // held: a boss, a tank or a named mini-boss, which no idle time releases. late: every other squad whose wait goes on once the whole
  // fight is idle (ours)
  const held = isBoss(slot.row) || (named?.includes(slot.ref) ?? false) || bossName(slot.ref);
  if (finals?.has(slot.ref)) return { mode: "never", why: "in the last fight of this world, before its end", late: !held };
  if (isBoss(slot.row)) return { mode: "never", why: "a boss" };
  if (named?.includes(slot.ref)) return { mode: "never", why: "a named boss with a kill step of its own" };
  return { mode: "plain", why: "", late: !held };
}

// how long nothing changed in one squad, counted only while the game's reports reach the host
const STILL = `    # ours: a loss, a new body and a new placement all change one of the two counts. The time starts over after a pause of this script
    # (nobody was in the area: was_away()) and while a player is down: the host does not say who is where, so only a party that is all up is
    # sure to have a living player in the area.
    away = sq.was_away()
    if not sq.everyone_standing():
        away = true
    now = sq.alive_count() * 1000 + sq.count_at_firing_area()
    if away or now != last or not sq.reports_flowing():
        last = now
        still = 0
    else:
        still = still + 1
`;
const STILL_FOR = `# -1: not placed, so it says nothing about the fight
def still_for():
    if not placed:
        return -1
    return still

# an ordinary squad of the last fight, once the whole fight is idle: the waits on it end
def pending():
    return placed and waited and not done and not fell

# a squad of one member that the game has reported alive may be a boss or a tank under any name: held, in every wait (ours)
def give_up(label, sq, lone):
    if pending() and not (lone and sq.was_reported_alive()):
        done = true
        print("@WORLD@: nothing changed in this fight, going on without " + label)

`;

// A wait that may also end on an idle fight: squads_dead(a, b) written as squads_spent(a, b).
export const spent = (wait) => wait.replace(/^squads_dead\(/, "squads_spent(");

// The world's wait class, text of <world>_squadwait.esu.
export function waitClass(world, idle = idleWorlds.has(world)) {
  const IDLE_NOTE = idle ? ` In this world an ordinary fight that was ended by a clock before (squads_spent() and fight_idle(); never a boss or a tank) also goes on once nothing in it has changed for ${OV.idle} s: no loss, no new body, no new squad (ours); with one body left in the whole wait, ${OV.idleLast} s. The time starts over after nobody was in the squads' area (was_away(): the script's threads stand still then) and while a player is down.` : "";
  return `${HDR.trim()}
#
# es\\${world}\\${className(world)}.esu
#
${comment(`The wait on one squad, as the generated scripts of this world share it (ours: a stand-in, how long to wait on a squad the client never senses is not in the game's data). A squad counts as fallen only after the client reported it alive (was_reported_alive(): a count above 0 for this placement; the placed roster, which alive_count() answers until a report replaces it, does not count, and a 0 reported before the squad spawned is not a kill). It has then fallen when its reported count (alive_count()) has held at 0 for ${OV.hold} s (alive_count(), or count_at_firing_area() when a named member keeps the roster up; held_down(): the host measures it from the client's own reports, and a count above 0 in that time starts the ${OV.hold} s again). A squad reported alive has no cap. ${IDLE_NOTE} A squad the client has not reported alive ${OV.neverReported} s after ITS placement (never reported, or reported only at 0) is carried on: the wait ends and the script writes one line naming it, but only once the client has reported at least one squad alive in this world (reports_flowing()); until then every wait holds and a line says so every ${OV.logEvery} s. A squad that is not placed is never carried on, and a new placement (after a hard wipe) starts the ${OV.neverReported} s again. A boss, and a squad in the last kill wait before the world's end, is never carried on: the script says what it waits for every ${OV.logEvery} s. A transport squad (every member a dropship, pilot, skiff or cloud archetype, and a vehicle by archetype or name; transportTest()) is not waited on. Every wait writes a line when it starts and when it ends. The ${OV.hold} s, the ${OV.neverReported} s and the ${OV.logEvery} s are open values of ours. One instance per squad; the bundle's carry_clock thread calls observe() once a sleep(1), and the squad's age counts those steps, so it is carried on at the first step that makes more than ${OV.neverReported} of them (a step is at least a second, and the host stretches a sleep by up to a tick: never earlier than ${OV.neverReported} s after the placement).`)}

bool placed = false
bool done = false
bool waited = false
bool blocked = false
bool fell = false
bool told = false
int age = 0
int quiet = 0
${idle ? "int last = -1\nint still = 0\n" : ""}
def mark():
    placed = true
    done = false
    waited = false
    blocked = false
    fell = false
    age = 0
    quiet = 0
${idle ? "    last = -1\n    still = 0\n" : ""}
# A transport squad: never part of a wait (ours); the line is written once per run (a new placement does not write it again).
def skip(label):
    if not told:
        told = true
        print("${world}: " + label + " not waited on (transport)")
    return true

# One step of the squad's clock (once a second). It makes the hold visible to a wait (the wait is only looked at when a script variable it reads
# changes, and the 3 s pass without one). Returns true while the carry-on is held back because the game has reported no squad yet.
def observe(sq, label, never, why):
    blocked = false
    if not placed:
        if sq.was_reported_alive() or sq.alive_count() > 0:
            placed = true
            age = 0
            quiet = 0
        return false
${idle ? STILL : ""}    if done:
        return false
    if sq.was_reported_alive():
        age = 0
        if (sq.alive_count() == 0 or sq.count_at_firing_area() == 0) and sq.held_down(${OV.hold}):
            fell = true
    else:
        age = age + 1
        if age >= ${OV.neverReported + 1} and not never:
            if sq.reports_flowing():
                done = true
                print("${world}: the client never reported " + label + " alive within ${OV.neverReported} s of placing it, carrying on")
                return false
            blocked = true
    if waited:
        quiet = quiet + 1
        if quiet >= ${OV.logEvery}:
            quiet = 0
            if sq.was_reported_alive():
                print("${world}: " + label + " was reported alive and has not fallen yet (no cap in the shared wait)")
            elif never:
                print("${world}: " + label + " has not been reported alive yet (never carried on: " + why + "; the shared wait has no cap)")
    return blocked

${idle ? STILL_FOR.replace("@WORLD@", world) : ""}def gone(sq, label, never, why):
    if not waited:
        waited = true
        quiet = 0
${idle ? "        still = 0  # ours: the idle time of a squad counts from the first wait on it at the earliest\n" : ""}        if never:
            print("${world}: waiting for " + label + " to be reported alive and then fall (never carried on: " + why + ")")
        else:
            print("${world}: waiting for " + label + " to be reported alive and then fall (carried on if the client has not reported it alive ${OV.neverReported} s after its placement, once the game has reported a squad)")
    if done:
        return true
    if fell or (sq.was_reported_alive() and (sq.alive_count() == 0 or sq.count_at_firing_area() == 0) and sq.held_down(${OV.hold})):
        done = true
        print("${world}: " + label + " fell (reported alive, its count held at 0 for ${OV.hold} s)")
        return true
    return false
`;
}

// Splits "a, b[0], c" at the commas that are not inside brackets or parentheses.
export function splitTop(text) {
  const out = [];
  let depth = 0;
  let cur = "";
  for (const c of text) {
    if (c === "[" || c === "(") depth++;
    else if (c === "]" || c === ")") depth--;
    if (c === "," && depth === 0) { out.push(cur.trim()); cur = ""; } else cur += c;
  }
  if (cur.trim()) out.push(cur.trim());
  return out;
}

// The argument lists of every squads_dead(...) / group_dead(...) / fight(...) call in a script text: [[element, ...], ...] (one list per bracketed argument).
export function waitLists(text, calls = "squads_dead|group_dead|fight|squads_spent|fight_idle") {
  const lists = [];
  for (const m of text.matchAll(new RegExp(`\\b(?:${calls})\\(`, "g"))) {
    let i = m.index + m[0].length;
    let depth = 1;
    let inner = "";
    while (i < text.length && depth > 0) {
      const c = text[i];
      if (c === "(" || c === "[") depth++;
      else if (c === ")" || c === "]") depth--;
      if (depth > 0) inner += c;
      i++;
    }
    for (const arg of splitTop(inner)) if (arg.startsWith("[") && arg.endsWith("]")) lists.push(splitTop(arg.slice(1, -1)));
  }
  return lists;
}

// Squads a script text waits on: the elements of its squads_dead(), group_dead() and fight() lists, an array row expanded to its elements (`wave` to
// `wave[0]`, `wave[1]`...), an indexed element (`wave[0]`) as it is.
export function waitedSquads(text, arrays, calls) {
  const out = [];
  const seen = new Set();
  const add = (n) => { if (!seen.has(n)) { seen.add(n); out.push(n); } };
  for (const list of waitLists(text, calls)) {
    for (const n of list) {
      if (n === "squads") continue;
      const count = arrays.get(n);
      if (count !== undefined) for (let i = 0; i < count; i++) add(`${n}[${i}]`);
      else add(n);
    }
  }
  return out;
}

// The squads of the waits that may end on an idle fight: they are never "the last fight, never carried on".
export const idleSquads = (text, arrays) => new Set(waitedSquads(text, arrays, "squads_spent|fight_idle"));

// ---- the last kill wait of a world ------------------------------------------------------------------------------------------------------
// D1(a): the squads a world's last kill wait names. Structural, from the generator's own texts (see finalSquads).
// a wait on squads: a squads_dead() / fight() list, a prefab or class .dead(), a group_dead() or a method named for the dead or the cleared
const KILL_WAIT = /\b(?:squads_dead|squads_spent|fight|group_dead|arrays_dead)\(|\.dead\(\)|_dead\(|_cleared\(/;
const HELPER_NAMES = new Set(["arm_squad", "carry_mark", "squad_gone", "place_group", "place_arrays", "place_squads", "group_dead", "arrays_dead", "squads_dead", "fight", "carry_clock", "squad_still", "fight_idle", "squads_spent", "idle_after"]);

function blocksOf(text) {
  const out = new Map();
  let cur;
  for (const l of text.split("\n")) {
    const m = /^(?:def|script)\s+(\w+)/.exec(l);
    if (m) { cur = { name: m[1], text: "" }; out.set(m[1], cur); } else if (/^\S/.test(l) && !l.startsWith("#") && l.trim()) cur = undefined;
    if (cur) cur.text += `${l}\n`;
  }
  return out;
}

// What one wait of a phase body names: Map encounter -> Set of squad refs, through the encounter's own defs and the thread that sets the flag
// the method returns (the last two kill waits of that thread's closing stretch).
function waitSquads(wt, encounters) {
  const out = new Map();
  for (const m of wt.matchAll(/\b(\w+)\.(\w+)\(/g)) {
    const enc = encounters.get(m[1]);
    if (!enc) continue;
    const blocks = blocksOf(enc.body);
    let text = "";
    const seen = new Set();
    const todo = [m[2]];
    while (todo.length) {
      const n = todo.pop();
      if (seen.has(n) || HELPER_NAMES.has(n)) continue;
      seen.add(n);
      const blk = blocks.get(n);
      if (!blk) continue;
      text += blk.text;
      for (const mm of blk.text.matchAll(/\b([A-Za-z_]\w*)\b/g)) if (blocks.has(mm[1])) todo.push(mm[1]);
      // a flag the method returns: the last wait of each block that assigns it, before the assignment
      for (const mm of blk.text.matchAll(/^\s*return\s+(?:not\s+)?([A-Za-z_]\w*)\s*$/gm)) {
        for (const w of blocks.values()) {
          if (seen.has(w.name) || HELPER_NAMES.has(w.name)) continue;
          const ls = w.text.split("\n");
          const at = ls.findIndex((l) => new RegExp(`^\\s*${mm[1]}\\s*=\\s*true\\b`).test(l));
          if (at < 0) continue;
          // the thread's closing fight: what follows its last wait that is not a kill wait (a trigger, a cinematic, a position), up to the flag
          let from = 0;
          ls.slice(0, at).forEach((l, i) => { if (/\bsleep_until(?:_timeout)?\(/.test(l) && !KILL_WAIT.test(l)) from = i + 1; });
          // the last two kill waits of that stretch (the final fight is a pair of waits: the ultra and its adds, then the captain)
          const kills = [];
          ls.slice(from, at).forEach((l, i) => { if (/\bsleep_until\(/.test(l) && KILL_WAIT.test(l)) kills.push(from + i); });
          text += `${ls.slice(kills.length > 1 ? kills.at(-2) : from, at).join("\n")}\n`;
        }
      }
    }
    const names = waitedSquads(text, enc.arrays);
    if (!names.length) continue;
    if (!out.has(m[1])) out.set(m[1], new Set());
    for (const n of names) out.get(m[1]).add(n);
  }
  return out;
}

// phases: [{ body }] in order; encounters: Map name -> { body, arrays } (the encounter script text). Returns Map name -> Set of refs: the squads of
// the world's LAST KILL WAIT, found by walking back from the end of the world over every wait of every phase, whatever kind of wait ends the later
// phases (a trigger, a cinematic, reached(), an interaction, a timeout). The first wait (from the end) that names squads decides. An empty Map means
// the world has no kill wait at all.
export function finalSquads(phases, encounters) {
  for (let i = phases.length - 1; i >= 0; i--) {
    const all = [...(phases[i].body ?? "").matchAll(/sleep_until\(([^\n]*)\)\s*$/gm)].map((m) => m[1]);
    for (const wt of all.reverse()) {
      // A phase-owned terminal squad has its own wait instance, not an encounter slot.
      // Do not mark a preceding encounter (e.g. the Nexus dig site) as the final fight.
      if (/^squad_gone\(\w+\)$/.test(wt)) return new Map();
      const got = waitSquads(wt, encounters);
      if (got.size) return got;
    }
  }
  return new Map();
}

// The bundle's side: declarations, the helpers (squad_gone, carry_mark) and the clock thread, for the given slots [{ref, row, mode, why}].
// after (optional): { flag, squads }, a script bool of the bundle and the squads whose observe() is not called, and so whose never-reported
// clock does not start, until it is true (squads placed long before anybody is meant to reach them). gone() reads the client's reports
// itself, so a squad reported alive and fallen before then still counts.
export function bundleKit(world, slots, after, idle = false) {
  const late = NO_IDLE_WORLDS.has(world) ? [] : slots.filter((s) => s.late && !PURE_WAITS[world]?.includes(s.ref));
  if (late.length) registerIdle(world);
  const spentWaits = idle; // only those scripts have squads_dead() for squads_spent() to call
  idle ||= late.length > 0;
  const cls = className(world);
  const lines = [];
  slots.forEach((s, k) => lines.push(`${cls} cw_${k}`));
  const decls = lines.join("\n");
  const q = (x) => JSON.stringify(x);
  const call = (s, k, method) => (s.mode === "transport" ? `cw_${k}.skip(${q(s.ref)})` : `cw_${k}.${method}(${s.ref}, ${q(s.ref)}, ${s.mode === "never" ? "true" : "false"}, ${q(s.why)})`);
  const clock = slots.filter((s) => s.mode !== "transport");
  const defs = `# The wait on a squad (ours, see ${cls}.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
${slots.map((s, k) => `    if sq == ${s.ref}:\n        cw_${k}.mark()`).join("\n")}
    pass

def squad_gone(sq):
${slots.map((s, k) => `    if sq == ${s.ref}:\n        return ${call(s, k, "gone")}`).join("\n")}
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
${clock.map((s) => {
    const line = `held = ${call(s, slots.indexOf(s), "observe")} or held`;
    return after?.squads.includes(s.ref) ? `        if ${after.flag}:\n            ${line}` : `        ${line}`;
  }).join("\n")}
        if held:
            n = n + 1
            if n >= ${OV.logEvery}:
                n = 0
                print("${world}: no squad report from the game yet in this world: waits hold")${late.length ? `\n${giveUp(clock.map((s) => s.ref), late.map((s) => ({ k: slots.indexOf(s), label: s.ref, ref: s.ref, lone: s.row?.cells ? isLone(s.row) : loneSquad(world, s.ref) })))}` : ""}`;
  const idleDefs = `

${idleCore(clock.map((s) => ({ ref: s.ref, k: slots.indexOf(s), lone: s.row?.cells ? isLone(s.row) : loneSquad(world, s.ref) })))}`;
  const spentDefs = `

def fight_idle(squads, groups):
    if lone_up(squads, groups):
        return false
    after = idle_after(squads, groups)
    if after == ${OV.idle}:
        print("${world}: nothing changed in this fight for ${OV.idle} s, going on")
    if after == ${OV.idleLast}:
        print("${world}: nothing changed in this fight for ${OV.idleLast} s with one body left, going on")
    return after > 0

def squads_spent(squads, groups):
    if squads_dead(squads, groups):
        return true
    return fight_idle(squads, groups)`;
  return { decls, defs: idle ? defs + idleDefs + (spentWaits ? spentDefs : "") : defs };
}

// What says whether a fight is idle: in the generated kit, and in the hand-kept scripts applyIdle() brings up.
function idleCore(clock) {
  const each = (pad) => [`${pad}v = squad_still(sq)`, `${pad}if v >= 0 and (least < 0 or v < least):`, `${pad}    least = v`, `${pad}if v >= 0 and v < ${OV.idle}:`, `${pad}    return 0`, `${pad}if v >= 0 and sq.was_reported_alive():`, `${pad}    left = left + sq.alive_count()`].join("\n");
  return `# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
${clock.filter((s) => s.lone).map((s) => `    if sq == ${s.ref}:\n        return sq.was_reported_alive() and sq.alive_count() > 0\n`).join("")}    return false

def lone_up(squads, groups):
    for sq in squads:
        if lone(sq):
            return true
    for group in groups:
        for sq in group:
            if lone(sq):
                return true
    return false

# Ours: a fight that had a clock before, or the last fight of the world (never its boss), also goes on once nothing in it has changed for
# ${OV.idle} s (no loss, no new body, no new squad; ${OV.idleLast} s with one body left) while the party was in the area with nobody down
def squad_still(sq):
${clock.map((s) => `    if sq == ${s.ref}:\n        return cw_${s.k}.still_for()`).join("\n")}
    return -1

# the seconds without a change after which this fight counts as idle, once it has had them; 0 before
def idle_after(squads, groups):
    least = -1
    left = 0
    for sq in squads:
${each("        ")}
    for group in groups:
        for sq in group:
${each("            ")}
    if left != 1 and least >= ${OV.idle}:
        return ${OV.idle}
    if least >= ${OV.idleLast}:
        return ${OV.idleLast}
    return 0`;
}

// (idle_after() is only asked while some wait still hangs on an ordinary squad)
const giveUp = (refs, late) => `        if ${late.map((s) => `cw_${s.k}.pending()`).join(" or ")}:
            if idle_after([${refs.join(", ")}], []) > 0:
${late.map((s) => `                cw_${s.k}.give_up(${JSON.stringify(s.label)}, ${s.ref}, ${s.lone})`).join("\n")}`;

// Scripts no generator writes hold the same wait (the kit's observe() lines): their last-fight squads that are no boss get the same
// idle release, and their world's wait class and README note with it. A prefab class knows its last fight only at run time (last_fight).
export function applyIdle(root = OUT) {
  const OBSERVE = /^ +(?:held = )?cw_(\d+)\.observe\(([\w.]+(?:\[\d+\])?), "([^"]+)", (true|false|last_fight), "([^"]*)"\)/gm;
  for (const world of fs.readdirSync(root)) {
    const dir = path.join(root, world, "es", world);
    if (NO_IDLE_WORLDS.has(world) || !fs.existsSync(dir)) continue;
    let touched = false;
    for (const name of fs.readdirSync(dir, { recursive: true }).map(String).filter((f) => /\.(es|esp|esu)$/.test(f))) {
      const file = path.join(dir, name);
      const text = fs.readFileSync(file, "utf8").replace(/\r\n/g, "\n");
      if (text.includes("def idle_after(")) continue;
      const slots = [...text.matchAll(OBSERVE)].map((m) => ({ k: m[1], ref: m[2], label: m[3], why: m[5], lone: loneSquad(world, m[3]) }));
      const late = slots.filter((s) => !/^a (named )?boss/.test(s.why) && !bossName(s.label.replace(/^\w+\./, "")) && !NAMED_TARGETS[world]?.includes(s.ref));
      if (!late.length) continue;
      // every squad the clock looks at is part of the fight
      const all = [...text.matchAll(/^ +(?:held = )?cw_(\d+)\.observe\(([\w.]+(?:\[\d+\])?), "([^"]+)"/gm)].map((m) => ({ k: m[1], ref: m[2], lone: loneSquad(world, m[3]) }));
      const block = giveUp(all.map((s) => s.ref), late);
      const out = text.replace(/@startup\(\)\nscript carry_clock\(\):\n(?:(?: .*)?\n)+?(?=\n*(?:\S|$(?![\s\S])))/, (clock) => `${idleCore(all)}\n\n${clock}${block}\n`);
      if (out === text) throw new Error(`applyIdle: no carry_clock in ${file}`);
      fs.writeFileSync(file, out);
      touched = true;
    }
    if (!touched) continue;
    registerIdle(world);
    fs.writeFileSync(path.join(dir, `${className(world)}.esu`), waitClass(world));
    const readme = path.join(root, world, "README.md");
    if (!fs.existsSync(readme)) continue;
    const text = fs.readFileSync(readme, "utf8").replace(/\r\n/g, "\n");
    const at = text.indexOf(MARK);
    if (at >= 0) fs.writeFileSync(readme, `${text.slice(0, at)}${readmeNote(world)}`);
  }
}

// ---- the world README -------------------------------------------------------------------------------------------------------------------
// Every world whose scripts use the wait says so in its README (a stand-in is labelled "ours" in the generator comment, the generated header
// and the README). The READMEs are written by many generators in no common order, so the paragraph is appended once at the end of the run.
const worlds = new Set();
export const registerWorld = (world) => worlds.add(world);
const idleWorlds = new Set();
export const registerIdle = (world) => idleWorlds.add(world);
const MARK = "## The wait on a squad (ours)";
export const readmeNote = (world) => `${MARK}

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (\`squads_dead()\` and \`fight()\`) go through one shared rule, written in \`${world}_squadwait.esu\` and in the \`carry_clock\` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (\`was_reported_alive()\`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (\`alive_count()\`, or \`count_at_firing_area()\` when a named member keeps the roster up) has then held at 0 for ${OV.hold} s (\`held_down()\`, measured by the host from the client's own reports; a count above 0 in that time starts the ${OV.hold} s again). ${idleWorlds.has(world) ? `A squad reported alive has no cap of its own, but the wait on every ordinary squad (never a boss, a tank or a named mini-boss, nor a one-member squad of a last fight that was reported alive) also goes on once nothing in the fight of its script has changed for ${OV.idle} s (no loss, no new body, no new squad; ${OV.idleLast} s with one body left) while the party is in the area with nobody down, also when the squad was never reported alive; so a stuck or unreachable enemy cannot hold the mission, and a fight left alone for that long goes on too (ours).` : "A squad reported alive has no cap."}
- A squad the client has not reported alive (never reported, or reported only at 0) more than ${OV.neverReported} s after ITS OWN placement is carried on: the wait ends and the script writes one line, \`${world}: the client never reported <squad> alive within ${OV.neverReported} s of placing it, carrying on\`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the ${OV.neverReported} s again. No squad is carried on until the client has reported at least one squad alive in this world (\`reports_flowing()\`); until then every wait holds and one line per ${OV.logEvery} s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in \`boss\`, \`boss_squad\`, \`miniboss\` or \`ultra\`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end${idleWorlds.has(world) ? " unless it is written as squads_spent()" : ""} (computed by the generator from the phase scripts). They log what they wait for every ${OV.logEvery} s. Also never carried on: the squads of the world's last kill wait(s) before its end${idleWorlds.has(world) ? " (a last wait written as squads_spent() is not one of these)" : ""} (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk, cloud or harvester; a name with pike, tank, cyclops, minion or anchor never is (bar a harvester), nor is a boss that is not a skiff; a name with cloud always is). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The ${OV.hold} s, ${OV.neverReported} s and ${OV.logEvery} s, the boss and transport rules and the carry-on itself are open values of ours. ${idleWorlds.has(world) ? `No clock ends a fight in which something still happens; the ${OV.idle} s idle release above is the one time limit on a squad.` : "No clock completes a mission or an objective."} A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.
`;
process.on("exit", () => {
  for (const world of worlds) {
    const file = path.join(OUT, world, "README.md");
    if (!fs.existsSync(file)) continue;
    const text = fs.readFileSync(file, "utf8");
    if (text.includes(MARK)) continue;
    fs.writeFileSync(file, `${text.replace(/\s*$/, "")}\n\n${readmeNote(world)}`);
  }
});

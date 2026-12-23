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
//   - Every wait writes a line when it starts and one naming what released it. No clock completes a mission or an objective.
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
  logEvery: 60, // s (open value, ours): how often a wait that is still holding (a standing squad, a boss never seen, no reports yet) writes a line
};

// act_venus_m01_engineering keeps its own implementation of the wait (PR #1055: it waits on what the original waits on and says so); the
// shared rule does not touch it.
export const EXEMPT_WORLDS = new Set(["act_venus_m01_engineering"]);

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
// or a cloud, or its name holds dropship, drop, skiff, cutter, hawk or cloud. `pilot` alone is not enough (a pike rider is an enemy that is
// killed). Whatever the archetype, a name with pike, tank, cyclops, boss, minion or anchor is never a transport (no evidence that those are
// not waited on in the original); the exception is a boss squad that is a skiff (sq_boss_skiff01/02, shown cycling in the capture) or, ours by
// the same reading, a dropship (King of the Mountain's sq_boss_dropship_1 to _4, whose only member is the pilot).
export const transportTest = () => (row) => {
  if (!row || (row.memberNames ?? []).length === 0 || !row.memberNames.every((h) => TRANSPORT_HASHES.has(h >>> 0))) return false;
  const name = row.name.split(".").pop();
  if (/pike|tank|cyclops|minion|anchor/i.test(name) || (/boss/i.test(name) && !/skiff|dropship/i.test(name))) return false; // sq_boss_skiff01/02: the capture shows their members cycling
  return row.memberNames.some((h) => TRANSPORT_VEHICLES.has(h >>> 0)) || /dropship|drop|skiff|cutter|hawk|cloud/i.test(name);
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
};

// How a slot is held: { mode: "transport" | "never" | "plain", why }. finals: the set of refs in the world's last kill wait; named: the refs of the
// world's NAMED_TARGETS.
export function slotMode(slot, finals, named, isBoss = bossTest(), isTransport = transportTest()) {
  if (isTransport(slot.row)) return { mode: "transport", why: "a transport" };
  if (finals?.has(slot.ref)) return { mode: "never", why: "in the last fight of this world, before its end" };
  if (isBoss(slot.row)) return { mode: "never", why: "a boss" };
  if (named?.includes(slot.ref)) return { mode: "never", why: "a named boss with a kill step of its own" };
  return { mode: "plain", why: "" };
}

// The world's wait class, text of <world>_squadwait.esu.
export function waitClass(world) {
  return `${HDR.trim()}
#
# es\\${world}\\${className(world)}.esu
#
${comment(`The wait on one squad, as the generated scripts of this world share it (ours: a stand-in, how long to wait on a squad the client never senses is not in the game's data). A squad counts as fallen only after the client reported it alive (was_reported_alive(): a count above 0 for this placement; the placed roster, which alive_count() answers until a report replaces it, does not count, and a 0 reported before the squad spawned is not a kill). It has then fallen when its reported count (alive_count()) has held at 0 for ${OV.hold} s (alive_count(), or count_at_firing_area() when a named member keeps the roster up; held_down(): the host measures it from the client's own reports, and a count above 0 in that time starts the ${OV.hold} s again). A squad reported alive has no cap. A squad the client has not reported alive ${OV.neverReported} s after ITS placement (never reported, or reported only at 0) is carried on: the wait ends and the script writes one line naming it, but only once the client has reported at least one squad alive in this world (reports_flowing()); until then every wait holds and a line says so every ${OV.logEvery} s. A squad that is not placed is never carried on, and a new placement (after a hard wipe) starts the ${OV.neverReported} s again. A boss, and a squad in the last kill wait before the world's end, is never carried on: the script says what it waits for every ${OV.logEvery} s. A transport squad (every member a dropship, pilot, skiff or cloud archetype, and a vehicle by archetype or name; transportTest()) is not waited on. Every wait writes a line when it starts and when it ends. The ${OV.hold} s, the ${OV.neverReported} s and the ${OV.logEvery} s are open values of ours. One instance per squad; the bundle's carry_clock thread calls observe() once a sleep(1), and the squad's age counts those steps, so it is carried on at the first step that makes more than ${OV.neverReported} of them (a step is at least a second, and the host stretches a sleep by up to a tick: never earlier than ${OV.neverReported} s after the placement).`)}

bool placed = false
bool done = false
bool waited = false
bool blocked = false
bool fell = false
bool told = false
int age = 0
int quiet = 0

def mark():
    placed = true
    done = false
    waited = false
    blocked = false
    fell = false
    age = 0
    quiet = 0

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
    if done:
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
                print("${world}: " + label + " was reported alive and has not fallen yet (no cap)")
            elif never:
                print("${world}: " + label + " has not been reported alive yet (never carried on: " + why + "; the wait has no cap)")
    return blocked

def gone(sq, label, never, why):
    if not waited:
        waited = true
        quiet = 0
        if never:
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
function splitTop(text) {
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

// The argument lists of every squads_dead(...) / fight(...) call in a script text: [[element, ...], ...] (one list per bracketed argument).
export function waitLists(text) {
  const lists = [];
  for (const m of text.matchAll(/\b(?:squads_dead|fight)\(/g)) {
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

// Squads a script text waits on: the elements of its squads_dead() and fight() lists, an array row expanded to its elements (`wave` to
// `wave[0]`, `wave[1]`...), an indexed element (`wave[0]`) as it is.
export function waitedSquads(text, arrays) {
  const out = [];
  const seen = new Set();
  const add = (n) => { if (!seen.has(n)) { seen.add(n); out.push(n); } };
  for (const list of waitLists(text)) {
    for (const n of list) {
      if (n === "squads") continue;
      const count = arrays.get(n);
      if (count !== undefined) for (let i = 0; i < count; i++) add(`${n}[${i}]`);
      else add(n);
    }
  }
  return out;
}

// ---- the last kill wait of a world ------------------------------------------------------------------------------------------------------
// D1(a): the squads a world's last kill wait names. Structural, from the generator's own texts (see finalSquads).
// a wait on squads: a squads_dead() / fight() list, a prefab or class .dead(), a group_dead() or a method named for the dead or the cleared
const KILL_WAIT = /\b(?:squads_dead|fight|group_dead|arrays_dead)\(|\.dead\(\)|_dead\(|_cleared\(/;
const HELPER_NAMES = new Set(["arm_squad", "carry_mark", "squad_gone", "place_group", "place_arrays", "place_squads", "group_dead", "arrays_dead", "squads_dead", "fight", "carry_clock"]);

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
export function bundleKit(world, slots) {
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
${clock.map((s) => `        held = ${call(s, slots.indexOf(s), "observe")} or held`).join("\n")}
        if held:
            n = n + 1
            if n >= ${OV.logEvery}:
                n = 0
                print("${world}: no squad report from the game yet in this world: waits hold")`;
  return { decls, defs };
}

// ---- the world README -------------------------------------------------------------------------------------------------------------------
// Every world whose scripts use the wait says so in its README (a stand-in is labelled "ours" in the generator comment, the generated header
// and the README). The READMEs are written by many generators in no common order, so the paragraph is appended once at the end of the run.
const worlds = new Set();
export const registerWorld = (world) => worlds.add(world);
// A world whose own waits are capped by a clock says so instead of the two sentences that would then be false.
const capped = new Map(); // world -> { standing, clock }
export const cappedWaits = (world, text) => capped.set(world, text);
const MARK = "## The wait on a squad (ours)";
export const readmeNote = (world) => `${MARK}

**Ours, a stand-in: how long to wait on a squad the client never senses is not in the game's data.** The waits on squads in this world's encounter scripts (\`squads_dead()\` and \`fight()\`) go through one shared rule, written in \`${world}_squadwait.esu\` and in the \`carry_clock\` thread of each script that waits on squads.
- A squad counts as fallen only after the client reported it alive (\`was_reported_alive()\`: a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill) and its count (\`alive_count()\`, or \`count_at_firing_area()\` when a named member keeps the roster up) has then held at 0 for ${OV.hold} s (\`held_down()\`, measured by the host from the client's own reports; a count above 0 in that time starts the ${OV.hold} s again). ${capped.get(world)?.standing ?? "A squad reported alive has no cap."}
- A squad the client has not reported alive (never reported, or reported only at 0) more than ${OV.neverReported} s after ITS OWN placement is carried on: the wait ends and the script writes one line, \`${world}: the client never reported <squad> alive within ${OV.neverReported} s of placing it, carrying on\`, never earlier, never for a squad that is not placed, never twice; a new placement (after a hard wipe) starts the ${OV.neverReported} s again. No squad is carried on until the client has reported at least one squad alive in this world (\`reports_flowing()\`); until then every wait holds and one line per ${OV.logEvery} s says "no squad report from the game yet in this world: waits hold".
- Never carried on: a boss (a one-member squad whose row name ends in \`boss\`, \`boss_squad\`, \`miniboss\` or \`ultra\`, with none of cloud, trash, add, minion or wave in it; ours, the export has no boss flag) and the squads of the world's last kill wait before its end (computed by the generator from the phase scripts). They log what they wait for every ${OV.logEvery} s. Also never carried on: the squads of the world's last kill wait(s) before its end (and, for a phase that ends on an interaction, the fight before it), and the named bosses of the footage of the original (carry.mjs NAMED_TARGETS; The Coming War's Taken knight, Syrok).
- Not waited on: a squad whose members are all transport archetypes (dropship, pilot, skiff, cloud) AND that is a vehicle (its archetypes include a dropship, skiff or cloud, or its name holds dropship, drop, skiff, cutter, hawk or cloud; a name with pike, tank, cyclops, minion or anchor never is, nor is a boss that is not a skiff). It is placed as before; the script says "not waited on (transport)" once per run. A squad with no member archetype in the export is not tracked: it keeps the plain count, released at once.
- Open, not seen: a squad re-placed after a hard wipe at the same count may not be re-reported by the client; a never-carried squad would then hold.
- Open, not changed: footage of the original shows a mission-end countdown of about 30 s after the complete banner (one observation); ours waits 3 s before set_activity_complete().
- Every wait writes a line when it starts and one naming what released it. The ${OV.hold} s, ${OV.neverReported} s and ${OV.logEvery} s, the boss and transport rules and the carry-on itself are open values of ours. ${capped.get(world)?.clock ?? "No clock completes a mission or an objective."} A squad of this world that the scripts wait on in another way (a hand-written wait) is not covered. Offline results only: nothing here says how it plays in game.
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

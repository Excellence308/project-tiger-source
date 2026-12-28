// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// No script ends or skips a fight because a clock ran out. Walks every script: a capped wait on enemies, however its cap is spelled, passes
// only when it merely brings something early (a later uncapped wait in the same def/script still needs every one of those squads), or is
// named below. The one clock left on a fight, the idle release, is replayed in idle_release.test.mjs.
import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { splitTop } from "../tools/strike-gen/carry.mjs";

const ROOT = path.join(path.dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
// a condition about enemies falling (a wait for one to STAND, is_alive() or a count above 0, is not one; nor is a sequence's is_done())
const FALL = /\b(?:squads_dead|squads_spent|group_dead|arrays_dead|fight_idle|is_dead|held_down|squad_gone|wave_fell|squad_fell)\(|\.(?:dead|gone|beaten)\(\)|_(?:cleared|dead|fell)\b|(?<!is)_done\b|(?:alive_count|count_at_firing_area)\(\)(?!\s*>)|not [\w.[\]]+\.is_alive\(\)/;

// every sleep_until_timeout() of a script, over as many lines as it takes: its condition, the rest as the cap, and the line it starts on
export function capped(text) {
  const out = [];
  for (const m of text.matchAll(/\bsleep_until_timeout\(/g)) {
    let i = m.index + m[0].length;
    for (let depth = 1; i < text.length; i++) {
      if ("([".includes(text[i])) depth++;
      else if (")]".includes(text[i]) && --depth === 0) break;
    }
    const [cond, ...cap] = splitTop(text.slice(m.index + m[0].length, i).replace(/#.*$/gm, "").replace(/\s+/g, " "));
    out.push({ cond, cap: cap.join(", "), line: text.slice(0, m.index).split("\n").length });
  }
  return out;
}

// [file suffix, the condition's start, why the clock is right]
const NAMED = [
  // pacing: the cap only brings the next wave or the next part of the fight early; it ends nothing
  ["enc_lowergarden_portal3.es", "group_dead(squads)", "brings the next wave; the sequence ends on a wait for every wave"],
  ["enc_uppergarden_portal3.es", "group_dead(squads)", "brings the next wave; the sequence ends on a wait for every wave"],
  ["enc_selection_m7.es", "sp_specops_oversoul.oversoul_dead()", "the oversoul goes berserk; its death is still waited for"],
  ["quest_bonzo_dlc01/bundle_02136f70.es", "fight_done", "brings the next spawn; only the boss's death sets fight_done"],
  // a poll in a loop: the wait is asked again until the answer comes
  ["bundle_7556a7bb.es", "not squad_fell(", "a 3 s poll"],
  ["bundle_b41e2f1d.es", "not squad_fell(", "a 3 s poll"],
  ["act_moon_m5_strength/bundle_d53aaa20.es", "not wave_fell(", "a 3 s poll"],
  // no fight ends on these
  ["enc_strength_m5.es", "sq_cave_ledge.held_down", "opens a gate; nothing waits on the cave's squads"],
  ["enc_subway_m06.es", "placed_sq_warpgate5_support_infinite", "the squad refills: its clear would never come"],
  // the game's own timers, lost when they run out
  ["venus_raid_1_oracle.esu", "not _destruct.is_alive()", "the oracle's time limit: running out is the miss"],
  ["quest_safari_oracle.esu", "not _destruct.is_alive()", "an oracle nobody destroys goes by itself (#1962, on main): a quest object, not a squad"],
  ["raid_epiphany_scepter.es", "is_dead(singer)", "the song's length: running out wipes the party"],
  ["_event_crews_3.esu", "pf_point[site].", "a public event's own time limit: it is lost"],
  ["_event_crews_4.esu", "pf_point[site].", "a public event's own time limit: it is lost"],
  ["_event_warsat_2factions.esu", "not fighting", "a public event's next wave: it ends with its own four minutes or the Warsat"],
  ["_event_warsat_drop_3.esu", "not fighting", "a public event's next wave: it ends with its own four minutes or the Warsat"],
  ["_event_warsat_drop_one.esu", "not fighting", "a public event's next wave: it ends with its own four minutes or the Warsat"],
  ["_event_warsat_only_3.esu", "not fighting", "a public event's next wave: it ends with its own four minutes or the Warsat"],
  ["_event_walker.esu", "not fighting", "a public event's next ship: it ends with its own five minutes or the Walker"],
  ["_event_skirmish.esu", "stage == 0", "two factions' next wave, whoever hides: the fight ends with its own five minutes, and nobody has to win it"],
  ["arena_champion_defend.esu", "run_done", "a Prison of Elders twist on objects, not enemies"],
  ["arena_champion_destroy.esu", "run_done", "a Prison of Elders twist on objects, not enemies"],
  ["arena_champion_cabal.es", "cabal_destroy_objects_twist.gone()", "the same twist"],
  ["arena_champion_l34_fallen.es", "fallen_destroy_objects.gone()", "the same twist"],
  ["arena_champion_l35_vex.es", "vex_destroy_objects_twist.gone()", "the same twist"],
  ["act_moon_m5_strength_mission1.esp", "bundle_f385d0ca.hellmouth_lines_done()", "dialogue, not a fight"],
  ["mission_marathon_warlock_mission4.esp", "_seq_all_vex_dead.is_done()", "a line, not a fight"],
];

const files = fs.readdirSync(ROOT, { recursive: true }).map(String).filter((f) => /\.es[pu]?$/.test(f));
const squads = (cond) => (cond.match(/\b(?:sq|wave|ambush|hound|guard|door|gladiator|ogre)\w*(?:\[\d+\])?/g) ?? []).filter((n) => n !== "squads_dead").map((n) => n.replace(/\[\d+\]$/, ""));

function findings() {
  const out = [];
  for (const f of files) {
    const text = fs.readFileSync(path.join(ROOT, f), "utf8");
    const lines = text.split("\n");
    for (const { cond, cap, line } of capped(text)) {
      if (!FALL.test(cond)) continue;
      const need = squads(cond);
      let real = false;
      for (let j = line; j < lines.length && !/^\S/.test(lines[j]); j++) {
        const u = /sleep_until\((.*)\)/.exec(lines[j]);
        if (u && FALL.test(u[1]) && need.length && need.every((n) => squads(u[1]).includes(n))) real = true;
      }
      if (!real) out.push({ file: f.replaceAll("\\", "/"), line, cond, cap });
    }
  }
  return out;
}

test("the walk catches every spelling of a capped wait on enemies", () => {
  const caught = (l) => capped(l).some((w) => FALL.test(w.cond));
  for (const cap of ["90", "60 * 3", "seconds - 15", "int(CAP)", "timeout=90"]) assert.ok(caught(`sleep_until_timeout(squads_dead([sq_a], []), ${cap})`), cap);
  assert.ok(caught("sleep_until_timeout(\n    squads_dead([sq_a], []),\n    90)"), "over two lines");
  for (const c of ["enc.boss_done", "bundle.waves_done()", "wave_fell(sq_a)", "squad_fell(sq_a)", "squad_gone(sq_a)", "sq_a.gone()", "pf_point[site].beaten()", "0 == sq_a.alive_count()", "sq_a.alive_count() <= 0", "sq_a.alive_count() + sq_b.alive_count() <= 3"]) assert.ok(caught(`sleep_until_timeout(${c}, 90)`), c);
  for (const c of ["boss.is_alive()", "sq.alive_count() > 0", "line.is_done()", "pt_a.is_triggered()"]) assert.ok(!caught(`sleep_until_timeout(${c}, 90)`), c);
});

test("no clock ends a fight", () => {
  assert.ok(files.length > 100, `only ${files.length} scripts under ${ROOT}`);
  const found = findings();
  const named = (x) => NAMED.find(([file, cond]) => x.file.replace(/es\/[^/]+\/[^/]+\//, "").endsWith(file) && x.cond.startsWith(cond));
  assert.deepEqual(found.filter((x) => !named(x)).map((x) => `${x.file}:${x.line} cap ${x.cap}: ${x.cond.slice(0, 100)}`), []);
  for (const n of NAMED) assert.ok(found.some((x) => named(x) === n), `stale exception: ${n[0]} ${n[1]}`);
});

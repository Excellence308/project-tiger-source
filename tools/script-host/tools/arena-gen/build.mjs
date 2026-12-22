// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Builds the script folder of one captured level of Prison of Elders (world arena_champion) from its spec (levels.mjs) and the
// content export (D1_BUNDLES_DIR/arena_champion.json): the root, the three phases (intro, the rounds, the treasure room), one encounter
// script per faction bundle and one for the sequences bundle, and the classes they share. Only row names go into the output.
//
// The rounds' order, factions, twists, bosses and waves are the live captures' (Xbox 360, build 51539, read for order and row identity
// only). Everything marked "ours" is a stand-in of this project: every wait threshold, the wait for the players at the airlock, how a
// twist ends, what completes the treasure room, wave 2 and 3 gating, the offsets inside a round and the boss add counts. The waits on
// squads are the shared rule of strike-gen/carry.mjs, unchanged.
import { Enc, HDR, OUT, World, armedHelpers, comment, objectiveClass, write } from "../strike-gen/lib.mjs";
import { bundleKit, className, hasMembers, slotMode, waitClass, waitedSquads } from "../strike-gen/carry.mjs";
import { fnv1 } from "../strike-gen/h.mjs";

export const WORLD = "arena_champion"; // the content export, and the name of its main bundle (the FNV-1 of it is 0x31c6d538)
export const REGION = "prison"; // the region of slice set 8 (the FNV-1 of the name is the region hash), where the activity starts

const hex = (n) => `0x${(n >>> 0).toString(16).padStart(8, "0")}`;
export const BUNDLE = { seq: 0xabbe0f45, hive: 0x328b8131, vex: 0xfbc128cc, cabal: 0xf937d0ec, fallen: 0x983f4ca1 };
const FACTIONS = ["hive", "vex", "cabal", "fallen"];

// Open values (ours): none of these is in the rows or in the captures' data as a rule.
export const OURS = {
  roundSeqAfter: 8.2, // s after the round objective starts: the round's opening sequence (contract; the capture shows 7 to 8 s)
  preAfterCue: 2.5, // s after the music cue: the lone sniper some rounds place
  wave1AfterCue: 10, // s after the music cue: wave 1 (the capture shows 9.7 to 10.2)
  wave2AfterStart: 4.0, // s after seq_wave_start_<faction>: wave 2 and the twist (the capture shows 4.0 exactly)
  bossAfterCue: 4.5, // s after the music cue: the boss squad
  addsAfterCue: 11, // s after the music cue: a boss round's adds (the capture shows 10.8 to 12)
  doorBeforeCue: 7, // s after the salutation: the faction's door opens (the capture shows about 7 s), 1 s before the cue
  vipAfterTwist: 5.8, // s after the twist starts: the vip squad is placed
  destroyTimeout: 120, // s: how long the destroy twist waits for its objects to be gone before it ends on its own
  defendHold: 60, // s: how long the defend twist holds
  defendStep: 10, // s between the three disarm points
  airlockPoll: 1, // unused wait granularity
};
const AIRLOCK_STANDIN = "ours: a stand-in for the wait for the players at the airlock (the captures show 10 to 26 s); it ends when a player is inside the airlock volume";

const TWIST_INSTANCE = {
  destroy: { hive: "hive_destroy", vex: "vex_destroy_objects_twist", cabal: "cabal_destroy_objects_twist", fallen: "fallen_destroy_objects" },
  defend: Object.fromEntries(FACTIONS.map((f) => [f, `twist_disarm_${f}`])),
  vip: Object.fromEntries(FACTIONS.map((f) => [f, `twist_vip_${f}`])),
};
const TWIST_SEQ = { destroy: "seq_destroy_twist", defend: "seq_defend_twist", vip: "seq_vip_twist" };

// The orders a faction's squads get. The client moves a squad only by a task of its objective: one without stands where it was placed,
// and here that is a room off the field, so a round had enemies nobody met. The tasks are the rows' own: every faction's main_objective
// has a follow_player_task and a boss_task, one faction's has snipers too. Which squad takes which is ours, read from the squads' names;
// the reference notes have most kinds on follow_player_task, some of them only after half a minute. A cloud is a transport: none.
export function squadTask(name, tasks) {
  const known = (task) => (tasks ?? []).some((t) => t.name >>> 0 === fnv1(task) >>> 0);
  if (/cloud/.test(name)) return undefined;
  const own = /^sq_(boss|skolas)/.test(name) ? "boss_task" : /sniper/.test(name) ? "snipers" : undefined;
  return [own, "follow_player_task"].find((task) => task && known(task));
}
function withOrders(helpers, objective, refs) {
  const arm = `def arm_squad(sq):\n    sq.set_objective(${objective?.name})\n`;
  if (!Array.isArray(objective?.tasks) || !helpers.includes(arm)) return helpers;
  const usual = squadTask("", objective.tasks);
  const others = refs.map((ref) => [ref, squadTask(ref, objective.tasks)]).filter(([, task]) => task !== usual);
  const body = others.flatMap(([ref, task]) => [`if sq == ${ref}:`, ...(task ? [`    sq.set_task("${task}")`] : []), "    return"]);
  if (usual) body.push(`sq.set_task("${usual}")`);
  if (body.length === 0) return helpers;
  const orders = `# The task of a squad (ours, by its name): without one it stays in the room it is placed in.\ndef order_squad(sq):\n${body.map((l) => `    ${l}`).join("\n")}`;
  return helpers.replace(arm, `${arm}    order_squad(sq)\n`).replace(/^(def arm_squad\(sq\):\n(?: {4}.*\n)+)/m, `$1\n${orders}\n`);
}
const base = (ref) => ref.replace(/\[\d+\]$/, "");
const list = (refs) => `[${refs.join(", ")}]`;
const fmt = (n) => (Number.isInteger(n) ? String(n) : String(Math.round(n * 10) / 10));

// A timeline of { at, code[] } entries (at: seconds from a start) written as the code of one script body, with the sleeps between.
function timeline(events, indent) {
  const out = [];
  let t = 0;
  for (const ev of [...events].sort((a, b) => a.at - b.at)) {
    const gap = Math.round((ev.at - t) * 10) / 10;
    if (gap > 0) out.push(`${indent}sleep(${fmt(gap)})`);
    if (gap > 0) t = ev.at;
    for (const c of ev.code) out.push(`${indent}${c}`);
  }
  return out;
}

export function buildLevel(spec) {
  const { dest } = spec;
  const world = new World(WORLD);
  const root = `${OUT}/${WORLD}/es/${dest}`;
  const sub = `${root}/${dest}`;
  const rounds = spec.rounds.map((r, i) => ({ ...r, n: i + 1, last: i === spec.rounds.length - 1 }));
  const handle = (fac) => `${dest}_${fac}`;
  const SEQ = `${dest}_sequences`;
  const classes = new Map();

  // ---- the shared classes
  const obj = objectiveClass(dest, { inc: true, comp: true });
  classes.set(obj.cls, obj.text);
  const cutscene = `${dest}_cutscene`;
  classes.set(cutscene, `${HDR.trim()}
#
# es\\${dest}\\${cutscene}.esu
#
${comment(`A cinematic as the bundle keeps it (row <group>._cinematic). Plays for the party and is done once every player has watched or skipped it. Our name for the class.`)}

cinematic _cinematic

def play():
    _cinematic.start()

def done():
    return _cinematic.is_done()
`);
  const twistHead = (name, what) => `${HDR.trim()}\n#\n# es\\${dest}\\${dest}_${name}.esu\n#\n${comment(what)}\n`;
  const T = (s) => `${dest}_${s}`;
  classes.set(T("destroy"), `${twistHead("destroy", `The destroy twist as the faction bundles keep it (rows <instance>._player_objective, ._incoming_sequence, ._completion_sequence and ._objects[0..5]; the instance is ${Object.values(TWIST_INSTANCE.destroy).join(", ")}). Its six objects stand and the party must destroy them; the objective ends when they are gone. Ours, a stand-in: the wait for the objects ends on its own after ${OURS.destroyTimeout} s (an open value), because nothing in the captures or the rows says what the original waits on and an object's death is not always reported. The wipe hop-on is not written. Our name for the class.`)}
player_objective _player_objective
sequence _incoming_sequence
sequence _completion_sequence
static_array<object, 6> _objects

def begin():
    for o in _objects:
        o.create()
    _incoming_sequence.start()
    _player_objective.set_incoming()
    sleep_until_timeout(_incoming_sequence.is_done(), 15)  # open value: ours
    _player_objective.set_active()

def gone():
    for o in _objects:
        if o.is_alive():
            return false
    return true

def finish():
    _player_objective.set_complete()
    _completion_sequence.start()
    sleep_until_timeout(_completion_sequence.is_done(), 15)  # open value: ours
    _player_objective.clear()
`);
  classes.set(T("defend"), `${twistHead("defend", `The defend twist (rows twist_disarm_<faction>._player_objective, .o_twist_disarm_a..c and .o_capture_radius_a..c). The capture shows the three disarm points appear one after the other (c, b, a), each with its capture radius. Ours, a stand-in: the points appear ${OURS.defendStep} s apart in that order, and the twist holds ${OURS.defendHold} s after the last one (open values: how a point is disarmed is not in the data). The wipe hop-on is not written. Our name for the class.`)}
player_objective _player_objective
object o_twist_disarm_a
object o_capture_radius_a
object o_twist_disarm_b
object o_capture_radius_b
object o_twist_disarm_c
object o_capture_radius_c

def begin():
    _player_objective.set_active()
    o_twist_disarm_c.create()
    o_capture_radius_c.create()
    sleep(${OURS.defendStep})  # open value: ours
    o_twist_disarm_b.create()
    o_capture_radius_b.create()
    sleep(${OURS.defendStep})  # open value: ours
    o_twist_disarm_a.create()
    o_capture_radius_a.create()
    sleep(${OURS.defendHold})  # open value: ours

def finish():
    _player_objective.set_complete()
    _player_objective.clear()
`);
  classes.set(T("vip"), `${twistHead("vip", `The vip twist (rows twist_vip_<faction>._player_objective_vip, .o_vip_target_a..c and .o_capture_radius_a..c). The vip squad itself is a squad of the faction bundle (vip_<faction>_major, and vip_vex_cloud in the Vex bundle) that the bundle script places. Ours: the first target and its radius (a) stand while the objective runs; the second and third, the three AI objectives, the nav points and the firing areas are not written. Our name for the class.`)}
player_objective _player_objective_vip
object o_vip_target_a
object o_capture_radius_a

def begin():
    o_vip_target_a.create()
    o_capture_radius_a.create()
    _player_objective_vip.set_active()

def finish():
    _player_objective_vip.set_complete()
    _player_objective_vip.clear()
`);

  // ---- which squads the last fight and the bosses are (never carried on, carry.mjs)
  const finals = new Map(FACTIONS.map((f) => [f, new Set()]));
  const named = new Map(FACTIONS.map((f) => [f, []]));
  for (const r of rounds) {
    const b = r.boss;
    if (b) named.get(r.faction).push(b.squad);
    if (r.last) {
      const all = [...(r.pre ?? []), ...(b?.first ?? []), ...(b ? [b.squad] : []), ...(b?.adds ?? []), ...(b?.twistSquads ?? []), ...(r.waves ?? []).flat(), ...(r.twistSquads ?? [])];
      for (const s of all) finals.get(r.faction).add(s);
    }
  }

  // ---- the sequences each round needs, from the sequences bundle
  const seqNames = new Set(["seq_airlock", "seq_victory", "seq_round_end", "seq_success", "music_cue", "seq_treasure_room", "seq_salutation"]);
  const roundSeq = (r) => (r.roundSeq !== undefined ? r.roundSeq : r.final ? "seq_round_final" : `seq_round_${r.n}`);
  for (const r of rounds) {
    if (roundSeq(r)) seqNames.add(roundSeq(r));
    if (r.intro !== false && !r.final) seqNames.add(`seq_${r.faction}`);
    if (r.waves) seqNames.add(`seq_wave_start_${r.faction}`);
    const tw = r.twist ?? r.boss?.twist;
    if (tw) seqNames.add(TWIST_SEQ[tw]);
    if (r.boss) seqNames.add(r.boss.seq);
  }

  // ---- encounter scripts, one per faction bundle
  const bundleText = new Map();
  for (const fac of FACTIONS) {
    const mine = rounds.filter((r) => r.faction === fac);
    if (!mine.length) continue;
    const e = new Enc(world, BUNDLE[fac]);
    const used = new Set();
    const sq = (ref) => { e.decl("squad", base(ref)); used.add(ref); return ref; };
    const dead = (refs) => `squads_dead(${list(refs.map(sq))}, [])`;
    const place = (refs) => `place_group(${list(refs.map(sq))})`;
    const defs = [];
    const instances = new Set();
    const inst = (cls, name) => { e.rows.has(name) || (() => { throw new Error(`${fac}: no row ${name}`); })(); instances.add(`${cls} ${name}`); return name; };
    const seqDecl = (n) => e.decl("sequence", n);
    const fn = (name, body) => defs.push(`def ${name}:\n${body.map((l) => `    ${l}`).join("\n")}`);
    const door = `${fac}_door`;
    e.decl("object", door);
    // The faction's field door (field_<n>_door_object, one per faction bundle): the way from the airlock into the
    // round's field. It opens with the faction's door; without it the party stays in the airlock (tester 0.1.33: "none
    // of the doors open"). Opened as every original mission opens a door object (create, then device position 1).
    let field;
    if (spec.played) {
      const fieldDoors = [...e.rows.byName.keys()].filter((n) => /^field_\d+_door_object$/.test(n));
      if (fieldDoors.length !== 1) throw new Error(`${fac}: want one field door, found ${fieldDoors.join(", ") || "none"}`);
      field = fieldDoors[0];
      e.decl("object", field);
    }
    for (const t of ["teleport_2", "teleport_3", "teleport_4", "teleport_5"]) e.decl("object", t);
    for (const r of mine) {
      const p = `r${r.n}`;
      fn(`${p}_door()`, [...(field ? [`${field}.create()`, `${field}.set_device_position(1)`] : []), `${door}.create()`, `${door}.set_device_position(1)`]);
      fn(`${p}_exit()`, ["teleport_2.create()", "teleport_3.create()", "teleport_4.create()", "teleport_5.create()"]);
      if (r.pre) fn(`${p}_pre()`, [place(r.pre)]);
      const twist = r.twist ?? r.boss?.twist;
      if (!r.boss) {
        r.waves.forEach((w, k) => {
          fn(`${p}_wave${k + 1}()`, [...(k === 1 ? [`${seqDecl("seq_roar") && "seq_roar"}.start()`] : []), place(w)]);
          fn(`${p}_wave${k + 1}_down()`, [`return ${dead(w)}`]);
        });
      } else {
        const b = r.boss;
        if (b.first) { fn(`${p}_first()`, [place(b.first)]); fn(`${p}_first_down()`, [`return ${dead(b.first)}`]); }
        const cine = inst(cutscene, b.cinematic);
        fn(`${p}_cinematic()`, [`${cine}.play()`]);
        fn(`${p}_boss()`, [place([b.squad])]);
        fn(`${p}_boss_down()`, [`return ${dead([b.squad])}`]);
        fn(`${p}_fade()`, [`${seqDecl("seq_fade_in") && "seq_fade_in"}.start()`]);
        fn(`${p}_adds()`, [place(b.adds)]);
        fn(`${p}_adds_down()`, [`return ${dead(b.adds)}`]);
      }
      if (twist) {
        const ti = inst(T(twist), TWIST_INSTANCE[twist][fac]);
        const vip = r.twistSquads ?? r.boss?.twistSquads;
        e.bools.push(`${p}_twist_flag = false`);
        fn(`${p}_twist_begin()`, [`${p}_twist.wake()`]);
        fn(`${p}_twist_done()`, [`return ${p}_twist_flag`]);
        const body = [`${ti}.begin()`];
        if (twist === "destroy") body.push(`sleep_until_timeout(${ti}.gone(), ${OURS.destroyTimeout})  # open value: ours`);
        if (twist === "vip") body.push(`sleep(${OURS.vipAfterTwist})  # open value: ours (the capture shows about 6 s)`, place(vip), `sleep_until(${dead(vip)})`);
        body.push(`${ti}.finish()`, `${p}_twist_flag = true`);
        defs.push(`script ${p}_twist():\n${body.map((l) => `    ${l}`).join("\n")}`);
      }
    }
    const body = defs.join("\n\n");
    // carry.mjs: every squad the script waits on gets a wait instance; a boss, a named boss and the last fight are never carried on
    const slots = waitedSquads(body, e.rows.arrays).filter((n) => e.rows.has(n)).map((ref) => ({ ref, row: e.rows.byName.get(ref) })).filter((x) => hasMembers(x.row))
      .map((x) => ({ ...x, ...slotMode(x, finals.get(fac), named.get(fac)) }));
    const kit = slots.length ? bundleKit(dest, slots) : null;
    if (kit) classes.set(className(dest), waitClass(dest));
    const ob = e.objective();
    const noTasks = !!ob && !Array.isArray(ob.tasks);
    const helpers = withOrders(armedHelpers(ob, noTasks, kit), ob, [...used]);
    const what = mine.map((r) => `round ${r.n} (${r.boss ? "boss" : r.twist ? `${r.twist} twist` : "no twist"})`).join(", ");
    const header = `${HDR.trim()}\n#\n# es\\${dest}\\${dest}\\${handle(fac)}.es\n#\n${comment(`The ${fac} encounter of ${spec.title} (level ${spec.level}), in the bundle ${hex(BUNDLE[fac])} (slice set 8; no name found for it): the rounds that use it are ${what}. The squads each wave places, the twist and the boss are the live captures' for this level (order and row identity; the offsets are ours, see the phase). Each squad's wait is the shared rule of carry.mjs (${dest}_squadwait.esu): a squad counts as fallen once the client reported it alive and its count held at 0 for 3 s; one the client never reports is carried on after 60 s, except a boss and the last fight of the level, which are never carried on. Not written: the hop-ons (ho_teleport_${fac}, ho_${fac}area), the performances (the machine cues of the bosses), the mines, the field doors and blocks, the warden's gift, the AI objectives and nav points of the vip twist, the squad groups and the firing areas. Ours: the exit teleports (teleport_2..5) are made when a round is cleared, as the capture shows them touched then; the door is opened a few seconds before the cue.`)}\n`;
    bundleText.set(fac, `${header}\n@activity_bundle(${hex(BUNDLE[fac])})\n${e.emitDecls([...instances, ...(kit ? [kit.decls] : [])])}\n\n${helpers}\n\n${body}\n`);
  }
  for (const [fac, text] of bundleText) write(`${sub}/${handle(fac)}.es`, text);

  // ---- the sequences bundle's script
  {
    const e = new Enc(world, BUNDLE.seq);
    const defs = [];
    for (const n of [...seqNames].sort()) {
      e.decl("sequence", n);
      defs.push(`def start_${n}():\n    ${n}.start()\n\ndef done_${n}():\n    return ${n}.is_done()`);
    }
    const header = `${HDR.trim()}\n#\n# es\\${dest}\\${dest}\\${SEQ}.es\n#\n${comment(`The sequences of ${spec.title}, in the bundle ${hex(BUNDLE.seq)} (no name found for it): the round, airlock, wave, faction, boss, twist, victory and treasure-room lines the phases start. Each has a start and a done call. The sequences carry their own durations (the rows hold them); the phases decide when each plays.`)}\n`;
    const keeper = `# Where the rounds have got to (ours). A hard wipe resets the phase and rebuilds the scripts that wrote since it started; this script has no thread of
# its own and writes no row of its own (the phase's thread starts the sequences), so what it remembers survives the reset, and the phase
# starts again at the round it was in.
int at = 0

def round_at():
    return at

def enter(n):
    at = n`;
    write(`${sub}/${SEQ}.es`, `${header}\n@activity_bundle(${hex(BUNDLE.seq)})\n${e.emitDecls()}\n\n${keeper}\n\n${defs.join("\n\n")}\n`);
  }
  for (const [cls, text] of classes) write(`${root}/${cls}.esu`, text);

  // ---- the phases
  const lastRound = rounds[rounds.length - 1];
  const handles = [...new Set(rounds.map((r) => handle(r.faction)))];
  const S = (n) => `${SEQ}.start_${n}()`;
  const D = (n) => `sleep_until(${SEQ}.done_${n}())`;
  const play = (n) => [S(n), D(n)];
  const main = spec.played ? ["# the intro ran in pregame (see the intro phase): the rounds run active, and going active spawns the party", "c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.active)"] : [];
  const ind = "    ";
  rounds.forEach((r) => {
    const H = handle(r.faction);
    const p = `r${r.n}`;
    const L = [];
    if (r.n >= 2) {
      // a round entered again after a hard wipe starts at its own objective: the party is already in the arena, so no airlock
      L.push(`if ${SEQ}.round_at() < ${r.n}:`, `    airlock_objective.announce()`, `    ${S("seq_airlock")}`, `    sleep_until(airlock_player_monitor.test_any_inside())  # ${AIRLOCK_STANDIN}`, `    airlock_objective.finish()`);
    }
    L.push(`${SEQ}.enter(${r.n})`, `round_${r.n}_objective.announce()`);
    if (r.n === 1) L.push("insertion_point()");
    L.push(`sleep(${OURS.roundSeqAfter})  # open value: ours (the capture shows 7 to 8 s after the round objective)`);
    if (roundSeq(r)) L.push(...play(roundSeq(r)));
    if (r.intro !== false && !r.final) L.push(...play(`seq_${r.faction}`), ...play("seq_salutation"), `sleep(${OURS.doorBeforeCue})  # open value: ours`, `${H}.${p}_door()`, "sleep(1)  # open value: ours");
    else L.push(`${H}.${p}_door()`);
    L.push(S("music_cue"));
    if (!r.boss) {
      const ev = [];
      if (r.pre) ev.push({ at: OURS.preAfterCue, code: [`${H}.${p}_pre()`] });
      ev.push({ at: OURS.wave1AfterCue, code: [`${H}.${p}_wave1()`] });
      L.push(...timeline(ev, ""));
      L.push(`sleep_until(${H}.${p}_wave1_down())`, S(`seq_wave_start_${r.faction}`), `sleep(${OURS.wave2AfterStart})`, `${H}.${p}_wave2()`);
      if (r.twist) L.push(S(TWIST_SEQ[r.twist]), `${H}.${p}_twist_begin()`, `sleep_until(${H}.${p}_twist_done())`, S("seq_success"));
      L.push(`sleep_until(${H}.${p}_wave2_down())`, `${H}.${p}_wave3()`, `sleep_until(${H}.${p}_wave3_down())`);
    } else {
      const b = r.boss;
      const ev = [{ at: 0, code: [`${H}.${p}_cinematic()`, S(b.seq)] }];
      if (r.pre) ev.push({ at: OURS.preAfterCue, code: [`${H}.${p}_pre()`] });
      if (b.first) ev.push({ at: 0, code: [`${H}.${p}_first()`] });
      ev.push({ at: b.bossAt ?? OURS.bossAfterCue, code: [`${H}.${p}_boss()`] });
      const addsAt = b.addsAt ?? OURS.addsAfterCue;
      ev.push({ at: b.fadeAt ?? addsAt, code: [`${H}.${p}_fade()`] });
      ev.push({ at: addsAt, code: [`${H}.${p}_adds()`] });
      L.push(...timeline(ev, ""));
      if (b.twist) {
        // the twist of a boss round comes late (the captures show it a long way into the fight): ours, once the adds are down
        L.push(`sleep_until(${H}.${p}_adds_down())`, S(TWIST_SEQ[b.twist]), `${H}.${p}_twist_begin()`, `sleep_until(${H}.${p}_twist_done())`, S("seq_success"));
      }
      L.push(`sleep_until(${H}.${p}_adds_down())`, `sleep_until(${H}.${p}_boss_down())`);
      if (b.first) L.push(`sleep_until(${H}.${p}_first_down())`);
    }
    L.push(`${H}.${p}_exit()`, `round_${r.n}_objective.finish()`, ...play("seq_round_end"));
    // a hard wipe starts this phase again from its first line; the rounds before the one the party was in are skipped (ours: where the
    // party was is remembered in the sequences script, which the reset does not rebuild)
    main.push(`# ---- round ${r.n}: ${r.faction}${r.boss ? ` boss (${r.boss.squad})` : r.twist ? ` with the ${r.twist} twist` : ""}${r.last ? ", the last round" : ""}`, `if ${SEQ}.round_at() <= ${r.n}:`, ...L.map((l) => `    ${l}`));
  });
  main.push("# ---- the last airlock and the victory line", "airlock_objective.announce()", S("seq_airlock"), `sleep_until(airlock_player_monitor.test_any_inside())  # ${AIRLOCK_STANDIN}`, "airlock_objective.finish()", ...play("seq_victory"));
  const nRounds = rounds.length;
  const prefix = `${dest}_mission`;
  const mission = (i, name, head, decls, handlesList, bodyLines, extra = "", hard = false) => write(`${sub}/${prefix}${i}.esp`, `${HDR.trim()}\n#\n# es\\${dest}\\${dest}\\${prefix}${i}.esp\n#\n${comment(head)}\n\n${hard ? "@hard_wipe()\n" : ""}${decls.join("\n")}\n${handlesList.map((h) => `encounter_handle ${h}`).join("\n")}\n\nscript init(): pass\n\n${extra || "script complete(): pass"}\n\nscript main():\n${bodyLines.map((l) => (l ? `    ${l}` : l)).join("\n")}\n`);

  mission(1, "phase_prison_intro", `Phase 1, phase_prison_intro: the start of ${spec.title} (level ${spec.level}; the captures' ${spec.capture}). ${spec.played ? "Once the party is ready the intro cinematic plays (the phase holds only that cinematic and its group row), still in pregame, before the party spawns: going active first spawns the party, the cinematic then fades the screen out and nothing in this one-area world lifts the fade. The next phase goes active." : "Once the party is ready the activity goes live and the intro cinematic plays (the phase holds only that cinematic and its group row)."} It is done once every player has watched or skipped it${spec.played ? " (or after 180 s, ours)" : ""}; the lab assist releases it.`, [`${cutscene} intro`], [], ["sleep_until(c_player_script_utilities.all_players_are_ready())", ...(spec.played ? [] : ["c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.active)"]), "intro.play()", spec.played ? "sleep_until_timeout(intro.done(), 180)  # open value: ours, for a client that never reports it done" : "sleep_until(intro.done())"]);

  mission(2, "phase_prison_main", `Phase 2, phase_prison_main: the ${nRounds} rounds of ${spec.title} in the order the capture of ${spec.capture} shows, then the last airlock. Each round: from round 2 on the airlock objective and seq_airlock and a wait for the players (${AIRLOCK_STANDIN}); then the round's objective; ${OURS.roundSeqAfter} s later the round's opening line, the faction's line and the salutation, the door, the music cue, and about ${OURS.wave1AfterCue} s after the cue wave 1. Waits on squads are the shared rule (carry.mjs: a squad counts as fallen once reported and held at 0 for 3 s; a squad never reported is carried on after 60 s, never a boss or the last fight). Then seq_wave_start_<faction>, wave 2 ${OURS.wave2AfterStart} s later together with the round's twist (destroy, defend or vip; each ends with seq_success), then wave 3, then seq_round_end. Round 1 has no twist. A boss round places the boss squad ${OURS.bossAfterCue} s after the cue and its adds about ${OURS.addsAfterCue} s after it. Which squads come in which wave is the capture's; every offset and wait threshold here is ours. A hard wipe resets this phase (the same annotation the strikes' phases carry) and its squads: the phase starts again from its first line, so each round is guarded by where the party was (a counter in the sequences script, which the reset does not rebuild) and the party resumes in the same round with the same faction, twist and squads, without the airlock (ours). Not written: the step-start incidents and the lifetime value between rounds (client and host details), the airlock's nav point, the hop-ons and the field volumes.`,
    [...Array.from({ length: nRounds }, (_, i) => `${obj.cls} round_${i + 1}_objective`), `${obj.cls} airlock_objective`, "trigger_volume airlock_trigger_volume", "player_monitor airlock_player_monitor bind(airlock_trigger_volume)"],
    [...handles, SEQ], main, "", true);

  const chest = ["o_chest", "o_chest_1", "o_chest_2"];
  mission(3, "phase_prison_treasure_room", `Phase 3, phase_prison_treasure_room: the treasure room of ${spec.title}. The treasure room objective starts, the chests are made (o_chest, o_chest_1, o_chest_2; the chest controller, the floor door and the lighting controller are not written), the music cue and seq_treasure_room play. Ours, a stand-in: the room ends when a player stands in its volume or the chest is used (the capture does not show which; the lab assist releases either), and the activity is then complete; the lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
    [`${obj.cls} treasure_room`, ...chest.map((c) => `object ${c}`), "trigger_volume tv_treasure_room", "player_monitor pm_treasure_room bind(tv_treasure_room)", "interactable chest_use"],
    [SEQ],
    ["treasure_room.announce()", ...chest.map((c) => `${c}.create()`), "chest_use.enable_all_players()", ...play("music_cue").slice(0, 1), S("seq_treasure_room"), `sleep_until(pm_treasure_room.test_any_inside() or chest_use.is_active())  # ours: a stand-in for what completes the treasure room`, "treasure_room.finish()", "sleep(3)", "set_activity_complete()"],
    `script complete():\n    c_lifetime_script_utilities.get_lifetime_sensor().end_game(30)  # the #506 scripts' usage (e.g. cosmo_portal_2), unverified\n\ndef user_import():\n    chest_use.import_only_bind(o_chest)`);

  // ---- the root
  write(`${root}/${dest}.es`, `${HDR.trim()}
#
# es\\${dest}\\${dest}.es
#
${comment(`${spec.title}, the Prison of Elders level the live captures call level ${spec.level} (activity row ${spec.row}, hash ${hex(spec.hash)}; world ${WORLD}). The root declares the three phase rows of its bundle (arena_champion: the FNV-1 of that name is the bundle's group id, 0x31c6d538) in the order they are played, and each phase is the mission file beside it: phase_prison_intro, phase_prison_main (all ${nRounds} rounds) and phase_prison_treasure_room. The start is the prison region, slice set 8 (the FNV-1 of "prison" is the slice set's region hash). Authored for this project from the rows of the content export and the order of one live capture (Xbox 360, build 51539); the squads, twists and bosses are that capture's, the offsets and waits are ours. It is not Bungie's script (see the README beside the scripts).`)}

@activity_bundle("${WORLD}")
@activity("${dest}")
@start_slice("${REGION}", "phase_prison_intro")
@phase("phase_prison_intro", "${REGION}")
@phase("phase_prison_main", "${REGION}")
@phase("phase_prison_treasure_room", "${REGION}")

${prefix}1 phase_prison_intro
${prefix}2 phase_prison_main
${prefix}3 phase_prison_treasure_room

@startup()
script ss_${dest}():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)
`);
  return { dest, rounds: nRounds, bundles: bundleText.size + 1 };
}

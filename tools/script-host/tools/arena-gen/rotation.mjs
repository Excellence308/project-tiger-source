// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Level 28. Draw one permutation each for rooms and objectives, plus an independent
// final boss. These choices live beside the checkpoint, outside the wiped phase.
const twists = ["vip", "destroy", "defend"];
const seq = "arena_champion_sequences";
// Where a room's teleport puts people: four objects of the room's bundle. The effect makes a teleporter on the player,
// and the client (56578 0x6bb980) takes one of the destinations of its channel that stand, at random. It moves nobody
// if there is none, and looks in the whole world: so only the room that is played has them, or who is late may end up in another
// one, behind a shut door.
const places = [2, 3, 4, 5].map(n => `teleport_${n}`);
const indent = lines => lines.map(l => "    " + l);
const permutations = a => a.length ? a.flatMap(x =>
  permutations(a.filter(y => y !== x)).map(tail => [x, ...tail])) : [[]];

export function choices() {
  const lines = ["int boss = 0"];
  const draws = [];
  for (const [key, count] of [["room", 4], ["task", 3]]) {
    const orders = permutations(Array.from({ length: count }, (_, i) => i + 1));
    lines.push(`int ${key}_order = 0`);
    for (let i = 1; i <= count; i++) lines.push(`int ${key}${i} = 0`);
    draws.push(`${key}_order = mathlib.random_int_inclusive(1, ${orders.length})`);
    orders.forEach((order, i) => draws.push(`if ${key}_order == ${i + 1}:`,
      ...indent(order.map((n, j) => `${key}${j + 1} = ${n}`))));
  }
  return [...lines, "", "def choose():", "    if boss == 0:",
    ...indent(indent([...draws, "boss = mathlib.random_int_inclusive(1, 4)"]))].join("\n");
}

// Reuse captured wave sets and the standard (non-weekly) boss of each bundle.
// Hive has no standard boss capture here. Use its own opening wave as support.
export function pool(levels, rounds) {
  return rounds.filter(r => r.waves).flatMap(({ faction, waves, pre }) => {
    const boss = levels.flatMap(l => l.rounds).find(r => r.faction === faction &&
      r.boss?.squad === (faction === "vex" ? "sq_boss_1" : "sq_boss"))?.boss ??
      { cinematic: "hive_intro", seq: "seq_hive_boss", squad: "sq_boss", adds: waves[0] };
    return [
      { faction, waves, pre, n: 1 },
      ...twists.map((twist, i) => ({ faction, twist, n: i + 2,
        twistSquads: twist === "vip" ? [`vip_${faction}_major`, ...(faction === "vex" ? ["vip_vex_cloud"] : [])] : undefined })),
      { faction, boss, final: true, last: true, n: 5 },
    ];
  });
}

// Our travel allowance starts with the open door. A missing monitor report
// must never pull someone already inside. Let the client filter by volume.
export function transfer(pm, tv, filter, effect) {
  return `    sleep_until_timeout(${pm}.test_any_inside() and ${pm}.test_all_inside(), 30)
    if not ${pm}.test_any_inside() or not ${pm}.test_all_inside():
        ${filter}.clear()
        ${filter}.add_all_players()
        ${filter}.leave_out(${tv})
        ${effect}.set_filter_once(${filter})
        sleep(2)
        ${effect}.clear_filter()
        sleep_until(${pm}.test_any_inside())`;
}

// One room of the arena. The Taken world (taken.mjs) has the same rows, and its own class for the gift.
export function room(f, field, world = "arena_champion") {
  return `trigger_volume tv_${f}
player_monitor pm_${f} bind(tv_${f})
object_filter of_teleport
hop_on ho_teleport_${f}
${places.map(p => `object ${p}`).join("\n")}
object ${f}_dome
object o_warden  # Variks' Servitor, 3 m past the field door: in the way until he has spoken
object o_door_block  # with the next one: an invisible wall at him, across the tunnel (seen in the lab, 56578)
object o_door_block_1
${world}_gift wardens_gift

def world_up():
    if not ${field}.is_alive():
        ${field}.create()
    if not ${f}_door.is_alive():
        ${f}_door.create()
    if ${f}_dome.is_alive():
        ${f}_dome.delete_object()

def open_field(final):
    if final:
        ${f}_dome.create()
        ${f}_dome.set_device_position(0)
    else:
        o_warden.create()
        o_warden.set_device_position(0.05)  # recorded: in every round with waves, in no boss's
        o_door_block.create()
        o_door_block_1.create()
    ${field}.set_device_position(1)
${places.map(p => `    ${p}.create()`).join("\n")}

def give_gift():
    wardens_gift.give()

def clear_way():
    o_door_block.delete_object()
    o_door_block_1.delete_object()
    o_warden.set_device_position(1)  # recorded: 14.6 s after the field door, 8 s before the room's own

def enter_field():
    # ours: in footage of the original he is gone about 15 s after the field door opened; here he hovers at the end of the tunnel for good
    o_warden.delete_object()
    sleep(2)
    ${f}_door.set_device_position(1)
${transfer("pm_" + f, "tv_" + f, "of_teleport", "ho_teleport_" + f)}
    ${f}_door.set_device_position(0)

def open_hatch():
    ${f}_dome.set_device_position(1)

def clear_hatch():
    ${f}_dome.delete_object()

def return_door():
    ${f}_door.set_device_position(1)

def close_field():
    wardens_gift.take_away()
${places.map(p => `    ${p}.delete_object()`).join("\n")}
    o_warden.delete_object()
    o_door_block.delete_object()
    o_door_block_1.delete_object()
    ${f}_door.set_device_position(0)
    sleep(1.8)
    ${field}.set_device_position(0)`;
}

export function rotation(rounds, timing, twistSeq) {
  const fields = rounds.filter(r => r.waves);
  const dispatch = (key, call) => fields.flatMap(({ faction }, i) =>
    [`if ${seq}.${key} == ${i + 1}:`, ...indent(call(`arena_champion_${faction}`, faction))]);
  const start = name => `${seq}.start_${name}()`;
  const play = name => [start(name), `sleep_until(${seq}.done_${name}())`];
  const defs = ["script complete(): pass", "", "def airlock():", "    airlock_objective.announce()",
    "    " + start("seq_airlock"), transfer("airlock_player_monitor", "airlock_trigger_volume", "of_center_teleport", "ho_center_teleport"),
    "    airlock_objective.finish()"];
  defs.push("", "def waves_done(n):", ...indent(fields.flatMap(({ n }) => [`if ${seq}.round_at() == ${n}:`, `    round_${n}_objective.count(n)`])));
  for (const { faction, pre } of fields) {
    const h = `arena_champion_${faction}`;
    defs.push("", `def fight_${faction}(task):`, ...indent([
      ...play("seq_" + faction), ...play("seq_salutation"), `${h}.clear_way()`, `sleep(${timing.doorBeforeCue})`,
      `${h}.enter_field()`, start("music_cue"),
      ...(pre ? [`sleep(${timing.preAfterCue})`, `${h}.r1_pre()`] : []),
      `sleep(${timing.wave1AfterCue - (pre ? timing.preAfterCue : 0)})`, `${h}.r1_wave1()`,
      `sleep_until(${h}.r1_wave1_down())`, "waves_done(1)", start("seq_wave_start_" + faction),
      `sleep(${timing.wave2AfterStart})`, `${h}.r1_wave2()`,
      ...twists.flatMap((twist, i) => [`if task == ${i + 1}:`, ...indent([
        start(twistSeq[twist]), `${h}.r${i + 2}_twist_begin()`, `sleep_until(${h}.r${i + 2}_twist_done())`, start("seq_success")])]),
      `sleep_until(${h}.r1_wave2_down())`, "waves_done(2)", `${h}.r1_wave3()`, `${h}.give_gift()`, `sleep_until(${h}.r1_wave3_down())`, "waves_done(3)"]));
  }
  const main = ["c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.active)",
    `${seq}.choose()`, ...fields.map(r => `arena_champion_${r.faction}.world_up()`)];
  rounds.forEach(({ n, last }) => {
    const key = last ? "boss" : `room${n}`;
    const line = last ? "seq_round_final" : `seq_round_${n}`;
    main.push(`if ${seq}.round_at() <= ${n}:`, ...indent([
      `${seq}.enter(${n})`, `round_${n}_objective.announce()`, ...(n === 1 ? ["insertion_point()"] : []),
      `sleep(${timing.roundSeqAfter})`, start(line),
      ...dispatch(key, h => [`${h}.open_field(${last})`]), `sleep_until(${seq}.done_${line}())`,
      ...dispatch(key, (h, f) => last ? [
        `${h}.enter_field()`, start("music_cue"), `${h}.r5_cinematic()`, start(`seq_${f}_boss`),
        `${h}.open_hatch()`, `sleep(${timing.bossAfterCue})`, `${h}.r5_boss()`,
        `sleep(${timing.freezeAfterBoss})`, `${h}.r5_boss_freeze()`,
        `sleep_until_timeout(${h}.r5_film_over(), ${timing.filmLimit})`, `sleep(${timing.afterFilm})`, `${h}.r5_boss_free()`,
        `${h}.clear_hatch()`, `${h}.r5_fade()`, `sleep_until(${h}.r5_adds_time())`, `${h}.r5_adds()`,
        `sleep_until(${h}.r5_boss_down())`, `${h}.r5_adds_kill()`, "sleep(0.8)",
      ] : [`fight_${f}(${n === 1 ? "0" : seq + ".task" + (n - 1)})`]),
      `round_${n}_objective.finish()`, ...dispatch(key, h => [`${h}.return_door()`]),
      start("seq_round_end"), `${seq}.pay_round()`, `sleep_until(${seq}.done_seq_round_end())`, "airlock()", ...dispatch(key, h => [`${h}.close_field()`]),
    ]));
  });
  return { main: [...main, ...play("seq_victory")], extra: defs.join("\n") };
}

// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { loadWorld, Bundle, L, HDR, OUT, write } from "./lib.mjs";
import { esus, root, mission, encounter, deviceOrders } from "./common.mjs";
const W = "strike_reliquary";
const world = loadWorld(W);
esus(W);
write(`${OUT}/${W}/es/${W}/${W}_warsat.esu`, `${HDR}#
# es\\${W}\\${W}_warsat.esu
#
# The strike's own Warsat (pf_private_countdown_hive_shore): it falls, the fight starts when a player reaches it, and its bar
# (the game's own, "Transmatting WARSAT") fills while somebody stands in the ring. The rows are the package's; the orders are
# the patrol Warsat's (ambient_cosmo_event_warsat_only_3.esu); the times and what starts it are ours. In the original a Ghost
# starts it: that is the row gl_countdown_ghost, a ghost link, which no script type reads.

static_array<object, 5> o_warsat_cover
object o_event_countdown_object_spawner
object o_event_countdown_beacon
capturable _zone
player_trigger pt_event_engaged

def user_import():
    _zone.import_only_bind(o_event_countdown_object_spawner)

def move(position):
    o_event_countdown_object_spawner.set_device_position(position)
    for cover in o_warsat_cover:
        cover.set_device_position(position)

def falls():
    o_event_countdown_object_spawner.create()
    _zone.reset()
    _zone.lock()  # until a player is there
    for cover in o_warsat_cover:
        cover.create()
    sleep(13)
    move(0.1)
    o_event_countdown_beacon.create()
    pt_event_engaged.reset()
    sleep_until_timeout(pt_event_engaged.is_triggered(), 90)
    _zone.unlock()
    o_event_countdown_object_spawner.set_device_position(0.2)

# One player fills the bar in about three minutes; should the word of a full bar never come, the strike goes on after four.
def spent():
    sleep_until_timeout(_zone.is_captured(), 240)
    move(0.3)
    o_event_countdown_beacon.set_device_position(1)
`);
const LIVE = `    sleep_until(c_player_script_utilities.all_players_are_ready())
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.active)
`;

{ // hive shore
  const B = new Bundle(world, 0x3e36929d);
  const w1 = B.sq("sq_warsat_wave1(_.*)?");
  const w2 = B.sq("sq_warsat_wave2(_.*)?", "sq_warsat_cutter(_1)?");
  const w3 = B.sq("sq_warsat_wave3(_.*)?", "sq_warsat_skiff");
  B.one("o_pod_door");
  B.one("pt_door_entry");
  for (const d of ["device_hive_shore_door", "device_door_rumble"]) B.one(d);
  encounter(W, "enc_hive_shore_reliquary", "0x3E36929D", `The Hive shore: the encounter of warsat_hiveshore and goto_hiveshore, in the bundle whose group id is 0x3e36929d (slice set 120, region hive_shore; its name was not found, so the file name is ours and the bundle is written as its hash). The Warsat (pf_private_countdown_hive_shore) falls, its three waves come once a player reaches it, and it is done when they are dead and its bar is full; the war satellite's three waves (the squads named sq_warsat_wave1 to 3 with their anchors, two cutters and a skiff), and the pod door (o_pod_door, with the volume pt_door_entry) the party opens to leave. The bundle holds a Taken and a Fallen variant of each wave (sq_taken_warsat_*, sq_fallen_warsat_*) and a private countdown prefab: only the unprefixed squads are placed, which of the three the strike plays is open. Authored from the row names; the order inside a wave is ours. Not written: the countdown prefab's sequences, monitor and trigger, the blight prefabs, the Taken mines, the ammo crates and the fx object. The Hive shore door and its rumble are device rows, ordered at the moments one run of the live capture has them: the door open on the way to the Hive shore, the rumble on as the pod door objective is shown and off about two seconds later (inferred: nothing the capture shows ends it). One run of the live capture lowers the door to 0.45 as the rumble starts; not written, so that nobody is shut out.`,
    B.decls().replace(/^/, "bool warsat_done = false\n") + `interactable _pod_use\n${W}_warsat pf_private_countdown_hive_shore\n`, `
def user_import():
    _pod_use.import_only_bind(o_pod_door)

def begin_warsat():
    sc_warsat.wake()

script sc_warsat():
    pf_private_countdown_hive_shore.falls()
    fight(${L(w1)})
    fight(${L(w2)})
    fight(${L(w3)})
    pf_private_countdown_hive_shore.spent()
    warsat_done = true

def warsat_cleared():
    return warsat_done

# The wait on the door's volume is a blocking def, not a polled one: the shared pass (arm.mjs) arms a trigger only in front
# of a sleep_until it can see, and a trigger nobody armed never fires, so the door was never placed. Ours.
def wait_door():
    sleep_until(pt_door_entry.is_triggered())

def arm_door():
    o_pod_door.create()
    _pod_use.enable_all_players()

def door_used():
    return _pod_use.is_active()

${deviceOrders({
  open_shore_door: [["device_hive_shore_door", 1]],
  start_rumble: [["device_door_rumble", 1]],
  stop_rumble: [["device_door_rumble", 0]],
})}`);
}
{ // mind a
  const B = new Bundle(world, 0x31978f1d);
  const fodder = B.sq("sq_mind_a_fodder((?!taken).)*");
  const halls = B.sq("sq_mind_a_vents(_1)?", "sq_mind_a_hallway_shanks");
  const blight = B.sq("sq_mind_a_blight.*");
  const arcs = B.sq("sq_mind_a_arc_hall(_[12345])?");
  const fallen = B.sq("sq_mind_a_fallen.*");
  B.one("pt_sq_mind_a_fodder");
  const full = (names) => names.map((n) => `device_mind_a_${n}`);
  const [story, lightning] = full(["story_door", "arc_lightning_1"]);
  const ways = full(["jeffriestubes_door", "exit_1", "exit_2"]);
  const carry = [
    ...full(["strikeroom_uppertubes_rear", "strikeroom_uppertubes", "strikeroom_specialtube_upper"]).map((d) => [d, 0.87]),
    ...full(["strikeroom_lowertubes_rear", "strikeroom_lowertubes"]).map((d) => [d, 0.65]),
    ...full(["strikeroom_specialtube"]).map((d) => [d, 0.4]),
    ...full(["strikeroom_cores_rear", "strikeroom_cores"]).map((d) => [d, 1]),
  ];
  const main = [1, 2, 3].flatMap((i) => [[`device_mind_a_mainroom_lowertubes_${i}`, 0.65], [`device_mind_a_mainroom_uppertubes_${i}`, 1], [`device_mind_a_mainroom_cores_${i}`, 1]]);
  const closed = [lightning, ...carry.map(([d]) => d), ...main.map(([d]) => d)];
  for (const d of [story, ...ways, ...closed]) B.one(d);
  encounter(W, "enc_mind_a_reliquary", "0x31978F1D", `Mind A: the encounter of access_minda, in the bundle whose group id is 0x31978f1d (slice set 128, region mind_a; its name was not found, so the file name is ours). The fodder squads at the room's volume, the vent and hallway shanks, the blight squads and the arc hall, then the Fallen. The Taken fodder squads (names with taken) are not placed. Authored from the row names (objective_reliquary_mind_a is the bundle's one objective); the order of the squads is ours. Not written: the shank spawn machines, the arc fences and arc hallway objects, the carried object and its receptacles (specops_carry_seraph), the destructible placement, the blight and polyp prefabs, the Taken mines and the ammo crates. The doors, tubes and cores of the room are device rows, ordered at the moments one run of the live capture has them: the story door open on the way to Mind A, the two exits and the service tube door open as the Mind A phase starts (the capture has them at the carry objective, which our script only reaches after a fight), the strike room's tubes and cores as the carry objective is shown, the arc lightning and the main room's tubes and cores as the containing objective is shown (inferred: the capture has the main room\'s a few seconds apart during that fight). One run of the live capture raises the grenade blocker during the phase; not written, so that nobody is shut out. The strike door, the elevator, the entry door and the special core are not ordered (the capture does not show them).`,
    B.decls().replace(/^/, "bool fodder_done = false\nbool blight_done = false\nbool fallen_done = false\n"), `
def begin_fodder():
    sc_fodder.wake()

script sc_fodder():
    sleep_until(pt_sq_mind_a_fodder.is_triggered())
    fight(${L(fodder)})
    fight(${L(halls)})
    fodder_done = true

def fodder_cleared():
    return fodder_done

def begin_blight():
    sc_blight.wake()

script sc_blight():
    fight(${L(blight)})
    fight(${L(arcs)})
    blight_done = true

def blight_cleared():
    return blight_done

def begin_fallen():
    sc_fallen.wake()

script sc_fallen():
    fight(${L(fallen)})
    fallen_done = true

def fallen_cleared():
    return fallen_done

${deviceOrders({
  open_story: [[story, 1]],
  close_ways: closed.map((d) => [d, 0]),
  open_ways: ways.map((d) => [d, 1]),
  open_carry: carry,
  open_main: [[lightning, 1], ...main],
})}`);
}
{ // crypt
  const B = new Bundle(world, 0xd420fc29);
  const s1 = B.sq("sq_stage1_minigunners(_[1-7])?");
  const s2 = B.sq("sq_stage2_exploders(_[1-7])?");
  const s3 = B.sq("sq_stage3_snipers(_[1-5])?");
  const intro = B.sq("sq_intro_servitor_[12]");
  const anchor = B.sq("test_squad_anchor");
  const ultra = B.pick(2, "test_squad_anchor__ultra")[0];
  const variable = B.sq("sq_fallen_variable(_1|_2|_2a)?");
  const lights = (side, parts) => parts.map((p) => `device_crypt_lights_arena${side}_${p}`);
  const right = lights("right", ["floor", "stairs", "ceiling", "hall"]);
  const left = lights("left", ["floor", "stairs", "ceiling", "pillar", "pillar_1"]);
  for (const d of ["device_crypt_transition_door", ...right, ...left]) B.one(d);
  encounter(W, "enc_crypt_reliquary", "0xD420FC29", `The crypt: the encounter of fodder_crypt and kill_crypt, in the bundle whose group id is 0xd420fc29 (slice set 40, region crypt; its name was not found, so the file name is ours). Three stages of Fallen fodder (minigunners, exploders, snipers), the two servitors of the intro, and the boss fight: the Fallen variable squads, then the anchor squad with its ultra (the row is named test_squad_anchor in the content; that it is the boss is our reading and stays open: it has the only ultra of the bundle). The Taken variable squads (names with taken) are not placed. Authored from the row names; the order of the squads is ours. Not written: the shank spawn machines, the covers, shank doors, capacitors and arcs, the slide and freeze hop-ons, the boss arena monitor, the blight prefab and the Taken mines. The transition door and the arena\'s lights are device rows: one run of the live capture creates the door and the right side\'s lights at 1 while the party is still in Mind A, turns the right side off and the left on during the boss fight (that this is as the anchor squad comes is inferred) and all off at its end. The later light changes and the two arena pillars of that run follow the boss\'s own progress and are not ordered; nor are the shank doors (object rows), which it moves with the arena\'s arc objects.`,
    B.decls().replace(/^/, "bool fodder_done = false\nbool intro_done = false\nbool boss_done = false\nobject o_crypt_entrance_door\n"), `
def begin_fodder():
    # the way into the crypt: stand-in, opened as the phase that walks in starts and never shut
    o_crypt_entrance_door.create()
    o_crypt_entrance_door.set_device_position(1)
    sc_fodder.wake()

script sc_fodder():
    fight(${L(s1)})
    fight(${L(s2)})
    fight(${L(s3)})
    fodder_done = true

def fodder_cleared():
    return fodder_done

def begin_intro():
    sc_intro.wake()

script sc_intro():
    fight(${L(intro)})
    intro_done = true

def intro_cleared():
    return intro_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    fight(${L(variable)})
    switch_lights()
    place_group(${L(anchor)})
    wait_fall(${ultra})
    boss_done = true

def boss_dead():
    return boss_done

${deviceOrders({
  open_way: [["device_crypt_transition_door", 1], ...right.map((d) => [d, 1]), ...left.map((d) => [d, 0])],
  switch_lights: [...right.map((d) => [d, 0]), ...left.map((d) => [d, 1])],
  lights_out: [...right, ...left].map((d) => [d, 0]),
})}`, { waitFall: true });
}

const phases = [
  ["goto_drysea_phase", "dry_sea"],
  ["warsat_hiveshore_phase", "hive_shore"],
  ["goto_hiveshore_phase_reliquary", "hive_shore"],
  ["access_minda_phase", "mind_a"],
  ["fodder_crypt_phase", "mind_a"],
  ["kill_crypt_phase", "crypt"],
  ["cleanup_crypt_phase", "crypt"],
];
root(W, {
  bundle: "strike_reliquary", title: "Fallen S.A.B.E.R.", activityNote: "activity 72 and the strike activities that name the same world",
  orderNote: "# The order, the start and the slices are capture (Xbox 360, build 51539, this same world; one run): the party starts in the dry sea (slice set 88; the activity table's own start, ball 8, is not where it starts) and moves 88, 120 (hive_shore), 128 (mind_a), 40 (crypt). A goto objective is active in the slice before its destination and is done by a trigger volume in the destination, so the crypt's fodder goto plays in mind_a (128), read from that rule and not seen as such; the other phases play in the slice their names carry.",
  start: ["dry_sea", phases[0][0]], phases,
  descs: ["through the Dry Sea to the Hive shore", "the war satellite's waves at the Hive shore", "the pod door, then to Mind A", "into Mind A: fodder, blight, the carry", "the crypt's fodder, to the catwalk", "the crypt's boss", "the end of the strike"],
});
mission(W, 1, 7, phases[0][0], "through the Dry Sea. Once the party is ready the activity goes live. The phase plays in the dry sea, slice set 88, where the party starts (capture, Xbox 360, build 51539). The first objective ends in its volume; the second (the bubble to the Hive shore) has no volume row and is bound to the phase's location row (hive_shore).",
  `strike_reliquary_goto goto_drysea
strike_reliquary_goto_area trigger_bubble_objective_hive_shore
location hive_shore
encounter_handle enc_hive_shore_reliquary`, `
script main():
${LIVE}    goto_drysea.announce()
    sleep_until(goto_drysea.reached())
    goto_drysea.finish()
    trigger_bubble_objective_hive_shore.announce()
    enc_hive_shore_reliquary.open_shore_door()
    sleep_until(trigger_bubble_objective_hive_shore.reached())
    trigger_bubble_objective_hive_shore.finish()
`, `
def user_import():
    trigger_bubble_objective_hive_shore.bind_area(hive_shore)
`);
mission(W, 2, 7, phases[1][0], "the war satellite at the Hive shore: three waves (enc_hive_shore_reliquary). That this phase comes before the pod door (the next one) is capture (Xbox 360, build 51539; ap_hiveshore_warsat is the phase's one nav point).",
  `strike_reliquary_objective generic_objective_hive_shore
encounter_handle enc_hive_shore_reliquary`, `
script main():
    generic_objective_hive_shore.announce()
    enc_hive_shore_reliquary.begin_warsat()
    sleep_until(enc_hive_shore_reliquary.warsat_cleared())
    generic_objective_hive_shore.finish()
`);
mission(W, 3, 7, phases[2][0], "leave the Hive shore. The first objective is an interaction (the pod door of the encounter, used once the party is at its volume; the objective's own object row is an encounter binding and is not used); the second is the bubble to Mind A, bound to the phase's location row (mind_a). The two ghost lights of the door (gl_hive_door_r, gl_hive_door_l) are not written.",
  `strike_reliquary_objective interactable_objective_hive_shore
strike_reliquary_goto_area trigger_bubble_objective_mind_a
location mind_a
encounter_handle enc_hive_shore_reliquary
encounter_handle enc_mind_a_reliquary`, `
script main():
    interactable_objective_hive_shore.announce()
    enc_hive_shore_reliquary.open_shore_door()
    enc_hive_shore_reliquary.start_rumble()
    sleep(2)  # the capture ends the rumble about 2.5 s after it starts
    enc_hive_shore_reliquary.stop_rumble()
    enc_hive_shore_reliquary.wait_door()
    enc_hive_shore_reliquary.arm_door()
    sleep_until(enc_hive_shore_reliquary.door_used())
    interactable_objective_hive_shore.finish()
    trigger_bubble_objective_mind_a.announce()
    enc_mind_a_reliquary.open_story()
    sleep_until(trigger_bubble_objective_mind_a.reached())
    trigger_bubble_objective_mind_a.finish()
`, `
def user_import():
    trigger_bubble_objective_mind_a.bind_area(mind_a)
`);
mission(W, 4, 7, phases[3][0], "Mind A. Four objectives in the order the capture shows them going active (Xbox 360, build 51539): the destructible (blight squads; its object row is an encounter binding and is not used), the carry to the exit (which ends in its volume), the containing of the fodder (generic_objective_contain1) and last a goto into the place (goto_mind_a). The order is capture, which puts the goto last where its name reads as first: whether it is a goto into the room or a marker of the end of the phase is open. What each objective asks is our reading of its name; the room-entry volume (pt_dialog_roomentry) is waited on before the fodder; the action point ap_contain_second and pt_bubble are not used.",
  `strike_reliquary_goto goto_mind_a
strike_reliquary_objective generic_objective_contain1
strike_reliquary_objective destructible_objective_mind_a
strike_reliquary_goto goto_carry_mind_a
trigger_volume tv_dialog_roomentry
player_trigger pt_dialog_roomentry bind(tv_dialog_roomentry)
encounter_handle enc_mind_a_reliquary
encounter_handle enc_crypt_reliquary`, `
script main():
    enc_mind_a_reliquary.close_ways()
    enc_mind_a_reliquary.open_story()
    enc_mind_a_reliquary.open_ways()
    destructible_objective_mind_a.announce()
    enc_crypt_reliquary.open_way()
    enc_mind_a_reliquary.begin_blight()
    sleep_until(enc_mind_a_reliquary.blight_cleared())
    destructible_objective_mind_a.finish()
    goto_carry_mind_a.announce()
    enc_mind_a_reliquary.open_carry()
    enc_mind_a_reliquary.begin_fallen()
    sleep_until(enc_mind_a_reliquary.fallen_cleared())
    sleep_until_timeout(goto_carry_mind_a.reached(), 180)  # ours: the waypoint is outside this volume
    goto_carry_mind_a.finish()
    sleep_until(pt_dialog_roomentry.is_triggered())
    generic_objective_contain1.announce()
    enc_mind_a_reliquary.open_main()
    enc_mind_a_reliquary.begin_fodder()
    sleep_until(enc_mind_a_reliquary.fodder_cleared())
    generic_objective_contain1.finish()
    goto_mind_a.announce()
    sleep_until(goto_mind_a.reached())
    goto_mind_a.finish()
`);
mission(W, 5, 7, phases[4][0], "the crypt's fodder. The phase plays in Mind A (slice set 128) and the objective ends in its volume on entering the crypt (slice set 40; capture, Xbox 360, build 51539, for the slices; the placement of the phase in 128 is read from the goto rule); the party fights the three stages of Fallen fodder (enc_crypt_reliquary) and crosses the catwalk (pt_catwalkentry) first. The ghost scan prefab (ghost_scan_crypt) is not written.",
  `strike_reliquary_goto trigger_volume_objective_crypt
encounter_handle enc_crypt_reliquary
trigger_volume tv_catwalkentry
player_trigger pt_catwalkentry bind(tv_catwalkentry)`, `
script main():
    enc_crypt_reliquary.open_way()
    trigger_volume_objective_crypt.announce()
    enc_crypt_reliquary.begin_fodder()
    sleep_until(enc_crypt_reliquary.fodder_cleared())
    sleep_until(pt_catwalkentry.is_triggered())
    sleep_until(trigger_volume_objective_crypt.reached())
    trigger_volume_objective_crypt.finish()
`);
mission(W, 6, 7, phases[5][0], "the crypt's boss. The intro objective (generic_objective_crypt_intro) holds the two servitors and goes active before the second (generic_objective_crypt; capture, Xbox 360, build 51539), which is the boss fight (the Fallen, then the anchor squad with its ultra).",
  `strike_reliquary_objective generic_objective_crypt_intro
strike_reliquary_objective generic_objective_crypt
encounter_handle enc_crypt_reliquary`, `
script main():
    generic_objective_crypt_intro.announce()
    enc_crypt_reliquary.begin_intro()
    sleep_until(enc_crypt_reliquary.intro_cleared())
    generic_objective_crypt_intro.finish()
    generic_objective_crypt.announce()
    enc_crypt_reliquary.begin_boss()
    sleep_until(enc_crypt_reliquary.boss_dead())
    enc_crypt_reliquary.lights_out()
    generic_objective_crypt.finish()
`);
mission(W, 7, 7, phases[6][0], "the end of the strike. The phase row carries nothing but its utilities: when the boss is down the strike is complete and the lifetime ends the game after the results (30 follows the #506 scripts' usage, unverified).",
  ``, `
script main():
    sleep(3)
    set_activity_complete()
`, "", true);

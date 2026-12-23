# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m1_launchtubes\act_moon_m1_launchtubes\bundle_43f9e8c0.es
#
# The launch tubes: in the bundle 0x43f9e8c0 (no name found for it), woken on entering slice 25 in
# the capture. The gate and the court take their tasks, delays and order from the 56578 reference
# notes of it, written here from tables. begin_gate() is the player back at the gate after the
# Hive cinematic: the three gate locks are deleted (the doors stand-in has made them with the
# other gate objects), two seconds on the gate's Knights and first thrall go in on their tasks,
# two on the thrall is retasked to the loiter task and the other three thralls come in on the
# objective a second apart (the reference only sets the objective; placing them there, on the
# first thrall's task, is ours: the original's gate fight has more thralls). The court: the turret
# group at pt_spawn_court_turret and the interior groups at pt_spawn_court_interior, each on its
# task, the volumes reset as the gate opens; the Knight (sq_court_high_b) goes in on its task when
# the party reaches the Ghost, its spawn performance started (place_knight(); the reference only
# sets the court groups' tasks; the original's Acolytes stand in the hall on arrival, so this
# places them at the same volumes). Written, ours: the helipad, tube and end squads, placed in the
# capture's order; the reference does not script them. The waits for a volume have no cap, as the
# reference has none. Not written: the gate's music, the Ghost's line and the tubes' ramps.

@activity_bundle(0x43f9e8c0)
bool helipad_done = false
object o_gate_lock01
object o_gate_lock02
object o_gate_lock03
squad sq_gate_knights
squad sq_gate_thrall_intro
squad sq_gate_thrall_a
squad sq_gate_thrall_c
squad sq_gate_thrall_d
squad sq_court_low_a
squad sq_court_high_a
squad sq_court_high_a_b
squad sq_court_high_b
performance sq_court_high_b_major_spawn_performance
trigger_volume tv_spawn_court_turret
player_trigger pt_spawn_court_turret bind(tv_spawn_court_turret)
trigger_volume tv_spawn_court_interior
player_trigger pt_spawn_court_interior bind(tv_spawn_court_interior)
squad sq_hp_1_troopers_l
squad sq_hp_1_troopers_r
squad sq_hp_2_thrall
squad sq_hp_3_thrall
squad sq_hp_2_troopers
squad sq_hp_2_troopers_tower
objective obj_launchtubes_ch01_m03_friendly
squad sq_tube_front
squad sq_tube_shuttle
squad sq_tube_rear
squad sq_tube_rear_upper
squad sq_tube_thrall_a
squad sq_tube_thrall_b
squad sq_tube_thrall_c
squad sq_end_right_a
squad sq_end_right_b
squad sq_end_right_thrall
squad sq_end_center_a
squad sq_end_center_b
squad sq_end_center_thrall
squad sq_end_exit_a
squad sq_end_exit_b
squad sq_end_exit_thrall
object o_gate_exit_ketch
object o_gate_exit
object o_gate_intro
object o_gate_blocker
act_moon_m1_launchtubes_squadwait cw_0
act_moon_m1_launchtubes_squadwait cw_1
act_moon_m1_launchtubes_squadwait cw_2
act_moon_m1_launchtubes_squadwait cw_3
act_moon_m1_launchtubes_squadwait cw_4
act_moon_m1_launchtubes_squadwait cw_5
act_moon_m1_launchtubes_squadwait cw_6
act_moon_m1_launchtubes_squadwait cw_7
act_moon_m1_launchtubes_squadwait cw_8
act_moon_m1_launchtubes_squadwait cw_9
act_moon_m1_launchtubes_squadwait cw_10
act_moon_m1_launchtubes_squadwait cw_11
act_moon_m1_launchtubes_squadwait cw_12
act_moon_m1_launchtubes_squadwait cw_13
act_moon_m1_launchtubes_squadwait cw_14
act_moon_m1_launchtubes_squadwait cw_15
act_moon_m1_launchtubes_squadwait cw_16
act_moon_m1_launchtubes_squadwait cw_17
act_moon_m1_launchtubes_squadwait cw_18
act_moon_m1_launchtubes_squadwait cw_19
act_moon_m1_launchtubes_squadwait cw_20
act_moon_m1_launchtubes_squadwait cw_21
act_moon_m1_launchtubes_squadwait cw_22

def arm_squad(sq):
    sq.set_objective(obj_launchtubes_ch01_m03_friendly)

# The wait on a squad (ours, see act_moon_m1_launchtubes_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_hp_1_troopers_l:
        cw_0.mark()
    if sq == sq_hp_1_troopers_r:
        cw_1.mark()
    if sq == sq_hp_2_thrall:
        cw_2.mark()
    if sq == sq_hp_3_thrall:
        cw_3.mark()
    if sq == sq_hp_2_troopers:
        cw_4.mark()
    if sq == sq_hp_2_troopers_tower:
        cw_5.mark()
    if sq == sq_tube_front:
        cw_6.mark()
    if sq == sq_tube_shuttle:
        cw_7.mark()
    if sq == sq_tube_rear:
        cw_8.mark()
    if sq == sq_tube_rear_upper:
        cw_9.mark()
    if sq == sq_tube_thrall_a:
        cw_10.mark()
    if sq == sq_tube_thrall_b:
        cw_11.mark()
    if sq == sq_tube_thrall_c:
        cw_12.mark()
    if sq == sq_end_right_a:
        cw_13.mark()
    if sq == sq_end_right_b:
        cw_14.mark()
    if sq == sq_end_right_thrall:
        cw_15.mark()
    if sq == sq_end_center_a:
        cw_16.mark()
    if sq == sq_end_center_b:
        cw_17.mark()
    if sq == sq_end_center_thrall:
        cw_18.mark()
    if sq == sq_end_exit_a:
        cw_19.mark()
    if sq == sq_end_exit_b:
        cw_20.mark()
    if sq == sq_end_exit_thrall:
        cw_21.mark()
    if sq == sq_court_high_b:
        cw_22.mark()
    pass

def squad_gone(sq):
    if sq == sq_hp_1_troopers_l:
        return cw_0.gone(sq_hp_1_troopers_l, "sq_hp_1_troopers_l", false, "")
    if sq == sq_hp_1_troopers_r:
        return cw_1.gone(sq_hp_1_troopers_r, "sq_hp_1_troopers_r", false, "")
    if sq == sq_hp_2_thrall:
        return cw_2.gone(sq_hp_2_thrall, "sq_hp_2_thrall", false, "")
    if sq == sq_hp_3_thrall:
        return cw_3.gone(sq_hp_3_thrall, "sq_hp_3_thrall", false, "")
    if sq == sq_hp_2_troopers:
        return cw_4.gone(sq_hp_2_troopers, "sq_hp_2_troopers", false, "")
    if sq == sq_hp_2_troopers_tower:
        return cw_5.gone(sq_hp_2_troopers_tower, "sq_hp_2_troopers_tower", false, "")
    if sq == sq_tube_front:
        return cw_6.gone(sq_tube_front, "sq_tube_front", false, "")
    if sq == sq_tube_shuttle:
        return cw_7.gone(sq_tube_shuttle, "sq_tube_shuttle", false, "")
    if sq == sq_tube_rear:
        return cw_8.gone(sq_tube_rear, "sq_tube_rear", false, "")
    if sq == sq_tube_rear_upper:
        return cw_9.gone(sq_tube_rear_upper, "sq_tube_rear_upper", false, "")
    if sq == sq_tube_thrall_a:
        return cw_10.gone(sq_tube_thrall_a, "sq_tube_thrall_a", false, "")
    if sq == sq_tube_thrall_b:
        return cw_11.gone(sq_tube_thrall_b, "sq_tube_thrall_b", false, "")
    if sq == sq_tube_thrall_c:
        return cw_12.gone(sq_tube_thrall_c, "sq_tube_thrall_c", false, "")
    if sq == sq_end_right_a:
        return cw_13.gone(sq_end_right_a, "sq_end_right_a", false, "")
    if sq == sq_end_right_b:
        return cw_14.gone(sq_end_right_b, "sq_end_right_b", false, "")
    if sq == sq_end_right_thrall:
        return cw_15.gone(sq_end_right_thrall, "sq_end_right_thrall", false, "")
    if sq == sq_end_center_a:
        return cw_16.gone(sq_end_center_a, "sq_end_center_a", false, "")
    if sq == sq_end_center_b:
        return cw_17.gone(sq_end_center_b, "sq_end_center_b", false, "")
    if sq == sq_end_center_thrall:
        return cw_18.gone(sq_end_center_thrall, "sq_end_center_thrall", false, "")
    if sq == sq_end_exit_a:
        return cw_19.gone(sq_end_exit_a, "sq_end_exit_a", false, "")
    if sq == sq_end_exit_b:
        return cw_20.gone(sq_end_exit_b, "sq_end_exit_b", false, "")
    if sq == sq_end_exit_thrall:
        return cw_21.gone(sq_end_exit_thrall, "sq_end_exit_thrall", false, "")
    if sq == sq_court_high_b:
        return cw_22.gone(sq_court_high_b, "sq_court_high_b", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_hp_1_troopers_l, "sq_hp_1_troopers_l", false, "") or held
        held = cw_1.observe(sq_hp_1_troopers_r, "sq_hp_1_troopers_r", false, "") or held
        held = cw_2.observe(sq_hp_2_thrall, "sq_hp_2_thrall", false, "") or held
        held = cw_3.observe(sq_hp_3_thrall, "sq_hp_3_thrall", false, "") or held
        held = cw_4.observe(sq_hp_2_troopers, "sq_hp_2_troopers", false, "") or held
        held = cw_5.observe(sq_hp_2_troopers_tower, "sq_hp_2_troopers_tower", false, "") or held
        held = cw_6.observe(sq_tube_front, "sq_tube_front", false, "") or held
        held = cw_7.observe(sq_tube_shuttle, "sq_tube_shuttle", false, "") or held
        held = cw_8.observe(sq_tube_rear, "sq_tube_rear", false, "") or held
        held = cw_9.observe(sq_tube_rear_upper, "sq_tube_rear_upper", false, "") or held
        held = cw_10.observe(sq_tube_thrall_a, "sq_tube_thrall_a", false, "") or held
        held = cw_11.observe(sq_tube_thrall_b, "sq_tube_thrall_b", false, "") or held
        held = cw_12.observe(sq_tube_thrall_c, "sq_tube_thrall_c", false, "") or held
        held = cw_13.observe(sq_end_right_a, "sq_end_right_a", false, "") or held
        held = cw_14.observe(sq_end_right_b, "sq_end_right_b", false, "") or held
        held = cw_15.observe(sq_end_right_thrall, "sq_end_right_thrall", false, "") or held
        held = cw_16.observe(sq_end_center_a, "sq_end_center_a", false, "") or held
        held = cw_17.observe(sq_end_center_b, "sq_end_center_b", false, "") or held
        held = cw_18.observe(sq_end_center_thrall, "sq_end_center_thrall", false, "") or held
        held = cw_19.observe(sq_end_exit_a, "sq_end_exit_a", false, "") or held
        held = cw_20.observe(sq_end_exit_b, "sq_end_exit_b", false, "") or held
        held = cw_21.observe(sq_end_exit_thrall, "sq_end_exit_thrall", false, "") or held
        held = cw_22.observe(sq_court_high_b, "sq_court_high_b", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_moon_m1_launchtubes: no squad report from the game yet in this world: waits hold")

def place_group(squads):
    for sq in squads:
        arm_squad(sq)
        carry_mark(sq)
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
            arm_squad(sq)
            carry_mark(sq)
            sq.place()

def place_squads(squads, groups):
    place_group(squads)
    place_arrays(groups)

def group_dead(squads):
    ok = true
    for sq in squads:
        if not squad_gone(sq):
            ok = false
    return ok

def arrays_dead(groups):
    ok = true
    for group in groups:
        for sq in group:
            if not squad_gone(sq):
                ok = false
    return ok

def squads_dead(squads, groups):
    a = group_dead(squads)
    b = arrays_dead(groups)
    return a and b

# Place a group (single squads and arrays of squads) and wait for it to be dead.
def fight(squads, groups):
    place_squads(squads, groups)
    sleep_until(squads_dead(squads, groups))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

# stand-in (ours): opened when the area's objective starts; the trigger is not in the rows
def open_doors():
    o_gate_exit_ketch.create()
    o_gate_exit_ketch.set_device_position(1)
    o_gate_exit.create()
    o_gate_exit.set_device_position(1)
    o_gate_intro.create()
    o_gate_intro.set_device_position(1)
    o_gate_blocker.create()
    o_gate_blocker.set_device_position(1)
    o_gate_lock01.create()
    o_gate_lock01.set_device_position(1)
    o_gate_lock02.create()
    o_gate_lock02.set_device_position(1)
    o_gate_lock03.create()
    o_gate_lock03.set_device_position(1)

def begin_helipad():
    helipad.wake()

script helipad():
    place_squads([sq_hp_1_troopers_l, sq_hp_1_troopers_r, sq_hp_2_thrall, sq_hp_3_thrall, sq_hp_2_troopers_tower], [])
    arm_squad(sq_hp_2_troopers)
    sq_hp_2_troopers.set_task("0xFD01CE49")  # ours (name match)
    carry_mark(sq_hp_2_troopers)
    sq_hp_2_troopers.place()
    sleep_until(squads_dead([sq_hp_1_troopers_l, sq_hp_1_troopers_r, sq_hp_2_thrall, sq_hp_3_thrall, sq_hp_2_troopers, sq_hp_2_troopers_tower], []))
    helipad_done = true

def begin_gate():
    open_gate.wake()
    at_spawn_court_turret.wake()
    at_spawn_court_interior.wake()

script open_gate():
    o_gate_lock01.delete_object()
    o_gate_lock02.delete_object()
    o_gate_lock03.delete_object()
    sleep(2)
    pt_spawn_court_turret.reset()
    pt_spawn_court_interior.reset()
    arm_squad(sq_gate_knights)
    arm_squad(sq_gate_thrall_intro)
    sq_gate_knights.set_task("0x08537110")
    sq_gate_knights.place()
    sq_gate_thrall_intro.set_task("0xEC99A71D")
    sq_gate_thrall_intro.place()
    sleep(2)
    arm_squad(sq_gate_thrall_c)
    sq_gate_thrall_c.set_task("0xA422EB12")  # ours: the intro thrall's task
    sq_gate_thrall_c.place()
    sq_gate_thrall_intro.set_task("0xA422EB12")
    sleep(1)
    arm_squad(sq_gate_thrall_d)
    sq_gate_thrall_d.set_task("0xA422EB12")  # ours: the intro thrall's task
    sq_gate_thrall_d.place()
    sleep(1)
    arm_squad(sq_gate_thrall_a)
    sq_gate_thrall_a.set_task("0xA422EB12")  # ours: the intro thrall's task
    sq_gate_thrall_a.place()

def court_interior_reached():
    return pt_spawn_court_interior.is_triggered()

script at_spawn_court_turret():
    sleep_until(pt_spawn_court_turret.is_triggered())
    arm_squad(sq_court_low_a)
    sq_court_low_a.set_task("0x229BBEA8")
    sq_court_low_a.place()

script at_spawn_court_interior():
    sleep_until(pt_spawn_court_interior.is_triggered())
    arm_squad(sq_court_high_a)
    sq_court_high_a.set_task("0x9F6DB313")
    sq_court_high_a.place()
    arm_squad(sq_court_high_a_b)
    sq_court_high_a_b.set_task("0x9F6DB313")
    sq_court_high_a_b.place()

# The Knight comes in when the player reaches the Ghost (the phase calls this once it has).
def place_knight():
    arm_squad(sq_court_high_b)
    sq_court_high_b.set_task("0x5DC1A5B7")
    carry_mark(sq_court_high_b)
    sq_court_high_b.place()
    sq_court_high_b_major_spawn_performance.start_performance("0x567ACCC7")

def begin_court():
    place_knight()
    rest_of_court.wake()

# Placed only (ours, capture): nothing waits on them.
script rest_of_court():
    fight([sq_tube_front, sq_tube_shuttle, sq_tube_rear, sq_tube_rear_upper, sq_tube_thrall_a, sq_tube_thrall_b, sq_tube_thrall_c], [])
    fight([sq_end_right_a, sq_end_right_b, sq_end_right_thrall, sq_end_center_a, sq_end_center_b, sq_end_center_thrall, sq_end_exit_a, sq_end_exit_b, sq_end_exit_thrall], [])

def knight_dead():
    return squads_dead([sq_court_high_b], [])

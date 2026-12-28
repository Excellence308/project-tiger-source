# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\moon_portal_2\moon_portal_2\enc_uppercitadel_portal2.es
#
# The upper citadel and the hall: the encounter of phase00 to phase02. The overlook Hive, the door
# panel, the three waves of the scan behind three gate locks and the lower hall's Hive. Which
# squad comes when, its task and the delays are stand-ins.

@activity_bundle("enc_uppercitadel_portal2")
objective obj_uppercitadel_trash
squad sq_overlook_hive01a
squad sq_overlook_hive01b
squad sq_overlook_hive02
squad sq_lowerhall_bouncer01
squad sq_lowerhall_hive01
squad sq_lowerhall_hive03
objective obj_uppercitadel_objective
squad sq_wave_left01
squad sq_wave_left02
squad sq_wave_left03
squad sq_wave_left_sustain01
squad sq_wave_left_sustain02
squad sq_wave_right01
squad sq_wave_right02
squad sq_wave_right03
squad sq_wave_right_sustain01
squad sq_wave_right_sustain02
squad sq_wave_rear01
squad sq_wave_rear02
squad sq_wave_rear03
squad sq_wave_rear04
squad sq_wave_boss
object o_gate_lock01
object o_gate_lock02
object o_gate_lock03
object o_door_dummy
object o_scan_sphere_1
object o_strike2_norender_scan
trigger_volume tv_room_b_spawn
player_trigger pt_room_b_spawn bind(tv_room_b_spawn)
trigger_volume tv_ogreroar01
player_trigger pt_ogreroar01 bind(tv_ogreroar01)
trigger_volume tv_ogreroar02
player_trigger pt_ogreroar02 bind(tv_ogreroar02)
moon_portal_2_interact pf_i_door_placement
moon_portal_2_squadwait cw_0
moon_portal_2_squadwait cw_1
moon_portal_2_squadwait cw_2
moon_portal_2_squadwait cw_3
moon_portal_2_squadwait cw_4
moon_portal_2_squadwait cw_5
moon_portal_2_squadwait cw_6
moon_portal_2_squadwait cw_7
moon_portal_2_squadwait cw_8
moon_portal_2_squadwait cw_9
moon_portal_2_squadwait cw_10
moon_portal_2_squadwait cw_11
moon_portal_2_squadwait cw_12
moon_portal_2_squadwait cw_13
moon_portal_2_squadwait cw_14
encounter_handle bundle_62b032e4  # recorded sequences

# The wait on a squad (ours, see moon_portal_2_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_wave_left01:
        cw_0.mark()
    if sq == sq_wave_left02:
        cw_1.mark()
    if sq == sq_wave_left03:
        cw_2.mark()
    if sq == sq_wave_left_sustain01:
        cw_3.mark()
    if sq == sq_wave_left_sustain02:
        cw_4.mark()
    if sq == sq_wave_right01:
        cw_5.mark()
    if sq == sq_wave_right02:
        cw_6.mark()
    if sq == sq_wave_right03:
        cw_7.mark()
    if sq == sq_wave_right_sustain01:
        cw_8.mark()
    if sq == sq_wave_right_sustain02:
        cw_9.mark()
    if sq == sq_wave_rear01:
        cw_10.mark()
    if sq == sq_wave_rear02:
        cw_11.mark()
    if sq == sq_wave_rear03:
        cw_12.mark()
    if sq == sq_wave_rear04:
        cw_13.mark()
    if sq == sq_wave_boss:
        cw_14.mark()
    pass

def squad_gone(sq):
    if sq == sq_wave_left01:
        return cw_0.gone(sq_wave_left01, "sq_wave_left01", false, "")
    if sq == sq_wave_left02:
        return cw_1.gone(sq_wave_left02, "sq_wave_left02", false, "")
    if sq == sq_wave_left03:
        return cw_2.gone(sq_wave_left03, "sq_wave_left03", false, "")
    if sq == sq_wave_left_sustain01:
        return cw_3.gone(sq_wave_left_sustain01, "sq_wave_left_sustain01", false, "")
    if sq == sq_wave_left_sustain02:
        return cw_4.gone(sq_wave_left_sustain02, "sq_wave_left_sustain02", false, "")
    if sq == sq_wave_right01:
        return cw_5.gone(sq_wave_right01, "sq_wave_right01", false, "")
    if sq == sq_wave_right02:
        return cw_6.gone(sq_wave_right02, "sq_wave_right02", false, "")
    if sq == sq_wave_right03:
        return cw_7.gone(sq_wave_right03, "sq_wave_right03", false, "")
    if sq == sq_wave_right_sustain01:
        return cw_8.gone(sq_wave_right_sustain01, "sq_wave_right_sustain01", false, "")
    if sq == sq_wave_right_sustain02:
        return cw_9.gone(sq_wave_right_sustain02, "sq_wave_right_sustain02", false, "")
    if sq == sq_wave_rear01:
        return cw_10.gone(sq_wave_rear01, "sq_wave_rear01", false, "")
    if sq == sq_wave_rear02:
        return cw_11.gone(sq_wave_rear02, "sq_wave_rear02", false, "")
    if sq == sq_wave_rear03:
        return cw_12.gone(sq_wave_rear03, "sq_wave_rear03", false, "")
    if sq == sq_wave_rear04:
        return cw_13.gone(sq_wave_rear04, "sq_wave_rear04", false, "")
    if sq == sq_wave_boss:
        return cw_14.gone(sq_wave_boss, "sq_wave_boss", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_wave_left01, "sq_wave_left01", false, "") or held
        held = cw_1.observe(sq_wave_left02, "sq_wave_left02", false, "") or held
        held = cw_2.observe(sq_wave_left03, "sq_wave_left03", false, "") or held
        held = cw_3.observe(sq_wave_left_sustain01, "sq_wave_left_sustain01", false, "") or held
        held = cw_4.observe(sq_wave_left_sustain02, "sq_wave_left_sustain02", false, "") or held
        held = cw_5.observe(sq_wave_right01, "sq_wave_right01", false, "") or held
        held = cw_6.observe(sq_wave_right02, "sq_wave_right02", false, "") or held
        held = cw_7.observe(sq_wave_right03, "sq_wave_right03", false, "") or held
        held = cw_8.observe(sq_wave_right_sustain01, "sq_wave_right_sustain01", false, "") or held
        held = cw_9.observe(sq_wave_right_sustain02, "sq_wave_right_sustain02", false, "") or held
        held = cw_10.observe(sq_wave_rear01, "sq_wave_rear01", false, "") or held
        held = cw_11.observe(sq_wave_rear02, "sq_wave_rear02", false, "") or held
        held = cw_12.observe(sq_wave_rear03, "sq_wave_rear03", false, "") or held
        held = cw_13.observe(sq_wave_rear04, "sq_wave_rear04", false, "") or held
        held = cw_14.observe(sq_wave_boss, "sq_wave_boss", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("moon_portal_2: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending():
            if idle_after([sq_wave_left01, sq_wave_left02, sq_wave_left03, sq_wave_left_sustain01, sq_wave_left_sustain02, sq_wave_right01, sq_wave_right02, sq_wave_right03, sq_wave_right_sustain01, sq_wave_right_sustain02, sq_wave_rear01, sq_wave_rear02, sq_wave_rear03, sq_wave_rear04, sq_wave_boss], []) > 0:
                cw_0.give_up("sq_wave_left01", sq_wave_left01, false)
                cw_1.give_up("sq_wave_left02", sq_wave_left02, true)
                cw_2.give_up("sq_wave_left03", sq_wave_left03, false)
                cw_3.give_up("sq_wave_left_sustain01", sq_wave_left_sustain01, false)
                cw_4.give_up("sq_wave_left_sustain02", sq_wave_left_sustain02, false)
                cw_5.give_up("sq_wave_right01", sq_wave_right01, true)
                cw_6.give_up("sq_wave_right02", sq_wave_right02, false)
                cw_7.give_up("sq_wave_right03", sq_wave_right03, false)
                cw_8.give_up("sq_wave_right_sustain01", sq_wave_right_sustain01, false)
                cw_9.give_up("sq_wave_right_sustain02", sq_wave_right_sustain02, false)
                cw_10.give_up("sq_wave_rear01", sq_wave_rear01, false)
                cw_11.give_up("sq_wave_rear02", sq_wave_rear02, false)
                cw_12.give_up("sq_wave_rear03", sq_wave_rear03, false)
                cw_13.give_up("sq_wave_rear04", sq_wave_rear04, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_wave_left02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave_right01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    return false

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
# 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party was in the area with nobody down
def squad_still(sq):
    if sq == sq_wave_left01:
        return cw_0.still_for()
    if sq == sq_wave_left02:
        return cw_1.still_for()
    if sq == sq_wave_left03:
        return cw_2.still_for()
    if sq == sq_wave_left_sustain01:
        return cw_3.still_for()
    if sq == sq_wave_left_sustain02:
        return cw_4.still_for()
    if sq == sq_wave_right01:
        return cw_5.still_for()
    if sq == sq_wave_right02:
        return cw_6.still_for()
    if sq == sq_wave_right03:
        return cw_7.still_for()
    if sq == sq_wave_right_sustain01:
        return cw_8.still_for()
    if sq == sq_wave_right_sustain02:
        return cw_9.still_for()
    if sq == sq_wave_rear01:
        return cw_10.still_for()
    if sq == sq_wave_rear02:
        return cw_11.still_for()
    if sq == sq_wave_rear03:
        return cw_12.still_for()
    if sq == sq_wave_rear04:
        return cw_13.still_for()
    if sq == sq_wave_boss:
        return cw_14.still_for()
    return -1

# the seconds without a change after which this fight counts as idle, once it has had them; 0 before
def idle_after(squads, groups):
    least = -1
    left = 0
    for sq in squads:
        v = squad_still(sq)
        if v >= 0 and (least < 0 or v < least):
            least = v
        if v >= 0 and v < 180:
            return 0
        if v >= 0 and sq.was_reported_alive():
            left = left + sq.alive_count()
    for group in groups:
        for sq in group:
            v = squad_still(sq)
            if v >= 0 and (least < 0 or v < least):
                least = v
            if v >= 0 and v < 180:
                return 0
            if v >= 0 and sq.was_reported_alive():
                left = left + sq.alive_count()
    if left != 1 and least >= 180:
        return 180
    if least >= 240:
        return 240
    return 0

def place_group(squads):
    for sq in squads:
        carry_mark(sq)
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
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

int waves = 0

def begin_overlook():
    o_gate_lock01.create()
    o_gate_lock02.create()
    o_gate_lock03.create()
    o_door_dummy.create()
    o_gate_lock01.set_device_position(0)
    o_gate_lock02.set_device_position(0)
    o_gate_lock03.set_device_position(0)
    o_door_dummy.set_device_position(0)
    o_strike2_norender_scan.create()
    sq_overlook_hive01a.set_objective(obj_uppercitadel_trash)
    sq_overlook_hive01a.set_task("0x631D1ECB")
    sq_overlook_hive01a.place()
    sq_overlook_hive01b.set_objective(obj_uppercitadel_trash)
    sq_overlook_hive01b.set_task("0x32429F75")
    sq_overlook_hive01b.place()
    sq_overlook_hive02.set_objective(obj_uppercitadel_trash)
    sq_overlook_hive02.set_task("0x32429F76")
    sq_overlook_hive02.place()
    pt_room_b_spawn.reset()
    sc_lowerhall.wake()

script sc_lowerhall():
    sleep_until(pt_room_b_spawn.is_triggered())
    sq_lowerhall_bouncer01.set_objective(obj_uppercitadel_trash)
    sq_lowerhall_bouncer01.set_task("0x34C7A11F")
    sq_lowerhall_bouncer01.place()
    sq_lowerhall_hive01.set_objective(obj_uppercitadel_trash)
    sq_lowerhall_hive01.set_task("0xE63235BD")
    sq_lowerhall_hive01.place()
    sq_lowerhall_hive03.set_objective(obj_uppercitadel_trash)
    sq_lowerhall_hive03.set_task("0x24C4E903")
    sq_lowerhall_hive03.place()

def arm_door():
    pf_i_door_placement.arm()
    pf_i_door_placement._object.set_device_position(0.1)

def door_used():
    return pf_i_door_placement.used()

def begin_scan():
    pf_i_door_placement.disarm()
    sc_scan.wake()

def open_lock(lock):
    lock.set_device_position(1)
    sleep(1)
    lock.delete_object()

script sc_scan():
    o_scan_sphere_1.create()
    sleep(5)
    sq_wave_left01.set_objective(obj_uppercitadel_objective)
    sq_wave_left01.set_task("0x98EF3AF4")
    carry_mark(sq_wave_left01)
    sq_wave_left01.place()
    sq_wave_left02.set_objective(obj_uppercitadel_objective)
    sq_wave_left02.set_task("0x98EF3AF4")
    carry_mark(sq_wave_left02)
    sq_wave_left02.place()
    sq_wave_left03.set_objective(obj_uppercitadel_objective)
    sq_wave_left03.set_task("0x98EF3AF4")
    carry_mark(sq_wave_left03)
    sq_wave_left03.place()
    sleep_until(squad_gone(sq_wave_left01) or squad_gone(sq_wave_left02) or squad_gone(sq_wave_left03))
    sleep(6)
    sq_wave_left_sustain01.set_objective(obj_uppercitadel_objective)
    sq_wave_left_sustain01.set_task("0x3223A0F6")
    carry_mark(sq_wave_left_sustain01)
    sq_wave_left_sustain01.place()
    sq_wave_left_sustain02.set_objective(obj_uppercitadel_objective)
    sq_wave_left_sustain02.set_task("0x3223A0F6")
    carry_mark(sq_wave_left_sustain02)
    sq_wave_left_sustain02.place()
    sleep(2)
    sleep_until(squads_dead([sq_wave_left01, sq_wave_left02, sq_wave_left03, sq_wave_left_sustain01, sq_wave_left_sustain02], []))
    open_lock(o_gate_lock01)
    waves = 1
    sleep(9)
    sq_wave_right01.set_objective(obj_uppercitadel_objective)
    sq_wave_right01.set_task("0x938DF279")
    carry_mark(sq_wave_right01)
    sq_wave_right01.place()
    sq_wave_right02.set_objective(obj_uppercitadel_objective)
    sq_wave_right02.set_task("0x938DF279")
    carry_mark(sq_wave_right02)
    sq_wave_right02.place()
    sq_wave_right03.set_objective(obj_uppercitadel_objective)
    sq_wave_right03.set_task("0x938DF279")
    carry_mark(sq_wave_right03)
    sq_wave_right03.place()
    sleep_until(squad_gone(sq_wave_right01) or squad_gone(sq_wave_right02) or squad_gone(sq_wave_right03))
    sleep(6)
    sq_wave_right_sustain01.set_objective(obj_uppercitadel_objective)
    sq_wave_right_sustain01.set_task("0x7D1550BB")
    carry_mark(sq_wave_right_sustain01)
    sq_wave_right_sustain01.place()
    sq_wave_right_sustain02.set_objective(obj_uppercitadel_objective)
    sq_wave_right_sustain02.set_task("0x7D1550BB")
    carry_mark(sq_wave_right_sustain02)
    sq_wave_right_sustain02.place()
    sleep(2)
    sleep_until(squads_dead([sq_wave_right01, sq_wave_right02, sq_wave_right03, sq_wave_right_sustain01, sq_wave_right_sustain02], []))
    open_lock(o_gate_lock02)
    waves = 2
    sleep(9)
    sq_wave_rear01.set_objective(obj_uppercitadel_objective)
    sq_wave_rear01.set_task("0x7213C5B5")
    carry_mark(sq_wave_rear01)
    sq_wave_rear01.place()
    sq_wave_rear02.set_objective(obj_uppercitadel_objective)
    sq_wave_rear02.set_task("rear01")
    carry_mark(sq_wave_rear02)
    sq_wave_rear02.place()
    sq_wave_rear03.set_objective(obj_uppercitadel_objective)
    sq_wave_rear03.set_task("rear02")
    carry_mark(sq_wave_rear03)
    sq_wave_rear03.place()
    sq_wave_rear04.set_objective(obj_uppercitadel_objective)
    sq_wave_rear04.set_task("rear03")
    carry_mark(sq_wave_rear04)
    sq_wave_rear04.place()
    sleep_until(squad_gone(sq_wave_rear01))
    sleep(1)
    sq_wave_boss.set_objective(obj_uppercitadel_objective)
    sq_wave_boss.set_task("rear04")
    carry_mark(sq_wave_boss)
    sq_wave_boss.place()
    sleep(2)
    sleep_until(squads_dead([sq_wave_rear01, sq_wave_rear02, sq_wave_rear03, sq_wave_rear04, sq_wave_boss], []))
    o_scan_sphere_1.set_device_position(1)
    pf_i_door_placement._object.set_device_position(1)
    sleep(1)
    o_scan_sphere_1.delete_object()
    open_lock(o_gate_lock03)
    o_door_dummy.set_device_position(1)
    waves = 3

def waves_down():
    return waves

def arm_roars():
    pt_ogreroar01.reset()
    pt_ogreroar02.reset()

def first_roar():
    return pt_ogreroar01.is_triggered()

def second_roar():
    return pt_ogreroar02.is_triggered()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(pf_i_door_placement.used())
    sleep(2.9)
    bundle_62b032e4.mns01_020_020_trigger._dialog_sequence.cue_start()

@startup()
script seq_cue_2():
    sleep_until(o_scan_sphere_1.get_device_position() == 1)
    bundle_62b032e4.mns01_030_010_trigger._dialog_sequence.cue_start()
# end of recorded sequences

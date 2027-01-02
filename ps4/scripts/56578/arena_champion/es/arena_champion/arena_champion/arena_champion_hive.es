# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_champion\arena_champion\arena_champion_hive.es
#
# Level 28 hive. r1 holds the waves, r2 through r4 the VIP, destroy and defend tasks, r5 the
# standard boss.

@activity_bundle(0x328b8131)
bool r2_twist_flag = false
bool r3_twist_flag = false
bool r4_twist_flag = false
bool r5_adds_due = false
object hive_door
object field_3_door_object
static_array<squad, 5> thrall_squads
static_array<squad, 5> acolyte_squads
static_array<squad, 3> knight_squads
sequence seq_roar
static_array<squad, 3> exploder_thrall_squads
static_array<squad, 3> wizard_squads
squad vip_hive_major
squad sq_boss
sequence seq_fade_in
objective main_objective
arena_champion_vip twist_vip_hive
arena_champion_destroy hive_destroy
arena_champion_defend twist_disarm_hive
arena_champion_cutscene hive_intro
arena_champion_squadwait cw_0
arena_champion_squadwait cw_1
arena_champion_squadwait cw_2
arena_champion_squadwait cw_3
arena_champion_squadwait cw_4
arena_champion_squadwait cw_5
arena_champion_squadwait cw_6
arena_champion_squadwait cw_7
arena_champion_squadwait cw_8
arena_champion_squadwait cw_9
arena_champion_squadwait cw_10
arena_champion_squadwait cw_11

def arm_squad(sq):
    if sq.was_reported_alive() and sq.alive_count() == 0:
        sq.remove()  # dead since an earlier round: place() alone brings nobody a second time
    sq.set_objective(main_objective)
    main_objective.add_squad(sq)
    order_squad(sq)

# The task of a squad (ours, by its name): without one it stays in the room it is placed in.
def order_squad(sq):
    if sq == sq_boss:
        sq.set_task("boss_task")
        return
    sq.set_task("follow_player_task")

# The wait on a squad (ours, see arena_champion_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == thrall_squads[0]:
        cw_0.mark()
    if sq == thrall_squads[1]:
        cw_1.mark()
    if sq == thrall_squads[2]:
        cw_2.mark()
    if sq == thrall_squads[3]:
        cw_3.mark()
    if sq == acolyte_squads[0]:
        cw_4.mark()
    if sq == acolyte_squads[1]:
        cw_5.mark()
    if sq == knight_squads[0]:
        cw_6.mark()
    if sq == thrall_squads[4]:
        cw_7.mark()
    if sq == exploder_thrall_squads[0]:
        cw_8.mark()
    if sq == wizard_squads[0]:
        cw_9.mark()
    if sq == vip_hive_major:
        cw_10.mark()
    if sq == sq_boss:
        cw_11.mark()
    pass

def squad_gone(sq):
    if sq == thrall_squads[0]:
        return cw_0.gone(thrall_squads[0], "thrall_squads[0]", true, "in the last fight of this world, before its end")
    if sq == thrall_squads[1]:
        return cw_1.gone(thrall_squads[1], "thrall_squads[1]", true, "in the last fight of this world, before its end")
    if sq == thrall_squads[2]:
        return cw_2.gone(thrall_squads[2], "thrall_squads[2]", true, "in the last fight of this world, before its end")
    if sq == thrall_squads[3]:
        return cw_3.gone(thrall_squads[3], "thrall_squads[3]", true, "in the last fight of this world, before its end")
    if sq == acolyte_squads[0]:
        return cw_4.gone(acolyte_squads[0], "acolyte_squads[0]", true, "in the last fight of this world, before its end")
    if sq == acolyte_squads[1]:
        return cw_5.gone(acolyte_squads[1], "acolyte_squads[1]", true, "in the last fight of this world, before its end")
    if sq == knight_squads[0]:
        return cw_6.gone(knight_squads[0], "knight_squads[0]", true, "in the last fight of this world, before its end")
    if sq == thrall_squads[4]:
        return cw_7.gone(thrall_squads[4], "thrall_squads[4]", false, "")
    if sq == exploder_thrall_squads[0]:
        return cw_8.gone(exploder_thrall_squads[0], "exploder_thrall_squads[0]", false, "")
    if sq == wizard_squads[0]:
        return cw_9.gone(wizard_squads[0], "wizard_squads[0]", false, "")
    if sq == vip_hive_major:
        return cw_10.gone(vip_hive_major, "vip_hive_major", false, "")
    if sq == sq_boss:
        return cw_11.gone(sq_boss, "sq_boss", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(thrall_squads[0], "thrall_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_1.observe(thrall_squads[1], "thrall_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_2.observe(thrall_squads[2], "thrall_squads[2]", true, "in the last fight of this world, before its end") or held
        held = cw_3.observe(thrall_squads[3], "thrall_squads[3]", true, "in the last fight of this world, before its end") or held
        held = cw_4.observe(acolyte_squads[0], "acolyte_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(acolyte_squads[1], "acolyte_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_6.observe(knight_squads[0], "knight_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_7.observe(thrall_squads[4], "thrall_squads[4]", false, "") or held
        held = cw_8.observe(exploder_thrall_squads[0], "exploder_thrall_squads[0]", false, "") or held
        held = cw_9.observe(wizard_squads[0], "wizard_squads[0]", false, "") or held
        held = cw_10.observe(vip_hive_major, "vip_hive_major", false, "") or held
        held = cw_11.observe(sq_boss, "sq_boss", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("arena_champion: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending():
            if idle_after([thrall_squads[0], thrall_squads[1], thrall_squads[2], thrall_squads[3], acolyte_squads[0], acolyte_squads[1], knight_squads[0], thrall_squads[4], exploder_thrall_squads[0], wizard_squads[0], vip_hive_major, sq_boss], []) > 0:
                cw_0.give_up("thrall_squads[0]", thrall_squads[0], false)
                cw_1.give_up("thrall_squads[1]", thrall_squads[1], false)
                cw_2.give_up("thrall_squads[2]", thrall_squads[2], false)
                cw_3.give_up("thrall_squads[3]", thrall_squads[3], false)
                cw_4.give_up("acolyte_squads[0]", acolyte_squads[0], false)
                cw_5.give_up("acolyte_squads[1]", acolyte_squads[1], false)
                cw_6.give_up("knight_squads[0]", knight_squads[0], true)
                cw_7.give_up("thrall_squads[4]", thrall_squads[4], false)
                cw_8.give_up("exploder_thrall_squads[0]", exploder_thrall_squads[0], false)
                cw_9.give_up("wizard_squads[0]", wizard_squads[0], true)
                cw_10.give_up("vip_hive_major", vip_hive_major, true)
            elif (cw_0.met(thrall_squads[0]) or cw_1.met(thrall_squads[1]) or cw_2.met(thrall_squads[2]) or cw_3.met(thrall_squads[3]) or cw_4.met(acolyte_squads[0]) or cw_5.met(acolyte_squads[1]) or cw_6.met(knight_squads[0]) or cw_7.met(thrall_squads[4]) or cw_8.met(exploder_thrall_squads[0]) or cw_9.met(wizard_squads[0]) or cw_10.met(vip_hive_major)) and fight_quiet([thrall_squads[0], thrall_squads[1], thrall_squads[2], thrall_squads[3], acolyte_squads[0], acolyte_squads[1], knight_squads[0], thrall_squads[4], exploder_thrall_squads[0], wizard_squads[0], vip_hive_major, sq_boss]):
                cw_0.leave_out("thrall_squads[0]", thrall_squads[0])
                cw_1.leave_out("thrall_squads[1]", thrall_squads[1])
                cw_2.leave_out("thrall_squads[2]", thrall_squads[2])
                cw_3.leave_out("thrall_squads[3]", thrall_squads[3])
                cw_4.leave_out("acolyte_squads[0]", acolyte_squads[0])
                cw_5.leave_out("acolyte_squads[1]", acolyte_squads[1])
                cw_6.leave_out("knight_squads[0]", knight_squads[0])
                cw_7.leave_out("thrall_squads[4]", thrall_squads[4])
                cw_8.leave_out("exploder_thrall_squads[0]", exploder_thrall_squads[0])
                cw_9.leave_out("wizard_squads[0]", wizard_squads[0])
                cw_10.leave_out("vip_hive_major", vip_hive_major)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == knight_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wizard_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vip_hive_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss:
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
    if sq == thrall_squads[0]:
        return cw_0.still_for()
    if sq == thrall_squads[1]:
        return cw_1.still_for()
    if sq == thrall_squads[2]:
        return cw_2.still_for()
    if sq == thrall_squads[3]:
        return cw_3.still_for()
    if sq == acolyte_squads[0]:
        return cw_4.still_for()
    if sq == acolyte_squads[1]:
        return cw_5.still_for()
    if sq == knight_squads[0]:
        return cw_6.still_for()
    if sq == thrall_squads[4]:
        return cw_7.still_for()
    if sq == exploder_thrall_squads[0]:
        return cw_8.still_for()
    if sq == wizard_squads[0]:
        return cw_9.still_for()
    if sq == vip_hive_major:
        return cw_10.still_for()
    if sq == sq_boss:
        return cw_11.still_for()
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

# the same with the shorter time a squad the client never reported gets
def fight_quiet(squads):
    for sq in squads:
        v = squad_still(sq)
        if v >= 0 and v < 60:
            return false
    return true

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

trigger_volume tv_hive
player_monitor pm_hive bind(tv_hive)
object_filter of_teleport
hop_on ho_teleport_hive
object teleport_2
object teleport_3
object teleport_4
object teleport_5
object hive_dome
object o_warden  # Variks' Servitor, 3 m past the field door: in the way until he has spoken
object o_door_block  # with the next one: an invisible wall at him, across the tunnel (seen in the lab, 56578)
object o_door_block_1
arena_champion_gift wardens_gift

def world_up():
    if not field_3_door_object.is_alive():
        field_3_door_object.create()
    if not hive_door.is_alive():
        hive_door.create()
    if hive_dome.is_alive():
        hive_dome.delete_object()

def open_field(final):
    if final:
        hive_dome.create()
        hive_dome.set_device_position(0)
    else:
        o_warden.create()
        o_warden.set_device_position(0.05)  # recorded: in every round with waves, in no boss's
        o_door_block.create()
        o_door_block_1.create()
    field_3_door_object.set_device_position(1)
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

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
    hive_door.set_device_position(1)
    sleep_until_timeout(pm_hive.test_any_inside() and pm_hive.test_all_inside(), 30)
    if not pm_hive.test_any_inside() or not pm_hive.test_all_inside():
        of_teleport.clear()
        of_teleport.add_all_players()
        of_teleport.leave_out(tv_hive)
        ho_teleport_hive.set_filter_once(of_teleport)
        sleep(2)
        ho_teleport_hive.clear_filter()
        sleep_until(pm_hive.test_any_inside())
    hive_door.set_device_position(0)

def open_hatch():
    hive_dome.set_device_position(1)

def clear_hatch():
    hive_dome.delete_object()

def return_door():
    hive_door.set_device_position(1)

def close_field():
    wardens_gift.take_away()
    teleport_2.delete_object()
    teleport_3.delete_object()
    teleport_4.delete_object()
    teleport_5.delete_object()
    o_warden.delete_object()
    o_door_block.delete_object()
    o_door_block_1.delete_object()
    hive_door.set_device_position(0)
    sleep(1.8)
    field_3_door_object.set_device_position(0)

def r1_wave1():
    place_group([thrall_squads[0], thrall_squads[1], thrall_squads[2], thrall_squads[3], acolyte_squads[0], acolyte_squads[1], knight_squads[0]])

def r1_wave1_down():
    return squads_dead([thrall_squads[0], thrall_squads[1], thrall_squads[2], thrall_squads[3], acolyte_squads[0], acolyte_squads[1], knight_squads[0]], [])

def r1_wave2():
    seq_roar.start()
    place_group([thrall_squads[0], thrall_squads[1], thrall_squads[2], thrall_squads[3], acolyte_squads[0], acolyte_squads[1], thrall_squads[4]])

def r1_wave2_down():
    return squads_dead([thrall_squads[0], thrall_squads[1], thrall_squads[2], thrall_squads[3], acolyte_squads[0], acolyte_squads[1], thrall_squads[4]], [])

def r1_wave3():
    place_group([thrall_squads[0], thrall_squads[1], thrall_squads[2], thrall_squads[3], acolyte_squads[0], acolyte_squads[1], exploder_thrall_squads[0], wizard_squads[0]])

def r1_wave3_down():
    return squads_dead([thrall_squads[0], thrall_squads[1], thrall_squads[2], thrall_squads[3], acolyte_squads[0], acolyte_squads[1], exploder_thrall_squads[0], wizard_squads[0]], [])

def r2_twist_begin():
    r2_twist_flag = false
    r2_twist.restart()

def r2_twist_done():
    return r2_twist_flag

script r2_twist():
    twist_vip_hive.begin()
    place_group([vip_hive_major])
    twist_vip_hive.run(vip_hive_major)
    sleep_until(squads_dead([vip_hive_major], []))
    twist_vip_hive.finish()
    r2_twist_flag = true

def r3_twist_begin():
    r3_twist_flag = false
    r3_twist.restart()

def r3_twist_done():
    return r3_twist_flag

script r3_twist():
    hive_destroy.begin()
    hive_destroy.finish()
    r3_twist_flag = true

def r4_twist_begin():
    r4_twist_flag = false
    r4_twist.restart()

def r4_twist_done():
    return r4_twist_flag

script r4_twist():
    twist_disarm_hive.begin()
    twist_disarm_hive.finish()
    r4_twist_flag = true

def r5_cinematic():
    r5_adds_due = false
    hive_intro.play()
    r5_adds_timer.restart()

script r5_adds_timer():
    sleep(11)
    r5_adds_due = true

def r5_film_over():
    return hive_intro.done()

def r5_adds_time():
    return r5_adds_due

def r5_boss():
    place_group([sq_boss])

def r5_boss_freeze():
    sq_boss.activate_temperament("temper_freeze")

def r5_boss_free():
    sq_boss.deactivate_temperament("temper_freeze")
    sq_boss.activate_temperament("0x9d133494")

def r5_boss_down():
    return squads_dead([sq_boss], [])

def r5_fade():
    seq_fade_in.start()

def r5_adds():
    place_group([thrall_squads[0], thrall_squads[1], thrall_squads[2], thrall_squads[3], acolyte_squads[0], acolyte_squads[1], knight_squads[0]])

def r5_adds_down():
    return squads_dead([thrall_squads[0], thrall_squads[1], thrall_squads[2], thrall_squads[3], acolyte_squads[0], acolyte_squads[1], knight_squads[0]], [])

def r5_adds_kill():
    thrall_squads[0].kill()
    thrall_squads[1].kill()
    thrall_squads[2].kill()
    thrall_squads[3].kill()
    acolyte_squads[0].kill()
    acolyte_squads[1].kill()
    knight_squads[0].kill()

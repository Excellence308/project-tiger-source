# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_champion\arena_champion\arena_champion_vex.es
#
# Level 28 vex. r1 holds the waves, r2 through r4 the VIP, destroy and defend tasks, r5 the
# standard boss.

@activity_bundle(0xfbc128cc)
bool r2_twist_flag = false
bool r3_twist_flag = false
bool r4_twist_flag = false
bool r5_adds_due = false
object vex_door
object field_2_door_object
static_array<squad, 4> hobgoblin_sniper_squads
static_array<squad, 6> goblin_squads
static_array<squad, 4> hobgoblin_squads
static_array<squad, 6> hobgoblin_major_squads
static_array<squad, 4> harpy_squads
static_array<squad, 4> minotaur_squads
squad cloud_center_squad
sequence seq_roar
squad vip_vex_major
squad vip_vex_cloud
squad sq_boss_1
sequence seq_fade_in
objective main_objective
arena_champion_vip twist_vip_vex
arena_champion_destroy vex_destroy_objects_twist
arena_champion_defend twist_disarm_vex
arena_champion_cutscene vex_intro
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
arena_champion_squadwait cw_12
arena_champion_squadwait cw_13
arena_champion_squadwait cw_14
arena_champion_squadwait cw_15

def arm_squad(sq):
    if sq.was_reported_alive() and sq.alive_count() == 0:
        sq.remove()  # dead since an earlier round: place() alone brings nobody a second time
    sq.set_objective(main_objective)
    main_objective.add_squad(sq)
    order_squad(sq)

# The task of a squad (ours, by its name): without one it stays in the room it is placed in.
def order_squad(sq):
    if sq == cloud_center_squad:
        return
    if sq == vip_vex_cloud:
        return
    if sq == sq_boss_1:
        sq.set_task("boss_task")
        return
    sq.set_task("follow_player_task")

# The wait on a squad (ours, see arena_champion_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == goblin_squads[0]:
        cw_0.mark()
    if sq == goblin_squads[1]:
        cw_1.mark()
    if sq == goblin_squads[2]:
        cw_2.mark()
    if sq == goblin_squads[3]:
        cw_3.mark()
    if sq == hobgoblin_squads[0]:
        cw_4.mark()
    if sq == hobgoblin_major_squads[0]:
        cw_5.mark()
    if sq == hobgoblin_major_squads[1]:
        cw_6.mark()
    if sq == harpy_squads[0]:
        cw_7.mark()
    if sq == minotaur_squads[0]:
        cw_8.mark()
    if sq == cloud_center_squad:
        cw_9.mark()
    if sq == hobgoblin_squads[1]:
        cw_10.mark()
    if sq == minotaur_squads[1]:
        cw_11.mark()
    if sq == vip_vex_major:
        cw_12.mark()
    if sq == vip_vex_cloud:
        cw_13.mark()
    if sq == sq_boss_1:
        cw_14.mark()
    if sq == hobgoblin_major_squads[2]:
        cw_15.mark()
    pass

def squad_gone(sq):
    if sq == goblin_squads[0]:
        return cw_0.gone(goblin_squads[0], "goblin_squads[0]", true, "in the last fight of this world, before its end")
    if sq == goblin_squads[1]:
        return cw_1.gone(goblin_squads[1], "goblin_squads[1]", true, "in the last fight of this world, before its end")
    if sq == goblin_squads[2]:
        return cw_2.gone(goblin_squads[2], "goblin_squads[2]", true, "in the last fight of this world, before its end")
    if sq == goblin_squads[3]:
        return cw_3.gone(goblin_squads[3], "goblin_squads[3]", false, "")
    if sq == hobgoblin_squads[0]:
        return cw_4.gone(hobgoblin_squads[0], "hobgoblin_squads[0]", true, "in the last fight of this world, before its end")
    if sq == hobgoblin_major_squads[0]:
        return cw_5.gone(hobgoblin_major_squads[0], "hobgoblin_major_squads[0]", true, "in the last fight of this world, before its end")
    if sq == hobgoblin_major_squads[1]:
        return cw_6.gone(hobgoblin_major_squads[1], "hobgoblin_major_squads[1]", true, "in the last fight of this world, before its end")
    if sq == harpy_squads[0]:
        return cw_7.gone(harpy_squads[0], "harpy_squads[0]", true, "in the last fight of this world, before its end")
    if sq == minotaur_squads[0]:
        return cw_8.gone(minotaur_squads[0], "minotaur_squads[0]", false, "")
    if sq == cloud_center_squad:
        return cw_9.skip("cloud_center_squad")
    if sq == hobgoblin_squads[1]:
        return cw_10.gone(hobgoblin_squads[1], "hobgoblin_squads[1]", true, "in the last fight of this world, before its end")
    if sq == minotaur_squads[1]:
        return cw_11.gone(minotaur_squads[1], "minotaur_squads[1]", false, "")
    if sq == vip_vex_major:
        return cw_12.gone(vip_vex_major, "vip_vex_major", false, "")
    if sq == vip_vex_cloud:
        return cw_13.skip("vip_vex_cloud")
    if sq == sq_boss_1:
        return cw_14.gone(sq_boss_1, "sq_boss_1", true, "in the last fight of this world, before its end")
    if sq == hobgoblin_major_squads[2]:
        return cw_15.gone(hobgoblin_major_squads[2], "hobgoblin_major_squads[2]", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(goblin_squads[0], "goblin_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_1.observe(goblin_squads[1], "goblin_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_2.observe(goblin_squads[2], "goblin_squads[2]", true, "in the last fight of this world, before its end") or held
        held = cw_3.observe(goblin_squads[3], "goblin_squads[3]", false, "") or held
        held = cw_4.observe(hobgoblin_squads[0], "hobgoblin_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(hobgoblin_major_squads[0], "hobgoblin_major_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_6.observe(hobgoblin_major_squads[1], "hobgoblin_major_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_7.observe(harpy_squads[0], "harpy_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_8.observe(minotaur_squads[0], "minotaur_squads[0]", false, "") or held
        held = cw_10.observe(hobgoblin_squads[1], "hobgoblin_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(minotaur_squads[1], "minotaur_squads[1]", false, "") or held
        held = cw_12.observe(vip_vex_major, "vip_vex_major", false, "") or held
        held = cw_14.observe(sq_boss_1, "sq_boss_1", true, "in the last fight of this world, before its end") or held
        held = cw_15.observe(hobgoblin_major_squads[2], "hobgoblin_major_squads[2]", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("arena_champion: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_15.pending():
            if idle_after([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_major_squads[0], hobgoblin_major_squads[1], harpy_squads[0], minotaur_squads[0], hobgoblin_squads[1], minotaur_squads[1], vip_vex_major, sq_boss_1, hobgoblin_major_squads[2]], []) > 0:
                cw_0.give_up("goblin_squads[0]", goblin_squads[0], false)
                cw_1.give_up("goblin_squads[1]", goblin_squads[1], false)
                cw_2.give_up("goblin_squads[2]", goblin_squads[2], false)
                cw_3.give_up("goblin_squads[3]", goblin_squads[3], false)
                cw_4.give_up("hobgoblin_squads[0]", hobgoblin_squads[0], false)
                cw_5.give_up("hobgoblin_major_squads[0]", hobgoblin_major_squads[0], true)
                cw_6.give_up("hobgoblin_major_squads[1]", hobgoblin_major_squads[1], true)
                cw_7.give_up("harpy_squads[0]", harpy_squads[0], false)
                cw_8.give_up("minotaur_squads[0]", minotaur_squads[0], true)
                cw_10.give_up("hobgoblin_squads[1]", hobgoblin_squads[1], false)
                cw_11.give_up("minotaur_squads[1]", minotaur_squads[1], true)
                cw_12.give_up("vip_vex_major", vip_vex_major, true)
                cw_15.give_up("hobgoblin_major_squads[2]", hobgoblin_major_squads[2], true)
            elif (cw_0.met(goblin_squads[0]) or cw_1.met(goblin_squads[1]) or cw_2.met(goblin_squads[2]) or cw_3.met(goblin_squads[3]) or cw_4.met(hobgoblin_squads[0]) or cw_5.met(hobgoblin_major_squads[0]) or cw_6.met(hobgoblin_major_squads[1]) or cw_7.met(harpy_squads[0]) or cw_8.met(minotaur_squads[0]) or cw_10.met(hobgoblin_squads[1]) or cw_11.met(minotaur_squads[1]) or cw_12.met(vip_vex_major) or cw_15.met(hobgoblin_major_squads[2])) and fight_quiet([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_major_squads[0], hobgoblin_major_squads[1], harpy_squads[0], minotaur_squads[0], hobgoblin_squads[1], minotaur_squads[1], vip_vex_major, sq_boss_1, hobgoblin_major_squads[2]]):
                cw_0.leave_out("goblin_squads[0]", goblin_squads[0])
                cw_1.leave_out("goblin_squads[1]", goblin_squads[1])
                cw_2.leave_out("goblin_squads[2]", goblin_squads[2])
                cw_3.leave_out("goblin_squads[3]", goblin_squads[3])
                cw_4.leave_out("hobgoblin_squads[0]", hobgoblin_squads[0])
                cw_5.leave_out("hobgoblin_major_squads[0]", hobgoblin_major_squads[0])
                cw_6.leave_out("hobgoblin_major_squads[1]", hobgoblin_major_squads[1])
                cw_7.leave_out("harpy_squads[0]", harpy_squads[0])
                cw_8.leave_out("minotaur_squads[0]", minotaur_squads[0])
                cw_10.leave_out("hobgoblin_squads[1]", hobgoblin_squads[1])
                cw_11.leave_out("minotaur_squads[1]", minotaur_squads[1])
                cw_12.leave_out("vip_vex_major", vip_vex_major)
                cw_15.leave_out("hobgoblin_major_squads[2]", hobgoblin_major_squads[2])

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == hobgoblin_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hobgoblin_major_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minotaur_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minotaur_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vip_vex_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hobgoblin_major_squads[2]:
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
    if sq == goblin_squads[0]:
        return cw_0.still_for()
    if sq == goblin_squads[1]:
        return cw_1.still_for()
    if sq == goblin_squads[2]:
        return cw_2.still_for()
    if sq == goblin_squads[3]:
        return cw_3.still_for()
    if sq == hobgoblin_squads[0]:
        return cw_4.still_for()
    if sq == hobgoblin_major_squads[0]:
        return cw_5.still_for()
    if sq == hobgoblin_major_squads[1]:
        return cw_6.still_for()
    if sq == harpy_squads[0]:
        return cw_7.still_for()
    if sq == minotaur_squads[0]:
        return cw_8.still_for()
    if sq == hobgoblin_squads[1]:
        return cw_10.still_for()
    if sq == minotaur_squads[1]:
        return cw_11.still_for()
    if sq == vip_vex_major:
        return cw_12.still_for()
    if sq == sq_boss_1:
        return cw_14.still_for()
    if sq == hobgoblin_major_squads[2]:
        return cw_15.still_for()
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

trigger_volume tv_vex
player_monitor pm_vex bind(tv_vex)
object_filter of_teleport
hop_on ho_teleport_vex
object teleport_2
object teleport_3
object teleport_4
object teleport_5
object vex_dome
object o_warden  # Variks' Servitor, 3 m past the field door: in the way until he has spoken
object o_door_block  # with the next one: an invisible wall at him, across the tunnel (seen in the lab, 56578)
object o_door_block_1
arena_champion_gift wardens_gift

def world_up():
    if not field_2_door_object.is_alive():
        field_2_door_object.create()
    if not vex_door.is_alive():
        vex_door.create()
    if vex_dome.is_alive():
        vex_dome.delete_object()

def open_field(final):
    if final:
        vex_dome.create()
        vex_dome.set_device_position(0)
    else:
        o_warden.create()
        o_warden.set_device_position(0.05)  # recorded: in every round with waves, in no boss's
        o_door_block.create()
        o_door_block_1.create()
    field_2_door_object.set_device_position(1)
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
    vex_door.set_device_position(1)
    sleep_until_timeout(pm_vex.test_any_inside() and pm_vex.test_all_inside(), 30)
    if not pm_vex.test_any_inside() or not pm_vex.test_all_inside():
        of_teleport.clear()
        of_teleport.add_all_players()
        of_teleport.leave_out(tv_vex)
        ho_teleport_vex.set_filter_once(of_teleport)
        sleep(2)
        ho_teleport_vex.clear_filter()
        sleep_until(pm_vex.test_any_inside())
    vex_door.set_device_position(0)

def open_hatch():
    vex_dome.set_device_position(1)

def clear_hatch():
    vex_dome.delete_object()

def return_door():
    vex_door.set_device_position(1)

def close_field():
    wardens_gift.take_away()
    teleport_2.delete_object()
    teleport_3.delete_object()
    teleport_4.delete_object()
    teleport_5.delete_object()
    o_warden.delete_object()
    o_door_block.delete_object()
    o_door_block_1.delete_object()
    vex_door.set_device_position(0)
    sleep(1.8)
    field_2_door_object.set_device_position(0)

def r1_pre():
    place_group([hobgoblin_sniper_squads[2]])

def r1_wave1():
    place_group([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_major_squads[0], hobgoblin_major_squads[1], harpy_squads[0], minotaur_squads[0], cloud_center_squad])

def r1_wave1_down():
    return squads_dead([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_major_squads[0], hobgoblin_major_squads[1], harpy_squads[0], minotaur_squads[0], cloud_center_squad], [])

def r1_wave2():
    seq_roar.start()
    place_group([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], harpy_squads[0], hobgoblin_squads[1]])

def r1_wave2_down():
    return squads_dead([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], harpy_squads[0], hobgoblin_squads[1]], [])

def r1_wave3():
    place_group([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], harpy_squads[0], minotaur_squads[1]])

def r1_wave3_down():
    return squads_dead([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], harpy_squads[0], minotaur_squads[1]], [])

def r2_twist_begin():
    r2_twist_flag = false
    r2_twist.restart()

def r2_twist_done():
    return r2_twist_flag

script r2_twist():
    twist_vip_vex.begin()
    place_group([vip_vex_major, vip_vex_cloud])
    twist_vip_vex.run(vip_vex_major)
    sleep_until(squads_dead([vip_vex_major, vip_vex_cloud], []))
    twist_vip_vex.finish()
    r2_twist_flag = true

def r3_twist_begin():
    r3_twist_flag = false
    r3_twist.restart()

def r3_twist_done():
    return r3_twist_flag

script r3_twist():
    vex_destroy_objects_twist.begin()
    vex_destroy_objects_twist.finish()
    r3_twist_flag = true

def r4_twist_begin():
    r4_twist_flag = false
    r4_twist.restart()

def r4_twist_done():
    return r4_twist_flag

script r4_twist():
    twist_disarm_vex.begin()
    twist_disarm_vex.finish()
    r4_twist_flag = true

def r5_cinematic():
    r5_adds_due = false
    vex_intro.play()
    r5_adds_timer.restart()

script r5_adds_timer():
    sleep(11)
    r5_adds_due = true

def r5_film_over():
    return vex_intro.done()

def r5_adds_time():
    return r5_adds_due

def r5_boss():
    place_group([sq_boss_1])

def r5_boss_freeze():
    sq_boss_1.activate_temperament("temper_freeze")

def r5_boss_free():
    sq_boss_1.deactivate_temperament("temper_freeze")
    sq_boss_1.activate_temperament("0x9d133494")

def r5_boss_down():
    return squads_dead([sq_boss_1], [])

def r5_fade():
    seq_fade_in.start()

def r5_adds():
    place_group([goblin_squads[0], goblin_squads[1], goblin_squads[2], hobgoblin_squads[0], hobgoblin_squads[1], hobgoblin_major_squads[0], hobgoblin_major_squads[1], hobgoblin_major_squads[2], harpy_squads[0]])

def r5_adds_down():
    return squads_dead([goblin_squads[0], goblin_squads[1], goblin_squads[2], hobgoblin_squads[0], hobgoblin_squads[1], hobgoblin_major_squads[0], hobgoblin_major_squads[1], hobgoblin_major_squads[2], harpy_squads[0]], [])

def r5_adds_kill():
    goblin_squads[0].kill()
    goblin_squads[1].kill()
    goblin_squads[2].kill()
    hobgoblin_squads[0].kill()
    hobgoblin_squads[1].kill()
    hobgoblin_major_squads[0].kill()
    hobgoblin_major_squads[1].kill()
    hobgoblin_major_squads[2].kill()
    harpy_squads[0].kill()

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_goldfish\arena_goldfish\arena_goldfish_vex.es
#
# The vex of Prison of Elders: Taken, in the bundle 0x3dd12213 (slice set 8; no name found for
# it): three waves, the three twists, the boss with his film and his adds. Rows: all of them, by
# the names they have in the Prison of Elders. The waves and adds are those a captured level of
# that arena has for this faction, as far as the squads are here; the squads only this world has
# come with the later waves (ours). Each squad's wait is the shared rule of carry.mjs
# (arena_goldfish_squadwait.esu); a boss is never given up on. Not written: the blights
# (pf_blight, whose squads the export has no members for), the area effect (ho_vexarea), the
# performance (boss_machine), the mines and the squad groups.

@activity_bundle(0x3dd12213)
bool twist_over = false
bool adds_due = false
object field_2_door_object
object vex_door
sequence seq_fade_in
sequence seq_roar
static_array<squad, 4> goblin_squads
static_array<squad, 3> hobgoblin_squads
static_array<squad, 3> hobgoblin_major_squads
static_array<squad, 2> harpy_squads
static_array<squad, 3> minotaur_squads
static_array<squad, 5> acolyte_turret_squads
squad sq_boss_1
squad vip_vex_major
objective main_objective
arena_goldfish_destroy vex_destroy_objects_twist
arena_goldfish_defend twist_disarm_vex
arena_goldfish_vip twist_vip_vex
arena_goldfish_cutscene vex_intro
arena_goldfish_squadwait cw_0
arena_goldfish_squadwait cw_1
arena_goldfish_squadwait cw_2
arena_goldfish_squadwait cw_3
arena_goldfish_squadwait cw_4
arena_goldfish_squadwait cw_5
arena_goldfish_squadwait cw_6
arena_goldfish_squadwait cw_7
arena_goldfish_squadwait cw_8
arena_goldfish_squadwait cw_9
arena_goldfish_squadwait cw_10
arena_goldfish_squadwait cw_11
arena_goldfish_squadwait cw_12
arena_goldfish_squadwait cw_13
arena_goldfish_squadwait cw_14
arena_goldfish_squadwait cw_15
arena_goldfish_squadwait cw_16

def arm_squad(sq):
    if sq.was_reported_alive():
        sq.remove()  # it comes again: place() alone brings nobody a second time
    sq.set_objective(main_objective)
    main_objective.add_squad(sq)
    if sq == sq_boss_1:
        sq.set_task("boss_task")
        return
    sq.set_task("follow_player_task")

# The wait on a squad (ours, see arena_goldfish_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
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
    if sq == hobgoblin_squads[1]:
        cw_9.mark()
    if sq == acolyte_turret_squads[0]:
        cw_10.mark()
    if sq == minotaur_squads[1]:
        cw_11.mark()
    if sq == acolyte_turret_squads[1]:
        cw_12.mark()
    if sq == acolyte_turret_squads[2]:
        cw_13.mark()
    if sq == vip_vex_major:
        cw_14.mark()
    if sq == sq_boss_1:
        cw_15.mark()
    if sq == hobgoblin_major_squads[2]:
        cw_16.mark()
    pass

def squad_gone(sq):
    if sq == goblin_squads[0]:
        return cw_0.gone(goblin_squads[0], "goblin_squads[0]", false, "")
    if sq == goblin_squads[1]:
        return cw_1.gone(goblin_squads[1], "goblin_squads[1]", false, "")
    if sq == goblin_squads[2]:
        return cw_2.gone(goblin_squads[2], "goblin_squads[2]", false, "")
    if sq == goblin_squads[3]:
        return cw_3.gone(goblin_squads[3], "goblin_squads[3]", false, "")
    if sq == hobgoblin_squads[0]:
        return cw_4.gone(hobgoblin_squads[0], "hobgoblin_squads[0]", false, "")
    if sq == hobgoblin_major_squads[0]:
        return cw_5.gone(hobgoblin_major_squads[0], "hobgoblin_major_squads[0]", false, "")
    if sq == hobgoblin_major_squads[1]:
        return cw_6.gone(hobgoblin_major_squads[1], "hobgoblin_major_squads[1]", false, "")
    if sq == harpy_squads[0]:
        return cw_7.gone(harpy_squads[0], "harpy_squads[0]", false, "")
    if sq == minotaur_squads[0]:
        return cw_8.gone(minotaur_squads[0], "minotaur_squads[0]", false, "")
    if sq == hobgoblin_squads[1]:
        return cw_9.gone(hobgoblin_squads[1], "hobgoblin_squads[1]", false, "")
    if sq == acolyte_turret_squads[0]:
        return cw_10.gone(acolyte_turret_squads[0], "acolyte_turret_squads[0]", false, "")
    if sq == minotaur_squads[1]:
        return cw_11.gone(minotaur_squads[1], "minotaur_squads[1]", false, "")
    if sq == acolyte_turret_squads[1]:
        return cw_12.gone(acolyte_turret_squads[1], "acolyte_turret_squads[1]", false, "")
    if sq == acolyte_turret_squads[2]:
        return cw_13.gone(acolyte_turret_squads[2], "acolyte_turret_squads[2]", false, "")
    if sq == vip_vex_major:
        return cw_14.gone(vip_vex_major, "vip_vex_major", false, "")
    if sq == sq_boss_1:
        return cw_15.gone(sq_boss_1, "sq_boss_1", true, "in the last fight of this world, before its end")
    if sq == hobgoblin_major_squads[2]:
        return cw_16.gone(hobgoblin_major_squads[2], "hobgoblin_major_squads[2]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(goblin_squads[0], "goblin_squads[0]", false, "") or held
        held = cw_1.observe(goblin_squads[1], "goblin_squads[1]", false, "") or held
        held = cw_2.observe(goblin_squads[2], "goblin_squads[2]", false, "") or held
        held = cw_3.observe(goblin_squads[3], "goblin_squads[3]", false, "") or held
        held = cw_4.observe(hobgoblin_squads[0], "hobgoblin_squads[0]", false, "") or held
        held = cw_5.observe(hobgoblin_major_squads[0], "hobgoblin_major_squads[0]", false, "") or held
        held = cw_6.observe(hobgoblin_major_squads[1], "hobgoblin_major_squads[1]", false, "") or held
        held = cw_7.observe(harpy_squads[0], "harpy_squads[0]", false, "") or held
        held = cw_8.observe(minotaur_squads[0], "minotaur_squads[0]", false, "") or held
        held = cw_9.observe(hobgoblin_squads[1], "hobgoblin_squads[1]", false, "") or held
        held = cw_10.observe(acolyte_turret_squads[0], "acolyte_turret_squads[0]", false, "") or held
        held = cw_11.observe(minotaur_squads[1], "minotaur_squads[1]", false, "") or held
        held = cw_12.observe(acolyte_turret_squads[1], "acolyte_turret_squads[1]", false, "") or held
        held = cw_13.observe(acolyte_turret_squads[2], "acolyte_turret_squads[2]", false, "") or held
        held = cw_14.observe(vip_vex_major, "vip_vex_major", false, "") or held
        held = cw_15.observe(sq_boss_1, "sq_boss_1", true, "in the last fight of this world, before its end") or held
        held = cw_16.observe(hobgoblin_major_squads[2], "hobgoblin_major_squads[2]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("arena_goldfish: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_16.pending():
            if idle_after([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_major_squads[0], hobgoblin_major_squads[1], harpy_squads[0], minotaur_squads[0], hobgoblin_squads[1], acolyte_turret_squads[0], minotaur_squads[1], acolyte_turret_squads[1], acolyte_turret_squads[2], vip_vex_major, sq_boss_1, hobgoblin_major_squads[2]], []) > 0:
                cw_0.give_up("goblin_squads[0]", goblin_squads[0], false)
                cw_1.give_up("goblin_squads[1]", goblin_squads[1], false)
                cw_2.give_up("goblin_squads[2]", goblin_squads[2], false)
                cw_3.give_up("goblin_squads[3]", goblin_squads[3], false)
                cw_4.give_up("hobgoblin_squads[0]", hobgoblin_squads[0], false)
                cw_5.give_up("hobgoblin_major_squads[0]", hobgoblin_major_squads[0], true)
                cw_6.give_up("hobgoblin_major_squads[1]", hobgoblin_major_squads[1], true)
                cw_7.give_up("harpy_squads[0]", harpy_squads[0], false)
                cw_8.give_up("minotaur_squads[0]", minotaur_squads[0], true)
                cw_9.give_up("hobgoblin_squads[1]", hobgoblin_squads[1], false)
                cw_10.give_up("acolyte_turret_squads[0]", acolyte_turret_squads[0], false)
                cw_11.give_up("minotaur_squads[1]", minotaur_squads[1], true)
                cw_12.give_up("acolyte_turret_squads[1]", acolyte_turret_squads[1], false)
                cw_13.give_up("acolyte_turret_squads[2]", acolyte_turret_squads[2], false)
                cw_14.give_up("vip_vex_major", vip_vex_major, true)
                cw_16.give_up("hobgoblin_major_squads[2]", hobgoblin_major_squads[2], true)
            elif (cw_0.met(goblin_squads[0]) or cw_1.met(goblin_squads[1]) or cw_2.met(goblin_squads[2]) or cw_3.met(goblin_squads[3]) or cw_4.met(hobgoblin_squads[0]) or cw_5.met(hobgoblin_major_squads[0]) or cw_6.met(hobgoblin_major_squads[1]) or cw_7.met(harpy_squads[0]) or cw_8.met(minotaur_squads[0]) or cw_9.met(hobgoblin_squads[1]) or cw_10.met(acolyte_turret_squads[0]) or cw_11.met(minotaur_squads[1]) or cw_12.met(acolyte_turret_squads[1]) or cw_13.met(acolyte_turret_squads[2]) or cw_14.met(vip_vex_major) or cw_16.met(hobgoblin_major_squads[2])) and fight_quiet([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_major_squads[0], hobgoblin_major_squads[1], harpy_squads[0], minotaur_squads[0], hobgoblin_squads[1], acolyte_turret_squads[0], minotaur_squads[1], acolyte_turret_squads[1], acolyte_turret_squads[2], vip_vex_major, sq_boss_1, hobgoblin_major_squads[2]]):
                cw_0.leave_out("goblin_squads[0]", goblin_squads[0])
                cw_1.leave_out("goblin_squads[1]", goblin_squads[1])
                cw_2.leave_out("goblin_squads[2]", goblin_squads[2])
                cw_3.leave_out("goblin_squads[3]", goblin_squads[3])
                cw_4.leave_out("hobgoblin_squads[0]", hobgoblin_squads[0])
                cw_5.leave_out("hobgoblin_major_squads[0]", hobgoblin_major_squads[0])
                cw_6.leave_out("hobgoblin_major_squads[1]", hobgoblin_major_squads[1])
                cw_7.leave_out("harpy_squads[0]", harpy_squads[0])
                cw_8.leave_out("minotaur_squads[0]", minotaur_squads[0])
                cw_9.leave_out("hobgoblin_squads[1]", hobgoblin_squads[1])
                cw_10.leave_out("acolyte_turret_squads[0]", acolyte_turret_squads[0])
                cw_11.leave_out("minotaur_squads[1]", minotaur_squads[1])
                cw_12.leave_out("acolyte_turret_squads[1]", acolyte_turret_squads[1])
                cw_13.leave_out("acolyte_turret_squads[2]", acolyte_turret_squads[2])
                cw_14.leave_out("vip_vex_major", vip_vex_major)
                cw_16.leave_out("hobgoblin_major_squads[2]", hobgoblin_major_squads[2])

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
        return cw_9.still_for()
    if sq == acolyte_turret_squads[0]:
        return cw_10.still_for()
    if sq == minotaur_squads[1]:
        return cw_11.still_for()
    if sq == acolyte_turret_squads[1]:
        return cw_12.still_for()
    if sq == acolyte_turret_squads[2]:
        return cw_13.still_for()
    if sq == vip_vex_major:
        return cw_14.still_for()
    if sq == sq_boss_1:
        return cw_15.still_for()
    if sq == hobgoblin_major_squads[2]:
        return cw_16.still_for()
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
arena_goldfish_gift wardens_gift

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
        o_warden.set_device_position(0.05)  # recorded in the Prison of Elders: in every round with waves, in no boss's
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
    o_warden.set_device_position(1)  # recorded in the Prison of Elders: 14.6 s after the field door, 8 s before the room's own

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

def early():
    pass  # no lone sniper of this faction here

def wave(n):
    if n == 1:
        place_group([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_major_squads[0], hobgoblin_major_squads[1], harpy_squads[0], minotaur_squads[0]])
    if n == 2:
        seq_roar.start()
        place_group([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], harpy_squads[0], hobgoblin_squads[1], acolyte_turret_squads[0]])
    if n == 3:
        place_group([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], harpy_squads[0], minotaur_squads[1], acolyte_turret_squads[1], acolyte_turret_squads[2]])

def wave_down(n):
    if n == 1:
        return squads_dead([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_major_squads[0], hobgoblin_major_squads[1], harpy_squads[0], minotaur_squads[0]], [])
    if n == 2:
        return squads_dead([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], harpy_squads[0], hobgoblin_squads[1], acolyte_turret_squads[0]], [])
    if n == 3:
        return squads_dead([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], harpy_squads[0], minotaur_squads[1], acolyte_turret_squads[1], acolyte_turret_squads[2]], [])
    return true

def twist_begin(which):
    twist_over = false
    if which == 1:
        sc_destroy.restart()
    if which == 2:
        sc_defend.restart()
    if which == 3:
        sc_vip.restart()

def twist_done():
    return twist_over

script sc_destroy():
    vex_destroy_objects_twist.begin()
    vex_destroy_objects_twist.finish()
    twist_over = true

script sc_defend():
    twist_disarm_vex.begin()
    twist_disarm_vex.finish()
    twist_over = true

script sc_vip():
    place_group([vip_vex_major])
    twist_vip_vex.run(vip_vex_major)
    sleep_until(squads_dead([vip_vex_major], []))
    twist_vip_vex.finish()
    twist_over = true

def start_film():
    adds_due = false
    vex_intro.play()
    adds_timer.restart()

script adds_timer():
    sleep(11)
    adds_due = true

def film_over():
    return vex_intro.done()

def adds_time():
    return adds_due

def place_boss():
    place_group([sq_boss_1])

def hold_boss():
    sq_boss_1.activate_temperament("temper_freeze")

def free_boss():
    sq_boss_1.deactivate_temperament("temper_freeze")
    sq_boss_1.activate_temperament("0x9d133494")
    seq_fade_in.start()

def boss_down():
    return squads_dead([sq_boss_1], [])

def bring_adds():
    place_group([goblin_squads[0], goblin_squads[1], goblin_squads[2], hobgoblin_squads[0], hobgoblin_squads[1], hobgoblin_major_squads[0], hobgoblin_major_squads[1], hobgoblin_major_squads[2], harpy_squads[0]])

def adds_down():
    return squads_dead([goblin_squads[0], goblin_squads[1], goblin_squads[2], hobgoblin_squads[0], hobgoblin_squads[1], hobgoblin_major_squads[0], hobgoblin_major_squads[1], hobgoblin_major_squads[2], harpy_squads[0]], [])

def kill_adds():
    goblin_squads[0].kill()
    goblin_squads[1].kill()
    goblin_squads[2].kill()
    hobgoblin_squads[0].kill()
    hobgoblin_squads[1].kill()
    hobgoblin_major_squads[0].kill()
    hobgoblin_major_squads[1].kill()
    hobgoblin_major_squads[2].kill()
    harpy_squads[0].kill()

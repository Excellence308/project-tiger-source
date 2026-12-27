# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_traitor\mission_traitor\bundle_253d3c66.es
#
# The lower tower: the bundle 0x253d3c66 (slice set 96; no name found for it). begin_vanguard()
# runs the vanguard fight from one table: what is placed at once, what each of the three volumes
# adds, and the count of dead that ends the objective. begin_lift() runs the lift once the console
# has been used. The console's controls (pf_tower_elevator) are armed while the elevator objective
# runs. Not written: the cloud's fade, the candy objects, the shield controller beyond its device
# position.

@activity_bundle(0x253d3c66)
bool vanguard_cleared = false
bool lift_up = false
objective obj_lower_tower_m09
squad sq_fallen_btm01
squad sq_fallen_sniper
squad sq_fallen_reinf_left
squad sq_fallen_reinf_right
squad sq_major_captain
squad sq_major_vandal_blade
squad sq_fallen_entrance
squad sq_vex_btm01
squad sq_vex_btm02
squad sq_vex_btm03
squad sq_cloud
trigger_volume tv_goblins_advance
player_trigger pt_goblins_advance bind(tv_goblins_advance)
trigger_volume tv_cloud
player_trigger pt_cloud bind(tv_cloud)
trigger_volume tv_blade_vandals
player_trigger pt_blade_vandals bind(tv_blade_vandals)
object o_bridge_lock_cage
object o_gravlift_shield_controller
mission_traitor_interact pf_tower_elevator
mission_traitor_squadwait cw_0
mission_traitor_squadwait cw_1
mission_traitor_squadwait cw_2
mission_traitor_squadwait cw_3
mission_traitor_squadwait cw_4

# The wait on a squad (ours, see mission_traitor_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
static_array<object, 15> candy_dynamic_objects
def carry_mark(sq):
    if sq == sq_fallen_reinf_left:
        cw_0.mark()
    if sq == sq_fallen_reinf_right:
        cw_1.mark()
    if sq == sq_fallen_sniper:
        cw_2.mark()
    if sq == sq_major_captain:
        cw_3.mark()
    if sq == sq_major_vandal_blade:
        cw_4.mark()
    pass

def squad_gone(sq):
    if sq == sq_fallen_reinf_left:
        return cw_0.gone(sq_fallen_reinf_left, "sq_fallen_reinf_left", false, "")
    if sq == sq_fallen_reinf_right:
        return cw_1.gone(sq_fallen_reinf_right, "sq_fallen_reinf_right", false, "")
    if sq == sq_fallen_sniper:
        return cw_2.gone(sq_fallen_sniper, "sq_fallen_sniper", false, "")
    if sq == sq_major_captain:
        return cw_3.gone(sq_major_captain, "sq_major_captain", false, "")
    if sq == sq_major_vandal_blade:
        return cw_4.gone(sq_major_vandal_blade, "sq_major_vandal_blade", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_fallen_reinf_left, "sq_fallen_reinf_left", false, "") or held
        held = cw_1.observe(sq_fallen_reinf_right, "sq_fallen_reinf_right", false, "") or held
        held = cw_2.observe(sq_fallen_sniper, "sq_fallen_sniper", false, "") or held
        held = cw_3.observe(sq_major_captain, "sq_major_captain", false, "") or held
        held = cw_4.observe(sq_major_vandal_blade, "sq_major_vandal_blade", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_traitor: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending():
            if idle_after([sq_fallen_reinf_left, sq_fallen_reinf_right, sq_fallen_sniper, sq_major_captain, sq_major_vandal_blade], []) > 0:
                cw_0.give_up("sq_fallen_reinf_left", sq_fallen_reinf_left, true)
                cw_1.give_up("sq_fallen_reinf_right", sq_fallen_reinf_right, true)
                cw_2.give_up("sq_fallen_sniper", sq_fallen_sniper, false)
                cw_3.give_up("sq_major_captain", sq_major_captain, true)
                cw_4.give_up("sq_major_vandal_blade", sq_major_vandal_blade, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_fallen_reinf_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_reinf_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_major_captain:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_major_vandal_blade:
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
    if sq == sq_fallen_reinf_left:
        return cw_0.still_for()
    if sq == sq_fallen_reinf_right:
        return cw_1.still_for()
    if sq == sq_fallen_sniper:
        return cw_2.still_for()
    if sq == sq_major_captain:
        return cw_3.still_for()
    if sq == sq_major_vandal_blade:
        return cw_4.still_for()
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

# The elevator's controls (ours: what using them does is not written): armed while the elevator objective runs, cleared when it ends.
def arm_elevator():
    pf_tower_elevator.arm()

def disarm_elevator():
    pf_tower_elevator.disarm()

def begin_vanguard():
    begin_vanguard_0.wake()
    begin_vanguard_1.wake()
    begin_vanguard_2.wake()
    begin_vanguard_3.wake()

script begin_vanguard_0():
    o_gravlift_shield_controller.create()
    sq_fallen_btm01.set_objective(obj_lower_tower_m09)
    sq_fallen_btm01.set_task("0xF9F77430")
    sq_fallen_btm01.place()
    sq_fallen_entrance.set_objective(obj_lower_tower_m09)
    sq_fallen_entrance.set_task("0xB876BBD4")
    sq_fallen_entrance.place()
    sq_major_vandal_blade.set_objective(obj_lower_tower_m09)
    sq_major_vandal_blade.set_task("0x55E1B71C")
    carry_mark(sq_major_vandal_blade)
    sq_major_vandal_blade.place()
    sq_major_captain.set_objective(obj_lower_tower_m09)
    sq_major_captain.set_task("0x2D3D27FD")
    carry_mark(sq_major_captain)
    sq_major_captain.place()
    sq_vex_btm01.set_objective(obj_lower_tower_m09)
    sq_vex_btm01.set_task("0x6CA06FA2")
    sq_vex_btm01.place()
    sq_vex_btm02.set_objective(obj_lower_tower_m09)
    sq_vex_btm02.set_task("0x3B4AFA85")
    sq_vex_btm02.place()

script begin_vanguard_1():
    pt_cloud.reset()
    sleep_until(pt_cloud.is_triggered())
    sq_vex_btm03.set_objective(obj_lower_tower_m09)
    sq_vex_btm03.set_task("0x29F4E622")
    sq_vex_btm03.place()
    sq_cloud.set_objective(obj_lower_tower_m09)
    sq_cloud.set_task("0x516459E5")
    sq_cloud.place()
    sq_fallen_reinf_left.set_objective(obj_lower_tower_m09)
    sq_fallen_reinf_left.set_task("0x516459E5")
    carry_mark(sq_fallen_reinf_left)
    sq_fallen_reinf_left.place()
    sq_fallen_reinf_right.set_objective(obj_lower_tower_m09)
    sq_fallen_reinf_right.set_task("0x516459E5")
    carry_mark(sq_fallen_reinf_right)
    sq_fallen_reinf_right.place()
    sq_fallen_sniper.set_objective(obj_lower_tower_m09)
    sq_fallen_sniper.set_task("0x3E6545DC")
    carry_mark(sq_fallen_sniper)
    sq_fallen_sniper.place()
    sleep(1)
    sleep_until(squads_dead([sq_fallen_reinf_left, sq_fallen_reinf_right, sq_fallen_sniper, sq_major_captain, sq_major_vandal_blade], []))
    vanguard_cleared = true

script begin_vanguard_2():
    pt_blade_vandals.reset()
    sleep_until(pt_blade_vandals.is_triggered())
    sq_major_vandal_blade.set_task("0xAD141C5E")

script begin_vanguard_3():
    pt_goblins_advance.reset()
    sleep_until(pt_goblins_advance.is_triggered())
    sq_vex_btm02.set_task("0x4F08DC2B")

def is_vanguard_cleared():
    return vanguard_cleared

def elevator_used():
    return pf_tower_elevator.used()

def begin_lift():
    begin_lift_0.wake()

script begin_lift_0():
    sleep(2)
    pf_tower_elevator._object.set_device_position(0.1)
    o_bridge_lock_cage.create()
    sleep(3)
    pf_tower_elevator._object.set_device_position(1)
    sleep(2)
    o_bridge_lock_cage.set_device_position(1)
    o_gravlift_shield_controller.set_device_position(1)
    sleep(1)
    o_bridge_lock_cage.delete_object()
    lift_up = true

def is_lift_up():
    return lift_up

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_fallen_btm01.area_entered()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    candy_dynamic_objects[0].create()
    candy_dynamic_objects[10].create()
    candy_dynamic_objects[11].create()
    candy_dynamic_objects[12].create()
    candy_dynamic_objects[13].create()
    candy_dynamic_objects[14].create()
    candy_dynamic_objects[1].create()
    candy_dynamic_objects[2].create()
    candy_dynamic_objects[3].create()
    candy_dynamic_objects[4].create()
    candy_dynamic_objects[5].create()
    candy_dynamic_objects[6].create()
    candy_dynamic_objects[7].create()
    candy_dynamic_objects[8].create()
    candy_dynamic_objects[9].create()

@startup()
script sc_area():
    make_area()

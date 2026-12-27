# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m6_reactor\act_moon_m6_reactor\enc_uppercitadel_m6.es
#
# The Upper Citadel: the encounter of phase_uppercitadel, in the bundle enc_uppercitadel_m6 (slice
# set 96). The entry troopers, the hall's captain, dregs and vandals, the ledge's dregs, vandals
# and servitor, the temple's shanks and vandals and the chain wizard, and the two dropships with
# their pilots. Authored from the row names; the order, and which squads come at which volume, are
# ours (the rows say neither). Opened, stand-in (ours): the door (o_door), as the first phase that
# lists the encounter starts its objective; the squads are pointed at the encounter's AI objective
# (obj_uppercitadel_m6). Not written: the fallen announce sequence, the kill volumes, the
# control-point sets of the dropships' flights, the squad groups (the rows list no children) and
# the nav points.

@activity_bundle("enc_uppercitadel_m6")
bool baron_done = false
trigger_volume tv_hall
player_trigger pt_hall bind(tv_hall)
trigger_volume tv_ledge
player_trigger pt_ledge bind(tv_ledge)
trigger_volume tv_window
player_trigger pt_window bind(tv_window)
trigger_volume tv_temple
player_trigger pt_temple bind(tv_temple)
trigger_volume tv_dropship_ledge
player_trigger pt_dropship_ledge bind(tv_dropship_ledge)
trigger_volume tv_dropship_window
player_trigger pt_dropship_window bind(tv_dropship_window)
squad sq_entry_trooper_a
squad sq_entry_trooper_b
objective obj_uppercitadel_m6
squad sq_hall_dreg_a
squad sq_hall_dreg_b
squad sq_hall_dreg_c
squad sq_hall_vandal_a
squad sq_hall_vandal_b
squad sq_hall_captain
squad sq_ledge_dreg_a
squad sq_ledge_dreg_b
squad sq_ledge_dreg_c
squad sq_ledge_dreg_d
squad sq_ledge_vandal_a
squad sq_ledge_vandal_b
squad sq_ledge_vandal_c
squad sq_ledge_servitor
squad sq_dropship_ledge
squad sq_dropship_window
squad sq_temple_shank_a
squad sq_temple_shank_b
squad sq_temple_shank_c
squad sq_temple_shank_d
squad sq_temple_vandal_a
squad sq_temple_vandal_b
squad sq_temple_vandal_c
squad sq_chain_wizard
object o_door
act_moon_m6_reactor_squadwait cw_0

def arm_squad(sq):
    sq.set_objective(obj_uppercitadel_m6)

# The wait on a squad (ours, see act_moon_m6_reactor_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_hall_captain:
        cw_0.mark()
    pass

def squad_gone(sq):
    if sq == sq_hall_captain:
        return cw_0.gone(sq_hall_captain, "sq_hall_captain", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_hall_captain, "sq_hall_captain", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_moon_m6_reactor: no squad report from the game yet in this world: waits hold")
        if cw_0.pending():
            if idle_after([sq_hall_captain], []) > 0:
                cw_0.give_up("sq_hall_captain", sq_hall_captain, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_hall_captain:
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
    if sq == sq_hall_captain:
        return cw_0.still_for()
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
    o_door.create()
    o_door.set_device_position(1)

def begin_fight():
    place_squads([sq_entry_trooper_a, sq_entry_trooper_b], [])
    sc_hall.wake()
    sc_ledge.wake()
    sc_dropship_ledge.wake()
    sc_dropship_window.wake()
    sc_temple.wake()

# The entry troopers at once; every other group at its own volume, each on its own thread. A
# tester's session passes the volumes in another order than the one first written here, and runs
# past enemies, so no group waits for another group's volume or deaths (ours).
script sc_hall():
    pt_hall.reset()
    sleep_until(pt_hall.is_triggered())
    place_squads([sq_hall_dreg_a, sq_hall_dreg_b, sq_hall_dreg_c, sq_hall_vandal_a, sq_hall_vandal_b, sq_hall_captain], [])
    sleep_until(squads_dead([sq_hall_captain], []))
    baron_done = true

script sc_ledge():
    pt_ledge.reset()
    sleep_until(pt_ledge.is_triggered())
    place_squads([sq_ledge_dreg_a, sq_ledge_dreg_b, sq_ledge_dreg_c, sq_ledge_dreg_d, sq_ledge_vandal_a, sq_ledge_vandal_b, sq_ledge_vandal_c], [])
    arm_squad(sq_ledge_servitor)
    sq_ledge_servitor.set_task("0xF880C6A3")  # ours (name match)
    sq_ledge_servitor.place()

script sc_dropship_ledge():
    pt_dropship_ledge.reset()
    sleep_until(pt_dropship_ledge.is_triggered())
    place_squads([sq_dropship_ledge], [])

script sc_dropship_window():
    pt_dropship_window.reset()
    sleep_until(pt_dropship_window.is_triggered())
    place_squads([sq_dropship_window], [])

script sc_temple():
    pt_temple.reset()
    sleep_until(pt_temple.is_triggered())
    place_squads([sq_temple_shank_a, sq_temple_shank_b, sq_temple_shank_c, sq_temple_shank_d, sq_temple_vandal_a, sq_temple_vandal_b, sq_temple_vandal_c], [])
    arm_squad(sq_chain_wizard)
    sq_chain_wizard.set_task("0x3668A9B2")  # ours (name match)
    sq_chain_wizard.place()

# The kill is the baron: the hall's captain, the only captain of the encounter (inferred: no row
# says which squad the kill counts).
def baron_dead():
    return baron_done

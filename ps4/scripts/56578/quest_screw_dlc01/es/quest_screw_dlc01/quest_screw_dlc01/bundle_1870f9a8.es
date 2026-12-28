# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_screw_dlc01\quest_screw_dlc01\bundle_1870f9a8.es
#
# The final encounter: the bundle 0x1870f9a8 (slice set 88; no name found for it). Written: the 22
# squads of it: five waves of a thrall, an acolyte, a knight and a wizard squad (a to e) and two
# ogre squads. That they are waves one after the other, each once the one before is dead, and in
# the order a to e then the ogres, is inferred from the names. Not written: the door and urn
# objects, the cloud spawner on the players and the final objective: nothing says what places
# them.

@activity_bundle(0x1870f9a8)
bool waves_done = false
squad sq_final_thrall_a
squad sq_final_alcolyte_a
squad sq_final_knights_a
squad sq_final_wizards_a
objective obj_final_encounter
squad sq_final_thrall_b
squad sq_final_alcolyte_b
squad sq_final_knights_b
squad sq_final_wizards_b
squad sq_final_thrall_c
squad sq_final_alcolyte_c
squad sq_final_knights_c
squad sq_final_wizards_c
squad sq_final_thrall_d
squad sq_final_alcolyte_d
squad sq_final_knights_d
squad sq_final_wizards_d
squad sq_final_thrall_e
squad sq_final_alcolyte_e
squad sq_final_knights_e
squad sq_final_wizards_e
squad sq_final_ogre_a
squad sq_final_ogre_b
object o_door_strength
quest_screw_dlc01_squadwait cw_0
quest_screw_dlc01_squadwait cw_1
quest_screw_dlc01_squadwait cw_2
quest_screw_dlc01_squadwait cw_3
quest_screw_dlc01_squadwait cw_4
quest_screw_dlc01_squadwait cw_5
quest_screw_dlc01_squadwait cw_6
quest_screw_dlc01_squadwait cw_7
quest_screw_dlc01_squadwait cw_8
quest_screw_dlc01_squadwait cw_9
quest_screw_dlc01_squadwait cw_10
quest_screw_dlc01_squadwait cw_11
quest_screw_dlc01_squadwait cw_12
quest_screw_dlc01_squadwait cw_13
quest_screw_dlc01_squadwait cw_14
quest_screw_dlc01_squadwait cw_15
quest_screw_dlc01_squadwait cw_16
quest_screw_dlc01_squadwait cw_17
quest_screw_dlc01_squadwait cw_18
quest_screw_dlc01_squadwait cw_19
quest_screw_dlc01_squadwait cw_20
quest_screw_dlc01_squadwait cw_21

def arm_squad(sq):
    sq.set_objective(obj_final_encounter)

# The wait on a squad (ours, see quest_screw_dlc01_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_final_thrall_a:
        cw_0.mark()
    if sq == sq_final_alcolyte_a:
        cw_1.mark()
    if sq == sq_final_knights_a:
        cw_2.mark()
    if sq == sq_final_wizards_a:
        cw_3.mark()
    if sq == sq_final_thrall_b:
        cw_4.mark()
    if sq == sq_final_alcolyte_b:
        cw_5.mark()
    if sq == sq_final_knights_b:
        cw_6.mark()
    if sq == sq_final_wizards_b:
        cw_7.mark()
    if sq == sq_final_thrall_c:
        cw_8.mark()
    if sq == sq_final_alcolyte_c:
        cw_9.mark()
    if sq == sq_final_knights_c:
        cw_10.mark()
    if sq == sq_final_wizards_c:
        cw_11.mark()
    if sq == sq_final_thrall_d:
        cw_12.mark()
    if sq == sq_final_alcolyte_d:
        cw_13.mark()
    if sq == sq_final_knights_d:
        cw_14.mark()
    if sq == sq_final_wizards_d:
        cw_15.mark()
    if sq == sq_final_thrall_e:
        cw_16.mark()
    if sq == sq_final_alcolyte_e:
        cw_17.mark()
    if sq == sq_final_knights_e:
        cw_18.mark()
    if sq == sq_final_wizards_e:
        cw_19.mark()
    if sq == sq_final_ogre_a:
        cw_20.mark()
    if sq == sq_final_ogre_b:
        cw_21.mark()
    pass

def squad_gone(sq):
    if sq == sq_final_thrall_a:
        return cw_0.gone(sq_final_thrall_a, "sq_final_thrall_a", false, "")
    if sq == sq_final_alcolyte_a:
        return cw_1.gone(sq_final_alcolyte_a, "sq_final_alcolyte_a", false, "")
    if sq == sq_final_knights_a:
        return cw_2.gone(sq_final_knights_a, "sq_final_knights_a", false, "")
    if sq == sq_final_wizards_a:
        return cw_3.gone(sq_final_wizards_a, "sq_final_wizards_a", false, "")
    if sq == sq_final_thrall_b:
        return cw_4.gone(sq_final_thrall_b, "sq_final_thrall_b", false, "")
    if sq == sq_final_alcolyte_b:
        return cw_5.gone(sq_final_alcolyte_b, "sq_final_alcolyte_b", false, "")
    if sq == sq_final_knights_b:
        return cw_6.gone(sq_final_knights_b, "sq_final_knights_b", false, "")
    if sq == sq_final_wizards_b:
        return cw_7.gone(sq_final_wizards_b, "sq_final_wizards_b", false, "")
    if sq == sq_final_thrall_c:
        return cw_8.gone(sq_final_thrall_c, "sq_final_thrall_c", false, "")
    if sq == sq_final_alcolyte_c:
        return cw_9.gone(sq_final_alcolyte_c, "sq_final_alcolyte_c", false, "")
    if sq == sq_final_knights_c:
        return cw_10.gone(sq_final_knights_c, "sq_final_knights_c", false, "")
    if sq == sq_final_wizards_c:
        return cw_11.gone(sq_final_wizards_c, "sq_final_wizards_c", false, "")
    if sq == sq_final_thrall_d:
        return cw_12.gone(sq_final_thrall_d, "sq_final_thrall_d", false, "")
    if sq == sq_final_alcolyte_d:
        return cw_13.gone(sq_final_alcolyte_d, "sq_final_alcolyte_d", false, "")
    if sq == sq_final_knights_d:
        return cw_14.gone(sq_final_knights_d, "sq_final_knights_d", false, "")
    if sq == sq_final_wizards_d:
        return cw_15.gone(sq_final_wizards_d, "sq_final_wizards_d", false, "")
    if sq == sq_final_thrall_e:
        return cw_16.gone(sq_final_thrall_e, "sq_final_thrall_e", true, "in the last fight of this world, before its end")
    if sq == sq_final_alcolyte_e:
        return cw_17.gone(sq_final_alcolyte_e, "sq_final_alcolyte_e", true, "in the last fight of this world, before its end")
    if sq == sq_final_knights_e:
        return cw_18.gone(sq_final_knights_e, "sq_final_knights_e", true, "in the last fight of this world, before its end")
    if sq == sq_final_wizards_e:
        return cw_19.gone(sq_final_wizards_e, "sq_final_wizards_e", true, "in the last fight of this world, before its end")
    if sq == sq_final_ogre_a:
        return cw_20.gone(sq_final_ogre_a, "sq_final_ogre_a", true, "in the last fight of this world, before its end")
    if sq == sq_final_ogre_b:
        return cw_21.gone(sq_final_ogre_b, "sq_final_ogre_b", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_final_thrall_a, "sq_final_thrall_a", false, "") or held
        held = cw_1.observe(sq_final_alcolyte_a, "sq_final_alcolyte_a", false, "") or held
        held = cw_2.observe(sq_final_knights_a, "sq_final_knights_a", false, "") or held
        held = cw_3.observe(sq_final_wizards_a, "sq_final_wizards_a", false, "") or held
        held = cw_4.observe(sq_final_thrall_b, "sq_final_thrall_b", false, "") or held
        held = cw_5.observe(sq_final_alcolyte_b, "sq_final_alcolyte_b", false, "") or held
        held = cw_6.observe(sq_final_knights_b, "sq_final_knights_b", false, "") or held
        held = cw_7.observe(sq_final_wizards_b, "sq_final_wizards_b", false, "") or held
        held = cw_8.observe(sq_final_thrall_c, "sq_final_thrall_c", false, "") or held
        held = cw_9.observe(sq_final_alcolyte_c, "sq_final_alcolyte_c", false, "") or held
        held = cw_10.observe(sq_final_knights_c, "sq_final_knights_c", false, "") or held
        held = cw_11.observe(sq_final_wizards_c, "sq_final_wizards_c", false, "") or held
        held = cw_12.observe(sq_final_thrall_d, "sq_final_thrall_d", false, "") or held
        held = cw_13.observe(sq_final_alcolyte_d, "sq_final_alcolyte_d", false, "") or held
        held = cw_14.observe(sq_final_knights_d, "sq_final_knights_d", false, "") or held
        held = cw_15.observe(sq_final_wizards_d, "sq_final_wizards_d", false, "") or held
        held = cw_16.observe(sq_final_thrall_e, "sq_final_thrall_e", true, "in the last fight of this world, before its end") or held
        held = cw_17.observe(sq_final_alcolyte_e, "sq_final_alcolyte_e", true, "in the last fight of this world, before its end") or held
        held = cw_18.observe(sq_final_knights_e, "sq_final_knights_e", true, "in the last fight of this world, before its end") or held
        held = cw_19.observe(sq_final_wizards_e, "sq_final_wizards_e", true, "in the last fight of this world, before its end") or held
        held = cw_20.observe(sq_final_ogre_a, "sq_final_ogre_a", true, "in the last fight of this world, before its end") or held
        held = cw_21.observe(sq_final_ogre_b, "sq_final_ogre_b", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_screw_dlc01: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending():
            if idle_after([sq_final_thrall_a, sq_final_alcolyte_a, sq_final_knights_a, sq_final_wizards_a, sq_final_thrall_b, sq_final_alcolyte_b, sq_final_knights_b, sq_final_wizards_b, sq_final_thrall_c, sq_final_alcolyte_c, sq_final_knights_c, sq_final_wizards_c, sq_final_thrall_d, sq_final_alcolyte_d, sq_final_knights_d, sq_final_wizards_d, sq_final_thrall_e, sq_final_alcolyte_e, sq_final_knights_e, sq_final_wizards_e, sq_final_ogre_a, sq_final_ogre_b], []) > 0:
                cw_0.give_up("sq_final_thrall_a", sq_final_thrall_a, false)
                cw_1.give_up("sq_final_alcolyte_a", sq_final_alcolyte_a, false)
                cw_2.give_up("sq_final_knights_a", sq_final_knights_a, false)
                cw_3.give_up("sq_final_wizards_a", sq_final_wizards_a, true)
                cw_4.give_up("sq_final_thrall_b", sq_final_thrall_b, false)
                cw_5.give_up("sq_final_alcolyte_b", sq_final_alcolyte_b, false)
                cw_6.give_up("sq_final_knights_b", sq_final_knights_b, false)
                cw_7.give_up("sq_final_wizards_b", sq_final_wizards_b, true)
                cw_8.give_up("sq_final_thrall_c", sq_final_thrall_c, false)
                cw_9.give_up("sq_final_alcolyte_c", sq_final_alcolyte_c, false)
                cw_10.give_up("sq_final_knights_c", sq_final_knights_c, false)
                cw_11.give_up("sq_final_wizards_c", sq_final_wizards_c, true)
                cw_12.give_up("sq_final_thrall_d", sq_final_thrall_d, false)
                cw_13.give_up("sq_final_alcolyte_d", sq_final_alcolyte_d, false)
                cw_14.give_up("sq_final_knights_d", sq_final_knights_d, false)
                cw_15.give_up("sq_final_wizards_d", sq_final_wizards_d, true)
                cw_16.give_up("sq_final_thrall_e", sq_final_thrall_e, false)
                cw_17.give_up("sq_final_alcolyte_e", sq_final_alcolyte_e, false)
                cw_18.give_up("sq_final_knights_e", sq_final_knights_e, false)
                cw_19.give_up("sq_final_wizards_e", sq_final_wizards_e, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_final_wizards_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_final_wizards_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_final_wizards_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_final_wizards_d:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_final_wizards_e:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_final_ogre_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_final_ogre_b:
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
    if sq == sq_final_thrall_a:
        return cw_0.still_for()
    if sq == sq_final_alcolyte_a:
        return cw_1.still_for()
    if sq == sq_final_knights_a:
        return cw_2.still_for()
    if sq == sq_final_wizards_a:
        return cw_3.still_for()
    if sq == sq_final_thrall_b:
        return cw_4.still_for()
    if sq == sq_final_alcolyte_b:
        return cw_5.still_for()
    if sq == sq_final_knights_b:
        return cw_6.still_for()
    if sq == sq_final_wizards_b:
        return cw_7.still_for()
    if sq == sq_final_thrall_c:
        return cw_8.still_for()
    if sq == sq_final_alcolyte_c:
        return cw_9.still_for()
    if sq == sq_final_knights_c:
        return cw_10.still_for()
    if sq == sq_final_wizards_c:
        return cw_11.still_for()
    if sq == sq_final_thrall_d:
        return cw_12.still_for()
    if sq == sq_final_alcolyte_d:
        return cw_13.still_for()
    if sq == sq_final_knights_d:
        return cw_14.still_for()
    if sq == sq_final_wizards_d:
        return cw_15.still_for()
    if sq == sq_final_thrall_e:
        return cw_16.still_for()
    if sq == sq_final_alcolyte_e:
        return cw_17.still_for()
    if sq == sq_final_knights_e:
        return cw_18.still_for()
    if sq == sq_final_wizards_e:
        return cw_19.still_for()
    if sq == sq_final_ogre_a:
        return cw_20.still_for()
    if sq == sq_final_ogre_b:
        return cw_21.still_for()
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
    o_door_strength.create()
    o_door_strength.set_device_position(1)

def begin_waves():
    sc_waves.wake()

script sc_waves():
    place_squads([sq_final_thrall_a, sq_final_alcolyte_a, sq_final_knights_a, sq_final_wizards_a], [])
    sleep_until(squads_dead([sq_final_thrall_a, sq_final_alcolyte_a, sq_final_knights_a, sq_final_wizards_a], []))
    place_squads([sq_final_thrall_b, sq_final_alcolyte_b, sq_final_knights_b, sq_final_wizards_b], [])
    sleep_until(squads_dead([sq_final_thrall_b, sq_final_alcolyte_b, sq_final_knights_b, sq_final_wizards_b], []))
    place_squads([sq_final_thrall_c, sq_final_alcolyte_c, sq_final_knights_c, sq_final_wizards_c], [])
    sleep_until(squads_dead([sq_final_thrall_c, sq_final_alcolyte_c, sq_final_knights_c, sq_final_wizards_c], []))
    place_squads([sq_final_thrall_d, sq_final_alcolyte_d, sq_final_knights_d, sq_final_wizards_d], [])
    sleep_until(squads_dead([sq_final_thrall_d, sq_final_alcolyte_d, sq_final_knights_d, sq_final_wizards_d], []))
    place_squads([sq_final_thrall_e, sq_final_alcolyte_e, sq_final_knights_e, sq_final_wizards_e], [])
    sleep_until(squads_dead([sq_final_thrall_e, sq_final_alcolyte_e, sq_final_knights_e, sq_final_wizards_e], []))
    place_squads([sq_final_ogre_a, sq_final_ogre_b], [])
    sleep_until(squads_dead([sq_final_ogre_a, sq_final_ogre_b], []))
    waves_done = true

def waves_cleared():
    return waves_done

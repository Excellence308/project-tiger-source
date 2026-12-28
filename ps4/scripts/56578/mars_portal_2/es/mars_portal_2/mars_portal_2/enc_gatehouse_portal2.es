# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_2\mars_portal_2\enc_gatehouse_portal2.es
#
# The gatehouse cave: the encounter of phase00_mesa_garage, in the bundle
# enc_gatehouse_portal2 (slice set 72). Fifteen Cabal squads in six areas (the entry's
# left and centre, the platform's centre and left, the exit's centre and back; one
# squad carries three legionary members) and the door of the Mesa gatehouse.
# Authored from the row names; the order is ours. Not written: the two reinforcement
# volumes (tv_cave_center_reinf, tv_cave_exit_reinf: no trigger or monitor row), the
# AI objective and the squad groups (the rows list no children).

@activity_bundle("enc_gatehouse_portal2")
bool cave_done = false
objective obj_gatehouse_cabal
object o_mesa_gatehouse_door
squad sq_cave_entry_left_anchor
squad sq_cave_entry_left_support1
squad sq_cave_entry_center_anchor
squad sq_cave_entry_center_support1
squad sq_cave_entry_center_support2
squad sq_cave_platform_center_anchor
squad sq_cave_platform_center_support1
squad sq_cave_platform_center_support2
squad sq_cave_platform_left_anchor
squad sq_cave_platform_left_support1
squad sq_cave_exit_center_anchor
squad sq_cave_exit_support1
squad sq_cave_exit_support2
squad sq_cave_exit_back_anchor
squad sq_cave_exit_back_support1
mars_portal_2_squadwait cw_0
mars_portal_2_squadwait cw_1
mars_portal_2_squadwait cw_2
mars_portal_2_squadwait cw_3
mars_portal_2_squadwait cw_4
mars_portal_2_squadwait cw_5
mars_portal_2_squadwait cw_6
mars_portal_2_squadwait cw_7
mars_portal_2_squadwait cw_8
mars_portal_2_squadwait cw_9
mars_portal_2_squadwait cw_10
mars_portal_2_squadwait cw_11
mars_portal_2_squadwait cw_12
mars_portal_2_squadwait cw_13
mars_portal_2_squadwait cw_14

# The wait on a squad (ours, see mars_portal_2_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_cave_entry_left_anchor:
        cw_0.mark()
    if sq == sq_cave_entry_left_support1:
        cw_1.mark()
    if sq == sq_cave_entry_center_anchor:
        cw_2.mark()
    if sq == sq_cave_entry_center_support1:
        cw_3.mark()
    if sq == sq_cave_entry_center_support2:
        cw_4.mark()
    if sq == sq_cave_platform_center_anchor:
        cw_5.mark()
    if sq == sq_cave_platform_center_support1:
        cw_6.mark()
    if sq == sq_cave_platform_center_support2:
        cw_7.mark()
    if sq == sq_cave_platform_left_anchor:
        cw_8.mark()
    if sq == sq_cave_platform_left_support1:
        cw_9.mark()
    if sq == sq_cave_exit_center_anchor:
        cw_10.mark()
    if sq == sq_cave_exit_support1:
        cw_11.mark()
    if sq == sq_cave_exit_support2:
        cw_12.mark()
    if sq == sq_cave_exit_back_anchor:
        cw_13.mark()
    if sq == sq_cave_exit_back_support1:
        cw_14.mark()
    pass

def squad_gone(sq):
    if sq == sq_cave_entry_left_anchor:
        return cw_0.gone(sq_cave_entry_left_anchor, "sq_cave_entry_left_anchor", false, "")
    if sq == sq_cave_entry_left_support1:
        return cw_1.gone(sq_cave_entry_left_support1, "sq_cave_entry_left_support1", false, "")
    if sq == sq_cave_entry_center_anchor:
        return cw_2.gone(sq_cave_entry_center_anchor, "sq_cave_entry_center_anchor", false, "")
    if sq == sq_cave_entry_center_support1:
        return cw_3.gone(sq_cave_entry_center_support1, "sq_cave_entry_center_support1", false, "")
    if sq == sq_cave_entry_center_support2:
        return cw_4.gone(sq_cave_entry_center_support2, "sq_cave_entry_center_support2", false, "")
    if sq == sq_cave_platform_center_anchor:
        return cw_5.gone(sq_cave_platform_center_anchor, "sq_cave_platform_center_anchor", false, "")
    if sq == sq_cave_platform_center_support1:
        return cw_6.gone(sq_cave_platform_center_support1, "sq_cave_platform_center_support1", false, "")
    if sq == sq_cave_platform_center_support2:
        return cw_7.gone(sq_cave_platform_center_support2, "sq_cave_platform_center_support2", false, "")
    if sq == sq_cave_platform_left_anchor:
        return cw_8.gone(sq_cave_platform_left_anchor, "sq_cave_platform_left_anchor", false, "")
    if sq == sq_cave_platform_left_support1:
        return cw_9.gone(sq_cave_platform_left_support1, "sq_cave_platform_left_support1", false, "")
    if sq == sq_cave_exit_center_anchor:
        return cw_10.gone(sq_cave_exit_center_anchor, "sq_cave_exit_center_anchor", false, "")
    if sq == sq_cave_exit_support1:
        return cw_11.gone(sq_cave_exit_support1, "sq_cave_exit_support1", false, "")
    if sq == sq_cave_exit_support2:
        return cw_12.gone(sq_cave_exit_support2, "sq_cave_exit_support2", false, "")
    if sq == sq_cave_exit_back_anchor:
        return cw_13.gone(sq_cave_exit_back_anchor, "sq_cave_exit_back_anchor", false, "")
    if sq == sq_cave_exit_back_support1:
        return cw_14.gone(sq_cave_exit_back_support1, "sq_cave_exit_back_support1", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_cave_entry_left_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_entry_center_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_platform_center_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_platform_center_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_platform_left_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_platform_left_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_exit_center_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_exit_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_exit_back_anchor:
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
    if sq == sq_cave_entry_left_anchor:
        return cw_0.still_for()
    if sq == sq_cave_entry_left_support1:
        return cw_1.still_for()
    if sq == sq_cave_entry_center_anchor:
        return cw_2.still_for()
    if sq == sq_cave_entry_center_support1:
        return cw_3.still_for()
    if sq == sq_cave_entry_center_support2:
        return cw_4.still_for()
    if sq == sq_cave_platform_center_anchor:
        return cw_5.still_for()
    if sq == sq_cave_platform_center_support1:
        return cw_6.still_for()
    if sq == sq_cave_platform_center_support2:
        return cw_7.still_for()
    if sq == sq_cave_platform_left_anchor:
        return cw_8.still_for()
    if sq == sq_cave_platform_left_support1:
        return cw_9.still_for()
    if sq == sq_cave_exit_center_anchor:
        return cw_10.still_for()
    if sq == sq_cave_exit_support1:
        return cw_11.still_for()
    if sq == sq_cave_exit_support2:
        return cw_12.still_for()
    if sq == sq_cave_exit_back_anchor:
        return cw_13.still_for()
    if sq == sq_cave_exit_back_support1:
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

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_cave_entry_left_anchor, "sq_cave_entry_left_anchor", false, "") or held
        held = cw_1.observe(sq_cave_entry_left_support1, "sq_cave_entry_left_support1", false, "") or held
        held = cw_2.observe(sq_cave_entry_center_anchor, "sq_cave_entry_center_anchor", false, "") or held
        held = cw_3.observe(sq_cave_entry_center_support1, "sq_cave_entry_center_support1", false, "") or held
        held = cw_4.observe(sq_cave_entry_center_support2, "sq_cave_entry_center_support2", false, "") or held
        held = cw_5.observe(sq_cave_platform_center_anchor, "sq_cave_platform_center_anchor", false, "") or held
        held = cw_6.observe(sq_cave_platform_center_support1, "sq_cave_platform_center_support1", false, "") or held
        held = cw_7.observe(sq_cave_platform_center_support2, "sq_cave_platform_center_support2", false, "") or held
        held = cw_8.observe(sq_cave_platform_left_anchor, "sq_cave_platform_left_anchor", false, "") or held
        held = cw_9.observe(sq_cave_platform_left_support1, "sq_cave_platform_left_support1", false, "") or held
        held = cw_10.observe(sq_cave_exit_center_anchor, "sq_cave_exit_center_anchor", false, "") or held
        held = cw_11.observe(sq_cave_exit_support1, "sq_cave_exit_support1", false, "") or held
        held = cw_12.observe(sq_cave_exit_support2, "sq_cave_exit_support2", false, "") or held
        held = cw_13.observe(sq_cave_exit_back_anchor, "sq_cave_exit_back_anchor", false, "") or held
        held = cw_14.observe(sq_cave_exit_back_support1, "sq_cave_exit_back_support1", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_2: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending():
            if idle_after([sq_cave_entry_left_anchor, sq_cave_entry_left_support1, sq_cave_entry_center_anchor, sq_cave_entry_center_support1, sq_cave_entry_center_support2, sq_cave_platform_center_anchor, sq_cave_platform_center_support1, sq_cave_platform_center_support2, sq_cave_platform_left_anchor, sq_cave_platform_left_support1, sq_cave_exit_center_anchor, sq_cave_exit_support1, sq_cave_exit_support2, sq_cave_exit_back_anchor, sq_cave_exit_back_support1], []) > 0:
                cw_0.give_up("sq_cave_entry_left_anchor", sq_cave_entry_left_anchor, true)
                cw_1.give_up("sq_cave_entry_left_support1", sq_cave_entry_left_support1, false)
                cw_2.give_up("sq_cave_entry_center_anchor", sq_cave_entry_center_anchor, true)
                cw_3.give_up("sq_cave_entry_center_support1", sq_cave_entry_center_support1, false)
                cw_4.give_up("sq_cave_entry_center_support2", sq_cave_entry_center_support2, false)
                cw_5.give_up("sq_cave_platform_center_anchor", sq_cave_platform_center_anchor, true)
                cw_6.give_up("sq_cave_platform_center_support1", sq_cave_platform_center_support1, false)
                cw_7.give_up("sq_cave_platform_center_support2", sq_cave_platform_center_support2, true)
                cw_8.give_up("sq_cave_platform_left_anchor", sq_cave_platform_left_anchor, true)
                cw_9.give_up("sq_cave_platform_left_support1", sq_cave_platform_left_support1, true)
                cw_10.give_up("sq_cave_exit_center_anchor", sq_cave_exit_center_anchor, true)
                cw_11.give_up("sq_cave_exit_support1", sq_cave_exit_support1, false)
                cw_12.give_up("sq_cave_exit_support2", sq_cave_exit_support2, true)
                cw_13.give_up("sq_cave_exit_back_anchor", sq_cave_exit_back_anchor, true)
                cw_14.give_up("sq_cave_exit_back_support1", sq_cave_exit_back_support1, false)

# The orders, given as a squad is placed (ours: the task's area is this squad's spawn or room).
def order(sq):
    if sq == sq_cave_entry_left_anchor:
        sq.set_objective(obj_gatehouse_cabal)
        sq.set_task("0x132BA28C")  # ours: the task's area is this squad's spawn or room
    if sq == sq_cave_entry_left_support1:
        sq.set_objective(obj_gatehouse_cabal)
        sq.set_task("0x132BA28C")  # ours: the task's area is this squad's spawn or room
    if sq == sq_cave_entry_center_support1:
        sq.set_objective(obj_gatehouse_cabal)
        sq.set_task("0x54E9596A")  # ours: the task's area is this squad's spawn or room
    if sq == sq_cave_entry_center_support2:
        sq.set_objective(obj_gatehouse_cabal)
        sq.set_task("0x54E95969")  # ours: the task's area is this squad's spawn or room
    if sq == sq_cave_platform_center_anchor:
        sq.set_objective(obj_gatehouse_cabal)
        sq.set_task("0x2C21DC7D")  # ours: the task's area is this squad's spawn or room
    if sq == sq_cave_platform_center_support1:
        sq.set_objective(obj_gatehouse_cabal)
        sq.set_task("0x7FACCBC4")  # ours: the task's area is this squad's spawn or room
    if sq == sq_cave_platform_left_anchor:
        sq.set_objective(obj_gatehouse_cabal)
        sq.set_task("0xD2AE14B7")  # ours: the task's area is this squad's spawn or room
    if sq == sq_cave_exit_center_anchor:
        sq.set_objective(obj_gatehouse_cabal)
        sq.set_task("0xDA660830")  # ours: the task's area is this squad's spawn or room
    if sq == sq_cave_exit_support2:
        sq.set_objective(obj_gatehouse_cabal)
        sq.set_task("0xF21F4CEC")  # ours: the task's area is this squad's spawn or room

def place_group(squads):
    for sq in squads:
        order(sq)
        carry_mark(sq)
        sq.place()

def group_dead(squads):
    ok = true
    for sq in squads:
        if not squad_gone(sq):
            ok = false
    return ok

# Place a group and wait for it to be dead.
def fight(squads):
    place_group(squads)
    sleep_until(group_dead(squads))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def close_door():
    o_mesa_gatehouse_door.create()

def begin_cave():
    sc_cave.wake()

script sc_cave():
    place_group([sq_cave_entry_left_anchor, sq_cave_entry_left_support1])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([sq_cave_entry_center_anchor, sq_cave_entry_center_support2])
    place_group([sq_cave_entry_center_support1])
    sleep_until(group_dead([sq_cave_entry_left_anchor, sq_cave_entry_left_support1]))
    sleep_until(group_dead([sq_cave_entry_center_anchor, sq_cave_entry_center_support1, sq_cave_entry_center_support2]))
    place_group([sq_cave_platform_center_anchor, sq_cave_platform_center_support1, sq_cave_platform_center_support2])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([sq_cave_platform_left_support1])
    sleep_until(group_dead([sq_cave_platform_center_anchor, sq_cave_platform_center_support1, sq_cave_platform_center_support2]))
    place_group([sq_cave_platform_left_anchor])
    place_group([sq_cave_exit_center_anchor, sq_cave_exit_support1, sq_cave_exit_support2])
    sleep_until(group_dead([sq_cave_platform_left_anchor, sq_cave_platform_left_support1]))
    sleep_until(group_dead([sq_cave_exit_center_anchor, sq_cave_exit_support1, sq_cave_exit_support2]))
    fight([sq_cave_exit_back_anchor, sq_cave_exit_back_support1])
    cave_done = true

def cave_cleared():
    return cave_done

def open_door():
    o_mesa_gatehouse_door.delete_object()

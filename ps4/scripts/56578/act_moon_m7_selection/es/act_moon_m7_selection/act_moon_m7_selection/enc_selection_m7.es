# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m7_selection\act_moon_m7_selection\enc_selection_m7.es
#
# The selection chamber: the bundle enc_selection_m7 (slice set 80). Written: the left and right
# twist troopers (sq_twist_left_trooper, sq_twist_right_trooper), the squads one run of the live
# capture serves. Written, ours (the capture serves none of them; the grouping is read from the
# row names): the arena squads (the four wizards with their major wizard actors, the four knights,
# thralls and troopers and the two minion troopers), placed together when the party enters the
# Crota volume, the troopers after the wake. Written: the oversoul prefab's squad
# (sp_specops_oversoul.sq_oversoul), placed as the boss phase starts (one run of the live capture
# shows it populated from the slice load) and waited on once the arena squads are dead (ours). His
# temperaments and wake follow one run of the live capture; whether he can be hurt while bound is
# open. Not written: the rest of the bundle (the twist knights and troopers, the hall's knights
# and troopers, the cave, the deck and its ogre, the boss objective obj_selection_m7_boss, the
# Crota thrall spawns, the flame sequences, the enforcers, the oversoul's crystal, darkness and
# cast objects, the triggers and monitors): one run of the live capture does not serve them and
# what places them is not in the rows.

@activity_bundle("enc_selection_m7")
bool arena_done = false
squad sq_twist_left_trooper
squad sq_twist_right_trooper
squad sq_arena_a_wizard_a
squad sq_arena_a_wizard_b
squad sq_arena_a_wizard_c
squad sq_arena_a_wizard_d
squad sq_arena_a_knight_a
squad sq_arena_a_knight_b
squad sq_arena_a_knight_c
squad sq_arena_a_knight_d
squad sq_arena_a_thrall_a
squad sq_arena_a_thrall_b
squad sq_arena_a_thrall_c
squad sq_arena_a_thrall_d
squad sq_arena_minion_trooper_a
squad sq_arena_minion_trooper_b
squad sq_arena_a_trooper_a
squad sq_arena_a_trooper_b
squad sq_arena_a_trooper_c
squad sq_arena_a_trooper_d
act_moon_m7_selection_oversoul sp_specops_oversoul
encounter_handle bundle_995fbd7f
act_moon_m7_selection_squadwait cw_0
act_moon_m7_selection_squadwait cw_1
act_moon_m7_selection_squadwait cw_2
act_moon_m7_selection_squadwait cw_3
act_moon_m7_selection_squadwait cw_4
act_moon_m7_selection_squadwait cw_5
act_moon_m7_selection_squadwait cw_6
act_moon_m7_selection_squadwait cw_7
act_moon_m7_selection_squadwait cw_8
act_moon_m7_selection_squadwait cw_9
act_moon_m7_selection_squadwait cw_10
act_moon_m7_selection_squadwait cw_11
act_moon_m7_selection_squadwait cw_12
act_moon_m7_selection_squadwait cw_13
act_moon_m7_selection_squadwait cw_14
act_moon_m7_selection_squadwait cw_15
act_moon_m7_selection_squadwait cw_16
act_moon_m7_selection_squadwait cw_17

def arm_squad(sq):
    pass

# The wait on a squad (ours, see act_moon_m7_selection_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_arena_a_wizard_a:
        cw_0.mark()
    if sq == sq_arena_a_wizard_b:
        cw_1.mark()
    if sq == sq_arena_a_wizard_c:
        cw_2.mark()
    if sq == sq_arena_a_wizard_d:
        cw_3.mark()
    if sq == sq_arena_a_knight_a:
        cw_4.mark()
    if sq == sq_arena_a_knight_b:
        cw_5.mark()
    if sq == sq_arena_a_knight_c:
        cw_6.mark()
    if sq == sq_arena_a_knight_d:
        cw_7.mark()
    if sq == sq_arena_a_thrall_a:
        cw_8.mark()
    if sq == sq_arena_a_thrall_b:
        cw_9.mark()
    if sq == sq_arena_a_thrall_c:
        cw_10.mark()
    if sq == sq_arena_a_thrall_d:
        cw_11.mark()
    if sq == sq_arena_a_trooper_a:
        cw_12.mark()
    if sq == sq_arena_a_trooper_b:
        cw_13.mark()
    if sq == sq_arena_a_trooper_c:
        cw_14.mark()
    if sq == sq_arena_a_trooper_d:
        cw_15.mark()
    if sq == sq_arena_minion_trooper_a:
        cw_16.mark()
    if sq == sq_arena_minion_trooper_b:
        cw_17.mark()
    pass

def squad_gone(sq):
    if sq == sq_arena_a_wizard_a:
        return cw_0.gone(sq_arena_a_wizard_a, "sq_arena_a_wizard_a", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_wizard_b:
        return cw_1.gone(sq_arena_a_wizard_b, "sq_arena_a_wizard_b", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_wizard_c:
        return cw_2.gone(sq_arena_a_wizard_c, "sq_arena_a_wizard_c", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_wizard_d:
        return cw_3.gone(sq_arena_a_wizard_d, "sq_arena_a_wizard_d", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_knight_a:
        return cw_4.gone(sq_arena_a_knight_a, "sq_arena_a_knight_a", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_knight_b:
        return cw_5.gone(sq_arena_a_knight_b, "sq_arena_a_knight_b", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_knight_c:
        return cw_6.gone(sq_arena_a_knight_c, "sq_arena_a_knight_c", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_knight_d:
        return cw_7.gone(sq_arena_a_knight_d, "sq_arena_a_knight_d", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_thrall_a:
        return cw_8.gone(sq_arena_a_thrall_a, "sq_arena_a_thrall_a", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_thrall_b:
        return cw_9.gone(sq_arena_a_thrall_b, "sq_arena_a_thrall_b", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_thrall_c:
        return cw_10.gone(sq_arena_a_thrall_c, "sq_arena_a_thrall_c", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_thrall_d:
        return cw_11.gone(sq_arena_a_thrall_d, "sq_arena_a_thrall_d", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_trooper_a:
        return cw_12.gone(sq_arena_a_trooper_a, "sq_arena_a_trooper_a", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_trooper_b:
        return cw_13.gone(sq_arena_a_trooper_b, "sq_arena_a_trooper_b", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_trooper_c:
        return cw_14.gone(sq_arena_a_trooper_c, "sq_arena_a_trooper_c", true, "in the last fight of this world, before its end")
    if sq == sq_arena_a_trooper_d:
        return cw_15.gone(sq_arena_a_trooper_d, "sq_arena_a_trooper_d", true, "in the last fight of this world, before its end")
    if sq == sq_arena_minion_trooper_a:
        return cw_16.gone(sq_arena_minion_trooper_a, "sq_arena_minion_trooper_a", true, "in the last fight of this world, before its end")
    if sq == sq_arena_minion_trooper_b:
        return cw_17.gone(sq_arena_minion_trooper_b, "sq_arena_minion_trooper_b", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_arena_a_wizard_a, "sq_arena_a_wizard_a", true, "in the last fight of this world, before its end") or held
        held = cw_1.observe(sq_arena_a_wizard_b, "sq_arena_a_wizard_b", true, "in the last fight of this world, before its end") or held
        held = cw_2.observe(sq_arena_a_wizard_c, "sq_arena_a_wizard_c", true, "in the last fight of this world, before its end") or held
        held = cw_3.observe(sq_arena_a_wizard_d, "sq_arena_a_wizard_d", true, "in the last fight of this world, before its end") or held
        held = cw_4.observe(sq_arena_a_knight_a, "sq_arena_a_knight_a", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(sq_arena_a_knight_b, "sq_arena_a_knight_b", true, "in the last fight of this world, before its end") or held
        held = cw_6.observe(sq_arena_a_knight_c, "sq_arena_a_knight_c", true, "in the last fight of this world, before its end") or held
        held = cw_7.observe(sq_arena_a_knight_d, "sq_arena_a_knight_d", true, "in the last fight of this world, before its end") or held
        held = cw_8.observe(sq_arena_a_thrall_a, "sq_arena_a_thrall_a", true, "in the last fight of this world, before its end") or held
        held = cw_9.observe(sq_arena_a_thrall_b, "sq_arena_a_thrall_b", true, "in the last fight of this world, before its end") or held
        held = cw_10.observe(sq_arena_a_thrall_c, "sq_arena_a_thrall_c", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(sq_arena_a_thrall_d, "sq_arena_a_thrall_d", true, "in the last fight of this world, before its end") or held
        held = cw_12.observe(sq_arena_a_trooper_a, "sq_arena_a_trooper_a", true, "in the last fight of this world, before its end") or held
        held = cw_13.observe(sq_arena_a_trooper_b, "sq_arena_a_trooper_b", true, "in the last fight of this world, before its end") or held
        held = cw_14.observe(sq_arena_a_trooper_c, "sq_arena_a_trooper_c", true, "in the last fight of this world, before its end") or held
        held = cw_15.observe(sq_arena_a_trooper_d, "sq_arena_a_trooper_d", true, "in the last fight of this world, before its end") or held
        held = cw_16.observe(sq_arena_minion_trooper_a, "sq_arena_minion_trooper_a", true, "in the last fight of this world, before its end") or held
        held = cw_17.observe(sq_arena_minion_trooper_b, "sq_arena_minion_trooper_b", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_moon_m7_selection: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending():
            if idle_after([sq_arena_a_wizard_a, sq_arena_a_wizard_b, sq_arena_a_wizard_c, sq_arena_a_wizard_d, sq_arena_a_knight_a, sq_arena_a_knight_b, sq_arena_a_knight_c, sq_arena_a_knight_d, sq_arena_a_thrall_a, sq_arena_a_thrall_b, sq_arena_a_thrall_c, sq_arena_a_thrall_d, sq_arena_a_trooper_a, sq_arena_a_trooper_b, sq_arena_a_trooper_c, sq_arena_a_trooper_d, sq_arena_minion_trooper_a, sq_arena_minion_trooper_b], []) > 0:
                cw_0.give_up("sq_arena_a_wizard_a", sq_arena_a_wizard_a, true)
                cw_1.give_up("sq_arena_a_wizard_b", sq_arena_a_wizard_b, true)
                cw_2.give_up("sq_arena_a_wizard_c", sq_arena_a_wizard_c, true)
                cw_3.give_up("sq_arena_a_wizard_d", sq_arena_a_wizard_d, true)
                cw_4.give_up("sq_arena_a_knight_a", sq_arena_a_knight_a, true)
                cw_5.give_up("sq_arena_a_knight_b", sq_arena_a_knight_b, true)
                cw_6.give_up("sq_arena_a_knight_c", sq_arena_a_knight_c, true)
                cw_7.give_up("sq_arena_a_knight_d", sq_arena_a_knight_d, true)
                cw_8.give_up("sq_arena_a_thrall_a", sq_arena_a_thrall_a, true)
                cw_9.give_up("sq_arena_a_thrall_b", sq_arena_a_thrall_b, true)
                cw_10.give_up("sq_arena_a_thrall_c", sq_arena_a_thrall_c, true)
                cw_11.give_up("sq_arena_a_thrall_d", sq_arena_a_thrall_d, true)
                cw_12.give_up("sq_arena_a_trooper_a", sq_arena_a_trooper_a, true)
                cw_13.give_up("sq_arena_a_trooper_b", sq_arena_a_trooper_b, true)
                cw_14.give_up("sq_arena_a_trooper_c", sq_arena_a_trooper_c, true)
                cw_15.give_up("sq_arena_a_trooper_d", sq_arena_a_trooper_d, true)
                cw_16.give_up("sq_arena_minion_trooper_a", sq_arena_minion_trooper_a, true)
                cw_17.give_up("sq_arena_minion_trooper_b", sq_arena_minion_trooper_b, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_arena_a_wizard_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_wizard_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_wizard_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_wizard_d:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_knight_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_knight_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_knight_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_knight_d:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_thrall_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_thrall_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_thrall_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_thrall_d:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_trooper_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_trooper_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_trooper_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_a_trooper_d:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_minion_trooper_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_minion_trooper_b:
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
    if sq == sq_arena_a_wizard_a:
        return cw_0.still_for()
    if sq == sq_arena_a_wizard_b:
        return cw_1.still_for()
    if sq == sq_arena_a_wizard_c:
        return cw_2.still_for()
    if sq == sq_arena_a_wizard_d:
        return cw_3.still_for()
    if sq == sq_arena_a_knight_a:
        return cw_4.still_for()
    if sq == sq_arena_a_knight_b:
        return cw_5.still_for()
    if sq == sq_arena_a_knight_c:
        return cw_6.still_for()
    if sq == sq_arena_a_knight_d:
        return cw_7.still_for()
    if sq == sq_arena_a_thrall_a:
        return cw_8.still_for()
    if sq == sq_arena_a_thrall_b:
        return cw_9.still_for()
    if sq == sq_arena_a_thrall_c:
        return cw_10.still_for()
    if sq == sq_arena_a_thrall_d:
        return cw_11.still_for()
    if sq == sq_arena_a_trooper_a:
        return cw_12.still_for()
    if sq == sq_arena_a_trooper_b:
        return cw_13.still_for()
    if sq == sq_arena_a_trooper_c:
        return cw_14.still_for()
    if sq == sq_arena_a_trooper_d:
        return cw_15.still_for()
    if sq == sq_arena_minion_trooper_a:
        return cw_16.still_for()
    if sq == sq_arena_minion_trooper_b:
        return cw_17.still_for()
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

def place_twist():
    place_squads([sq_twist_left_trooper, sq_twist_right_trooper], [])

def place_soul():
    sp_specops_oversoul.place_oversoul()

def begin_arena():
    sc_arena.wake()

# The arena squads and the oversoul (placed earlier, by place_soul()) are the fight (ours). The wake is 3.7 s after the last Waker in one run of the live
# capture: the shared wait already holds a count at 0 for 3 s before it says dead, so nothing is added. The later times are that run's, but for the berserk's.
script sc_arena():
    place_squads([sq_arena_a_wizard_a, sq_arena_a_wizard_b, sq_arena_a_wizard_c, sq_arena_a_wizard_d, sq_arena_a_knight_a, sq_arena_a_knight_b, sq_arena_a_knight_c, sq_arena_a_knight_d, sq_arena_a_thrall_a, sq_arena_a_thrall_b, sq_arena_a_thrall_c, sq_arena_a_thrall_d, sq_arena_minion_trooper_a, sq_arena_minion_trooper_b], [])
    sleep_until(squads_dead([sq_arena_a_wizard_a, sq_arena_a_wizard_b, sq_arena_a_wizard_c, sq_arena_a_wizard_d], []))
    sp_specops_oversoul.wake()
    sleep(3)
    bundle_995fbd7f.wake_cues()
    sleep(5)
    place_squads([sq_arena_a_trooper_a, sq_arena_a_trooper_b, sq_arena_a_trooper_c, sq_arena_a_trooper_d], [])
    sleep_until_timeout(sp_specops_oversoul.oversoul_dead(), 42)  # ours: 50 s after the wake; the trigger is not known
    if not sp_specops_oversoul.oversoul_dead():
        sp_specops_oversoul.go_berserk()
    sleep_until(sp_specops_oversoul.oversoul_dead())
    sleep(3)  # as with every other squad: a count of 0 must last, a client can report one while a body changes hands
    sleep_until(sp_specops_oversoul.oversoul_dead())
    sleep_until(squads_dead([sq_arena_a_wizard_a, sq_arena_a_wizard_b, sq_arena_a_wizard_c, sq_arena_a_wizard_d, sq_arena_a_knight_a, sq_arena_a_knight_b, sq_arena_a_knight_c, sq_arena_a_knight_d, sq_arena_a_thrall_a, sq_arena_a_thrall_b, sq_arena_a_thrall_c, sq_arena_a_thrall_d, sq_arena_a_trooper_a, sq_arena_a_trooper_b, sq_arena_a_trooper_c, sq_arena_a_trooper_d, sq_arena_minion_trooper_a, sq_arena_minion_trooper_b], []))
    bundle_995fbd7f.stop_music()
    arena_done = true

def arena_cleared():
    return arena_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_twist_left_trooper.area_entered()

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_lobster\strike_lobster\enc_engineering_lobster.es
#
# Engineering: the encounter of engineering_phase, in the bundle enc_engineering_lobster (slice
# set 56). The second floor's five Fallen squads, the first floor's eight (with three second
# parts) and the eight objective squads. Every squad also has a _taken copy (the plain set is
# placed, ours). Authored from the row names; the order, and which squad belongs to which
# objective, are ours. Not written: the Taken polyps and Blight prefabs, the turret prefab, the
# mines, the ammo drops, the candy objects, the bubble monitor, the kill volumes and the AI
# objectives (obj_engineering_strike and its _phase and _taken variants).

@activity_bundle("enc_engineering_lobster")
bool floors_done = false
bool objective_done = false
squad sq_floor1_fallen01
squad sq_floor1_fallen02
squad sq_floor1_fallen03
squad sq_floor1_fallen04
squad sq_floor1_fallen04a
squad sq_floor1_fallen05
squad sq_floor1_fallen06
squad sq_floor1_fallen06a
squad sq_floor1_fallen07
squad sq_floor1_fallen08
squad sq_floor1_fallen08a
squad sq_floor2_fallen01
squad sq_floor2_fallen02
squad sq_floor2_fallen03
squad sq_floor2_fallen04
squad sq_floor2_fallen05
squad sq_objective01
squad sq_objective02
squad sq_objective03
squad sq_objective04
squad sq_objective05
squad sq_objective06
squad sq_objective07
squad sq_objective08
strike_lobster_squadwait cw_0
strike_lobster_squadwait cw_1
strike_lobster_squadwait cw_2
strike_lobster_squadwait cw_3
strike_lobster_squadwait cw_4
strike_lobster_squadwait cw_5
strike_lobster_squadwait cw_6
strike_lobster_squadwait cw_7
strike_lobster_squadwait cw_8
strike_lobster_squadwait cw_9
strike_lobster_squadwait cw_10
strike_lobster_squadwait cw_11
strike_lobster_squadwait cw_12
strike_lobster_squadwait cw_13
strike_lobster_squadwait cw_14
strike_lobster_squadwait cw_15
strike_lobster_squadwait cw_16
strike_lobster_squadwait cw_17
strike_lobster_squadwait cw_18
strike_lobster_squadwait cw_19
strike_lobster_squadwait cw_20
strike_lobster_squadwait cw_21
strike_lobster_squadwait cw_22
strike_lobster_squadwait cw_23

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_lobster_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_floor1_fallen01:
        cw_0.mark()
    if sq == sq_floor1_fallen02:
        cw_1.mark()
    if sq == sq_floor1_fallen03:
        cw_2.mark()
    if sq == sq_floor1_fallen04:
        cw_3.mark()
    if sq == sq_floor1_fallen04a:
        cw_4.mark()
    if sq == sq_floor1_fallen05:
        cw_5.mark()
    if sq == sq_floor1_fallen06:
        cw_6.mark()
    if sq == sq_floor1_fallen06a:
        cw_7.mark()
    if sq == sq_floor1_fallen07:
        cw_8.mark()
    if sq == sq_floor1_fallen08:
        cw_9.mark()
    if sq == sq_floor1_fallen08a:
        cw_10.mark()
    if sq == sq_floor2_fallen01:
        cw_11.mark()
    if sq == sq_floor2_fallen02:
        cw_12.mark()
    if sq == sq_floor2_fallen03:
        cw_13.mark()
    if sq == sq_floor2_fallen04:
        cw_14.mark()
    if sq == sq_floor2_fallen05:
        cw_15.mark()
    if sq == sq_objective01:
        cw_16.mark()
    if sq == sq_objective02:
        cw_17.mark()
    if sq == sq_objective03:
        cw_18.mark()
    if sq == sq_objective04:
        cw_19.mark()
    if sq == sq_objective05:
        cw_20.mark()
    if sq == sq_objective06:
        cw_21.mark()
    if sq == sq_objective07:
        cw_22.mark()
    if sq == sq_objective08:
        cw_23.mark()
    pass

def squad_gone(sq):
    if sq == sq_floor1_fallen01:
        return cw_0.gone(sq_floor1_fallen01, "sq_floor1_fallen01", false, "")
    if sq == sq_floor1_fallen02:
        return cw_1.gone(sq_floor1_fallen02, "sq_floor1_fallen02", false, "")
    if sq == sq_floor1_fallen03:
        return cw_2.gone(sq_floor1_fallen03, "sq_floor1_fallen03", false, "")
    if sq == sq_floor1_fallen04:
        return cw_3.gone(sq_floor1_fallen04, "sq_floor1_fallen04", false, "")
    if sq == sq_floor1_fallen04a:
        return cw_4.gone(sq_floor1_fallen04a, "sq_floor1_fallen04a", false, "")
    if sq == sq_floor1_fallen05:
        return cw_5.gone(sq_floor1_fallen05, "sq_floor1_fallen05", false, "")
    if sq == sq_floor1_fallen06:
        return cw_6.gone(sq_floor1_fallen06, "sq_floor1_fallen06", false, "")
    if sq == sq_floor1_fallen06a:
        return cw_7.gone(sq_floor1_fallen06a, "sq_floor1_fallen06a", false, "")
    if sq == sq_floor1_fallen07:
        return cw_8.gone(sq_floor1_fallen07, "sq_floor1_fallen07", false, "")
    if sq == sq_floor1_fallen08:
        return cw_9.gone(sq_floor1_fallen08, "sq_floor1_fallen08", false, "")
    if sq == sq_floor1_fallen08a:
        return cw_10.gone(sq_floor1_fallen08a, "sq_floor1_fallen08a", false, "")
    if sq == sq_floor2_fallen01:
        return cw_11.gone(sq_floor2_fallen01, "sq_floor2_fallen01", false, "")
    if sq == sq_floor2_fallen02:
        return cw_12.gone(sq_floor2_fallen02, "sq_floor2_fallen02", false, "")
    if sq == sq_floor2_fallen03:
        return cw_13.gone(sq_floor2_fallen03, "sq_floor2_fallen03", false, "")
    if sq == sq_floor2_fallen04:
        return cw_14.gone(sq_floor2_fallen04, "sq_floor2_fallen04", false, "")
    if sq == sq_floor2_fallen05:
        return cw_15.gone(sq_floor2_fallen05, "sq_floor2_fallen05", false, "")
    if sq == sq_objective01:
        return cw_16.gone(sq_objective01, "sq_objective01", false, "")
    if sq == sq_objective02:
        return cw_17.gone(sq_objective02, "sq_objective02", false, "")
    if sq == sq_objective03:
        return cw_18.gone(sq_objective03, "sq_objective03", false, "")
    if sq == sq_objective04:
        return cw_19.gone(sq_objective04, "sq_objective04", false, "")
    if sq == sq_objective05:
        return cw_20.gone(sq_objective05, "sq_objective05", false, "")
    if sq == sq_objective06:
        return cw_21.gone(sq_objective06, "sq_objective06", false, "")
    if sq == sq_objective07:
        return cw_22.gone(sq_objective07, "sq_objective07", false, "")
    if sq == sq_objective08:
        return cw_23.gone(sq_objective08, "sq_objective08", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_floor1_fallen01, "sq_floor1_fallen01", false, "") or held
        held = cw_1.observe(sq_floor1_fallen02, "sq_floor1_fallen02", false, "") or held
        held = cw_2.observe(sq_floor1_fallen03, "sq_floor1_fallen03", false, "") or held
        held = cw_3.observe(sq_floor1_fallen04, "sq_floor1_fallen04", false, "") or held
        held = cw_4.observe(sq_floor1_fallen04a, "sq_floor1_fallen04a", false, "") or held
        held = cw_5.observe(sq_floor1_fallen05, "sq_floor1_fallen05", false, "") or held
        held = cw_6.observe(sq_floor1_fallen06, "sq_floor1_fallen06", false, "") or held
        held = cw_7.observe(sq_floor1_fallen06a, "sq_floor1_fallen06a", false, "") or held
        held = cw_8.observe(sq_floor1_fallen07, "sq_floor1_fallen07", false, "") or held
        held = cw_9.observe(sq_floor1_fallen08, "sq_floor1_fallen08", false, "") or held
        held = cw_10.observe(sq_floor1_fallen08a, "sq_floor1_fallen08a", false, "") or held
        held = cw_11.observe(sq_floor2_fallen01, "sq_floor2_fallen01", false, "") or held
        held = cw_12.observe(sq_floor2_fallen02, "sq_floor2_fallen02", false, "") or held
        held = cw_13.observe(sq_floor2_fallen03, "sq_floor2_fallen03", false, "") or held
        held = cw_14.observe(sq_floor2_fallen04, "sq_floor2_fallen04", false, "") or held
        held = cw_15.observe(sq_floor2_fallen05, "sq_floor2_fallen05", false, "") or held
        held = cw_16.observe(sq_objective01, "sq_objective01", false, "") or held
        held = cw_17.observe(sq_objective02, "sq_objective02", false, "") or held
        held = cw_18.observe(sq_objective03, "sq_objective03", false, "") or held
        held = cw_19.observe(sq_objective04, "sq_objective04", false, "") or held
        held = cw_20.observe(sq_objective05, "sq_objective05", false, "") or held
        held = cw_21.observe(sq_objective06, "sq_objective06", false, "") or held
        held = cw_22.observe(sq_objective07, "sq_objective07", false, "") or held
        held = cw_23.observe(sq_objective08, "sq_objective08", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_lobster: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending():
            if idle_after([sq_floor1_fallen01, sq_floor1_fallen02, sq_floor1_fallen03, sq_floor1_fallen04, sq_floor1_fallen04a, sq_floor1_fallen05, sq_floor1_fallen06, sq_floor1_fallen06a, sq_floor1_fallen07, sq_floor1_fallen08, sq_floor1_fallen08a, sq_floor2_fallen01, sq_floor2_fallen02, sq_floor2_fallen03, sq_floor2_fallen04, sq_floor2_fallen05, sq_objective01, sq_objective02, sq_objective03, sq_objective04, sq_objective05, sq_objective06, sq_objective07, sq_objective08], []) > 0:
                cw_0.give_up("sq_floor1_fallen01", sq_floor1_fallen01, false)
                cw_1.give_up("sq_floor1_fallen02", sq_floor1_fallen02, false)
                cw_2.give_up("sq_floor1_fallen03", sq_floor1_fallen03, false)
                cw_3.give_up("sq_floor1_fallen04", sq_floor1_fallen04, false)
                cw_4.give_up("sq_floor1_fallen04a", sq_floor1_fallen04a, false)
                cw_5.give_up("sq_floor1_fallen05", sq_floor1_fallen05, false)
                cw_6.give_up("sq_floor1_fallen06", sq_floor1_fallen06, false)
                cw_7.give_up("sq_floor1_fallen06a", sq_floor1_fallen06a, false)
                cw_8.give_up("sq_floor1_fallen07", sq_floor1_fallen07, false)
                cw_9.give_up("sq_floor1_fallen08", sq_floor1_fallen08, false)
                cw_10.give_up("sq_floor1_fallen08a", sq_floor1_fallen08a, false)
                cw_11.give_up("sq_floor2_fallen01", sq_floor2_fallen01, true)
                cw_12.give_up("sq_floor2_fallen02", sq_floor2_fallen02, true)
                cw_13.give_up("sq_floor2_fallen03", sq_floor2_fallen03, true)
                cw_14.give_up("sq_floor2_fallen04", sq_floor2_fallen04, true)
                cw_15.give_up("sq_floor2_fallen05", sq_floor2_fallen05, true)
                cw_16.give_up("sq_objective01", sq_objective01, true)
                cw_17.give_up("sq_objective02", sq_objective02, true)
                cw_18.give_up("sq_objective03", sq_objective03, true)
                cw_19.give_up("sq_objective04", sq_objective04, true)
                cw_20.give_up("sq_objective05", sq_objective05, true)
                cw_21.give_up("sq_objective06", sq_objective06, true)
                cw_22.give_up("sq_objective07", sq_objective07, true)
                cw_23.give_up("sq_objective08", sq_objective08, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_floor2_fallen01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_floor2_fallen02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_floor2_fallen03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_floor2_fallen04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_floor2_fallen05:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective05:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective06:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective07:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective08:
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
    if sq == sq_floor1_fallen01:
        return cw_0.still_for()
    if sq == sq_floor1_fallen02:
        return cw_1.still_for()
    if sq == sq_floor1_fallen03:
        return cw_2.still_for()
    if sq == sq_floor1_fallen04:
        return cw_3.still_for()
    if sq == sq_floor1_fallen04a:
        return cw_4.still_for()
    if sq == sq_floor1_fallen05:
        return cw_5.still_for()
    if sq == sq_floor1_fallen06:
        return cw_6.still_for()
    if sq == sq_floor1_fallen06a:
        return cw_7.still_for()
    if sq == sq_floor1_fallen07:
        return cw_8.still_for()
    if sq == sq_floor1_fallen08:
        return cw_9.still_for()
    if sq == sq_floor1_fallen08a:
        return cw_10.still_for()
    if sq == sq_floor2_fallen01:
        return cw_11.still_for()
    if sq == sq_floor2_fallen02:
        return cw_12.still_for()
    if sq == sq_floor2_fallen03:
        return cw_13.still_for()
    if sq == sq_floor2_fallen04:
        return cw_14.still_for()
    if sq == sq_floor2_fallen05:
        return cw_15.still_for()
    if sq == sq_objective01:
        return cw_16.still_for()
    if sq == sq_objective02:
        return cw_17.still_for()
    if sq == sq_objective03:
        return cw_18.still_for()
    if sq == sq_objective04:
        return cw_19.still_for()
    if sq == sq_objective05:
        return cw_20.still_for()
    if sq == sq_objective06:
        return cw_21.still_for()
    if sq == sq_objective07:
        return cw_22.still_for()
    if sq == sq_objective08:
        return cw_23.still_for()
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

def begin_floors():
    sc_floors.wake()

script sc_floors():
    fight([sq_floor1_fallen01, sq_floor1_fallen02, sq_floor1_fallen03, sq_floor1_fallen04, sq_floor1_fallen04a, sq_floor1_fallen05, sq_floor1_fallen06, sq_floor1_fallen06a, sq_floor1_fallen07, sq_floor1_fallen08, sq_floor1_fallen08a], [])
    fight([sq_floor2_fallen01, sq_floor2_fallen02, sq_floor2_fallen03, sq_floor2_fallen04, sq_floor2_fallen05], [])
    floors_done = true

def floors_cleared():
    return floors_done

def begin_objective():
    sc_objective.wake()

script sc_objective():
    fight([sq_objective01, sq_objective02, sq_objective03, sq_objective04, sq_objective05, sq_objective06, sq_objective07, sq_objective08], [])
    objective_done = true

def objective_cleared():
    return objective_done

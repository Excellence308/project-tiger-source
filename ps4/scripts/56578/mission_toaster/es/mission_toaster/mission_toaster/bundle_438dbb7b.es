# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_toaster\mission_toaster\bundle_438dbb7b.es
#
# The hold: the bundle 0x438dbb7b (slice set 96; no name found for it). Written: the squads one
# run of the live capture shows change after the party enters slice 96, in four steps in that
# order (the first guard and the first Hive minions and anchor; the second guard; the two officers
# and the third guard; the other Hive minions and anchor). Not written: the third anchor, the
# assassinate objective, the monitors of the bundle, the hold trigger, the assassinate kickoff,
# shortcut and shift triggers: one run of the live capture does not show them change and what
# places them is not in the rows.

@activity_bundle(0x438dbb7b)
bool hold_done = false
squad guard01_squad
squad minion_hive01_squad
squad minion_hive02_squad
squad minion_hive03_squad
squad anchor_hive01_squad
objective assassinate_objective
squad guard02_squad
squad officer01_squad
squad officer02_squad
squad guard03_squad
squad minion_hive04_squad
squad minion_hive05_squad
squad minion_hive06_squad
squad anchor_hive02_squad
mission_toaster_squadwait cw_0
mission_toaster_squadwait cw_1
mission_toaster_squadwait cw_2
mission_toaster_squadwait cw_3
mission_toaster_squadwait cw_4
mission_toaster_squadwait cw_5
mission_toaster_squadwait cw_6
mission_toaster_squadwait cw_7
mission_toaster_squadwait cw_8
mission_toaster_squadwait cw_9
mission_toaster_squadwait cw_10
mission_toaster_squadwait cw_11
mission_toaster_squadwait cw_12

def arm_squad(sq):
    sq.set_objective(assassinate_objective)

# The wait on a squad (ours, see mission_toaster_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == guard01_squad:
        cw_0.mark()
    if sq == minion_hive01_squad:
        cw_1.mark()
    if sq == minion_hive02_squad:
        cw_2.mark()
    if sq == minion_hive03_squad:
        cw_3.mark()
    if sq == anchor_hive01_squad:
        cw_4.mark()
    if sq == guard02_squad:
        cw_5.mark()
    if sq == officer01_squad:
        cw_6.mark()
    if sq == officer02_squad:
        cw_7.mark()
    if sq == guard03_squad:
        cw_8.mark()
    if sq == minion_hive04_squad:
        cw_9.mark()
    if sq == minion_hive05_squad:
        cw_10.mark()
    if sq == minion_hive06_squad:
        cw_11.mark()
    if sq == anchor_hive02_squad:
        cw_12.mark()
    pass

def squad_gone(sq):
    if sq == guard01_squad:
        return cw_0.gone(guard01_squad, "guard01_squad", false, "")
    if sq == minion_hive01_squad:
        return cw_1.gone(minion_hive01_squad, "minion_hive01_squad", false, "")
    if sq == minion_hive02_squad:
        return cw_2.gone(minion_hive02_squad, "minion_hive02_squad", false, "")
    if sq == minion_hive03_squad:
        return cw_3.gone(minion_hive03_squad, "minion_hive03_squad", false, "")
    if sq == anchor_hive01_squad:
        return cw_4.gone(anchor_hive01_squad, "anchor_hive01_squad", false, "")
    if sq == guard02_squad:
        return cw_5.gone(guard02_squad, "guard02_squad", false, "")
    if sq == officer01_squad:
        return cw_6.gone(officer01_squad, "officer01_squad", false, "")
    if sq == officer02_squad:
        return cw_7.gone(officer02_squad, "officer02_squad", false, "")
    if sq == guard03_squad:
        return cw_8.gone(guard03_squad, "guard03_squad", false, "")
    if sq == minion_hive04_squad:
        return cw_9.gone(minion_hive04_squad, "minion_hive04_squad", false, "")
    if sq == minion_hive05_squad:
        return cw_10.gone(minion_hive05_squad, "minion_hive05_squad", false, "")
    if sq == minion_hive06_squad:
        return cw_11.gone(minion_hive06_squad, "minion_hive06_squad", false, "")
    if sq == anchor_hive02_squad:
        return cw_12.gone(anchor_hive02_squad, "anchor_hive02_squad", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(guard01_squad, "guard01_squad", false, "") or held
        held = cw_1.observe(minion_hive01_squad, "minion_hive01_squad", false, "") or held
        held = cw_2.observe(minion_hive02_squad, "minion_hive02_squad", false, "") or held
        held = cw_3.observe(minion_hive03_squad, "minion_hive03_squad", false, "") or held
        held = cw_4.observe(anchor_hive01_squad, "anchor_hive01_squad", false, "") or held
        held = cw_5.observe(guard02_squad, "guard02_squad", false, "") or held
        held = cw_6.observe(officer01_squad, "officer01_squad", false, "") or held
        held = cw_7.observe(officer02_squad, "officer02_squad", false, "") or held
        held = cw_8.observe(guard03_squad, "guard03_squad", false, "") or held
        held = cw_9.observe(minion_hive04_squad, "minion_hive04_squad", false, "") or held
        held = cw_10.observe(minion_hive05_squad, "minion_hive05_squad", false, "") or held
        held = cw_11.observe(minion_hive06_squad, "minion_hive06_squad", false, "") or held
        held = cw_12.observe(anchor_hive02_squad, "anchor_hive02_squad", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_toaster: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending():
            if idle_after([guard01_squad, minion_hive01_squad, minion_hive02_squad, minion_hive03_squad, anchor_hive01_squad, guard02_squad, officer01_squad, officer02_squad, guard03_squad, minion_hive04_squad, minion_hive05_squad, minion_hive06_squad, anchor_hive02_squad], []) > 0:
                cw_0.give_up("guard01_squad", guard01_squad, true)
                cw_1.give_up("minion_hive01_squad", minion_hive01_squad, true)
                cw_2.give_up("minion_hive02_squad", minion_hive02_squad, true)
                cw_3.give_up("minion_hive03_squad", minion_hive03_squad, true)
                cw_4.give_up("anchor_hive01_squad", anchor_hive01_squad, true)
                cw_5.give_up("guard02_squad", guard02_squad, false)
                cw_6.give_up("officer01_squad", officer01_squad, true)
                cw_7.give_up("officer02_squad", officer02_squad, true)
                cw_8.give_up("guard03_squad", guard03_squad, false)
                cw_9.give_up("minion_hive04_squad", minion_hive04_squad, true)
                cw_10.give_up("minion_hive05_squad", minion_hive05_squad, true)
                cw_11.give_up("minion_hive06_squad", minion_hive06_squad, true)
                cw_12.give_up("anchor_hive02_squad", anchor_hive02_squad, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == guard01_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minion_hive01_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minion_hive02_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minion_hive03_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == anchor_hive01_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == officer01_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == officer02_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minion_hive04_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minion_hive05_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minion_hive06_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == anchor_hive02_squad:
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
    if sq == guard01_squad:
        return cw_0.still_for()
    if sq == minion_hive01_squad:
        return cw_1.still_for()
    if sq == minion_hive02_squad:
        return cw_2.still_for()
    if sq == minion_hive03_squad:
        return cw_3.still_for()
    if sq == anchor_hive01_squad:
        return cw_4.still_for()
    if sq == guard02_squad:
        return cw_5.still_for()
    if sq == officer01_squad:
        return cw_6.still_for()
    if sq == officer02_squad:
        return cw_7.still_for()
    if sq == guard03_squad:
        return cw_8.still_for()
    if sq == minion_hive04_squad:
        return cw_9.still_for()
    if sq == minion_hive05_squad:
        return cw_10.still_for()
    if sq == minion_hive06_squad:
        return cw_11.still_for()
    if sq == anchor_hive02_squad:
        return cw_12.still_for()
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

def begin_hold():
    sc_hold.wake()

# The squads in the four steps one run of the live capture shows them change; the placement and the wait between steps are ours, the order is capture.
script sc_hold():
    place_squads([guard01_squad, minion_hive01_squad, minion_hive02_squad, minion_hive03_squad, anchor_hive01_squad], [])
    place_group([guard02_squad])
    sleep_until(squads_dead([guard01_squad, minion_hive01_squad, minion_hive02_squad, minion_hive03_squad, anchor_hive01_squad], []))
    sleep_until(squads_dead([guard02_squad], []))
    place_squads([officer01_squad, officer02_squad, guard03_squad], [])
    sleep_until(squads_dead([officer01_squad, officer02_squad, guard03_squad], []))
    place_squads([minion_hive04_squad, minion_hive05_squad, minion_hive06_squad, anchor_hive02_squad], [])
    sleep_until(squads_dead([minion_hive04_squad, minion_hive05_squad, minion_hive06_squad, anchor_hive02_squad], []))
    hold_done = true

def hold_cleared():
    return hold_done

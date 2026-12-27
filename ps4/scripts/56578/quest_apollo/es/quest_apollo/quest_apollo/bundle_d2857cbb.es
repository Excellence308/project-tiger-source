# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_apollo\quest_apollo\bundle_d2857cbb.es
#
# The subway: the bundle 0xd2857cbb (slice set 176; no name found for it). Written: the ten squads
# (two lead thrall squads, four thrall squads, two primary and two anchor squads). The groups and
# their order are ours (inferred from the names). Not written: the thrall trigger and its volume,
# the Taken effect object, the AI objective, the squad groups and the psion utility prefabs.

@activity_bundle(0xd2857cbb)
bool subway_done = false
squad first_thrall_squad
squad second_thrall_squad
static_array<squad, 2> encounter_c_primary_squads
static_array<squad, 2> encounter_c_anchor_squads
static_array<squad, 4> encounter_c_thrall_squads
objective encounter_c_objective
quest_apollo_squadwait cw_0
quest_apollo_squadwait cw_1
quest_apollo_squadwait cw_2
quest_apollo_squadwait cw_3
quest_apollo_squadwait cw_4
quest_apollo_squadwait cw_5
quest_apollo_squadwait cw_6
quest_apollo_squadwait cw_7
quest_apollo_squadwait cw_8
quest_apollo_squadwait cw_9

def arm_squad(sq):
    sq.set_objective(encounter_c_objective)

# The wait on a squad (ours, see quest_apollo_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == first_thrall_squad:
        cw_0.mark()
    if sq == second_thrall_squad:
        cw_1.mark()
    if sq == encounter_c_primary_squads[0]:
        cw_2.mark()
    if sq == encounter_c_primary_squads[1]:
        cw_3.mark()
    if sq == encounter_c_anchor_squads[0]:
        cw_4.mark()
    if sq == encounter_c_anchor_squads[1]:
        cw_5.mark()
    if sq == encounter_c_thrall_squads[0]:
        cw_6.mark()
    if sq == encounter_c_thrall_squads[1]:
        cw_7.mark()
    if sq == encounter_c_thrall_squads[2]:
        cw_8.mark()
    if sq == encounter_c_thrall_squads[3]:
        cw_9.mark()
    pass

def squad_gone(sq):
    if sq == first_thrall_squad:
        return cw_0.gone(first_thrall_squad, "first_thrall_squad", false, "")
    if sq == second_thrall_squad:
        return cw_1.gone(second_thrall_squad, "second_thrall_squad", false, "")
    if sq == encounter_c_primary_squads[0]:
        return cw_2.gone(encounter_c_primary_squads[0], "encounter_c_primary_squads[0]", false, "")
    if sq == encounter_c_primary_squads[1]:
        return cw_3.gone(encounter_c_primary_squads[1], "encounter_c_primary_squads[1]", false, "")
    if sq == encounter_c_anchor_squads[0]:
        return cw_4.gone(encounter_c_anchor_squads[0], "encounter_c_anchor_squads[0]", false, "")
    if sq == encounter_c_anchor_squads[1]:
        return cw_5.gone(encounter_c_anchor_squads[1], "encounter_c_anchor_squads[1]", false, "")
    if sq == encounter_c_thrall_squads[0]:
        return cw_6.gone(encounter_c_thrall_squads[0], "encounter_c_thrall_squads[0]", false, "")
    if sq == encounter_c_thrall_squads[1]:
        return cw_7.gone(encounter_c_thrall_squads[1], "encounter_c_thrall_squads[1]", false, "")
    if sq == encounter_c_thrall_squads[2]:
        return cw_8.gone(encounter_c_thrall_squads[2], "encounter_c_thrall_squads[2]", false, "")
    if sq == encounter_c_thrall_squads[3]:
        return cw_9.gone(encounter_c_thrall_squads[3], "encounter_c_thrall_squads[3]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(first_thrall_squad, "first_thrall_squad", false, "") or held
        held = cw_1.observe(second_thrall_squad, "second_thrall_squad", false, "") or held
        held = cw_2.observe(encounter_c_primary_squads[0], "encounter_c_primary_squads[0]", false, "") or held
        held = cw_3.observe(encounter_c_primary_squads[1], "encounter_c_primary_squads[1]", false, "") or held
        held = cw_4.observe(encounter_c_anchor_squads[0], "encounter_c_anchor_squads[0]", false, "") or held
        held = cw_5.observe(encounter_c_anchor_squads[1], "encounter_c_anchor_squads[1]", false, "") or held
        held = cw_6.observe(encounter_c_thrall_squads[0], "encounter_c_thrall_squads[0]", false, "") or held
        held = cw_7.observe(encounter_c_thrall_squads[1], "encounter_c_thrall_squads[1]", false, "") or held
        held = cw_8.observe(encounter_c_thrall_squads[2], "encounter_c_thrall_squads[2]", false, "") or held
        held = cw_9.observe(encounter_c_thrall_squads[3], "encounter_c_thrall_squads[3]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_apollo: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending():
            if idle_after([first_thrall_squad, second_thrall_squad, encounter_c_primary_squads[0], encounter_c_primary_squads[1], encounter_c_anchor_squads[0], encounter_c_anchor_squads[1], encounter_c_thrall_squads[0], encounter_c_thrall_squads[1], encounter_c_thrall_squads[2], encounter_c_thrall_squads[3]], []) > 0:
                cw_0.give_up("first_thrall_squad", first_thrall_squad, true)
                cw_1.give_up("second_thrall_squad", second_thrall_squad, false)
                cw_2.give_up("encounter_c_primary_squads[0]", encounter_c_primary_squads[0], true)
                cw_3.give_up("encounter_c_primary_squads[1]", encounter_c_primary_squads[1], true)
                cw_4.give_up("encounter_c_anchor_squads[0]", encounter_c_anchor_squads[0], true)
                cw_5.give_up("encounter_c_anchor_squads[1]", encounter_c_anchor_squads[1], true)
                cw_6.give_up("encounter_c_thrall_squads[0]", encounter_c_thrall_squads[0], true)
                cw_7.give_up("encounter_c_thrall_squads[1]", encounter_c_thrall_squads[1], true)
                cw_8.give_up("encounter_c_thrall_squads[2]", encounter_c_thrall_squads[2], true)
                cw_9.give_up("encounter_c_thrall_squads[3]", encounter_c_thrall_squads[3], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == first_thrall_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_c_primary_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_c_primary_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_c_anchor_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_c_anchor_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_c_thrall_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_c_thrall_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_c_thrall_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_c_thrall_squads[3]:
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
    if sq == first_thrall_squad:
        return cw_0.still_for()
    if sq == second_thrall_squad:
        return cw_1.still_for()
    if sq == encounter_c_primary_squads[0]:
        return cw_2.still_for()
    if sq == encounter_c_primary_squads[1]:
        return cw_3.still_for()
    if sq == encounter_c_anchor_squads[0]:
        return cw_4.still_for()
    if sq == encounter_c_anchor_squads[1]:
        return cw_5.still_for()
    if sq == encounter_c_thrall_squads[0]:
        return cw_6.still_for()
    if sq == encounter_c_thrall_squads[1]:
        return cw_7.still_for()
    if sq == encounter_c_thrall_squads[2]:
        return cw_8.still_for()
    if sq == encounter_c_thrall_squads[3]:
        return cw_9.still_for()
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

def begin_subway():
    sc_subway.wake()

script sc_subway():
    place_squads([first_thrall_squad, second_thrall_squad], [])
    sleep_until(squads_dead([first_thrall_squad, second_thrall_squad], []))
    place_squads([], [encounter_c_primary_squads, encounter_c_anchor_squads])
    sleep_until(squads_dead([], [encounter_c_primary_squads, encounter_c_anchor_squads]))
    place_squads([], [encounter_c_thrall_squads])
    sleep_until(squads_dead([], [encounter_c_thrall_squads]))
    subway_done = true

def subway_cleared():
    return subway_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return first_thrall_squad.area_passed()

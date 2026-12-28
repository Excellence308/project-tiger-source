# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_microwave\mission_microwave\bundle_d46e0aaa.es
#
# The airfield: the bundle 0xd46e0aaa (slice set 0; no name found for it). Written: the squads of
# encounters a and b (the primary, secondary and anchor squads of a; the centurion, knight and
# phalanx squads of b), the Taken effect object and the two encounter triggers with their volumes.
# Encounter a is fought before b and inside an encounter the squads in the order primary,
# secondary, anchor (ours: inferred from the names). Not written: the firing areas and influencer
# sets, the squad groups, the psion utility, the objectives and the phalanx advance and kill
# volumes: nothing says what places them.

@activity_bundle(0xd46e0aaa)
bool a_done = false
bool b_done = false
trigger_volume encounter_a_trigger_volume
player_trigger encounter_a_trigger bind(encounter_a_trigger_volume)
trigger_volume encounter_b_trigger_volume
player_trigger encounter_b_trigger bind(encounter_b_trigger_volume)
object taken_fx_object
static_array<squad, 1> encounter_a_primary_squads
static_array<squad, 2> encounter_a_secondary_squads
static_array<squad, 2> encounter_a_anchor_squads
squad encounter_b_centurion_squad
static_array<squad, 2> encounter_b_knight_squads
squad encounter_b_phalanx_squad
mission_microwave_squadwait cw_0
mission_microwave_squadwait cw_1
mission_microwave_squadwait cw_2
mission_microwave_squadwait cw_3
mission_microwave_squadwait cw_4
mission_microwave_squadwait cw_5
mission_microwave_squadwait cw_6
mission_microwave_squadwait cw_7
mission_microwave_squadwait cw_8

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_microwave_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == encounter_a_primary_squads[0]:
        cw_0.mark()
    if sq == encounter_a_secondary_squads[0]:
        cw_1.mark()
    if sq == encounter_a_secondary_squads[1]:
        cw_2.mark()
    if sq == encounter_a_anchor_squads[0]:
        cw_3.mark()
    if sq == encounter_a_anchor_squads[1]:
        cw_4.mark()
    if sq == encounter_b_centurion_squad:
        cw_5.mark()
    if sq == encounter_b_knight_squads[0]:
        cw_6.mark()
    if sq == encounter_b_knight_squads[1]:
        cw_7.mark()
    if sq == encounter_b_phalanx_squad:
        cw_8.mark()
    pass

def squad_gone(sq):
    if sq == encounter_a_primary_squads[0]:
        return cw_0.gone(encounter_a_primary_squads[0], "encounter_a_primary_squads[0]", false, "")
    if sq == encounter_a_secondary_squads[0]:
        return cw_1.gone(encounter_a_secondary_squads[0], "encounter_a_secondary_squads[0]", false, "")
    if sq == encounter_a_secondary_squads[1]:
        return cw_2.gone(encounter_a_secondary_squads[1], "encounter_a_secondary_squads[1]", false, "")
    if sq == encounter_a_anchor_squads[0]:
        return cw_3.gone(encounter_a_anchor_squads[0], "encounter_a_anchor_squads[0]", false, "")
    if sq == encounter_a_anchor_squads[1]:
        return cw_4.gone(encounter_a_anchor_squads[1], "encounter_a_anchor_squads[1]", false, "")
    if sq == encounter_b_centurion_squad:
        return cw_5.gone(encounter_b_centurion_squad, "encounter_b_centurion_squad", false, "")
    if sq == encounter_b_knight_squads[0]:
        return cw_6.gone(encounter_b_knight_squads[0], "encounter_b_knight_squads[0]", false, "")
    if sq == encounter_b_knight_squads[1]:
        return cw_7.gone(encounter_b_knight_squads[1], "encounter_b_knight_squads[1]", false, "")
    if sq == encounter_b_phalanx_squad:
        return cw_8.gone(encounter_b_phalanx_squad, "encounter_b_phalanx_squad", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(encounter_a_primary_squads[0], "encounter_a_primary_squads[0]", false, "") or held
        held = cw_1.observe(encounter_a_secondary_squads[0], "encounter_a_secondary_squads[0]", false, "") or held
        held = cw_2.observe(encounter_a_secondary_squads[1], "encounter_a_secondary_squads[1]", false, "") or held
        held = cw_3.observe(encounter_a_anchor_squads[0], "encounter_a_anchor_squads[0]", false, "") or held
        held = cw_4.observe(encounter_a_anchor_squads[1], "encounter_a_anchor_squads[1]", false, "") or held
        held = cw_5.observe(encounter_b_centurion_squad, "encounter_b_centurion_squad", false, "") or held
        held = cw_6.observe(encounter_b_knight_squads[0], "encounter_b_knight_squads[0]", false, "") or held
        held = cw_7.observe(encounter_b_knight_squads[1], "encounter_b_knight_squads[1]", false, "") or held
        held = cw_8.observe(encounter_b_phalanx_squad, "encounter_b_phalanx_squad", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_microwave: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending():
            if idle_after([encounter_a_primary_squads[0], encounter_a_secondary_squads[0], encounter_a_secondary_squads[1], encounter_a_anchor_squads[0], encounter_a_anchor_squads[1], encounter_b_centurion_squad, encounter_b_knight_squads[0], encounter_b_knight_squads[1], encounter_b_phalanx_squad], []) > 0:
                cw_0.give_up("encounter_a_primary_squads[0]", encounter_a_primary_squads[0], false)
                cw_1.give_up("encounter_a_secondary_squads[0]", encounter_a_secondary_squads[0], true)
                cw_2.give_up("encounter_a_secondary_squads[1]", encounter_a_secondary_squads[1], true)
                cw_3.give_up("encounter_a_anchor_squads[0]", encounter_a_anchor_squads[0], true)
                cw_4.give_up("encounter_a_anchor_squads[1]", encounter_a_anchor_squads[1], true)
                cw_5.give_up("encounter_b_centurion_squad", encounter_b_centurion_squad, true)
                cw_6.give_up("encounter_b_knight_squads[0]", encounter_b_knight_squads[0], true)
                cw_7.give_up("encounter_b_knight_squads[1]", encounter_b_knight_squads[1], true)
                cw_8.give_up("encounter_b_phalanx_squad", encounter_b_phalanx_squad, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == encounter_a_secondary_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_a_secondary_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_a_anchor_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_a_anchor_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_b_centurion_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_b_knight_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == encounter_b_knight_squads[1]:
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
    if sq == encounter_a_primary_squads[0]:
        return cw_0.still_for()
    if sq == encounter_a_secondary_squads[0]:
        return cw_1.still_for()
    if sq == encounter_a_secondary_squads[1]:
        return cw_2.still_for()
    if sq == encounter_a_anchor_squads[0]:
        return cw_3.still_for()
    if sq == encounter_a_anchor_squads[1]:
        return cw_4.still_for()
    if sq == encounter_b_centurion_squad:
        return cw_5.still_for()
    if sq == encounter_b_knight_squads[0]:
        return cw_6.still_for()
    if sq == encounter_b_knight_squads[1]:
        return cw_7.still_for()
    if sq == encounter_b_phalanx_squad:
        return cw_8.still_for()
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

def begin_a():
    sc_a.wake()

script sc_a():
    taken_fx_object.snap_device_position(0.9)
    taken_fx_object.create()
    encounter_a_trigger.reset()
    sleep_until(encounter_a_trigger.is_triggered())
    place_squads([], [encounter_a_primary_squads])
    sleep_until(squads_dead([], [encounter_a_primary_squads]))
    place_squads([], [encounter_a_secondary_squads])
    sleep_until(squads_dead([], [encounter_a_secondary_squads]))
    place_squads([], [encounter_a_anchor_squads])
    sleep_until(squads_dead([], [encounter_a_anchor_squads]))
    a_done = true

def a_cleared():
    return a_done

def begin_b():
    sc_b.wake()

script sc_b():
    encounter_b_trigger.reset()
    sleep_until(encounter_b_trigger.is_triggered())
    place_squads([encounter_b_centurion_squad], [encounter_b_knight_squads])
    place_group([encounter_b_phalanx_squad])
    sleep_until(squads_dead([encounter_b_centurion_squad], [encounter_b_knight_squads]))
    sleep_until(squads_dead([encounter_b_phalanx_squad], []))
    b_done = true

def b_cleared():
    return b_done

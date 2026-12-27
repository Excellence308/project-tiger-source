# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_paradox\mission_paradox\bundle_f93d2241.es
#
# The bridge: the bundle 0xf93d2241 (slice set 128; no name found for it). Written: the squads one
# run of the live capture shows change, in six steps in that order: the first wave's skirmishers 0
# to 2; the hunter, skirmisher 3 and the wave's boss squad; the second wave's snipers and anchors;
# the third wave's first primaries, anchors and snipers; its second primaries, anchor, secondary
# and snipers; and the last secondary; the bridge door and the Taken area effect (devices). Not
# written: the blight spawners and their spawn points, the wall, blocker and blight objects, the
# monitor, the volumes, the AI objective: one run of the live capture does not show them change
# and what places them is not in the rows.

@activity_bundle(0xf93d2241)
bool waves_done = false
static_array<squad, 4> wave_1_skirmisher_squads
static_array<squad, 1> wave_1_hunter_squads
squad wave_1_boss_squad
static_array<squad, 3> wave_2_sniper_squads
static_array<squad, 3> wave_2_anchor_squads
static_array<squad, 6> wave_3_primary_squads
static_array<squad, 4> wave_3_anchor_squads
static_array<squad, 4> wave_3_sniper_squads
static_array<squad, 2> wave_3_secondary_squads
device bridge_door_device
device taken_area_fx_device
objective ai_objective
mission_paradox_squadwait cw_0
mission_paradox_squadwait cw_1
mission_paradox_squadwait cw_2
mission_paradox_squadwait cw_3
mission_paradox_squadwait cw_4
mission_paradox_squadwait cw_5
mission_paradox_squadwait cw_6
mission_paradox_squadwait cw_7
mission_paradox_squadwait cw_8
mission_paradox_squadwait cw_9
mission_paradox_squadwait cw_10
mission_paradox_squadwait cw_11
mission_paradox_squadwait cw_12
mission_paradox_squadwait cw_13
mission_paradox_squadwait cw_14
mission_paradox_squadwait cw_15
mission_paradox_squadwait cw_16
mission_paradox_squadwait cw_17
mission_paradox_squadwait cw_18
mission_paradox_squadwait cw_19
mission_paradox_squadwait cw_20
mission_paradox_squadwait cw_21
mission_paradox_squadwait cw_22
mission_paradox_squadwait cw_23
mission_paradox_squadwait cw_24
mission_paradox_squadwait cw_25
mission_paradox_squadwait cw_26
mission_paradox_squadwait cw_27

def arm_squad(sq):
    sq.set_objective(ai_objective)

# The wait on a squad (ours, see mission_paradox_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == wave_1_skirmisher_squads[0]:
        cw_0.mark()
    if sq == wave_1_skirmisher_squads[1]:
        cw_1.mark()
    if sq == wave_1_skirmisher_squads[2]:
        cw_2.mark()
    if sq == wave_1_hunter_squads[0]:
        cw_3.mark()
    if sq == wave_1_skirmisher_squads[3]:
        cw_4.mark()
    if sq == wave_1_boss_squad:
        cw_5.mark()
    if sq == wave_2_sniper_squads[0]:
        cw_6.mark()
    if sq == wave_2_sniper_squads[1]:
        cw_7.mark()
    if sq == wave_2_sniper_squads[2]:
        cw_8.mark()
    if sq == wave_2_anchor_squads[0]:
        cw_9.mark()
    if sq == wave_2_anchor_squads[1]:
        cw_10.mark()
    if sq == wave_2_anchor_squads[2]:
        cw_11.mark()
    if sq == wave_3_primary_squads[0]:
        cw_12.mark()
    if sq == wave_3_primary_squads[1]:
        cw_13.mark()
    if sq == wave_3_primary_squads[2]:
        cw_14.mark()
    if sq == wave_3_anchor_squads[0]:
        cw_15.mark()
    if sq == wave_3_anchor_squads[1]:
        cw_16.mark()
    if sq == wave_3_anchor_squads[2]:
        cw_17.mark()
    if sq == wave_3_sniper_squads[0]:
        cw_18.mark()
    if sq == wave_3_sniper_squads[1]:
        cw_19.mark()
    if sq == wave_3_primary_squads[3]:
        cw_20.mark()
    if sq == wave_3_primary_squads[4]:
        cw_21.mark()
    if sq == wave_3_primary_squads[5]:
        cw_22.mark()
    if sq == wave_3_anchor_squads[3]:
        cw_23.mark()
    if sq == wave_3_secondary_squads[0]:
        cw_24.mark()
    if sq == wave_3_sniper_squads[2]:
        cw_25.mark()
    if sq == wave_3_sniper_squads[3]:
        cw_26.mark()
    if sq == wave_3_secondary_squads[1]:
        cw_27.mark()
    pass

def squad_gone(sq):
    if sq == wave_1_skirmisher_squads[0]:
        return cw_0.gone(wave_1_skirmisher_squads[0], "wave_1_skirmisher_squads[0]", false, "")
    if sq == wave_1_skirmisher_squads[1]:
        return cw_1.gone(wave_1_skirmisher_squads[1], "wave_1_skirmisher_squads[1]", false, "")
    if sq == wave_1_skirmisher_squads[2]:
        return cw_2.gone(wave_1_skirmisher_squads[2], "wave_1_skirmisher_squads[2]", false, "")
    if sq == wave_1_hunter_squads[0]:
        return cw_3.gone(wave_1_hunter_squads[0], "wave_1_hunter_squads[0]", false, "")
    if sq == wave_1_skirmisher_squads[3]:
        return cw_4.gone(wave_1_skirmisher_squads[3], "wave_1_skirmisher_squads[3]", false, "")
    if sq == wave_1_boss_squad:
        return cw_5.gone(wave_1_boss_squad, "wave_1_boss_squad", false, "")
    if sq == wave_2_sniper_squads[0]:
        return cw_6.gone(wave_2_sniper_squads[0], "wave_2_sniper_squads[0]", false, "")
    if sq == wave_2_sniper_squads[1]:
        return cw_7.gone(wave_2_sniper_squads[1], "wave_2_sniper_squads[1]", false, "")
    if sq == wave_2_sniper_squads[2]:
        return cw_8.gone(wave_2_sniper_squads[2], "wave_2_sniper_squads[2]", false, "")
    if sq == wave_2_anchor_squads[0]:
        return cw_9.gone(wave_2_anchor_squads[0], "wave_2_anchor_squads[0]", false, "")
    if sq == wave_2_anchor_squads[1]:
        return cw_10.gone(wave_2_anchor_squads[1], "wave_2_anchor_squads[1]", false, "")
    if sq == wave_2_anchor_squads[2]:
        return cw_11.gone(wave_2_anchor_squads[2], "wave_2_anchor_squads[2]", false, "")
    if sq == wave_3_primary_squads[0]:
        return cw_12.gone(wave_3_primary_squads[0], "wave_3_primary_squads[0]", false, "")
    if sq == wave_3_primary_squads[1]:
        return cw_13.gone(wave_3_primary_squads[1], "wave_3_primary_squads[1]", false, "")
    if sq == wave_3_primary_squads[2]:
        return cw_14.gone(wave_3_primary_squads[2], "wave_3_primary_squads[2]", false, "")
    if sq == wave_3_anchor_squads[0]:
        return cw_15.gone(wave_3_anchor_squads[0], "wave_3_anchor_squads[0]", false, "")
    if sq == wave_3_anchor_squads[1]:
        return cw_16.gone(wave_3_anchor_squads[1], "wave_3_anchor_squads[1]", false, "")
    if sq == wave_3_anchor_squads[2]:
        return cw_17.gone(wave_3_anchor_squads[2], "wave_3_anchor_squads[2]", false, "")
    if sq == wave_3_sniper_squads[0]:
        return cw_18.gone(wave_3_sniper_squads[0], "wave_3_sniper_squads[0]", false, "")
    if sq == wave_3_sniper_squads[1]:
        return cw_19.gone(wave_3_sniper_squads[1], "wave_3_sniper_squads[1]", false, "")
    if sq == wave_3_primary_squads[3]:
        return cw_20.gone(wave_3_primary_squads[3], "wave_3_primary_squads[3]", false, "")
    if sq == wave_3_primary_squads[4]:
        return cw_21.gone(wave_3_primary_squads[4], "wave_3_primary_squads[4]", false, "")
    if sq == wave_3_primary_squads[5]:
        return cw_22.gone(wave_3_primary_squads[5], "wave_3_primary_squads[5]", false, "")
    if sq == wave_3_anchor_squads[3]:
        return cw_23.gone(wave_3_anchor_squads[3], "wave_3_anchor_squads[3]", false, "")
    if sq == wave_3_secondary_squads[0]:
        return cw_24.gone(wave_3_secondary_squads[0], "wave_3_secondary_squads[0]", false, "")
    if sq == wave_3_sniper_squads[2]:
        return cw_25.gone(wave_3_sniper_squads[2], "wave_3_sniper_squads[2]", false, "")
    if sq == wave_3_sniper_squads[3]:
        return cw_26.gone(wave_3_sniper_squads[3], "wave_3_sniper_squads[3]", false, "")
    if sq == wave_3_secondary_squads[1]:
        return cw_27.gone(wave_3_secondary_squads[1], "wave_3_secondary_squads[1]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(wave_1_skirmisher_squads[0], "wave_1_skirmisher_squads[0]", false, "") or held
        held = cw_1.observe(wave_1_skirmisher_squads[1], "wave_1_skirmisher_squads[1]", false, "") or held
        held = cw_2.observe(wave_1_skirmisher_squads[2], "wave_1_skirmisher_squads[2]", false, "") or held
        held = cw_3.observe(wave_1_hunter_squads[0], "wave_1_hunter_squads[0]", false, "") or held
        held = cw_4.observe(wave_1_skirmisher_squads[3], "wave_1_skirmisher_squads[3]", false, "") or held
        held = cw_5.observe(wave_1_boss_squad, "wave_1_boss_squad", false, "") or held
        held = cw_6.observe(wave_2_sniper_squads[0], "wave_2_sniper_squads[0]", false, "") or held
        held = cw_7.observe(wave_2_sniper_squads[1], "wave_2_sniper_squads[1]", false, "") or held
        held = cw_8.observe(wave_2_sniper_squads[2], "wave_2_sniper_squads[2]", false, "") or held
        held = cw_9.observe(wave_2_anchor_squads[0], "wave_2_anchor_squads[0]", false, "") or held
        held = cw_10.observe(wave_2_anchor_squads[1], "wave_2_anchor_squads[1]", false, "") or held
        held = cw_11.observe(wave_2_anchor_squads[2], "wave_2_anchor_squads[2]", false, "") or held
        held = cw_12.observe(wave_3_primary_squads[0], "wave_3_primary_squads[0]", false, "") or held
        held = cw_13.observe(wave_3_primary_squads[1], "wave_3_primary_squads[1]", false, "") or held
        held = cw_14.observe(wave_3_primary_squads[2], "wave_3_primary_squads[2]", false, "") or held
        held = cw_15.observe(wave_3_anchor_squads[0], "wave_3_anchor_squads[0]", false, "") or held
        held = cw_16.observe(wave_3_anchor_squads[1], "wave_3_anchor_squads[1]", false, "") or held
        held = cw_17.observe(wave_3_anchor_squads[2], "wave_3_anchor_squads[2]", false, "") or held
        held = cw_18.observe(wave_3_sniper_squads[0], "wave_3_sniper_squads[0]", false, "") or held
        held = cw_19.observe(wave_3_sniper_squads[1], "wave_3_sniper_squads[1]", false, "") or held
        held = cw_20.observe(wave_3_primary_squads[3], "wave_3_primary_squads[3]", false, "") or held
        held = cw_21.observe(wave_3_primary_squads[4], "wave_3_primary_squads[4]", false, "") or held
        held = cw_22.observe(wave_3_primary_squads[5], "wave_3_primary_squads[5]", false, "") or held
        held = cw_23.observe(wave_3_anchor_squads[3], "wave_3_anchor_squads[3]", false, "") or held
        held = cw_24.observe(wave_3_secondary_squads[0], "wave_3_secondary_squads[0]", false, "") or held
        held = cw_25.observe(wave_3_sniper_squads[2], "wave_3_sniper_squads[2]", false, "") or held
        held = cw_26.observe(wave_3_sniper_squads[3], "wave_3_sniper_squads[3]", false, "") or held
        held = cw_27.observe(wave_3_secondary_squads[1], "wave_3_secondary_squads[1]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_paradox: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending():
            if idle_after([wave_1_skirmisher_squads[0], wave_1_skirmisher_squads[1], wave_1_skirmisher_squads[2], wave_1_hunter_squads[0], wave_1_skirmisher_squads[3], wave_1_boss_squad, wave_2_sniper_squads[0], wave_2_sniper_squads[1], wave_2_sniper_squads[2], wave_2_anchor_squads[0], wave_2_anchor_squads[1], wave_2_anchor_squads[2], wave_3_primary_squads[0], wave_3_primary_squads[1], wave_3_primary_squads[2], wave_3_anchor_squads[0], wave_3_anchor_squads[1], wave_3_anchor_squads[2], wave_3_sniper_squads[0], wave_3_sniper_squads[1], wave_3_primary_squads[3], wave_3_primary_squads[4], wave_3_primary_squads[5], wave_3_anchor_squads[3], wave_3_secondary_squads[0], wave_3_sniper_squads[2], wave_3_sniper_squads[3], wave_3_secondary_squads[1]], []) > 0:
                cw_0.give_up("wave_1_skirmisher_squads[0]", wave_1_skirmisher_squads[0], true)
                cw_1.give_up("wave_1_skirmisher_squads[1]", wave_1_skirmisher_squads[1], true)
                cw_2.give_up("wave_1_skirmisher_squads[2]", wave_1_skirmisher_squads[2], true)
                cw_3.give_up("wave_1_hunter_squads[0]", wave_1_hunter_squads[0], true)
                cw_4.give_up("wave_1_skirmisher_squads[3]", wave_1_skirmisher_squads[3], true)
                cw_6.give_up("wave_2_sniper_squads[0]", wave_2_sniper_squads[0], false)
                cw_7.give_up("wave_2_sniper_squads[1]", wave_2_sniper_squads[1], false)
                cw_8.give_up("wave_2_sniper_squads[2]", wave_2_sniper_squads[2], false)
                cw_9.give_up("wave_2_anchor_squads[0]", wave_2_anchor_squads[0], false)
                cw_10.give_up("wave_2_anchor_squads[1]", wave_2_anchor_squads[1], false)
                cw_11.give_up("wave_2_anchor_squads[2]", wave_2_anchor_squads[2], false)
                cw_12.give_up("wave_3_primary_squads[0]", wave_3_primary_squads[0], true)
                cw_13.give_up("wave_3_primary_squads[1]", wave_3_primary_squads[1], true)
                cw_14.give_up("wave_3_primary_squads[2]", wave_3_primary_squads[2], true)
                cw_15.give_up("wave_3_anchor_squads[0]", wave_3_anchor_squads[0], true)
                cw_16.give_up("wave_3_anchor_squads[1]", wave_3_anchor_squads[1], true)
                cw_17.give_up("wave_3_anchor_squads[2]", wave_3_anchor_squads[2], true)
                cw_18.give_up("wave_3_sniper_squads[0]", wave_3_sniper_squads[0], false)
                cw_19.give_up("wave_3_sniper_squads[1]", wave_3_sniper_squads[1], false)
                cw_20.give_up("wave_3_primary_squads[3]", wave_3_primary_squads[3], true)
                cw_21.give_up("wave_3_primary_squads[4]", wave_3_primary_squads[4], true)
                cw_22.give_up("wave_3_primary_squads[5]", wave_3_primary_squads[5], true)
                cw_23.give_up("wave_3_anchor_squads[3]", wave_3_anchor_squads[3], true)
                cw_24.give_up("wave_3_secondary_squads[0]", wave_3_secondary_squads[0], true)
                cw_25.give_up("wave_3_sniper_squads[2]", wave_3_sniper_squads[2], false)
                cw_26.give_up("wave_3_sniper_squads[3]", wave_3_sniper_squads[3], false)
                cw_27.give_up("wave_3_secondary_squads[1]", wave_3_secondary_squads[1], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == wave_1_skirmisher_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_1_skirmisher_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_1_skirmisher_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_1_hunter_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_1_skirmisher_squads[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_1_boss_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_primary_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_primary_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_primary_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_anchor_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_anchor_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_anchor_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_primary_squads[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_primary_squads[4]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_primary_squads[5]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_anchor_squads[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_secondary_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_secondary_squads[1]:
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
    if sq == wave_1_skirmisher_squads[0]:
        return cw_0.still_for()
    if sq == wave_1_skirmisher_squads[1]:
        return cw_1.still_for()
    if sq == wave_1_skirmisher_squads[2]:
        return cw_2.still_for()
    if sq == wave_1_hunter_squads[0]:
        return cw_3.still_for()
    if sq == wave_1_skirmisher_squads[3]:
        return cw_4.still_for()
    if sq == wave_1_boss_squad:
        return cw_5.still_for()
    if sq == wave_2_sniper_squads[0]:
        return cw_6.still_for()
    if sq == wave_2_sniper_squads[1]:
        return cw_7.still_for()
    if sq == wave_2_sniper_squads[2]:
        return cw_8.still_for()
    if sq == wave_2_anchor_squads[0]:
        return cw_9.still_for()
    if sq == wave_2_anchor_squads[1]:
        return cw_10.still_for()
    if sq == wave_2_anchor_squads[2]:
        return cw_11.still_for()
    if sq == wave_3_primary_squads[0]:
        return cw_12.still_for()
    if sq == wave_3_primary_squads[1]:
        return cw_13.still_for()
    if sq == wave_3_primary_squads[2]:
        return cw_14.still_for()
    if sq == wave_3_anchor_squads[0]:
        return cw_15.still_for()
    if sq == wave_3_anchor_squads[1]:
        return cw_16.still_for()
    if sq == wave_3_anchor_squads[2]:
        return cw_17.still_for()
    if sq == wave_3_sniper_squads[0]:
        return cw_18.still_for()
    if sq == wave_3_sniper_squads[1]:
        return cw_19.still_for()
    if sq == wave_3_primary_squads[3]:
        return cw_20.still_for()
    if sq == wave_3_primary_squads[4]:
        return cw_21.still_for()
    if sq == wave_3_primary_squads[5]:
        return cw_22.still_for()
    if sq == wave_3_anchor_squads[3]:
        return cw_23.still_for()
    if sq == wave_3_secondary_squads[0]:
        return cw_24.still_for()
    if sq == wave_3_sniper_squads[2]:
        return cw_25.still_for()
    if sq == wave_3_sniper_squads[3]:
        return cw_26.still_for()
    if sq == wave_3_secondary_squads[1]:
        return cw_27.still_for()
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

def open_bridge_door():
    bridge_door_device.set_device_position(1)

def raise_effect():
    taken_area_fx_device.set_device_position(0.9)

def drop_effect():
    taken_area_fx_device.set_device_position(0)

def begin_waves():
    sc_waves.wake()

# The squads in the six steps one run of the live capture shows them change; the placement and the wait between steps are ours, the order is capture.
script sc_waves():
    carry_mark(wave_1_skirmisher_squads[0])
    wave_1_skirmisher_squads[0].place()
    carry_mark(wave_1_skirmisher_squads[1])
    wave_1_skirmisher_squads[1].place()
    carry_mark(wave_1_skirmisher_squads[2])
    wave_1_skirmisher_squads[2].place()
    carry_mark(wave_1_hunter_squads[0])
    wave_1_hunter_squads[0].place()
    carry_mark(wave_1_skirmisher_squads[3])
    wave_1_skirmisher_squads[3].place()
    sleep_until(squads_dead([wave_1_skirmisher_squads[0], wave_1_skirmisher_squads[1], wave_1_skirmisher_squads[2]], []))
    carry_mark(wave_1_boss_squad)
    wave_1_boss_squad.place()
    sleep_until(squads_dead([wave_1_hunter_squads[0], wave_1_skirmisher_squads[3], wave_1_boss_squad], []))
    carry_mark(wave_2_sniper_squads[0])
    wave_2_sniper_squads[0].place()
    carry_mark(wave_2_sniper_squads[1])
    wave_2_sniper_squads[1].place()
    carry_mark(wave_2_sniper_squads[2])
    wave_2_sniper_squads[2].place()
    carry_mark(wave_2_anchor_squads[0])
    wave_2_anchor_squads[0].place()
    carry_mark(wave_2_anchor_squads[1])
    wave_2_anchor_squads[1].place()
    carry_mark(wave_2_anchor_squads[2])
    wave_2_anchor_squads[2].place()
    sleep_until(squads_dead([wave_2_sniper_squads[0], wave_2_sniper_squads[1], wave_2_sniper_squads[2], wave_2_anchor_squads[0], wave_2_anchor_squads[1], wave_2_anchor_squads[2]], []))
    carry_mark(wave_3_primary_squads[0])
    wave_3_primary_squads[0].place()
    carry_mark(wave_3_primary_squads[1])
    wave_3_primary_squads[1].place()
    carry_mark(wave_3_primary_squads[2])
    wave_3_primary_squads[2].place()
    carry_mark(wave_3_anchor_squads[0])
    wave_3_anchor_squads[0].place()
    carry_mark(wave_3_anchor_squads[1])
    wave_3_anchor_squads[1].place()
    carry_mark(wave_3_anchor_squads[2])
    wave_3_anchor_squads[2].place()
    carry_mark(wave_3_sniper_squads[0])
    wave_3_sniper_squads[0].place()
    carry_mark(wave_3_sniper_squads[1])
    wave_3_sniper_squads[1].place()
    sleep_until_timeout(group_dead([wave_3_primary_squads[0], wave_3_primary_squads[1], wave_3_primary_squads[2], wave_3_anchor_squads[0], wave_3_anchor_squads[1], wave_3_anchor_squads[2], wave_3_sniper_squads[0], wave_3_sniper_squads[1]]), 10)  # read from recordings of the original, one observation
    carry_mark(wave_3_primary_squads[3])
    wave_3_primary_squads[3].place()
    carry_mark(wave_3_primary_squads[4])
    wave_3_primary_squads[4].place()
    carry_mark(wave_3_primary_squads[5])
    wave_3_primary_squads[5].place()
    carry_mark(wave_3_anchor_squads[3])
    wave_3_anchor_squads[3].place()
    carry_mark(wave_3_secondary_squads[0])
    wave_3_secondary_squads[0].place()
    carry_mark(wave_3_sniper_squads[2])
    wave_3_sniper_squads[2].place()
    carry_mark(wave_3_sniper_squads[3])
    wave_3_sniper_squads[3].place()
    sleep_until(squads_dead([wave_3_primary_squads[0], wave_3_primary_squads[1], wave_3_primary_squads[2], wave_3_anchor_squads[0], wave_3_anchor_squads[1], wave_3_anchor_squads[2], wave_3_sniper_squads[0], wave_3_sniper_squads[1]], []))
    sleep_until(squads_dead([wave_3_primary_squads[3], wave_3_primary_squads[4], wave_3_primary_squads[5], wave_3_anchor_squads[3], wave_3_secondary_squads[0], wave_3_sniper_squads[2], wave_3_sniper_squads[3]], []))
    carry_mark(wave_3_secondary_squads[1])
    wave_3_secondary_squads[1].place()
    sleep_until(squads_dead([wave_3_secondary_squads[1]], []))
    waves_done = true

def waves_cleared():
    return waves_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return wave_1_skirmisher_squads[0].area_entered()

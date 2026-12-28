# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_catalyst\quest_catalyst\bundle_c6348bb7.es
#
# Entropy's Pinnacle (227, 228, 535). The way is destinypedia's (Entropy's Pinnacle): the juncture
# with its lift, the spire, the Echo of Oryx. Which rows belong to which step and the order of the
# waves are ours, inferred from the names and the slice membership. The tower (slice set 192). The
# eight platforms of the climb are there for good: when each vanished in the original is not
# known. Not written: their triggers, the Echo's teleport points, performance and shield, the
# squad shade_anticheese_squad and the lure.

@activity_bundle(0xc6348bb7)
bool climb_done = false
bool platforms_done = false
bool echo_done = false
trigger_volume platform_volume
player_trigger platform_trigger bind(platform_volume)
squad mid_squad
squad platform_a_squad
squad platform_b_anchor_squad
static_array<squad, 4> platform_b_primary_squads
squad platform_c_anchor_squad
static_array<squad, 3> platform_c_secondary_squads
static_array<squad, 4> platform_c_primary_squads
squad shade_squad
static_array<squad, 1> minion_wave_1_squads
static_array<squad, 2> minion_wave_2_squads
static_array<squad, 1> minion_wave_3_squads
static_array<squad, 2> minion_wave_4_squads
static_array<squad, 1> minion_wave_5_squads
static_array<squad, 2> minion_wave_6_squads
static_array<object, 8> block_objects
quest_catalyst_squadwait cw_0
quest_catalyst_squadwait cw_1
quest_catalyst_squadwait cw_2
quest_catalyst_squadwait cw_3
quest_catalyst_squadwait cw_4
quest_catalyst_squadwait cw_5
quest_catalyst_squadwait cw_6
quest_catalyst_squadwait cw_7
quest_catalyst_squadwait cw_8
quest_catalyst_squadwait cw_9
quest_catalyst_squadwait cw_10
quest_catalyst_squadwait cw_11
quest_catalyst_squadwait cw_12
quest_catalyst_squadwait cw_13
quest_catalyst_squadwait cw_14
quest_catalyst_squadwait cw_15
quest_catalyst_squadwait cw_16
quest_catalyst_squadwait cw_17
quest_catalyst_squadwait cw_18
quest_catalyst_squadwait cw_19
quest_catalyst_squadwait cw_20
quest_catalyst_squadwait cw_21
quest_catalyst_squadwait cw_22
quest_catalyst_squadwait cw_23
quest_catalyst_squadwait cw_24

# The wait on a squad (ours, see quest_catalyst_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == mid_squad:
        cw_0.mark()
    if sq == platform_a_squad:
        cw_1.mark()
    if sq == platform_b_anchor_squad:
        cw_2.mark()
    if sq == platform_b_primary_squads[0]:
        cw_3.mark()
    if sq == platform_b_primary_squads[1]:
        cw_4.mark()
    if sq == platform_b_primary_squads[2]:
        cw_5.mark()
    if sq == platform_b_primary_squads[3]:
        cw_6.mark()
    if sq == platform_c_anchor_squad:
        cw_7.mark()
    if sq == platform_c_secondary_squads[0]:
        cw_8.mark()
    if sq == platform_c_secondary_squads[1]:
        cw_9.mark()
    if sq == platform_c_secondary_squads[2]:
        cw_10.mark()
    if sq == platform_c_primary_squads[0]:
        cw_11.mark()
    if sq == platform_c_primary_squads[1]:
        cw_12.mark()
    if sq == platform_c_primary_squads[2]:
        cw_13.mark()
    if sq == platform_c_primary_squads[3]:
        cw_14.mark()
    if sq == shade_squad:
        cw_15.mark()
    if sq == minion_wave_1_squads[0]:
        cw_16.mark()
    if sq == minion_wave_2_squads[0]:
        cw_17.mark()
    if sq == minion_wave_2_squads[1]:
        cw_18.mark()
    if sq == minion_wave_3_squads[0]:
        cw_19.mark()
    if sq == minion_wave_4_squads[0]:
        cw_20.mark()
    if sq == minion_wave_4_squads[1]:
        cw_21.mark()
    if sq == minion_wave_5_squads[0]:
        cw_22.mark()
    if sq == minion_wave_6_squads[0]:
        cw_23.mark()
    if sq == minion_wave_6_squads[1]:
        cw_24.mark()
    pass

def squad_gone(sq):
    if sq == mid_squad:
        return cw_0.gone(mid_squad, "mid_squad", false, "")
    if sq == platform_a_squad:
        return cw_1.gone(platform_a_squad, "platform_a_squad", false, "")
    if sq == platform_b_anchor_squad:
        return cw_2.gone(platform_b_anchor_squad, "platform_b_anchor_squad", false, "")
    if sq == platform_b_primary_squads[0]:
        return cw_3.gone(platform_b_primary_squads[0], "platform_b_primary_squads[0]", false, "")
    if sq == platform_b_primary_squads[1]:
        return cw_4.gone(platform_b_primary_squads[1], "platform_b_primary_squads[1]", false, "")
    if sq == platform_b_primary_squads[2]:
        return cw_5.gone(platform_b_primary_squads[2], "platform_b_primary_squads[2]", false, "")
    if sq == platform_b_primary_squads[3]:
        return cw_6.gone(platform_b_primary_squads[3], "platform_b_primary_squads[3]", false, "")
    if sq == platform_c_anchor_squad:
        return cw_7.gone(platform_c_anchor_squad, "platform_c_anchor_squad", false, "")
    if sq == platform_c_secondary_squads[0]:
        return cw_8.gone(platform_c_secondary_squads[0], "platform_c_secondary_squads[0]", false, "")
    if sq == platform_c_secondary_squads[1]:
        return cw_9.gone(platform_c_secondary_squads[1], "platform_c_secondary_squads[1]", false, "")
    if sq == platform_c_secondary_squads[2]:
        return cw_10.gone(platform_c_secondary_squads[2], "platform_c_secondary_squads[2]", false, "")
    if sq == platform_c_primary_squads[0]:
        return cw_11.gone(platform_c_primary_squads[0], "platform_c_primary_squads[0]", false, "")
    if sq == platform_c_primary_squads[1]:
        return cw_12.gone(platform_c_primary_squads[1], "platform_c_primary_squads[1]", false, "")
    if sq == platform_c_primary_squads[2]:
        return cw_13.gone(platform_c_primary_squads[2], "platform_c_primary_squads[2]", false, "")
    if sq == platform_c_primary_squads[3]:
        return cw_14.gone(platform_c_primary_squads[3], "platform_c_primary_squads[3]", false, "")
    if sq == shade_squad:
        return cw_15.gone(shade_squad, "shade_squad", true, "in the last fight of this world, before its end")
    if sq == minion_wave_1_squads[0]:
        return cw_16.gone(minion_wave_1_squads[0], "minion_wave_1_squads[0]", false, "")
    if sq == minion_wave_2_squads[0]:
        return cw_17.gone(minion_wave_2_squads[0], "minion_wave_2_squads[0]", false, "")
    if sq == minion_wave_2_squads[1]:
        return cw_18.gone(minion_wave_2_squads[1], "minion_wave_2_squads[1]", false, "")
    if sq == minion_wave_3_squads[0]:
        return cw_19.gone(minion_wave_3_squads[0], "minion_wave_3_squads[0]", false, "")
    if sq == minion_wave_4_squads[0]:
        return cw_20.gone(minion_wave_4_squads[0], "minion_wave_4_squads[0]", false, "")
    if sq == minion_wave_4_squads[1]:
        return cw_21.gone(minion_wave_4_squads[1], "minion_wave_4_squads[1]", false, "")
    if sq == minion_wave_5_squads[0]:
        return cw_22.gone(minion_wave_5_squads[0], "minion_wave_5_squads[0]", false, "")
    if sq == minion_wave_6_squads[0]:
        return cw_23.gone(minion_wave_6_squads[0], "minion_wave_6_squads[0]", false, "")
    if sq == minion_wave_6_squads[1]:
        return cw_24.gone(minion_wave_6_squads[1], "minion_wave_6_squads[1]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(mid_squad, "mid_squad", false, "") or held
        held = cw_1.observe(platform_a_squad, "platform_a_squad", false, "") or held
        held = cw_2.observe(platform_b_anchor_squad, "platform_b_anchor_squad", false, "") or held
        held = cw_3.observe(platform_b_primary_squads[0], "platform_b_primary_squads[0]", false, "") or held
        held = cw_4.observe(platform_b_primary_squads[1], "platform_b_primary_squads[1]", false, "") or held
        held = cw_5.observe(platform_b_primary_squads[2], "platform_b_primary_squads[2]", false, "") or held
        held = cw_6.observe(platform_b_primary_squads[3], "platform_b_primary_squads[3]", false, "") or held
        held = cw_7.observe(platform_c_anchor_squad, "platform_c_anchor_squad", false, "") or held
        held = cw_8.observe(platform_c_secondary_squads[0], "platform_c_secondary_squads[0]", false, "") or held
        held = cw_9.observe(platform_c_secondary_squads[1], "platform_c_secondary_squads[1]", false, "") or held
        held = cw_10.observe(platform_c_secondary_squads[2], "platform_c_secondary_squads[2]", false, "") or held
        held = cw_11.observe(platform_c_primary_squads[0], "platform_c_primary_squads[0]", false, "") or held
        held = cw_12.observe(platform_c_primary_squads[1], "platform_c_primary_squads[1]", false, "") or held
        held = cw_13.observe(platform_c_primary_squads[2], "platform_c_primary_squads[2]", false, "") or held
        held = cw_14.observe(platform_c_primary_squads[3], "platform_c_primary_squads[3]", false, "") or held
        held = cw_15.observe(shade_squad, "shade_squad", true, "in the last fight of this world, before its end") or held
        held = cw_16.observe(minion_wave_1_squads[0], "minion_wave_1_squads[0]", false, "") or held
        held = cw_17.observe(minion_wave_2_squads[0], "minion_wave_2_squads[0]", false, "") or held
        held = cw_18.observe(minion_wave_2_squads[1], "minion_wave_2_squads[1]", false, "") or held
        held = cw_19.observe(minion_wave_3_squads[0], "minion_wave_3_squads[0]", false, "") or held
        held = cw_20.observe(minion_wave_4_squads[0], "minion_wave_4_squads[0]", false, "") or held
        held = cw_21.observe(minion_wave_4_squads[1], "minion_wave_4_squads[1]", false, "") or held
        held = cw_22.observe(minion_wave_5_squads[0], "minion_wave_5_squads[0]", false, "") or held
        held = cw_23.observe(minion_wave_6_squads[0], "minion_wave_6_squads[0]", false, "") or held
        held = cw_24.observe(minion_wave_6_squads[1], "minion_wave_6_squads[1]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_catalyst: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending():
            if idle_after([mid_squad, platform_a_squad, platform_b_anchor_squad, platform_b_primary_squads[0], platform_b_primary_squads[1], platform_b_primary_squads[2], platform_b_primary_squads[3], platform_c_anchor_squad, platform_c_secondary_squads[0], platform_c_secondary_squads[1], platform_c_secondary_squads[2], platform_c_primary_squads[0], platform_c_primary_squads[1], platform_c_primary_squads[2], platform_c_primary_squads[3], shade_squad, minion_wave_1_squads[0], minion_wave_2_squads[0], minion_wave_2_squads[1], minion_wave_3_squads[0], minion_wave_4_squads[0], minion_wave_4_squads[1], minion_wave_5_squads[0], minion_wave_6_squads[0], minion_wave_6_squads[1]], []) > 0:
                cw_0.give_up("mid_squad", mid_squad, false)
                cw_1.give_up("platform_a_squad", platform_a_squad, false)
                cw_2.give_up("platform_b_anchor_squad", platform_b_anchor_squad, true)
                cw_3.give_up("platform_b_primary_squads[0]", platform_b_primary_squads[0], true)
                cw_4.give_up("platform_b_primary_squads[1]", platform_b_primary_squads[1], true)
                cw_5.give_up("platform_b_primary_squads[2]", platform_b_primary_squads[2], true)
                cw_6.give_up("platform_b_primary_squads[3]", platform_b_primary_squads[3], true)
                cw_7.give_up("platform_c_anchor_squad", platform_c_anchor_squad, true)
                cw_8.give_up("platform_c_secondary_squads[0]", platform_c_secondary_squads[0], true)
                cw_9.give_up("platform_c_secondary_squads[1]", platform_c_secondary_squads[1], true)
                cw_10.give_up("platform_c_secondary_squads[2]", platform_c_secondary_squads[2], true)
                cw_11.give_up("platform_c_primary_squads[0]", platform_c_primary_squads[0], true)
                cw_12.give_up("platform_c_primary_squads[1]", platform_c_primary_squads[1], true)
                cw_13.give_up("platform_c_primary_squads[2]", platform_c_primary_squads[2], true)
                cw_14.give_up("platform_c_primary_squads[3]", platform_c_primary_squads[3], true)
                cw_15.give_up("shade_squad", shade_squad, true)
                cw_16.give_up("minion_wave_1_squads[0]", minion_wave_1_squads[0], false)
                cw_17.give_up("minion_wave_2_squads[0]", minion_wave_2_squads[0], false)
                cw_18.give_up("minion_wave_2_squads[1]", minion_wave_2_squads[1], false)
                cw_19.give_up("minion_wave_3_squads[0]", minion_wave_3_squads[0], false)
                cw_20.give_up("minion_wave_4_squads[0]", minion_wave_4_squads[0], false)
                cw_21.give_up("minion_wave_4_squads[1]", minion_wave_4_squads[1], false)
                cw_22.give_up("minion_wave_5_squads[0]", minion_wave_5_squads[0], false)
                cw_23.give_up("minion_wave_6_squads[0]", minion_wave_6_squads[0], false)
                cw_24.give_up("minion_wave_6_squads[1]", minion_wave_6_squads[1], false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == platform_b_anchor_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == platform_b_primary_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == platform_b_primary_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == platform_b_primary_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == platform_b_primary_squads[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == platform_c_anchor_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == platform_c_secondary_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == platform_c_secondary_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == platform_c_secondary_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == platform_c_primary_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == platform_c_primary_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == platform_c_primary_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == platform_c_primary_squads[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == shade_squad:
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
    if sq == mid_squad:
        return cw_0.still_for()
    if sq == platform_a_squad:
        return cw_1.still_for()
    if sq == platform_b_anchor_squad:
        return cw_2.still_for()
    if sq == platform_b_primary_squads[0]:
        return cw_3.still_for()
    if sq == platform_b_primary_squads[1]:
        return cw_4.still_for()
    if sq == platform_b_primary_squads[2]:
        return cw_5.still_for()
    if sq == platform_b_primary_squads[3]:
        return cw_6.still_for()
    if sq == platform_c_anchor_squad:
        return cw_7.still_for()
    if sq == platform_c_secondary_squads[0]:
        return cw_8.still_for()
    if sq == platform_c_secondary_squads[1]:
        return cw_9.still_for()
    if sq == platform_c_secondary_squads[2]:
        return cw_10.still_for()
    if sq == platform_c_primary_squads[0]:
        return cw_11.still_for()
    if sq == platform_c_primary_squads[1]:
        return cw_12.still_for()
    if sq == platform_c_primary_squads[2]:
        return cw_13.still_for()
    if sq == platform_c_primary_squads[3]:
        return cw_14.still_for()
    if sq == shade_squad:
        return cw_15.still_for()
    if sq == minion_wave_1_squads[0]:
        return cw_16.still_for()
    if sq == minion_wave_2_squads[0]:
        return cw_17.still_for()
    if sq == minion_wave_2_squads[1]:
        return cw_18.still_for()
    if sq == minion_wave_3_squads[0]:
        return cw_19.still_for()
    if sq == minion_wave_4_squads[0]:
        return cw_20.still_for()
    if sq == minion_wave_4_squads[1]:
        return cw_21.still_for()
    if sq == minion_wave_5_squads[0]:
        return cw_22.still_for()
    if sq == minion_wave_6_squads[0]:
        return cw_23.still_for()
    if sq == minion_wave_6_squads[1]:
        return cw_24.still_for()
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

def begin_climb():
    sc_climb.wake()

script sc_climb():
    block_objects[0].create()
    block_objects[1].create()
    block_objects[2].create()
    block_objects[3].create()
    block_objects[4].create()
    block_objects[5].create()
    block_objects[6].create()
    block_objects[7].create()
    place_squads([mid_squad], [])
    sleep_until(squads_dead([mid_squad], []))
    climb_done = true

def climb_cleared():
    return climb_done

def begin_platforms():
    sc_platforms.wake()

script sc_platforms():
    place_squads([platform_a_squad], [])
    sleep_until(squads_dead([platform_a_squad], []))
    place_squads([platform_b_anchor_squad], [platform_b_primary_squads])
    sleep_until(squads_dead([platform_b_anchor_squad], [platform_b_primary_squads]))
    place_squads([platform_c_anchor_squad], [platform_c_secondary_squads, platform_c_primary_squads])
    sleep_until(squads_dead([platform_c_anchor_squad], [platform_c_secondary_squads, platform_c_primary_squads]))
    platforms_done = true

def platforms_cleared():
    return platforms_done

def begin_echo():
    sc_echo.wake()

script sc_echo():
    place_squads([shade_squad], [])
    sc_minions.wake()
    sleep_until(squads_dead([shade_squad], []))
    echo_done = true

def echo_cleared():
    return echo_done

def platform_reached():
    return platform_trigger.is_triggered()

script sc_minions():
    place_squads([], [minion_wave_1_squads])
    sleep_until(squads_dead([], [minion_wave_1_squads]) or echo_done)
    if echo_done:
        return
    place_squads([], [minion_wave_2_squads])
    sleep_until(squads_dead([], [minion_wave_2_squads]) or echo_done)
    if echo_done:
        return
    place_squads([], [minion_wave_3_squads])
    sleep_until(squads_dead([], [minion_wave_3_squads]) or echo_done)
    if echo_done:
        return
    place_squads([], [minion_wave_4_squads])
    sleep_until(squads_dead([], [minion_wave_4_squads]) or echo_done)
    if echo_done:
        return
    place_squads([], [minion_wave_5_squads])
    sleep_until(squads_dead([], [minion_wave_5_squads]) or echo_done)
    if echo_done:
        return
    place_squads([], [minion_wave_6_squads])
    sleep_until(squads_dead([], [minion_wave_6_squads]) or echo_done)
    if echo_done:
        return

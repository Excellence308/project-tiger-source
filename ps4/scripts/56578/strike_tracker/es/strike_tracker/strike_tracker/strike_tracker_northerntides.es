# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_tracker\strike_tracker\strike_tracker_northerntides.es
#
# The Northern Tides: the encounter of fallen_northerntides_phase, in the bundle
# strike_tracker_northerntides (slice set 104). The Vex near, mid, far and on the hill with their
# sniper, the cyclopes (one at the crush turret), the Taken in ten squads, three skiffs and four
# step drops, the spider tank and the cave's captain and dregs, with the gate, step, enter and
# cave volumes. Authored from the row names; the order, and which squads come at which volume, are
# ours (the rows say neither). Not written: the seven intro skiffs' flight, the Blight prefabs
# (their Taken, polyps and tendril clouds), the Vex clouds and the warpgate, the carry prefab, the
# four turrets, the ammo drops, the firing areas and squad groups (the rows list no children), the
# boss pillar and the monitor of the shenanigans.

@activity_bundle("strike_tracker_northerntides")
bool approach_done = false
trigger_volume tv_trigger_lower_steps
player_trigger pt_trigger_lower_steps bind(tv_trigger_lower_steps)
trigger_volume tv_trigger_upper_steps
player_trigger pt_trigger_upper_steps bind(tv_trigger_upper_steps)
trigger_volume tv_cave_approach
player_trigger pt_cave_approach bind(tv_cave_approach)
trigger_volume tv_gate
player_trigger pt_gate bind(tv_gate)
squad_member sq_spider__tank
squad_member sq_cave_captain__captain
static_array<squad, 2> sq_vex_near
squad sq_vex_mid
static_array<squad, 3> sq_vex_far
static_array<squad, 2> sq_vex_hill
squad sq_vex_sniper
objective obj_northern_tides
static_array<squad, 2> sq_cyclops
squad sq_cyclops_crush
static_array<squad, 10> sq_taken
static_array<squad, 4> sq_steps_drop
squad sq_skiff_trench
squad sq_skiff_steps
squad sq_skiff_tank
squad sq_spider
squad sq_cave_captain
squad sq_cave_dreg0
squad sq_cave_dreg1
squad sq_cave_dreg2
strike_tracker_squadwait cw_0
strike_tracker_squadwait cw_1
strike_tracker_squadwait cw_2
strike_tracker_squadwait cw_3
strike_tracker_squadwait cw_4
strike_tracker_squadwait cw_5
strike_tracker_squadwait cw_6
strike_tracker_squadwait cw_7
strike_tracker_squadwait cw_8
strike_tracker_squadwait cw_9
strike_tracker_squadwait cw_10
strike_tracker_squadwait cw_11
strike_tracker_squadwait cw_12
strike_tracker_squadwait cw_13
strike_tracker_squadwait cw_14
strike_tracker_squadwait cw_15
strike_tracker_squadwait cw_16
strike_tracker_squadwait cw_17
strike_tracker_squadwait cw_18
strike_tracker_squadwait cw_19
strike_tracker_squadwait cw_20
strike_tracker_squadwait cw_21
strike_tracker_squadwait cw_22
strike_tracker_squadwait cw_23
strike_tracker_squadwait cw_24
strike_tracker_squadwait cw_25
strike_tracker_squadwait cw_26
strike_tracker_squadwait cw_27
strike_tracker_squadwait cw_28
strike_tracker_squadwait cw_29
strike_tracker_squadwait cw_30
strike_tracker_squadwait cw_31
strike_tracker_squadwait cw_32
strike_tracker_squadwait cw_33
strike_tracker_rec_vex_mega_warpgate vex_mega_warpgate

def arm_squad(sq):
    sq.set_objective(obj_northern_tides)

# The wait on a squad (ours, see strike_tracker_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_vex_mid:
        cw_0.mark()
    if sq == sq_vex_sniper:
        cw_1.mark()
    if sq == sq_vex_near[0]:
        cw_2.mark()
    if sq == sq_vex_near[1]:
        cw_3.mark()
    if sq == sq_vex_far[0]:
        cw_4.mark()
    if sq == sq_vex_far[1]:
        cw_5.mark()
    if sq == sq_vex_far[2]:
        cw_6.mark()
    if sq == sq_vex_hill[0]:
        cw_7.mark()
    if sq == sq_vex_hill[1]:
        cw_8.mark()
    if sq == sq_cyclops_crush:
        cw_9.mark()
    if sq == sq_cyclops[0]:
        cw_10.mark()
    if sq == sq_cyclops[1]:
        cw_11.mark()
    if sq == sq_skiff_trench:
        cw_12.mark()
    if sq == sq_skiff_steps:
        cw_13.mark()
    if sq == sq_skiff_tank:
        cw_14.mark()
    if sq == sq_taken[0]:
        cw_15.mark()
    if sq == sq_taken[1]:
        cw_16.mark()
    if sq == sq_taken[2]:
        cw_17.mark()
    if sq == sq_taken[3]:
        cw_18.mark()
    if sq == sq_taken[4]:
        cw_19.mark()
    if sq == sq_taken[5]:
        cw_20.mark()
    if sq == sq_taken[6]:
        cw_21.mark()
    if sq == sq_taken[7]:
        cw_22.mark()
    if sq == sq_taken[8]:
        cw_23.mark()
    if sq == sq_taken[9]:
        cw_24.mark()
    if sq == sq_steps_drop[0]:
        cw_25.mark()
    if sq == sq_steps_drop[1]:
        cw_26.mark()
    if sq == sq_steps_drop[2]:
        cw_27.mark()
    if sq == sq_steps_drop[3]:
        cw_28.mark()
    if sq == sq_spider:
        cw_29.mark()
    if sq == sq_cave_captain:
        cw_30.mark()
    if sq == sq_cave_dreg0:
        cw_31.mark()
    if sq == sq_cave_dreg1:
        cw_32.mark()
    if sq == sq_cave_dreg2:
        cw_33.mark()
    pass

def squad_gone(sq):
    if sq == sq_vex_mid:
        return cw_0.gone(sq_vex_mid, "sq_vex_mid", false, "")
    if sq == sq_vex_sniper:
        return cw_1.gone(sq_vex_sniper, "sq_vex_sniper", false, "")
    if sq == sq_vex_near[0]:
        return cw_2.gone(sq_vex_near[0], "sq_vex_near[0]", false, "")
    if sq == sq_vex_near[1]:
        return cw_3.gone(sq_vex_near[1], "sq_vex_near[1]", false, "")
    if sq == sq_vex_far[0]:
        return cw_4.gone(sq_vex_far[0], "sq_vex_far[0]", false, "")
    if sq == sq_vex_far[1]:
        return cw_5.gone(sq_vex_far[1], "sq_vex_far[1]", false, "")
    if sq == sq_vex_far[2]:
        return cw_6.gone(sq_vex_far[2], "sq_vex_far[2]", false, "")
    if sq == sq_vex_hill[0]:
        return cw_7.gone(sq_vex_hill[0], "sq_vex_hill[0]", false, "")
    if sq == sq_vex_hill[1]:
        return cw_8.gone(sq_vex_hill[1], "sq_vex_hill[1]", false, "")
    if sq == sq_cyclops_crush:
        return cw_9.gone(sq_cyclops_crush, "sq_cyclops_crush", false, "")
    if sq == sq_cyclops[0]:
        return cw_10.gone(sq_cyclops[0], "sq_cyclops[0]", false, "")
    if sq == sq_cyclops[1]:
        return cw_11.gone(sq_cyclops[1], "sq_cyclops[1]", false, "")
    if sq == sq_skiff_trench:
        return cw_12.skip("sq_skiff_trench")
    if sq == sq_skiff_steps:
        return cw_13.skip("sq_skiff_steps")
    if sq == sq_skiff_tank:
        return cw_14.gone(sq_skiff_tank, "sq_skiff_tank", false, "")
    if sq == sq_taken[0]:
        return cw_15.gone(sq_taken[0], "sq_taken[0]", false, "")
    if sq == sq_taken[1]:
        return cw_16.gone(sq_taken[1], "sq_taken[1]", false, "")
    if sq == sq_taken[2]:
        return cw_17.gone(sq_taken[2], "sq_taken[2]", false, "")
    if sq == sq_taken[3]:
        return cw_18.gone(sq_taken[3], "sq_taken[3]", false, "")
    if sq == sq_taken[4]:
        return cw_19.gone(sq_taken[4], "sq_taken[4]", false, "")
    if sq == sq_taken[5]:
        return cw_20.gone(sq_taken[5], "sq_taken[5]", false, "")
    if sq == sq_taken[6]:
        return cw_21.gone(sq_taken[6], "sq_taken[6]", false, "")
    if sq == sq_taken[7]:
        return cw_22.gone(sq_taken[7], "sq_taken[7]", false, "")
    if sq == sq_taken[8]:
        return cw_23.gone(sq_taken[8], "sq_taken[8]", false, "")
    if sq == sq_taken[9]:
        return cw_24.gone(sq_taken[9], "sq_taken[9]", false, "")
    if sq == sq_steps_drop[0]:
        return cw_25.gone(sq_steps_drop[0], "sq_steps_drop[0]", false, "")
    if sq == sq_steps_drop[1]:
        return cw_26.gone(sq_steps_drop[1], "sq_steps_drop[1]", false, "")
    if sq == sq_steps_drop[2]:
        return cw_27.gone(sq_steps_drop[2], "sq_steps_drop[2]", false, "")
    if sq == sq_steps_drop[3]:
        return cw_28.gone(sq_steps_drop[3], "sq_steps_drop[3]", false, "")
    if sq == sq_spider:
        return cw_29.gone(sq_spider, "sq_spider", false, "")
    if sq == sq_cave_captain:
        return cw_30.gone(sq_cave_captain, "sq_cave_captain", false, "")
    if sq == sq_cave_dreg0:
        return cw_31.gone(sq_cave_dreg0, "sq_cave_dreg0", false, "")
    if sq == sq_cave_dreg1:
        return cw_32.gone(sq_cave_dreg1, "sq_cave_dreg1", false, "")
    if sq == sq_cave_dreg2:
        return cw_33.gone(sq_cave_dreg2, "sq_cave_dreg2", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_vex_mid, "sq_vex_mid", false, "") or held
        held = cw_1.observe(sq_vex_sniper, "sq_vex_sniper", false, "") or held
        held = cw_2.observe(sq_vex_near[0], "sq_vex_near[0]", false, "") or held
        held = cw_3.observe(sq_vex_near[1], "sq_vex_near[1]", false, "") or held
        held = cw_4.observe(sq_vex_far[0], "sq_vex_far[0]", false, "") or held
        held = cw_5.observe(sq_vex_far[1], "sq_vex_far[1]", false, "") or held
        held = cw_6.observe(sq_vex_far[2], "sq_vex_far[2]", false, "") or held
        held = cw_7.observe(sq_vex_hill[0], "sq_vex_hill[0]", false, "") or held
        held = cw_8.observe(sq_vex_hill[1], "sq_vex_hill[1]", false, "") or held
        held = cw_9.observe(sq_cyclops_crush, "sq_cyclops_crush", false, "") or held
        held = cw_10.observe(sq_cyclops[0], "sq_cyclops[0]", false, "") or held
        held = cw_11.observe(sq_cyclops[1], "sq_cyclops[1]", false, "") or held
        held = cw_14.observe(sq_skiff_tank, "sq_skiff_tank", false, "") or held
        held = cw_15.observe(sq_taken[0], "sq_taken[0]", false, "") or held
        held = cw_16.observe(sq_taken[1], "sq_taken[1]", false, "") or held
        held = cw_17.observe(sq_taken[2], "sq_taken[2]", false, "") or held
        held = cw_18.observe(sq_taken[3], "sq_taken[3]", false, "") or held
        held = cw_19.observe(sq_taken[4], "sq_taken[4]", false, "") or held
        held = cw_20.observe(sq_taken[5], "sq_taken[5]", false, "") or held
        held = cw_21.observe(sq_taken[6], "sq_taken[6]", false, "") or held
        held = cw_22.observe(sq_taken[7], "sq_taken[7]", false, "") or held
        held = cw_23.observe(sq_taken[8], "sq_taken[8]", false, "") or held
        held = cw_24.observe(sq_taken[9], "sq_taken[9]", false, "") or held
        held = cw_25.observe(sq_steps_drop[0], "sq_steps_drop[0]", false, "") or held
        held = cw_26.observe(sq_steps_drop[1], "sq_steps_drop[1]", false, "") or held
        held = cw_27.observe(sq_steps_drop[2], "sq_steps_drop[2]", false, "") or held
        held = cw_28.observe(sq_steps_drop[3], "sq_steps_drop[3]", false, "") or held
        held = cw_29.observe(sq_spider, "sq_spider", false, "") or held
        held = cw_30.observe(sq_cave_captain, "sq_cave_captain", false, "") or held
        held = cw_31.observe(sq_cave_dreg0, "sq_cave_dreg0", false, "") or held
        held = cw_32.observe(sq_cave_dreg1, "sq_cave_dreg1", false, "") or held
        held = cw_33.observe(sq_cave_dreg2, "sq_cave_dreg2", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_tracker: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending():
            if idle_after([sq_vex_mid, sq_vex_sniper, sq_vex_near[0], sq_vex_near[1], sq_vex_far[0], sq_vex_far[1], sq_vex_far[2], sq_vex_hill[0], sq_vex_hill[1], sq_cyclops_crush, sq_cyclops[0], sq_cyclops[1], sq_skiff_tank, sq_taken[0], sq_taken[1], sq_taken[2], sq_taken[3], sq_taken[4], sq_taken[5], sq_taken[6], sq_taken[7], sq_taken[8], sq_taken[9], sq_steps_drop[0], sq_steps_drop[1], sq_steps_drop[2], sq_steps_drop[3], sq_spider, sq_cave_captain, sq_cave_dreg0, sq_cave_dreg1, sq_cave_dreg2], []) > 0:
                cw_0.give_up("sq_vex_mid", sq_vex_mid, true)
                cw_1.give_up("sq_vex_sniper", sq_vex_sniper, false)
                cw_2.give_up("sq_vex_near[0]", sq_vex_near[0], false)
                cw_3.give_up("sq_vex_near[1]", sq_vex_near[1], false)
                cw_4.give_up("sq_vex_far[0]", sq_vex_far[0], false)
                cw_5.give_up("sq_vex_far[1]", sq_vex_far[1], false)
                cw_6.give_up("sq_vex_far[2]", sq_vex_far[2], false)
                cw_7.give_up("sq_vex_hill[0]", sq_vex_hill[0], true)
                cw_8.give_up("sq_vex_hill[1]", sq_vex_hill[1], true)
                cw_9.give_up("sq_cyclops_crush", sq_cyclops_crush, true)
                cw_10.give_up("sq_cyclops[0]", sq_cyclops[0], true)
                cw_11.give_up("sq_cyclops[1]", sq_cyclops[1], true)
                cw_14.give_up("sq_skiff_tank", sq_skiff_tank, true)
                cw_15.give_up("sq_taken[0]", sq_taken[0], true)
                cw_16.give_up("sq_taken[1]", sq_taken[1], false)
                cw_17.give_up("sq_taken[2]", sq_taken[2], false)
                cw_18.give_up("sq_taken[3]", sq_taken[3], false)
                cw_19.give_up("sq_taken[4]", sq_taken[4], false)
                cw_20.give_up("sq_taken[5]", sq_taken[5], false)
                cw_21.give_up("sq_taken[6]", sq_taken[6], true)
                cw_22.give_up("sq_taken[7]", sq_taken[7], true)
                cw_23.give_up("sq_taken[8]", sq_taken[8], false)
                cw_24.give_up("sq_taken[9]", sq_taken[9], true)
                cw_25.give_up("sq_steps_drop[0]", sq_steps_drop[0], false)
                cw_26.give_up("sq_steps_drop[1]", sq_steps_drop[1], false)
                cw_27.give_up("sq_steps_drop[2]", sq_steps_drop[2], true)
                cw_28.give_up("sq_steps_drop[3]", sq_steps_drop[3], false)
                cw_29.give_up("sq_spider", sq_spider, true)
                cw_30.give_up("sq_cave_captain", sq_cave_captain, true)
                cw_31.give_up("sq_cave_dreg0", sq_cave_dreg0, true)
                cw_32.give_up("sq_cave_dreg1", sq_cave_dreg1, true)
                cw_33.give_up("sq_cave_dreg2", sq_cave_dreg2, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_vex_mid:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_vex_hill[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_vex_hill[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cyclops_crush:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cyclops[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cyclops[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_skiff_tank:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken[6]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken[7]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken[9]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_steps_drop[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_spider:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_captain:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_dreg0:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_dreg1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_dreg2:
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
    if sq == sq_vex_mid:
        return cw_0.still_for()
    if sq == sq_vex_sniper:
        return cw_1.still_for()
    if sq == sq_vex_near[0]:
        return cw_2.still_for()
    if sq == sq_vex_near[1]:
        return cw_3.still_for()
    if sq == sq_vex_far[0]:
        return cw_4.still_for()
    if sq == sq_vex_far[1]:
        return cw_5.still_for()
    if sq == sq_vex_far[2]:
        return cw_6.still_for()
    if sq == sq_vex_hill[0]:
        return cw_7.still_for()
    if sq == sq_vex_hill[1]:
        return cw_8.still_for()
    if sq == sq_cyclops_crush:
        return cw_9.still_for()
    if sq == sq_cyclops[0]:
        return cw_10.still_for()
    if sq == sq_cyclops[1]:
        return cw_11.still_for()
    if sq == sq_skiff_tank:
        return cw_14.still_for()
    if sq == sq_taken[0]:
        return cw_15.still_for()
    if sq == sq_taken[1]:
        return cw_16.still_for()
    if sq == sq_taken[2]:
        return cw_17.still_for()
    if sq == sq_taken[3]:
        return cw_18.still_for()
    if sq == sq_taken[4]:
        return cw_19.still_for()
    if sq == sq_taken[5]:
        return cw_20.still_for()
    if sq == sq_taken[6]:
        return cw_21.still_for()
    if sq == sq_taken[7]:
        return cw_22.still_for()
    if sq == sq_taken[8]:
        return cw_23.still_for()
    if sq == sq_taken[9]:
        return cw_24.still_for()
    if sq == sq_steps_drop[0]:
        return cw_25.still_for()
    if sq == sq_steps_drop[1]:
        return cw_26.still_for()
    if sq == sq_steps_drop[2]:
        return cw_27.still_for()
    if sq == sq_steps_drop[3]:
        return cw_28.still_for()
    if sq == sq_spider:
        return cw_29.still_for()
    if sq == sq_cave_captain:
        return cw_30.still_for()
    if sq == sq_cave_dreg0:
        return cw_31.still_for()
    if sq == sq_cave_dreg1:
        return cw_32.still_for()
    if sq == sq_cave_dreg2:
        return cw_33.still_for()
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

def begin_approach():
    # Armed before anything waits on it: nothing else resets this trigger, and a trigger nobody armed is never reported (ours).
    pt_gate.reset()
    sc_approach.wake()

# The Vex first; the cyclopes when the party reaches the lower steps; the Taken,
# the step drops and the skiffs at the upper steps; the spider tank and the cave
# at the cave approach.
script sc_approach():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_trigger_lower_steps.reset()
    pt_trigger_upper_steps.reset()
    pt_cave_approach.reset()
    fight([sq_vex_mid, sq_vex_sniper], [sq_vex_near, sq_vex_far, sq_vex_hill])
    sleep_until(pt_trigger_lower_steps.is_triggered())
    fight([sq_cyclops_crush], [sq_cyclops])
    sleep_until(pt_trigger_upper_steps.is_triggered())
    fight([sq_skiff_trench, sq_skiff_steps, sq_skiff_tank], [sq_taken, sq_steps_drop])
    sleep_until(pt_cave_approach.is_triggered())
    place_squads([sq_spider, sq_cave_captain, sq_cave_dreg0, sq_cave_dreg1, sq_cave_dreg2], [])
    wait_fall(sq_spider__tank)
    wait_fall(sq_cave_captain__captain)
    sleep_until(squads_dead([sq_spider, sq_cave_captain, sq_cave_dreg0, sq_cave_dreg1, sq_cave_dreg2], []))
    approach_done = true

def approach_cleared():
    return approach_done

def at_gate():
    return pt_gate.is_triggered()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    vex_mega_warpgate.warpgate_large_animated.create()

@startup()
script sc_area():
    make_area()

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_oath\strike_oath\enc_oath_bunker.es
#
# The bunker: the encounter of phase_hubbunker and phase_midboss, in the bundle enc_oath_bunker
# (slice set 32). The Fallen outside the bunker, inside it and in its left and right halls (with a
# melee squad and two snipers), the captain mid-boss with his adds, and the Hive set of all of
# these (the _b squads, a wizard mid-boss and boomers), which is not written. Authored from the
# row names; the order, and which halls come after which, are ours. The nanite colonies and
# tripwires are made by objects.mjs. Not written: the bone traps, the three seraph turrets, the
# doors (devices) and their monitors except the inner door's, the punisher and the blocker, the
# ammo drops, the AI objectives and squad groups (the rows list no children).

@activity_bundle("enc_oath_bunker")
bool outside_done = false
bool inside_done = false
bool midboss_done = false
trigger_volume tv_inleft_ambush
player_trigger pt_inleft_ambush bind(tv_inleft_ambush)
trigger_volume tv_inright_ambush
player_trigger pt_inright_ambush bind(tv_inright_ambush)
player_monitor pm_inner_door
squad_member sq_oath_midboss__captain
squad sq_oath_outside
squad sq_oath_outside_1
squad sq_oath_outside_2
squad sq_oath_outside_3
squad sq_oath_outside_4
squad sq_oath_outside_5
squad sq_oath_inside
squad sq_oath_inside_1
squad sq_oath_inside_2
squad sq_oath_inleft
squad sq_oath_inleft_1
squad sq_oath_inleft_2
squad sq_oath_inleft_3
squad sq_oath_inleft_melee
squad sq_oath_inright
squad sq_oath_inright_1
squad sq_oath_inright_2
squad sq_oath_inright_sniper
squad sq_oath_inright_sniper_1
squad sq_oath_midboss
squad sq_oath_midadds
squad sq_oath_midadds_1
squad sq_oath_midadds_2
strike_oath_squadwait cw_0
strike_oath_squadwait cw_1
strike_oath_squadwait cw_2
strike_oath_squadwait cw_3
strike_oath_squadwait cw_4
strike_oath_squadwait cw_5
strike_oath_squadwait cw_6
strike_oath_squadwait cw_7
strike_oath_squadwait cw_8
strike_oath_squadwait cw_9
strike_oath_squadwait cw_10
strike_oath_squadwait cw_11
strike_oath_squadwait cw_12
strike_oath_squadwait cw_13
strike_oath_squadwait cw_14
strike_oath_squadwait cw_15
strike_oath_squadwait cw_16
strike_oath_squadwait cw_17
strike_oath_squadwait cw_18
strike_oath_squadwait cw_19
strike_oath_squadwait cw_20
strike_oath_squadwait cw_21
static_array<strike_oath_area_o_siva_tendril_cloud, 3> nanite_colony_a
static_array<strike_oath_area_o_siva_tendril_cloud, 3> nanite_colony_b
static_array<strike_oath_area_o_siva_tendril_cloud, 3> nanite_colony_c
static_array<object, 10> oath_bunker_tripwire

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_oath_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_oath_outside:
        cw_0.mark()
    if sq == sq_oath_outside_1:
        cw_1.mark()
    if sq == sq_oath_outside_2:
        cw_2.mark()
    if sq == sq_oath_outside_3:
        cw_3.mark()
    if sq == sq_oath_outside_4:
        cw_4.mark()
    if sq == sq_oath_outside_5:
        cw_5.mark()
    if sq == sq_oath_inside:
        cw_6.mark()
    if sq == sq_oath_inside_1:
        cw_7.mark()
    if sq == sq_oath_inside_2:
        cw_8.mark()
    if sq == sq_oath_inleft:
        cw_9.mark()
    if sq == sq_oath_inleft_1:
        cw_10.mark()
    if sq == sq_oath_inleft_2:
        cw_11.mark()
    if sq == sq_oath_inleft_3:
        cw_12.mark()
    if sq == sq_oath_inleft_melee:
        cw_13.mark()
    if sq == sq_oath_inright:
        cw_14.mark()
    if sq == sq_oath_inright_1:
        cw_15.mark()
    if sq == sq_oath_inright_2:
        cw_16.mark()
    if sq == sq_oath_inright_sniper:
        cw_17.mark()
    if sq == sq_oath_inright_sniper_1:
        cw_18.mark()
    if sq == sq_oath_midadds:
        cw_19.mark()
    if sq == sq_oath_midadds_1:
        cw_20.mark()
    if sq == sq_oath_midadds_2:
        cw_21.mark()
    pass

def squad_gone(sq):
    if sq == sq_oath_outside:
        return cw_0.gone(sq_oath_outside, "sq_oath_outside", false, "")
    if sq == sq_oath_outside_1:
        return cw_1.gone(sq_oath_outside_1, "sq_oath_outside_1", false, "")
    if sq == sq_oath_outside_2:
        return cw_2.gone(sq_oath_outside_2, "sq_oath_outside_2", false, "")
    if sq == sq_oath_outside_3:
        return cw_3.gone(sq_oath_outside_3, "sq_oath_outside_3", false, "")
    if sq == sq_oath_outside_4:
        return cw_4.gone(sq_oath_outside_4, "sq_oath_outside_4", false, "")
    if sq == sq_oath_outside_5:
        return cw_5.gone(sq_oath_outside_5, "sq_oath_outside_5", false, "")
    if sq == sq_oath_inside:
        return cw_6.gone(sq_oath_inside, "sq_oath_inside", false, "")
    if sq == sq_oath_inside_1:
        return cw_7.gone(sq_oath_inside_1, "sq_oath_inside_1", false, "")
    if sq == sq_oath_inside_2:
        return cw_8.gone(sq_oath_inside_2, "sq_oath_inside_2", false, "")
    if sq == sq_oath_inleft:
        return cw_9.gone(sq_oath_inleft, "sq_oath_inleft", false, "")
    if sq == sq_oath_inleft_1:
        return cw_10.gone(sq_oath_inleft_1, "sq_oath_inleft_1", false, "")
    if sq == sq_oath_inleft_2:
        return cw_11.gone(sq_oath_inleft_2, "sq_oath_inleft_2", false, "")
    if sq == sq_oath_inleft_3:
        return cw_12.gone(sq_oath_inleft_3, "sq_oath_inleft_3", false, "")
    if sq == sq_oath_inleft_melee:
        return cw_13.gone(sq_oath_inleft_melee, "sq_oath_inleft_melee", false, "")
    if sq == sq_oath_inright:
        return cw_14.gone(sq_oath_inright, "sq_oath_inright", false, "")
    if sq == sq_oath_inright_1:
        return cw_15.gone(sq_oath_inright_1, "sq_oath_inright_1", false, "")
    if sq == sq_oath_inright_2:
        return cw_16.gone(sq_oath_inright_2, "sq_oath_inright_2", false, "")
    if sq == sq_oath_inright_sniper:
        return cw_17.gone(sq_oath_inright_sniper, "sq_oath_inright_sniper", false, "")
    if sq == sq_oath_inright_sniper_1:
        return cw_18.gone(sq_oath_inright_sniper_1, "sq_oath_inright_sniper_1", false, "")
    if sq == sq_oath_midadds:
        return cw_19.gone(sq_oath_midadds, "sq_oath_midadds", false, "")
    if sq == sq_oath_midadds_1:
        return cw_20.gone(sq_oath_midadds_1, "sq_oath_midadds_1", false, "")
    if sq == sq_oath_midadds_2:
        return cw_21.gone(sq_oath_midadds_2, "sq_oath_midadds_2", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_oath_outside, "sq_oath_outside", false, "") or held
        held = cw_1.observe(sq_oath_outside_1, "sq_oath_outside_1", false, "") or held
        held = cw_2.observe(sq_oath_outside_2, "sq_oath_outside_2", false, "") or held
        held = cw_3.observe(sq_oath_outside_3, "sq_oath_outside_3", false, "") or held
        held = cw_4.observe(sq_oath_outside_4, "sq_oath_outside_4", false, "") or held
        held = cw_5.observe(sq_oath_outside_5, "sq_oath_outside_5", false, "") or held
        held = cw_6.observe(sq_oath_inside, "sq_oath_inside", false, "") or held
        held = cw_7.observe(sq_oath_inside_1, "sq_oath_inside_1", false, "") or held
        held = cw_8.observe(sq_oath_inside_2, "sq_oath_inside_2", false, "") or held
        held = cw_9.observe(sq_oath_inleft, "sq_oath_inleft", false, "") or held
        held = cw_10.observe(sq_oath_inleft_1, "sq_oath_inleft_1", false, "") or held
        held = cw_11.observe(sq_oath_inleft_2, "sq_oath_inleft_2", false, "") or held
        held = cw_12.observe(sq_oath_inleft_3, "sq_oath_inleft_3", false, "") or held
        held = cw_13.observe(sq_oath_inleft_melee, "sq_oath_inleft_melee", false, "") or held
        held = cw_14.observe(sq_oath_inright, "sq_oath_inright", false, "") or held
        held = cw_15.observe(sq_oath_inright_1, "sq_oath_inright_1", false, "") or held
        held = cw_16.observe(sq_oath_inright_2, "sq_oath_inright_2", false, "") or held
        held = cw_17.observe(sq_oath_inright_sniper, "sq_oath_inright_sniper", false, "") or held
        held = cw_18.observe(sq_oath_inright_sniper_1, "sq_oath_inright_sniper_1", false, "") or held
        held = cw_19.observe(sq_oath_midadds, "sq_oath_midadds", false, "") or held
        held = cw_20.observe(sq_oath_midadds_1, "sq_oath_midadds_1", false, "") or held
        held = cw_21.observe(sq_oath_midadds_2, "sq_oath_midadds_2", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_oath: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending():
            if idle_after([sq_oath_outside, sq_oath_outside_1, sq_oath_outside_2, sq_oath_outside_3, sq_oath_outside_4, sq_oath_outside_5, sq_oath_inside, sq_oath_inside_1, sq_oath_inside_2, sq_oath_inleft, sq_oath_inleft_1, sq_oath_inleft_2, sq_oath_inleft_3, sq_oath_inleft_melee, sq_oath_inright, sq_oath_inright_1, sq_oath_inright_2, sq_oath_inright_sniper, sq_oath_inright_sniper_1, sq_oath_midadds, sq_oath_midadds_1, sq_oath_midadds_2], []) > 0:
                cw_0.give_up("sq_oath_outside", sq_oath_outside, true)
                cw_1.give_up("sq_oath_outside_1", sq_oath_outside_1, false)
                cw_2.give_up("sq_oath_outside_2", sq_oath_outside_2, true)
                cw_3.give_up("sq_oath_outside_3", sq_oath_outside_3, false)
                cw_4.give_up("sq_oath_outside_4", sq_oath_outside_4, true)
                cw_5.give_up("sq_oath_outside_5", sq_oath_outside_5, true)
                cw_6.give_up("sq_oath_inside", sq_oath_inside, true)
                cw_7.give_up("sq_oath_inside_1", sq_oath_inside_1, true)
                cw_8.give_up("sq_oath_inside_2", sq_oath_inside_2, true)
                cw_9.give_up("sq_oath_inleft", sq_oath_inleft, false)
                cw_10.give_up("sq_oath_inleft_1", sq_oath_inleft_1, true)
                cw_11.give_up("sq_oath_inleft_2", sq_oath_inleft_2, false)
                cw_12.give_up("sq_oath_inleft_3", sq_oath_inleft_3, true)
                cw_13.give_up("sq_oath_inleft_melee", sq_oath_inleft_melee, true)
                cw_14.give_up("sq_oath_inright", sq_oath_inright, false)
                cw_15.give_up("sq_oath_inright_1", sq_oath_inright_1, false)
                cw_16.give_up("sq_oath_inright_2", sq_oath_inright_2, false)
                cw_17.give_up("sq_oath_inright_sniper", sq_oath_inright_sniper, false)
                cw_18.give_up("sq_oath_inright_sniper_1", sq_oath_inright_sniper_1, false)
                cw_19.give_up("sq_oath_midadds", sq_oath_midadds, true)
                cw_20.give_up("sq_oath_midadds_1", sq_oath_midadds_1, false)
                cw_21.give_up("sq_oath_midadds_2", sq_oath_midadds_2, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_oath_outside:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_outside_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_outside_4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_outside_5:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_inside:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_inside_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_inside_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_inleft_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_inleft_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_inleft_melee:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_midadds:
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
    if sq == sq_oath_outside:
        return cw_0.still_for()
    if sq == sq_oath_outside_1:
        return cw_1.still_for()
    if sq == sq_oath_outside_2:
        return cw_2.still_for()
    if sq == sq_oath_outside_3:
        return cw_3.still_for()
    if sq == sq_oath_outside_4:
        return cw_4.still_for()
    if sq == sq_oath_outside_5:
        return cw_5.still_for()
    if sq == sq_oath_inside:
        return cw_6.still_for()
    if sq == sq_oath_inside_1:
        return cw_7.still_for()
    if sq == sq_oath_inside_2:
        return cw_8.still_for()
    if sq == sq_oath_inleft:
        return cw_9.still_for()
    if sq == sq_oath_inleft_1:
        return cw_10.still_for()
    if sq == sq_oath_inleft_2:
        return cw_11.still_for()
    if sq == sq_oath_inleft_3:
        return cw_12.still_for()
    if sq == sq_oath_inleft_melee:
        return cw_13.still_for()
    if sq == sq_oath_inright:
        return cw_14.still_for()
    if sq == sq_oath_inright_1:
        return cw_15.still_for()
    if sq == sq_oath_inright_2:
        return cw_16.still_for()
    if sq == sq_oath_inright_sniper:
        return cw_17.still_for()
    if sq == sq_oath_inright_sniper_1:
        return cw_18.still_for()
    if sq == sq_oath_midadds:
        return cw_19.still_for()
    if sq == sq_oath_midadds_1:
        return cw_20.still_for()
    if sq == sq_oath_midadds_2:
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

def begin_outside():
    sc_outside.wake()

script sc_outside():
    fight([sq_oath_outside, sq_oath_outside_1, sq_oath_outside_2, sq_oath_outside_3, sq_oath_outside_4, sq_oath_outside_5], [])
    outside_done = true

def outside_cleared():
    return outside_done

def begin_inside():
    sc_inside.wake()

# The inside first, then the left hall at its ambush volume and the right hall
# at its own.
script sc_inside():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_inleft_ambush.reset()
    pt_inright_ambush.reset()
    fight([sq_oath_inside, sq_oath_inside_1, sq_oath_inside_2], [])
    sleep_until(pt_inleft_ambush.is_triggered())
    fight([sq_oath_inleft, sq_oath_inleft_1, sq_oath_inleft_2, sq_oath_inleft_3, sq_oath_inleft_melee], [])
    sleep_until(pt_inright_ambush.is_triggered())
    fight([sq_oath_inright, sq_oath_inright_1, sq_oath_inright_2, sq_oath_inright_sniper, sq_oath_inright_sniper_1], [])
    inside_done = true

def inside_cleared():
    return inside_done

def at_inner_door():
    return pm_inner_door.test_any_inside()

def begin_midboss():
    sc_midboss.wake()

script sc_midboss():
    place_squads([sq_oath_midboss, sq_oath_midadds, sq_oath_midadds_1, sq_oath_midadds_2], [])
    wait_fall(sq_oath_midboss__captain)
    sleep_until(squads_dead([sq_oath_midadds, sq_oath_midadds_1, sq_oath_midadds_2], []))
    midboss_done = true

def midboss_cleared():
    return midboss_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_oath_outside.area_entered()

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_oath_outside.area_passed()

# objects of the area: the rows are the content's, the step they are placed in is ours
def place_area_2():
    nanite_colony_a[0].o_siva_tendril_cloud.create()
    nanite_colony_a[1].o_siva_tendril_cloud.create()
    nanite_colony_a[2].o_siva_tendril_cloud.create()
    nanite_colony_b[0].o_siva_tendril_cloud.create()
    nanite_colony_b[1].o_siva_tendril_cloud.create()
    nanite_colony_b[2].o_siva_tendril_cloud.create()
    nanite_colony_c[0].o_siva_tendril_cloud.create()
    nanite_colony_c[1].o_siva_tendril_cloud.create()
    nanite_colony_c[2].o_siva_tendril_cloud.create()
    oath_bunker_tripwire[0].create()
    oath_bunker_tripwire[1].create()
    oath_bunker_tripwire[2].create()
    oath_bunker_tripwire[3].create()
    oath_bunker_tripwire[4].create()
    oath_bunker_tripwire[5].create()
    oath_bunker_tripwire[6].create()
    oath_bunker_tripwire[7].create()
    oath_bunker_tripwire[8].create()
    oath_bunker_tripwire[9].create()

# objects of the area: all reported destroyed by the client
def targets_gone_2():
    if nanite_colony_a[0].o_siva_tendril_cloud.is_alive():
        return false
    if nanite_colony_a[1].o_siva_tendril_cloud.is_alive():
        return false
    if nanite_colony_a[2].o_siva_tendril_cloud.is_alive():
        return false
    if nanite_colony_b[0].o_siva_tendril_cloud.is_alive():
        return false
    if nanite_colony_b[1].o_siva_tendril_cloud.is_alive():
        return false
    if nanite_colony_b[2].o_siva_tendril_cloud.is_alive():
        return false
    if nanite_colony_c[0].o_siva_tendril_cloud.is_alive():
        return false
    if nanite_colony_c[1].o_siva_tendril_cloud.is_alive():
        return false
    if nanite_colony_c[2].o_siva_tendril_cloud.is_alive():
        return false
    return true

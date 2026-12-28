# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_tracker\strike_tracker\strike_tracker_southerntides.es
#
# The campus gates (d_door, devices): one run of the live capture opens the first right after the
# charge is picked up, the second right after a delivery at one of the first four points and the
# third right after a delivery at one of the second four, as the next objective is announced
# (capture). Ours: the second opens at the first delivery of the first set and the third once all
# are delivered. The Southern Tides: the encounter of gates_southerntides_phase, in the bundle
# strike_tracker_southerntides (slice set 168). The campus squads with their drops and snipers and
# the campus skiff, the charge zone's guards, Fallen and extras and the three charge skiffs, the
# timotaurs and the wanderer, and the three carry prefabs (the charge, then two sets of four
# delivery points). Authored from the row names; the order is ours. The campus, charge-zone and
# extras squads exist in three variants (no suffix or _fallen, _vex and _taken): the Fallen set is
# placed and the other two are not written (which one a run uses is not in the rows). Not written:
# the Vex clouds, the warpgates, the Blight prefabs, the polyps, the ammo drops, the monitors, the
# firing areas and squad groups (the rows list no children).

@activity_bundle("strike_tracker_southerntides")
bool charge_done = false
static_array<device, 3> d_door
static_array<squad, 5> sq_campus
squad sq_skiff_campus
static_array<squad, 5> sq_campus_drop
static_array<squad, 4> sq_campus_sniper
static_array<squad, 5> sq_charge_guard
static_array<squad, 12> sq_charge_zone_fallen
static_array<squad, 3> sq_extras_fallen
squad sq_skiff_charge0
squad sq_skiff_charge1
squad sq_skiff_charge2
static_array<squad, 3> sq_timotaur
squad sq_wanderer
strike_tracker_carry pf_carry_object0
static_array<strike_tracker_carry, 4> pf_carry_object1
static_array<strike_tracker_carry, 4> pf_carry_object2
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
strike_tracker_squadwait cw_34
strike_tracker_squadwait cw_35
strike_tracker_squadwait cw_36
strike_tracker_squadwait cw_37
strike_tracker_squadwait cw_38
strike_tracker_squadwait cw_39
strike_tracker_squadwait cw_40
strike_tracker_squadwait cw_41

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_tracker_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_skiff_campus:
        cw_0.mark()
    if sq == sq_campus[0]:
        cw_1.mark()
    if sq == sq_campus[1]:
        cw_2.mark()
    if sq == sq_campus[2]:
        cw_3.mark()
    if sq == sq_campus[3]:
        cw_4.mark()
    if sq == sq_campus[4]:
        cw_5.mark()
    if sq == sq_campus_drop[0]:
        cw_6.mark()
    if sq == sq_campus_drop[1]:
        cw_7.mark()
    if sq == sq_campus_drop[2]:
        cw_8.mark()
    if sq == sq_campus_drop[3]:
        cw_9.mark()
    if sq == sq_campus_drop[4]:
        cw_10.mark()
    if sq == sq_campus_sniper[0]:
        cw_11.mark()
    if sq == sq_campus_sniper[1]:
        cw_12.mark()
    if sq == sq_campus_sniper[2]:
        cw_13.mark()
    if sq == sq_campus_sniper[3]:
        cw_14.mark()
    if sq == sq_charge_guard[0]:
        cw_15.mark()
    if sq == sq_charge_guard[1]:
        cw_16.mark()
    if sq == sq_charge_guard[2]:
        cw_17.mark()
    if sq == sq_charge_guard[3]:
        cw_18.mark()
    if sq == sq_charge_guard[4]:
        cw_19.mark()
    if sq == sq_charge_zone_fallen[0]:
        cw_20.mark()
    if sq == sq_charge_zone_fallen[1]:
        cw_21.mark()
    if sq == sq_charge_zone_fallen[2]:
        cw_22.mark()
    if sq == sq_charge_zone_fallen[3]:
        cw_23.mark()
    if sq == sq_charge_zone_fallen[4]:
        cw_24.mark()
    if sq == sq_charge_zone_fallen[5]:
        cw_25.mark()
    if sq == sq_charge_zone_fallen[6]:
        cw_26.mark()
    if sq == sq_charge_zone_fallen[7]:
        cw_27.mark()
    if sq == sq_charge_zone_fallen[8]:
        cw_28.mark()
    if sq == sq_charge_zone_fallen[9]:
        cw_29.mark()
    if sq == sq_charge_zone_fallen[10]:
        cw_30.mark()
    if sq == sq_charge_zone_fallen[11]:
        cw_31.mark()
    if sq == sq_skiff_charge0:
        cw_32.mark()
    if sq == sq_skiff_charge1:
        cw_33.mark()
    if sq == sq_skiff_charge2:
        cw_34.mark()
    if sq == sq_extras_fallen[0]:
        cw_35.mark()
    if sq == sq_extras_fallen[1]:
        cw_36.mark()
    if sq == sq_extras_fallen[2]:
        cw_37.mark()
    if sq == sq_wanderer:
        cw_38.mark()
    if sq == sq_timotaur[0]:
        cw_39.mark()
    if sq == sq_timotaur[1]:
        cw_40.mark()
    if sq == sq_timotaur[2]:
        cw_41.mark()
    pass

def squad_gone(sq):
    if sq == sq_skiff_campus:
        return cw_0.skip("sq_skiff_campus")
    if sq == sq_campus[0]:
        return cw_1.gone(sq_campus[0], "sq_campus[0]", false, "")
    if sq == sq_campus[1]:
        return cw_2.gone(sq_campus[1], "sq_campus[1]", false, "")
    if sq == sq_campus[2]:
        return cw_3.gone(sq_campus[2], "sq_campus[2]", false, "")
    if sq == sq_campus[3]:
        return cw_4.gone(sq_campus[3], "sq_campus[3]", false, "")
    if sq == sq_campus[4]:
        return cw_5.gone(sq_campus[4], "sq_campus[4]", false, "")
    if sq == sq_campus_drop[0]:
        return cw_6.gone(sq_campus_drop[0], "sq_campus_drop[0]", false, "")
    if sq == sq_campus_drop[1]:
        return cw_7.gone(sq_campus_drop[1], "sq_campus_drop[1]", false, "")
    if sq == sq_campus_drop[2]:
        return cw_8.gone(sq_campus_drop[2], "sq_campus_drop[2]", false, "")
    if sq == sq_campus_drop[3]:
        return cw_9.gone(sq_campus_drop[3], "sq_campus_drop[3]", false, "")
    if sq == sq_campus_drop[4]:
        return cw_10.gone(sq_campus_drop[4], "sq_campus_drop[4]", false, "")
    if sq == sq_campus_sniper[0]:
        return cw_11.gone(sq_campus_sniper[0], "sq_campus_sniper[0]", false, "")
    if sq == sq_campus_sniper[1]:
        return cw_12.gone(sq_campus_sniper[1], "sq_campus_sniper[1]", false, "")
    if sq == sq_campus_sniper[2]:
        return cw_13.gone(sq_campus_sniper[2], "sq_campus_sniper[2]", false, "")
    if sq == sq_campus_sniper[3]:
        return cw_14.gone(sq_campus_sniper[3], "sq_campus_sniper[3]", false, "")
    if sq == sq_charge_guard[0]:
        return cw_15.gone(sq_charge_guard[0], "sq_charge_guard[0]", false, "")
    if sq == sq_charge_guard[1]:
        return cw_16.gone(sq_charge_guard[1], "sq_charge_guard[1]", false, "")
    if sq == sq_charge_guard[2]:
        return cw_17.gone(sq_charge_guard[2], "sq_charge_guard[2]", false, "")
    if sq == sq_charge_guard[3]:
        return cw_18.gone(sq_charge_guard[3], "sq_charge_guard[3]", false, "")
    if sq == sq_charge_guard[4]:
        return cw_19.gone(sq_charge_guard[4], "sq_charge_guard[4]", false, "")
    if sq == sq_charge_zone_fallen[0]:
        return cw_20.gone(sq_charge_zone_fallen[0], "sq_charge_zone_fallen[0]", false, "")
    if sq == sq_charge_zone_fallen[1]:
        return cw_21.gone(sq_charge_zone_fallen[1], "sq_charge_zone_fallen[1]", false, "")
    if sq == sq_charge_zone_fallen[2]:
        return cw_22.gone(sq_charge_zone_fallen[2], "sq_charge_zone_fallen[2]", false, "")
    if sq == sq_charge_zone_fallen[3]:
        return cw_23.gone(sq_charge_zone_fallen[3], "sq_charge_zone_fallen[3]", false, "")
    if sq == sq_charge_zone_fallen[4]:
        return cw_24.gone(sq_charge_zone_fallen[4], "sq_charge_zone_fallen[4]", false, "")
    if sq == sq_charge_zone_fallen[5]:
        return cw_25.gone(sq_charge_zone_fallen[5], "sq_charge_zone_fallen[5]", false, "")
    if sq == sq_charge_zone_fallen[6]:
        return cw_26.gone(sq_charge_zone_fallen[6], "sq_charge_zone_fallen[6]", false, "")
    if sq == sq_charge_zone_fallen[7]:
        return cw_27.gone(sq_charge_zone_fallen[7], "sq_charge_zone_fallen[7]", false, "")
    if sq == sq_charge_zone_fallen[8]:
        return cw_28.gone(sq_charge_zone_fallen[8], "sq_charge_zone_fallen[8]", false, "")
    if sq == sq_charge_zone_fallen[9]:
        return cw_29.gone(sq_charge_zone_fallen[9], "sq_charge_zone_fallen[9]", false, "")
    if sq == sq_charge_zone_fallen[10]:
        return cw_30.gone(sq_charge_zone_fallen[10], "sq_charge_zone_fallen[10]", false, "")
    if sq == sq_charge_zone_fallen[11]:
        return cw_31.gone(sq_charge_zone_fallen[11], "sq_charge_zone_fallen[11]", false, "")
    if sq == sq_skiff_charge0:
        return cw_32.skip("sq_skiff_charge0")
    if sq == sq_skiff_charge1:
        return cw_33.skip("sq_skiff_charge1")
    if sq == sq_skiff_charge2:
        return cw_34.skip("sq_skiff_charge2")
    if sq == sq_extras_fallen[0]:
        return cw_35.gone(sq_extras_fallen[0], "sq_extras_fallen[0]", false, "")
    if sq == sq_extras_fallen[1]:
        return cw_36.gone(sq_extras_fallen[1], "sq_extras_fallen[1]", false, "")
    if sq == sq_extras_fallen[2]:
        return cw_37.gone(sq_extras_fallen[2], "sq_extras_fallen[2]", false, "")
    if sq == sq_wanderer:
        return cw_38.gone(sq_wanderer, "sq_wanderer", false, "")
    if sq == sq_timotaur[0]:
        return cw_39.gone(sq_timotaur[0], "sq_timotaur[0]", false, "")
    if sq == sq_timotaur[1]:
        return cw_40.gone(sq_timotaur[1], "sq_timotaur[1]", false, "")
    if sq == sq_timotaur[2]:
        return cw_41.gone(sq_timotaur[2], "sq_timotaur[2]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_1.observe(sq_campus[0], "sq_campus[0]", false, "") or held
        held = cw_2.observe(sq_campus[1], "sq_campus[1]", false, "") or held
        held = cw_3.observe(sq_campus[2], "sq_campus[2]", false, "") or held
        held = cw_4.observe(sq_campus[3], "sq_campus[3]", false, "") or held
        held = cw_5.observe(sq_campus[4], "sq_campus[4]", false, "") or held
        held = cw_6.observe(sq_campus_drop[0], "sq_campus_drop[0]", false, "") or held
        held = cw_7.observe(sq_campus_drop[1], "sq_campus_drop[1]", false, "") or held
        held = cw_8.observe(sq_campus_drop[2], "sq_campus_drop[2]", false, "") or held
        held = cw_9.observe(sq_campus_drop[3], "sq_campus_drop[3]", false, "") or held
        held = cw_10.observe(sq_campus_drop[4], "sq_campus_drop[4]", false, "") or held
        held = cw_11.observe(sq_campus_sniper[0], "sq_campus_sniper[0]", false, "") or held
        held = cw_12.observe(sq_campus_sniper[1], "sq_campus_sniper[1]", false, "") or held
        held = cw_13.observe(sq_campus_sniper[2], "sq_campus_sniper[2]", false, "") or held
        held = cw_14.observe(sq_campus_sniper[3], "sq_campus_sniper[3]", false, "") or held
        held = cw_15.observe(sq_charge_guard[0], "sq_charge_guard[0]", false, "") or held
        held = cw_16.observe(sq_charge_guard[1], "sq_charge_guard[1]", false, "") or held
        held = cw_17.observe(sq_charge_guard[2], "sq_charge_guard[2]", false, "") or held
        held = cw_18.observe(sq_charge_guard[3], "sq_charge_guard[3]", false, "") or held
        held = cw_19.observe(sq_charge_guard[4], "sq_charge_guard[4]", false, "") or held
        held = cw_20.observe(sq_charge_zone_fallen[0], "sq_charge_zone_fallen[0]", false, "") or held
        held = cw_21.observe(sq_charge_zone_fallen[1], "sq_charge_zone_fallen[1]", false, "") or held
        held = cw_22.observe(sq_charge_zone_fallen[2], "sq_charge_zone_fallen[2]", false, "") or held
        held = cw_23.observe(sq_charge_zone_fallen[3], "sq_charge_zone_fallen[3]", false, "") or held
        held = cw_24.observe(sq_charge_zone_fallen[4], "sq_charge_zone_fallen[4]", false, "") or held
        held = cw_25.observe(sq_charge_zone_fallen[5], "sq_charge_zone_fallen[5]", false, "") or held
        held = cw_26.observe(sq_charge_zone_fallen[6], "sq_charge_zone_fallen[6]", false, "") or held
        held = cw_27.observe(sq_charge_zone_fallen[7], "sq_charge_zone_fallen[7]", false, "") or held
        held = cw_28.observe(sq_charge_zone_fallen[8], "sq_charge_zone_fallen[8]", false, "") or held
        held = cw_29.observe(sq_charge_zone_fallen[9], "sq_charge_zone_fallen[9]", false, "") or held
        held = cw_30.observe(sq_charge_zone_fallen[10], "sq_charge_zone_fallen[10]", false, "") or held
        held = cw_31.observe(sq_charge_zone_fallen[11], "sq_charge_zone_fallen[11]", false, "") or held
        held = cw_35.observe(sq_extras_fallen[0], "sq_extras_fallen[0]", false, "") or held
        held = cw_36.observe(sq_extras_fallen[1], "sq_extras_fallen[1]", false, "") or held
        held = cw_37.observe(sq_extras_fallen[2], "sq_extras_fallen[2]", false, "") or held
        held = cw_38.observe(sq_wanderer, "sq_wanderer", false, "") or held
        held = cw_39.observe(sq_timotaur[0], "sq_timotaur[0]", false, "") or held
        held = cw_40.observe(sq_timotaur[1], "sq_timotaur[1]", false, "") or held
        held = cw_41.observe(sq_timotaur[2], "sq_timotaur[2]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_tracker: no squad report from the game yet in this world: waits hold")
        if cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_35.pending() or cw_36.pending() or cw_37.pending() or cw_38.pending() or cw_39.pending() or cw_40.pending() or cw_41.pending():
            if idle_after([sq_campus[0], sq_campus[1], sq_campus[2], sq_campus[3], sq_campus[4], sq_campus_drop[0], sq_campus_drop[1], sq_campus_drop[2], sq_campus_drop[3], sq_campus_drop[4], sq_campus_sniper[0], sq_campus_sniper[1], sq_campus_sniper[2], sq_campus_sniper[3], sq_charge_guard[0], sq_charge_guard[1], sq_charge_guard[2], sq_charge_guard[3], sq_charge_guard[4], sq_charge_zone_fallen[0], sq_charge_zone_fallen[1], sq_charge_zone_fallen[2], sq_charge_zone_fallen[3], sq_charge_zone_fallen[4], sq_charge_zone_fallen[5], sq_charge_zone_fallen[6], sq_charge_zone_fallen[7], sq_charge_zone_fallen[8], sq_charge_zone_fallen[9], sq_charge_zone_fallen[10], sq_charge_zone_fallen[11], sq_extras_fallen[0], sq_extras_fallen[1], sq_extras_fallen[2], sq_wanderer, sq_timotaur[0], sq_timotaur[1], sq_timotaur[2]], []) > 0:
                cw_1.give_up("sq_campus[0]", sq_campus[0], true)
                cw_2.give_up("sq_campus[1]", sq_campus[1], false)
                cw_3.give_up("sq_campus[2]", sq_campus[2], false)
                cw_4.give_up("sq_campus[3]", sq_campus[3], true)
                cw_5.give_up("sq_campus[4]", sq_campus[4], false)
                cw_6.give_up("sq_campus_drop[0]", sq_campus_drop[0], true)
                cw_7.give_up("sq_campus_drop[1]", sq_campus_drop[1], false)
                cw_8.give_up("sq_campus_drop[2]", sq_campus_drop[2], true)
                cw_9.give_up("sq_campus_drop[3]", sq_campus_drop[3], true)
                cw_10.give_up("sq_campus_drop[4]", sq_campus_drop[4], false)
                cw_11.give_up("sq_campus_sniper[0]", sq_campus_sniper[0], false)
                cw_12.give_up("sq_campus_sniper[1]", sq_campus_sniper[1], false)
                cw_13.give_up("sq_campus_sniper[2]", sq_campus_sniper[2], false)
                cw_14.give_up("sq_campus_sniper[3]", sq_campus_sniper[3], false)
                cw_15.give_up("sq_charge_guard[0]", sq_charge_guard[0], true)
                cw_16.give_up("sq_charge_guard[1]", sq_charge_guard[1], true)
                cw_17.give_up("sq_charge_guard[2]", sq_charge_guard[2], true)
                cw_18.give_up("sq_charge_guard[3]", sq_charge_guard[3], true)
                cw_19.give_up("sq_charge_guard[4]", sq_charge_guard[4], true)
                cw_20.give_up("sq_charge_zone_fallen[0]", sq_charge_zone_fallen[0], false)
                cw_21.give_up("sq_charge_zone_fallen[1]", sq_charge_zone_fallen[1], false)
                cw_22.give_up("sq_charge_zone_fallen[2]", sq_charge_zone_fallen[2], false)
                cw_23.give_up("sq_charge_zone_fallen[3]", sq_charge_zone_fallen[3], true)
                cw_24.give_up("sq_charge_zone_fallen[4]", sq_charge_zone_fallen[4], false)
                cw_25.give_up("sq_charge_zone_fallen[5]", sq_charge_zone_fallen[5], false)
                cw_26.give_up("sq_charge_zone_fallen[6]", sq_charge_zone_fallen[6], true)
                cw_27.give_up("sq_charge_zone_fallen[7]", sq_charge_zone_fallen[7], true)
                cw_28.give_up("sq_charge_zone_fallen[8]", sq_charge_zone_fallen[8], false)
                cw_29.give_up("sq_charge_zone_fallen[9]", sq_charge_zone_fallen[9], false)
                cw_30.give_up("sq_charge_zone_fallen[10]", sq_charge_zone_fallen[10], true)
                cw_31.give_up("sq_charge_zone_fallen[11]", sq_charge_zone_fallen[11], false)
                cw_35.give_up("sq_extras_fallen[0]", sq_extras_fallen[0], true)
                cw_36.give_up("sq_extras_fallen[1]", sq_extras_fallen[1], true)
                cw_37.give_up("sq_extras_fallen[2]", sq_extras_fallen[2], true)
                cw_38.give_up("sq_wanderer", sq_wanderer, true)
                cw_39.give_up("sq_timotaur[0]", sq_timotaur[0], false)
                cw_40.give_up("sq_timotaur[1]", sq_timotaur[1], false)
                cw_41.give_up("sq_timotaur[2]", sq_timotaur[2], false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_campus[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_campus[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_campus_drop[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_campus_drop[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_campus_drop[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_charge_guard[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_charge_guard[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_charge_guard[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_charge_guard[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_charge_guard[4]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_charge_zone_fallen[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_charge_zone_fallen[6]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_charge_zone_fallen[7]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_charge_zone_fallen[10]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_extras_fallen[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_extras_fallen[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_extras_fallen[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wanderer:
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
    if sq == sq_campus[0]:
        return cw_1.still_for()
    if sq == sq_campus[1]:
        return cw_2.still_for()
    if sq == sq_campus[2]:
        return cw_3.still_for()
    if sq == sq_campus[3]:
        return cw_4.still_for()
    if sq == sq_campus[4]:
        return cw_5.still_for()
    if sq == sq_campus_drop[0]:
        return cw_6.still_for()
    if sq == sq_campus_drop[1]:
        return cw_7.still_for()
    if sq == sq_campus_drop[2]:
        return cw_8.still_for()
    if sq == sq_campus_drop[3]:
        return cw_9.still_for()
    if sq == sq_campus_drop[4]:
        return cw_10.still_for()
    if sq == sq_campus_sniper[0]:
        return cw_11.still_for()
    if sq == sq_campus_sniper[1]:
        return cw_12.still_for()
    if sq == sq_campus_sniper[2]:
        return cw_13.still_for()
    if sq == sq_campus_sniper[3]:
        return cw_14.still_for()
    if sq == sq_charge_guard[0]:
        return cw_15.still_for()
    if sq == sq_charge_guard[1]:
        return cw_16.still_for()
    if sq == sq_charge_guard[2]:
        return cw_17.still_for()
    if sq == sq_charge_guard[3]:
        return cw_18.still_for()
    if sq == sq_charge_guard[4]:
        return cw_19.still_for()
    if sq == sq_charge_zone_fallen[0]:
        return cw_20.still_for()
    if sq == sq_charge_zone_fallen[1]:
        return cw_21.still_for()
    if sq == sq_charge_zone_fallen[2]:
        return cw_22.still_for()
    if sq == sq_charge_zone_fallen[3]:
        return cw_23.still_for()
    if sq == sq_charge_zone_fallen[4]:
        return cw_24.still_for()
    if sq == sq_charge_zone_fallen[5]:
        return cw_25.still_for()
    if sq == sq_charge_zone_fallen[6]:
        return cw_26.still_for()
    if sq == sq_charge_zone_fallen[7]:
        return cw_27.still_for()
    if sq == sq_charge_zone_fallen[8]:
        return cw_28.still_for()
    if sq == sq_charge_zone_fallen[9]:
        return cw_29.still_for()
    if sq == sq_charge_zone_fallen[10]:
        return cw_30.still_for()
    if sq == sq_charge_zone_fallen[11]:
        return cw_31.still_for()
    if sq == sq_extras_fallen[0]:
        return cw_35.still_for()
    if sq == sq_extras_fallen[1]:
        return cw_36.still_for()
    if sq == sq_extras_fallen[2]:
        return cw_37.still_for()
    if sq == sq_wanderer:
        return cw_38.still_for()
    if sq == sq_timotaur[0]:
        return cw_39.still_for()
    if sq == sq_timotaur[1]:
        return cw_40.still_for()
    if sq == sq_timotaur[2]:
        return cw_41.still_for()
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

def shut_gates():
    for gate in d_door:
        gate.set_device_position(0)

def open_first_gate():
    d_door[0].set_device_position(1)

def open_second_gate():
    d_door[1].set_device_position(1)

def open_last_gate():
    d_door[2].set_device_position(1)

def open_gates():
    for gate in d_door:
        gate.set_device_position(1)

def first_delivered():
    for c in pf_carry_object1:
        if c.used():
            return true
    return false

def begin_campus():
    sc_campus.wake()

script sc_campus():
    fight([sq_skiff_campus], [sq_campus])
    fight([], [sq_campus_drop, sq_campus_sniper])

def begin_charge():
    sc_charge.wake()

script sc_charge():
    fight([], [sq_charge_guard, sq_charge_zone_fallen])
    fight([sq_skiff_charge0, sq_skiff_charge1, sq_skiff_charge2], [sq_extras_fallen])
    charge_done = true

def arm_charge():
    pf_carry_object0.arm()

def charge_taken():
    return pf_carry_object0.used()

def arm_deliver():
    for c in pf_carry_object1:
        c.arm()
    for c in pf_carry_object2:
        c.arm()

def delivered():
    for c in pf_carry_object1:
        if not c.used():
            return false
    for c in pf_carry_object2:
        if not c.used():
            return false
    return true

def begin_timotaurs():
    sc_timotaurs.wake()

script sc_timotaurs():
    sleep_until(charge_done)
    fight([sq_wanderer], [sq_timotaur])

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_skiff_campus.area_entered()

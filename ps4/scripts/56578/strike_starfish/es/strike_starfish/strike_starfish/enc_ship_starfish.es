# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_starfish\strike_starfish\enc_ship_starfish.es
#
# The ship: the encounter of phase05 and phase06, in the bundle enc_ship_starfish (slice set 120).
# The ship's Fallen, the sweeper and two anti-cheese squads (the guards), and the boss fight: the
# servitor (squad sq_bossbattle_boss01, member __servitor), two reinforcement squads, a dropship
# with two drop squads, four shank squads and the three cannons (arc, solar, void) with their
# supports. Authored from the row names; which squads are the guards and which the boss's is ours
# (the rows say neither), and so is which squad takes which task of the bundle's AI objectives
# (lair_orders.mjs). Not written: the servitor's shield and invulnerability hop-ons, the soul
# effects, the teleport points, the arena entry volume, the pit and air kill volumes, the
# quarantine volume, the cheese-test monitors, the stim and ammo drops and the squad groups (the
# rows list no children). The tendril clouds are made by objects.mjs.

@activity_bundle("enc_ship_starfish")
bool guards_done = false
bool boss_done = false
squad_member sq_bossbattle_boss01__servitor
squad sq_bossbattle_fallen01
squad sq_bossbattle_fallen02
squad sq_bossbattle_fallen03
squad sq_bossbattle_fallen04
squad sq_bossbattle_sweeper01
squad sq_bossbattle_anticheese01
squad sq_bossbattle_anticheese02
objective obj_ship_trash
objective obj_bossbattle_fallen
squad sq_bossbattle_boss01
squad sq_bossbattle_shanks01
squad sq_bossbattle_shanks02
squad sq_bossbattle_shanks03
squad sq_bossbattle_shanks04
squad sq_bossbattle_reinf01
squad sq_bossbattle_reinf02
squad sq_dropship_fallen01
squad sq_bossbattle_dropsquad01
squad sq_bossbattle_dropsquad02
squad sq_arc_cannon
squad sq_solar_cannon
squad sq_void_cannon
squad sq_arc_cannon_1
squad sq_solar_cannon_1
squad sq_void_cannon_1
squad sq_bossbattle_cannon_support_a1
squad sq_bossbattle_cannon_support_a2
squad sq_bossbattle_cannon_support_s1
squad sq_bossbattle_cannon_support_s2
squad sq_bossbattle_cannon_support_v1
squad sq_bossbattle_cannon_support_v2
strike_starfish_squadwait cw_0
strike_starfish_squadwait cw_1
strike_starfish_squadwait cw_2
strike_starfish_squadwait cw_3
strike_starfish_squadwait cw_4
strike_starfish_squadwait cw_5
strike_starfish_squadwait cw_6
strike_starfish_squadwait cw_7
strike_starfish_squadwait cw_8
strike_starfish_squadwait cw_9
strike_starfish_squadwait cw_10
strike_starfish_squadwait cw_11
strike_starfish_squadwait cw_12
strike_starfish_squadwait cw_13
strike_starfish_squadwait cw_14
strike_starfish_squadwait cw_15
strike_starfish_squadwait cw_16
strike_starfish_squadwait cw_17
strike_starfish_squadwait cw_18
strike_starfish_squadwait cw_19
strike_starfish_squadwait cw_20
strike_starfish_squadwait cw_21
strike_starfish_squadwait cw_22
strike_starfish_squadwait cw_23
strike_starfish_squadwait cw_24
strike_starfish_squadwait cw_25
strike_starfish_squadwait cw_26
strike_starfish_squadwait cw_27
strike_starfish_squadwait cw_28
static_array<strike_starfish_area_o_siva_tendril_cloud, 9> o_siva_cloud_ship

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_starfish_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_bossbattle_fallen01:
        cw_0.mark()
    if sq == sq_bossbattle_fallen02:
        cw_1.mark()
    if sq == sq_bossbattle_fallen03:
        cw_2.mark()
    if sq == sq_bossbattle_fallen04:
        cw_3.mark()
    if sq == sq_bossbattle_sweeper01:
        cw_4.mark()
    if sq == sq_bossbattle_anticheese01:
        cw_5.mark()
    if sq == sq_bossbattle_anticheese02:
        cw_6.mark()
    if sq == sq_dropship_fallen01:
        cw_7.mark()
    if sq == sq_bossbattle_dropsquad01:
        cw_8.mark()
    if sq == sq_bossbattle_dropsquad02:
        cw_9.mark()
    if sq == sq_arc_cannon:
        cw_10.mark()
    if sq == sq_solar_cannon:
        cw_11.mark()
    if sq == sq_void_cannon:
        cw_12.mark()
    if sq == sq_arc_cannon_1:
        cw_13.mark()
    if sq == sq_solar_cannon_1:
        cw_14.mark()
    if sq == sq_void_cannon_1:
        cw_15.mark()
    if sq == sq_bossbattle_cannon_support_a1:
        cw_16.mark()
    if sq == sq_bossbattle_cannon_support_a2:
        cw_17.mark()
    if sq == sq_bossbattle_cannon_support_s1:
        cw_18.mark()
    if sq == sq_bossbattle_cannon_support_s2:
        cw_19.mark()
    if sq == sq_bossbattle_cannon_support_v1:
        cw_20.mark()
    if sq == sq_bossbattle_cannon_support_v2:
        cw_21.mark()
    if sq == sq_bossbattle_boss01:
        cw_22.mark()
    if sq == sq_bossbattle_shanks01:
        cw_23.mark()
    if sq == sq_bossbattle_shanks02:
        cw_24.mark()
    if sq == sq_bossbattle_shanks03:
        cw_25.mark()
    if sq == sq_bossbattle_shanks04:
        cw_26.mark()
    if sq == sq_bossbattle_reinf01:
        cw_27.mark()
    if sq == sq_bossbattle_reinf02:
        cw_28.mark()
    pass

def squad_gone(sq):
    if sq == sq_bossbattle_fallen01:
        return cw_0.gone(sq_bossbattle_fallen01, "sq_bossbattle_fallen01", false, "")
    if sq == sq_bossbattle_fallen02:
        return cw_1.gone(sq_bossbattle_fallen02, "sq_bossbattle_fallen02", false, "")
    if sq == sq_bossbattle_fallen03:
        return cw_2.gone(sq_bossbattle_fallen03, "sq_bossbattle_fallen03", false, "")
    if sq == sq_bossbattle_fallen04:
        return cw_3.gone(sq_bossbattle_fallen04, "sq_bossbattle_fallen04", false, "")
    if sq == sq_bossbattle_sweeper01:
        return cw_4.gone(sq_bossbattle_sweeper01, "sq_bossbattle_sweeper01", false, "")
    if sq == sq_bossbattle_anticheese01:
        return cw_5.gone(sq_bossbattle_anticheese01, "sq_bossbattle_anticheese01", false, "")
    if sq == sq_bossbattle_anticheese02:
        return cw_6.gone(sq_bossbattle_anticheese02, "sq_bossbattle_anticheese02", false, "")
    if sq == sq_dropship_fallen01:
        return cw_7.skip("sq_dropship_fallen01")
    if sq == sq_bossbattle_dropsquad01:
        return cw_8.gone(sq_bossbattle_dropsquad01, "sq_bossbattle_dropsquad01", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_dropsquad02:
        return cw_9.gone(sq_bossbattle_dropsquad02, "sq_bossbattle_dropsquad02", true, "in the last fight of this world, before its end")
    if sq == sq_arc_cannon:
        return cw_10.gone(sq_arc_cannon, "sq_arc_cannon", true, "in the last fight of this world, before its end")
    if sq == sq_solar_cannon:
        return cw_11.gone(sq_solar_cannon, "sq_solar_cannon", true, "in the last fight of this world, before its end")
    if sq == sq_void_cannon:
        return cw_12.gone(sq_void_cannon, "sq_void_cannon", true, "in the last fight of this world, before its end")
    if sq == sq_arc_cannon_1:
        return cw_13.gone(sq_arc_cannon_1, "sq_arc_cannon_1", true, "in the last fight of this world, before its end")
    if sq == sq_solar_cannon_1:
        return cw_14.gone(sq_solar_cannon_1, "sq_solar_cannon_1", true, "in the last fight of this world, before its end")
    if sq == sq_void_cannon_1:
        return cw_15.gone(sq_void_cannon_1, "sq_void_cannon_1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_cannon_support_a1:
        return cw_16.gone(sq_bossbattle_cannon_support_a1, "sq_bossbattle_cannon_support_a1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_cannon_support_a2:
        return cw_17.gone(sq_bossbattle_cannon_support_a2, "sq_bossbattle_cannon_support_a2", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_cannon_support_s1:
        return cw_18.gone(sq_bossbattle_cannon_support_s1, "sq_bossbattle_cannon_support_s1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_cannon_support_s2:
        return cw_19.gone(sq_bossbattle_cannon_support_s2, "sq_bossbattle_cannon_support_s2", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_cannon_support_v1:
        return cw_20.gone(sq_bossbattle_cannon_support_v1, "sq_bossbattle_cannon_support_v1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_cannon_support_v2:
        return cw_21.gone(sq_bossbattle_cannon_support_v2, "sq_bossbattle_cannon_support_v2", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boss01:
        return cw_22.gone(sq_bossbattle_boss01, "sq_bossbattle_boss01", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_shanks01:
        return cw_23.gone(sq_bossbattle_shanks01, "sq_bossbattle_shanks01", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_shanks02:
        return cw_24.gone(sq_bossbattle_shanks02, "sq_bossbattle_shanks02", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_shanks03:
        return cw_25.gone(sq_bossbattle_shanks03, "sq_bossbattle_shanks03", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_shanks04:
        return cw_26.gone(sq_bossbattle_shanks04, "sq_bossbattle_shanks04", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf01:
        return cw_27.gone(sq_bossbattle_reinf01, "sq_bossbattle_reinf01", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf02:
        return cw_28.gone(sq_bossbattle_reinf02, "sq_bossbattle_reinf02", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_bossbattle_fallen01, "sq_bossbattle_fallen01", false, "") or held
        held = cw_1.observe(sq_bossbattle_fallen02, "sq_bossbattle_fallen02", false, "") or held
        held = cw_2.observe(sq_bossbattle_fallen03, "sq_bossbattle_fallen03", false, "") or held
        held = cw_3.observe(sq_bossbattle_fallen04, "sq_bossbattle_fallen04", false, "") or held
        held = cw_4.observe(sq_bossbattle_sweeper01, "sq_bossbattle_sweeper01", false, "") or held
        held = cw_5.observe(sq_bossbattle_anticheese01, "sq_bossbattle_anticheese01", false, "") or held
        held = cw_6.observe(sq_bossbattle_anticheese02, "sq_bossbattle_anticheese02", false, "") or held
        held = cw_8.observe(sq_bossbattle_dropsquad01, "sq_bossbattle_dropsquad01", true, "in the last fight of this world, before its end") or held
        held = cw_9.observe(sq_bossbattle_dropsquad02, "sq_bossbattle_dropsquad02", true, "in the last fight of this world, before its end") or held
        held = cw_10.observe(sq_arc_cannon, "sq_arc_cannon", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(sq_solar_cannon, "sq_solar_cannon", true, "in the last fight of this world, before its end") or held
        held = cw_12.observe(sq_void_cannon, "sq_void_cannon", true, "in the last fight of this world, before its end") or held
        held = cw_13.observe(sq_arc_cannon_1, "sq_arc_cannon_1", true, "in the last fight of this world, before its end") or held
        held = cw_14.observe(sq_solar_cannon_1, "sq_solar_cannon_1", true, "in the last fight of this world, before its end") or held
        held = cw_15.observe(sq_void_cannon_1, "sq_void_cannon_1", true, "in the last fight of this world, before its end") or held
        held = cw_16.observe(sq_bossbattle_cannon_support_a1, "sq_bossbattle_cannon_support_a1", true, "in the last fight of this world, before its end") or held
        held = cw_17.observe(sq_bossbattle_cannon_support_a2, "sq_bossbattle_cannon_support_a2", true, "in the last fight of this world, before its end") or held
        held = cw_18.observe(sq_bossbattle_cannon_support_s1, "sq_bossbattle_cannon_support_s1", true, "in the last fight of this world, before its end") or held
        held = cw_19.observe(sq_bossbattle_cannon_support_s2, "sq_bossbattle_cannon_support_s2", true, "in the last fight of this world, before its end") or held
        held = cw_20.observe(sq_bossbattle_cannon_support_v1, "sq_bossbattle_cannon_support_v1", true, "in the last fight of this world, before its end") or held
        held = cw_21.observe(sq_bossbattle_cannon_support_v2, "sq_bossbattle_cannon_support_v2", true, "in the last fight of this world, before its end") or held
        held = cw_22.observe(sq_bossbattle_boss01, "sq_bossbattle_boss01", true, "in the last fight of this world, before its end") or held
        held = cw_23.observe(sq_bossbattle_shanks01, "sq_bossbattle_shanks01", true, "in the last fight of this world, before its end") or held
        held = cw_24.observe(sq_bossbattle_shanks02, "sq_bossbattle_shanks02", true, "in the last fight of this world, before its end") or held
        held = cw_25.observe(sq_bossbattle_shanks03, "sq_bossbattle_shanks03", true, "in the last fight of this world, before its end") or held
        held = cw_26.observe(sq_bossbattle_shanks04, "sq_bossbattle_shanks04", true, "in the last fight of this world, before its end") or held
        held = cw_27.observe(sq_bossbattle_reinf01, "sq_bossbattle_reinf01", true, "in the last fight of this world, before its end") or held
        held = cw_28.observe(sq_bossbattle_reinf02, "sq_bossbattle_reinf02", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_starfish: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending():
            if idle_after([sq_bossbattle_fallen01, sq_bossbattle_fallen02, sq_bossbattle_fallen03, sq_bossbattle_fallen04, sq_bossbattle_sweeper01, sq_bossbattle_anticheese01, sq_bossbattle_anticheese02, sq_bossbattle_dropsquad01, sq_bossbattle_dropsquad02, sq_arc_cannon, sq_solar_cannon, sq_void_cannon, sq_arc_cannon_1, sq_solar_cannon_1, sq_void_cannon_1, sq_bossbattle_cannon_support_a1, sq_bossbattle_cannon_support_a2, sq_bossbattle_cannon_support_s1, sq_bossbattle_cannon_support_s2, sq_bossbattle_cannon_support_v1, sq_bossbattle_cannon_support_v2, sq_bossbattle_boss01, sq_bossbattle_shanks01, sq_bossbattle_shanks02, sq_bossbattle_shanks03, sq_bossbattle_shanks04, sq_bossbattle_reinf01, sq_bossbattle_reinf02], []) > 0:
                cw_0.give_up("sq_bossbattle_fallen01", sq_bossbattle_fallen01, false)
                cw_1.give_up("sq_bossbattle_fallen02", sq_bossbattle_fallen02, false)
                cw_2.give_up("sq_bossbattle_fallen03", sq_bossbattle_fallen03, false)
                cw_3.give_up("sq_bossbattle_fallen04", sq_bossbattle_fallen04, false)
                cw_4.give_up("sq_bossbattle_sweeper01", sq_bossbattle_sweeper01, false)
                cw_5.give_up("sq_bossbattle_anticheese01", sq_bossbattle_anticheese01, false)
                cw_6.give_up("sq_bossbattle_anticheese02", sq_bossbattle_anticheese02, false)
                cw_8.give_up("sq_bossbattle_dropsquad01", sq_bossbattle_dropsquad01, false)
                cw_9.give_up("sq_bossbattle_dropsquad02", sq_bossbattle_dropsquad02, false)
                cw_10.give_up("sq_arc_cannon", sq_arc_cannon, true)
                cw_11.give_up("sq_solar_cannon", sq_solar_cannon, true)
                cw_12.give_up("sq_void_cannon", sq_void_cannon, true)
                cw_13.give_up("sq_arc_cannon_1", sq_arc_cannon_1, true)
                cw_14.give_up("sq_solar_cannon_1", sq_solar_cannon_1, true)
                cw_15.give_up("sq_void_cannon_1", sq_void_cannon_1, true)
                cw_16.give_up("sq_bossbattle_cannon_support_a1", sq_bossbattle_cannon_support_a1, true)
                cw_17.give_up("sq_bossbattle_cannon_support_a2", sq_bossbattle_cannon_support_a2, true)
                cw_18.give_up("sq_bossbattle_cannon_support_s1", sq_bossbattle_cannon_support_s1, true)
                cw_19.give_up("sq_bossbattle_cannon_support_s2", sq_bossbattle_cannon_support_s2, true)
                cw_20.give_up("sq_bossbattle_cannon_support_v1", sq_bossbattle_cannon_support_v1, true)
                cw_21.give_up("sq_bossbattle_cannon_support_v2", sq_bossbattle_cannon_support_v2, true)
                cw_23.give_up("sq_bossbattle_shanks01", sq_bossbattle_shanks01, true)
                cw_24.give_up("sq_bossbattle_shanks02", sq_bossbattle_shanks02, true)
                cw_25.give_up("sq_bossbattle_shanks03", sq_bossbattle_shanks03, true)
                cw_26.give_up("sq_bossbattle_shanks04", sq_bossbattle_shanks04, true)
                cw_27.give_up("sq_bossbattle_reinf01", sq_bossbattle_reinf01, false)
                cw_28.give_up("sq_bossbattle_reinf02", sq_bossbattle_reinf02, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_arc_cannon:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_solar_cannon:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_void_cannon:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arc_cannon_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_solar_cannon_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_void_cannon_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_cannon_support_a1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_cannon_support_a2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_cannon_support_s1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_cannon_support_s2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_cannon_support_v1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_cannon_support_v2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boss01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_shanks01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_shanks02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_shanks03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_shanks04:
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
    if sq == sq_bossbattle_fallen01:
        return cw_0.still_for()
    if sq == sq_bossbattle_fallen02:
        return cw_1.still_for()
    if sq == sq_bossbattle_fallen03:
        return cw_2.still_for()
    if sq == sq_bossbattle_fallen04:
        return cw_3.still_for()
    if sq == sq_bossbattle_sweeper01:
        return cw_4.still_for()
    if sq == sq_bossbattle_anticheese01:
        return cw_5.still_for()
    if sq == sq_bossbattle_anticheese02:
        return cw_6.still_for()
    if sq == sq_bossbattle_dropsquad01:
        return cw_8.still_for()
    if sq == sq_bossbattle_dropsquad02:
        return cw_9.still_for()
    if sq == sq_arc_cannon:
        return cw_10.still_for()
    if sq == sq_solar_cannon:
        return cw_11.still_for()
    if sq == sq_void_cannon:
        return cw_12.still_for()
    if sq == sq_arc_cannon_1:
        return cw_13.still_for()
    if sq == sq_solar_cannon_1:
        return cw_14.still_for()
    if sq == sq_void_cannon_1:
        return cw_15.still_for()
    if sq == sq_bossbattle_cannon_support_a1:
        return cw_16.still_for()
    if sq == sq_bossbattle_cannon_support_a2:
        return cw_17.still_for()
    if sq == sq_bossbattle_cannon_support_s1:
        return cw_18.still_for()
    if sq == sq_bossbattle_cannon_support_s2:
        return cw_19.still_for()
    if sq == sq_bossbattle_cannon_support_v1:
        return cw_20.still_for()
    if sq == sq_bossbattle_cannon_support_v2:
        return cw_21.still_for()
    if sq == sq_bossbattle_boss01:
        return cw_22.still_for()
    if sq == sq_bossbattle_shanks01:
        return cw_23.still_for()
    if sq == sq_bossbattle_shanks02:
        return cw_24.still_for()
    if sq == sq_bossbattle_shanks03:
        return cw_25.still_for()
    if sq == sq_bossbattle_shanks04:
        return cw_26.still_for()
    if sq == sq_bossbattle_reinf01:
        return cw_27.still_for()
    if sq == sq_bossbattle_reinf02:
        return cw_28.still_for()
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

def begin_guards():
    sc_guards.wake()

script sc_guards():
    sq_bossbattle_fallen01.set_objective(obj_ship_trash)
    sq_bossbattle_fallen01.set_task("0x160337B3")
    carry_mark(sq_bossbattle_fallen01)
    sq_bossbattle_fallen01.place()
    sq_bossbattle_fallen02.set_objective(obj_ship_trash)
    sq_bossbattle_fallen02.set_task("0x08B00B68")
    carry_mark(sq_bossbattle_fallen02)
    sq_bossbattle_fallen02.place()
    sq_bossbattle_fallen03.set_objective(obj_ship_trash)
    sq_bossbattle_fallen03.set_task("0x08B00B6B")
    carry_mark(sq_bossbattle_fallen03)
    sq_bossbattle_fallen03.place()
    sq_bossbattle_fallen04.set_objective(obj_ship_trash)
    sq_bossbattle_fallen04.set_task("0xEB1A8062")
    carry_mark(sq_bossbattle_fallen04)
    sq_bossbattle_fallen04.place()
    sq_bossbattle_sweeper01.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_sweeper01.set_task("shanks02")
    carry_mark(sq_bossbattle_sweeper01)
    sq_bossbattle_sweeper01.place()
    sq_bossbattle_anticheese01.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_anticheese01.set_task("reinf01")
    carry_mark(sq_bossbattle_anticheese01)
    sq_bossbattle_anticheese01.place()
    sq_bossbattle_anticheese02.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_anticheese02.set_task("shanks03")
    carry_mark(sq_bossbattle_anticheese02)
    sq_bossbattle_anticheese02.place()
    sleep_until(squads_dead([sq_bossbattle_fallen01, sq_bossbattle_fallen02, sq_bossbattle_fallen03, sq_bossbattle_fallen04, sq_bossbattle_sweeper01, sq_bossbattle_anticheese01, sq_bossbattle_anticheese02], []))
    guards_done = true

def guards_cleared():
    return guards_done

def begin_boss():
    sc_boss.wake()

# The servitor with its shanks and reinforcements, the dropship and the cannons;
# the boss is down when the servitor falls and the rest is dead.
script sc_boss():
    sq_bossbattle_boss01.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_boss01.set_task("0x0898CE74")
    carry_mark(sq_bossbattle_boss01)
    sq_bossbattle_boss01.place()
    sq_bossbattle_shanks01.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_shanks01.set_task("0x05CFCE11")
    carry_mark(sq_bossbattle_shanks01)
    sq_bossbattle_shanks01.place()
    sq_bossbattle_shanks02.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_shanks02.set_task("0x05CFCE12")
    carry_mark(sq_bossbattle_shanks02)
    sq_bossbattle_shanks02.place()
    sq_bossbattle_shanks03.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_shanks03.set_task("0xC2BCD7F6")
    carry_mark(sq_bossbattle_shanks03)
    sq_bossbattle_shanks03.place()
    sq_bossbattle_shanks04.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_shanks04.set_task("0x6D774F02")
    carry_mark(sq_bossbattle_shanks04)
    sq_bossbattle_shanks04.place()
    sq_bossbattle_reinf01.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_reinf01.set_task("0x0898CE72")
    carry_mark(sq_bossbattle_reinf01)
    sq_bossbattle_reinf01.place()
    sq_bossbattle_reinf02.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_reinf02.set_task("0x0898CE73")
    carry_mark(sq_bossbattle_reinf02)
    sq_bossbattle_reinf02.place()
    place_squads([sq_dropship_fallen01], [])
    sq_bossbattle_dropsquad01.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_dropsquad01.set_task("dropsquad01")
    carry_mark(sq_bossbattle_dropsquad01)
    sq_bossbattle_dropsquad01.place()
    sq_bossbattle_dropsquad02.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_dropsquad02.set_task("dropsquad02")
    carry_mark(sq_bossbattle_dropsquad02)
    sq_bossbattle_dropsquad02.place()
    sleep_until(squads_dead([sq_dropship_fallen01, sq_bossbattle_dropsquad01, sq_bossbattle_dropsquad02], []))
    fight([sq_arc_cannon, sq_solar_cannon, sq_void_cannon, sq_arc_cannon_1, sq_solar_cannon_1, sq_void_cannon_1, sq_bossbattle_cannon_support_a1, sq_bossbattle_cannon_support_a2, sq_bossbattle_cannon_support_s1, sq_bossbattle_cannon_support_s2, sq_bossbattle_cannon_support_v1, sq_bossbattle_cannon_support_v2], [])
    wait_fall(sq_bossbattle_boss01__servitor)
    sleep_until(squads_dead([sq_bossbattle_boss01, sq_bossbattle_shanks01, sq_bossbattle_shanks02, sq_bossbattle_shanks03, sq_bossbattle_shanks04, sq_bossbattle_reinf01, sq_bossbattle_reinf02], []))
    boss_done = true

def boss_cleared():
    return boss_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_bossbattle_fallen01.area_entered()

# objects of the area: the rows are the content's, the step they are placed in is ours
def place_area_6():
    o_siva_cloud_ship[0].o_siva_tendril_cloud.create()
    o_siva_cloud_ship[1].o_siva_tendril_cloud.create()
    o_siva_cloud_ship[2].o_siva_tendril_cloud.create()
    o_siva_cloud_ship[3].o_siva_tendril_cloud.create()
    o_siva_cloud_ship[4].o_siva_tendril_cloud.create()
    o_siva_cloud_ship[5].o_siva_tendril_cloud.create()
    o_siva_cloud_ship[6].o_siva_tendril_cloud.create()
    o_siva_cloud_ship[7].o_siva_tendril_cloud.create()
    o_siva_cloud_ship[8].o_siva_tendril_cloud.create()

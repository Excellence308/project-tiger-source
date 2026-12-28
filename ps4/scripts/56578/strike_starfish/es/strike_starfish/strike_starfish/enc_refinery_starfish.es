# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_starfish\strike_starfish\enc_refinery_starfish.es
#
# The refinery: the encounter of phase01 and phase02, in the bundle enc_refinery_starfish (slice
# set 104). The playfight (two Fallen and two Hive squads), the trash (four squads at the first
# volume and three at the second) and the objective's rounds (fifteen Fallen squads in three
# rounds with a captain major, four Hive squads and five suppressor squads). Every squad also
# exists as an _althive variant (the same fight with the Hive standing in): which a run gets is
# not in the rows, and the variants are not written. Authored from the row names; the order, and
# which squads belong to which phase, are ours (the number in a name is the round). Written: the
# Ghost scan console (sp_placement_array) and its cage objects, and a task of the bundle's AI
# objectives for each squad (lair_orders.mjs: which squad takes which is ours). The tripwires and
# tendril clouds are made by objects.mjs. Not written: the laser webs, the bone traps, the Hive
# objects, the six seraph turrets, the doors (devices), the ammo drops and the squad groups (the
# rows list no children).

@activity_bundle("enc_refinery_starfish")
bool trash_done = false
bool playfight_done = false
bool objective_done = false
squad_member sq_objective_fallen03c__captain_major
squad sq_trash01_hive01
squad sq_trash01_hive02
squad sq_trash01_hive03
squad sq_trash01_fallen01
objective obj_trash
squad sq_trash02_fallen01
squad sq_trash02_fallen02
squad sq_trash02_fallen03
objective obj_refinery_trash
squad sq_playfight_fallen01
squad sq_playfight_fallen02
squad sq_playfight_hive01
squad sq_playfight_hive02
objective obj_refinery_playfight
squad sq_objective_fallen01a
squad sq_objective_fallen01b
squad sq_objective_fallen01c
squad sq_objective_fallen01d
squad sq_objective_fallen01e
objective obj_refinery_objective
squad sq_objective_fallen02a
squad sq_objective_fallen02b
squad sq_objective_fallen02c
squad sq_objective_fallen02d
squad sq_objective_fallen02e
squad sq_objective_fallen03a
squad sq_objective_fallen03b
squad sq_objective_fallen03c
squad sq_objective_hive01
squad sq_objective_hive02
squad sq_objective_hive03
squad sq_objective_hive04
squad sq_objective_suppressors01
squad sq_objective_suppressors02
squad sq_objective_suppressors03
squad sq_objective_suppressors04
squad sq_objective_suppressors05
strike_starfish_interact sp_placement_array
object o_ghost_scan_cage_orb
object o_ghost_scan_cage_cyln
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
strike_starfish_squadwait cw_29
strike_starfish_squadwait cw_30
strike_starfish_squadwait cw_31
strike_starfish_squadwait cw_32
static_array<object, 6> o_fallen_tripwire
static_array<object, 4> o_fallen_tripwire_behavior
static_array<strike_starfish_area_o_siva_tendril_cloud, 21> o_siva_cloud_train

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_starfish_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_trash01_hive01:
        cw_0.mark()
    if sq == sq_trash01_hive02:
        cw_1.mark()
    if sq == sq_trash01_hive03:
        cw_2.mark()
    if sq == sq_trash01_fallen01:
        cw_3.mark()
    if sq == sq_trash02_fallen01:
        cw_4.mark()
    if sq == sq_trash02_fallen02:
        cw_5.mark()
    if sq == sq_trash02_fallen03:
        cw_6.mark()
    if sq == sq_playfight_fallen01:
        cw_7.mark()
    if sq == sq_playfight_fallen02:
        cw_8.mark()
    if sq == sq_playfight_hive01:
        cw_9.mark()
    if sq == sq_playfight_hive02:
        cw_10.mark()
    if sq == sq_objective_fallen01a:
        cw_11.mark()
    if sq == sq_objective_fallen01b:
        cw_12.mark()
    if sq == sq_objective_fallen01c:
        cw_13.mark()
    if sq == sq_objective_fallen01d:
        cw_14.mark()
    if sq == sq_objective_fallen01e:
        cw_15.mark()
    if sq == sq_objective_fallen02a:
        cw_16.mark()
    if sq == sq_objective_fallen02b:
        cw_17.mark()
    if sq == sq_objective_fallen02c:
        cw_18.mark()
    if sq == sq_objective_fallen02d:
        cw_19.mark()
    if sq == sq_objective_fallen02e:
        cw_20.mark()
    if sq == sq_objective_fallen03a:
        cw_21.mark()
    if sq == sq_objective_fallen03b:
        cw_22.mark()
    if sq == sq_objective_fallen03c:
        cw_23.mark()
    if sq == sq_objective_hive01:
        cw_24.mark()
    if sq == sq_objective_hive02:
        cw_25.mark()
    if sq == sq_objective_hive03:
        cw_26.mark()
    if sq == sq_objective_hive04:
        cw_27.mark()
    if sq == sq_objective_suppressors01:
        cw_28.mark()
    if sq == sq_objective_suppressors02:
        cw_29.mark()
    if sq == sq_objective_suppressors03:
        cw_30.mark()
    if sq == sq_objective_suppressors04:
        cw_31.mark()
    if sq == sq_objective_suppressors05:
        cw_32.mark()
    pass

def squad_gone(sq):
    if sq == sq_trash01_hive01:
        return cw_0.gone(sq_trash01_hive01, "sq_trash01_hive01", false, "")
    if sq == sq_trash01_hive02:
        return cw_1.gone(sq_trash01_hive02, "sq_trash01_hive02", false, "")
    if sq == sq_trash01_hive03:
        return cw_2.gone(sq_trash01_hive03, "sq_trash01_hive03", false, "")
    if sq == sq_trash01_fallen01:
        return cw_3.gone(sq_trash01_fallen01, "sq_trash01_fallen01", false, "")
    if sq == sq_trash02_fallen01:
        return cw_4.gone(sq_trash02_fallen01, "sq_trash02_fallen01", false, "")
    if sq == sq_trash02_fallen02:
        return cw_5.gone(sq_trash02_fallen02, "sq_trash02_fallen02", false, "")
    if sq == sq_trash02_fallen03:
        return cw_6.gone(sq_trash02_fallen03, "sq_trash02_fallen03", false, "")
    if sq == sq_playfight_fallen01:
        return cw_7.gone(sq_playfight_fallen01, "sq_playfight_fallen01", false, "")
    if sq == sq_playfight_fallen02:
        return cw_8.gone(sq_playfight_fallen02, "sq_playfight_fallen02", false, "")
    if sq == sq_playfight_hive01:
        return cw_9.gone(sq_playfight_hive01, "sq_playfight_hive01", false, "")
    if sq == sq_playfight_hive02:
        return cw_10.gone(sq_playfight_hive02, "sq_playfight_hive02", false, "")
    if sq == sq_objective_fallen01a:
        return cw_11.gone(sq_objective_fallen01a, "sq_objective_fallen01a", false, "")
    if sq == sq_objective_fallen01b:
        return cw_12.gone(sq_objective_fallen01b, "sq_objective_fallen01b", false, "")
    if sq == sq_objective_fallen01c:
        return cw_13.gone(sq_objective_fallen01c, "sq_objective_fallen01c", false, "")
    if sq == sq_objective_fallen01d:
        return cw_14.gone(sq_objective_fallen01d, "sq_objective_fallen01d", false, "")
    if sq == sq_objective_fallen01e:
        return cw_15.gone(sq_objective_fallen01e, "sq_objective_fallen01e", false, "")
    if sq == sq_objective_fallen02a:
        return cw_16.gone(sq_objective_fallen02a, "sq_objective_fallen02a", false, "")
    if sq == sq_objective_fallen02b:
        return cw_17.gone(sq_objective_fallen02b, "sq_objective_fallen02b", false, "")
    if sq == sq_objective_fallen02c:
        return cw_18.gone(sq_objective_fallen02c, "sq_objective_fallen02c", false, "")
    if sq == sq_objective_fallen02d:
        return cw_19.gone(sq_objective_fallen02d, "sq_objective_fallen02d", false, "")
    if sq == sq_objective_fallen02e:
        return cw_20.gone(sq_objective_fallen02e, "sq_objective_fallen02e", false, "")
    if sq == sq_objective_fallen03a:
        return cw_21.gone(sq_objective_fallen03a, "sq_objective_fallen03a", false, "")
    if sq == sq_objective_fallen03b:
        return cw_22.gone(sq_objective_fallen03b, "sq_objective_fallen03b", false, "")
    if sq == sq_objective_fallen03c:
        return cw_23.gone(sq_objective_fallen03c, "sq_objective_fallen03c", false, "")
    if sq == sq_objective_hive01:
        return cw_24.gone(sq_objective_hive01, "sq_objective_hive01", false, "")
    if sq == sq_objective_hive02:
        return cw_25.gone(sq_objective_hive02, "sq_objective_hive02", false, "")
    if sq == sq_objective_hive03:
        return cw_26.gone(sq_objective_hive03, "sq_objective_hive03", false, "")
    if sq == sq_objective_hive04:
        return cw_27.gone(sq_objective_hive04, "sq_objective_hive04", false, "")
    if sq == sq_objective_suppressors01:
        return cw_28.gone(sq_objective_suppressors01, "sq_objective_suppressors01", false, "")
    if sq == sq_objective_suppressors02:
        return cw_29.gone(sq_objective_suppressors02, "sq_objective_suppressors02", false, "")
    if sq == sq_objective_suppressors03:
        return cw_30.gone(sq_objective_suppressors03, "sq_objective_suppressors03", false, "")
    if sq == sq_objective_suppressors04:
        return cw_31.gone(sq_objective_suppressors04, "sq_objective_suppressors04", false, "")
    if sq == sq_objective_suppressors05:
        return cw_32.gone(sq_objective_suppressors05, "sq_objective_suppressors05", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_trash01_hive01, "sq_trash01_hive01", false, "") or held
        held = cw_1.observe(sq_trash01_hive02, "sq_trash01_hive02", false, "") or held
        held = cw_2.observe(sq_trash01_hive03, "sq_trash01_hive03", false, "") or held
        held = cw_3.observe(sq_trash01_fallen01, "sq_trash01_fallen01", false, "") or held
        held = cw_4.observe(sq_trash02_fallen01, "sq_trash02_fallen01", false, "") or held
        held = cw_5.observe(sq_trash02_fallen02, "sq_trash02_fallen02", false, "") or held
        held = cw_6.observe(sq_trash02_fallen03, "sq_trash02_fallen03", false, "") or held
        held = cw_7.observe(sq_playfight_fallen01, "sq_playfight_fallen01", false, "") or held
        held = cw_8.observe(sq_playfight_fallen02, "sq_playfight_fallen02", false, "") or held
        held = cw_9.observe(sq_playfight_hive01, "sq_playfight_hive01", false, "") or held
        held = cw_10.observe(sq_playfight_hive02, "sq_playfight_hive02", false, "") or held
        held = cw_11.observe(sq_objective_fallen01a, "sq_objective_fallen01a", false, "") or held
        held = cw_12.observe(sq_objective_fallen01b, "sq_objective_fallen01b", false, "") or held
        held = cw_13.observe(sq_objective_fallen01c, "sq_objective_fallen01c", false, "") or held
        held = cw_14.observe(sq_objective_fallen01d, "sq_objective_fallen01d", false, "") or held
        held = cw_15.observe(sq_objective_fallen01e, "sq_objective_fallen01e", false, "") or held
        held = cw_16.observe(sq_objective_fallen02a, "sq_objective_fallen02a", false, "") or held
        held = cw_17.observe(sq_objective_fallen02b, "sq_objective_fallen02b", false, "") or held
        held = cw_18.observe(sq_objective_fallen02c, "sq_objective_fallen02c", false, "") or held
        held = cw_19.observe(sq_objective_fallen02d, "sq_objective_fallen02d", false, "") or held
        held = cw_20.observe(sq_objective_fallen02e, "sq_objective_fallen02e", false, "") or held
        held = cw_21.observe(sq_objective_fallen03a, "sq_objective_fallen03a", false, "") or held
        held = cw_22.observe(sq_objective_fallen03b, "sq_objective_fallen03b", false, "") or held
        held = cw_23.observe(sq_objective_fallen03c, "sq_objective_fallen03c", false, "") or held
        held = cw_24.observe(sq_objective_hive01, "sq_objective_hive01", false, "") or held
        held = cw_25.observe(sq_objective_hive02, "sq_objective_hive02", false, "") or held
        held = cw_26.observe(sq_objective_hive03, "sq_objective_hive03", false, "") or held
        held = cw_27.observe(sq_objective_hive04, "sq_objective_hive04", false, "") or held
        held = cw_28.observe(sq_objective_suppressors01, "sq_objective_suppressors01", false, "") or held
        held = cw_29.observe(sq_objective_suppressors02, "sq_objective_suppressors02", false, "") or held
        held = cw_30.observe(sq_objective_suppressors03, "sq_objective_suppressors03", false, "") or held
        held = cw_31.observe(sq_objective_suppressors04, "sq_objective_suppressors04", false, "") or held
        held = cw_32.observe(sq_objective_suppressors05, "sq_objective_suppressors05", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_starfish: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending():
            if idle_after([sq_trash01_hive01, sq_trash01_hive02, sq_trash01_hive03, sq_trash01_fallen01, sq_trash02_fallen01, sq_trash02_fallen02, sq_trash02_fallen03, sq_playfight_fallen01, sq_playfight_fallen02, sq_playfight_hive01, sq_playfight_hive02, sq_objective_fallen01a, sq_objective_fallen01b, sq_objective_fallen01c, sq_objective_fallen01d, sq_objective_fallen01e, sq_objective_fallen02a, sq_objective_fallen02b, sq_objective_fallen02c, sq_objective_fallen02d, sq_objective_fallen02e, sq_objective_fallen03a, sq_objective_fallen03b, sq_objective_fallen03c, sq_objective_hive01, sq_objective_hive02, sq_objective_hive03, sq_objective_hive04, sq_objective_suppressors01, sq_objective_suppressors02, sq_objective_suppressors03, sq_objective_suppressors04, sq_objective_suppressors05], []) > 0:
                cw_0.give_up("sq_trash01_hive01", sq_trash01_hive01, true)
                cw_1.give_up("sq_trash01_hive02", sq_trash01_hive02, true)
                cw_2.give_up("sq_trash01_hive03", sq_trash01_hive03, false)
                cw_3.give_up("sq_trash01_fallen01", sq_trash01_fallen01, false)
                cw_4.give_up("sq_trash02_fallen01", sq_trash02_fallen01, false)
                cw_5.give_up("sq_trash02_fallen02", sq_trash02_fallen02, false)
                cw_6.give_up("sq_trash02_fallen03", sq_trash02_fallen03, true)
                cw_7.give_up("sq_playfight_fallen01", sq_playfight_fallen01, false)
                cw_8.give_up("sq_playfight_fallen02", sq_playfight_fallen02, true)
                cw_9.give_up("sq_playfight_hive01", sq_playfight_hive01, false)
                cw_10.give_up("sq_playfight_hive02", sq_playfight_hive02, false)
                cw_11.give_up("sq_objective_fallen01a", sq_objective_fallen01a, false)
                cw_12.give_up("sq_objective_fallen01b", sq_objective_fallen01b, false)
                cw_13.give_up("sq_objective_fallen01c", sq_objective_fallen01c, false)
                cw_14.give_up("sq_objective_fallen01d", sq_objective_fallen01d, false)
                cw_15.give_up("sq_objective_fallen01e", sq_objective_fallen01e, false)
                cw_16.give_up("sq_objective_fallen02a", sq_objective_fallen02a, true)
                cw_17.give_up("sq_objective_fallen02b", sq_objective_fallen02b, false)
                cw_18.give_up("sq_objective_fallen02c", sq_objective_fallen02c, false)
                cw_19.give_up("sq_objective_fallen02d", sq_objective_fallen02d, false)
                cw_20.give_up("sq_objective_fallen02e", sq_objective_fallen02e, false)
                cw_21.give_up("sq_objective_fallen03a", sq_objective_fallen03a, false)
                cw_22.give_up("sq_objective_fallen03b", sq_objective_fallen03b, false)
                cw_23.give_up("sq_objective_fallen03c", sq_objective_fallen03c, false)
                cw_24.give_up("sq_objective_hive01", sq_objective_hive01, true)
                cw_25.give_up("sq_objective_hive02", sq_objective_hive02, false)
                cw_26.give_up("sq_objective_hive03", sq_objective_hive03, true)
                cw_27.give_up("sq_objective_hive04", sq_objective_hive04, false)
                cw_28.give_up("sq_objective_suppressors01", sq_objective_suppressors01, true)
                cw_29.give_up("sq_objective_suppressors02", sq_objective_suppressors02, true)
                cw_30.give_up("sq_objective_suppressors03", sq_objective_suppressors03, true)
                cw_31.give_up("sq_objective_suppressors04", sq_objective_suppressors04, true)
                cw_32.give_up("sq_objective_suppressors05", sq_objective_suppressors05, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_trash01_hive01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_trash01_hive02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_trash02_fallen03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_playfight_fallen02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_fallen02a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_hive01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_hive03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_suppressors01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_suppressors02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_suppressors03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_suppressors04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_suppressors05:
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
    if sq == sq_trash01_hive01:
        return cw_0.still_for()
    if sq == sq_trash01_hive02:
        return cw_1.still_for()
    if sq == sq_trash01_hive03:
        return cw_2.still_for()
    if sq == sq_trash01_fallen01:
        return cw_3.still_for()
    if sq == sq_trash02_fallen01:
        return cw_4.still_for()
    if sq == sq_trash02_fallen02:
        return cw_5.still_for()
    if sq == sq_trash02_fallen03:
        return cw_6.still_for()
    if sq == sq_playfight_fallen01:
        return cw_7.still_for()
    if sq == sq_playfight_fallen02:
        return cw_8.still_for()
    if sq == sq_playfight_hive01:
        return cw_9.still_for()
    if sq == sq_playfight_hive02:
        return cw_10.still_for()
    if sq == sq_objective_fallen01a:
        return cw_11.still_for()
    if sq == sq_objective_fallen01b:
        return cw_12.still_for()
    if sq == sq_objective_fallen01c:
        return cw_13.still_for()
    if sq == sq_objective_fallen01d:
        return cw_14.still_for()
    if sq == sq_objective_fallen01e:
        return cw_15.still_for()
    if sq == sq_objective_fallen02a:
        return cw_16.still_for()
    if sq == sq_objective_fallen02b:
        return cw_17.still_for()
    if sq == sq_objective_fallen02c:
        return cw_18.still_for()
    if sq == sq_objective_fallen02d:
        return cw_19.still_for()
    if sq == sq_objective_fallen02e:
        return cw_20.still_for()
    if sq == sq_objective_fallen03a:
        return cw_21.still_for()
    if sq == sq_objective_fallen03b:
        return cw_22.still_for()
    if sq == sq_objective_fallen03c:
        return cw_23.still_for()
    if sq == sq_objective_hive01:
        return cw_24.still_for()
    if sq == sq_objective_hive02:
        return cw_25.still_for()
    if sq == sq_objective_hive03:
        return cw_26.still_for()
    if sq == sq_objective_hive04:
        return cw_27.still_for()
    if sq == sq_objective_suppressors01:
        return cw_28.still_for()
    if sq == sq_objective_suppressors02:
        return cw_29.still_for()
    if sq == sq_objective_suppressors03:
        return cw_30.still_for()
    if sq == sq_objective_suppressors04:
        return cw_31.still_for()
    if sq == sq_objective_suppressors05:
        return cw_32.still_for()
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

# The Ghost scan: the console is armed for the players and its use raises the cage (the two cage objects).
def arm_scan():
    sp_placement_array.arm()

def scan_used():
    return sp_placement_array.used()

def start_scan():
    o_ghost_scan_cage_orb.create()
    o_ghost_scan_cage_cyln.create()

def end_scan():
    sp_placement_array.disarm()
    o_ghost_scan_cage_orb.delete_object()
    o_ghost_scan_cage_cyln.delete_object()

def begin_trash():
    sc_trash.wake()

script sc_trash():
    sq_trash01_hive01.set_objective(obj_trash)
    sq_trash01_hive01.set_task("0xB4EF6164")
    carry_mark(sq_trash01_hive01)
    sq_trash01_hive01.place()
    sq_trash01_hive02.set_objective(obj_trash)
    sq_trash01_hive02.set_task("0xFE049731")
    carry_mark(sq_trash01_hive02)
    sq_trash01_hive02.place()
    sq_trash01_hive03.set_objective(obj_trash)
    sq_trash01_hive03.set_task("0xAB7A7F89")
    carry_mark(sq_trash01_hive03)
    sq_trash01_hive03.place()
    sq_trash01_fallen01.set_objective(obj_trash)
    sq_trash01_fallen01.set_task("0x7B0A0B67")
    carry_mark(sq_trash01_fallen01)
    sq_trash01_fallen01.place()
    sleep_until(squads_dead([sq_trash01_hive01, sq_trash01_hive02, sq_trash01_hive03, sq_trash01_fallen01], []))
    sq_trash02_fallen01.set_objective(obj_refinery_trash)
    sq_trash02_fallen01.set_task("0x86F5772D")
    carry_mark(sq_trash02_fallen01)
    sq_trash02_fallen01.place()
    sq_trash02_fallen02.set_objective(obj_refinery_trash)
    sq_trash02_fallen02.set_task("0xC8966C13")
    carry_mark(sq_trash02_fallen02)
    sq_trash02_fallen02.place()
    sq_trash02_fallen03.set_objective(obj_refinery_trash)
    sq_trash02_fallen03.set_task("0xC8966C10")
    carry_mark(sq_trash02_fallen03)
    sq_trash02_fallen03.place()
    sleep_until(squads_dead([sq_trash02_fallen01, sq_trash02_fallen02, sq_trash02_fallen03], []))
    trash_done = true

def trash_cleared():
    return trash_done

def begin_playfight():
    sc_playfight.wake()

script sc_playfight():
    sq_playfight_fallen01.set_objective(obj_refinery_playfight)
    sq_playfight_fallen01.set_task("ground_fallen")
    carry_mark(sq_playfight_fallen01)
    sq_playfight_fallen01.place()
    sq_playfight_fallen02.set_objective(obj_refinery_playfight)
    sq_playfight_fallen02.set_task("snipers")
    carry_mark(sq_playfight_fallen02)
    sq_playfight_fallen02.place()
    sq_playfight_hive01.set_objective(obj_refinery_playfight)
    sq_playfight_hive01.set_task("hive01")
    carry_mark(sq_playfight_hive01)
    sq_playfight_hive01.place()
    sq_playfight_hive02.set_objective(obj_refinery_playfight)
    sq_playfight_hive02.set_task("hive02")
    carry_mark(sq_playfight_hive02)
    sq_playfight_hive02.place()
    sleep_until(squads_dead([sq_playfight_fallen01, sq_playfight_fallen02, sq_playfight_hive01, sq_playfight_hive02], []))
    playfight_done = true

def playfight_cleared():
    return playfight_done

def begin_objective():
    sc_objective.wake()

# Three Fallen rounds (the captain major is in the last); then the Hive and the suppressors.
script sc_objective():
    sq_objective_fallen01a.set_objective(obj_refinery_objective)
    sq_objective_fallen01a.set_task("0x10F523DB")
    carry_mark(sq_objective_fallen01a)
    sq_objective_fallen01a.place()
    sq_objective_fallen01b.set_objective(obj_refinery_objective)
    sq_objective_fallen01b.set_task("0x10F523DC")
    carry_mark(sq_objective_fallen01b)
    sq_objective_fallen01b.place()
    sq_objective_fallen01c.set_objective(obj_refinery_objective)
    sq_objective_fallen01c.set_task("0x10F523D8")
    carry_mark(sq_objective_fallen01c)
    sq_objective_fallen01c.place()
    sq_objective_fallen01d.set_objective(obj_refinery_objective)
    sq_objective_fallen01d.set_task("wave01d")
    carry_mark(sq_objective_fallen01d)
    sq_objective_fallen01d.place()
    sq_objective_fallen01e.set_objective(obj_refinery_objective)
    sq_objective_fallen01e.set_task("wave01e")
    carry_mark(sq_objective_fallen01e)
    sq_objective_fallen01e.place()
    sleep_until(squads_dead([sq_objective_fallen01a, sq_objective_fallen01b, sq_objective_fallen01c, sq_objective_fallen01d, sq_objective_fallen01e], []))
    sq_objective_fallen02a.set_objective(obj_refinery_objective)
    sq_objective_fallen02a.set_task("wave02a")
    carry_mark(sq_objective_fallen02a)
    sq_objective_fallen02a.place()
    sq_objective_fallen02b.set_objective(obj_refinery_objective)
    sq_objective_fallen02b.set_task("0x54B63915")
    carry_mark(sq_objective_fallen02b)
    sq_objective_fallen02b.place()
    sq_objective_fallen02c.set_objective(obj_refinery_objective)
    sq_objective_fallen02c.set_task("wave02a")
    carry_mark(sq_objective_fallen02c)
    sq_objective_fallen02c.place()
    sq_objective_fallen02d.set_objective(obj_refinery_objective)
    sq_objective_fallen02d.set_task("wave02_rush")
    carry_mark(sq_objective_fallen02d)
    sq_objective_fallen02d.place()
    sq_objective_fallen02e.set_objective(obj_refinery_objective)
    sq_objective_fallen02e.set_task("0xE85AA53A")
    carry_mark(sq_objective_fallen02e)
    sq_objective_fallen02e.place()
    sleep_until(squads_dead([sq_objective_fallen02a, sq_objective_fallen02b, sq_objective_fallen02c, sq_objective_fallen02d, sq_objective_fallen02e], []))
    sq_objective_fallen03a.set_objective(obj_refinery_objective)
    sq_objective_fallen03a.set_task("0xC50F8E40")
    carry_mark(sq_objective_fallen03a)
    sq_objective_fallen03a.place()
    sq_objective_fallen03b.set_objective(obj_refinery_objective)
    sq_objective_fallen03b.set_task("0x0EF520F2")
    carry_mark(sq_objective_fallen03b)
    sq_objective_fallen03b.place()
    sq_objective_fallen03c.set_objective(obj_refinery_objective)
    sq_objective_fallen03c.set_task("wave03c")
    carry_mark(sq_objective_fallen03c)
    sq_objective_fallen03c.place()
    wait_fall(sq_objective_fallen03c__captain_major)
    sleep_until(squads_dead([sq_objective_fallen03a, sq_objective_fallen03b, sq_objective_fallen03c], []))
    sq_objective_hive01.set_objective(obj_refinery_objective)
    sq_objective_hive01.set_task("0x0EF520F0")
    carry_mark(sq_objective_hive01)
    sq_objective_hive01.place()
    sq_objective_hive02.set_objective(obj_refinery_objective)
    sq_objective_hive02.set_task("0x8BF42CC3")
    carry_mark(sq_objective_hive02)
    sq_objective_hive02.place()
    sq_objective_hive03.set_objective(obj_refinery_objective)
    sq_objective_hive03.set_task("0x8BF42CC0")
    carry_mark(sq_objective_hive03)
    sq_objective_hive03.place()
    sq_objective_hive04.set_objective(obj_refinery_objective)
    sq_objective_hive04.set_task("0x8BF42CC1")
    carry_mark(sq_objective_hive04)
    sq_objective_hive04.place()
    sq_objective_suppressors01.set_objective(obj_refinery_objective)
    sq_objective_suppressors01.set_task("0x8BF42CC6")
    carry_mark(sq_objective_suppressors01)
    sq_objective_suppressors01.place()
    sq_objective_suppressors02.set_objective(obj_refinery_objective)
    sq_objective_suppressors02.set_task("0xCFA272AD")
    carry_mark(sq_objective_suppressors02)
    sq_objective_suppressors02.place()
    sq_objective_suppressors03.set_objective(obj_refinery_objective)
    sq_objective_suppressors03.set_task("suppression")
    carry_mark(sq_objective_suppressors03)
    sq_objective_suppressors03.place()
    sq_objective_suppressors04.set_objective(obj_refinery_objective)
    sq_objective_suppressors04.set_task("0xCFA272A9")
    carry_mark(sq_objective_suppressors04)
    sq_objective_suppressors04.place()
    sq_objective_suppressors05.set_objective(obj_refinery_objective)
    sq_objective_suppressors05.set_task("0xCFA272AC")
    carry_mark(sq_objective_suppressors05)
    sq_objective_suppressors05.place()
    sleep_until(squads_dead([sq_objective_hive01, sq_objective_hive02, sq_objective_hive03, sq_objective_hive04, sq_objective_suppressors01, sq_objective_suppressors02, sq_objective_suppressors03, sq_objective_suppressors04, sq_objective_suppressors05], []))
    objective_done = true

def objective_cleared():
    return objective_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_trash01_hive01.area_entered()

# objects of the area: the rows are the content's, the step they are placed in is ours
def place_area_2():
    o_fallen_tripwire[0].create()
    o_fallen_tripwire[1].create()
    o_fallen_tripwire[2].create()
    o_fallen_tripwire[3].create()
    o_fallen_tripwire[4].create()
    o_fallen_tripwire[5].create()
    o_fallen_tripwire_behavior[0].create()
    o_fallen_tripwire_behavior[1].create()
    o_fallen_tripwire_behavior[2].create()
    o_fallen_tripwire_behavior[3].create()
    o_siva_cloud_train[0].o_siva_tendril_cloud.create()
    o_siva_cloud_train[1].o_siva_tendril_cloud.create()
    o_siva_cloud_train[2].o_siva_tendril_cloud.create()
    o_siva_cloud_train[3].o_siva_tendril_cloud.create()
    o_siva_cloud_train[4].o_siva_tendril_cloud.create()
    o_siva_cloud_train[5].o_siva_tendril_cloud.create()
    o_siva_cloud_train[6].o_siva_tendril_cloud.create()
    o_siva_cloud_train[7].o_siva_tendril_cloud.create()
    o_siva_cloud_train[8].o_siva_tendril_cloud.create()
    o_siva_cloud_train[9].o_siva_tendril_cloud.create()
    o_siva_cloud_train[10].o_siva_tendril_cloud.create()
    o_siva_cloud_train[11].o_siva_tendril_cloud.create()
    o_siva_cloud_train[12].o_siva_tendril_cloud.create()
    o_siva_cloud_train[13].o_siva_tendril_cloud.create()
    o_siva_cloud_train[14].o_siva_tendril_cloud.create()
    o_siva_cloud_train[15].o_siva_tendril_cloud.create()
    o_siva_cloud_train[16].o_siva_tendril_cloud.create()
    o_siva_cloud_train[17].o_siva_tendril_cloud.create()
    o_siva_cloud_train[18].o_siva_tendril_cloud.create()
    o_siva_cloud_train[19].o_siva_tendril_cloud.create()
    o_siva_cloud_train[20].o_siva_tendril_cloud.create()

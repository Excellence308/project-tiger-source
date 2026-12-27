# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\cosmo_portal_1\cosmo_portal_1\enc_refinery_portal1.es
#
# The refinery: the encounter of phase01 to phase03 (slice set 152). The trash squads, the Fallen
# and Hive playfight, the three laser webs with their nut blocks and behaviour objects, the
# console (sp_placement_array) with the Ghost's scan cage, and three waves: suppressors01-03 with
# fallen01a and 01b, then 01c once 3 or fewer of a and b are left, then the Shank squads fallen01d
# and 01e once a, b and c are down; then the fallen02 squads; then the Hive squads and the
# fallen03 with suppressors04 and 05 (their captain is in fallen03c). One web falls after each
# wave. The order of the console, the first wave and the webs is the original's. STAND-INS (ours):
# which squads make waves two and three; the web falls on the death of its whole wave, except that
# no clock ends a wave that is being fought (a squad the client never reports is carried on by the
# shared wait, and a wave in which nothing changes for 180 s goes on; the tank and the boss
# never); a console not used within 180 s of the fight before it ending starts the scan by itself,
# so an unreported use is never a dead end. Also ours: which squad takes which task of the
# bundle's AI objectives (tools/strike-gen/lair_orders.mjs). Not written: the laser web's pusher,
# the squad groups and the firing areas.

@activity_bundle("enc_refinery_portal1")
bool scanning = false
object o_laserweb01
object o_laserweb_nutblock0101
object o_laserweb_behavior0101
object o_laserweb_nutblock0102
object o_laserweb_behavior0102
object o_laserweb02
object o_laserweb_nutblock0201
object o_laserweb_behavior0201
object o_laserweb_nutblock0202
object o_laserweb_behavior0202
object o_laserweb_nutblock0203
object o_laserweb_behavior0203
object o_laserweb03
object o_laserweb_nutblock0301
object o_laserweb_behavior0301
object o_laserweb_nutblock0302
object o_laserweb_behavior0302
object o_ghost_scan_cage_orb
object o_ghost_scan_cage_cyln
squad sq_trash01_hive01
squad sq_trash01_hive02
squad sq_trash01_hive03
squad sq_trash01_fallen01
objective obj_trash
squad sq_playfight_fallen01
squad sq_playfight_fallen02
squad sq_playfight_hive01
squad sq_playfight_hive02
objective obj_refinery_playfight
squad sq_trash02_fallen01
squad sq_trash02_fallen02
squad sq_trash02_fallen03
objective obj_refinery_trash
squad sq_objective_suppressors01
squad sq_objective_suppressors02
squad sq_objective_suppressors03
squad sq_objective_fallen01a
squad sq_objective_fallen01b
objective obj_refinery_objective
squad sq_objective_fallen01c
squad sq_objective_fallen01d
squad sq_objective_fallen01e
squad sq_objective_fallen02a
squad sq_objective_fallen02b
squad sq_objective_fallen02c
squad sq_objective_fallen02d
squad sq_objective_fallen02e
squad sq_objective_hive01
squad sq_objective_hive02
squad sq_objective_hive03
squad sq_objective_hive04
squad sq_objective_fallen03a
squad sq_objective_fallen03b
squad sq_objective_fallen03c
squad sq_objective_suppressors04
squad sq_objective_suppressors05
cosmo_portal_1_interact sp_placement_array
cosmo_portal_1_squadwait cw_0
cosmo_portal_1_squadwait cw_1
cosmo_portal_1_squadwait cw_2
cosmo_portal_1_squadwait cw_3
cosmo_portal_1_squadwait cw_4
cosmo_portal_1_squadwait cw_5
cosmo_portal_1_squadwait cw_6
cosmo_portal_1_squadwait cw_7
cosmo_portal_1_squadwait cw_8
cosmo_portal_1_squadwait cw_9
cosmo_portal_1_squadwait cw_10
cosmo_portal_1_squadwait cw_11
cosmo_portal_1_squadwait cw_12
cosmo_portal_1_squadwait cw_13
cosmo_portal_1_squadwait cw_14
cosmo_portal_1_squadwait cw_15
cosmo_portal_1_squadwait cw_17
cosmo_portal_1_squadwait cw_18
cosmo_portal_1_squadwait cw_19
cosmo_portal_1_squadwait cw_20
cosmo_portal_1_squadwait cw_21
cosmo_portal_1_squadwait cw_22
cosmo_portal_1_squadwait cw_23
cosmo_portal_1_squadwait cw_24
cosmo_portal_1_squadwait cw_25
cosmo_portal_1_squadwait cw_26
cosmo_portal_1_squadwait cw_27
cosmo_portal_1_squadwait cw_28
cosmo_portal_1_squadwait cw_29
encounter_handle bundle_c65adeef  # recorded sequences

def arm_squad(sq):
    pass

# The wait on a squad (ours, see cosmo_portal_1_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_trash01_hive01:
        cw_0.mark()
    if sq == sq_trash01_hive02:
        cw_1.mark()
    if sq == sq_trash01_hive03:
        cw_2.mark()
    if sq == sq_trash01_fallen01:
        cw_3.mark()
    if sq == sq_playfight_fallen01:
        cw_4.mark()
    if sq == sq_playfight_fallen02:
        cw_5.mark()
    if sq == sq_playfight_hive01:
        cw_6.mark()
    if sq == sq_playfight_hive02:
        cw_7.mark()
    if sq == sq_objective_fallen01a:
        cw_8.mark()
    if sq == sq_objective_fallen01b:
        cw_9.mark()
    if sq == sq_objective_fallen01c:
        cw_10.mark()
    if sq == sq_objective_fallen01d:
        cw_11.mark()
    if sq == sq_objective_fallen01e:
        cw_12.mark()
    if sq == sq_objective_suppressors01:
        cw_13.mark()
    if sq == sq_objective_suppressors02:
        cw_14.mark()
    if sq == sq_objective_suppressors03:
        cw_15.mark()
    if sq == sq_objective_fallen02b:
        cw_17.mark()
    if sq == sq_objective_fallen02c:
        cw_18.mark()
    if sq == sq_objective_fallen02d:
        cw_19.mark()
    if sq == sq_objective_fallen02e:
        cw_20.mark()
    if sq == sq_objective_hive01:
        cw_21.mark()
    if sq == sq_objective_hive02:
        cw_22.mark()
    if sq == sq_objective_hive03:
        cw_23.mark()
    if sq == sq_objective_hive04:
        cw_24.mark()
    if sq == sq_objective_fallen03a:
        cw_25.mark()
    if sq == sq_objective_fallen03b:
        cw_26.mark()
    if sq == sq_objective_fallen03c:
        cw_27.mark()
    if sq == sq_objective_suppressors04:
        cw_28.mark()
    if sq == sq_objective_suppressors05:
        cw_29.mark()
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
    if sq == sq_playfight_fallen01:
        return cw_4.gone(sq_playfight_fallen01, "sq_playfight_fallen01", false, "")
    if sq == sq_playfight_fallen02:
        return cw_5.gone(sq_playfight_fallen02, "sq_playfight_fallen02", false, "")
    if sq == sq_playfight_hive01:
        return cw_6.gone(sq_playfight_hive01, "sq_playfight_hive01", false, "")
    if sq == sq_playfight_hive02:
        return cw_7.gone(sq_playfight_hive02, "sq_playfight_hive02", false, "")
    if sq == sq_objective_fallen01a:
        return cw_8.gone(sq_objective_fallen01a, "sq_objective_fallen01a", false, "")
    if sq == sq_objective_fallen01b:
        return cw_9.gone(sq_objective_fallen01b, "sq_objective_fallen01b", false, "")
    if sq == sq_objective_fallen01c:
        return cw_10.gone(sq_objective_fallen01c, "sq_objective_fallen01c", false, "")
    if sq == sq_objective_fallen01d:
        return cw_11.gone(sq_objective_fallen01d, "sq_objective_fallen01d", false, "")
    if sq == sq_objective_fallen01e:
        return cw_12.gone(sq_objective_fallen01e, "sq_objective_fallen01e", false, "")
    if sq == sq_objective_suppressors01:
        return cw_13.gone(sq_objective_suppressors01, "sq_objective_suppressors01", false, "")
    if sq == sq_objective_suppressors02:
        return cw_14.gone(sq_objective_suppressors02, "sq_objective_suppressors02", false, "")
    if sq == sq_objective_suppressors03:
        return cw_15.gone(sq_objective_suppressors03, "sq_objective_suppressors03", false, "")
    if sq == sq_objective_fallen02b:
        return cw_17.gone(sq_objective_fallen02b, "sq_objective_fallen02b", false, "")
    if sq == sq_objective_fallen02c:
        return cw_18.gone(sq_objective_fallen02c, "sq_objective_fallen02c", false, "")
    if sq == sq_objective_fallen02d:
        return cw_19.gone(sq_objective_fallen02d, "sq_objective_fallen02d", false, "")
    if sq == sq_objective_fallen02e:
        return cw_20.gone(sq_objective_fallen02e, "sq_objective_fallen02e", false, "")
    if sq == sq_objective_hive01:
        return cw_21.gone(sq_objective_hive01, "sq_objective_hive01", false, "")
    if sq == sq_objective_hive02:
        return cw_22.gone(sq_objective_hive02, "sq_objective_hive02", false, "")
    if sq == sq_objective_hive03:
        return cw_23.gone(sq_objective_hive03, "sq_objective_hive03", false, "")
    if sq == sq_objective_hive04:
        return cw_24.gone(sq_objective_hive04, "sq_objective_hive04", false, "")
    if sq == sq_objective_fallen03a:
        return cw_25.gone(sq_objective_fallen03a, "sq_objective_fallen03a", false, "")
    if sq == sq_objective_fallen03b:
        return cw_26.gone(sq_objective_fallen03b, "sq_objective_fallen03b", false, "")
    if sq == sq_objective_fallen03c:
        return cw_27.gone(sq_objective_fallen03c, "sq_objective_fallen03c", false, "")
    if sq == sq_objective_suppressors04:
        return cw_28.gone(sq_objective_suppressors04, "sq_objective_suppressors04", false, "")
    if sq == sq_objective_suppressors05:
        return cw_29.gone(sq_objective_suppressors05, "sq_objective_suppressors05", false, "")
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
        held = cw_4.observe(sq_playfight_fallen01, "sq_playfight_fallen01", false, "") or held
        held = cw_5.observe(sq_playfight_fallen02, "sq_playfight_fallen02", false, "") or held
        held = cw_6.observe(sq_playfight_hive01, "sq_playfight_hive01", false, "") or held
        held = cw_7.observe(sq_playfight_hive02, "sq_playfight_hive02", false, "") or held
        held = cw_8.observe(sq_objective_fallen01a, "sq_objective_fallen01a", false, "") or held
        held = cw_9.observe(sq_objective_fallen01b, "sq_objective_fallen01b", false, "") or held
        held = cw_10.observe(sq_objective_fallen01c, "sq_objective_fallen01c", false, "") or held
        held = cw_11.observe(sq_objective_fallen01d, "sq_objective_fallen01d", false, "") or held
        held = cw_12.observe(sq_objective_fallen01e, "sq_objective_fallen01e", false, "") or held
        held = cw_13.observe(sq_objective_suppressors01, "sq_objective_suppressors01", false, "") or held
        held = cw_14.observe(sq_objective_suppressors02, "sq_objective_suppressors02", false, "") or held
        held = cw_15.observe(sq_objective_suppressors03, "sq_objective_suppressors03", false, "") or held
        held = cw_17.observe(sq_objective_fallen02b, "sq_objective_fallen02b", false, "") or held
        held = cw_18.observe(sq_objective_fallen02c, "sq_objective_fallen02c", false, "") or held
        held = cw_19.observe(sq_objective_fallen02d, "sq_objective_fallen02d", false, "") or held
        held = cw_20.observe(sq_objective_fallen02e, "sq_objective_fallen02e", false, "") or held
        held = cw_21.observe(sq_objective_hive01, "sq_objective_hive01", false, "") or held
        held = cw_22.observe(sq_objective_hive02, "sq_objective_hive02", false, "") or held
        held = cw_23.observe(sq_objective_hive03, "sq_objective_hive03", false, "") or held
        held = cw_24.observe(sq_objective_hive04, "sq_objective_hive04", false, "") or held
        held = cw_25.observe(sq_objective_fallen03a, "sq_objective_fallen03a", false, "") or held
        held = cw_26.observe(sq_objective_fallen03b, "sq_objective_fallen03b", false, "") or held
        held = cw_27.observe(sq_objective_fallen03c, "sq_objective_fallen03c", false, "") or held
        held = cw_28.observe(sq_objective_suppressors04, "sq_objective_suppressors04", false, "") or held
        held = cw_29.observe(sq_objective_suppressors05, "sq_objective_suppressors05", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("cosmo_portal_1: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending():
            if idle_after([sq_trash01_hive01, sq_trash01_hive02, sq_trash01_hive03, sq_trash01_fallen01, sq_playfight_fallen01, sq_playfight_fallen02, sq_playfight_hive01, sq_playfight_hive02, sq_objective_fallen01a, sq_objective_fallen01b, sq_objective_fallen01c, sq_objective_fallen01d, sq_objective_fallen01e, sq_objective_suppressors01, sq_objective_suppressors02, sq_objective_suppressors03, sq_objective_fallen02b, sq_objective_fallen02c, sq_objective_fallen02d, sq_objective_fallen02e, sq_objective_hive01, sq_objective_hive02, sq_objective_hive03, sq_objective_hive04, sq_objective_fallen03a, sq_objective_fallen03b, sq_objective_fallen03c, sq_objective_suppressors04, sq_objective_suppressors05], []) > 0:
                cw_0.give_up("sq_trash01_hive01", sq_trash01_hive01, true)
                cw_1.give_up("sq_trash01_hive02", sq_trash01_hive02, true)
                cw_2.give_up("sq_trash01_hive03", sq_trash01_hive03, false)
                cw_3.give_up("sq_trash01_fallen01", sq_trash01_fallen01, false)
                cw_4.give_up("sq_playfight_fallen01", sq_playfight_fallen01, false)
                cw_5.give_up("sq_playfight_fallen02", sq_playfight_fallen02, true)
                cw_6.give_up("sq_playfight_hive01", sq_playfight_hive01, false)
                cw_7.give_up("sq_playfight_hive02", sq_playfight_hive02, false)
                cw_8.give_up("sq_objective_fallen01a", sq_objective_fallen01a, false)
                cw_9.give_up("sq_objective_fallen01b", sq_objective_fallen01b, false)
                cw_10.give_up("sq_objective_fallen01c", sq_objective_fallen01c, false)
                cw_11.give_up("sq_objective_fallen01d", sq_objective_fallen01d, false)
                cw_12.give_up("sq_objective_fallen01e", sq_objective_fallen01e, false)
                cw_13.give_up("sq_objective_suppressors01", sq_objective_suppressors01, true)
                cw_14.give_up("sq_objective_suppressors02", sq_objective_suppressors02, true)
                cw_15.give_up("sq_objective_suppressors03", sq_objective_suppressors03, true)
                cw_17.give_up("sq_objective_fallen02b", sq_objective_fallen02b, false)
                cw_18.give_up("sq_objective_fallen02c", sq_objective_fallen02c, false)
                cw_19.give_up("sq_objective_fallen02d", sq_objective_fallen02d, false)
                cw_20.give_up("sq_objective_fallen02e", sq_objective_fallen02e, false)
                cw_21.give_up("sq_objective_hive01", sq_objective_hive01, true)
                cw_22.give_up("sq_objective_hive02", sq_objective_hive02, false)
                cw_23.give_up("sq_objective_hive03", sq_objective_hive03, true)
                cw_24.give_up("sq_objective_hive04", sq_objective_hive04, false)
                cw_25.give_up("sq_objective_fallen03a", sq_objective_fallen03a, false)
                cw_26.give_up("sq_objective_fallen03b", sq_objective_fallen03b, false)
                cw_27.give_up("sq_objective_fallen03c", sq_objective_fallen03c, false)
                cw_28.give_up("sq_objective_suppressors04", sq_objective_suppressors04, true)
                cw_29.give_up("sq_objective_suppressors05", sq_objective_suppressors05, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_trash01_hive01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_trash01_hive02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_playfight_fallen02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_suppressors01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_suppressors02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_suppressors03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_hive01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_hive03:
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
    if sq == sq_playfight_fallen01:
        return cw_4.still_for()
    if sq == sq_playfight_fallen02:
        return cw_5.still_for()
    if sq == sq_playfight_hive01:
        return cw_6.still_for()
    if sq == sq_playfight_hive02:
        return cw_7.still_for()
    if sq == sq_objective_fallen01a:
        return cw_8.still_for()
    if sq == sq_objective_fallen01b:
        return cw_9.still_for()
    if sq == sq_objective_fallen01c:
        return cw_10.still_for()
    if sq == sq_objective_fallen01d:
        return cw_11.still_for()
    if sq == sq_objective_fallen01e:
        return cw_12.still_for()
    if sq == sq_objective_suppressors01:
        return cw_13.still_for()
    if sq == sq_objective_suppressors02:
        return cw_14.still_for()
    if sq == sq_objective_suppressors03:
        return cw_15.still_for()
    if sq == sq_objective_fallen02b:
        return cw_17.still_for()
    if sq == sq_objective_fallen02c:
        return cw_18.still_for()
    if sq == sq_objective_fallen02d:
        return cw_19.still_for()
    if sq == sq_objective_fallen02e:
        return cw_20.still_for()
    if sq == sq_objective_hive01:
        return cw_21.still_for()
    if sq == sq_objective_hive02:
        return cw_22.still_for()
    if sq == sq_objective_hive03:
        return cw_23.still_for()
    if sq == sq_objective_hive04:
        return cw_24.still_for()
    if sq == sq_objective_fallen03a:
        return cw_25.still_for()
    if sq == sq_objective_fallen03b:
        return cw_26.still_for()
    if sq == sq_objective_fallen03c:
        return cw_27.still_for()
    if sq == sq_objective_suppressors04:
        return cw_28.still_for()
    if sq == sq_objective_suppressors05:
        return cw_29.still_for()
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

def fight_idle(squads, groups):
    if lone_up(squads, groups):
        return false
    after = idle_after(squads, groups)
    if after == 180:
        print("cosmo_portal_1: nothing changed in this fight for 180 s, going on")
    if after == 240:
        print("cosmo_portal_1: nothing changed in this fight for 240 s with one body left, going on")
    return after > 0

def squads_spent(squads, groups):
    if squads_dead(squads, groups):
        return true
    return fight_idle(squads, groups)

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

int waves = 0

def raise_grid():
    o_laserweb01.create()
    o_laserweb_nutblock0101.create()
    o_laserweb_behavior0101.create()
    o_laserweb_nutblock0102.create()
    o_laserweb_behavior0102.create()
    o_laserweb02.create()
    o_laserweb_nutblock0201.create()
    o_laserweb_behavior0201.create()
    o_laserweb_nutblock0202.create()
    o_laserweb_behavior0202.create()
    o_laserweb_nutblock0203.create()
    o_laserweb_behavior0203.create()
    o_laserweb03.create()
    o_laserweb_nutblock0301.create()
    o_laserweb_behavior0301.create()
    o_laserweb_nutblock0302.create()
    o_laserweb_behavior0302.create()

def place_trash():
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

def place_playfight():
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

def place_exit_trash():
    sq_trash02_fallen01.set_objective(obj_refinery_trash)
    sq_trash02_fallen01.set_task("0x86F5772D")
    sq_trash02_fallen01.place()
    sq_trash02_fallen02.set_objective(obj_refinery_trash)
    sq_trash02_fallen02.set_task("0xC8966C13")
    sq_trash02_fallen02.place()
    sq_trash02_fallen03.set_objective(obj_refinery_trash)
    sq_trash02_fallen03.set_task("0xC8966C10")
    sq_trash02_fallen03.place()

def begin_waves():
    sc_waves.wake()

script sc_waves():
    sp_placement_array.arm()
    # stand-in, ours: never a dead end, and the countdown starts only once the fight before the console is over
    sleep_until(sp_placement_array.used() or squads_spent([sq_trash01_hive01, sq_trash01_hive02, sq_trash01_hive03, sq_trash01_fallen01, sq_playfight_fallen01, sq_playfight_fallen02, sq_playfight_hive01, sq_playfight_hive02], []))
    sleep_until_timeout(sp_placement_array.used(), 180)
    sp_placement_array.disarm()
    sp_placement_array._object.set_device_position(0.1)
    sleep(1)
    o_ghost_scan_cage_orb.create()
    o_ghost_scan_cage_cyln.create()
    scanning = true
    sleep(5)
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
    sq_objective_fallen01a.set_objective(obj_refinery_objective)
    sq_objective_fallen01a.set_task("0x10F523DB")
    carry_mark(sq_objective_fallen01a)
    sq_objective_fallen01a.place()
    sq_objective_fallen01b.set_objective(obj_refinery_objective)
    sq_objective_fallen01b.set_task("0x10F523DC")
    carry_mark(sq_objective_fallen01b)
    sq_objective_fallen01b.place()
    # stand-in, ours: a 0 reported before a squad has spawned is not a loss
    sleep_until_timeout(sq_objective_fallen01a.was_reported_alive() and sq_objective_fallen01b.was_reported_alive(), 15)
    sleep_until(sq_objective_fallen01a.alive_count() + sq_objective_fallen01b.alive_count() <= 3 or squads_spent([sq_objective_fallen01a, sq_objective_fallen01b], []))
    sq_objective_fallen01c.set_objective(obj_refinery_objective)
    sq_objective_fallen01c.set_task("0x10F523D8")
    carry_mark(sq_objective_fallen01c)
    sq_objective_fallen01c.place()
    sleep_until(squads_spent([sq_objective_fallen01a, sq_objective_fallen01b, sq_objective_fallen01c], []))
    sq_objective_fallen01d.set_objective(obj_refinery_objective)
    sq_objective_fallen01d.set_task("wave01d")
    carry_mark(sq_objective_fallen01d)
    sq_objective_fallen01d.place()
    sq_objective_fallen01e.set_objective(obj_refinery_objective)
    sq_objective_fallen01e.set_task("wave01e")
    carry_mark(sq_objective_fallen01e)
    sq_objective_fallen01e.place()
    sleep_until(squads_spent([sq_objective_fallen01d, sq_objective_fallen01e], []))
    sleep_until(squads_spent([sq_objective_suppressors01, sq_objective_suppressors02, sq_objective_suppressors03], []))
    sleep(3)
    o_laserweb01.delete_object()
    o_laserweb_nutblock0101.delete_object()
    o_laserweb_behavior0101.delete_object()
    o_laserweb_nutblock0102.delete_object()
    o_laserweb_behavior0102.delete_object()
    waves = 1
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
    sleep_until(squads_spent([sq_objective_fallen02b, sq_objective_fallen02c, sq_objective_fallen02d, sq_objective_fallen02e], []))
    sleep(3)
    o_laserweb02.delete_object()
    o_laserweb_nutblock0201.delete_object()
    o_laserweb_behavior0201.delete_object()
    o_laserweb_nutblock0202.delete_object()
    o_laserweb_behavior0202.delete_object()
    o_laserweb_nutblock0203.delete_object()
    o_laserweb_behavior0203.delete_object()
    waves = 2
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
    sleep_until(squads_spent([sq_objective_hive01, sq_objective_hive02, sq_objective_hive03, sq_objective_hive04], []))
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
    sq_objective_suppressors04.set_objective(obj_refinery_objective)
    sq_objective_suppressors04.set_task("0xCFA272A9")
    carry_mark(sq_objective_suppressors04)
    sq_objective_suppressors04.place()
    sq_objective_suppressors05.set_objective(obj_refinery_objective)
    sq_objective_suppressors05.set_task("0xCFA272AC")
    carry_mark(sq_objective_suppressors05)
    sq_objective_suppressors05.place()
    sleep_until(squads_spent([sq_objective_fallen03a, sq_objective_fallen03b, sq_objective_fallen03c, sq_objective_suppressors04, sq_objective_suppressors05], []))
    sleep(2)
    o_ghost_scan_cage_orb.delete_object()
    o_ghost_scan_cage_cyln.delete_object()
    sp_placement_array._object.set_device_position(1)  # the scan is done
    sleep(1)
    o_laserweb03.delete_object()
    o_laserweb_nutblock0301.delete_object()
    o_laserweb_behavior0301.delete_object()
    o_laserweb_nutblock0302.delete_object()
    o_laserweb_behavior0302.delete_object()
    waves = 3

def scan_started():
    return scanning

def wave_count():
    return waves

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_trash01_hive01.area_entered()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_playfight_hive01.was_reported_alive())
    sleep_until(sq_playfight_hive01.alive_count() == 0)
    sleep(0.8)
    bundle_c65adeef.s01_xx45.cue_start()
# end of recorded sequences

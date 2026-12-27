# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_mutt\mission_mutt\bundle_5ea85051.es
#
# The ship: the bundle 0x5ea85051 (slice set 136; no name found for it). Written: its 16 squads
# (the exterior ground, sniper, ship infantry and anchor squads; the halls' two squads; the
# engines' front, mid, anchor, shank, crawler and swinger squads), in three steps by the names,
# and its two tanker objects (mutt_tanker_destroy_object[0] and [1]). Not written: the ship doors,
# the terminals' holder, carry, receptacle and interact objects, the cable object, the three
# triggers and the three objectives: nothing says what places them.

@activity_bundle(0x5ea85051)
bool ship_done = false
static_array<object, 2> mutt_tanker_destroy_object
squad exterior_ground_inf01_squad
squad exterior_ground_inf02_squad
squad exterior_ship_sniper01_squad
squad exterior_ship_inf01_squad
squad exterior_ship_anchor01_squad
squad halls_fallen_inf01_squad
squad halls_fallen_inf02_squad
squad engines_fallen_front01_squad
squad engines_fallen_mid01_squad
squad engines_fallen_mid02_squad
squad engines_fallen_anchor01_squad
squad engines_fallen_anchor02_squad
squad engines_fallen_shanks_left_squad
squad engines_fallen_crawler1_squad
squad engines_fallen_crawler2_squad
squad engines_fallen_swinger1_squad
mission_mutt_squadwait cw_0
mission_mutt_squadwait cw_1
mission_mutt_squadwait cw_2
mission_mutt_squadwait cw_3
mission_mutt_squadwait cw_4
mission_mutt_squadwait cw_5
mission_mutt_squadwait cw_6
mission_mutt_squadwait cw_7
mission_mutt_squadwait cw_8
mission_mutt_squadwait cw_9
mission_mutt_squadwait cw_10
mission_mutt_squadwait cw_11
mission_mutt_squadwait cw_12
mission_mutt_squadwait cw_13
mission_mutt_squadwait cw_14
mission_mutt_squadwait cw_15

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_mutt_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == exterior_ground_inf01_squad:
        cw_0.mark()
    if sq == exterior_ground_inf02_squad:
        cw_1.mark()
    if sq == exterior_ship_sniper01_squad:
        cw_2.mark()
    if sq == exterior_ship_inf01_squad:
        cw_3.mark()
    if sq == exterior_ship_anchor01_squad:
        cw_4.mark()
    if sq == halls_fallen_inf01_squad:
        cw_5.mark()
    if sq == halls_fallen_inf02_squad:
        cw_6.mark()
    if sq == engines_fallen_front01_squad:
        cw_7.mark()
    if sq == engines_fallen_mid01_squad:
        cw_8.mark()
    if sq == engines_fallen_mid02_squad:
        cw_9.mark()
    if sq == engines_fallen_anchor01_squad:
        cw_10.mark()
    if sq == engines_fallen_anchor02_squad:
        cw_11.mark()
    if sq == engines_fallen_shanks_left_squad:
        cw_12.mark()
    if sq == engines_fallen_crawler1_squad:
        cw_13.mark()
    if sq == engines_fallen_crawler2_squad:
        cw_14.mark()
    if sq == engines_fallen_swinger1_squad:
        cw_15.mark()
    pass

def squad_gone(sq):
    if sq == exterior_ground_inf01_squad:
        return cw_0.gone(exterior_ground_inf01_squad, "exterior_ground_inf01_squad", false, "")
    if sq == exterior_ground_inf02_squad:
        return cw_1.gone(exterior_ground_inf02_squad, "exterior_ground_inf02_squad", false, "")
    if sq == exterior_ship_sniper01_squad:
        return cw_2.gone(exterior_ship_sniper01_squad, "exterior_ship_sniper01_squad", false, "")
    if sq == exterior_ship_inf01_squad:
        return cw_3.gone(exterior_ship_inf01_squad, "exterior_ship_inf01_squad", false, "")
    if sq == exterior_ship_anchor01_squad:
        return cw_4.gone(exterior_ship_anchor01_squad, "exterior_ship_anchor01_squad", false, "")
    if sq == halls_fallen_inf01_squad:
        return cw_5.gone(halls_fallen_inf01_squad, "halls_fallen_inf01_squad", false, "")
    if sq == halls_fallen_inf02_squad:
        return cw_6.gone(halls_fallen_inf02_squad, "halls_fallen_inf02_squad", false, "")
    if sq == engines_fallen_front01_squad:
        return cw_7.gone(engines_fallen_front01_squad, "engines_fallen_front01_squad", false, "")
    if sq == engines_fallen_mid01_squad:
        return cw_8.gone(engines_fallen_mid01_squad, "engines_fallen_mid01_squad", false, "")
    if sq == engines_fallen_mid02_squad:
        return cw_9.gone(engines_fallen_mid02_squad, "engines_fallen_mid02_squad", false, "")
    if sq == engines_fallen_anchor01_squad:
        return cw_10.gone(engines_fallen_anchor01_squad, "engines_fallen_anchor01_squad", false, "")
    if sq == engines_fallen_anchor02_squad:
        return cw_11.gone(engines_fallen_anchor02_squad, "engines_fallen_anchor02_squad", false, "")
    if sq == engines_fallen_shanks_left_squad:
        return cw_12.gone(engines_fallen_shanks_left_squad, "engines_fallen_shanks_left_squad", false, "")
    if sq == engines_fallen_crawler1_squad:
        return cw_13.gone(engines_fallen_crawler1_squad, "engines_fallen_crawler1_squad", false, "")
    if sq == engines_fallen_crawler2_squad:
        return cw_14.gone(engines_fallen_crawler2_squad, "engines_fallen_crawler2_squad", false, "")
    if sq == engines_fallen_swinger1_squad:
        return cw_15.gone(engines_fallen_swinger1_squad, "engines_fallen_swinger1_squad", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(exterior_ground_inf01_squad, "exterior_ground_inf01_squad", false, "") or held
        held = cw_1.observe(exterior_ground_inf02_squad, "exterior_ground_inf02_squad", false, "") or held
        held = cw_2.observe(exterior_ship_sniper01_squad, "exterior_ship_sniper01_squad", false, "") or held
        held = cw_3.observe(exterior_ship_inf01_squad, "exterior_ship_inf01_squad", false, "") or held
        held = cw_4.observe(exterior_ship_anchor01_squad, "exterior_ship_anchor01_squad", false, "") or held
        held = cw_5.observe(halls_fallen_inf01_squad, "halls_fallen_inf01_squad", false, "") or held
        held = cw_6.observe(halls_fallen_inf02_squad, "halls_fallen_inf02_squad", false, "") or held
        held = cw_7.observe(engines_fallen_front01_squad, "engines_fallen_front01_squad", false, "") or held
        held = cw_8.observe(engines_fallen_mid01_squad, "engines_fallen_mid01_squad", false, "") or held
        held = cw_9.observe(engines_fallen_mid02_squad, "engines_fallen_mid02_squad", false, "") or held
        held = cw_10.observe(engines_fallen_anchor01_squad, "engines_fallen_anchor01_squad", false, "") or held
        held = cw_11.observe(engines_fallen_anchor02_squad, "engines_fallen_anchor02_squad", false, "") or held
        held = cw_12.observe(engines_fallen_shanks_left_squad, "engines_fallen_shanks_left_squad", false, "") or held
        held = cw_13.observe(engines_fallen_crawler1_squad, "engines_fallen_crawler1_squad", false, "") or held
        held = cw_14.observe(engines_fallen_crawler2_squad, "engines_fallen_crawler2_squad", false, "") or held
        held = cw_15.observe(engines_fallen_swinger1_squad, "engines_fallen_swinger1_squad", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_mutt: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending():
            if idle_after([exterior_ground_inf01_squad, exterior_ground_inf02_squad, exterior_ship_sniper01_squad, exterior_ship_inf01_squad, exterior_ship_anchor01_squad, halls_fallen_inf01_squad, halls_fallen_inf02_squad, engines_fallen_front01_squad, engines_fallen_mid01_squad, engines_fallen_mid02_squad, engines_fallen_anchor01_squad, engines_fallen_anchor02_squad, engines_fallen_shanks_left_squad, engines_fallen_crawler1_squad, engines_fallen_crawler2_squad, engines_fallen_swinger1_squad], []) > 0:
                cw_0.give_up("exterior_ground_inf01_squad", exterior_ground_inf01_squad, false)
                cw_1.give_up("exterior_ground_inf02_squad", exterior_ground_inf02_squad, false)
                cw_2.give_up("exterior_ship_sniper01_squad", exterior_ship_sniper01_squad, false)
                cw_3.give_up("exterior_ship_inf01_squad", exterior_ship_inf01_squad, true)
                cw_4.give_up("exterior_ship_anchor01_squad", exterior_ship_anchor01_squad, true)
                cw_5.give_up("halls_fallen_inf01_squad", halls_fallen_inf01_squad, false)
                cw_6.give_up("halls_fallen_inf02_squad", halls_fallen_inf02_squad, true)
                cw_7.give_up("engines_fallen_front01_squad", engines_fallen_front01_squad, true)
                cw_8.give_up("engines_fallen_mid01_squad", engines_fallen_mid01_squad, false)
                cw_9.give_up("engines_fallen_mid02_squad", engines_fallen_mid02_squad, false)
                cw_10.give_up("engines_fallen_anchor01_squad", engines_fallen_anchor01_squad, true)
                cw_11.give_up("engines_fallen_anchor02_squad", engines_fallen_anchor02_squad, true)
                cw_12.give_up("engines_fallen_shanks_left_squad", engines_fallen_shanks_left_squad, true)
                cw_13.give_up("engines_fallen_crawler1_squad", engines_fallen_crawler1_squad, true)
                cw_14.give_up("engines_fallen_crawler2_squad", engines_fallen_crawler2_squad, true)
                cw_15.give_up("engines_fallen_swinger1_squad", engines_fallen_swinger1_squad, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == exterior_ship_inf01_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == exterior_ship_anchor01_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == halls_fallen_inf02_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == engines_fallen_front01_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == engines_fallen_anchor01_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == engines_fallen_anchor02_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == engines_fallen_shanks_left_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == engines_fallen_crawler1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == engines_fallen_crawler2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == engines_fallen_swinger1_squad:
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
    if sq == exterior_ground_inf01_squad:
        return cw_0.still_for()
    if sq == exterior_ground_inf02_squad:
        return cw_1.still_for()
    if sq == exterior_ship_sniper01_squad:
        return cw_2.still_for()
    if sq == exterior_ship_inf01_squad:
        return cw_3.still_for()
    if sq == exterior_ship_anchor01_squad:
        return cw_4.still_for()
    if sq == halls_fallen_inf01_squad:
        return cw_5.still_for()
    if sq == halls_fallen_inf02_squad:
        return cw_6.still_for()
    if sq == engines_fallen_front01_squad:
        return cw_7.still_for()
    if sq == engines_fallen_mid01_squad:
        return cw_8.still_for()
    if sq == engines_fallen_mid02_squad:
        return cw_9.still_for()
    if sq == engines_fallen_anchor01_squad:
        return cw_10.still_for()
    if sq == engines_fallen_anchor02_squad:
        return cw_11.still_for()
    if sq == engines_fallen_shanks_left_squad:
        return cw_12.still_for()
    if sq == engines_fallen_crawler1_squad:
        return cw_13.still_for()
    if sq == engines_fallen_crawler2_squad:
        return cw_14.still_for()
    if sq == engines_fallen_swinger1_squad:
        return cw_15.still_for()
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

def begin_ship():
    sc_ship.wake()

script sc_ship():
    for o in mutt_tanker_destroy_object:
        o.create()
    place_squads([exterior_ground_inf01_squad, exterior_ground_inf02_squad, exterior_ship_sniper01_squad, exterior_ship_inf01_squad, exterior_ship_anchor01_squad], [])
    sleep_until(squads_dead([exterior_ground_inf01_squad, exterior_ground_inf02_squad, exterior_ship_sniper01_squad, exterior_ship_inf01_squad, exterior_ship_anchor01_squad], []))
    place_squads([halls_fallen_inf01_squad, halls_fallen_inf02_squad], [])
    sleep_until(squads_dead([halls_fallen_inf01_squad, halls_fallen_inf02_squad], []))
    place_squads([engines_fallen_front01_squad, engines_fallen_mid01_squad, engines_fallen_mid02_squad, engines_fallen_anchor01_squad, engines_fallen_anchor02_squad, engines_fallen_shanks_left_squad, engines_fallen_crawler1_squad, engines_fallen_crawler2_squad, engines_fallen_swinger1_squad], [])
    sleep_until(squads_dead([engines_fallen_front01_squad, engines_fallen_mid01_squad, engines_fallen_mid02_squad, engines_fallen_anchor01_squad, engines_fallen_anchor02_squad, engines_fallen_shanks_left_squad, engines_fallen_crawler1_squad, engines_fallen_crawler2_squad, engines_fallen_swinger1_squad], []))
    ship_done = true

def ship_cleared():
    return ship_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return exterior_ground_inf01_squad.area_entered()

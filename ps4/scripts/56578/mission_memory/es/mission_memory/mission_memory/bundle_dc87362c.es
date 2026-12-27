# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_memory\mission_memory\bundle_dc87362c.es
#
# The graveyard: the bundle 0xdc87362c (slice set 56; no name found for it). Written: the ten
# squads, in three groups (the ruins: the spider tank's squad, the two tank ruins and the power
# boxes; the street: the garage, the roof, the rushers and the two truck squads; the captain), in
# the order of their names (ours). Not written: the two enemy objectives (chase and adds), the
# captain's boss actor, the escape timer, the firing areas and influencer sets: nothing says what
# places them.

@activity_bundle(0xdc87362c)
bool ruins_done = false
bool street_done = false
bool boss_done = false
squad sq_spidertank_ruins
squad sq_tank_ruins_1
squad sq_tank_ruins_2
squad sq_power_boxes
squad sq_garage
squad sq_roof
squad sq_rushers
squad sq_trucks
squad sq_trucks_roof
squad sq_captain_boss
mission_memory_squadwait cw_0
mission_memory_squadwait cw_1
mission_memory_squadwait cw_2
mission_memory_squadwait cw_3
mission_memory_squadwait cw_4
mission_memory_squadwait cw_5
mission_memory_squadwait cw_6
mission_memory_squadwait cw_7
mission_memory_squadwait cw_8
mission_memory_squadwait cw_9

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_memory_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_spidertank_ruins:
        cw_0.mark()
    if sq == sq_tank_ruins_1:
        cw_1.mark()
    if sq == sq_tank_ruins_2:
        cw_2.mark()
    if sq == sq_power_boxes:
        cw_3.mark()
    if sq == sq_garage:
        cw_4.mark()
    if sq == sq_roof:
        cw_5.mark()
    if sq == sq_rushers:
        cw_6.mark()
    if sq == sq_trucks:
        cw_7.mark()
    if sq == sq_trucks_roof:
        cw_8.mark()
    if sq == sq_captain_boss:
        cw_9.mark()
    pass

def squad_gone(sq):
    if sq == sq_spidertank_ruins:
        return cw_0.gone(sq_spidertank_ruins, "sq_spidertank_ruins", false, "")
    if sq == sq_tank_ruins_1:
        return cw_1.gone(sq_tank_ruins_1, "sq_tank_ruins_1", false, "")
    if sq == sq_tank_ruins_2:
        return cw_2.gone(sq_tank_ruins_2, "sq_tank_ruins_2", false, "")
    if sq == sq_power_boxes:
        return cw_3.gone(sq_power_boxes, "sq_power_boxes", false, "")
    if sq == sq_garage:
        return cw_4.gone(sq_garage, "sq_garage", false, "")
    if sq == sq_roof:
        return cw_5.gone(sq_roof, "sq_roof", false, "")
    if sq == sq_rushers:
        return cw_6.gone(sq_rushers, "sq_rushers", false, "")
    if sq == sq_trucks:
        return cw_7.gone(sq_trucks, "sq_trucks", false, "")
    if sq == sq_trucks_roof:
        return cw_8.gone(sq_trucks_roof, "sq_trucks_roof", false, "")
    if sq == sq_captain_boss:
        return cw_9.gone(sq_captain_boss, "sq_captain_boss", true, "a boss")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_spidertank_ruins, "sq_spidertank_ruins", false, "") or held
        held = cw_1.observe(sq_tank_ruins_1, "sq_tank_ruins_1", false, "") or held
        held = cw_2.observe(sq_tank_ruins_2, "sq_tank_ruins_2", false, "") or held
        held = cw_3.observe(sq_power_boxes, "sq_power_boxes", false, "") or held
        held = cw_4.observe(sq_garage, "sq_garage", false, "") or held
        held = cw_5.observe(sq_roof, "sq_roof", false, "") or held
        held = cw_6.observe(sq_rushers, "sq_rushers", false, "") or held
        held = cw_7.observe(sq_trucks, "sq_trucks", false, "") or held
        held = cw_8.observe(sq_trucks_roof, "sq_trucks_roof", false, "") or held
        held = cw_9.observe(sq_captain_boss, "sq_captain_boss", true, "a boss") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_memory: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending():
            if idle_after([sq_spidertank_ruins, sq_tank_ruins_1, sq_tank_ruins_2, sq_power_boxes, sq_garage, sq_roof, sq_rushers, sq_trucks, sq_trucks_roof, sq_captain_boss], []) > 0:
                cw_0.give_up("sq_spidertank_ruins", sq_spidertank_ruins, true)
                cw_1.give_up("sq_tank_ruins_1", sq_tank_ruins_1, false)
                cw_2.give_up("sq_tank_ruins_2", sq_tank_ruins_2, false)
                cw_3.give_up("sq_power_boxes", sq_power_boxes, true)
                cw_4.give_up("sq_garage", sq_garage, true)
                cw_5.give_up("sq_roof", sq_roof, false)
                cw_6.give_up("sq_rushers", sq_rushers, true)
                cw_7.give_up("sq_trucks", sq_trucks, true)
                cw_8.give_up("sq_trucks_roof", sq_trucks_roof, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_spidertank_ruins:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_power_boxes:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_garage:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_rushers:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_trucks:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_trucks_roof:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_captain_boss:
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
    if sq == sq_spidertank_ruins:
        return cw_0.still_for()
    if sq == sq_tank_ruins_1:
        return cw_1.still_for()
    if sq == sq_tank_ruins_2:
        return cw_2.still_for()
    if sq == sq_power_boxes:
        return cw_3.still_for()
    if sq == sq_garage:
        return cw_4.still_for()
    if sq == sq_roof:
        return cw_5.still_for()
    if sq == sq_rushers:
        return cw_6.still_for()
    if sq == sq_trucks:
        return cw_7.still_for()
    if sq == sq_trucks_roof:
        return cw_8.still_for()
    if sq == sq_captain_boss:
        return cw_9.still_for()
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

def begin_ruins():
    sc_ruins.wake()

script sc_ruins():
    place_squads([sq_spidertank_ruins, sq_tank_ruins_1, sq_tank_ruins_2, sq_power_boxes], [])
    sleep_until(squads_dead([sq_spidertank_ruins, sq_tank_ruins_1, sq_tank_ruins_2, sq_power_boxes], []))
    ruins_done = true

def ruins_cleared():
    return ruins_done

def begin_street():
    sc_street.wake()

script sc_street():
    place_squads([sq_garage, sq_roof], [])
    sleep_until(squads_dead([sq_garage, sq_roof], []))
    place_squads([sq_rushers, sq_trucks, sq_trucks_roof], [])
    sleep_until(squads_dead([sq_rushers, sq_trucks, sq_trucks_roof], []))
    street_done = true

def street_cleared():
    return street_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    place_squads([sq_captain_boss], [])
    sleep_until(squads_dead([sq_captain_boss], []))
    boss_done = true

def boss_cleared():
    return boss_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_spidertank_ruins.area_passed()

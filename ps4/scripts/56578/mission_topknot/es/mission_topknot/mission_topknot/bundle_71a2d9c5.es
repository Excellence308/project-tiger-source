# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_topknot\mission_topknot\bundle_71a2d9c5.es
#
# The wall: the bundle 0x71a2d9c5 (slice set 152; no name found for it). Written: the squads one
# run of the live capture shows change after the party enters slice 152, in that order (the Cabal
# minion, the Hive minions and anchor; then the Taken minion and anchor, the first turret and
# summoner, the second minion and the second turret). Not written: the second Cabal anchor, the
# fifth Hive minion, the Taken major, the second anchor and summoner, the blight spawners, the
# gateway prefab's device row and push objects, the approach triggers and the assault objective:
# one run of the live capture does not show them change and what places them is not in the rows.
# The gateway prefab is written although that run does not show it change (ours).

@activity_bundle(0x71a2d9c5)
bool assault_done = false
squad cabal_minion1_squad
squad hive_minion2_squad
squad hive_anchor1_squad
objective assault_objective
squad hive_minion1_squad
squad hive_minion3_squad
squad hive_minion4_squad
squad taken_minion1_squad
squad taken_anchor1_squad
squad taken_turret1_squad
squad taken_summon1_squad
squad taken_minion2_squad
squad taken_turret2_squad
mission_topknot_gateway wall_gateway
mission_topknot_squadwait cw_0
mission_topknot_squadwait cw_1
mission_topknot_squadwait cw_2
mission_topknot_squadwait cw_3
mission_topknot_squadwait cw_4
mission_topknot_squadwait cw_5
mission_topknot_squadwait cw_6
mission_topknot_squadwait cw_7
mission_topknot_squadwait cw_8
mission_topknot_squadwait cw_9
mission_topknot_squadwait cw_10
mission_topknot_squadwait cw_11

def arm_squad(sq):
    sq.set_objective(assault_objective)

# The wait on a squad (ours, see mission_topknot_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == cabal_minion1_squad:
        cw_0.mark()
    if sq == hive_minion2_squad:
        cw_1.mark()
    if sq == hive_anchor1_squad:
        cw_2.mark()
    if sq == hive_minion1_squad:
        cw_3.mark()
    if sq == hive_minion3_squad:
        cw_4.mark()
    if sq == hive_minion4_squad:
        cw_5.mark()
    if sq == taken_minion1_squad:
        cw_6.mark()
    if sq == taken_anchor1_squad:
        cw_7.mark()
    if sq == taken_turret1_squad:
        cw_8.mark()
    if sq == taken_summon1_squad:
        cw_9.mark()
    if sq == taken_minion2_squad:
        cw_10.mark()
    if sq == taken_turret2_squad:
        cw_11.mark()
    pass

def squad_gone(sq):
    if sq == cabal_minion1_squad:
        return cw_0.gone(cabal_minion1_squad, "cabal_minion1_squad", false, "")
    if sq == hive_minion2_squad:
        return cw_1.gone(hive_minion2_squad, "hive_minion2_squad", false, "")
    if sq == hive_anchor1_squad:
        return cw_2.gone(hive_anchor1_squad, "hive_anchor1_squad", false, "")
    if sq == hive_minion1_squad:
        return cw_3.gone(hive_minion1_squad, "hive_minion1_squad", false, "")
    if sq == hive_minion3_squad:
        return cw_4.gone(hive_minion3_squad, "hive_minion3_squad", false, "")
    if sq == hive_minion4_squad:
        return cw_5.gone(hive_minion4_squad, "hive_minion4_squad", false, "")
    if sq == taken_minion1_squad:
        return cw_6.gone(taken_minion1_squad, "taken_minion1_squad", false, "")
    if sq == taken_anchor1_squad:
        return cw_7.gone(taken_anchor1_squad, "taken_anchor1_squad", false, "")
    if sq == taken_turret1_squad:
        return cw_8.gone(taken_turret1_squad, "taken_turret1_squad", false, "")
    if sq == taken_summon1_squad:
        return cw_9.gone(taken_summon1_squad, "taken_summon1_squad", false, "")
    if sq == taken_minion2_squad:
        return cw_10.gone(taken_minion2_squad, "taken_minion2_squad", false, "")
    if sq == taken_turret2_squad:
        return cw_11.gone(taken_turret2_squad, "taken_turret2_squad", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(cabal_minion1_squad, "cabal_minion1_squad", false, "") or held
        held = cw_1.observe(hive_minion2_squad, "hive_minion2_squad", false, "") or held
        held = cw_2.observe(hive_anchor1_squad, "hive_anchor1_squad", false, "") or held
        held = cw_3.observe(hive_minion1_squad, "hive_minion1_squad", false, "") or held
        held = cw_4.observe(hive_minion3_squad, "hive_minion3_squad", false, "") or held
        held = cw_5.observe(hive_minion4_squad, "hive_minion4_squad", false, "") or held
        held = cw_6.observe(taken_minion1_squad, "taken_minion1_squad", false, "") or held
        held = cw_7.observe(taken_anchor1_squad, "taken_anchor1_squad", false, "") or held
        held = cw_8.observe(taken_turret1_squad, "taken_turret1_squad", false, "") or held
        held = cw_9.observe(taken_summon1_squad, "taken_summon1_squad", false, "") or held
        held = cw_10.observe(taken_minion2_squad, "taken_minion2_squad", false, "") or held
        held = cw_11.observe(taken_turret2_squad, "taken_turret2_squad", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_topknot: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending():
            if idle_after([cabal_minion1_squad, hive_minion2_squad, hive_anchor1_squad, hive_minion1_squad, hive_minion3_squad, hive_minion4_squad, taken_minion1_squad, taken_anchor1_squad, taken_turret1_squad, taken_summon1_squad, taken_minion2_squad, taken_turret2_squad], []) > 0:
                cw_0.give_up("cabal_minion1_squad", cabal_minion1_squad, true)
                cw_1.give_up("hive_minion2_squad", hive_minion2_squad, true)
                cw_2.give_up("hive_anchor1_squad", hive_anchor1_squad, true)
                cw_3.give_up("hive_minion1_squad", hive_minion1_squad, true)
                cw_4.give_up("hive_minion3_squad", hive_minion3_squad, true)
                cw_5.give_up("hive_minion4_squad", hive_minion4_squad, true)
                cw_6.give_up("taken_minion1_squad", taken_minion1_squad, true)
                cw_7.give_up("taken_anchor1_squad", taken_anchor1_squad, true)
                cw_8.give_up("taken_turret1_squad", taken_turret1_squad, true)
                cw_9.give_up("taken_summon1_squad", taken_summon1_squad, true)
                cw_10.give_up("taken_minion2_squad", taken_minion2_squad, true)
                cw_11.give_up("taken_turret2_squad", taken_turret2_squad, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == cabal_minion1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hive_minion2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hive_anchor1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hive_minion1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hive_minion3_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hive_minion4_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == taken_minion1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == taken_anchor1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == taken_turret1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == taken_summon1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == taken_minion2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == taken_turret2_squad:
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
    if sq == cabal_minion1_squad:
        return cw_0.still_for()
    if sq == hive_minion2_squad:
        return cw_1.still_for()
    if sq == hive_anchor1_squad:
        return cw_2.still_for()
    if sq == hive_minion1_squad:
        return cw_3.still_for()
    if sq == hive_minion3_squad:
        return cw_4.still_for()
    if sq == hive_minion4_squad:
        return cw_5.still_for()
    if sq == taken_minion1_squad:
        return cw_6.still_for()
    if sq == taken_anchor1_squad:
        return cw_7.still_for()
    if sq == taken_turret1_squad:
        return cw_8.still_for()
    if sq == taken_summon1_squad:
        return cw_9.still_for()
    if sq == taken_minion2_squad:
        return cw_10.still_for()
    if sq == taken_turret2_squad:
        return cw_11.still_for()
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

def begin_assault():
    wall_gateway.place()
    sc_assault.wake()

def activate_gateway():
    wall_gateway.activate()

# The squads in the order one run of the live capture shows them change; when each is placed follows recordings of the original where they show it (tools/strike-gen/waves.tsv); the waits are ours.
script sc_assault():
    place_squads([cabal_minion1_squad, hive_minion2_squad, hive_anchor1_squad], [])
    place_group([hive_minion1_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([hive_minion3_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([hive_minion4_squad])
    sleep_until(squads_dead([cabal_minion1_squad, hive_minion2_squad, hive_anchor1_squad], []))
    sleep_until(squads_dead([hive_minion1_squad], []))
    sleep_until(squads_dead([hive_minion3_squad], []))
    sleep_until(squads_dead([hive_minion4_squad], []))
    place_squads([taken_minion1_squad, taken_anchor1_squad], [])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([taken_turret1_squad, taken_summon1_squad])
    sleep_until(squads_dead([taken_minion1_squad, taken_anchor1_squad], []))
    sleep_until(squads_dead([taken_turret1_squad, taken_summon1_squad], []))
    place_squads([taken_minion2_squad], [])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([taken_turret2_squad])
    sleep_until(squads_dead([taken_minion2_squad], []))
    sleep_until(squads_dead([taken_turret2_squad], []))
    assault_done = true

def assault_cleared():
    return assault_done

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    wall_gateway.gateway_object.create()

@startup()
script sc_area():
    make_area()

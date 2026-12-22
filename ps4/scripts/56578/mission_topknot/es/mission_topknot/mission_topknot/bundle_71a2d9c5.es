# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_topknot\mission_topknot\bundle_71a2d9c5.es
#
# The wall: the bundle 0x71a2d9c5 (slice set 152; no name found for it). Written: the squads one
# run of the live capture shows change after the party enters slice 152, in eight steps in that
# order (the Cabal minion, the two Hive minions and anchor together; then one Hive minion at a
# time; then the Taken minion and anchor, the first turret and summoner, the second minion and the
# second turret). Not written: the second Cabal anchor, the fifth Hive minion, the Taken major,
# the second anchor and summoner, the blight spawners, the gateway prefab's device row and push
# objects, the approach triggers and the assault objective: one run of the live capture does not
# show them change and what places them is not in the rows. The gateway prefab is written although
# that run does not show it change (ours).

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

# The squads in the eight steps one run of the live capture shows them change; the placement and the wait between steps are ours, the order is capture.
script sc_assault():
    place_squads([cabal_minion1_squad, hive_minion2_squad, hive_anchor1_squad], [])
    sleep_until(squads_dead([cabal_minion1_squad, hive_minion2_squad, hive_anchor1_squad], []))
    place_squads([hive_minion1_squad], [])
    sleep_until(squads_dead([hive_minion1_squad], []))
    place_squads([hive_minion3_squad], [])
    sleep_until(squads_dead([hive_minion3_squad], []))
    place_squads([hive_minion4_squad], [])
    sleep_until(squads_dead([hive_minion4_squad], []))
    place_squads([taken_minion1_squad, taken_anchor1_squad], [])
    sleep_until(squads_dead([taken_minion1_squad, taken_anchor1_squad], []))
    place_squads([taken_turret1_squad, taken_summon1_squad], [])
    sleep_until(squads_dead([taken_turret1_squad, taken_summon1_squad], []))
    place_squads([taken_minion2_squad], [])
    sleep_until(squads_dead([taken_minion2_squad], []))
    place_squads([taken_turret2_squad], [])
    sleep_until(squads_dead([taken_turret2_squad], []))
    assault_done = true

def assault_cleared():
    return assault_done

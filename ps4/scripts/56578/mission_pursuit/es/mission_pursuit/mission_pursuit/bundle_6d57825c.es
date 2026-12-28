# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_pursuit\mission_pursuit\bundle_6d57825c.es
#
# The baby dock: the bundle 0x6d57825c (slice set 8; no name found for it). begin_pool() runs two
# lanes from one table: the standing squads (tunnel dregs, the deck's servitor and turret shanks,
# the spider tank) and the two skiff runs at the pool (the skiff squad is placed, its flight is
# not written). The phase is done once the spider tank is dead. Not written: the deck's change of
# task when a turret pack loses a shank. The second-wave shank squads of one run of the live
# capture are not placed.

@activity_bundle(0x6d57825c)
bool tank_done = false
objective main_objective
static_array<squad, 4> pool_wave1_dreg_squads
static_array<squad, 3> pool_wave3_vandal_squads
static_array<squad, 2> pool_wave3_captain_squads
squad pool_spider_tank_squad
static_array<squad, 1> deck_servitor_major_squads
squad pool_skiff_squad
static_array<squad, 2> tunnel_dreg_squads
static_array<squad, 2> deck_shank_shock_turret_squads
mission_pursuit_squadwait cw_0

# The wait on a squad (ours, see mission_pursuit_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == pool_spider_tank_squad:
        cw_0.mark()
    pass

def squad_gone(sq):
    if sq == pool_spider_tank_squad:
        return cw_0.gone(pool_spider_tank_squad, "pool_spider_tank_squad", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(pool_spider_tank_squad, "pool_spider_tank_squad", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_pursuit: no squad report from the game yet in this world: waits hold")
        if cw_0.pending():
            if idle_after([pool_spider_tank_squad], []) > 0:
                cw_0.give_up("pool_spider_tank_squad", pool_spider_tank_squad, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == pool_spider_tank_squad:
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
    if sq == pool_spider_tank_squad:
        return cw_0.still_for()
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
        carry_mark(sq)
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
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

def begin_pool():
    begin_pool_0.wake()
    begin_pool_1.wake()

script begin_pool_0():
    tunnel_dreg_squads[0].set_objective(main_objective)
    tunnel_dreg_squads[0].set_task("0x7373A17C")
    tunnel_dreg_squads[0].place()
    tunnel_dreg_squads[1].set_objective(main_objective)
    tunnel_dreg_squads[1].set_task("0x7373A17C")
    tunnel_dreg_squads[1].place()
    pool_spider_tank_squad.set_objective(main_objective)
    pool_spider_tank_squad.set_task("0x2BD80024")
    carry_mark(pool_spider_tank_squad)
    pool_spider_tank_squad.place()
    deck_servitor_major_squads[0].set_objective(main_objective)
    deck_servitor_major_squads[0].set_task("0xE94F0FDF")
    deck_servitor_major_squads[0].place()
    deck_shank_shock_turret_squads[0].set_objective(main_objective)
    deck_shank_shock_turret_squads[0].set_task("0xB3054228")
    deck_shank_shock_turret_squads[0].place()
    deck_shank_shock_turret_squads[1].set_objective(main_objective)
    deck_shank_shock_turret_squads[1].set_task("0xB3054228")
    deck_shank_shock_turret_squads[1].place()
    sleep_until(squads_dead([pool_spider_tank_squad], []))
    tank_done = true

script begin_pool_1():
    sleep(9)
    pool_skiff_squad.set_objective(main_objective)
    pool_skiff_squad.place()
    sleep(6)
    pool_wave1_dreg_squads[0].set_objective(main_objective)
    pool_wave1_dreg_squads[0].set_task("0x5E202A4D")
    pool_wave1_dreg_squads[0].place()
    pool_wave1_dreg_squads[1].set_objective(main_objective)
    pool_wave1_dreg_squads[1].set_task("0x5E202A4D")
    pool_wave1_dreg_squads[1].place()
    sleep(5)
    pool_wave1_dreg_squads[2].set_objective(main_objective)
    pool_wave1_dreg_squads[2].set_task("0x5E202A4D")
    pool_wave1_dreg_squads[2].place()
    pool_wave1_dreg_squads[3].set_objective(main_objective)
    pool_wave1_dreg_squads[3].set_task("0x5E202A4D")
    pool_wave1_dreg_squads[3].place()
    sleep(5)
    sleep(5.6)
    sleep(6.3)
    pool_wave3_vandal_squads[0].set_objective(main_objective)
    pool_wave3_vandal_squads[0].set_task("0xD6470C7B")
    pool_wave3_vandal_squads[0].place()
    pool_wave3_vandal_squads[1].set_objective(main_objective)
    pool_wave3_vandal_squads[1].set_task("0xD6470C7B")
    pool_wave3_vandal_squads[1].place()
    sleep(3.9)
    pool_wave3_vandal_squads[2].set_objective(main_objective)
    pool_wave3_vandal_squads[2].set_task("0xD6470C7B")
    pool_wave3_vandal_squads[2].place()
    sleep(4.3)
    pool_wave3_captain_squads[1].set_objective(main_objective)
    pool_wave3_captain_squads[1].set_task("0xA151713F")
    pool_wave3_captain_squads[1].place()

def is_tank_done():
    return tank_done

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_kingpin\strike_kingpin\strike_kingpin_reactor.es
#
# The reactor: the encounter of outer_reactor and boss_reactor, in the bundle
# strike_kingpin_reactor (group id 0x41a5545b, slice set 72, region reactor). The outer beasts
# and rings at the bubble volume (pt_enter_bubble) and the trolls after them (the goop trigger
# pt_outer_goop has no volume row and is not used), the worshipers, the boss's skivers and the
# boss (sq_kingpin_boss, with its knight actor). Authored from the row names (the bundle's
# objectives are obj_reactor and the miasma prefab's obj_blights); which squads belong to the
# destroy-the-blight objective and which to the boss is ours. Not written: the miasma prefab
# (about a hundred rows: its squads, its blight floors, fences and status volumes), the initial
# and outer blight prefabs, the six capacitor monitors and volumes, the encounter starter, the
# ammo crates, the kill volumes and the Taken effect object. The darkness door, the centrepiece
# and the two capacitor devices are ordered at the moments one run of the live capture has them:
# at rest on the way to the boss, the door open and the capacitors at 0.75 as the blight
# objective is shown, and the centrepiece to 1 after the boss (inferred: nothing the capture
# shows starts it).

@activity_bundle("strike_kingpin_reactor")
bool outer_done = false
bool blight_done = false
bool boss_done = false
squad sq_kingpin_boss
squad_member sq_kingpin_boss__knight
squad sq_boss_skivers
static_array<squad, 3> sq_outer_beast
static_array<squad, 3> sq_outer_ring
static_array<squad, 6> sq_outer_troll
squad sq_worshipers
device d_darkness_door
static_array<device, 2> d_capacitor
device d_centerpiece
trigger_volume tv_enter_bubble
player_trigger pt_enter_bubble bind(tv_enter_bubble)
strike_kingpin_squadwait cw_0
strike_kingpin_squadwait cw_1
strike_kingpin_squadwait cw_2
strike_kingpin_squadwait cw_3
strike_kingpin_squadwait cw_4
strike_kingpin_squadwait cw_5
strike_kingpin_squadwait cw_6
strike_kingpin_squadwait cw_7
strike_kingpin_squadwait cw_8
strike_kingpin_squadwait cw_9
strike_kingpin_squadwait cw_10
strike_kingpin_squadwait cw_11
strike_kingpin_squadwait cw_12
strike_kingpin_squadwait cw_13

# The wait on a squad (ours, see strike_kingpin_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_outer_beast[0]:
        cw_0.mark()
    if sq == sq_outer_beast[1]:
        cw_1.mark()
    if sq == sq_outer_beast[2]:
        cw_2.mark()
    if sq == sq_outer_ring[0]:
        cw_3.mark()
    if sq == sq_outer_ring[1]:
        cw_4.mark()
    if sq == sq_outer_ring[2]:
        cw_5.mark()
    if sq == sq_outer_troll[0]:
        cw_6.mark()
    if sq == sq_outer_troll[1]:
        cw_7.mark()
    if sq == sq_outer_troll[2]:
        cw_8.mark()
    if sq == sq_outer_troll[3]:
        cw_9.mark()
    if sq == sq_outer_troll[4]:
        cw_10.mark()
    if sq == sq_outer_troll[5]:
        cw_11.mark()
    if sq == sq_worshipers:
        cw_12.mark()
    if sq == sq_boss_skivers:
        cw_13.mark()
    pass

def squad_gone(sq):
    if sq == sq_outer_beast[0]:
        return cw_0.gone(sq_outer_beast[0], "sq_outer_beast[0]", false, "")
    if sq == sq_outer_beast[1]:
        return cw_1.gone(sq_outer_beast[1], "sq_outer_beast[1]", false, "")
    if sq == sq_outer_beast[2]:
        return cw_2.gone(sq_outer_beast[2], "sq_outer_beast[2]", false, "")
    if sq == sq_outer_ring[0]:
        return cw_3.gone(sq_outer_ring[0], "sq_outer_ring[0]", false, "")
    if sq == sq_outer_ring[1]:
        return cw_4.gone(sq_outer_ring[1], "sq_outer_ring[1]", false, "")
    if sq == sq_outer_ring[2]:
        return cw_5.gone(sq_outer_ring[2], "sq_outer_ring[2]", false, "")
    if sq == sq_outer_troll[0]:
        return cw_6.gone(sq_outer_troll[0], "sq_outer_troll[0]", false, "")
    if sq == sq_outer_troll[1]:
        return cw_7.gone(sq_outer_troll[1], "sq_outer_troll[1]", false, "")
    if sq == sq_outer_troll[2]:
        return cw_8.gone(sq_outer_troll[2], "sq_outer_troll[2]", false, "")
    if sq == sq_outer_troll[3]:
        return cw_9.gone(sq_outer_troll[3], "sq_outer_troll[3]", false, "")
    if sq == sq_outer_troll[4]:
        return cw_10.gone(sq_outer_troll[4], "sq_outer_troll[4]", false, "")
    if sq == sq_outer_troll[5]:
        return cw_11.gone(sq_outer_troll[5], "sq_outer_troll[5]", false, "")
    if sq == sq_worshipers:
        return cw_12.gone(sq_worshipers, "sq_worshipers", false, "")
    if sq == sq_boss_skivers:
        return cw_13.gone(sq_boss_skivers, "sq_boss_skivers", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_outer_beast[0], "sq_outer_beast[0]", false, "") or held
        held = cw_1.observe(sq_outer_beast[1], "sq_outer_beast[1]", false, "") or held
        held = cw_2.observe(sq_outer_beast[2], "sq_outer_beast[2]", false, "") or held
        held = cw_3.observe(sq_outer_ring[0], "sq_outer_ring[0]", false, "") or held
        held = cw_4.observe(sq_outer_ring[1], "sq_outer_ring[1]", false, "") or held
        held = cw_5.observe(sq_outer_ring[2], "sq_outer_ring[2]", false, "") or held
        held = cw_6.observe(sq_outer_troll[0], "sq_outer_troll[0]", false, "") or held
        held = cw_7.observe(sq_outer_troll[1], "sq_outer_troll[1]", false, "") or held
        held = cw_8.observe(sq_outer_troll[2], "sq_outer_troll[2]", false, "") or held
        held = cw_9.observe(sq_outer_troll[3], "sq_outer_troll[3]", false, "") or held
        held = cw_10.observe(sq_outer_troll[4], "sq_outer_troll[4]", false, "") or held
        held = cw_11.observe(sq_outer_troll[5], "sq_outer_troll[5]", false, "") or held
        held = cw_12.observe(sq_worshipers, "sq_worshipers", false, "") or held
        held = cw_13.observe(sq_boss_skivers, "sq_boss_skivers", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_kingpin: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending():
            if idle_after([sq_outer_beast[0], sq_outer_beast[1], sq_outer_beast[2], sq_outer_ring[0], sq_outer_ring[1], sq_outer_ring[2], sq_outer_troll[0], sq_outer_troll[1], sq_outer_troll[2], sq_outer_troll[3], sq_outer_troll[4], sq_outer_troll[5], sq_worshipers, sq_boss_skivers], []) > 0:
                cw_0.give_up("sq_outer_beast[0]", sq_outer_beast[0], true)
                cw_1.give_up("sq_outer_beast[1]", sq_outer_beast[1], true)
                cw_2.give_up("sq_outer_beast[2]", sq_outer_beast[2], true)
                cw_3.give_up("sq_outer_ring[0]", sq_outer_ring[0], true)
                cw_4.give_up("sq_outer_ring[1]", sq_outer_ring[1], true)
                cw_5.give_up("sq_outer_ring[2]", sq_outer_ring[2], false)
                cw_6.give_up("sq_outer_troll[0]", sq_outer_troll[0], true)
                cw_7.give_up("sq_outer_troll[1]", sq_outer_troll[1], true)
                cw_8.give_up("sq_outer_troll[2]", sq_outer_troll[2], true)
                cw_9.give_up("sq_outer_troll[3]", sq_outer_troll[3], true)
                cw_10.give_up("sq_outer_troll[4]", sq_outer_troll[4], true)
                cw_11.give_up("sq_outer_troll[5]", sq_outer_troll[5], true)
                cw_12.give_up("sq_worshipers", sq_worshipers, true)
                cw_13.give_up("sq_boss_skivers", sq_boss_skivers, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_outer_beast[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outer_beast[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outer_beast[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outer_ring[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outer_ring[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outer_troll[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outer_troll[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outer_troll[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outer_troll[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outer_troll[4]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outer_troll[5]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_worshipers:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_skivers:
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
    if sq == sq_outer_beast[0]:
        return cw_0.still_for()
    if sq == sq_outer_beast[1]:
        return cw_1.still_for()
    if sq == sq_outer_beast[2]:
        return cw_2.still_for()
    if sq == sq_outer_ring[0]:
        return cw_3.still_for()
    if sq == sq_outer_ring[1]:
        return cw_4.still_for()
    if sq == sq_outer_ring[2]:
        return cw_5.still_for()
    if sq == sq_outer_troll[0]:
        return cw_6.still_for()
    if sq == sq_outer_troll[1]:
        return cw_7.still_for()
    if sq == sq_outer_troll[2]:
        return cw_8.still_for()
    if sq == sq_outer_troll[3]:
        return cw_9.still_for()
    if sq == sq_outer_troll[4]:
        return cw_10.still_for()
    if sq == sq_outer_troll[5]:
        return cw_11.still_for()
    if sq == sq_worshipers:
        return cw_12.still_for()
    if sq == sq_boss_skivers:
        return cw_13.still_for()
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

def group_dead(squads):
    ok = true
    for sq in squads:
        if not squad_gone(sq):
            ok = false
    return ok

# Place a group and wait for it to be dead.
def fight(squads):
    place_group(squads)
    sleep_until(group_dead(squads))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def begin_outer():
    sc_outer.wake()

script sc_outer():
    pt_enter_bubble.reset()
    sleep_until(pt_enter_bubble.is_triggered())
    place_group([sq_outer_beast[0], sq_outer_beast[1], sq_outer_beast[2]])
    place_group([sq_outer_ring[0], sq_outer_ring[2]])
    sleep_until(group_dead([sq_outer_beast[0], sq_outer_beast[1], sq_outer_beast[2]]))
    place_group([sq_outer_ring[1]])
    sleep_until_timeout(group_dead([sq_outer_ring[0], sq_outer_ring[1], sq_outer_ring[2]]), 85)  # read from recordings of the original, one observation
    place_group([sq_outer_troll[2]])
    sleep_until(group_dead([sq_outer_ring[0], sq_outer_ring[1], sq_outer_ring[2]]))
    place_group([sq_outer_troll[0], sq_outer_troll[1], sq_outer_troll[3], sq_outer_troll[4], sq_outer_troll[5]])
    sleep_until(group_dead([sq_outer_troll[0], sq_outer_troll[1], sq_outer_troll[2], sq_outer_troll[3], sq_outer_troll[4], sq_outer_troll[5]]))
    outer_done = true

def outer_cleared():
    return outer_done

def begin_blight():
    sc_blight.wake()

script sc_blight():
    fight([sq_worshipers])
    blight_done = true

def blight_cleared():
    return blight_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    fight([sq_boss_skivers])
    place_group([sq_kingpin_boss])
    wait_fall(sq_kingpin_boss__knight)
    boss_done = true

def boss_dead():
    return boss_done

def close_ways():
    d_darkness_door.set_device_position(0)
    d_centerpiece.set_device_position(0)
    d_capacitor[0].set_device_position(0)
    d_capacitor[1].set_device_position(0)

def open_darkness():
    d_capacitor[0].set_device_position(0.75)
    d_capacitor[1].set_device_position(0.75)
    d_darkness_door.set_device_position(1)

def raise_centerpiece():
    d_centerpiece.set_device_position(1)

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_kingpin_boss.area_entered()

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_kingpin_boss.area_passed()

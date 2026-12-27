# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_oath\strike_oath\enc_oath_bridge.es
#
# The bridge: the encounter of phase_gotobunker, in the bundle enc_oath_bridge (slice set 24). The
# Fallen set (defenders, attackers, a landing squad, reinforcements and the skiff drop) and, not
# written, the Hive set (sq_oath_h_*: attackers, eight defenders, reinforcements and six
# many-thrall squads). Authored from the row names; the order is ours. Not written: the squad
# groups (the rows list no children) and the bridge objective.

@activity_bundle("enc_oath_bridge")
bool bridge_done = false
trigger_volume tv_reinforce
player_trigger pt_reinforce bind(tv_reinforce)
static_array<squad, 4> sq_oath_bridgedef
squad sq_oath_bridge_land
static_array<squad, 2> sq_oath_bridgeatk
objective obj_bridge
static_array<squad, 3> sq_oath_bridgereinf
squad sq_oath_bridge_drop
strike_oath_squadwait cw_0
strike_oath_squadwait cw_1
strike_oath_squadwait cw_2
strike_oath_squadwait cw_3
strike_oath_squadwait cw_4
strike_oath_squadwait cw_5
strike_oath_squadwait cw_6
strike_oath_squadwait cw_7
strike_oath_squadwait cw_8
strike_oath_squadwait cw_9
strike_oath_squadwait cw_10

def arm_squad(sq):
    sq.set_objective(obj_bridge)

# The wait on a squad (ours, see strike_oath_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_oath_bridge_land:
        cw_0.mark()
    if sq == sq_oath_bridgedef[0]:
        cw_1.mark()
    if sq == sq_oath_bridgedef[1]:
        cw_2.mark()
    if sq == sq_oath_bridgedef[2]:
        cw_3.mark()
    if sq == sq_oath_bridgedef[3]:
        cw_4.mark()
    if sq == sq_oath_bridgeatk[0]:
        cw_5.mark()
    if sq == sq_oath_bridgeatk[1]:
        cw_6.mark()
    if sq == sq_oath_bridge_drop:
        cw_7.mark()
    if sq == sq_oath_bridgereinf[0]:
        cw_8.mark()
    if sq == sq_oath_bridgereinf[1]:
        cw_9.mark()
    if sq == sq_oath_bridgereinf[2]:
        cw_10.mark()
    pass

def squad_gone(sq):
    if sq == sq_oath_bridge_land:
        return cw_0.gone(sq_oath_bridge_land, "sq_oath_bridge_land", false, "")
    if sq == sq_oath_bridgedef[0]:
        return cw_1.gone(sq_oath_bridgedef[0], "sq_oath_bridgedef[0]", false, "")
    if sq == sq_oath_bridgedef[1]:
        return cw_2.gone(sq_oath_bridgedef[1], "sq_oath_bridgedef[1]", false, "")
    if sq == sq_oath_bridgedef[2]:
        return cw_3.gone(sq_oath_bridgedef[2], "sq_oath_bridgedef[2]", false, "")
    if sq == sq_oath_bridgedef[3]:
        return cw_4.gone(sq_oath_bridgedef[3], "sq_oath_bridgedef[3]", false, "")
    if sq == sq_oath_bridgeatk[0]:
        return cw_5.gone(sq_oath_bridgeatk[0], "sq_oath_bridgeatk[0]", false, "")
    if sq == sq_oath_bridgeatk[1]:
        return cw_6.gone(sq_oath_bridgeatk[1], "sq_oath_bridgeatk[1]", false, "")
    if sq == sq_oath_bridge_drop:
        return cw_7.skip("sq_oath_bridge_drop")
    if sq == sq_oath_bridgereinf[0]:
        return cw_8.gone(sq_oath_bridgereinf[0], "sq_oath_bridgereinf[0]", false, "")
    if sq == sq_oath_bridgereinf[1]:
        return cw_9.gone(sq_oath_bridgereinf[1], "sq_oath_bridgereinf[1]", false, "")
    if sq == sq_oath_bridgereinf[2]:
        return cw_10.gone(sq_oath_bridgereinf[2], "sq_oath_bridgereinf[2]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_oath_bridge_land, "sq_oath_bridge_land", false, "") or held
        held = cw_1.observe(sq_oath_bridgedef[0], "sq_oath_bridgedef[0]", false, "") or held
        held = cw_2.observe(sq_oath_bridgedef[1], "sq_oath_bridgedef[1]", false, "") or held
        held = cw_3.observe(sq_oath_bridgedef[2], "sq_oath_bridgedef[2]", false, "") or held
        held = cw_4.observe(sq_oath_bridgedef[3], "sq_oath_bridgedef[3]", false, "") or held
        held = cw_5.observe(sq_oath_bridgeatk[0], "sq_oath_bridgeatk[0]", false, "") or held
        held = cw_6.observe(sq_oath_bridgeatk[1], "sq_oath_bridgeatk[1]", false, "") or held
        held = cw_8.observe(sq_oath_bridgereinf[0], "sq_oath_bridgereinf[0]", false, "") or held
        held = cw_9.observe(sq_oath_bridgereinf[1], "sq_oath_bridgereinf[1]", false, "") or held
        held = cw_10.observe(sq_oath_bridgereinf[2], "sq_oath_bridgereinf[2]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_oath: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending():
            if idle_after([sq_oath_bridge_land, sq_oath_bridgedef[0], sq_oath_bridgedef[1], sq_oath_bridgedef[2], sq_oath_bridgedef[3], sq_oath_bridgeatk[0], sq_oath_bridgeatk[1], sq_oath_bridgereinf[0], sq_oath_bridgereinf[1], sq_oath_bridgereinf[2]], []) > 0:
                cw_0.give_up("sq_oath_bridge_land", sq_oath_bridge_land, false)
                cw_1.give_up("sq_oath_bridgedef[0]", sq_oath_bridgedef[0], true)
                cw_2.give_up("sq_oath_bridgedef[1]", sq_oath_bridgedef[1], true)
                cw_3.give_up("sq_oath_bridgedef[2]", sq_oath_bridgedef[2], true)
                cw_4.give_up("sq_oath_bridgedef[3]", sq_oath_bridgedef[3], true)
                cw_5.give_up("sq_oath_bridgeatk[0]", sq_oath_bridgeatk[0], true)
                cw_6.give_up("sq_oath_bridgeatk[1]", sq_oath_bridgeatk[1], true)
                cw_8.give_up("sq_oath_bridgereinf[0]", sq_oath_bridgereinf[0], true)
                cw_9.give_up("sq_oath_bridgereinf[1]", sq_oath_bridgereinf[1], true)
                cw_10.give_up("sq_oath_bridgereinf[2]", sq_oath_bridgereinf[2], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_oath_bridgedef[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_bridgedef[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_bridgedef[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_bridgedef[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_bridgeatk[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_bridgeatk[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_bridgereinf[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_bridgereinf[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_oath_bridgereinf[2]:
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
    if sq == sq_oath_bridge_land:
        return cw_0.still_for()
    if sq == sq_oath_bridgedef[0]:
        return cw_1.still_for()
    if sq == sq_oath_bridgedef[1]:
        return cw_2.still_for()
    if sq == sq_oath_bridgedef[2]:
        return cw_3.still_for()
    if sq == sq_oath_bridgedef[3]:
        return cw_4.still_for()
    if sq == sq_oath_bridgeatk[0]:
        return cw_5.still_for()
    if sq == sq_oath_bridgeatk[1]:
        return cw_6.still_for()
    if sq == sq_oath_bridgereinf[0]:
        return cw_8.still_for()
    if sq == sq_oath_bridgereinf[1]:
        return cw_9.still_for()
    if sq == sq_oath_bridgereinf[2]:
        return cw_10.still_for()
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

def begin_bridge():
    sc_bridge.wake()

# The defenders and the landing squad stand; the attackers and the reinforcement
# drop come when the party reaches the reinforcement volume.
script sc_bridge():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_reinforce.reset()
    fight([sq_oath_bridge_land], [sq_oath_bridgedef, sq_oath_bridgeatk])
    sleep_until(pt_reinforce.is_triggered())
    fight([sq_oath_bridge_drop], [sq_oath_bridgereinf])
    bridge_done = true

def bridge_cleared():
    return bridge_done

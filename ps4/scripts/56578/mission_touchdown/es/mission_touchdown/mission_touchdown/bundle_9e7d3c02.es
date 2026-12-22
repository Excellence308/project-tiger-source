# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_touchdown\mission_touchdown\bundle_9e7d3c02.es
#
# The core's defence: the encounter of phase_touchdown_disable_core and
# phase_touchdown_goto_breech, in the bundle 0x9e7d3c02 (no name found for it). Written (the 56578
# reference notes' values, order and waits): the intro minion, the wall, breech, transept and
# gateway squads at the three nodes, the core's fall, and the retreat. Not written: the Taken
# effect, the ring of blood's floor and its objects, the core gateway object, the dialogue
# sequences and the other triggers. Authored from the row names.

@activity_bundle(0x9e7d3c02)
bool placed_intro_minion1_squad = false
bool placed_wall_minion1_squad = false
bool placed_wall_minion2_squad = false
bool placed_breech_anchor1_squad = false
bool placed_breech_summon1_squad = false
bool placed_shroud_transept_minion0_squad = false
bool placed_wall_transept_minion0_squad = false
bool placed_breech_transept_minion0_squad = false
bool placed_null_transept_minion0_squad = false
bool placed_null_transept_taken1_squad = false
bool placed_wall_transept_taken1_squad = false
bool placed_breech_transept_taken1_squad = false
bool placed_shroud_transept_taken1_squad = false
bool placed_gateway_anchor1_squad = false
bool placed_gateway_minion1_squad = false
bool placed_breech_anchor2_squad = false
bool placed_breech_summon2_squad = false
bool placed_breech_minion1_squad = false
bool placed_breech_minion3_squad = false
bool placed_transept_h1_squad = false
objective defend_objective
objective transept_objective
squad intro_minion1_squad
squad wall_minion1_squad
squad wall_minion2_squad
squad breech_minion1_squad
squad breech_minion3_squad
squad breech_anchor1_squad
squad breech_anchor2_squad
squad breech_summon1_squad
squad breech_summon2_squad
squad shroud_transept_minion0_squad
squad shroud_transept_taken1_squad
squad wall_transept_minion0_squad
squad wall_transept_taken1_squad
squad breech_transept_minion0_squad
squad breech_transept_taken1_squad
squad null_transept_minion0_squad
squad null_transept_taken1_squad
squad gateway_minion1_squad
squad gateway_anchor1_squad
squad transept_h1_squad
squad breech_d1_squad
player_trigger null_trigger
player_trigger wall_trigger
player_trigger breech_trigger

def place_group(squads):
    for sq in squads:
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
            sq.place()

def place_squads(squads, groups):
    place_group(squads)
    place_arrays(groups)

def group_dead(squads):
    for sq in squads:
        if sq.alive_count() > 0:
            return false
    return true

def arrays_dead(groups):
    for group in groups:
        for sq in group:
            if sq.alive_count() > 0:
                return false
    return true

def squads_dead(squads, groups):
    return group_dead(squads) and arrays_dead(groups)

# Place a group (single squads and arrays of squads) and wait for it to be dead.
def fight(squads, groups):
    place_squads(squads, groups)
    sleep_until(squads_dead(squads, groups))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

# A squad down by n of its size (ours: counted only once the client reported it alive).
def thinned(sq, size, n):
    return sq.was_reported_alive() and sq.alive_count() <= size - n

# The core's nodes as lanes of beats (see beats.mjs): squads, tasks, triggers and gaps are the 56578 reference notes' values. ours: the squads are pointed at
# their objective as the core phase starts, and the node triggers are read by the phase.
def begin_core():
    for sq in [intro_minion1_squad, wall_minion1_squad, wall_minion2_squad, breech_minion1_squad, breech_minion3_squad, breech_anchor1_squad, breech_anchor2_squad, breech_summon1_squad, breech_summon2_squad]:
        sq.set_objective(defend_objective)
    for sq in [shroud_transept_minion0_squad, shroud_transept_taken1_squad, wall_transept_minion0_squad, wall_transept_taken1_squad, breech_transept_minion0_squad, breech_transept_taken1_squad, null_transept_minion0_squad, null_transept_taken1_squad, gateway_minion1_squad, gateway_anchor1_squad, transept_h1_squad]:
        sq.set_objective(transept_objective)
    intro_minion1_squad.set_task("0xF5B47242")
    intro_minion1_squad.place()
    placed_intro_minion1_squad = true

def after_view():
    lane_view.wake()

script lane_view():
    sleep(1)
    intro_minion1_squad.set_task("0x87B3B833")

def after_passage():
    lane_passage.wake()

script lane_passage():
    sleep(15)
    wall_minion1_squad.set_task("0x8035DEA7")
    wall_minion1_squad.place()
    placed_wall_minion1_squad = true
    wall_minion2_squad.set_task("0x8035DEA7")
    wall_minion2_squad.place()
    placed_wall_minion2_squad = true
    sleep(1)
    breech_anchor1_squad.set_task("0xEE61A05E")
    breech_anchor1_squad.place()
    placed_breech_anchor1_squad = true
    breech_summon1_squad.set_task("0x5C19FE06")
    breech_summon1_squad.place()
    placed_breech_summon1_squad = true
    sleep(8)
    shroud_transept_minion0_squad.set_task("0x1ACD0C25")
    shroud_transept_minion0_squad.place()
    placed_shroud_transept_minion0_squad = true
    wall_transept_minion0_squad.set_task("0x71FFF76C")
    wall_transept_minion0_squad.place()
    placed_wall_transept_minion0_squad = true
    breech_transept_minion0_squad.set_task("0x9CAB2474")
    breech_transept_minion0_squad.place()
    placed_breech_transept_minion0_squad = true
    null_transept_minion0_squad.set_task("0x27AD6437")
    null_transept_minion0_squad.place()
    placed_null_transept_minion0_squad = true
    null_trigger.reset()
    wall_trigger.reset()
    breech_trigger.reset()
    lane_null.wake()
    lane_wall.wake()
    lane_breech.wake()

script lane_null():
    sleep_until(null_trigger.is_triggered())
    sleep(1)
    null_transept_taken1_squad.set_task("0x01C718D9")
    null_transept_taken1_squad.place()
    placed_null_transept_taken1_squad = true
    sleep(3)
    null_transept_minion0_squad.set_task("0x01C718D9")

script lane_wall():
    sleep_until(wall_trigger.is_triggered())
    sleep(1)
    wall_transept_taken1_squad.set_task("0x2C13E609")
    wall_transept_taken1_squad.place()
    placed_wall_transept_taken1_squad = true
    sleep(3)
    breech_anchor1_squad.set_task("0x23E66702")

script lane_breech():
    sleep_until(breech_trigger.is_triggered())
    sleep(1)
    breech_transept_taken1_squad.set_task("0xC7CF30D1")
    breech_transept_taken1_squad.place()
    placed_breech_transept_taken1_squad = true

def after_breech_node():
    lane_node.wake()

script lane_node():
    sleep(3)
    shroud_transept_taken1_squad.set_task("0x802903C0")
    shroud_transept_taken1_squad.place()
    placed_shroud_transept_taken1_squad = true
    sleep(3)
    gateway_anchor1_squad.set_task("0x3FD4E60E")
    gateway_anchor1_squad.place()
    placed_gateway_anchor1_squad = true
    sleep(2)
    gateway_minion1_squad.set_task("0x3FD4E60E")
    gateway_minion1_squad.place()
    placed_gateway_minion1_squad = true
    sleep(7)
    breech_anchor2_squad.set_task("0xEE61A05E")
    breech_anchor2_squad.place()
    placed_breech_anchor2_squad = true
    breech_summon2_squad.set_task("0x5C19FE06")
    breech_summon2_squad.place()
    placed_breech_summon2_squad = true
    sleep(2)
    breech_anchor2_squad.set_task("0x23E66702")
    sleep(6)
    breech_anchor1_squad.set_task("0xEE61A05E")
    breech_anchor2_squad.set_task("0xEE61A05E")
    sleep(2)
    breech_minion1_squad.set_task("0x31570B4C")
    breech_minion1_squad.place()
    placed_breech_minion1_squad = true
    sleep(2)
    breech_minion3_squad.set_task("0x31570B4C")
    breech_minion3_squad.place()
    placed_breech_minion3_squad = true

def core_falls():
    sleep(2)
    gateway_minion1_squad.set_task("0x5A26612F")
    gateway_anchor1_squad.set_task("0x5A26612F")

# the retreat: a squad comes 6 s into the breech phase, then the transept squads all fall back
def begin_retreat():
    lane_retreat.wake()

script lane_retreat():
    sleep(6)
    transept_h1_squad.set_task("0xC1615B2C")
    transept_h1_squad.place()
    placed_transept_h1_squad = true
    sleep(4)
    wall_transept_minion0_squad.set_task("0x1AA01489")
    wall_transept_taken1_squad.set_task("0x1AA01489")
    breech_transept_minion0_squad.set_task("0x1AA01489")
    breech_transept_taken1_squad.set_task("0x1AA01489")
    null_transept_minion0_squad.set_task("0x1AA01489")

def place_breech():
    pass

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_touchdown\mission_touchdown\bundle_9405a5b0.es
#
# The caves: the encounter of phase_touchdown_infiltrate_shroud, in the bundle 0x9405a5b0 (no name
# found for it). Written (the 56578 reference notes' values and order): the cave and hall squads
# that come at the shroud trigger, with their tasks, and the two lures with their triggers. Not
# written: the Taken effect, the other cave, exterior and hall squads, the monitors. Authored from
# the row names.

@activity_bundle(0x9405a5b0)
bool placed_cave2_h1_squad = false
bool placed_hall1_h1_squad = false
objective infiltrate_objective
squad cave2_h1_squad
squad hall1_h1_squad
object hall_lure
object chasm_lure
player_trigger shroud_trigger
player_trigger hall_kickoff_trigger
player_trigger hall_fallback_trigger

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

# The cave and hall squads wait for the shroud trigger, each with its task, and the lures stand while the party crosses the hall (lanes of beats, see
# beats.mjs; the 56578 reference notes' values).
def place_caves():
    cave2_h1_squad.set_objective(infiltrate_objective)
    hall1_h1_squad.set_objective(infiltrate_objective)
    lane_shroud.wake()
    lane_lures.wake()

script lane_shroud():
    shroud_trigger.reset()
    sleep_until(shroud_trigger.is_triggered())
    cave2_h1_squad.set_task("0x88697CA4")
    cave2_h1_squad.place()
    placed_cave2_h1_squad = true
    hall1_h1_squad.set_task("0xC73B9F5D")
    hall1_h1_squad.place()
    placed_hall1_h1_squad = true

script lane_lures():
    hall_lure.create()
    hall_kickoff_trigger.reset()
    sleep_until(hall_kickoff_trigger.is_triggered())
    chasm_lure.create()
    sleep(2)
    hall_lure.delete_object()
    hall_fallback_trigger.reset()
    sleep_until(hall_fallback_trigger.is_triggered())
    sleep(4)
    chasm_lure.delete_object()

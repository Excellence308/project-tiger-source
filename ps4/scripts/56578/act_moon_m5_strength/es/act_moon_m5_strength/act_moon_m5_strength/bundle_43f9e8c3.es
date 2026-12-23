# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m5_strength\act_moon_m5_strength\bundle_43f9e8c3.es
#
# The launch tubes: the bundle 0x43f9e8c3 (slice set 24; no name found for it). Written: the
# eleven squads one run of the live capture shows activate in slice 24, in that order (the low and
# high court squads, the tube shuttle, front, rear and thralls, and the end squads). Not written:
# the other court, hold-point, gate and end squads, the triggers and the monitor, the squad groups
# (the rows list no children) and the ogre roar sequence: one run of the live capture does not
# show them change and what places them is not in the rows. The gate objects (o_gate_exit,
# o_gate_intro, o_gate_blocker) are opened by the generic stand-in in the first phase that lists
# the bundle, the cinematic.

@activity_bundle(0x43f9e8c3)
squad sq_court_low_b
objective obj_launchtubes_ch01_m03_friendly
squad sq_court_high_b
squad sq_tube_shuttle
squad sq_tube_thrall_a
squad sq_tube_front
squad sq_tube_rear
squad sq_tube_thrall_b
squad sq_tube_rear_upper
squad sq_tube_thrall_c
squad sq_end_center_thrall
squad sq_end_exit_thrall
object o_gate_exit
object o_gate_intro
object o_gate_blocker

def arm_squad(sq):
    sq.set_objective(obj_launchtubes_ch01_m03_friendly)

def place_group(squads):
    for sq in squads:
        arm_squad(sq)
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
            arm_squad(sq)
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

# stand-in (ours): opened when the area's objective starts; the trigger is not in the rows
def open_doors():
    o_gate_exit.create()
    o_gate_exit.set_device_position(1)
    o_gate_intro.create()
    o_gate_intro.set_device_position(1)
    o_gate_blocker.create()
    o_gate_blocker.set_device_position(1)

def place_tubes():
    place_squads([sq_court_low_b], [])
    place_squads([sq_court_high_b], [])
    place_squads([sq_tube_shuttle], [])
    place_squads([sq_tube_thrall_a], [])
    place_squads([sq_tube_front], [])
    place_squads([sq_tube_rear], [])
    place_squads([sq_tube_thrall_b], [])
    place_squads([sq_tube_rear_upper], [])
    place_squads([sq_tube_thrall_c], [])
    place_squads([sq_end_center_thrall], [])
    place_squads([sq_end_exit_thrall], [])

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m7_selection\act_moon_m7_selection\enc_strength_m7.es
#
# Strength: the bundle enc_strength_m7 (slice set 88). Written: the first two exploders
# (sq_m7_exploder1 and sq_m7_exploder2), the squads one run of the live capture serves on the load
# of slice 88. Not written: the other four exploders, the shriekers, the wizard, the strength
# triggers and monitors: one run of the live capture does not serve them and what places them is
# not in the rows.

@activity_bundle("enc_strength_m7")
squad sq_m7_exploder1
squad sq_m7_exploder2
objective obj_strength_m7
object o_gate_intro
object o_gate_selection
object o_gate_selection_b
object o_gate_rush

def arm_squad(sq):
    sq.set_objective(obj_strength_m7)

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
    o_gate_intro.set_device_position(1)
    o_gate_selection.set_device_position(1)
    o_gate_selection_b.set_device_position(1)
    o_gate_rush.set_device_position(1)

def place_exploders():
    place_squads([sq_m7_exploder1, sq_m7_exploder2], [])

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    o_gate_intro.create()
    o_gate_intro.set_device_position(1)
    o_gate_rush.create()
    o_gate_rush.set_device_position(1)
    o_gate_selection.create()
    o_gate_selection.set_device_position(1)
    o_gate_selection_b.create()
    o_gate_selection_b.set_device_position(1)

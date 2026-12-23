# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m01_valley\act_mars_m01_valley\bundle_866b68df.es
#
# The valley's props: the bundle bundle_866b68df (group id 0x866b68df, slice set 208; no name
# found for it; it is shared by the mars valley worlds). Written: the props the 56578 reference
# notes put out as the bundle loads (the patrol beacons, the large gate teleport, the Taken haze,
# and the sunken gate and the cable at rest, device position 0), so the gate and the cable are in
# the world's first list. Also written: the monitor's console (scp_placement_monitor, offered by
# the last phase). Not written: the Vex gate's defenders and the gate's wake (this mission does
# not use them), the Cabal patterns, the Taken base and the other objects of the bundle.

@activity_bundle(0x866b68df)
object o_gate_teleport_large_start
object o_valley_taken_fx
static_array<object, 3> patrol_beacons
act_mars_m01_valley_specopsgate scp_specops_gate
act_mars_m01_valley_overload scp_specops_overload
act_mars_m01_valley_interact scp_placement_monitor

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

@startup()
script sc_valley_rest():
    for prop in [patrol_beacons[0], patrol_beacons[1], patrol_beacons[2], o_gate_teleport_large_start, o_valley_taken_fx]:
        prop.create()
    scp_specops_gate.stand()
    scp_specops_overload.stand()

def arm_console():
    scp_placement_monitor.arm()

def console_used():
    return scp_placement_monitor.used()

def disarm_console():
    scp_placement_monitor.disarm()

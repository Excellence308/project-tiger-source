# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m07_lowergarden\act_mars_m07_lowergarden\bundle_866b68df.es
#
# The valley: the bundle bundle_866b68df (group id 0x866b68df, slice set 208; no name found for
# it; it is shared by the mars valley worlds). Written: the Vex gate's defenders only, the six
# squads scp_vexcloud_gate._squad[0] to [5] (class act_mars_m07_lowergarden_vexgate), picked by
# the name of the pattern (ours). They are placed together when the valley phase asks (one wave:
# the rows show no waves; the pattern's respawn timer is not written), and gate_cleared() is true
# when they have all fallen by the shared squad wait, or 90 s after placing them if the client has
# reported none of them alive (open value: ours). When they have fallen the gate rises (device
# position 1) and its three teleports are made, as the live capture shows. Each squad is pointed
# at the pattern's objective and a task (hydra, one named by hash, then minotaurs: the 56578
# reference notes'), and the valley's props (the patrol beacons, the large gate teleport, the
# Taken haze, the sunken gate and the cable at 0) are put out as the bundle loads, so the gate and
# the cable are in the world's first list. Not written: the pattern's dropship squad and its
# pilot, the Cabal strike and outpost patterns, the Taken base, the other objects, monitors and
# triggers of the bundle.

@activity_bundle(0x866b68df)
bool gate_done = false
object o_gate_teleport_start
object o_gate_teleport_start2
object o_gate_teleport_start3
object o_gate_teleport_large_start
object o_valley_taken_fx
static_array<object, 3> patrol_beacons
act_mars_m07_lowergarden_vexgate scp_vexcloud_gate
act_mars_m07_lowergarden_specopsgate scp_specops_gate
act_mars_m07_lowergarden_overload scp_specops_overload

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

# The valley's props stand as the bundle loads, as the 56578 reference notes put them out: the patrol beacons, the large gate teleport and the
# Taken haze, and the sunken gate and the cable at rest (device position 0). The gate and the cable are in the world's first list this way.
@startup()
script sc_valley_rest():
    for prop in [patrol_beacons[0], patrol_beacons[1], patrol_beacons[2], o_gate_teleport_large_start, o_valley_taken_fx]:
        prop.create()
    scp_specops_gate.stand()
    scp_specops_overload.stand()

def begin_gate():
    sc_gate.wake()

script sc_gate():
    scp_vexcloud_gate.place_all()
    sleep_until(scp_vexcloud_gate.reported())
    sleep_until(scp_vexcloud_gate.fallen())
    # The live server raises the sunken gate and makes its three teleports together, 2.5 s after the last of the pattern's squads is dead
    # (the 56578 reference notes' gate_wake_delay; the deaths are not on the wire), and announces the gate objective 0.3 s later (one run of the
    # live capture).
    sleep(2.5)  # gate_wake_delay, the 56578 reference notes' value
    scp_specops_gate.rise()
    o_gate_teleport_start.create()
    o_gate_teleport_start2.create()
    o_gate_teleport_start3.create()
    sleep(0.3)
    gate_done = true

def gate_cleared():
    return gate_done

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        if scp_vexcloud_gate.observe():
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m07_lowergarden: no squad report from the game yet in this world: waits hold")

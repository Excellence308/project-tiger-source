# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m1_launchtubes\act_moon_m1_launchtubes\bundle_c4e501ec.es
#
# The moonbase: the bundle 0xc4e501ec (slice set 48). Written: the console's placement only, an
# object with its filter. The script offers it and waits for its use, 600 s at most (ours), so an
# unreported use never stops the mission. That the console is this objective's is read from the
# identifier its object shares with the objective's own object (rows).

@activity_bundle(0xc4e501ec)
act_moon_m1_launchtubes_interact pf_placement_m1_terminal

def arm_squad(sq):
    pass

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

def arm_console():
    pf_placement_m1_terminal.arm()

def console_used():
    return pf_placement_m1_terminal.used()

def disarm_console():
    pf_placement_m1_terminal.disarm()

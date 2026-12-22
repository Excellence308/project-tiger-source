# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_paradox\mission_paradox\bundle_795379bc.es
#
# The vault: the bundle 0x795379bc (slice set 224; no name found for it). Written: its gate
# trigger (gate_trigger, with its volume gate_volume). That reaching it is what opens the vault is
# read from the row names; one run of the live capture does not show it change. Not written: the
# gate device (warp_ruins_gate_device: a device row with no object row, and nothing is sent for
# one), the squads, the gate performance, the kill volumes, the AI objective and the firing areas.

@activity_bundle(0x795379bc)
trigger_volume gate_volume
player_trigger gate_trigger bind(gate_volume)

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

def arm_gate():
    gate_trigger.reset()

def gate_reached():
    return gate_trigger.is_triggered()

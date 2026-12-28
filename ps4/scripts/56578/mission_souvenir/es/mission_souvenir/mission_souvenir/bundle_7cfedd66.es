# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_souvenir\mission_souvenir\bundle_7cfedd66.es
#
# The ring controller: the bundle 0x7cfedd66 (slice set 32; no name found for it). Written: the
# ring controller object one run of the live capture shows change. Not written: the failure
# teleport object, the failed sequence, the invisibility and failure hop-ons and the player
# filter: one run of the live capture does not show them change, or the language has no verb for
# them.

@activity_bundle(0x7cfedd66)
object ring_controller_object
hop_on invisibility_hop_on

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

# The cloak of this mission: the Hive here are far too strong to fight and are passed unseen, until the essence is taken at the
# tomb (a description of the original, destinypedia.com/Last_Rites: who is detected loses it for some seconds, and the mission
# goes on). The effect is the row's; that it is kept on everybody from the lens to the tomb is ours.
def cloak():
    invisibility_hop_on.keep_all_players()

def uncloak():
    invisibility_hop_on.clear_filter()

def arm_ring():
    ring_controller_object.create()

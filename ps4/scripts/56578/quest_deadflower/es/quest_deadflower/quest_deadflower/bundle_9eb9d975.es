# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_deadflower\quest_deadflower\bundle_9eb9d975.es
#
# Dread Patrol (237). The way is destinypedia's (Dread Patrol): a beacon in the Hull Breach and
# the lookout, a beacon in the Mausoleum and the race, a beacon in the Hall of Souls and the Taken
# hunt in the Trenchway. The steps work as the patrol missions of their kind do; the order of the
# blights is ours. The Trenchway (slice set 128): the prefabs taken_hunt_shroud and
# taken_hunt_shroud_ultra_group. That the single squad of the second is the champion is ours. Not
# written: the summoned troopers and wizards, the objectives of the enemies.

@activity_bundle(0x9eb9d975)
bool first_done = false
bool hunt_done = false
quest_deadflower_hunt taken_hunt_shroud
quest_deadflower_ultra taken_hunt_shroud_ultra_group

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

def place_of(n):
    return taken_hunt_shroud._blight_group[n].place_of()

def begin_hunt():
    sc_hunt.wake()

script sc_hunt():
    taken_hunt_shroud._taken_area_fx.create()
    taken_hunt_shroud._blight_group[0].begin()
    sleep_until(taken_hunt_shroud._blight_group[0].dead())
    taken_hunt_shroud._blight_group[0].finish()
    first_done = true
    taken_hunt_shroud._blight_group[1].begin()
    sleep_until(taken_hunt_shroud._blight_group[1].dead())
    taken_hunt_shroud._blight_group[1].finish()
    taken_hunt_shroud_ultra_group.begin()
    sleep_until(taken_hunt_shroud_ultra_group.dead())
    taken_hunt_shroud_ultra_group.finish()
    taken_hunt_shroud._taken_area_fx.delete_object()
    hunt_done = true

def first_cleared():
    return first_done

def hunt_cleared():
    return hunt_done

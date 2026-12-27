# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_turing\mission_turing\bundle_5e50029c.es
#
# The mind: the encounter of the phases in slice 128, in the bundle 0x5e50029c (no name found for
# it). Written: the entry's upper and lower snipers (entry_upper_sniper_squad,
# entry_lower_sniper_squad), the squads one run of the live capture serves on the load of slice
# 128, and the strike door (turing_strikedoor_device). Not written: the rest of the entry, the
# hall, the elevator, the depths and the malice squads, the vendor squad, the elevator device, the
# spawn and summon triggers, the boss teleport point set and the vendor's performance sensor: one
# run of the live capture does not serve them and what places them is not in the rows.

@activity_bundle(0x5e50029c)
device turing_strikedoor_device
squad entry_upper_sniper_squad
squad entry_lower_sniper_squad
mission_turing_squadwait cw_0
mission_turing_squadwait cw_1

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_turing_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == entry_upper_sniper_squad:
        cw_0.mark()
    if sq == entry_lower_sniper_squad:
        cw_1.mark()
    pass

def squad_gone(sq):
    if sq == entry_upper_sniper_squad:
        return cw_0.gone(entry_upper_sniper_squad, "entry_upper_sniper_squad", true, "in the last fight of this world, before its end")
    if sq == entry_lower_sniper_squad:
        return cw_1.gone(entry_lower_sniper_squad, "entry_lower_sniper_squad", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(entry_upper_sniper_squad, "entry_upper_sniper_squad", true, "in the last fight of this world, before its end") or held
        held = cw_1.observe(entry_lower_sniper_squad, "entry_lower_sniper_squad", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_turing: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending():
            if idle_after([entry_upper_sniper_squad, entry_lower_sniper_squad], []) > 0:
                cw_0.give_up("entry_upper_sniper_squad", entry_upper_sniper_squad, false)
                cw_1.give_up("entry_lower_sniper_squad", entry_lower_sniper_squad, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    return false

def lone_up(squads, groups):
    for sq in squads:
        if lone(sq):
            return true
    for group in groups:
        for sq in group:
            if lone(sq):
                return true
    return false

# Ours: a fight that had a clock before, or the last fight of the world (never its boss), also goes on once nothing in it has changed for
# 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party was in the area with nobody down
def squad_still(sq):
    if sq == entry_upper_sniper_squad:
        return cw_0.still_for()
    if sq == entry_lower_sniper_squad:
        return cw_1.still_for()
    return -1

# the seconds without a change after which this fight counts as idle, once it has had them; 0 before
def idle_after(squads, groups):
    least = -1
    left = 0
    for sq in squads:
        v = squad_still(sq)
        if v >= 0 and (least < 0 or v < least):
            least = v
        if v >= 0 and v < 180:
            return 0
        if v >= 0 and sq.was_reported_alive():
            left = left + sq.alive_count()
    for group in groups:
        for sq in group:
            v = squad_still(sq)
            if v >= 0 and (least < 0 or v < least):
                least = v
            if v >= 0 and v < 180:
                return 0
            if v >= 0 and sq.was_reported_alive():
                left = left + sq.alive_count()
    if left != 1 and least >= 180:
        return 180
    if least >= 240:
        return 240
    return 0

def place_group(squads):
    for sq in squads:
        arm_squad(sq)
        carry_mark(sq)
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
            arm_squad(sq)
            carry_mark(sq)
            sq.place()

def place_squads(squads, groups):
    place_group(squads)
    place_arrays(groups)

def group_dead(squads):
    ok = true
    for sq in squads:
        if not squad_gone(sq):
            ok = false
    return ok

def arrays_dead(groups):
    ok = true
    for group in groups:
        for sq in group:
            if not squad_gone(sq):
                ok = false
    return ok

def squads_dead(squads, groups):
    a = group_dead(squads)
    b = arrays_dead(groups)
    return a and b

# Place a group (single squads and arrays of squads) and wait for it to be dead.
def fight(squads, groups):
    place_squads(squads, groups)
    sleep_until(squads_dead(squads, groups))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def close_strike_door():
    turing_strikedoor_device.set_device_position(0)

def open_strike_door():
    turing_strikedoor_device.set_device_position(1)

def place_entry():
    place_squads([entry_upper_sniper_squad, entry_lower_sniper_squad], [])

def entry_cleared():
    return squads_dead([entry_upper_sniper_squad, entry_lower_sniper_squad], [])

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return entry_upper_sniper_squad.area_entered()

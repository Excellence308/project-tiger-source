# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_turing\mission_turing\bundle_5e50029c.es
#
# The mind: the encounter of the phases in slice 128, in the bundle 0x5e50029c (no name found for
# it). Written: the entry's upper and lower snipers (entry_upper_sniper_squad,
# entry_lower_sniper_squad), the squads one run of the live capture serves on the load of slice
# 128, the strike door (turing_strikedoor_device), and the rest of the entry, the hall, the depths
# and the elevator's squads. That run does not serve those: that each group comes at the spawn
# trigger of its name is inferred from the rows. Not written: elevator_vandal_squad and
# malice_thrall_squad (no spawn point found), the other malice squads, the vendor squad, the
# elevator device, the summon trigger, the boss teleport point set and the vendor's performance
# sensor.

@activity_bundle(0x5e50029c)
device turing_strikedoor_device
trigger_volume entry_anchor_spawn_volume
player_trigger entry_anchor_spawn_trigger bind(entry_anchor_spawn_volume)
trigger_volume hall_spawn_volume
player_trigger hall_spawn_trigger bind(hall_spawn_volume)
trigger_volume depths_spawn_volume
player_trigger depths_spawn_trigger bind(depths_spawn_volume)
trigger_volume depths_anchor_spawn_volume
player_trigger depths_anchor_spawn_trigger bind(depths_anchor_spawn_volume)
squad entry_upper_sniper_squad
squad entry_lower_sniper_squad
squad elevator_anchor_squad01
squad elevator_anchor_squad02
squad elevator_left_squad
squad elevator_right_squad
squad entry_front_anchor_squad
squad entry_lower_squad01
squad entry_lower_squad02
squad entry_anchor_squad
squad entry_anchor_adds_squad
squad hall_thrall_squad
squad hall_sniper_squad
squad depths_top_squad
squad depths_top_right_squad
squad depths_top_left_squad
squad depths_sniper_mid_squad
squad depths_sniper_rear_squad
squad depths_anchor_btm_squad
squad depths_btm_squad
mission_turing_squadwait cw_0
mission_turing_squadwait cw_1
mission_turing_squadwait cw_2
mission_turing_squadwait cw_3

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_turing_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == elevator_anchor_squad01:
        cw_0.mark()
    if sq == elevator_anchor_squad02:
        cw_1.mark()
    if sq == elevator_left_squad:
        cw_2.mark()
    if sq == elevator_right_squad:
        cw_3.mark()
    pass

def squad_gone(sq):
    if sq == elevator_anchor_squad01:
        return cw_0.gone(elevator_anchor_squad01, "elevator_anchor_squad01", true, "in the last fight of this world, before its end")
    if sq == elevator_anchor_squad02:
        return cw_1.gone(elevator_anchor_squad02, "elevator_anchor_squad02", true, "in the last fight of this world, before its end")
    if sq == elevator_left_squad:
        return cw_2.gone(elevator_left_squad, "elevator_left_squad", true, "in the last fight of this world, before its end")
    if sq == elevator_right_squad:
        return cw_3.gone(elevator_right_squad, "elevator_right_squad", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(elevator_anchor_squad01, "elevator_anchor_squad01", true, "in the last fight of this world, before its end") or held
        held = cw_1.observe(elevator_anchor_squad02, "elevator_anchor_squad02", true, "in the last fight of this world, before its end") or held
        held = cw_2.observe(elevator_left_squad, "elevator_left_squad", true, "in the last fight of this world, before its end") or held
        held = cw_3.observe(elevator_right_squad, "elevator_right_squad", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_turing: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending():
            if idle_after([elevator_anchor_squad01, elevator_anchor_squad02, elevator_left_squad, elevator_right_squad], []) > 0:
                cw_0.give_up("elevator_anchor_squad01", elevator_anchor_squad01, true)
                cw_1.give_up("elevator_anchor_squad02", elevator_anchor_squad02, true)
                cw_2.give_up("elevator_left_squad", elevator_left_squad, true)
                cw_3.give_up("elevator_right_squad", elevator_right_squad, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == elevator_anchor_squad01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == elevator_anchor_squad02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == elevator_left_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == elevator_right_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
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
    if sq == elevator_anchor_squad01:
        return cw_0.still_for()
    if sq == elevator_anchor_squad02:
        return cw_1.still_for()
    if sq == elevator_left_squad:
        return cw_2.still_for()
    if sq == elevator_right_squad:
        return cw_3.still_for()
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

def place_elevator():
    place_squads([elevator_anchor_squad01, elevator_anchor_squad02, elevator_left_squad, elevator_right_squad], [])

def elevator_cleared():
    return squads_dead([elevator_anchor_squad01, elevator_anchor_squad02, elevator_left_squad, elevator_right_squad], [])

# ours: the squads named for this trigger come when a player reaches it
@startup()
script ss_entry_anchor():
    entry_anchor_spawn_trigger.reset()
    sleep_until(entry_anchor_spawn_trigger.is_triggered())
    place_squads([entry_front_anchor_squad, entry_lower_squad01, entry_lower_squad02, entry_anchor_squad, entry_anchor_adds_squad], [])

# ours: the squads named for this trigger come when a player reaches it
@startup()
script ss_hall():
    hall_spawn_trigger.reset()
    sleep_until(hall_spawn_trigger.is_triggered())
    place_squads([hall_thrall_squad, hall_sniper_squad], [])

# ours: the squads named for this trigger come when a player reaches it
@startup()
script ss_depths():
    depths_spawn_trigger.reset()
    sleep_until(depths_spawn_trigger.is_triggered())
    place_squads([depths_top_squad, depths_top_right_squad, depths_top_left_squad, depths_sniper_mid_squad, depths_sniper_rear_squad], [])

# ours: the squads named for this trigger come when a player reaches it
@startup()
script ss_depths_anchor():
    depths_anchor_spawn_trigger.reset()
    sleep_until(depths_anchor_spawn_trigger.is_triggered())
    place_squads([depths_anchor_btm_squad, depths_btm_squad], [])

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return entry_upper_sniper_squad.area_entered()

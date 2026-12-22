# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m5_strength\act_moon_m5_strength\enc_strength_m5.es
#
# Strength: the bundle enc_strength_m5 (slice set 88). The squads, their tasks and the order of
# the approach are the 56578 reference notes' (every task is a task of obj_strength_m5 in the
# export), written here from tables. Entering the bubble: the ledge, the hall and the annex
# troopers go in on their tasks; a cutter flies in, the cave floor is tasked while it is there and
# dropped from it, the cutter leaves, and once it is gone the tower and the bridge go in and the
# wave is announced. Each thrall rush is a second after its own volume. The sequence starts as the
# entry phase does, not on the bubble volume: the host drops a report of a volume crossed before
# the phase started (ours). The cutter's and the drop's timings are the reference's; the wait for
# the cutter to be gone is the reference's own (it has no cap there) with a safety net of ours
# that cannot release before a cutter could have flown its exit path. The thrall rushes wait for
# their volumes with no cap. Not written: the cave thrall, the annex ogre and the intro and guard
# volumes (the reference places none of them). The gate objects (o_gate_rush, o_gate_intro,
# o_gate_selection, o_gate_selection_b) are opened by the generic stand-in; o_m3_doors is left
# closed (nothing in the rows or the script says what it is).

@activity_bundle("enc_strength_m5")
squad sq_cave_ledge
squad sq_hall
squad sq_annex_troopers
squad sq_tower
squad sq_bridge
squad sq_cave_floor
squad sq_m5_thrall_a
squad sq_m5_thrall_b
squad sq_cutter
squad_member sq_cutter__pilot
control_point_set cps_cutter_1_entry
control_point_set cps_cutter_1_exit
sequence seq_wave_announce1
trigger_volume tv_thrall_rush
player_trigger pt_thrall_rush bind(tv_thrall_rush)
trigger_volume tv_thrall_rush_b
player_trigger pt_thrall_rush_b bind(tv_thrall_rush_b)
objective obj_strength_m5
object o_gate_rush
object o_gate_intro
object o_gate_selection
object o_gate_selection_b
c_command_script __cs

def arm_squad(sq):
    sq.set_objective(obj_strength_m5)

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
    o_gate_rush.create()
    o_gate_rush.set_device_position(1)
    o_gate_intro.create()
    o_gate_intro.set_device_position(1)
    o_gate_selection.create()
    o_gate_selection.set_device_position(1)
    o_gate_selection_b.create()
    o_gate_selection_b.set_device_position(1)

def field(sq, task):
    arm_squad(sq)
    sq.set_task(task)
    sq.place()

def ship_in(pilot, path, ability, hops, doors):
    __cs.clear()
    __cs.snap_to(path, 0)
    __cs.ability("dropship", ability)
    for hop in range(1, hops):
        __cs.move_to(path, hop, false)
    if hops > 0:
        __cs.move_to(path, hops, true)
    if doors:
        __cs.set_channel_scalar("doors", 1)
    pilot.place()
    pilot.execute(__cs)

def ship_out(pilot, path, ability, doors):
    __cs.clear()
    if doors:
        __cs.set_channel_scalar("doors", 0)
    __cs.move_to(path, 0, false)
    __cs.ability("dropship", ability)
    pilot.execute(__cs)

# A ship has gone once the client has reported its squad alive and the count then reads 0 (ours: a ship's squad is a transport squad, which the
# shared wait on squads does not hold, and a count of 0 before the first report is not a departure).
def ship_gone(ship):
    return ship.was_reported_alive() and ship.alive_count() == 0

def place_entry():
    approach.wake()
    rush_0.wake()
    rush_1.wake()

script approach():
    field(sq_cave_ledge, "0xD9AB9511")
    field(sq_hall, "0xD8DFEE1D")
    field(sq_annex_troopers, "0x5CD5B2D1")
    ship_in(sq_cutter__pilot, cps_cutter_1_entry, "enter_1", 0, false)
    sleep(8)
    arm_squad(sq_cave_floor)
    sq_cave_floor.set_task("0x8231A2B3")
    sleep(2)
    sq_cutter__pilot.drop_squad(sq_cave_floor)
    sleep(3)
    ship_out(sq_cutter__pilot, cps_cutter_1_exit, "exit_1", false)
    sleep_until_timeout(ship_gone(sq_cutter), 120)  # open value (ours): a safety net, see SHIP_CAP
    field(sq_tower, "0x0F2672E5")
    field(sq_bridge, "0x5DDC569C")
    seq_wave_announce1.start()

script rush_0():
    pt_thrall_rush.reset()
    sleep_until(pt_thrall_rush.is_triggered())
    sleep(1)
    field(sq_m5_thrall_a, "0x9156048B")

script rush_1():
    pt_thrall_rush_b.reset()
    sleep_until(pt_thrall_rush_b.is_triggered())
    sleep(1)
    field(sq_m5_thrall_b, "0x9156048B")

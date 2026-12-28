# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m6_reactor\act_moon_m6_reactor\enc_lowercitadel_amb1.es
#
# The Lower Citadel's ambush: the bundle enc_lowercitadel_amb1 (slice set 40; the FNV-1 of the
# name is the group id 0x651ac41f; act_moon_m3_lowercitadel scripts the same bundle in full). The
# squads of its Wisdom side take their tasks, volumes and order from the 56578 reference notes'
# encounter of it (an older build's: 56578 has none; every task named is a task of the export):
# the Wisdom transport (pt_strike_front), the two Wisdom waves (pt_wisdom_wave, the second a
# second after the first is dead), the Wisdom hall (pt_wisdom_hall), and the Wisdom cutter with
# its Knights (pt_dropship_wisdom), each a second after its volume. The volumes are read from the
# phase start (the reference loads the bundle with the bubble). Not written: the Strength side,
# the wormway, the arena and its minions, the dynamic objects and the squad groups.

@activity_bundle(0x651ac41f)
bool dropped_wisdom = false
squad sq_wisdom_trans
squad sq_hall_wisdom
squad sq_wisdom_wave1
squad sq_wisdom_wave2
squad sq_drop_wisdom
squad sq_drop_wisdom_cutter
squad_member sq_drop_wisdom_cutter__pilot
control_point_set cps_drop_wisdom_entry_path
control_point_set cps_drop_wisdom_exit_path
trigger_volume tv_dropship_wisdom
player_trigger pt_dropship_wisdom bind(tv_dropship_wisdom)
trigger_volume tv_strike_front
player_trigger pt_strike_front bind(tv_strike_front)
trigger_volume tv_wisdom_wave
player_trigger pt_wisdom_wave bind(tv_wisdom_wave)
trigger_volume tv_wisdom_hall
player_trigger pt_wisdom_hall bind(tv_wisdom_hall)
objective obj_lowercitadel_amb1
c_command_script __cs
act_moon_m6_reactor_squadwait cw_0
static_array<object, 10> dynamics

def arm_squad(sq):
    sq.set_objective(obj_lowercitadel_amb1)

# The wait on a squad (ours, see act_moon_m6_reactor_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_wisdom_wave1:
        cw_0.mark()
    pass

def squad_gone(sq):
    if sq == sq_wisdom_wave1:
        return cw_0.gone(sq_wisdom_wave1, "sq_wisdom_wave1", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_wisdom_wave1, "sq_wisdom_wave1", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_moon_m6_reactor: no squad report from the game yet in this world: waits hold")
        if cw_0.pending():
            if idle_after([sq_wisdom_wave1], []) > 0:
                cw_0.give_up("sq_wisdom_wave1", sq_wisdom_wave1, false)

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
    if sq == sq_wisdom_wave1:
        return cw_0.still_for()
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

def field(sq, task):
    arm_squad(sq)
    sq.set_task(task)
    carry_mark(sq)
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

def drop_from(pilot, sq):
    carry_mark(sq)
    pilot.drop_squad(sq)

def ferry_wisdom():
    arm_squad(sq_drop_wisdom)
    sq_drop_wisdom.set_task("0x288BE48A")
    ship_in(sq_drop_wisdom_cutter__pilot, cps_drop_wisdom_entry_path, "enter_1", 0, false)
    sleep(10)
    drop_from(sq_drop_wisdom_cutter__pilot, sq_drop_wisdom)
    dropped_wisdom = true
    sleep(3)
    ship_out(sq_drop_wisdom_cutter__pilot, cps_drop_wisdom_exit_path, "exit_1", false)

def begin_wisdom_side():
    at_drop.wake()
    at_front.wake()
    at_wave.wake()
    at_hall.wake()

script at_drop():
    pt_dropship_wisdom.reset()
    sleep_until(pt_dropship_wisdom.is_triggered())
    sleep(1)
    ferry_wisdom()

script at_front():
    pt_strike_front.reset()
    sleep_until(pt_strike_front.is_triggered())
    sleep(1)
    field(sq_wisdom_trans, "0x3C18FBCE")

script at_wave():
    pt_wisdom_wave.reset()
    sleep_until(pt_wisdom_wave.is_triggered())
    sleep(1)
    field(sq_wisdom_wave1, "0xDE76F79F")
    sleep_until(squads_dead([sq_wisdom_wave1], []))
    sleep(1)
    field(sq_wisdom_wave2, "0xDE76F79F")

script at_hall():
    pt_wisdom_hall.reset()
    sleep_until(pt_wisdom_hall.is_triggered())
    sleep(1)
    field(sq_hall_wisdom, "0xDE76F79F")

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    dynamics[0].create()
    dynamics[1].create()
    dynamics[2].create()
    dynamics[3].create()
    dynamics[4].create()
    dynamics[5].create()
    dynamics[6].create()
    dynamics[7].create()
    dynamics[8].create()
    dynamics[9].create()

@startup()
script sc_area():
    make_area()

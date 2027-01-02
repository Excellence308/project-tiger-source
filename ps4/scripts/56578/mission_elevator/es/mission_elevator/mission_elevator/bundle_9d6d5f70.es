# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_elevator\mission_elevator\bundle_9d6d5f70.es
#
# The ball: the bundle 0x9d6d5f70 (slice set 8; no name found for it). Written: the squads one run
# of the live capture shows change, in that order: the elevator squad; the second ambush sniper
# with the lower ambush squad, then the third ambush sniper with the anchor ambush squad; the
# Taken mid squads 1 and 2, the mid snipers (lower, upper), the mid anchor and the Fallen mid
# squad; the two Fallen ring squads and the ring sniper; the first then the second phalanx ring
# squad; the lift sniper, lift squad, lift anchor and boss-kill squad; the boss squad; the three
# psion boss squads; the boss snipers (centre, left, right); the ten triggers with volumes it
# crosses (the elevator, ambush, mid-section, ring, lift, knight-ring, Taken-ring,
# remove-elevator-squad and boss triggers and pt_ketch_peace_out), declared; and the shade
# performance, which plays the boss's entrance from his own list in the content. Not written: the
# first ambush sniper, the elevator objects, the ball elevators' objects (their devices and the
# middle one's monitors are used), the outer elevators' other devices, the ultra invulnerability
# hop-on and filters, the Taken fx object, the teleport point, the ketch monitor, the spawn
# overrides and the squad groups: one run of the live capture does not show them change and what
# places them is not in the rows. That the squads of a group belong to the trigger named for them
# is inferred from the row names (open).

@activity_bundle(0x9d6d5f70)
bool bridge_done = false
bool gantry_done = false
bool ring_done = false
bool boss_done = false
device ball_panels_device
device fallen_crate_device
trigger_volume elevator_spawn_volume
player_trigger elevator_spawn_trigger bind(elevator_spawn_volume)
trigger_volume ambush_volume
player_trigger ambush_trigger bind(ambush_volume)
trigger_volume midsecton_spawn_volume
player_trigger midsecton_spawn_trigger bind(midsecton_spawn_volume)
trigger_volume spawn_ring_volume
player_trigger spawn_ring_trigger bind(spawn_ring_volume)
trigger_volume knight_ring_spawn_volume
player_trigger knight_ring_spawn_trigger bind(knight_ring_spawn_volume)
trigger_volume taken_ring_spawn_volume
player_trigger taken_ring_spawn_trigger bind(taken_ring_spawn_volume)
trigger_volume lift_spawn_volume
player_trigger lift_spawn_trigger bind(lift_spawn_volume)
trigger_volume remove_elevator_squad_volume
player_trigger remove_elevator_squad_trigger bind(remove_elevator_squad_volume)
trigger_volume boss_volume
player_trigger boss_trigger bind(boss_volume)
trigger_volume tv_ketch_peace_out
player_trigger pt_ketch_peace_out bind(tv_ketch_peace_out)
performance shade_machine
squad elevator_squad
squad sniper_ambush_squad02
squad lower_ambush_squad
squad sniper_ambush_squad03
squad anchor_ambush_squad
squad taken_mid_squad01
squad taken_mid_squad02
squad sniper_mid_lower_squad
squad sniper_mid_upper_squad
squad anchor_mid_squad
squad fallen_mid_squad
squad fallen_ring_squad01
squad fallen_ring_squad02
squad sniper_ring_squad
squad phalanx_ring_squad01
squad phalanx_ring_squad02
squad lift_sniper_squad
squad lift_squad
squad lift_anchor_squad
squad boss_kill_squad
squad boss_squad
squad psion_boss_squad01
squad psion_boss_squad02
squad psion_boss_squad03
squad sniper_boss_center_squad
squad sniper_boss_left_squad
squad sniper_boss_right_squad
mission_elevator_elevator_door specops_ball_elevator_a
mission_elevator_elevator specops_ball_elevator_b
mission_elevator_elevator_door specops_ball_elevator_c
mission_elevator_squadwait cw_0
mission_elevator_squadwait cw_1
mission_elevator_squadwait cw_2
mission_elevator_squadwait cw_3
mission_elevator_squadwait cw_4
mission_elevator_squadwait cw_5
mission_elevator_squadwait cw_6

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_elevator_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == taken_mid_squad01:
        cw_0.mark()
    if sq == taken_mid_squad02:
        cw_1.mark()
    if sq == sniper_mid_lower_squad:
        cw_2.mark()
    if sq == sniper_mid_upper_squad:
        cw_3.mark()
    if sq == anchor_mid_squad:
        cw_4.mark()
    if sq == fallen_mid_squad:
        cw_5.mark()
    if sq == boss_squad:
        cw_6.mark()
    pass

def squad_gone(sq):
    if sq == taken_mid_squad01:
        return cw_0.gone(taken_mid_squad01, "taken_mid_squad01", false, "")
    if sq == taken_mid_squad02:
        return cw_1.gone(taken_mid_squad02, "taken_mid_squad02", false, "")
    if sq == sniper_mid_lower_squad:
        return cw_2.gone(sniper_mid_lower_squad, "sniper_mid_lower_squad", false, "")
    if sq == sniper_mid_upper_squad:
        return cw_3.gone(sniper_mid_upper_squad, "sniper_mid_upper_squad", false, "")
    if sq == anchor_mid_squad:
        return cw_4.gone(anchor_mid_squad, "anchor_mid_squad", false, "")
    if sq == fallen_mid_squad:
        return cw_5.gone(fallen_mid_squad, "fallen_mid_squad", false, "")
    if sq == boss_squad:
        return cw_6.gone(boss_squad, "boss_squad", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(taken_mid_squad01, "taken_mid_squad01", false, "") or held
        held = cw_1.observe(taken_mid_squad02, "taken_mid_squad02", false, "") or held
        held = cw_2.observe(sniper_mid_lower_squad, "sniper_mid_lower_squad", false, "") or held
        held = cw_3.observe(sniper_mid_upper_squad, "sniper_mid_upper_squad", false, "") or held
        held = cw_4.observe(anchor_mid_squad, "anchor_mid_squad", false, "") or held
        held = cw_5.observe(fallen_mid_squad, "fallen_mid_squad", false, "") or held
        held = cw_6.observe(boss_squad, "boss_squad", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_elevator: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending():
            if idle_after([taken_mid_squad01, taken_mid_squad02, sniper_mid_lower_squad, sniper_mid_upper_squad, anchor_mid_squad, fallen_mid_squad, boss_squad], []) > 0:
                cw_0.give_up("taken_mid_squad01", taken_mid_squad01, false)
                cw_1.give_up("taken_mid_squad02", taken_mid_squad02, true)
                cw_2.give_up("sniper_mid_lower_squad", sniper_mid_lower_squad, false)
                cw_3.give_up("sniper_mid_upper_squad", sniper_mid_upper_squad, false)
                cw_4.give_up("anchor_mid_squad", anchor_mid_squad, false)
                cw_5.give_up("fallen_mid_squad", fallen_mid_squad, true)
            elif (cw_0.met(taken_mid_squad01) or cw_1.met(taken_mid_squad02) or cw_2.met(sniper_mid_lower_squad) or cw_3.met(sniper_mid_upper_squad) or cw_4.met(anchor_mid_squad) or cw_5.met(fallen_mid_squad)) and fight_quiet([taken_mid_squad01, taken_mid_squad02, sniper_mid_lower_squad, sniper_mid_upper_squad, anchor_mid_squad, fallen_mid_squad, boss_squad]):
                cw_0.leave_out("taken_mid_squad01", taken_mid_squad01)
                cw_1.leave_out("taken_mid_squad02", taken_mid_squad02)
                cw_2.leave_out("sniper_mid_lower_squad", sniper_mid_lower_squad)
                cw_3.leave_out("sniper_mid_upper_squad", sniper_mid_upper_squad)
                cw_4.leave_out("anchor_mid_squad", anchor_mid_squad)
                cw_5.leave_out("fallen_mid_squad", fallen_mid_squad)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == taken_mid_squad02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == fallen_mid_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == boss_squad:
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
    if sq == taken_mid_squad01:
        return cw_0.still_for()
    if sq == taken_mid_squad02:
        return cw_1.still_for()
    if sq == sniper_mid_lower_squad:
        return cw_2.still_for()
    if sq == sniper_mid_upper_squad:
        return cw_3.still_for()
    if sq == anchor_mid_squad:
        return cw_4.still_for()
    if sq == fallen_mid_squad:
        return cw_5.still_for()
    if sq == boss_squad:
        return cw_6.still_for()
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

# the same with the shorter time a squad the client never reported gets
def fight_quiet(squads):
    for sq in squads:
        v = squad_still(sq)
        if v >= 0 and v < 60:
            return false
    return true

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

def open_elevator_doors():
    specops_ball_elevator_a.open_bottom()
    specops_ball_elevator_b.open_bottom()
    specops_ball_elevator_c.open_bottom()

def ride_elevator():
    specops_ball_elevator_b.open_bottom()
    specops_ball_elevator_b.ride()

def rest_devices():
    ball_panels_device.set_device_position(0)
    fallen_crate_device.set_device_position(0)

def open_ball_panels():
    ball_panels_device.set_device_position(1)

def open_crate():
    fallen_crate_device.set_device_position(1)

def begin_bridge():
    sc_bridge.wake()

script sc_bridge():
    elevator_spawn_trigger.reset()
    ambush_trigger.reset()
    sleep_until(elevator_spawn_trigger.is_triggered())
    place_squads([elevator_squad], [])
    sleep_until(ambush_trigger.is_triggered())
    place_squads([sniper_ambush_squad02, lower_ambush_squad], [])
    place_squads([sniper_ambush_squad03, anchor_ambush_squad], [])
    bridge_done = true

def bridge_cleared():
    return bridge_done

def begin_gantry():
    sc_gantry.wake()

script sc_gantry():
    midsecton_spawn_trigger.reset()
    sleep_until(midsecton_spawn_trigger.is_triggered())
    place_squads([taken_mid_squad01, taken_mid_squad02, sniper_mid_lower_squad, sniper_mid_upper_squad, anchor_mid_squad, fallen_mid_squad], [])
    sleep_until(squads_dead([taken_mid_squad01, taken_mid_squad02, sniper_mid_lower_squad, sniper_mid_upper_squad, anchor_mid_squad, fallen_mid_squad], []))
    gantry_done = true

def gantry_cleared():
    return gantry_done

def begin_ring():
    sc_ring.wake()

script sc_ring():
    spawn_ring_trigger.reset()
    taken_ring_spawn_trigger.reset()
    knight_ring_spawn_trigger.reset()
    lift_spawn_trigger.reset()
    sleep_until(spawn_ring_trigger.is_triggered())
    place_squads([fallen_ring_squad01, fallen_ring_squad02, sniper_ring_squad], [])
    sleep_until(taken_ring_spawn_trigger.is_triggered())
    place_squads([phalanx_ring_squad01], [])
    sleep_until(knight_ring_spawn_trigger.is_triggered())
    place_squads([phalanx_ring_squad02], [])
    sleep_until(lift_spawn_trigger.is_triggered())
    place_squads([lift_sniper_squad, lift_squad, lift_anchor_squad, boss_kill_squad], [])
    ring_done = true

def ring_cleared():
    return ring_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    boss_kill_squad.remove()
    place_squads([boss_squad], [])
    shade_machine.start_performance("0xF1FD5203", "complete")  # his entrance, the content's own
    sc_boss_waves.wake()
    sleep_until(squads_dead([boss_squad], []))
    sc_boss_waves.kill()
    boss_done = true

def boss_cleared():
    return boss_done

# Project Golden Age's clock, from a recording of the original: the Psions after 29 s, then the Snipers and the Psions again every 48 s.
script sc_boss_waves():
    sleep(29)
    place_squads([psion_boss_squad01, psion_boss_squad02, psion_boss_squad03], [])
    while true:
        sleep(47)
        for sq in [sniper_boss_center_squad, sniper_boss_left_squad, sniper_boss_right_squad]:
            sq.respawn()
        sleep(1)
        for sq in [psion_boss_squad01, psion_boss_squad02, psion_boss_squad03]:
            sq.respawn()

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return elevator_squad.area_entered()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    specops_ball_elevator_a.o_elevator.create()
    specops_ball_elevator_b.o_elevator.create()
    specops_ball_elevator_c.o_elevator.create()

@startup()
script sc_area():
    make_area()

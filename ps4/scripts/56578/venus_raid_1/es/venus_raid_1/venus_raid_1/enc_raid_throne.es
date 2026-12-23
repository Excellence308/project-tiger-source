# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1\enc_raid_throne.es
#
# The Glass Throne's room, which the Gatekeepers and Atheon share: the encounter
# of throne_phase01 and throne_phase02 besides their own, in the bundle
# enc_raid_throne. The door, the throne's glass, two pillars and the four time
# gates they open: a and b of the past, a and b of the future. At the Gatekeepers,
# while the way to the past is open, a Praetorian comes for the pillar that opened
# it, again and again; if it gets to stand there the gates shut, and the pillar has
# to be turned once more.
#
# From the rows: the pillars, the gates, the Praetorian's squad and the pillar's
# objective, whose one place is the plate. That the Praetorian shuts the gates is
# the community's (Destinypedia, unverified). The seconds, and that only the
# past's pillar is attacked, are ours: open values. Not written: the present's two
# Oracles, the Praetorians' shields, the at_p8 timers, the monitor of the present,
# the effects on who is left behind.

@activity_bundle("enc_raid_throne")
object glass_throne_present
object glass_throne_plane
object o_raid_throne_door
object o_ultra_minotaur_fx
static_array<object, 10> dynamic_object_candy
venus_raid_1_pillar past_pillar
venus_raid_1_pillar future_pillar
venus_raid_1_time_gate vex_raid_time_gate_past_a
venus_raid_1_time_gate vex_raid_time_gate_past_b
venus_raid_1_time_gate vex_raid_time_gate_future_a
venus_raid_1_time_gate vex_raid_time_gate_future_b
static_array<squad, 1> sq_p_past_minotaur
int attacker_after = 3     # open value: seconds from the gates to the first Praetorian
int attacker_again = 7     # open value: from one's death to the next
bool furnished = false
bool attacked = false
bool past_open = false
bool future_open = false

def furnish():
    if furnished:
        return
    furnished = true
    for o in dynamic_object_candy:
        o.create()
    glass_throne_present.create()
    glass_throne_present.set_device_position(0)
    o_raid_throne_door.create()
    o_raid_throne_door.set_device_position(0)
    past_pillar.make()
    future_pillar.make()

def door(open):
    if open:
        o_raid_throne_door.set_device_position(1)
    else:
        o_raid_throne_door.set_device_position(0)

# side: 0 the past, 1 the future.
def pillar(side):
    if side == 0:
        return past_pillar
    return future_pillar

def opened(side):
    if side == 0:
        return past_open
    return future_open

def gates(side):
    if side == 0:
        return [vex_raid_time_gate_past_a, vex_raid_time_gate_past_b]
    return [vex_raid_time_gate_future_a, vex_raid_time_gate_future_b]

def mark(side, open):
    if side == 0:
        past_open = open
    else:
        future_open = open

def open_gates(side):
    for g in gates(side):
        g.open()
    mark(side, true)

def close_gates(side):
    for g in gates(side):
        g.close()
    mark(side, false)

# One gate of a time, for what comes out of it.
def show_gate(side):
    gates(side)[0].open()

# The pillar waits for somebody to stand on it. fought_over: Praetorians come for it.
def arm(side, fought_over):
    attacked = fought_over
    if side == 0:
        past_pillar.arm()
        sc_past.restart()
    else:
        future_pillar.arm()
        sc_future.restart()

# This time is done with: nobody goes there any more and its pillar is dark. Who
# is still there finds the other gate open.
def finish(side):
    if side == 0:
        sc_past.kill()
        sc_attacker.kill()
        sq_p_past_minotaur[0].remove()
    else:
        sc_future.kill()
    gates(side)[0].close()
    pillar(side).disarm()

# And nobody comes back.
def seal(side):
    finish(side)
    close_gates(side)

script sc_past():
    while true:
        sleep_until(past_pillar.turned, 0.5)
        open_gates(0)
        if attacked:
            sc_attacker.wake()
        sleep_until(not past_pillar.turned, 0.5)
        close_gates(0)

script sc_future():
    sleep_until(future_pillar.turned, 0.5)
    open_gates(1)

script sc_attacker():
    sleep(attacker_after)
    sq = sq_p_past_minotaur[0]
    past_pillar.march(sq)
    for name in ["temper_combat_no_teleport_path", "0x61902440", "0xE41EE95C"]:
        sq.activate_temperament(name)
    while true:
        sq.respawn()
        sleep_until_timeout(sq.alive_count() > 0, 15)
        while sq.alive_count() > 0:
            past_pillar.seize(sq.count_at_firing_area() > 0)
            sleep(1)
        past_pillar.seize(false)
        sleep(attacker_again)

# Atheon's entrance: the glass turns, he takes shape behind it.
def unveil(way_in):
    glass_throne_present.set_device_position(1)
    door(way_in)
    sleep(2)
    o_ultra_minotaur_fx.create()
    o_ultra_minotaur_fx.set_device_position(0)
    glass_throne_plane.create()
    glass_throne_present.set_device_position(0.1)
    glass_throne_plane.set_device_position(0.1)
    sleep(5)
    seal(0)
    seal(1)
    o_ultra_minotaur_fx.set_device_position(0.1)
    sc_unveil.wake()

script sc_unveil():
    sleep(3)
    glass_throne_present.set_device_position(1)
    glass_throne_plane.set_device_position(1)
    sleep(3)
    o_ultra_minotaur_fx.set_device_position(0.2)

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\moon_raid_1\moon_raid_1\raid1_lens_hall.es
#
# The hall: the encounter of raid1_lens_hall_phase, in the bundle of this name. A
# passage with two bends. Three thrall stand in it as if they were statues, more wait
# behind each bend, and thrall come from its far end for as long as somebody is in it.
# Two walls shut it, each held by a Shrieker above it: the wall goes when he is dead. A
# wall is solid at device position 1 and gone at 0, as the crystal room's barriers are.
# Behind the hall a door to a chest stands open. In play it shut again after a while; it is
# left open here, so nobody misses the chest or is shut in.
#
# From the rows: the squads with their places, the two walls, the door, the chest, the
# triggers; the objectives' areas say which half of the hall each is for (obj_hall_right
# the first, obj_hall_left the second). In play the four triggers came within 16
# seconds. The flow is the community's (Destinypedia, unverified). The counts and the
# seconds are ours: open values.

@activity_bundle("raid1_lens_hall")
objective obj_hall_left
objective obj_hall_right
static_array<squad, 2> sq_turret
@member_counts([{0x19C57E65: 5}, {0x19C57E65: 5}, {0x19C57E65: 5}, {0x19C57E65: 5}, {0x19C57E65: 5}, {0x19C57E65: 5}])
static_array<squad, 6> sq_thrall
@member_counts([{0x19C57E65: 2}, {0x19C57E65: 2}])
static_array<squad, 2> sq_exploder
squad sq_dredge
squad sq_posed_thrall_1
squad_member sq_posed_thrall_1__cell_1
squad sq_posed_thrall_2
squad_member sq_posed_thrall_2__cell_1
squad sq_posed_thrall_3
squad_member sq_posed_thrall_3__cell_1
@member_counts([{0x19C57E65: 3}, {0x19C57E65: 3}, {0x19C57E65: 3}, {0x19C57E65: 3}, {0x19C57E65: 3}])
static_array<squad, 5> sq_intro_thrall
object no_wall_device_1
object no_wall_device_2
object no_door_device
object no_chest
trigger_volume tv_enc_start
player_trigger pt_enc_start bind(tv_enc_start)
trigger_volume tv_enc_end
player_trigger pt_enc_end bind(tv_enc_end)
int wave_seconds = 8
int left_over = 4          # the next thrall come when this few are left
bool over = false

def furnish():
    no_wall_device_1.create()
    no_wall_device_1.set_device_position(1)
    no_wall_device_2.create()
    no_wall_device_2.set_device_position(1)
    no_door_device.create()
    no_door_device.set_device_position(1)
    no_chest.create()
    pt_enc_start.reset()
    pt_enc_end.reset()
    put(sq_posed_thrall_1, obj_hall_right)
    put(sq_posed_thrall_2, obj_hall_right)
    put(sq_posed_thrall_3, obj_hall_right)

def begin():
    sc_hall.wake()

def finish():
    over = true

# Crota's fight begins (raid1_lens_council.leave has why).
def leave():
    sc_hall.kill()
    sc_waves.kill()
    for sq in [sq_dredge, sq_posed_thrall_1, sq_posed_thrall_2, sq_posed_thrall_3]:
        sq.kill()
    for row in [sq_turret, sq_thrall, sq_exploder, sq_intro_thrall]:
        for sq in row:
            sq.kill()

def put(sq, row):
    sq.set_objective(row)
    sq.set_task(0)
    sq.respawn()

script sc_hall():
    sleep_until(pt_enc_start.is_triggered(), 0.5)
    # One run of the original places both Shriekers at once, and all the intro thrall.
    put(sq_turret[0], obj_hall_right)
    put(sq_turret[1], obj_hall_left)
    put(sq_intro_thrall[0], obj_hall_right)
    put(sq_intro_thrall[3], obj_hall_right)
    put(sq_intro_thrall[1], obj_hall_left)
    put(sq_intro_thrall[2], obj_hall_left)
    put(sq_intro_thrall[4], obj_hall_left)
    sc_waves.wake()
    sleep(1)
    sleep_until(sq_turret[0].alive_count() == 0, 0.5)
    no_wall_device_1.set_device_position(0)
    put(sq_dredge, obj_hall_left)
    sleep(1)
    sleep_until(sq_turret[1].alive_count() == 0, 0.5)
    no_wall_device_2.set_device_position(0)
    sleep_until(pt_enc_end.is_triggered(), 0.5)
    over = true

def left():
    n = sq_exploder[0].alive_count() + sq_exploder[1].alive_count()
    for i in range(0, 6):
        n = n + sq_thrall[i].alive_count()
    return n

# They run for the half the party is in: the first while its wall stands.
script sc_waves():
    turn = 0
    while not over:
        row = obj_hall_left
        if sq_turret[0].alive_count() > 0:
            row = obj_hall_right
        put(sq_thrall[turn], row)
        if turn == 2:
            put(sq_exploder[0], row)
        if turn == 5:
            put(sq_exploder[1], row)
        turn = (turn + 1) % 6
        sleep(wave_seconds)
        sleep_until(over or left() <= left_over, 0.5)

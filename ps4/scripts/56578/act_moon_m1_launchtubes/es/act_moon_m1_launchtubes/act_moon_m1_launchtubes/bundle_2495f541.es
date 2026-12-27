# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m1_launchtubes\act_moon_m1_launchtubes\bundle_2495f541.es
#
# The accelerator: in the bundle 0x2495f541 (no name found for it), active in slice 8 in the
# capture. The squads' tasks, the two dropships, the order and the delays are taken from the 56578
# reference notes of it, written here from tables. begin_accel() is the bundle loading: every
# squad is set to its objective (the pike squads to the patrol objectives), the invisible devices
# are created and the true-start and patrol threads start. begin_false_start() is the first press
# of the button: six seconds on the room's audio plays, seven more and the Fallen of the room come
# in (back and melee, on their tasks) and the west dropship flies in; once a player has left the
# drop volume (pt_drop_exit, reset first) the front Fallen come in and two seconds on the west
# ship drops sq_drop_initial, leaving five seconds later. The true start follows that drop's
# death: a second on the audio, five more and the east dropship flies in; eight seconds on it
# drops sq_drop_a and sq_drop_c (the wave is announced), five seconds on it leaves, fifteen on it
# returns and, once a player has left the accelerator (pt_accel_exit), drops sq_drop_c again (the
# reference does) and sq_drop_d. Once sq_drop_d has fallen the drop squads are retasked, nine
# seconds on and after sq_drop_c is dead (plus seven) the lookouts and the pike squads are placed
# on their tasks (the reference only sets the tasks; gameplay videos of the original show them out
# there as the defence ends). The dropships fly command scripts through the shared ship helper
# (arrive at an entry path with the doors open, depart by an exit path with them shut). The waits
# are the reference's own and have no cap; the one wait on a dropship being seen has a safety net
# of ours (see the phase). Not written: the music and the Ghost's lines (another bundle), the pike
# squad's task changes while it fights.

@activity_bundle(0x2495f541)
squad sq_interior_back
squad sq_interior_melee
squad sq_interior_front
squad sq_drop_initial
squad sq_drop_a
squad sq_drop_c
squad sq_drop_d
squad sq_north_dome
squad sq_north_ridge
squad sq_east_left
squad sq_east_right
squad sq_pike
squad sq_pike_a
squad sq_pike_b
squad sq_dropship_west
squad sq_dropship_east
squad_member sq_dropship_west__pilot
squad_member sq_dropship_east__pilot
control_point_set cps_dropship_west_enter
control_point_set cps_dropship_west_exit
control_point_set cps_dropship_east_1_enter
control_point_set cps_dropship_east_1_exit
control_point_set cps_dropship_east_2_enter
control_point_set cps_dropship_east_2_exit
objective obj_accelerator_ch1
objective obj_patrol
objective obj_patrol_exit
sequence seq_accel_audio_room_rear
sequence seq_accel_audio_room_front
sequence seq_accel_audio_false_start
sequence seq_accel_audio_true_start
sequence seq_wave_announce_drop1
sequence seq_wave_announce_drop2
object o_device_invis_a
object o_device_invis_b
trigger_volume tv_drop_exit
player_trigger pt_drop_exit bind(tv_drop_exit)
trigger_volume tv_accel_exit
player_trigger pt_accel_exit bind(tv_accel_exit)
trigger_volume tv_accel_obj
player_trigger pt_accel_obj bind(tv_accel_obj)
trigger_volume tv_accel_enter
player_trigger pt_accel_enter bind(tv_accel_enter)
c_command_script __cs
act_moon_m1_launchtubes_squadwait cw_0
act_moon_m1_launchtubes_squadwait cw_1
act_moon_m1_launchtubes_squadwait cw_2
act_moon_m1_launchtubes_squadwait cw_3
act_moon_m1_launchtubes_squadwait cw_4
act_moon_m1_launchtubes_squadwait cw_5
act_moon_m1_launchtubes_squadwait cw_6

def arm_squad(sq):
    pass

# The wait on a squad (ours, see act_moon_m1_launchtubes_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_interior_back:
        cw_0.mark()
    if sq == sq_interior_melee:
        cw_1.mark()
    if sq == sq_interior_front:
        cw_2.mark()
    if sq == sq_drop_initial:
        cw_3.mark()
    if sq == sq_drop_a:
        cw_4.mark()
    if sq == sq_drop_c:
        cw_5.mark()
    if sq == sq_drop_d:
        cw_6.mark()
    pass

def squad_gone(sq):
    if sq == sq_interior_back:
        return cw_0.gone(sq_interior_back, "sq_interior_back", false, "")
    if sq == sq_interior_melee:
        return cw_1.gone(sq_interior_melee, "sq_interior_melee", false, "")
    if sq == sq_interior_front:
        return cw_2.gone(sq_interior_front, "sq_interior_front", false, "")
    if sq == sq_drop_initial:
        return cw_3.gone(sq_drop_initial, "sq_drop_initial", false, "")
    if sq == sq_drop_a:
        return cw_4.gone(sq_drop_a, "sq_drop_a", false, "")
    if sq == sq_drop_c:
        return cw_5.gone(sq_drop_c, "sq_drop_c", false, "")
    if sq == sq_drop_d:
        return cw_6.gone(sq_drop_d, "sq_drop_d", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_interior_back, "sq_interior_back", false, "") or held
        held = cw_1.observe(sq_interior_melee, "sq_interior_melee", false, "") or held
        held = cw_2.observe(sq_interior_front, "sq_interior_front", false, "") or held
        held = cw_3.observe(sq_drop_initial, "sq_drop_initial", false, "") or held
        held = cw_4.observe(sq_drop_a, "sq_drop_a", false, "") or held
        held = cw_5.observe(sq_drop_c, "sq_drop_c", false, "") or held
        held = cw_6.observe(sq_drop_d, "sq_drop_d", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_moon_m1_launchtubes: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending():
            if idle_after([sq_interior_back, sq_interior_melee, sq_interior_front, sq_drop_initial, sq_drop_a, sq_drop_c, sq_drop_d], []) > 0:
                cw_0.give_up("sq_interior_back", sq_interior_back, false)
                cw_1.give_up("sq_interior_melee", sq_interior_melee, true)
                cw_2.give_up("sq_interior_front", sq_interior_front, false)
                cw_3.give_up("sq_drop_initial", sq_drop_initial, false)
                cw_4.give_up("sq_drop_a", sq_drop_a, false)
                cw_5.give_up("sq_drop_c", sq_drop_c, true)
                cw_6.give_up("sq_drop_d", sq_drop_d, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_interior_melee:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_drop_c:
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
    if sq == sq_interior_back:
        return cw_0.still_for()
    if sq == sq_interior_melee:
        return cw_1.still_for()
    if sq == sq_interior_front:
        return cw_2.still_for()
    if sq == sq_drop_initial:
        return cw_3.still_for()
    if sq == sq_drop_a:
        return cw_4.still_for()
    if sq == sq_drop_c:
        return cw_5.still_for()
    if sq == sq_drop_d:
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

def begin_accel():
    for sq in [sq_interior_back, sq_interior_melee, sq_interior_front, sq_drop_initial, sq_drop_a, sq_drop_c, sq_drop_d, sq_north_dome, sq_north_ridge, sq_east_left, sq_east_right]:
        sq.set_objective(obj_accelerator_ch1)
    sq_pike.set_objective(obj_patrol)
    sq_pike_a.set_objective(obj_patrol_exit)
    sq_pike_b.set_objective(obj_patrol_exit)
    o_device_invis_a.create()
    o_device_invis_b.create()
    true_start.wake()
    patrol_handover.wake()

def objective_volume_reached():
    return pt_accel_obj.is_triggered()

def accelerator_entered():
    return pt_accel_enter.is_triggered()

def west_ship_in():
    return sq_dropship_west.alive_count() > 0

def drop_d_seen():
    return sq_drop_d.alive_count() > 0

def defend_cleared():
    return squads_dead([sq_interior_back, sq_interior_melee, sq_interior_front, sq_drop_initial, sq_drop_a, sq_drop_c, sq_drop_d], [])

# The next Fallen come when a player crosses the volume. The objective is to defend the Ghost, so a
# player may stay with it: with every enemy so far dead they come after 15 seconds (#1826).
def walked_or_cleared(volume, squads):
    sleep_until(volume.is_triggered() or squads_dead(squads, []))
    sleep_until_timeout(volume.is_triggered(), 15)  # open value: ours

def begin_false_start():
    false_start.wake()

script false_start():
    sleep(6)
    seq_accel_audio_room_rear.start()
    seq_accel_audio_room_front.start()
    seq_accel_audio_false_start.start()
    sleep(7)
    field(sq_interior_back, "0x437C398D")
    field(sq_interior_melee, "0x89055BCC")
    ship_in(sq_dropship_west__pilot, cps_dropship_west_enter, "enter_45", 1, true)
    sleep(4)
    pt_drop_exit.reset()
    walked_or_cleared(pt_drop_exit, [sq_interior_back, sq_interior_melee])
    field(sq_interior_front, "0x437C398D")
    sleep(2)
    sq_drop_initial.set_task("0x81B1F773")
    drop_from(sq_dropship_west__pilot, sq_drop_initial)
    sleep(5)
    ship_out(sq_dropship_west__pilot, cps_dropship_west_exit, "0x63C56F3B", true)

script true_start():
    sleep_until(sq_drop_initial.alive_count() > 0)
    sleep_until(squads_dead([sq_drop_initial], []))
    sleep(1)
    seq_accel_audio_true_start.start()
    sleep(5)
    ship_in(sq_dropship_east__pilot, cps_dropship_east_1_enter, "enter_25", 2, true)
    sleep(8)
    sq_drop_a.set_task("0x6D32C3A5")
    sq_drop_c.set_task("0x6D32C3A5")
    drop_from(sq_dropship_east__pilot, sq_drop_a)
    drop_from(sq_dropship_east__pilot, sq_drop_c)
    seq_wave_announce_drop1.start()
    sleep(5)
    ship_out(sq_dropship_east__pilot, cps_dropship_east_1_exit, "exit_90", true)
    sleep(15)
    ship_in(sq_dropship_east__pilot, cps_dropship_east_2_enter, "enter_45_stop", 0, true)
    walked_or_cleared(pt_accel_exit, [sq_interior_back, sq_interior_melee, sq_interior_front, sq_drop_initial, sq_drop_a, sq_drop_c])
    sq_drop_d.set_task("0x6D32C3A5")
    drop_from(sq_dropship_east__pilot, sq_drop_c)
    drop_from(sq_dropship_east__pilot, sq_drop_d)
    seq_wave_announce_drop2.start()
    sleep(5)
    ship_out(sq_dropship_east__pilot, cps_dropship_east_2_exit, "0x63C56F3B", true)

# Once the dropped troops are dead the patrols (the pike squads and the lookouts) take the accelerator.
script patrol_handover():
    sleep_until(sq_drop_d.alive_count() > 0)
    sleep_until(squads_dead([sq_drop_d], []))
    for sq in [sq_drop_a, sq_drop_c, sq_drop_d]:
        sq.set_task("0xA66A1E64")
    sleep(9)
    sleep_until(squads_dead([sq_drop_c], []))
    sleep(7)
    sq_north_dome.set_task("0xAA129FDF")
    sq_north_dome.place()
    sq_north_ridge.set_task("0xF27BDC30")
    sq_north_ridge.place()
    sq_east_left.set_task("0x095E0E9E")
    sq_east_left.place()
    sq_east_right.set_task("0x095E0E9E")
    sq_east_right.place()
    sq_pike.set_task("0x407B9797")
    sq_pike.place()
    sq_pike_b.set_task("0xCFC8F72A")
    sq_pike_b.place()
    sq_pike_a.set_task("0xCFC8F72A")
    sq_pike_a.place()
    sleep(2)
    sq_pike_a.set_task("0x02BB4AA3")

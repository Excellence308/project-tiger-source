# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m05_warbase\act_mars_m05_warbase\enc_gatehouse_m05.es
#
# The gatehouse: the bundle enc_gatehouse_m05 (slice set 72). Written: the three waves and the
# mini-boss with its backup, the squads one run of the live capture shows activate on the entry to
# 72, in that order, and the bubble trigger (declared and not waited on). The exit squads, the
# doors, the dynamics, the wave announcement sequences and nav points are not written. Each group
# is placed once the one before is dead (ours). Written besides (the 56578 reference notes' values
# and order): the side doors (mc_door_left and mc_door_right) and the invisible ambush device
# start at device position 0; the side doors and the device go to 1 and two more doors (mc_door_a,
# mc_door_b) are created as the first wave is placed; the side doors go back to 0 as the second is
# placed; the ambush door goes to 1 0.7 s after the door button is used (the reference does it as
# the mini-boss is placed after the button) and the two extra doors are deleted. The mini-boss's
# eye cage (o_minoeye_cage) and the warbase's cable and eye key are only opened; the laser and the
# key animation are not written.

@activity_bundle("enc_gatehouse_m05")
bool waves_done = false
bool ambush_door_done = false
bool placed_sq_wave_1_a = false
bool placed_sq_wave_1_b = false
bool placed_sq_wave_2_a = false
bool placed_sq_wave_2_b = false
bool placed_sq_wave_3_a = false
bool placed_sq_wave_3_b = false
bool placed_sq_miniboss = false
bool placed_sq_miniboss_backup = false
object o_device_invis_ambush
object ambush_door
object mc_door_left
object mc_door_right
object mc_door_a
object mc_door_b
trigger_volume tv_bubble
player_trigger pt_bubble bind(tv_bubble)
objective obj_gatehouse_m05
squad sq_wave_1_a
squad sq_wave_1_b
squad sq_wave_2_a
squad sq_wave_2_b
squad sq_wave_3_a
squad sq_wave_3_b
squad sq_miniboss
squad sq_miniboss_backup
act_mars_m05_warbase_squadwait cw_0
act_mars_m05_warbase_squadwait cw_1
act_mars_m05_warbase_squadwait cw_2
act_mars_m05_warbase_squadwait cw_3
act_mars_m05_warbase_squadwait cw_4
act_mars_m05_warbase_squadwait cw_5

# The wait on a squad (ours, see act_mars_m05_warbase_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
static_array<object, 20> dynamics
def carry_mark(sq):
    if sq == sq_wave_1_a:
        cw_0.mark()
    if sq == sq_wave_1_b:
        cw_1.mark()
    if sq == sq_wave_2_a:
        cw_2.mark()
    if sq == sq_wave_2_b:
        cw_3.mark()
    if sq == sq_wave_3_a:
        cw_4.mark()
    if sq == sq_wave_3_b:
        cw_5.mark()
    pass

def squad_gone(sq):
    if sq == sq_wave_1_a:
        return cw_0.gone(sq_wave_1_a, "sq_wave_1_a", false, "")
    if sq == sq_wave_1_b:
        return cw_1.gone(sq_wave_1_b, "sq_wave_1_b", false, "")
    if sq == sq_wave_2_a:
        return cw_2.gone(sq_wave_2_a, "sq_wave_2_a", false, "")
    if sq == sq_wave_2_b:
        return cw_3.gone(sq_wave_2_b, "sq_wave_2_b", false, "")
    if sq == sq_wave_3_a:
        return cw_4.gone(sq_wave_3_a, "sq_wave_3_a", false, "")
    if sq == sq_wave_3_b:
        return cw_5.gone(sq_wave_3_b, "sq_wave_3_b", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_wave_1_a, "sq_wave_1_a", false, "") or held
        held = cw_1.observe(sq_wave_1_b, "sq_wave_1_b", false, "") or held
        held = cw_2.observe(sq_wave_2_a, "sq_wave_2_a", false, "") or held
        held = cw_3.observe(sq_wave_2_b, "sq_wave_2_b", false, "") or held
        held = cw_4.observe(sq_wave_3_a, "sq_wave_3_a", false, "") or held
        held = cw_5.observe(sq_wave_3_b, "sq_wave_3_b", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m05_warbase: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending():
            if idle_after([sq_wave_1_a, sq_wave_1_b, sq_wave_2_a, sq_wave_2_b, sq_wave_3_a, sq_wave_3_b], []) > 0:
                cw_0.give_up("sq_wave_1_a", sq_wave_1_a, false)
                cw_1.give_up("sq_wave_1_b", sq_wave_1_b, false)
                cw_2.give_up("sq_wave_2_a", sq_wave_2_a, false)
                cw_3.give_up("sq_wave_2_b", sq_wave_2_b, false)
                cw_4.give_up("sq_wave_3_a", sq_wave_3_a, false)
                cw_5.give_up("sq_wave_3_b", sq_wave_3_b, false)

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
    if sq == sq_wave_1_a:
        return cw_0.still_for()
    if sq == sq_wave_1_b:
        return cw_1.still_for()
    if sq == sq_wave_2_a:
        return cw_2.still_for()
    if sq == sq_wave_2_b:
        return cw_3.still_for()
    if sq == sq_wave_3_a:
        return cw_4.still_for()
    if sq == sq_wave_3_b:
        return cw_5.still_for()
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
        carry_mark(sq)
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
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

# A squad down by n of its size (ours: counted only once the client reported it alive).
def thinned(sq, size, n):
    return sq.was_reported_alive() and sq.alive_count() <= size - n

# every squad of the bundle is pointed at its objective as the doors are made
def place_doors():
    for sq in [sq_wave_1_a, sq_wave_1_b, sq_wave_2_a, sq_wave_2_b, sq_wave_3_a, sq_wave_3_b, sq_miniboss, sq_miniboss_backup]:
        sq.set_objective(obj_gatehouse_m05)
    mc_door_left.create()
    mc_door_left.set_device_position(0)
    mc_door_right.create()
    mc_door_right.set_device_position(0)
    ambush_door.create()
    ambush_door.set_device_position(0)
    o_device_invis_ambush.create()
    o_device_invis_ambush.set_device_position(0)

def begin_waves():
    lane_waves.wake()

# Three waves as a lane of beats (see beats.mjs): each is placed once the one before is down, with the side doors and the gaps between them (the 56578
# reference notes' tasks, values and order). The first squad of the first two waves is told to press on once it is down to one member.
script lane_waves():
    sq_wave_1_a.set_task("0xD15FEA85")
    carry_mark(sq_wave_1_a)
    sq_wave_1_a.place()
    placed_sq_wave_1_a = true
    sq_wave_1_b.set_task("0xD15FEA85")
    carry_mark(sq_wave_1_b)
    sq_wave_1_b.place()
    placed_sq_wave_1_b = true
    mc_door_left.set_device_position(1)
    mc_door_right.set_device_position(1)
    mc_door_a.create()
    mc_door_b.create()
    o_device_invis_ambush.set_device_position(1)
    sleep(2)
    sleep_until(placed_sq_wave_1_a)
    sleep_until(thinned(sq_wave_1_a, 2, 1))
    sq_wave_1_a.set_task("0xFD3EEAFD")
    sleep_until(placed_sq_wave_1_a and squads_dead([sq_wave_1_a], []) and placed_sq_wave_1_b and squads_dead([sq_wave_1_b], []))
    sleep(5)
    sq_wave_2_a.set_task("0xFD3EEAFE")
    carry_mark(sq_wave_2_a)
    sq_wave_2_a.place()
    placed_sq_wave_2_a = true
    sq_wave_2_b.set_task("0xFD3EEAFE")
    carry_mark(sq_wave_2_b)
    sq_wave_2_b.place()
    placed_sq_wave_2_b = true
    mc_door_left.set_device_position(0)
    mc_door_right.set_device_position(0)
    sleep(2)
    sleep_until(placed_sq_wave_2_a)
    sleep_until(thinned(sq_wave_2_a, 2, 1))
    sq_wave_2_a.set_task("0x73A5C503")
    sleep_until(placed_sq_wave_2_a and squads_dead([sq_wave_2_a], []) and placed_sq_wave_2_b and squads_dead([sq_wave_2_b], []))
    sleep(4)
    sq_wave_3_a.set_task("0x73A5C500")
    carry_mark(sq_wave_3_a)
    sq_wave_3_a.place()
    placed_sq_wave_3_a = true
    sq_wave_3_b.set_task("0x73A5C500")
    carry_mark(sq_wave_3_b)
    sq_wave_3_b.place()
    placed_sq_wave_3_b = true
    sleep(18)
    sq_wave_3_a.set_task("0xB9BB1408")
    sq_wave_3_b.set_task("0xB9BB1408")
    sleep_until(placed_sq_wave_3_a and squads_dead([sq_wave_3_a], []) and placed_sq_wave_3_b and squads_dead([sq_wave_3_b], []))
    sleep(4)
    waves_done = true

# The door button opens the way: the mini-boss and its backup come 0.7 s later and the ambush door goes to 1, with the two doors the first wave made removed.
def begin_ambush_door():
    lane_ambush.wake()

script lane_ambush():
    sleep(0.7)
    sq_miniboss.set_task("0xFD3EEAFF")
    sq_miniboss.place()
    placed_sq_miniboss = true
    sq_miniboss_backup.set_task("0xFD3EEAFF")
    sq_miniboss_backup.place()
    placed_sq_miniboss_backup = true
    ambush_door.set_device_position(1)
    mc_door_a.delete_object()
    mc_door_b.delete_object()
    ambush_door_done = true

def ambush_door_opened():
    return ambush_door_done

def waves_cleared():
    return waves_done

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    dynamics[0].create()
    dynamics[10].create()
    dynamics[11].create()
    dynamics[12].create()
    dynamics[13].create()
    dynamics[14].create()
    dynamics[15].create()
    dynamics[16].create()
    dynamics[17].create()
    dynamics[18].create()
    dynamics[19].create()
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

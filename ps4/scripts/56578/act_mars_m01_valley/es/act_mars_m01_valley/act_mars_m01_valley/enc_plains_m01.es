# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m01_valley\act_mars_m01_valley\enc_plains_m01.es
#
# The plains: the bundle enc_plains_m01 (slice set 144). Written: the squads one run of the live
# capture shows activate, in that order (the base dropship; the base's legionaries and phalanx;
# the backup legionaries; the sand dropship, the anchor centurion and the sand legionaries), the
# three triggers (pt_plains, pt_base_mid, pt_door, each behind a volume; pt_plains is read as
# watching tv_base, ours: it has no volume of its own name) and the vent and control placements.
# sq_anchor_phalanx never changed in that run and is not placed. The pilots, firing areas, squad
# groups, objects, sequences and nav points are not written. Which trigger starts which group is
# read from the names (ours). Written besides (the 56578 reference notes' values, order and
# timing): the garage door and lights (created shut once the party has reached the dunes, so
# before the control appears; device position 1 once the control has been used and its cage has
# been raised), the garage control (created 6 s after begin_garage_control, which runs after
# pt_control_near; position 1 14 s later) and the cage (created with it, position 1 3 s after).

@activity_bundle("enc_plains_m01")
bool plains_done = false
bool garage_done = false
bool placed_sq_dropship_base = false
bool placed_sq_base_legionary_a = false
bool placed_sq_base_legionary_b = false
bool placed_sq_base_legionary_c = false
bool placed_sq_base_phalanx = false
bool placed_sq_backup_legionary_a = false
bool placed_sq_backup_legionary_b = false
bool placed_sq_dropship_sand = false
bool placed_sq_anchor_centurion = false
bool placed_sq_sand_legionary_a = false
bool placed_sq_sand_legionary_b = false
bool placed_sq_sand_legionary_c = false
object o_door
object o_lights
object o_garage_holo_control
object o_sparrow_terminal_cage
trigger_volume tv_base
player_trigger pt_plains bind(tv_base)
trigger_volume tv_base_mid
player_trigger pt_base_mid bind(tv_base_mid)
trigger_volume tv_door
player_trigger pt_door bind(tv_door)
objective obj_plains_m01
squad sq_base_legionary_a
squad sq_base_legionary_b
squad sq_base_legionary_c
squad sq_base_phalanx
squad sq_backup_legionary_a
squad sq_backup_legionary_b
squad sq_dropship_sand
squad sq_anchor_centurion
squad sq_sand_legionary_a
squad sq_sand_legionary_b
squad sq_sand_legionary_c
squad sq_dropship_base
act_mars_m01_valley_interact sp_placement_vent
act_mars_m01_valley_interact sp_placement_control
act_mars_m01_valley_squadwait cw_0
act_mars_m01_valley_squadwait cw_1
act_mars_m01_valley_squadwait cw_2
act_mars_m01_valley_squadwait cw_3
act_mars_m01_valley_squadwait cw_4
act_mars_m01_valley_squadwait cw_5
act_mars_m01_valley_squadwait cw_6
act_mars_m01_valley_squadwait cw_7
act_mars_m01_valley_squadwait cw_8
act_mars_m01_valley_squadwait cw_9
act_mars_m01_valley_squadwait cw_10
act_mars_m01_valley_squadwait cw_11
encounter_handle bundle_11b7a83e  # recorded sequences

# The wait on a squad (ours, see act_mars_m01_valley_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_base_legionary_a:
        cw_0.mark()
    if sq == sq_base_legionary_b:
        cw_1.mark()
    if sq == sq_base_legionary_c:
        cw_2.mark()
    if sq == sq_base_phalanx:
        cw_3.mark()
    if sq == sq_backup_legionary_a:
        cw_4.mark()
    if sq == sq_backup_legionary_b:
        cw_5.mark()
    if sq == sq_dropship_sand:
        cw_6.mark()
    if sq == sq_anchor_centurion:
        cw_7.mark()
    if sq == sq_sand_legionary_a:
        cw_8.mark()
    if sq == sq_sand_legionary_b:
        cw_9.mark()
    if sq == sq_sand_legionary_c:
        cw_10.mark()
    if sq == sq_dropship_base:
        cw_11.mark()
    pass

def squad_gone(sq):
    if sq == sq_base_legionary_a:
        return cw_0.gone(sq_base_legionary_a, "sq_base_legionary_a", false, "")
    if sq == sq_base_legionary_b:
        return cw_1.gone(sq_base_legionary_b, "sq_base_legionary_b", false, "")
    if sq == sq_base_legionary_c:
        return cw_2.gone(sq_base_legionary_c, "sq_base_legionary_c", false, "")
    if sq == sq_base_phalanx:
        return cw_3.gone(sq_base_phalanx, "sq_base_phalanx", false, "")
    if sq == sq_backup_legionary_a:
        return cw_4.gone(sq_backup_legionary_a, "sq_backup_legionary_a", false, "")
    if sq == sq_backup_legionary_b:
        return cw_5.gone(sq_backup_legionary_b, "sq_backup_legionary_b", false, "")
    if sq == sq_dropship_sand:
        return cw_6.skip("sq_dropship_sand")
    if sq == sq_anchor_centurion:
        return cw_7.gone(sq_anchor_centurion, "sq_anchor_centurion", false, "")
    if sq == sq_sand_legionary_a:
        return cw_8.gone(sq_sand_legionary_a, "sq_sand_legionary_a", false, "")
    if sq == sq_sand_legionary_b:
        return cw_9.gone(sq_sand_legionary_b, "sq_sand_legionary_b", false, "")
    if sq == sq_sand_legionary_c:
        return cw_10.gone(sq_sand_legionary_c, "sq_sand_legionary_c", false, "")
    if sq == sq_dropship_base:
        return cw_11.skip("sq_dropship_base")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_base_legionary_a, "sq_base_legionary_a", false, "") or held
        held = cw_1.observe(sq_base_legionary_b, "sq_base_legionary_b", false, "") or held
        held = cw_2.observe(sq_base_legionary_c, "sq_base_legionary_c", false, "") or held
        held = cw_3.observe(sq_base_phalanx, "sq_base_phalanx", false, "") or held
        held = cw_4.observe(sq_backup_legionary_a, "sq_backup_legionary_a", false, "") or held
        held = cw_5.observe(sq_backup_legionary_b, "sq_backup_legionary_b", false, "") or held
        held = cw_7.observe(sq_anchor_centurion, "sq_anchor_centurion", false, "") or held
        held = cw_8.observe(sq_sand_legionary_a, "sq_sand_legionary_a", false, "") or held
        held = cw_9.observe(sq_sand_legionary_b, "sq_sand_legionary_b", false, "") or held
        held = cw_10.observe(sq_sand_legionary_c, "sq_sand_legionary_c", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m01_valley: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending():
            if idle_after([sq_base_legionary_a, sq_base_legionary_b, sq_base_legionary_c, sq_base_phalanx, sq_backup_legionary_a, sq_backup_legionary_b, sq_anchor_centurion, sq_sand_legionary_a, sq_sand_legionary_b, sq_sand_legionary_c], []) > 0:
                cw_0.give_up("sq_base_legionary_a", sq_base_legionary_a, true)
                cw_1.give_up("sq_base_legionary_b", sq_base_legionary_b, true)
                cw_2.give_up("sq_base_legionary_c", sq_base_legionary_c, true)
                cw_3.give_up("sq_base_phalanx", sq_base_phalanx, true)
                cw_4.give_up("sq_backup_legionary_a", sq_backup_legionary_a, true)
                cw_5.give_up("sq_backup_legionary_b", sq_backup_legionary_b, true)
                cw_7.give_up("sq_anchor_centurion", sq_anchor_centurion, true)
                cw_8.give_up("sq_sand_legionary_a", sq_sand_legionary_a, true)
                cw_9.give_up("sq_sand_legionary_b", sq_sand_legionary_b, true)
                cw_10.give_up("sq_sand_legionary_c", sq_sand_legionary_c, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_base_legionary_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_base_legionary_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_base_legionary_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_base_phalanx:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_backup_legionary_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_backup_legionary_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_anchor_centurion:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_sand_legionary_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_sand_legionary_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_sand_legionary_c:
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
    if sq == sq_base_legionary_a:
        return cw_0.still_for()
    if sq == sq_base_legionary_b:
        return cw_1.still_for()
    if sq == sq_base_legionary_c:
        return cw_2.still_for()
    if sq == sq_base_phalanx:
        return cw_3.still_for()
    if sq == sq_backup_legionary_a:
        return cw_4.still_for()
    if sq == sq_backup_legionary_b:
        return cw_5.still_for()
    if sq == sq_anchor_centurion:
        return cw_7.still_for()
    if sq == sq_sand_legionary_a:
        return cw_8.still_for()
    if sq == sq_sand_legionary_b:
        return cw_9.still_for()
    if sq == sq_sand_legionary_c:
        return cw_10.still_for()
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

def begin_plains():
    for sq in [sq_base_legionary_a, sq_base_legionary_b, sq_base_legionary_c, sq_base_phalanx, sq_backup_legionary_a, sq_backup_legionary_b, sq_dropship_sand, sq_anchor_centurion, sq_sand_legionary_a, sq_sand_legionary_b, sq_sand_legionary_c]:
        sq.set_objective(obj_plains_m01)

def begin_base():
    lane_waves.wake()

# The base waves as a lane of beats (see beats.mjs): tasks, gaps and the trigger are the 56578 reference notes' values; the squads stand on the ground
# (ours: the dropships' flight is not written).
script lane_waves():
    carry_mark(sq_dropship_base)
    sq_dropship_base.place()
    placed_sq_dropship_base = true
    sleep(5)
    sq_base_legionary_a.set_task("base_phalanx_fight")
    carry_mark(sq_base_legionary_a)
    sq_base_legionary_a.place()
    placed_sq_base_legionary_a = true
    sq_base_legionary_b.set_task("base_phalanx_fight")
    carry_mark(sq_base_legionary_b)
    sq_base_legionary_b.place()
    placed_sq_base_legionary_b = true
    sq_base_legionary_c.set_task("base_phalanx_fight")
    carry_mark(sq_base_legionary_c)
    sq_base_legionary_c.place()
    placed_sq_base_legionary_c = true
    sleep(3)
    sq_base_phalanx.set_task("base_phalanx")
    carry_mark(sq_base_phalanx)
    sq_base_phalanx.place()
    placed_sq_base_phalanx = true
    sleep(3)
    sq_backup_legionary_a.set_task("backup")
    carry_mark(sq_backup_legionary_a)
    sq_backup_legionary_a.place()
    placed_sq_backup_legionary_a = true
    sq_backup_legionary_b.set_task("backup")
    carry_mark(sq_backup_legionary_b)
    sq_backup_legionary_b.place()
    placed_sq_backup_legionary_b = true
    pt_base_mid.reset()
    sleep_until(pt_base_mid.is_triggered())
    carry_mark(sq_dropship_sand)
    sq_dropship_sand.place()
    placed_sq_dropship_sand = true
    sleep(7)
    sq_anchor_centurion.set_task("anchor")
    carry_mark(sq_anchor_centurion)
    sq_anchor_centurion.place()
    placed_sq_anchor_centurion = true
    sleep(3)
    sq_sand_legionary_a.set_task("backup_advance")
    carry_mark(sq_sand_legionary_a)
    sq_sand_legionary_a.place()
    placed_sq_sand_legionary_a = true
    sq_sand_legionary_b.set_task("backup_advance")
    carry_mark(sq_sand_legionary_b)
    sq_sand_legionary_b.place()
    placed_sq_sand_legionary_b = true
    sq_sand_legionary_c.set_task("backup_advance")
    carry_mark(sq_sand_legionary_c)
    sq_sand_legionary_c.place()
    placed_sq_sand_legionary_c = true
    lane_charge.wake()
    sleep_until(placed_sq_base_legionary_a and squads_dead([sq_base_legionary_a], []) and placed_sq_base_legionary_b and squads_dead([sq_base_legionary_b], []) and placed_sq_base_legionary_c and squads_dead([sq_base_legionary_c], []) and placed_sq_base_phalanx and squads_dead([sq_base_phalanx], []) and placed_sq_backup_legionary_a and squads_dead([sq_backup_legionary_a], []) and placed_sq_backup_legionary_b and squads_dead([sq_backup_legionary_b], []) and placed_sq_dropship_sand and squads_dead([sq_dropship_sand], []) and placed_sq_anchor_centurion and squads_dead([sq_anchor_centurion], []) and placed_sq_sand_legionary_a and squads_dead([sq_sand_legionary_a], []) and placed_sq_sand_legionary_b and squads_dead([sq_sand_legionary_b], []) and placed_sq_sand_legionary_c and squads_dead([sq_sand_legionary_c], []) and placed_sq_dropship_base and squads_dead([sq_dropship_base], []))
    plains_done = true

script lane_charge():
    sleep_until(placed_sq_anchor_centurion and squads_dead([sq_anchor_centurion], []))
    sq_sand_legionary_a.set_task("0x034BA9A5")
    sq_sand_legionary_b.set_task("0x034BA9A5")
    sq_sand_legionary_c.set_task("0x034BA9A5")

def plains_cleared():
    return plains_done

# the garage's door and lights stand shut before the control appears (the 56578 reference notes create them at startup; ours: once the party has reached
# the dunes, because the plains bundle is served in slice 144 only)
def place_garage():
    o_door.create()
    o_lights.create()

def begin_garage_control():
    lane_garage.wake()

# the garage control and its cage, then the door and the lights. The values, the order and the 6, 14 and 3 s are the 56578 reference notes'; the
# reference then waits for the cage to be destroyed before it opens the door, which nothing here does, so the door opens once the control placement has
# been used (ours: the party cannot go on without it)
script lane_garage():
    sleep(6)
    o_garage_holo_control.create()
    sleep(14)
    o_sparrow_terminal_cage.create()
    o_garage_holo_control.set_device_position(1)
    sleep(3)
    o_sparrow_terminal_cage.set_device_position(1)
    sleep_until(sp_placement_control.used())
    sp_placement_control.disarm()
    sp_placement_control.scan(0.1, 4)
    o_door.set_device_position(1)
    o_lights.set_device_position(1)
    garage_done = true

def garage_opened():
    return garage_done

# the live capture orders the door to 1 twice: with the control, and again as the way to the checkpoint opens
def order_garage_door():
    o_door.set_device_position(1)

def arm_vent():
    sp_placement_vent.arm()

def vent_used():
    return sp_placement_vent.used()

def vent_disarm():
    sp_placement_vent.disarm()
    sp_placement_vent.scan(0.1, 3)

def arm_control():
    sp_placement_control.arm()

def control_used():
    return sp_placement_control.used()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_base_legionary_c.was_reported_alive())
    sleep_until(sq_base_legionary_c.alive_count() == 0)
    bundle_11b7a83e.seq_dialog_plains_base_arrive.cue_start()
# end of recorded sequences

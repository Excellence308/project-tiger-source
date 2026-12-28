# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m01_valley\act_mars_m01_valley\enc_checkpoint_m01.es
#
# The Cabal checkpoint: the bundle enc_checkpoint_m01 (slice set 24). Written: the road, overlook
# and bunker squads in the order one run of the live capture shows them activate, behind pt_road,
# pt_front and pt_bunker (read from the names, ours); the boss part (the dropship, three
# phalanxes, three psions, the boss and two legionaries, in that order); and the console
# placement. Not written: the boss's member, the ghost cage, the dynamic objects, the squad
# groups, the firing areas, the sequence, the nav point and the location.

@activity_bundle("enc_checkpoint_m01")
bool boss_done = false
bool placed_sq_road_front_legionary = false
bool placed_sq_road_front_phalanx = false
bool placed_sq_road_overlook_legionary = false
bool placed_sq_road_overlook_phalanx = false
bool placed_sq_bunker_legionary_a = false
bool placed_sq_bunker_legionary_b = false
bool placed_sq_bunker_legionary_c = false
bool placed_sq_bunker_legionary_d = false
bool placed_sq_bunker_phalanx = false
bool placed_sq_dropship_boss = false
bool placed_sq_boss_phalanx_a = false
bool placed_sq_boss_phalanx_b = false
bool placed_sq_boss_phalanx_c = false
bool placed_sq_boss_psion_a = false
bool placed_sq_boss_psion_b = false
bool placed_sq_boss_psion_c = false
bool placed_sq_boss = false
object o_checkpoint_ghost_cage
trigger_volume tv_road
player_trigger pt_road bind(tv_road)
trigger_volume tv_front
player_trigger pt_front bind(tv_front)
trigger_volume tv_bunker
player_trigger pt_bunker bind(tv_bunker)
objective obj_checkpoint_m01
squad sq_road_front_legionary
squad sq_road_front_phalanx
squad sq_road_overlook_legionary
squad sq_road_overlook_phalanx
squad sq_bunker_legionary_a
squad sq_bunker_legionary_b
squad sq_bunker_legionary_c
squad sq_bunker_legionary_d
squad sq_bunker_phalanx
squad sq_boss_phalanx_a
squad sq_boss_phalanx_b
squad sq_boss_phalanx_c
squad sq_boss_psion_a
squad sq_boss_psion_b
squad sq_boss_psion_c
squad sq_boss
squad sq_boss_legionary_a
squad sq_boss_legionary_b
squad sq_dropship_boss
act_mars_m01_valley_interact sp_placement_console
act_mars_m01_valley_squadwait cw_0
act_mars_m01_valley_squadwait cw_1
act_mars_m01_valley_squadwait cw_2
act_mars_m01_valley_squadwait cw_3

# The wait on a squad (ours, see act_mars_m01_valley_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
static_array<object, 10> can_objects_dynamic
encounter_handle bundle_11b7a83e  # recorded sequences
def carry_mark(sq):
    if sq == sq_boss_phalanx_a:
        cw_0.mark()
    if sq == sq_boss_phalanx_b:
        cw_1.mark()
    if sq == sq_boss_phalanx_c:
        cw_2.mark()
    if sq == sq_boss:
        cw_3.mark()
    pass

def squad_gone(sq):
    if sq == sq_boss_phalanx_a:
        return cw_0.gone(sq_boss_phalanx_a, "sq_boss_phalanx_a", false, "")
    if sq == sq_boss_phalanx_b:
        return cw_1.gone(sq_boss_phalanx_b, "sq_boss_phalanx_b", false, "")
    if sq == sq_boss_phalanx_c:
        return cw_2.gone(sq_boss_phalanx_c, "sq_boss_phalanx_c", false, "")
    if sq == sq_boss:
        return cw_3.gone(sq_boss, "sq_boss", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_boss_phalanx_a, "sq_boss_phalanx_a", false, "") or held
        held = cw_1.observe(sq_boss_phalanx_b, "sq_boss_phalanx_b", false, "") or held
        held = cw_2.observe(sq_boss_phalanx_c, "sq_boss_phalanx_c", false, "") or held
        held = cw_3.observe(sq_boss, "sq_boss", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m01_valley: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending():
            if idle_after([sq_boss_phalanx_a, sq_boss_phalanx_b, sq_boss_phalanx_c, sq_boss], []) > 0:
                cw_0.give_up("sq_boss_phalanx_a", sq_boss_phalanx_a, true)
                cw_1.give_up("sq_boss_phalanx_b", sq_boss_phalanx_b, true)
                cw_2.give_up("sq_boss_phalanx_c", sq_boss_phalanx_c, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_boss_phalanx_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_phalanx_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_phalanx_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss:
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
    if sq == sq_boss_phalanx_a:
        return cw_0.still_for()
    if sq == sq_boss_phalanx_b:
        return cw_1.still_for()
    if sq == sq_boss_phalanx_c:
        return cw_2.still_for()
    if sq == sq_boss:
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

def begin_road():
    for sq in [sq_road_front_legionary, sq_road_front_phalanx, sq_road_overlook_legionary, sq_road_overlook_phalanx, sq_bunker_legionary_a, sq_bunker_legionary_b, sq_bunker_legionary_c, sq_bunker_legionary_d, sq_bunker_phalanx, sq_boss_phalanx_a, sq_boss_phalanx_b, sq_boss_phalanx_c, sq_boss_psion_a, sq_boss_psion_b, sq_boss_psion_c, sq_boss, sq_boss_legionary_a, sq_boss_legionary_b]:
        sq.set_objective(obj_checkpoint_m01)
    lane_road.wake()

# The checkpoint's groups as a lane of beats (see beats.mjs; the 56578 reference notes' tasks, triggers and gaps).
script lane_road():
    pt_road.reset()
    sleep_until(pt_road.is_triggered())
    sq_road_front_legionary.set_task("road_phalanx_retreat")
    sq_road_front_legionary.place()
    placed_sq_road_front_legionary = true
    sq_road_front_phalanx.set_task("road_phalanx")
    sq_road_front_phalanx.place()
    placed_sq_road_front_phalanx = true
    sq_road_overlook_legionary.set_task("road_legionaries")
    sq_road_overlook_legionary.place()
    placed_sq_road_overlook_legionary = true
    sq_road_overlook_phalanx.set_task("road_front_phalanx")
    sq_road_overlook_phalanx.place()
    placed_sq_road_overlook_phalanx = true
    sq_bunker_legionary_a.set_task("road_main")
    sq_bunker_legionary_a.place()
    placed_sq_bunker_legionary_a = true
    sq_bunker_legionary_b.set_task("road_overlook_legionary")
    sq_bunker_legionary_b.place()
    placed_sq_bunker_legionary_b = true
    pt_front.reset()
    sleep_until(pt_front.is_triggered())
    sq_road_overlook_phalanx.set_task("road_overlook_phalanx")
    pt_bunker.reset()
    sleep_until(pt_bunker.is_triggered())
    sq_bunker_legionary_c.set_task("road_main")
    sq_bunker_legionary_c.place()
    placed_sq_bunker_legionary_c = true
    sq_bunker_legionary_d.set_task("road_main")
    sq_bunker_legionary_d.place()
    placed_sq_bunker_legionary_d = true
    sleep(2)
    sq_bunker_phalanx.set_task("road_main")
    sq_bunker_phalanx.place()
    placed_sq_bunker_phalanx = true

def arm_console():
    sp_placement_console.arm()

def console_used():
    return sp_placement_console.used()

def console_disarm():
    sp_placement_console.disarm()
    sp_placement_console.scan(0.45, 4.5)

def begin_boss():
    lane_cage.wake()
    lane_boss.wake()

# the Ghost's cage comes 11 s after the console is used and is shut 4 s later (the 56578 reference notes' gaps; ours: timed from the console, since
# nothing here destroys the cage)
script lane_cage():
    sleep(11)
    o_checkpoint_ghost_cage.create()
    sleep(4)
    o_checkpoint_ghost_cage.set_device_position(1)

# the boss's dropship, its escort, the psions and the boss (the 56578 reference notes' gaps; the squads stand on the ground, ours)
script lane_boss():
    sleep(14)
    sq_dropship_boss.place()
    placed_sq_dropship_boss = true
    sleep(13)
    sq_boss_phalanx_a.set_task("boss_legionaries")
    carry_mark(sq_boss_phalanx_a)
    sq_boss_phalanx_a.place()
    placed_sq_boss_phalanx_a = true
    sq_boss_phalanx_b.set_task("boss_legionaries")
    carry_mark(sq_boss_phalanx_b)
    sq_boss_phalanx_b.place()
    placed_sq_boss_phalanx_b = true
    sq_boss_phalanx_c.set_task("boss_legionaries")
    carry_mark(sq_boss_phalanx_c)
    sq_boss_phalanx_c.place()
    placed_sq_boss_phalanx_c = true
    sleep_until(placed_sq_boss_phalanx_a and squads_dead([sq_boss_phalanx_a], []) and placed_sq_boss_phalanx_b and squads_dead([sq_boss_phalanx_b], []) and placed_sq_boss_phalanx_c and squads_dead([sq_boss_phalanx_c], []))
    sleep(2)
    sq_boss_psion_a.set_task("bunker_main")
    sq_boss_psion_a.place()
    placed_sq_boss_psion_a = true
    sq_boss_psion_b.set_task("bunker_main")
    sq_boss_psion_b.place()
    placed_sq_boss_psion_b = true
    sq_boss_psion_c.set_task("bunker_main")
    sq_boss_psion_c.place()
    placed_sq_boss_psion_c = true
    sleep_until(psions_thinned())
    sleep(3)
    sq_boss.set_task("0x05F280F0")
    carry_mark(sq_boss)
    sq_boss.place()
    placed_sq_boss = true
    sleep_until(placed_sq_boss and squads_dead([sq_boss], []))
    boss_done = true

# the psions are down to two once the client reported one of them and the count shows a loss
def psions_thinned():
    seen = sq_boss_psion_a.was_reported_alive() or sq_boss_psion_b.was_reported_alive() or sq_boss_psion_c.was_reported_alive()
    return seen and sq_boss_psion_a.alive_count() + sq_boss_psion_b.alive_count() + sq_boss_psion_c.alive_count() <= 2

def boss_cleared():
    return boss_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_road_front_legionary.area_passed()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    can_objects_dynamic[0].create()
    can_objects_dynamic[1].create()
    can_objects_dynamic[2].create()
    can_objects_dynamic[3].create()
    can_objects_dynamic[4].create()
    can_objects_dynamic[5].create()
    can_objects_dynamic[6].create()
    can_objects_dynamic[7].create()
    can_objects_dynamic[8].create()
    can_objects_dynamic[9].create()

@startup()
script sc_area():
    make_area()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sp_placement_console.used())
    sleep(1.9)
    bundle_11b7a83e.seq_dialog_checkpoint_console_complete.cue_start()
# end of recorded sequences

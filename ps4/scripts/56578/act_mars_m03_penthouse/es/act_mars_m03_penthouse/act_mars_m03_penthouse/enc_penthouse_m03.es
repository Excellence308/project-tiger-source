# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m03_penthouse\act_mars_m03_penthouse\enc_penthouse_m03.es
#
# The penthouse: the encounter of phase_m03_penthouse and phase_m03_penthouse_darkness, in the
# bundle enc_penthouse_m03 (slice set 136). Room 0 to 3: the first room's support, the second
# room's anchor and six supports, two supports of the third, and the last room's three waves with
# a major centurion. Authored from the row names; the order, and which squads come at which
# volume, are ours (the rows say neither). Not written: the courtyard door (object), the squad
# groups (the rows list no children), the second room's exit volume (pt_room2_exit) and the
# encounter's AI objectives.

@activity_bundle("enc_penthouse_m03")
bool rooms_done = false
bool placed_sq_room0_support1 = false
bool placed_sq_room1_anchor1 = false
bool placed_sq_room1_support1 = false
bool placed_sq_room1_support2 = false
bool placed_sq_room1_support3 = false
bool placed_sq_room1_support4 = false
bool placed_sq_room2_support1 = false
bool placed_sq_room2_support2 = false
bool placed_sq_room3_wave1_support2 = false
bool placed_sq_room3_wave1_support1 = false
bool placed_sq_room3_wave2_support1 = false
bool placed_sq_room3_wave2_support2 = false
bool placed_sq_room3_wave2_support3 = false
bool placed_sq_room3_wave3_major1 = false
bool placed_sq_room3_wave3_support1 = false
bool placed_sq_room3_wave3_support2 = false
bool placed_sq_room3_wave3_support3 = false
trigger_volume tv_room0_entry
player_trigger pt_room0_entry bind(tv_room0_entry)
trigger_volume tv_room1_entry
player_trigger pt_room1_entry bind(tv_room1_entry)
trigger_volume tv_room2and3
player_trigger pt_room2and3 bind(tv_room2and3)
trigger_volume tv_room3_whole
player_trigger pt_room3_whole bind(tv_room3_whole)
object o_courtyard_door_dummy
objective obj_penthouse_m03_room0and1
objective obj_penthouse_m03_room2
objective obj_penthouse_m03_room3
squad sq_room0_support1
squad sq_room1_anchor1
squad sq_room1_support1
squad sq_room1_support2
squad sq_room1_support3
squad sq_room1_support4
squad sq_room1_support5
squad sq_room1_support6
squad sq_room2_support1
squad sq_room2_support2
squad sq_room3_wave1_support1
squad sq_room3_wave1_support2
squad sq_room3_wave1_support3
squad sq_room3_wave2_support1
squad sq_room3_wave2_support2
squad sq_room3_wave2_support3
squad sq_room3_wave3_major1
squad sq_room3_wave3_support1
squad sq_room3_wave3_support2
squad sq_room3_wave3_support3
squad_member sq_room3_wave3_major1__major_centurion
act_mars_m03_penthouse_squadwait cw_0
act_mars_m03_penthouse_squadwait cw_1
act_mars_m03_penthouse_squadwait cw_2
act_mars_m03_penthouse_squadwait cw_3
act_mars_m03_penthouse_squadwait cw_4
act_mars_m03_penthouse_squadwait cw_5
act_mars_m03_penthouse_squadwait cw_6
act_mars_m03_penthouse_squadwait cw_7
act_mars_m03_penthouse_squadwait cw_8
act_mars_m03_penthouse_squadwait cw_9
act_mars_m03_penthouse_squadwait cw_10
act_mars_m03_penthouse_squadwait cw_11

# The wait on a squad (ours, see act_mars_m03_penthouse_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_room1_support4:
        cw_0.mark()
    if sq == sq_room3_wave1_support1:
        cw_1.mark()
    if sq == sq_room3_wave1_support2:
        cw_2.mark()
    if sq == sq_room3_wave2_support1:
        cw_3.mark()
    if sq == sq_room3_wave2_support2:
        cw_4.mark()
    if sq == sq_room3_wave2_support3:
        cw_5.mark()
    if sq == sq_room3_wave3_major1:
        cw_6.mark()
    if sq == sq_room3_wave3_support1:
        cw_7.mark()
    if sq == sq_room3_wave3_support2:
        cw_8.mark()
    if sq == sq_room3_wave3_support3:
        cw_9.mark()
    if sq == sq_room2_support1:
        cw_10.mark()
    if sq == sq_room2_support2:
        cw_11.mark()
    pass

def squad_gone(sq):
    if sq == sq_room1_support4:
        return cw_0.gone(sq_room1_support4, "sq_room1_support4", false, "")
    if sq == sq_room3_wave1_support1:
        return cw_1.gone(sq_room3_wave1_support1, "sq_room3_wave1_support1", false, "")
    if sq == sq_room3_wave1_support2:
        return cw_2.gone(sq_room3_wave1_support2, "sq_room3_wave1_support2", false, "")
    if sq == sq_room3_wave2_support1:
        return cw_3.gone(sq_room3_wave2_support1, "sq_room3_wave2_support1", false, "")
    if sq == sq_room3_wave2_support2:
        return cw_4.gone(sq_room3_wave2_support2, "sq_room3_wave2_support2", false, "")
    if sq == sq_room3_wave2_support3:
        return cw_5.gone(sq_room3_wave2_support3, "sq_room3_wave2_support3", false, "")
    if sq == sq_room3_wave3_major1:
        return cw_6.gone(sq_room3_wave3_major1, "sq_room3_wave3_major1", false, "")
    if sq == sq_room3_wave3_support1:
        return cw_7.gone(sq_room3_wave3_support1, "sq_room3_wave3_support1", true, "in the last fight of this world, before its end")
    if sq == sq_room3_wave3_support2:
        return cw_8.gone(sq_room3_wave3_support2, "sq_room3_wave3_support2", true, "in the last fight of this world, before its end")
    if sq == sq_room3_wave3_support3:
        return cw_9.gone(sq_room3_wave3_support3, "sq_room3_wave3_support3", true, "in the last fight of this world, before its end")
    if sq == sq_room2_support1:
        return cw_10.gone(sq_room2_support1, "sq_room2_support1", true, "in the last fight of this world, before its end")
    if sq == sq_room2_support2:
        return cw_11.gone(sq_room2_support2, "sq_room2_support2", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_room1_support4, "sq_room1_support4", false, "") or held
        held = cw_1.observe(sq_room3_wave1_support1, "sq_room3_wave1_support1", false, "") or held
        held = cw_2.observe(sq_room3_wave1_support2, "sq_room3_wave1_support2", false, "") or held
        held = cw_3.observe(sq_room3_wave2_support1, "sq_room3_wave2_support1", false, "") or held
        held = cw_4.observe(sq_room3_wave2_support2, "sq_room3_wave2_support2", false, "") or held
        held = cw_5.observe(sq_room3_wave2_support3, "sq_room3_wave2_support3", false, "") or held
        held = cw_6.observe(sq_room3_wave3_major1, "sq_room3_wave3_major1", false, "") or held
        held = cw_7.observe(sq_room3_wave3_support1, "sq_room3_wave3_support1", true, "in the last fight of this world, before its end") or held
        held = cw_8.observe(sq_room3_wave3_support2, "sq_room3_wave3_support2", true, "in the last fight of this world, before its end") or held
        held = cw_9.observe(sq_room3_wave3_support3, "sq_room3_wave3_support3", true, "in the last fight of this world, before its end") or held
        held = cw_10.observe(sq_room2_support1, "sq_room2_support1", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(sq_room2_support2, "sq_room2_support2", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m03_penthouse: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending():
            if idle_after([sq_room1_support4, sq_room3_wave1_support1, sq_room3_wave1_support2, sq_room3_wave2_support1, sq_room3_wave2_support2, sq_room3_wave2_support3, sq_room3_wave3_major1, sq_room3_wave3_support1, sq_room3_wave3_support2, sq_room3_wave3_support3, sq_room2_support1, sq_room2_support2], []) > 0:
                cw_0.give_up("sq_room1_support4", sq_room1_support4, true)
                cw_1.give_up("sq_room3_wave1_support1", sq_room3_wave1_support1, true)
                cw_2.give_up("sq_room3_wave1_support2", sq_room3_wave1_support2, true)
                cw_3.give_up("sq_room3_wave2_support1", sq_room3_wave2_support1, true)
                cw_4.give_up("sq_room3_wave2_support2", sq_room3_wave2_support2, true)
                cw_5.give_up("sq_room3_wave2_support3", sq_room3_wave2_support3, true)
                cw_6.give_up("sq_room3_wave3_major1", sq_room3_wave3_major1, true)
                cw_7.give_up("sq_room3_wave3_support1", sq_room3_wave3_support1, true)
                cw_8.give_up("sq_room3_wave3_support2", sq_room3_wave3_support2, true)
                cw_9.give_up("sq_room3_wave3_support3", sq_room3_wave3_support3, true)
                cw_10.give_up("sq_room2_support1", sq_room2_support1, true)
                cw_11.give_up("sq_room2_support2", sq_room2_support2, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_room1_support4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_room3_wave1_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_room3_wave1_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_room3_wave2_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_room3_wave2_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_room3_wave2_support3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_room3_wave3_major1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_room3_wave3_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_room3_wave3_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_room3_wave3_support3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_room2_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_room2_support2:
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
    if sq == sq_room1_support4:
        return cw_0.still_for()
    if sq == sq_room3_wave1_support1:
        return cw_1.still_for()
    if sq == sq_room3_wave1_support2:
        return cw_2.still_for()
    if sq == sq_room3_wave2_support1:
        return cw_3.still_for()
    if sq == sq_room3_wave2_support2:
        return cw_4.still_for()
    if sq == sq_room3_wave2_support3:
        return cw_5.still_for()
    if sq == sq_room3_wave3_major1:
        return cw_6.still_for()
    if sq == sq_room3_wave3_support1:
        return cw_7.still_for()
    if sq == sq_room3_wave3_support2:
        return cw_8.still_for()
    if sq == sq_room3_wave3_support3:
        return cw_9.still_for()
    if sq == sq_room2_support1:
        return cw_10.still_for()
    if sq == sq_room2_support2:
        return cw_11.still_for()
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

# The penthouse as lanes of beats (see beats.mjs), with the values, tasks and gaps of the reference notes of the 2014 build (v41375, not 56578: that build's folder holds
# only its header; the task hashes are rows of this build's objectives). The courtyard door stands shut until the second wave of the last room is down.
def begin_rooms():
    for sq in [sq_room0_support1, sq_room1_anchor1, sq_room1_support1, sq_room1_support2, sq_room1_support3, sq_room1_support4]:
        sq.set_objective(obj_penthouse_m03_room0and1)
    o_courtyard_door_dummy.create()
    o_courtyard_door_dummy.set_device_position(0)
    lane_room_a.wake()
    lane_room_b.wake()

script lane_room_a():
    pt_room0_entry.reset()
    sleep_until(pt_room0_entry.is_triggered())
    sleep(1)
    sq_room0_support1.set_task("0x45AE8441")
    sq_room0_support1.place()
    placed_sq_room0_support1 = true

script lane_room_b():
    pt_room1_entry.reset()
    sleep_until(pt_room1_entry.is_triggered())
    sleep(0.6)
    sq_room1_anchor1.set_task("0x305097EC")
    sq_room1_anchor1.place()
    placed_sq_room1_anchor1 = true
    sq_room1_support1.set_task("0x83C22064")
    sq_room1_support1.place()
    placed_sq_room1_support1 = true
    sq_room1_support2.set_task("0xEE1FD406")
    sq_room1_support2.place()
    placed_sq_room1_support2 = true
    lane_room_b_front.wake()
    sleep_until(placed_sq_room1_support1)
    sleep_until(thinned(sq_room1_support1, 2, 1))
    sq_room1_support1.set_task("0xC2985A44")
    sleep(0.5)
    sq_room1_support3.set_task("0x4C3EF83B")
    sq_room1_support3.place()
    placed_sq_room1_support3 = true
    sq_room1_support4.set_task("0xB1A1D25B")
    carry_mark(sq_room1_support4)
    sq_room1_support4.place()
    placed_sq_room1_support4 = true
    sleep_until(placed_sq_room1_support4)
    sleep_until(thinned(sq_room1_support4, 2, 1))
    sq_room1_support4.set_task("0x7B42698F")
    sleep_until(placed_sq_room1_support4 and squads_dead([sq_room1_support4], []))
    sq_room1_support3.set_task("0x7B42698C")
    sq_room1_support4.set_task("0x7B42698C")
    sleep(0.7)
    sq_room1_anchor1.set_task("0x3DC34355")

script lane_room_b_front():
    sleep_until(placed_sq_room1_support2)
    sleep_until(thinned(sq_room1_support2, 2, 1))
    sq_room1_support1.set_task("0xC2985A47")
    sq_room1_support2.set_task("0xC2985A47")

def begin_far_rooms():
    for sq in [sq_room2_support1, sq_room2_support2, sq_room3_wave1_support1, sq_room3_wave1_support2, sq_room3_wave2_support1, sq_room3_wave2_support2, sq_room3_wave2_support3, sq_room3_wave3_major1, sq_room3_wave3_support1, sq_room3_wave3_support2, sq_room3_wave3_support3]:
        sq.set_objective(obj_penthouse_m03_room2)
    for sq in [sq_room3_wave1_support1, sq_room3_wave1_support2, sq_room3_wave2_support1, sq_room3_wave2_support2, sq_room3_wave2_support3, sq_room3_wave3_major1, sq_room3_wave3_support1, sq_room3_wave3_support2, sq_room3_wave3_support3]:
        sq.set_objective(obj_penthouse_m03_room3)
    lane_far.wake()

script lane_far():
    pt_room2and3.reset()
    sleep_until(pt_room2and3.is_triggered())
    sleep(1)
    sq_room2_support1.set_task("0x9579890B")
    carry_mark(sq_room2_support1)
    sq_room2_support1.place()
    placed_sq_room2_support1 = true
    sq_room2_support2.set_task("0x20385E0B")
    carry_mark(sq_room2_support2)
    sq_room2_support2.place()
    placed_sq_room2_support2 = true
    sq_room3_wave1_support2.set_task("0x37CF0215")
    carry_mark(sq_room3_wave1_support2)
    sq_room3_wave1_support2.place()
    placed_sq_room3_wave1_support2 = true

def begin_last_room():
    lane_last.wake()

script lane_last():
    sq_room2_support1.set_task("0x15E47969")
    sq_room3_wave1_support1.set_task("0xAF6E43E0")
    carry_mark(sq_room3_wave1_support1)
    sq_room3_wave1_support1.place()
    placed_sq_room3_wave1_support1 = true
    lane_room2_gone.wake()
    sleep(1)
    sleep_until(placed_sq_room3_wave1_support1 and squads_dead([sq_room3_wave1_support1], []))
    sleep_until((not placed_sq_room3_wave1_support2 or squads_dead([sq_room3_wave1_support2], [])))
    sleep(1.3)
    sq_room3_wave2_support1.set_task("0xF68C734C")
    carry_mark(sq_room3_wave2_support1)
    sq_room3_wave2_support1.place()
    placed_sq_room3_wave2_support1 = true
    sq_room3_wave2_support2.set_task("0x3115532E")
    carry_mark(sq_room3_wave2_support2)
    sq_room3_wave2_support2.place()
    placed_sq_room3_wave2_support2 = true
    sq_room3_wave2_support3.set_task("0x2F9462C3")
    carry_mark(sq_room3_wave2_support3)
    sq_room3_wave2_support3.place()
    placed_sq_room3_wave2_support3 = true
    lane_second.wake()
    sleep(0.9)
    sleep_until(placed_sq_room3_wave2_support1 and squads_dead([sq_room3_wave2_support1], []) and placed_sq_room3_wave2_support2 and squads_dead([sq_room3_wave2_support2], []) and placed_sq_room3_wave2_support3 and squads_dead([sq_room3_wave2_support3], []))
    sleep(0.8)
    o_courtyard_door_dummy.set_device_position(1)
    sq_room3_wave3_major1.set_task("0xA95E207B")
    carry_mark(sq_room3_wave3_major1)
    sq_room3_wave3_major1__major_centurion.place()
    placed_sq_room3_wave3_major1 = true
    sq_room3_wave3_support1.set_task("0x45479DEC")
    carry_mark(sq_room3_wave3_support1)
    sq_room3_wave3_support1.place()
    placed_sq_room3_wave3_support1 = true
    sq_room3_wave3_support2.set_task("0x47E3547A")
    carry_mark(sq_room3_wave3_support2)
    sq_room3_wave3_support2.place()
    placed_sq_room3_wave3_support2 = true
    sq_room3_wave3_support3.set_task("0x47E3547A")
    carry_mark(sq_room3_wave3_support3)
    sq_room3_wave3_support3.place()
    placed_sq_room3_wave3_support3 = true
    lane_third.wake()
    sleep(6.4)
    sleep_until(placed_sq_room3_wave3_major1 and squads_dead([sq_room3_wave3_major1], []))
    sleep(0.7)
    sleep_until(placed_sq_room3_wave3_support1 and squads_dead([sq_room3_wave3_support1], []) and placed_sq_room3_wave3_support2 and squads_dead([sq_room3_wave3_support2], []) and placed_sq_room3_wave3_support3 and squads_dead([sq_room3_wave3_support3], []))
    sleep_until((not placed_sq_room2_support1 or squads_dead([sq_room2_support1], [])) and (not placed_sq_room2_support2 or squads_dead([sq_room2_support2], [])))
    rooms_done = true

script lane_room2_gone():
    sleep_until(placed_sq_room2_support1 and squads_dead([sq_room2_support1], []))
    sq_room2_support1.set_task("0x4E337FDC")
    sq_room2_support2.set_task("0x4E337FDC")

script lane_second():
    sleep_until(placed_sq_room3_wave2_support1)
    sleep_until(thinned(sq_room3_wave2_support1, 2, 1))
    sq_room3_wave2_support1.set_task("0x5D9BEDA8")
    sleep_until(placed_sq_room3_wave2_support1 and squads_dead([sq_room3_wave2_support1], []))
    sq_room3_wave2_support1.set_task("0xCFDE351F")
    sq_room3_wave2_support2.set_task("0xCFDE351F")

script lane_third():
    sleep_until(placed_sq_room3_wave3_support2)
    sleep_until(thinned(sq_room3_wave3_support2, 2, 1))
    sq_room3_wave3_support1.set_task("0x94FE5D5B")

def rooms_cleared():
    return rooms_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_room0_support1.area_entered()

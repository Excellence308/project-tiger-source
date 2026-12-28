# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_cosmo_m2_dome_c\act_cosmo_m2_dome_c\enc_dome_c_m2.es
#
# The dome's Fallen: the bundle enc_dome_c_m2 (slice set 72), served by one run of the live
# capture once slice 72 is entered. Written, in the order that run serves them: the first
# placement (obj_placement_m2_o3a), the pipe room squads (sq_fallen_piperoom01a and b, then the
# basement door o_basement_door01, shut from the start and opened (device position 1) 1.3 s after
# 01b is dead, 3 s before the next pair (the 56578 reference notes' value and timings);
# sq_fallen_piperoom02a and b, then the reinforcement sq_fallen_piperoom_reinf01), the guards
# (sq_fallen_guards01 with the early wave 2 squads sq_t2_fallen_wave02a, sq_t2_fallen_wave02b and
# sq_fallen_wave02c to e and wave 3 squad sq_fallen_wave03c, then sq_fallen_guards02a to d), the
# waves (sq_fallen_wave01a to c; sq_fallen_wave02a and b; sq_fallen_wave03a and b) and the second
# placement (obj_placement_m2_o4b). Which objective each belongs to is ours; the group order is
# capture. How the early wave 2 squads of the capture map to the rows is read from the row names
# (the tier-2 rows are only a and b). The first placement's console (obj_placement_m2_o3a) goes to
# device position 1 13.3 s after the last wave's squads (sq_fallen_wave03a and b) are dead (the
# 56578 reference notes' value and timing; the squads it tracks are ours to match). Not written:
# the other tier-2 squads, the stairs ambush squad, the spawn monitors and triggers (pm_*, pt_*),
# the wave announce sequence and action points, the squad groups, the firing areas and what places
# any of them (trigger firing is never on the wire).

@activity_bundle("enc_dome_c_m2")
bool pipe_done = false
bool waves_done = false
bool began = false
object o_basement_door01
trigger_volume tv_fallen_guards_spawn01
player_trigger pt_fallen_guards_spawn01 bind(tv_fallen_guards_spawn01)
trigger_volume tv_fallen_guards_spawn02
player_trigger pt_fallen_guards_spawn02 bind(tv_fallen_guards_spawn02)
sequence seq_fallen_wave_announce
objective obj_fallen_dome_c_m2_piperoom
objective obj_fallen_dome_c_m2_guards
squad sq_fallen_piperoom01a
squad sq_fallen_piperoom01b
squad sq_fallen_piperoom02a
squad sq_fallen_piperoom02b
squad sq_fallen_piperoom_reinf01
squad sq_fallen_guards01
squad sq_fallen_guards02a
squad sq_fallen_guards02b
squad sq_fallen_guards02c
squad sq_fallen_guards02d
squad sq_fallen_wave01a
squad sq_fallen_wave01b
squad sq_fallen_wave01c
squad sq_fallen_wave02a
squad sq_t2_fallen_wave02a
squad sq_fallen_wave02b
squad sq_t2_fallen_wave02b
squad sq_fallen_wave02c
squad sq_fallen_wave02d
squad sq_fallen_wave02e
squad sq_fallen_wave03a
squad sq_fallen_wave03b
squad sq_fallen_wave03c
act_cosmo_m2_dome_c_interact obj_placement_m2_o3a
act_cosmo_m2_dome_c_interact_plain obj_placement_m2_o4b
act_cosmo_m2_dome_c_squadwait cw_0
act_cosmo_m2_dome_c_squadwait cw_1
act_cosmo_m2_dome_c_squadwait cw_2
act_cosmo_m2_dome_c_squadwait cw_3
act_cosmo_m2_dome_c_squadwait cw_4
act_cosmo_m2_dome_c_squadwait cw_5
act_cosmo_m2_dome_c_squadwait cw_6
encounter_handle bundle_82945a01  # recorded sequences

# The wait on a squad (ours, see act_cosmo_m2_dome_c_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_fallen_piperoom01b:
        cw_0.mark()
    if sq == sq_fallen_piperoom02a:
        cw_1.mark()
    if sq == sq_fallen_guards02b:
        cw_2.mark()
    if sq == sq_fallen_wave01a:
        cw_3.mark()
    if sq == sq_fallen_wave02b:
        cw_4.mark()
    if sq == sq_fallen_wave03a:
        cw_5.mark()
    if sq == sq_fallen_wave03b:
        cw_6.mark()
    pass

def squad_gone(sq):
    if sq == sq_fallen_piperoom01b:
        return cw_0.gone(sq_fallen_piperoom01b, "sq_fallen_piperoom01b", false, "")
    if sq == sq_fallen_piperoom02a:
        return cw_1.gone(sq_fallen_piperoom02a, "sq_fallen_piperoom02a", false, "")
    if sq == sq_fallen_guards02b:
        return cw_2.gone(sq_fallen_guards02b, "sq_fallen_guards02b", false, "")
    if sq == sq_fallen_wave01a:
        return cw_3.gone(sq_fallen_wave01a, "sq_fallen_wave01a", false, "")
    if sq == sq_fallen_wave02b:
        return cw_4.gone(sq_fallen_wave02b, "sq_fallen_wave02b", false, "")
    if sq == sq_fallen_wave03a:
        return cw_5.gone(sq_fallen_wave03a, "sq_fallen_wave03a", true, "in the last fight of this world, before its end")
    if sq == sq_fallen_wave03b:
        return cw_6.gone(sq_fallen_wave03b, "sq_fallen_wave03b", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_fallen_piperoom01b, "sq_fallen_piperoom01b", false, "") or held
        held = cw_1.observe(sq_fallen_piperoom02a, "sq_fallen_piperoom02a", false, "") or held
        held = cw_2.observe(sq_fallen_guards02b, "sq_fallen_guards02b", false, "") or held
        held = cw_3.observe(sq_fallen_wave01a, "sq_fallen_wave01a", false, "") or held
        held = cw_4.observe(sq_fallen_wave02b, "sq_fallen_wave02b", false, "") or held
        held = cw_5.observe(sq_fallen_wave03a, "sq_fallen_wave03a", true, "in the last fight of this world, before its end") or held
        held = cw_6.observe(sq_fallen_wave03b, "sq_fallen_wave03b", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_cosmo_m2_dome_c: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending():
            if idle_after([sq_fallen_piperoom01b, sq_fallen_piperoom02a, sq_fallen_guards02b, sq_fallen_wave01a, sq_fallen_wave02b, sq_fallen_wave03a, sq_fallen_wave03b], []) > 0:
                cw_0.give_up("sq_fallen_piperoom01b", sq_fallen_piperoom01b, true)
                cw_1.give_up("sq_fallen_piperoom02a", sq_fallen_piperoom02a, false)
                cw_2.give_up("sq_fallen_guards02b", sq_fallen_guards02b, true)
                cw_3.give_up("sq_fallen_wave01a", sq_fallen_wave01a, false)
                cw_4.give_up("sq_fallen_wave02b", sq_fallen_wave02b, false)
                cw_5.give_up("sq_fallen_wave03a", sq_fallen_wave03a, false)
                cw_6.give_up("sq_fallen_wave03b", sq_fallen_wave03b, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_fallen_piperoom01b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_guards02b:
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
    if sq == sq_fallen_piperoom01b:
        return cw_0.still_for()
    if sq == sq_fallen_piperoom02a:
        return cw_1.still_for()
    if sq == sq_fallen_guards02b:
        return cw_2.still_for()
    if sq == sq_fallen_wave01a:
        return cw_3.still_for()
    if sq == sq_fallen_wave02b:
        return cw_4.still_for()
    if sq == sq_fallen_wave03a:
        return cw_5.still_for()
    if sq == sq_fallen_wave03b:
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

# The pipe room's squads are pointed at the pipe-room objective and the guards and waves at the guards objective, and each squad that moves is
# tasked before it is placed or moved on (a placed squad without a task stands where it spawned). The pipe room and the guards are one script
# and the waves another, each walking a table in the generator. The live capture places sq_t2_fallen_wave02a and b with the second-wave squads, so they are placed there. The reference notes never name them: inferred (ours), the tier-2 twin of wave02a follows wave02a's tasks. The reference gives wave02b, its twin and wave03c no task either; untasked, they stayed in their spawn rooms and the final fight never ended (seen on our servers, 21 Dec), so ours sends wave02b and its twin to wave 2's root task and wave03c to wave 3's.
def begin_pipe_room():
    began = true
    obj_placement_m2_o3a.arm()
    for sq in [sq_fallen_piperoom01a, sq_fallen_piperoom01b, sq_fallen_piperoom02a, sq_fallen_piperoom02b, sq_fallen_piperoom_reinf01]:
        sq.set_objective(obj_fallen_dome_c_m2_piperoom)
    for sq in [sq_fallen_guards01, sq_fallen_guards02a, sq_fallen_guards02b, sq_fallen_guards02c, sq_fallen_guards02d, sq_fallen_wave01a, sq_fallen_wave01b, sq_fallen_wave01c, sq_fallen_wave02a, sq_t2_fallen_wave02a, sq_fallen_wave02b, sq_t2_fallen_wave02b, sq_fallen_wave02c, sq_fallen_wave02d, sq_fallen_wave02e, sq_fallen_wave03a, sq_fallen_wave03b]:
        sq.set_objective(obj_fallen_dome_c_m2_guards)
    run_pipe_room.wake()
    sc_guards_trigger01.wake()
    sc_guards_trigger02.wake()
    sc_guards.wake()

def o3a_used():
    return obj_placement_m2_o3a.used()

def disarm_o3a():
    obj_placement_m2_o3a.disarm()

script run_pipe_room():
    o_basement_door01.create()  # stands shut until then
    place_squads([sq_fallen_piperoom01a, sq_fallen_piperoom01b], [])
    sleep_until(squads_dead([sq_fallen_piperoom01b], []))
    sq_fallen_piperoom01a.set_task("0x2B7C851E")
    sq_fallen_piperoom01b.set_task("0x2B7C851E")
    sleep(1.3)
    o_basement_door01.set_device_position(1)
    sleep(3)
    sq_fallen_piperoom02a.set_task("0x8F0587D9")
    sq_fallen_piperoom02b.set_task("0x2B7C851E")
    place_squads([sq_fallen_piperoom02a, sq_fallen_piperoom02b], [])
    sleep_until(squads_dead([sq_fallen_piperoom02a], []))
    sq_fallen_piperoom_reinf01.set_task("0xA422EB12")
    place_squads([sq_fallen_piperoom_reinf01], [])
    sleep(5.3)
    sq_fallen_piperoom_reinf01.set_task("0x2B7C851D")
    place_squads([sq_t2_fallen_wave02a, sq_t2_fallen_wave02b, sq_fallen_wave02c, sq_fallen_wave02d, sq_fallen_wave02e], [])

# the guards' hall wakes as the party reaches each trigger, whatever the pipe room is doing
script sc_guards_trigger01():
    pt_fallen_guards_spawn01.reset()
    sleep_until(pt_fallen_guards_spawn01.is_triggered())
    sq_fallen_guards01.set_task("0x2B7C8518")
    place_squads([sq_fallen_guards01], [])

script sc_guards_trigger02():
    pt_fallen_guards_spawn02.reset()
    sleep_until(pt_fallen_guards_spawn02.is_triggered())
    sq_fallen_guards02a.set_task("0x8F0587DD")
    sq_fallen_guards02b.set_task("0x8F0587DD")
    place_squads([sq_fallen_guards02a, sq_fallen_guards02b], [])
    sleep(0.5)
    sq_fallen_guards02c.set_task("0x8F0587DD")
    place_squads([sq_fallen_guards02c], [])
    sleep(0.8)
    sq_fallen_guards02d.set_task("0x8F0587DD")
    place_squads([sq_fallen_guards02d], [])

# the first group charges once the last of the hall is in
script sc_guards():
    sleep_until(sq_fallen_guards02d.alive_count() > 0)
    sleep(1)
    sq_fallen_guards01.set_task("0x92058C9E")
    sleep_until(squads_dead([sq_fallen_guards02b], []))
    sleep(8.9)
    seq_fallen_wave_announce.start()
    pipe_done = true

def begin_waves():
    for sq in [sq_fallen_wave01a, sq_fallen_wave01b, sq_fallen_wave01c, sq_fallen_wave02a, sq_t2_fallen_wave02a, sq_fallen_wave02b, sq_t2_fallen_wave02b, sq_fallen_wave02c, sq_fallen_wave02d, sq_fallen_wave02e, sq_fallen_wave03a, sq_fallen_wave03b]:
        sq.set_objective(obj_fallen_dome_c_m2_guards)
    if not began:  # a hard wipe built this encounter again (or a start at this phase): put back what the pipe room's phase left
        o_basement_door01.create()
        o_basement_door01.set_device_position(1)
        obj_placement_m2_o3a._object.create()
        # each on the first task run_waves gives it, so none waits in its room
        sq_t2_fallen_wave02a.set_task("0x043EEF53")
        sq_t2_fallen_wave02b.set_task("0x52670312")
        sq_fallen_wave02c.set_task("0xB4CD5448")
        sq_fallen_wave02d.set_task("0xB4CD5448")
        sq_fallen_wave02e.set_task("0xB4CD5448")
        place_squads([sq_t2_fallen_wave02a, sq_t2_fallen_wave02b, sq_fallen_wave02c, sq_fallen_wave02d, sq_fallen_wave02e], [])
    run_waves.wake()

script run_waves():
    place_squads([sq_fallen_wave01a, sq_fallen_wave01b, sq_fallen_wave01c, sq_fallen_wave02a, sq_fallen_wave02b], [])
    sleep_until(squads_dead([sq_fallen_wave01a], []))
    sleep(0.7)
    sq_fallen_wave01a.set_task("0x043EEF51")
    sq_fallen_wave01b.set_task("0x043EEF51")
    sq_fallen_wave01c.set_task("0x043EEF51")
    sleep(4.5)
    sq_fallen_wave01a.set_task("0x043EEF52")
    sq_fallen_wave01b.set_task("0x043EEF52")
    sq_fallen_wave01c.set_task("0x043EEF52")
    sleep(1.8)
    sq_fallen_wave02a.set_task("0x043EEF53")
    sq_t2_fallen_wave02a.set_task("0x043EEF53")
    sleep(6.1)
    sq_fallen_wave02c.set_task("0xB4CD5448")
    sleep(2.7)
    sq_fallen_wave02a.set_task("0x52670312")
    sq_t2_fallen_wave02a.set_task("0x52670312")
    sq_fallen_wave02b.set_task("0x52670312")
    sq_t2_fallen_wave02b.set_task("0x52670312")
    sleep(0.2)
    sq_fallen_wave02d.set_task("0xB4CD5448")
    sleep(0.3)
    sq_fallen_wave02a.set_task("0x92058C93")
    sq_t2_fallen_wave02a.set_task("0x92058C93")
    sleep(2.8)
    sq_fallen_wave02e.set_task("0xB4CD5448")
    sleep_until(squads_dead([sq_fallen_wave02b], []))
    sleep(0.9)
    sq_fallen_wave03a.set_task("0x91058B21")
    place_squads([sq_fallen_wave03a], [])
    sleep(2.7)
    sq_fallen_wave03b.set_task("0x2C9B98FD")
    place_squads([sq_fallen_wave03b], [])
    sleep_until(squads_dead([sq_fallen_wave03a], []))
    sq_fallen_wave03a.set_task("0x91058B27")
    sq_fallen_wave03b.set_task("0x91058B27")
    sleep_until(squads_dead([sq_fallen_wave03b], []))
    waves_done = true
    sleep(13.3)  # the 56578 reference notes' timing, from the last wave's death; objectives do not wait for it
    obj_placement_m2_o3a._object.set_device_position(1)

def waves_cleared():
    return waves_done

def arm_o4b():
    obj_placement_m2_o4b.arm()

def disarm_o4b():
    obj_placement_m2_o4b.disarm()

def o4b_destroyed():
    return obj_placement_m2_o4b.destroyed()

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_fallen_piperoom01a.area_entered()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    obj_placement_m2_o4b._object.create()

@startup()
script sc_area():
    make_area()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(obj_placement_m2_o3a.used())
    sleep(2.4)
    bundle_82945a01.seq_d_o2_s01.cue_start()

@startup()
script seq_cue_2():
    sleep_until(sq_fallen_piperoom_reinf01.was_reported_alive())
    sleep_until(sq_fallen_piperoom_reinf01.alive_count() == 0)
    sleep(40.7)
    bundle_82945a01.seq_d_o2_s005.cue_stop()
# end of recorded sequences

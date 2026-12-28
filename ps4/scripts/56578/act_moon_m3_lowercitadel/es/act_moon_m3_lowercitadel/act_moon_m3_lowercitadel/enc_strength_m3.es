# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m3_lowercitadel\act_moon_m3_lowercitadel\enc_strength_m3.es
#
# Strength: the bundle enc_strength_m3 (slice set 88). The squads, tasks, delays and order are
# taken from the 56578 reference notes' encounter (every task named is a task of obj_strength_m3
# in the export), written here from tables. begin_kill() is the bubble: a second on and again a
# second the console is created, the two guard squads go in on their task and the doors (standing
# shut since shut_way()) are set to 1; the thrall and the entry guards go in a second after
# pt_intro_thrall, the stairs squads three and six seconds after pt_guard_entry. The reference
# starts on the bubble volume; the party has crossed it when the kill starts, so this starts at
# once (ours). The kill is the two guards' deaths or pt_obj (the reference counts eight deaths).
# begin_interact() is the guards being dead: the volume reset, the console created and, a second
# on, the doors. begin_defend() is the console used, a table of waits and steps (the cage, the
# console at 0.3, the spec ops marker, the doors, the squads in waves, the console at 1 at 77 s
# after the use, the cage going a second later). The reference's cave squads are not placed.

@activity_bundle("enc_strength_m3")
bool kill_done = false
squad sq_m3_guard_front
squad sq_m3_guard_rear
squad sq_m3_thrall_intro
squad sq_m3_guard_entry
squad sq_m3_thrall_stairs
squad sq_m3_trooper_stairs
squad sq_m3_rear
squad sq_m3_thrall_a
squad sq_m3_push_a_a
squad sq_m3_push_a_b
squad sq_m3_push_a_c
squad sq_m3_exploder1
squad sq_m3_exploder2
squad sq_m3_push_b_a
squad sq_m3_push_b_b
trigger_volume tv_bubble
player_trigger pt_bubble bind(tv_bubble)
trigger_volume tv_intro_thrall
player_trigger pt_intro_thrall bind(tv_intro_thrall)
trigger_volume tv_guard_entry
player_trigger pt_guard_entry bind(tv_guard_entry)
trigger_volume tv_obj
player_trigger pt_obj bind(tv_obj)
objective obj_strength_m3
object o_m3_doors
object o_m3_console_scan
object o_m3_console_cage
object o_m3_spec_ops
object o_gate_rush
object o_gate_intro
object o_gate_selection
object o_gate_selection_b
act_moon_m3_lowercitadel_squadwait cw_0
act_moon_m3_lowercitadel_squadwait cw_1
encounter_handle bundle_e2388efa  # recorded sequences

def arm_squad(sq):
    pass

# The wait on a squad (ours, see act_moon_m3_lowercitadel_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_m3_guard_front:
        cw_0.mark()
    if sq == sq_m3_guard_rear:
        cw_1.mark()
    pass

def squad_gone(sq):
    if sq == sq_m3_guard_front:
        return cw_0.gone(sq_m3_guard_front, "sq_m3_guard_front", false, "")
    if sq == sq_m3_guard_rear:
        return cw_1.gone(sq_m3_guard_rear, "sq_m3_guard_rear", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_m3_guard_front, "sq_m3_guard_front", false, "") or held
        held = cw_1.observe(sq_m3_guard_rear, "sq_m3_guard_rear", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_moon_m3_lowercitadel: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending():
            if idle_after([sq_m3_guard_front, sq_m3_guard_rear], []) > 0:
                cw_0.give_up("sq_m3_guard_front", sq_m3_guard_front, false)
                cw_1.give_up("sq_m3_guard_rear", sq_m3_guard_rear, false)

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
    if sq == sq_m3_guard_front:
        return cw_0.still_for()
    if sq == sq_m3_guard_rear:
        return cw_1.still_for()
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

# stand-in (ours): opened when the area's objective starts; the trigger is not in the rows
def open_doors():
    o_gate_rush.create()
    o_gate_intro.create()
    o_gate_selection.create()
    o_gate_selection_b.create()

def field(sq, task):
    sq.set_objective(obj_strength_m3)
    sq.set_task(task)
    carry_mark(sq)
    sq.place()

# a door made anew stands shut for a moment: one already ordered open is left as it is
def make_door():
    if o_m3_doors.get_device_position() != 1:
        o_m3_doors.create()

# the way stands shut until the kill starts: one run of the live capture shows it opening only after the goto is done
def shut_way():
    o_m3_doors.create()

def begin_kill():
    open_fight.wake()

script open_fight():
    sleep(1)
    pt_bubble.reset()
    sleep(1)
    o_m3_console_scan.create()
    field(sq_m3_guard_front, "0xE44052CC")
    field(sq_m3_guard_rear, "0xE44052CC")
    pt_obj.reset()
    o_m3_doors.set_device_position(1)  # shut since shut_way()
    at_intro.wake()
    at_stairs.wake()
    sleep_until(squads_dead([sq_m3_guard_front, sq_m3_guard_rear], []))
    kill_done = true

script at_intro():
    pt_intro_thrall.reset()
    sleep_until(pt_intro_thrall.is_triggered())
    sleep(1)
    field(sq_m3_thrall_intro, "0x384EF6E2")
    field(sq_m3_guard_entry, "0x90642075")

script at_stairs():
    pt_guard_entry.reset()
    sleep_until(pt_guard_entry.is_triggered())
    sleep(3)
    field(sq_m3_thrall_stairs, "0xC951DCDD")
    sleep(3)
    field(sq_m3_trooper_stairs, "0x36135323")

def kill_cleared():
    return kill_done

# Stand-in (ours): the kill is over when the guards are dead or a player has reached the objective volume (pt_obj); a tester found the scan held back by enemies that stayed standing.
def kill_gate_open():
    return kill_done or pt_obj.is_triggered()

def begin_interact():
    wake_console.wake()

script wake_console():
    pt_bubble.reset()
    o_m3_console_scan.create()
    make_door()
    sleep(1)
    o_m3_doors.set_device_position(1)  # open since the kill; again for a start at this phase

def begin_defend():
    scan_run.wake()

script scan_run():
    o_m3_console_cage.create()
    sleep(1)
    o_m3_console_scan.set_device_position(0.3)
    sleep(5)
    o_m3_spec_ops.create()
    o_m3_spec_ops.set_device_position(1)
    sleep(1)
    pt_bubble.reset()
    sleep(2)
    make_door()
    sleep(2)
    field(sq_m3_rear, "0x4EA73E1E")
    field(sq_m3_thrall_a, "0xF705539D")
    sleep(9)
    field(sq_m3_push_a_a, "0x07FDAD6B")
    field(sq_m3_push_a_b, "0x07FDAD6B")
    field(sq_m3_push_a_c, "0x07FDAD6B")
    sleep(22)
    field(sq_m3_exploder1, "0xF705539D")
    sleep(3)
    field(sq_m3_exploder2, "0xF705539D")
    sleep(13)
    field(sq_m3_push_b_a, "0x07FDAD6B")
    field(sq_m3_push_b_b, "0x07FDAD6B")
    sleep(19)
    o_m3_console_scan.create()
    o_m3_console_scan.set_device_position(1)
    o_m3_console_cage.set_device_position(1)
    sleep(1)
    o_m3_console_cage.delete_object()

def spec_ops_up():
    return o_m3_spec_ops.is_alive()

def scan_done():
    return o_m3_console_scan.get_device_position() >= 1

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_m3_guard_front.area_entered()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_m3_push_a_a.was_reported_alive())
    sleep_until(sq_m3_push_a_a.alive_count() == 0)
    sleep(2.5)
    bundle_e2388efa.seq_d_o2_s04.cue_start()
# end of recorded sequences

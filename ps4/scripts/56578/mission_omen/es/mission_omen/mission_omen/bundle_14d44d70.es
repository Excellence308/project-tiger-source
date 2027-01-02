# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_omen\mission_omen\bundle_14d44d70.es
#
# The Wall: the bundle 0x14d44d70 (slice set 152; no name found for it). Written: the squads one
# run of the live capture shows change, in that order, and the two triggers with volumes it
# crosses (pt_spawn_two_thrall_on_wall_entry and pt_start_rocksteady_retreat). The squads are
# split into the groups the phases place by our reading of their names. Written too: the gateway's
# device and object, and the push volumes a recording of the original has standing from the moment
# the wall's area loads (pf_gateway._o_gateway_push_1, pf_gateway._o_gateway_push_2 and
# _o_gateway_extended_push[0..3]: tools/strike-gen/recorded_data.mjs AT_AREA) — a tester of 27
# December 2026 reports that touching the rupture throws nobody back and says nothing with ours,
# which never made them. The Echo's entrance plays as he is placed: the content gives his table of
# sequences (class 0x808013f3) the key 0xD6EA3EF0 turing_taken_ultra_knight_spawn, the only
# entrance in it; that the row boss_performance is for it is inferred from the names (the bundle's
# one performance row, and the wall's boss is the Echo); "complete" ends the scene, without which
# it never lets go of him (#2519). Not written: the gateway prefab's other objects, the blight
# objects, the first-tier-only and second-tier squads that run does not show (_t2, the explosive
# thrall, the Taken thrall 1 and 3, the cheese punish squads other than the one under the portal,
# the boss knights), the wall trigger, the Rocksteady's death trigger, the thrall trackers and the
# portal anchors' spawn information: one run of the live capture does not show them change and
# what places them is not in the rows, or they have no volume row. The boss fodder squads are the
# six whose names start _sq_hive_boss_fodder_ and do not name a Taken thrall (open: whether that
# run's list means those six).

@activity_bundle(0x14d44d70)
bool contain_done = false
performance boss_performance
trigger_volume _tr_spawn_two_thrall_on_wall_entry
player_trigger pt_spawn_two_thrall_on_wall_entry bind(_tr_spawn_two_thrall_on_wall_entry)
trigger_volume _tr_start_rocksteady_retreat
player_trigger pt_start_rocksteady_retreat bind(_tr_start_rocksteady_retreat)
squad _sq_rocksteady
squad _sq_rocksteady_fodder_front
squad _sq_rocksteady_fodder_rear
squad _sq_hive_range_vs_rocksteady_a
squad _sq_hive_range_vs_rocksteady_b
squad _sq_hive_range_vs_rocksteady_b_anchor
squad _sq_hive_ambient_pillar_1
squad _sq_hive_ambient_front
squad _sq_hive_1_time_single_thrall_l
squad _sq_hive_1_time_single_thrall_r
squad _sq_hive_ambient_front_turret
squad _sq_hive_ambient_pillar_2
squad _sq_wizards_vs_rocksteady
squad _sq_hive_portal_thrall_bot
squad _sq_hive_portal_thrall_mid
squad _sq_hive_portal_thrall_top
squad _sq_hive_boss_portal_anchor_left_t1
squad _sq_hive_boss_portal_anchor_right_t1
squad _sq_echo
squad _sq_hive_boss_fodder_low_side
squad _sq_hive_boss_fodder_taken_thrall_1
squad _sq_hive_boss_fodder_rear
squad _sq_hive_boss_fodder_high_side
squad _sq_hive_boss_fodder_turret_low_side
squad _sq_hive_boss_fodder_turret_rear
squad _sq_hive_boss_fodder_turret_high_side
squad _sq_hive_boss_fodder_taken_thrall_2
mission_omen_gate pf_gateway
object o_hive_statue_static_first
static_array<object, 9> o_hive_statue
interactable_incident_listener il_statue
mission_omen_squadwait cw_0
mission_omen_squadwait cw_1
mission_omen_squadwait cw_2
mission_omen_squadwait cw_3
static_array<object, 4> _o_gateway_extended_push
encounter_handle bundle_9368148a  # recorded sequences

bool seq_at_8c5c8d8b = false  # recorded sequences
def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_omen_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == _sq_hive_boss_fodder_low_side:
        cw_0.mark()
    if sq == _sq_hive_boss_fodder_rear:
        cw_1.mark()
    if sq == _sq_hive_boss_fodder_high_side:
        cw_2.mark()
    if sq == _sq_echo:
        cw_3.mark()
    pass

def squad_gone(sq):
    if sq == _sq_hive_boss_fodder_low_side:
        return cw_0.gone(_sq_hive_boss_fodder_low_side, "_sq_hive_boss_fodder_low_side", false, "")
    if sq == _sq_hive_boss_fodder_rear:
        return cw_1.gone(_sq_hive_boss_fodder_rear, "_sq_hive_boss_fodder_rear", false, "")
    if sq == _sq_hive_boss_fodder_high_side:
        return cw_2.gone(_sq_hive_boss_fodder_high_side, "_sq_hive_boss_fodder_high_side", false, "")
    if sq == _sq_echo:
        return cw_3.gone(_sq_echo, "_sq_echo", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(_sq_hive_boss_fodder_low_side, "_sq_hive_boss_fodder_low_side", false, "") or held
        held = cw_1.observe(_sq_hive_boss_fodder_rear, "_sq_hive_boss_fodder_rear", false, "") or held
        held = cw_2.observe(_sq_hive_boss_fodder_high_side, "_sq_hive_boss_fodder_high_side", false, "") or held
        held = cw_3.observe(_sq_echo, "_sq_echo", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_omen: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending():
            if idle_after([_sq_hive_boss_fodder_low_side, _sq_hive_boss_fodder_rear, _sq_hive_boss_fodder_high_side, _sq_echo], []) > 0:
                cw_0.give_up("_sq_hive_boss_fodder_low_side", _sq_hive_boss_fodder_low_side, true)
                cw_1.give_up("_sq_hive_boss_fodder_rear", _sq_hive_boss_fodder_rear, true)
                cw_2.give_up("_sq_hive_boss_fodder_high_side", _sq_hive_boss_fodder_high_side, true)
            elif (cw_0.met(_sq_hive_boss_fodder_low_side) or cw_1.met(_sq_hive_boss_fodder_rear) or cw_2.met(_sq_hive_boss_fodder_high_side)) and fight_quiet([_sq_hive_boss_fodder_low_side, _sq_hive_boss_fodder_rear, _sq_hive_boss_fodder_high_side, _sq_echo]):
                cw_0.leave_out("_sq_hive_boss_fodder_low_side", _sq_hive_boss_fodder_low_side)
                cw_1.leave_out("_sq_hive_boss_fodder_rear", _sq_hive_boss_fodder_rear)
                cw_2.leave_out("_sq_hive_boss_fodder_high_side", _sq_hive_boss_fodder_high_side)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == _sq_hive_boss_fodder_low_side:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_hive_boss_fodder_rear:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_hive_boss_fodder_high_side:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_echo:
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
    if sq == _sq_hive_boss_fodder_low_side:
        return cw_0.still_for()
    if sq == _sq_hive_boss_fodder_rear:
        return cw_1.still_for()
    if sq == _sq_hive_boss_fodder_high_side:
        return cw_2.still_for()
    if sq == _sq_echo:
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

def shut_gateway():
    pf_gateway.move(0)

def open_gateway():
    pf_gateway.move(1)

def place_entry():
    place_squads([_sq_rocksteady], [])
    place_squads([_sq_rocksteady_fodder_front], [])
    place_squads([_sq_rocksteady_fodder_rear], [])
    place_squads([_sq_hive_range_vs_rocksteady_a], [])
    place_squads([_sq_hive_range_vs_rocksteady_b], [])
    place_squads([_sq_hive_range_vs_rocksteady_b_anchor], [])
    place_squads([_sq_hive_ambient_front], [])
    place_squads([_sq_hive_1_time_single_thrall_l], [])
    place_squads([_sq_hive_1_time_single_thrall_r], [])

def wall_entered():
    return pt_spawn_two_thrall_on_wall_entry.is_triggered()

def place_rupture():
    place_squads([_sq_hive_ambient_front_turret], [])
    place_squads([_sq_hive_ambient_pillar_2], [])
    place_squads([_sq_wizards_vs_rocksteady], [])

def retreat_started():
    return pt_start_rocksteady_retreat.is_triggered()

def show_first_statue():
    o_hive_statue_static_first.create()
    il_statue.bind_scan("0x14D44D70", "gl_first_statue")
    il_statue.start_scan()

def show_statue(n):
    o_hive_statue[n].create()
    il_statue.bind_scan("0x14D44D70", "gl_statues", n)
    il_statue.start_scan()

def statue_scanned():
    return il_statue.is_scanned()

def hide_statue():
    il_statue.stop_scan()

def begin_contain():
    sc_contain.wake()

# The thrall pour out for 41 s, made up again as they fall (Project Golden Age's recording of the original); range_vs_rocksteady_c is not in it.
script sc_contain():
    place_squads([_sq_hive_portal_thrall_bot], [])
    sc_flood.wake()
    sleep(3.8)
    place_squads([_sq_hive_portal_thrall_mid], [])
    sleep(2.2)
    place_squads([_sq_hive_portal_thrall_top], [])
    sleep(37.1)
    contain_done = true
    seq_at_8c5c8d8b = true  # recorded sequences

script sc_flood():
    while not contain_done:
        sleep(3)
        for sq in [_sq_hive_portal_thrall_bot, _sq_hive_portal_thrall_mid, _sq_hive_portal_thrall_top]:
            if sq.was_reported_alive():
                sq.respawn()

def contain_cleared():
    return contain_done

def place_boss():
    sc_boss.wake()

# The groups and their clock: Project Golden Age's recording of the original. Not in it: the group under the portal.
script sc_boss():
    place_squads([_sq_hive_boss_portal_anchor_left_t1, _sq_hive_boss_portal_anchor_right_t1], [])
    sleep(2.7)
    place_squads([_sq_echo], [])
    boss_performance.start_performance("0xD6EA3EF0", "complete")
    sc_turrets.wake()
    sleep(11.2)
    place_squads([_sq_hive_boss_fodder_low_side, _sq_hive_boss_fodder_taken_thrall_1], [])
    sleep(1.8)
    place_squads([_sq_hive_boss_fodder_rear], [])
    sleep(2)
    place_squads([_sq_hive_boss_fodder_high_side, _sq_hive_boss_fodder_turret_low_side], [])
    sleep(2.2)
    place_squads([_sq_hive_boss_fodder_turret_rear], [])
    sleep(2.1)
    place_squads([_sq_hive_boss_fodder_turret_high_side], [])
    sleep_until_timeout(echo_dead() or squads_dead([_sq_hive_boss_fodder_low_side, _sq_hive_boss_fodder_rear, _sq_hive_boss_fodder_high_side], []), 81)
    if echo_dead():
        return
    _sq_hive_boss_fodder_rear.respawn()
    sleep(4.6)
    _sq_hive_boss_fodder_low_side.respawn()
    place_squads([_sq_hive_boss_fodder_taken_thrall_2], [])
    sleep(4)
    _sq_hive_boss_fodder_high_side.respawn()

script sc_turrets():
    while not echo_dead():
        sleep(27)
        for sq in [_sq_hive_boss_fodder_turret_low_side, _sq_hive_boss_fodder_turret_high_side, _sq_hive_boss_fodder_turret_rear]:
            if sq.was_reported_alive():
                sq.respawn()

def echo_dead():
    return squads_dead([_sq_echo], [])

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    _o_gateway_extended_push[0].create()
    _o_gateway_extended_push[1].create()
    _o_gateway_extended_push[2].create()
    _o_gateway_extended_push[3].create()
    pf_gateway._o_gateway_push_1.create()
    pf_gateway._o_gateway_push_2.create()
    pf_gateway.gateway_object.create()

@startup()
script sc_area():
    make_area()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(seq_at_8c5c8d8b)
    sleep(1.9)
    bundle_9368148a._seq_forget_about_thrall.cue_start()

@startup()
script seq_cue_2():
    sleep_until(seq_at_8c5c8d8b)
    sleep(1)
    bundle_9368148a._seq_get_through_reminder.cue_start()

@startup()
script seq_cue_3():
    sleep_until(_sq_rocksteady.was_reported_alive())
    sleep_until(_sq_rocksteady.alive_count() == 0)
    sleep(22)
    bundle_9368148a._seq_rocksteady_taken.cue_start()
# end of recorded sequences

# read in a def, so armed once here
@startup()
script arm_polled_triggers():
    pt_spawn_two_thrall_on_wall_entry.reset()
    pt_start_rocksteady_retreat.reset()

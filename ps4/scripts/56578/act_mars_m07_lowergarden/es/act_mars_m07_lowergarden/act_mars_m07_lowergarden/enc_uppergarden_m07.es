# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m07_lowergarden\act_mars_m07_lowergarden\enc_uppergarden_m07.es
#
# The upper garden: the bundle enc_uppergarden_m07 (slice set 200). Written: the squads one run of
# the live capture shows activate on the entry to 200, in that order (the overlook's hobgoblin;
# the gulch's cyclops, the landing's harpies and the gulch goblins; the overlook goblin and the
# pit's goblins; the boss with its cloud; the pit's last goblins; the stairs; the bottom), and the
# four triggers (pt_gulch, pt_pit, pt_stair, pt_bottom, each behind a volume; read from the names,
# ours). Written besides: the door to the lower garden (o_door_lowergarden), created shut as the
# upper garden begins and set to device position 1 1 s after the boss is dead (the 56578 reference
# notes' value and timing). The order of the placements, their tasks, the clouds that lower the
# cyclops, the second goblin wave and the hydra (the cloud places, the pilot drops the squad, the
# cloud goes when the drop is done) and the fall-back of the overlook hobgoblins are the 56578
# reference notes', not the capture's. Not written: the announce sequence, the kill volumes and
# nav points.

@activity_bundle("enc_uppergarden_m07")
bool placed_sq_overlook_hobgoblin = false
bool placed_sq_overlook_goblin = false
bool placed_sq_landing_harpy_a = false
bool placed_sq_landing_harpy_b = false
bool placed_sq_landing_harpy_c = false
bool placed_sq_cloud_gulch_cyclops = false
bool placed_sq_gulch_cyclops = false
bool placed_sq_cloud_gulch = false
bool placed_sq_gulch_goblin_a_a = false
bool placed_sq_gulch_goblin_a_b = false
bool placed_sq_gulch_goblin_b_a = false
bool placed_sq_pit_goblin_a = false
bool placed_sq_pit_goblin_b = false
bool placed_sq_cloud_boss = false
bool placed_sq_boss = false
bool placed_sq_pit_goblin_c = false
bool pit_door_done = false
bool placed_sq_stair_goblin = false
bool placed_sq_stair_hobgoblin_a = false
bool placed_sq_stair_hobgoblin_b = false
bool placed_sq_bottom_minotaur = false
bool placed_sq_bottom_harpy_a = false
bool placed_sq_bottom_harpy_b = false
object o_door_lowergarden
trigger_volume tv_gulch
player_trigger pt_gulch bind(tv_gulch)
trigger_volume tv_pit
player_trigger pt_pit bind(tv_pit)
trigger_volume tv_stair
player_trigger pt_stair bind(tv_stair)
trigger_volume tv_bottom
player_trigger pt_bottom bind(tv_bottom)
objective obj_uppergarden_m07
squad sq_overlook_hobgoblin
squad sq_overlook_goblin
squad sq_landing_harpy_a
squad sq_landing_harpy_b
squad sq_landing_harpy_c
squad sq_gulch_cyclops
squad sq_gulch_minotaur
squad sq_gulch_goblin_a_a
squad sq_gulch_goblin_a_b
squad sq_gulch_goblin_b_a
squad sq_pit_hobgoblin_a
squad sq_pit_hobgoblin_b
squad sq_boss
squad sq_pit_goblin_a
squad sq_pit_goblin_b
squad sq_pit_goblin_c
squad sq_stair_goblin
squad sq_stair_hobgoblin_a
squad sq_stair_hobgoblin_b
squad sq_bottom_minotaur
squad sq_bottom_harpy_a
squad sq_bottom_harpy_b
squad sq_cloud_boss
squad sq_cloud_gulch
squad sq_cloud_gulch_cyclops
squad_member sq_cloud_boss__pilot
squad_member sq_cloud_gulch__pilot
squad_member sq_cloud_gulch_cyclops__pilot
act_mars_m07_lowergarden_squadwait cw_0
act_mars_m07_lowergarden_squadwait cw_1
sequence seq_vex_announce  # recorded sequences
encounter_handle bundle_e44359c7  # recorded sequences

# The wait on a squad (ours, see act_mars_m07_lowergarden_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_gulch_cyclops:
        cw_0.mark()
    if sq == sq_boss:
        cw_1.mark()
    pass

def squad_gone(sq):
    if sq == sq_gulch_cyclops:
        return cw_0.gone(sq_gulch_cyclops, "sq_gulch_cyclops", false, "")
    if sq == sq_boss:
        return cw_1.gone(sq_boss, "sq_boss", true, "a boss")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_gulch_cyclops, "sq_gulch_cyclops", false, "") or held
        held = cw_1.observe(sq_boss, "sq_boss", true, "a boss") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m07_lowergarden: no squad report from the game yet in this world: waits hold")
        if cw_0.pending():
            if idle_after([sq_gulch_cyclops, sq_boss], []) > 0:
                cw_0.give_up("sq_gulch_cyclops", sq_gulch_cyclops, true)
            elif (cw_0.met(sq_gulch_cyclops)) and fight_quiet([sq_gulch_cyclops, sq_boss]):
                cw_0.leave_out("sq_gulch_cyclops", sq_gulch_cyclops)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_gulch_cyclops:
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
    if sq == sq_gulch_cyclops:
        return cw_0.still_for()
    if sq == sq_boss:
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

# the same with the shorter time a squad the client never reported gets
def fight_quiet(squads):
    for sq in squads:
        v = squad_still(sq)
        if v >= 0 and v < 60:
            return false
    return true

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

# Waits until a squad is down by n of its size (ours: counted only once the client reported it alive; one it has not shown in 60 s, while it
# reports others, is not waited on).
def wait_thinned(sq, size, n):
    sleep_until(sq.was_reported_alive() or sq.reports_flowing(), 0.5)
    sleep_until_timeout(sq.was_reported_alive(), 60)
    if sq.was_reported_alive():
        sleep_until(sq.alive_count() <= size - n)

# The upper garden as lanes of beats (see beats.mjs; tasks, triggers and gaps are the 56578 reference notes' values). A cloud lowers the squads it brings
# (the drop is a squad's placement) and leaves. The door to the lower garden shuts at the start.
# The stairs and the bottom lie behind the pit (read from the names and the recorded order of their squads).
def past_pit():
    return pt_stair.is_triggered() or pt_bottom.is_triggered()

def begin_upper():
    o_door_lowergarden.create()
    for sq in [sq_overlook_hobgoblin, sq_overlook_goblin, sq_landing_harpy_a, sq_landing_harpy_b, sq_landing_harpy_c, sq_gulch_cyclops, sq_gulch_minotaur, sq_gulch_goblin_a_a, sq_gulch_goblin_a_b, sq_gulch_goblin_b_a, sq_pit_hobgoblin_a, sq_pit_hobgoblin_b, sq_boss, sq_pit_goblin_a, sq_pit_goblin_b, sq_pit_goblin_c, sq_stair_goblin, sq_stair_hobgoblin_a, sq_stair_hobgoblin_b, sq_bottom_minotaur, sq_bottom_harpy_a, sq_bottom_harpy_b, sq_cloud_boss, sq_cloud_gulch, sq_cloud_gulch_cyclops]:
        sq.set_objective(obj_uppergarden_m07)
    sq_overlook_hobgoblin.set_task("0x63C285F2")
    sq_overlook_hobgoblin.place()
    placed_sq_overlook_hobgoblin = true
    sq_overlook_goblin.set_task("0x2F9FD614")
    sq_overlook_goblin.place()
    placed_sq_overlook_goblin = true
    sq_landing_harpy_a.set_task("0x79D3D3CE")
    sq_landing_harpy_a.place()
    placed_sq_landing_harpy_a = true
    sq_landing_harpy_b.set_task("0x79D3D3CE")
    sq_landing_harpy_b.place()
    placed_sq_landing_harpy_b = true
    sq_landing_harpy_c.set_task("0x79D3D3CE")
    sq_landing_harpy_c.place()
    placed_sq_landing_harpy_c = true
    lane_overlook.wake()
    lane_gulch.wake()
    lane_pit.wake()
    lane_descent.wake()

script lane_overlook():
    sleep_until(placed_sq_overlook_hobgoblin)
    wait_thinned(sq_overlook_hobgoblin, 2, 1)
    sleep(1)
    sq_overlook_goblin.set_task("0x2F9FD614")

script lane_gulch():
    pt_gulch.reset()
    sleep_until(pt_gulch.is_triggered())
    sleep(1)
    sq_cloud_gulch_cyclops.place()
    placed_sq_cloud_gulch_cyclops = true
    sq_cloud_gulch_cyclops__pilot.drop_squad(sq_gulch_cyclops)
    sleep_until(not sq_cloud_gulch_cyclops__pilot.is_dropping())
    placed_sq_gulch_cyclops = true
    sq_cloud_gulch_cyclops.remove()
    sq_cloud_gulch.place()
    placed_sq_cloud_gulch = true
    sq_gulch_goblin_a_a.set_task("0x5BE4444B")
    sq_cloud_gulch__pilot.drop_squad(sq_gulch_goblin_a_a)
    sleep_until(not sq_cloud_gulch__pilot.is_dropping())
    placed_sq_gulch_goblin_a_a = true
    sq_gulch_goblin_a_b.set_task("0x4FE0C811")
    sq_cloud_gulch__pilot.drop_squad(sq_gulch_goblin_a_b)
    sleep_until(not sq_cloud_gulch__pilot.is_dropping())
    placed_sq_gulch_goblin_a_b = true
    sleep_until(placed_sq_gulch_cyclops and squads_dead([sq_gulch_cyclops], []))
    sleep(4)
    sq_gulch_goblin_b_a.set_task("0x5BE4444B")
    sq_cloud_gulch__pilot.drop_squad(sq_gulch_goblin_b_a)
    sleep_until(not sq_cloud_gulch__pilot.is_dropping())
    placed_sq_gulch_goblin_b_a = true
    sleep(2)
    sq_gulch_goblin_a_a.set_task("0x4FE0C811")
    sq_cloud_gulch.remove()
    sleep(1)
    sq_gulch_goblin_b_a.set_task("0x4FE0C811")

script lane_pit():
    pt_pit.reset()
    sleep_until(pt_pit.is_triggered())
    sleep(1)
    sq_pit_goblin_a.set_task("boss")
    sq_pit_goblin_a.place()
    placed_sq_pit_goblin_a = true
    sq_pit_goblin_b.set_task("boss")
    sq_pit_goblin_b.place()
    placed_sq_pit_goblin_b = true
    sleep(2)
    sq_cloud_boss.place()
    placed_sq_cloud_boss = true
    sq_boss.set_task("0xA86C1F90")
    sq_cloud_boss__pilot.drop_squad(sq_boss)
    sleep_until(not sq_cloud_boss__pilot.is_dropping())
    placed_sq_boss = true
    sq_cloud_boss.remove()
    sleep(3)
    sq_pit_goblin_c.set_task("boss")
    sq_pit_goblin_c.place()
    placed_sq_pit_goblin_c = true
    sleep_until(hydra_down())
    sleep(1)
    o_door_lowergarden.set_device_position(1)
    sleep(3)
    pit_door_done = true

script lane_descent():
    pt_stair.reset()
    pt_bottom.reset()
    sleep_until(pt_stair.is_triggered())
    sleep(1)
    sq_stair_goblin.set_task("0x42775CC8")
    sq_stair_goblin.place()
    placed_sq_stair_goblin = true
    sq_stair_hobgoblin_a.set_task("0x3576FE3E")
    sq_stair_hobgoblin_a.place()
    placed_sq_stair_hobgoblin_a = true
    sq_stair_hobgoblin_b.set_task("0x3576FE3E")
    sq_stair_hobgoblin_b.place()
    placed_sq_stair_hobgoblin_b = true
    sleep_until(pt_bottom.is_triggered())
    sleep(1)
    sq_bottom_minotaur.set_task("0x4566D60C")
    sq_bottom_minotaur.place()
    placed_sq_bottom_minotaur = true
    sq_bottom_harpy_a.set_task("0x24A8D618")
    sq_bottom_harpy_a.place()
    placed_sq_bottom_harpy_a = true
    sq_bottom_harpy_b.set_task("0x24A8D618")
    sq_bottom_harpy_b.place()
    placed_sq_bottom_harpy_b = true

def hydra_down():
    return placed_sq_boss and squads_dead([sq_boss], [])

def upper_cleared():
    return pit_door_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_overlook_hobgoblin.area_entered()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_pit_goblin_c.was_reported_alive())
    seq_vex_announce.cue_start()

@startup()
script seq_cue_2():
    sleep_until(o_door_lowergarden.get_device_position() == 1)
    sleep(2.8)
    bundle_e44359c7.seq_dialog_lowergarden_arena.cue_start()
    bundle_e44359c7.seq_dialog_uppergarden_kill_complete.cue_start()

@startup()
script seq_cue_3():
    sleep_until(o_door_lowergarden.get_device_position() == 1)
    bundle_e44359c7.seq_music_garden_ambience.cue_mask(1)
    bundle_e44359c7.seq_music_garden_ambience.cue_start()
    bundle_e44359c7.seq_dialog_uppergarden_kill.cue_stop()
    bundle_e44359c7.seq_music_garden.cue_stop()

@startup()
script seq_cue_4():
    sleep_until(sq_pit_goblin_c.was_reported_alive())
    sleep(7)
    seq_vex_announce.cue_stop()

@startup()
script seq_cue_5():
    sleep_until(sq_landing_harpy_b.was_reported_alive())
    sleep_until(sq_landing_harpy_b.alive_count() == 0)
    bundle_e44359c7.seq_music_garden.cue_mask(15)
# end of recorded sequences

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m05_warbase\act_mars_m05_warbase\enc_warbase_m05.es
#
# The warbase: the bundle enc_warbase_m05 (slice set 224). Written: the squads one run of the live
# capture shows activate, in that order (the bridge, the last line and the dropship; the last
# line's top squad and the second bridge squads; the two pre-boss squads; the boss intro, the
# boss, its reinforcement, the second dropship, the first boss wave, the first dropship and the
# second boss wave) and the triggers (pt_hardpoint, pt_bridge_spawn, pt_bridge_spawn_close,
# pt_preboss, pt_boss, pt_bridge_approach, pt_legionary_sq2, pt_phalanx_trench, each behind a
# volume; the others are declared and not waited on; pt_bubble has no volume of its own name in
# this bundle and is not written). Which trigger starts which group is read from the names (ours).
# Not written: the invulnerability hop-on (ho_ultra_invuln), the squads that never changed in that
# run, the key prefab's objects, the boss arena volume, the squad groups, the control points and
# the sequences.

@activity_bundle("enc_warbase_m05")
bool bridge_done = false
bool boss_done = false
bool placed_sq_bridge_a_a = false
bool placed_sq_bridge_b_a = false
bool placed_sq_lastline = false
bool placed_sq_dropship = false
bool placed_sq_bridge_a_b = false
bool placed_sq_lastline_top_a = false
bool placed_sq_bridge_b_b = false
bool placed_sq_bridge_b_c = false
bool placed_sq_preboss1 = false
bool placed_sq_preboss2 = false
bool placed_sq_boss_intro = false
bool placed_sq_boss = false
bool placed_sq_boss_reinforce = false
bool placed_sq_boss_wave_a = false
bool placed_sq_dropship_c2 = false
bool placed_sq_boss_wave_b = false
bool placed_sq_dropship_c1 = false
trigger_volume tv_hardpoint
player_trigger pt_hardpoint bind(tv_hardpoint)
trigger_volume tv_bridge_spawn
player_trigger pt_bridge_spawn bind(tv_bridge_spawn)
trigger_volume tv_bridge_spawn_close
player_trigger pt_bridge_spawn_close bind(tv_bridge_spawn_close)
trigger_volume tv_preboss
player_trigger pt_preboss bind(tv_preboss)
trigger_volume tv_boss
player_trigger pt_boss bind(tv_boss)
trigger_volume tv_bridge_approach
player_trigger pt_bridge_approach bind(tv_bridge_approach)
trigger_volume tv_legionary_sq2
player_trigger pt_legionary_sq2 bind(tv_legionary_sq2)
trigger_volume tv_phalanx_trench
player_trigger pt_phalanx_trench bind(tv_phalanx_trench)
objective obj_warbase_ch3
squad sq_bridge_a_a
squad sq_bridge_b_a
squad sq_lastline
squad sq_dropship
squad sq_lastline_top_a
squad sq_bridge_a_b
squad sq_bridge_b_b
squad sq_bridge_b_c
squad sq_preboss1
squad sq_preboss2
squad sq_boss_intro
squad sq_boss
squad sq_boss_reinforce
squad sq_dropship_c2
squad sq_boss_wave_a
squad sq_dropship_c1
squad sq_boss_wave_b
act_mars_m05_warbase_squadwait cw_0
act_mars_m05_warbase_squadwait cw_1
act_mars_m05_warbase_squadwait cw_2
act_mars_m05_warbase_squadwait cw_3
act_mars_m05_warbase_squadwait cw_4
act_mars_m05_warbase_squadwait cw_5
act_mars_m05_warbase_squadwait cw_6
act_mars_m05_warbase_squadwait cw_7
act_mars_m05_warbase_squadwait cw_8

# The wait on a squad (ours, see act_mars_m05_warbase_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
act_mars_m05_warbase_rec_specops_warbase_key specops_warbase_key
encounter_handle bundle_3d68033c  # recorded sequences
def carry_mark(sq):
    if sq == sq_bridge_a_a:
        cw_0.mark()
    if sq == sq_bridge_b_a:
        cw_1.mark()
    if sq == sq_lastline:
        cw_2.mark()
    if sq == sq_dropship:
        cw_3.mark()
    if sq == sq_lastline_top_a:
        cw_4.mark()
    if sq == sq_bridge_a_b:
        cw_5.mark()
    if sq == sq_bridge_b_b:
        cw_6.mark()
    if sq == sq_bridge_b_c:
        cw_7.mark()
    if sq == sq_boss:
        cw_8.mark()
    pass

def squad_gone(sq):
    if sq == sq_bridge_a_a:
        return cw_0.gone(sq_bridge_a_a, "sq_bridge_a_a", false, "")
    if sq == sq_bridge_b_a:
        return cw_1.gone(sq_bridge_b_a, "sq_bridge_b_a", false, "")
    if sq == sq_lastline:
        return cw_2.gone(sq_lastline, "sq_lastline", false, "")
    if sq == sq_dropship:
        return cw_3.skip("sq_dropship")
    if sq == sq_lastline_top_a:
        return cw_4.gone(sq_lastline_top_a, "sq_lastline_top_a", false, "")
    if sq == sq_bridge_a_b:
        return cw_5.gone(sq_bridge_a_b, "sq_bridge_a_b", false, "")
    if sq == sq_bridge_b_b:
        return cw_6.gone(sq_bridge_b_b, "sq_bridge_b_b", false, "")
    if sq == sq_bridge_b_c:
        return cw_7.gone(sq_bridge_b_c, "sq_bridge_b_c", false, "")
    if sq == sq_boss:
        return cw_8.gone(sq_boss, "sq_boss", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_bridge_a_a, "sq_bridge_a_a", false, "") or held
        held = cw_1.observe(sq_bridge_b_a, "sq_bridge_b_a", false, "") or held
        held = cw_2.observe(sq_lastline, "sq_lastline", false, "") or held
        held = cw_4.observe(sq_lastline_top_a, "sq_lastline_top_a", false, "") or held
        held = cw_5.observe(sq_bridge_a_b, "sq_bridge_a_b", false, "") or held
        held = cw_6.observe(sq_bridge_b_b, "sq_bridge_b_b", false, "") or held
        held = cw_7.observe(sq_bridge_b_c, "sq_bridge_b_c", false, "") or held
        held = cw_8.observe(sq_boss, "sq_boss", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m05_warbase: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending():
            if idle_after([sq_bridge_a_a, sq_bridge_b_a, sq_lastline, sq_lastline_top_a, sq_bridge_a_b, sq_bridge_b_b, sq_bridge_b_c, sq_boss], []) > 0:
                cw_0.give_up("sq_bridge_a_a", sq_bridge_a_a, false)
                cw_1.give_up("sq_bridge_b_a", sq_bridge_b_a, true)
                cw_2.give_up("sq_lastline", sq_lastline, false)
                cw_4.give_up("sq_lastline_top_a", sq_lastline_top_a, true)
                cw_5.give_up("sq_bridge_a_b", sq_bridge_a_b, false)
                cw_6.give_up("sq_bridge_b_b", sq_bridge_b_b, true)
                cw_7.give_up("sq_bridge_b_c", sq_bridge_b_c, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_bridge_b_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_lastline_top_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bridge_b_b:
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
    if sq == sq_bridge_a_a:
        return cw_0.still_for()
    if sq == sq_bridge_b_a:
        return cw_1.still_for()
    if sq == sq_lastline:
        return cw_2.still_for()
    if sq == sq_lastline_top_a:
        return cw_4.still_for()
    if sq == sq_bridge_a_b:
        return cw_5.still_for()
    if sq == sq_bridge_b_b:
        return cw_6.still_for()
    if sq == sq_bridge_b_c:
        return cw_7.still_for()
    if sq == sq_boss:
        return cw_8.still_for()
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

# the squads of the bundle are pointed at its objective; the bridge's front squads come when the party is close to the bridge
def begin_bridge():
    for sq in [sq_bridge_a_a, sq_bridge_b_a, sq_lastline, sq_dropship, sq_lastline_top_a, sq_bridge_a_b, sq_bridge_b_b, sq_bridge_b_c, sq_preboss1, sq_preboss2, sq_boss_intro, sq_boss, sq_boss_reinforce, sq_dropship_c2, sq_boss_wave_a, sq_dropship_c1, sq_boss_wave_b]:
        sq.set_objective(obj_warbase_ch3)
    lane_front.wake()
    lane_rear.wake()
    lane_preboss.wake()

# The bridge as lanes of beats (see beats.mjs; the 56578 reference notes' tasks, triggers and gaps; the dropship is only placed, its flight is not written).
script lane_front():
    pt_bridge_spawn_close.reset()
    sleep_until(pt_bridge_spawn_close.is_triggered())
    sleep(1)
    sq_bridge_a_a.set_task("0xAA177D62")
    carry_mark(sq_bridge_a_a)
    sq_bridge_a_a.place()
    placed_sq_bridge_a_a = true
    sq_bridge_b_a.set_task("0xAA177D61")
    carry_mark(sq_bridge_b_a)
    sq_bridge_b_a.place()
    placed_sq_bridge_b_a = true
    sq_lastline.set_task("0x14D4C3BE")
    carry_mark(sq_lastline)
    sq_lastline.place()
    placed_sq_lastline = true
    carry_mark(sq_dropship)
    sq_dropship.place()
    placed_sq_dropship = true
    sleep(2)
    sleep_until(placed_sq_bridge_a_a and squads_dead([sq_bridge_a_a], []))
    sleep(2)
    sq_bridge_a_b.set_task("0xAA177D62")
    carry_mark(sq_bridge_a_b)
    sq_bridge_a_b.place()
    placed_sq_bridge_a_b = true
    sleep(1)
    sq_lastline_top_a.set_task("0x4970B3CA")
    carry_mark(sq_lastline_top_a)
    sq_lastline_top_a.place()
    placed_sq_lastline_top_a = true
    sleep_until(placed_sq_bridge_a_a and squads_dead([sq_bridge_a_a], []) and placed_sq_bridge_b_a and squads_dead([sq_bridge_b_a], []) and placed_sq_lastline and squads_dead([sq_lastline], []) and placed_sq_dropship and squads_dead([sq_dropship], []) and placed_sq_lastline_top_a and squads_dead([sq_lastline_top_a], []) and placed_sq_bridge_a_b and squads_dead([sq_bridge_a_b], []) and placed_sq_bridge_b_b and squads_dead([sq_bridge_b_b], []) and placed_sq_bridge_b_c and squads_dead([sq_bridge_b_c], []))
    bridge_done = true

script lane_rear():
    sleep_until(pt_bridge_spawn_close.is_triggered())
    sleep(3)
    sleep_until(placed_sq_bridge_b_a and squads_dead([sq_bridge_b_a], []))
    sq_bridge_b_b.set_task("0xAA177D61")
    carry_mark(sq_bridge_b_b)
    sq_bridge_b_b.place()
    placed_sq_bridge_b_b = true
    sleep(2)
    sleep_until(placed_sq_bridge_b_b and squads_dead([sq_bridge_b_b], []))
    sleep(1)
    sq_bridge_b_c.set_task("0xAA177D61")
    carry_mark(sq_bridge_b_c)
    sq_bridge_b_c.place()
    placed_sq_bridge_b_c = true

script lane_preboss():
    pt_preboss.reset()
    sleep_until(pt_preboss.is_triggered())
    sleep(1.4)
    sq_preboss1.set_task("0x9AFB7BE3")
    sq_preboss1.place()
    placed_sq_preboss1 = true
    sq_preboss2.set_task("0x9AFB7BE3")
    sq_preboss2.place()
    placed_sq_preboss2 = true

def bridge_cleared():
    return bridge_done

# The boss comes about 40 s after the first button, once the key's own show has run (its objects are not written, so the wait stands for them); the intro
# squad, the boss and its reinforcement 5 s later, then the two dropships with the waves they carry (the waves and the reinforcement are the capture's).
def begin_boss():
    lane_boss.wake()

script lane_boss():
    sleep(39.7)
    sq_boss_intro.place()
    placed_sq_boss_intro = true
    sleep(5)
    carry_mark(sq_boss)
    sq_boss.place()
    placed_sq_boss = true
    sq_boss_reinforce.place()
    placed_sq_boss_reinforce = true
    sleep(10)
    sq_boss_wave_a.place()
    placed_sq_boss_wave_a = true
    sq_dropship_c2.place()
    placed_sq_dropship_c2 = true
    sleep(3)
    sq_boss_wave_b.place()
    placed_sq_boss_wave_b = true
    sq_dropship_c1.place()
    placed_sq_dropship_c1 = true
    sleep_until(placed_sq_boss and squads_dead([sq_boss], []))
    boss_done = true

def boss_cleared():
    return boss_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_bridge_a_a.area_entered()

# recorded opening orders: the rows and that the original opens them are recorded; the moment (this start) is ours
def open_recorded_8():
    specops_warbase_key.o_minotaur_eye.create()
    specops_warbase_key.o_minotaur_eye.set_device_position(0.9)

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_preboss2.was_reported_alive())
    sleep_until(sq_preboss2.alive_count() == 0)
    sleep(3)
    bundle_3d68033c.seq_d_o3_s07.cue_start()

@startup()
script seq_cue_2():
    sleep_until(sq_preboss2.was_reported_alive())
    sleep_until(sq_preboss2.alive_count() == 0)
    sleep(1.3)
    bundle_3d68033c.seq_music_warbase.cue_mask(1)
    bundle_3d68033c.seq_music_warbase.cue_start()
# end of recorded sequences

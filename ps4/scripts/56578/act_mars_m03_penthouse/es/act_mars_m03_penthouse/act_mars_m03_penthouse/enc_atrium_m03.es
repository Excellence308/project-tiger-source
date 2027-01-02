# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m03_penthouse\act_mars_m03_penthouse\enc_atrium_m03.es
#
# The office and atrium: the encounter of phase_m03_atrium_goto and phase_m03_atrium, in the
# bundle enc_atrium_m03 (slice set 0). Six office Cabal squads, the atrium's lower Cabal and Vex
# squads (with the Vex clouds and a minotaur) and its upper Cabal squads (with a centurion).
# Authored from the row names; the order, and which squads come at which volume, are ours (the
# rows say neither). Not written: the dummy doors (objects), the squad groups (the rows list no
# children), the third office volume (pt_office_third), the atrium's landing, balcony and up
# volumes and the encounter's AI objectives.

@activity_bundle("enc_atrium_m03")
bool office_done = false
bool atrium_done = false
bool placed_sq_office_cabal_support1 = false
bool placed_sq_office_cabal_support2 = false
bool placed_sq_office_cabal_support3 = false
bool placed_sq_office_cabal_support5 = false
bool placed_sq_atrium_dn_cabal_support1 = false
bool placed_sq_atrium_dn_cabal_support3 = false
bool placed_sq_atrium_dn_cabal_support4 = false
bool placed_sq_atrium_dn_vex_cloud1 = false
bool placed_sq_atrium_dn_vex_anchor1 = false
bool placed_sq_atrium_dn_vex_support2 = false
bool placed_sq_atrium_dn_vex_cloud2 = false
bool placed_sq_atrium_dn_vex_support1 = false
bool placed_sq_atrium_up_cabal_support1 = false
bool placed_sq_atrium_up_cabal_support2 = false
bool placed_sq_atrium_up_cabal_support3 = false
bool placed_sq_atrium_up_cabal_anchor1 = false
trigger_volume tv_office_entry
player_trigger pt_office_entry bind(tv_office_entry)
trigger_volume tv_office_third
player_trigger pt_office_third bind(tv_office_third)
trigger_volume tv_office_exit
player_trigger pt_office_exit bind(tv_office_exit)
trigger_volume tv_atrium_entry
player_trigger pt_atrium_entry bind(tv_atrium_entry)
trigger_volume tv_atrium_mid
player_trigger pt_atrium_mid bind(tv_atrium_mid)
trigger_volume tv_atrium_up
player_trigger pt_atrium_up bind(tv_atrium_up)
objective obj_atrium_m03_office
objective obj_atrium_m03_atrium
squad sq_office_cabal_support1
squad sq_office_cabal_support2
squad sq_office_cabal_support3
squad sq_office_cabal_support4
squad sq_office_cabal_support5
squad sq_office_cabal_support6
squad sq_atrium_dn_cabal_support1
squad sq_atrium_dn_cabal_support2
squad sq_atrium_dn_cabal_support3
squad sq_atrium_dn_cabal_support4
squad sq_atrium_dn_vex_cloud1
squad sq_atrium_dn_vex_cloud2
squad sq_atrium_dn_vex_anchor1
squad sq_atrium_dn_vex_support1
squad sq_atrium_dn_vex_support2
squad sq_atrium_up_cabal_anchor1
squad sq_atrium_up_cabal_support1
squad sq_atrium_up_cabal_support2
squad sq_atrium_up_cabal_support3
squad_member sq_atrium_dn_vex_cloud1__vex_cloud
squad_member sq_atrium_dn_vex_cloud2__vex_cloud
squad_member sq_atrium_up_cabal_anchor1__centurion
object o_dummy_door_low
object o_dummy_up_ele_door_ne
object o_dummy_up_ele_door_nw
object o_dummy_up_ele_door_se
object o_dummy_up_ele_door_sw
object o_dummy_dn_ele_door_sw
object o_dummy_dn_ele_door_ne
object o_dummy_dn_ele_door_nw
object o_dummy_dn_ele_door_se
object o_dummy_door_atrium_to_dt_portal
act_mars_m03_penthouse_squadwait cw_0
act_mars_m03_penthouse_squadwait cw_1
act_mars_m03_penthouse_squadwait cw_2
act_mars_m03_penthouse_squadwait cw_3
encounter_handle bundle_c588d132  # recorded sequences

# The wait on a squad (ours, see act_mars_m03_penthouse_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_office_cabal_support3:
        cw_0.mark()
    if sq == sq_atrium_dn_cabal_support3:
        cw_1.mark()
    if sq == sq_atrium_dn_vex_support1:
        cw_2.mark()
    if sq == sq_atrium_up_cabal_anchor1:
        cw_3.mark()
    pass

def squad_gone(sq):
    if sq == sq_office_cabal_support3:
        return cw_0.gone(sq_office_cabal_support3, "sq_office_cabal_support3", false, "")
    if sq == sq_atrium_dn_cabal_support3:
        return cw_1.gone(sq_atrium_dn_cabal_support3, "sq_atrium_dn_cabal_support3", false, "")
    if sq == sq_atrium_dn_vex_support1:
        return cw_2.gone(sq_atrium_dn_vex_support1, "sq_atrium_dn_vex_support1", false, "")
    if sq == sq_atrium_up_cabal_anchor1:
        return cw_3.gone(sq_atrium_up_cabal_anchor1, "sq_atrium_up_cabal_anchor1", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_office_cabal_support3, "sq_office_cabal_support3", false, "") or held
        held = cw_1.observe(sq_atrium_dn_cabal_support3, "sq_atrium_dn_cabal_support3", false, "") or held
        held = cw_2.observe(sq_atrium_dn_vex_support1, "sq_atrium_dn_vex_support1", false, "") or held
        held = cw_3.observe(sq_atrium_up_cabal_anchor1, "sq_atrium_up_cabal_anchor1", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m03_penthouse: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending():
            if idle_after([sq_office_cabal_support3, sq_atrium_dn_cabal_support3, sq_atrium_dn_vex_support1, sq_atrium_up_cabal_anchor1], []) > 0:
                cw_0.give_up("sq_office_cabal_support3", sq_office_cabal_support3, true)
                cw_1.give_up("sq_atrium_dn_cabal_support3", sq_atrium_dn_cabal_support3, true)
                cw_2.give_up("sq_atrium_dn_vex_support1", sq_atrium_dn_vex_support1, true)
                cw_3.give_up("sq_atrium_up_cabal_anchor1", sq_atrium_up_cabal_anchor1, true)
            elif (cw_0.met(sq_office_cabal_support3) or cw_1.met(sq_atrium_dn_cabal_support3) or cw_2.met(sq_atrium_dn_vex_support1) or cw_3.met(sq_atrium_up_cabal_anchor1)) and fight_quiet([sq_office_cabal_support3, sq_atrium_dn_cabal_support3, sq_atrium_dn_vex_support1, sq_atrium_up_cabal_anchor1]):
                cw_0.leave_out("sq_office_cabal_support3", sq_office_cabal_support3)
                cw_1.leave_out("sq_atrium_dn_cabal_support3", sq_atrium_dn_cabal_support3)
                cw_2.leave_out("sq_atrium_dn_vex_support1", sq_atrium_dn_vex_support1)
                cw_3.leave_out("sq_atrium_up_cabal_anchor1", sq_atrium_up_cabal_anchor1)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_office_cabal_support3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atrium_dn_cabal_support3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atrium_dn_vex_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atrium_up_cabal_anchor1:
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
    if sq == sq_office_cabal_support3:
        return cw_0.still_for()
    if sq == sq_atrium_dn_cabal_support3:
        return cw_1.still_for()
    if sq == sq_atrium_dn_vex_support1:
        return cw_2.still_for()
    if sq == sq_atrium_up_cabal_anchor1:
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

# The office and the atrium as lanes of beats (see beats.mjs): the squads, tasks, triggers and gaps are the values of the reference notes of the 2014 build (v41375, not
# 56578: that build's folder holds only its header; the task hashes are rows of this build's objectives). The doors of the lift shafts and the portal start
# open or shut by the table below, the first two office squads are out at once, the others at their triggers.
def begin_office():
    for sq in [sq_office_cabal_support1, sq_office_cabal_support2, sq_office_cabal_support3, sq_office_cabal_support5]:
        sq.set_objective(obj_atrium_m03_office)
    o_dummy_door_low.set_device_position(1)
    o_dummy_up_ele_door_ne.create()
    o_dummy_up_ele_door_ne.set_device_position(0)
    o_dummy_up_ele_door_nw.create()
    o_dummy_up_ele_door_nw.set_device_position(0)
    o_dummy_up_ele_door_se.set_device_position(1)
    o_dummy_up_ele_door_sw.create()
    o_dummy_up_ele_door_sw.set_device_position(0)
    o_dummy_dn_ele_door_sw.set_device_position(1)
    o_dummy_dn_ele_door_ne.set_device_position(1)
    o_dummy_dn_ele_door_nw.set_device_position(1)
    o_dummy_dn_ele_door_se.set_device_position(1)
    o_dummy_door_atrium_to_dt_portal.create()
    o_dummy_door_atrium_to_dt_portal.set_device_position(0)
    sq_office_cabal_support1.set_task("0x2A038087")
    sq_office_cabal_support1.place()
    placed_sq_office_cabal_support1 = true
    sq_office_cabal_support2.set_task("0xA176E21B")
    sq_office_cabal_support2.place()
    placed_sq_office_cabal_support2 = true
    lane_office_late.wake()
    lane_office_far.wake()
    lane_office_lead.wake()
    lane_office_trail.wake()

script lane_office_late():
    pt_office_entry.reset()
    sleep_until(pt_office_entry.is_triggered())
    sleep(1)
    sq_office_cabal_support3.set_task("0x2A038084")
    carry_mark(sq_office_cabal_support3)
    sq_office_cabal_support3.place()
    placed_sq_office_cabal_support3 = true
    sleep_until(placed_sq_office_cabal_support3)
    wait_thinned(sq_office_cabal_support3, 2, 1)
    sq_office_cabal_support3.set_task("0xF26797C2")
    sleep_until(placed_sq_office_cabal_support3 and squads_dead([sq_office_cabal_support3], []))
    sq_office_cabal_support3.set_task("0x7A8A82D7")

script lane_office_far():
    pt_office_third.reset()
    sleep_until(pt_office_third.is_triggered())
    sleep(1)
    sq_office_cabal_support5.set_task("0x2A038085")
    sq_office_cabal_support5.place()
    placed_sq_office_cabal_support5 = true
    sleep_until(placed_sq_office_cabal_support5)
    wait_thinned(sq_office_cabal_support5, 2, 1)
    sq_office_cabal_support5.set_task("0xD4835EF0")

script lane_office_lead():
    sleep_until(placed_sq_office_cabal_support1)
    wait_thinned(sq_office_cabal_support1, 2, 1)
    sq_office_cabal_support1.set_task("0x428AA904")

script lane_office_trail():
    sleep_until(placed_sq_office_cabal_support2)
    wait_thinned(sq_office_cabal_support2, 2, 1)
    sq_office_cabal_support1.set_task("0xE11B49CF")
    sq_office_cabal_support2.set_task("0xE11B49CF")

def begin_atrium():
    for sq in [sq_atrium_dn_cabal_support1, sq_atrium_dn_cabal_support3, sq_atrium_dn_cabal_support4, sq_atrium_dn_vex_cloud1, sq_atrium_dn_vex_cloud2, sq_atrium_dn_vex_anchor1, sq_atrium_dn_vex_support1, sq_atrium_dn_vex_support2, sq_atrium_up_cabal_anchor1, sq_atrium_up_cabal_support1, sq_atrium_up_cabal_support2, sq_atrium_up_cabal_support3]:
        sq.set_objective(obj_atrium_m03_atrium)
    lane_atrium_down.wake()
    lane_atrium_up.wake()

script lane_atrium_down():
    pt_office_exit.reset()
    pt_atrium_entry.reset()
    sleep_until(pt_office_exit.is_triggered())
    sleep(1.5)
    sq_atrium_dn_cabal_support1.set_task("0x791843AC")
    sq_atrium_dn_cabal_support1.place()
    placed_sq_atrium_dn_cabal_support1 = true
    sleep_until(pt_atrium_entry.is_triggered())
    sleep(1)
    sq_atrium_dn_cabal_support1.set_task("0x12989F93")
    sq_atrium_dn_cabal_support3.set_task("0xAC9556B9")
    carry_mark(sq_atrium_dn_cabal_support3)
    sq_atrium_dn_cabal_support3.place()
    placed_sq_atrium_dn_cabal_support3 = true
    sq_atrium_dn_cabal_support4.set_task("0xDA3FE181")
    sq_atrium_dn_cabal_support4.place()
    placed_sq_atrium_dn_cabal_support4 = true
    lane_atrium_cabal.wake()
    lane_cloud_a.wake()
    sleep(2)
    lane_cloud_b.wake()

script lane_cloud_a():
    sq_atrium_dn_vex_cloud1.place()
    placed_sq_atrium_dn_vex_cloud1 = true
    sleep(0.8)
    sq_atrium_dn_vex_anchor1.set_task("0x754B10E3")
    sq_atrium_dn_vex_cloud1__vex_cloud.drop_squad(sq_atrium_dn_vex_anchor1)
    sleep_until(not sq_atrium_dn_vex_cloud1__vex_cloud.is_dropping())
    placed_sq_atrium_dn_vex_anchor1 = true
    sq_atrium_dn_vex_support2.set_task("0xC633272D")
    sq_atrium_dn_vex_cloud1__vex_cloud.drop_squad(sq_atrium_dn_vex_support2)
    sleep_until(not sq_atrium_dn_vex_cloud1__vex_cloud.is_dropping())
    placed_sq_atrium_dn_vex_support2 = true
    sleep_until(not sq_atrium_dn_vex_cloud1__vex_cloud.is_dropping())
    lane_atrium_vex.wake()
    sleep(7)
    sq_atrium_dn_vex_cloud1.remove()

script lane_cloud_b():
    sq_atrium_dn_vex_cloud2.place()
    placed_sq_atrium_dn_vex_cloud2 = true
    sleep(0.8)
    sq_atrium_dn_vex_support1.set_task("0xDCB4F965")
    sq_atrium_dn_vex_cloud2__vex_cloud.drop_squad(sq_atrium_dn_vex_support1)
    sleep_until(not sq_atrium_dn_vex_cloud2__vex_cloud.is_dropping())
    placed_sq_atrium_dn_vex_support1 = true
    sleep_until(not sq_atrium_dn_vex_cloud2__vex_cloud.is_dropping())
    sleep(6.3)
    sq_atrium_dn_vex_cloud2.remove()

script lane_atrium_cabal():
    sleep_until(placed_sq_atrium_dn_cabal_support3)
    wait_thinned(sq_atrium_dn_cabal_support3, 2, 1)
    sq_atrium_dn_cabal_support3.set_task("0xFF6FAE77")
    sleep_until(placed_sq_atrium_dn_cabal_support3 and squads_dead([sq_atrium_dn_cabal_support3], []))
    sq_atrium_dn_cabal_support3.set_task("0x077DFD1A")
    sq_atrium_dn_cabal_support4.set_task("0x077DFD1A")

script lane_atrium_vex():
    sleep_until(placed_sq_atrium_dn_vex_support1)
    wait_thinned(sq_atrium_dn_vex_support1, 3, 2)
    sq_atrium_dn_vex_support1.set_task("0xE8D502DB")
    sleep_until(placed_sq_atrium_dn_vex_support1 and squads_dead([sq_atrium_dn_vex_support1], []))
    sq_atrium_dn_vex_anchor1.set_task("0xDC032616")
    sq_atrium_dn_vex_support1.set_task("0x1D2E4C56")
    sq_atrium_dn_vex_support2.set_task("0x1D2E4C56")

script lane_atrium_up():
    pt_atrium_mid.reset()
    pt_atrium_up.reset()
    sleep_until(pt_atrium_mid.is_triggered())
    sleep(0.7)
    sq_atrium_up_cabal_support1.set_task("0x29AEF815")
    sq_atrium_up_cabal_support1.place()
    placed_sq_atrium_up_cabal_support1 = true
    sq_atrium_up_cabal_support2.set_task("0x29AEF816")
    sq_atrium_up_cabal_support2.place()
    placed_sq_atrium_up_cabal_support2 = true
    sq_atrium_up_cabal_support3.set_task("0x29AEF816")
    sq_atrium_up_cabal_support3.place()
    placed_sq_atrium_up_cabal_support3 = true
    sleep_until(pt_atrium_up.is_triggered())
    sleep(1)
    sq_atrium_up_cabal_anchor1.set_task("0x96EC5FC0")
    carry_mark(sq_atrium_up_cabal_anchor1)
    sq_atrium_up_cabal_anchor1__centurion.place()
    placed_sq_atrium_up_cabal_anchor1 = true
    sleep_until(placed_sq_atrium_up_cabal_anchor1 and squads_dead([sq_atrium_up_cabal_anchor1], []))
    sq_atrium_up_cabal_anchor1.set_task("0x1AB5EF41")

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_office_cabal_support1.area_entered()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    o_dummy_dn_ele_door_ne.create()
    o_dummy_dn_ele_door_ne.set_device_position(1)
    o_dummy_dn_ele_door_nw.create()
    o_dummy_dn_ele_door_nw.set_device_position(1)
    o_dummy_dn_ele_door_se.create()
    o_dummy_dn_ele_door_se.set_device_position(1)
    o_dummy_dn_ele_door_sw.create()
    o_dummy_dn_ele_door_sw.set_device_position(1)
    o_dummy_door_low.create()
    o_dummy_door_low.set_device_position(1)
    o_dummy_up_ele_door_se.create()
    o_dummy_up_ele_door_se.set_device_position(1)

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_atrium_dn_cabal_support1.was_reported_alive())
    sleep_until(sq_atrium_dn_cabal_support1.alive_count() == 0)
    bundle_c588d132.seq_d_atrium_vex_s01.cue_start()
# end of recorded sequences

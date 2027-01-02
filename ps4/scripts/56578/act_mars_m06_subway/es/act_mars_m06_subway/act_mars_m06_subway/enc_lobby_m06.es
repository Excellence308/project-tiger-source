# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m06_subway\act_mars_m06_subway\enc_lobby_m06.es
#
# The lobby: the bundle enc_lobby_m06 (slice set 96). Written: the south and north squads one run
# of the live capture shows activate on the entry to 96, in that order, and the seven triggers
# (pt_s_cloud_spawn, pt_s_mid_spawn, pt_s_back_spawn, pt_n_plat_spawn, pt_n_plat_entered,
# pt_n_pit_approach, pt_n_pit_mid, each behind a volume; the cloud, back, platform and
# pit-approach triggers start groups, read from the names, ours; the rest are declared and not
# waited on). Not written: the squads that never changed in that run (sq_s_cloud3 and its
# support), the clouds' members, the squad groups, the firing areas and the lobby objectives'
# encounter rows.

@activity_bundle("enc_lobby_m06")
bool placed_sq_s_cloud1 = false
bool placed_sq_s_cloud2_support2 = false
bool placed_sq_s_cloud1_support1 = false
bool placed_sq_s_cloud2 = false
bool placed_sq_s_cloud2_support1 = false
bool placed_sq_s_back_support1 = false
bool placed_sq_s_back_support2 = false
bool placed_sq_n_plat_support1 = false
bool placed_sq_n_mezz_support1 = false
bool placed_sq_n_pit_turret = false
bool placed_sq_n_cloud1 = false
bool placed_sq_n_cloud1_support1 = false
bool placed_sq_n_cloud1_support2 = false
bool placed_sq_n_cloud1_support3 = false
bool placed_sq_n_cloud2 = false
bool placed_sq_n_cloud2_support3 = false
bool placed_sq_n_cloud2_support4 = false
trigger_volume tv_s_cloud_spawn
player_trigger pt_s_cloud_spawn bind(tv_s_cloud_spawn)
trigger_volume tv_s_mid_spawn
player_trigger pt_s_mid_spawn bind(tv_s_mid_spawn)
trigger_volume tv_s_back_spawn
player_trigger pt_s_back_spawn bind(tv_s_back_spawn)
trigger_volume tv_n_plat_spawn
player_trigger pt_n_plat_spawn bind(tv_n_plat_spawn)
trigger_volume tv_n_plat_entered
player_trigger pt_n_plat_entered bind(tv_n_plat_entered)
trigger_volume tv_n_pit_approach
player_trigger pt_n_pit_approach bind(tv_n_pit_approach)
trigger_volume tv_n_pit_mid
player_trigger pt_n_pit_mid bind(tv_n_pit_mid)
objective obj_lobby_m06_s
objective obj_lobby_m06_n
squad sq_s_cloud1_support1
squad sq_s_cloud1_support2
squad sq_s_cloud2_support1
squad sq_s_cloud2_support2
squad sq_s_cloud3_support1
squad sq_s_back_support1
squad sq_s_back_support2
squad sq_s_back_support3
squad sq_n_plat_support1
squad sq_n_mezz_support1
squad sq_n_cloud1_support1
squad sq_n_cloud1_support2
squad sq_n_cloud1_support3
squad sq_n_cloud2_support1
squad sq_n_cloud2_support2
squad sq_n_cloud2_support3
squad sq_n_cloud2_support4
squad sq_n_pit_turret_support1
squad sq_s_cloud1
squad sq_s_cloud2
squad sq_n_pit_turret
squad sq_n_cloud1
squad sq_n_cloud2
squad_member sq_s_cloud1__vex_cloud
squad_member sq_s_cloud2__vex_cloud
squad_member sq_n_cloud1__vex_cloud
squad_member sq_n_cloud2__vex_cloud
act_mars_m06_subway_squadwait cw_0
act_mars_m06_subway_squadwait cw_1
act_mars_m06_subway_squadwait cw_2

# The wait on a squad (ours, see act_mars_m06_subway_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_s_back_support1:
        cw_0.mark()
    if sq == sq_s_back_support2:
        cw_1.mark()
    if sq == sq_n_cloud2:
        cw_2.mark()
    pass

def squad_gone(sq):
    if sq == sq_s_back_support1:
        return cw_0.gone(sq_s_back_support1, "sq_s_back_support1", false, "")
    if sq == sq_s_back_support2:
        return cw_1.gone(sq_s_back_support2, "sq_s_back_support2", false, "")
    if sq == sq_n_cloud2:
        return cw_2.skip("sq_n_cloud2")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_s_back_support1, "sq_s_back_support1", false, "") or held
        held = cw_1.observe(sq_s_back_support2, "sq_s_back_support2", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m06_subway: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending():
            if idle_after([sq_s_back_support1, sq_s_back_support2], []) > 0:
                cw_0.give_up("sq_s_back_support1", sq_s_back_support1, true)
                cw_1.give_up("sq_s_back_support2", sq_s_back_support2, true)
            elif (cw_0.met(sq_s_back_support1) or cw_1.met(sq_s_back_support2)) and fight_quiet([sq_s_back_support1, sq_s_back_support2]):
                cw_0.leave_out("sq_s_back_support1", sq_s_back_support1)
                cw_1.leave_out("sq_s_back_support2", sq_s_back_support2)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_s_back_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_s_back_support2:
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
    if sq == sq_s_back_support1:
        return cw_0.still_for()
    if sq == sq_s_back_support2:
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

# The lobby as lanes of beats (see beats.mjs): tasks, triggers and gaps are the 56578 reference notes' values. A cloud is placed, a second later lowers its
# squads (the drop is a squad's placement) and leaves;
def begin_south():
    for sq in [sq_s_cloud1_support1, sq_s_cloud2_support1, sq_s_cloud2_support2, sq_s_cloud3_support1, sq_s_back_support1, sq_s_back_support2]:
        sq.set_objective(obj_lobby_m06_s)
    lane_s_one.wake()
    lane_s_two.wake()
    lane_s_press.wake()
    lane_s_rear.wake()

script lane_s_one():
    pt_s_cloud_spawn.reset()
    sleep_until(pt_s_cloud_spawn.is_triggered())
    sleep(1)
    sq_s_cloud1.place()
    placed_sq_s_cloud1 = true
    sq_s_cloud2_support2.set_task("0x7860D8AB")
    sq_s_cloud2_support2.place()
    placed_sq_s_cloud2_support2 = true
    sleep(1)
    sq_s_cloud1_support1.set_task("0x2257CE64")
    sq_s_cloud1__vex_cloud.drop_squad(sq_s_cloud1_support1)
    sleep_until(not sq_s_cloud1__vex_cloud.is_dropping())
    placed_sq_s_cloud1_support1 = true
    sq_s_cloud1.remove()

script lane_s_two():
    sleep_until(pt_s_cloud_spawn.is_triggered())
    sleep(3)
    sq_s_cloud2.place()
    placed_sq_s_cloud2 = true
    sleep(1)
    sq_s_cloud2_support1.set_task("0xBCF82E06")
    sq_s_cloud2__vex_cloud.drop_squad(sq_s_cloud2_support1)
    sleep_until(not sq_s_cloud2__vex_cloud.is_dropping())
    placed_sq_s_cloud2_support1 = true
    sq_s_cloud2.remove()

script lane_s_press():
    sleep_until(placed_sq_s_cloud1_support1)
    wait_thinned(sq_s_cloud1_support1, 2, 1)
    sq_s_cloud1_support1.set_task("0xE312E136")
    sleep(1)
    sq_s_cloud1_support1.set_task("0xFD1E9768")
    sq_s_cloud2_support1.set_task("0xFD1E9768")
    sleep_until(placed_sq_s_cloud2_support2)
    wait_thinned(sq_s_cloud2_support2, 2, 1)
    sq_s_cloud2_support2.set_task("0x9D29E053")
    pt_s_mid_spawn.reset()
    sleep_until(pt_s_mid_spawn.is_triggered())
    sq_s_cloud2_support2.set_task("0xB357694F")

script lane_s_rear():
    pt_s_back_spawn.reset()
    pt_n_plat_spawn.reset()
    sleep_until(pt_s_back_spawn.is_triggered())
    sleep(1)
    sq_s_back_support1.set_task("0xD1A64DC8")
    carry_mark(sq_s_back_support1)
    sq_s_back_support1.place()
    placed_sq_s_back_support1 = true
    sq_s_back_support2.set_task("0xD1A64DC8")
    carry_mark(sq_s_back_support2)
    sq_s_back_support2.place()
    placed_sq_s_back_support2 = true
    sleep_until(pt_n_plat_spawn.is_triggered())
    sq_s_back_support1.set_task("0x2B95E7DD")
    sq_s_back_support2.set_task("0x2B95E7DD")

def begin_north():
    for sq in [sq_n_plat_support1, sq_n_mezz_support1, sq_n_cloud1_support1, sq_n_cloud1_support2, sq_n_cloud1_support3, sq_n_cloud2_support3, sq_n_cloud2_support4, sq_n_pit_turret_support1]:
        sq.set_objective(obj_lobby_m06_n)
    lane_n_plat.wake()
    lane_n_one.wake()
    lane_n_two.wake()
    lane_n_press.wake()

script lane_n_plat():
    sleep_until(pt_n_plat_spawn.is_triggered())
    sleep(2)
    sq_n_plat_support1.set_task("0xED68DC31")
    sq_n_plat_support1.place()
    placed_sq_n_plat_support1 = true
    sq_n_mezz_support1.set_task("0xED68DC31")
    sq_n_mezz_support1.place()
    placed_sq_n_mezz_support1 = true
    sq_n_pit_turret.place()
    placed_sq_n_pit_turret = true
    sleep_until(placed_sq_s_back_support1 and squads_dead([sq_s_back_support1], []) and placed_sq_s_back_support2 and squads_dead([sq_s_back_support2], []))
    sq_n_plat_support1.set_task("0x2305F0E6")
    sq_n_mezz_support1.set_task("0x2305F0E6")

script lane_n_one():
    pt_n_pit_approach.reset()
    sleep_until(pt_n_pit_approach.is_triggered())
    sleep(1)
    sq_n_cloud1.place()
    placed_sq_n_cloud1 = true
    sleep(1)
    sq_n_cloud1_support1.set_task("0x473E6AE2")
    sq_n_cloud1__vex_cloud.drop_squad(sq_n_cloud1_support1)
    sleep_until(not sq_n_cloud1__vex_cloud.is_dropping())
    placed_sq_n_cloud1_support1 = true
    sq_n_cloud1_support2.set_task("0xFCE82AE8")
    sq_n_cloud1__vex_cloud.drop_squad(sq_n_cloud1_support2)
    sleep_until(not sq_n_cloud1__vex_cloud.is_dropping())
    placed_sq_n_cloud1_support2 = true
    sq_n_cloud1_support3.set_task("0x8680E5C4")
    sq_n_cloud1__vex_cloud.drop_squad(sq_n_cloud1_support3)
    sleep_until(not sq_n_cloud1__vex_cloud.is_dropping())
    placed_sq_n_cloud1_support3 = true
    sq_n_cloud1.remove()

script lane_n_two():
    sleep_until(pt_n_pit_approach.is_triggered())
    sleep(6)
    carry_mark(sq_n_cloud2)
    sq_n_cloud2.place()
    placed_sq_n_cloud2 = true
    sleep(1)
    sq_n_cloud2_support3.set_task("0x63D77DA2")
    sq_n_cloud2__vex_cloud.drop_squad(sq_n_cloud2_support3)
    sleep_until(not sq_n_cloud2__vex_cloud.is_dropping())
    placed_sq_n_cloud2_support3 = true
    sq_n_cloud2_support4.set_task("0x63D77DA2")
    sq_n_cloud2__vex_cloud.drop_squad(sq_n_cloud2_support4)
    sleep_until(not sq_n_cloud2__vex_cloud.is_dropping())
    placed_sq_n_cloud2_support4 = true
    sq_n_cloud2.remove()

script lane_n_press():
    sleep_until(placed_sq_n_cloud2 and squads_dead([sq_n_cloud2], []))
    sleep(2)
    sq_n_cloud1_support1.set_task("0x29B58723")
    sleep_until(placed_sq_n_cloud1_support1)
    wait_thinned(sq_n_cloud1_support1, 2, 1)
    sq_n_cloud1_support1.set_task("0x04E91DB2")
    sq_n_cloud1_support2.set_task("0x04E91DB2")
    sq_n_cloud1_support3.set_task("0x04E91DB2")
    sleep(10)
    sq_n_cloud2_support3.set_task("0x6D75A9E7")
    sq_n_cloud2_support4.set_task("0x6D75A9E7")

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_s_cloud1_support1.area_entered()

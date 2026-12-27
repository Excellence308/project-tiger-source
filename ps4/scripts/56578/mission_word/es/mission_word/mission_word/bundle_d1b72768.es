# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_word\mission_word\bundle_d1b72768.es
#
# The key: the bundle 0xd1b72768 (slice set 136; no name found for it). Written: the squads of the
# tanker (five snipers and three hive squads), the underdock (three hive and six fallen squads),
# the key miniboss and his posse, and the trigger pt_on_dock with its volume (the underdock squads
# wait for it, inferred from the names). The order is ours. Not written: the seraph turret prefab,
# the siva tendrils, the three enemy objectives, the key loot, the miniboss's location and action
# point, the teleport sequence, the triggers pt_tanker_to_foundry and pt_siva_nearby, the squad
# groups, the firing areas and influencer sets: nothing says what places them.

@activity_bundle(0xd1b72768)
bool tanker_done = false
bool underdock_done = false
bool miniboss_done = false
trigger_volume tv_on_dock
player_trigger pt_on_dock bind(tv_on_dock)
static_array<squad, 5> sq_tanker_sniper
static_array<squad, 3> sq_tanker_hive
static_array<squad, 3> sq_underdock_hive
static_array<squad, 6> sq_underdock_fallen
squad sq_key_boss_posse
squad sq_key_miniboss
mission_word_squadwait cw_0
mission_word_squadwait cw_1
mission_word_squadwait cw_2
mission_word_squadwait cw_3
mission_word_squadwait cw_4
mission_word_squadwait cw_5
mission_word_squadwait cw_6
mission_word_squadwait cw_7
mission_word_squadwait cw_8
mission_word_squadwait cw_9
mission_word_squadwait cw_10
mission_word_squadwait cw_11
mission_word_squadwait cw_12
mission_word_squadwait cw_13
mission_word_squadwait cw_14
mission_word_squadwait cw_15
mission_word_squadwait cw_16
mission_word_squadwait cw_17
mission_word_squadwait cw_18
static_array<mission_word_area_o_siva_tendril_cloud, 3> siva_tendril_cloud

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_word_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_tanker_sniper[0]:
        cw_0.mark()
    if sq == sq_tanker_sniper[1]:
        cw_1.mark()
    if sq == sq_tanker_sniper[2]:
        cw_2.mark()
    if sq == sq_tanker_sniper[3]:
        cw_3.mark()
    if sq == sq_tanker_sniper[4]:
        cw_4.mark()
    if sq == sq_tanker_hive[0]:
        cw_5.mark()
    if sq == sq_tanker_hive[1]:
        cw_6.mark()
    if sq == sq_tanker_hive[2]:
        cw_7.mark()
    if sq == sq_underdock_hive[0]:
        cw_8.mark()
    if sq == sq_underdock_hive[1]:
        cw_9.mark()
    if sq == sq_underdock_hive[2]:
        cw_10.mark()
    if sq == sq_underdock_fallen[0]:
        cw_11.mark()
    if sq == sq_underdock_fallen[1]:
        cw_12.mark()
    if sq == sq_underdock_fallen[2]:
        cw_13.mark()
    if sq == sq_underdock_fallen[3]:
        cw_14.mark()
    if sq == sq_underdock_fallen[4]:
        cw_15.mark()
    if sq == sq_underdock_fallen[5]:
        cw_16.mark()
    if sq == sq_key_boss_posse:
        cw_17.mark()
    if sq == sq_key_miniboss:
        cw_18.mark()
    pass

def squad_gone(sq):
    if sq == sq_tanker_sniper[0]:
        return cw_0.gone(sq_tanker_sniper[0], "sq_tanker_sniper[0]", false, "")
    if sq == sq_tanker_sniper[1]:
        return cw_1.gone(sq_tanker_sniper[1], "sq_tanker_sniper[1]", false, "")
    if sq == sq_tanker_sniper[2]:
        return cw_2.gone(sq_tanker_sniper[2], "sq_tanker_sniper[2]", false, "")
    if sq == sq_tanker_sniper[3]:
        return cw_3.gone(sq_tanker_sniper[3], "sq_tanker_sniper[3]", false, "")
    if sq == sq_tanker_sniper[4]:
        return cw_4.gone(sq_tanker_sniper[4], "sq_tanker_sniper[4]", false, "")
    if sq == sq_tanker_hive[0]:
        return cw_5.gone(sq_tanker_hive[0], "sq_tanker_hive[0]", false, "")
    if sq == sq_tanker_hive[1]:
        return cw_6.gone(sq_tanker_hive[1], "sq_tanker_hive[1]", false, "")
    if sq == sq_tanker_hive[2]:
        return cw_7.gone(sq_tanker_hive[2], "sq_tanker_hive[2]", false, "")
    if sq == sq_underdock_hive[0]:
        return cw_8.gone(sq_underdock_hive[0], "sq_underdock_hive[0]", false, "")
    if sq == sq_underdock_hive[1]:
        return cw_9.gone(sq_underdock_hive[1], "sq_underdock_hive[1]", false, "")
    if sq == sq_underdock_hive[2]:
        return cw_10.gone(sq_underdock_hive[2], "sq_underdock_hive[2]", false, "")
    if sq == sq_underdock_fallen[0]:
        return cw_11.gone(sq_underdock_fallen[0], "sq_underdock_fallen[0]", false, "")
    if sq == sq_underdock_fallen[1]:
        return cw_12.gone(sq_underdock_fallen[1], "sq_underdock_fallen[1]", false, "")
    if sq == sq_underdock_fallen[2]:
        return cw_13.gone(sq_underdock_fallen[2], "sq_underdock_fallen[2]", false, "")
    if sq == sq_underdock_fallen[3]:
        return cw_14.gone(sq_underdock_fallen[3], "sq_underdock_fallen[3]", false, "")
    if sq == sq_underdock_fallen[4]:
        return cw_15.gone(sq_underdock_fallen[4], "sq_underdock_fallen[4]", false, "")
    if sq == sq_underdock_fallen[5]:
        return cw_16.gone(sq_underdock_fallen[5], "sq_underdock_fallen[5]", false, "")
    if sq == sq_key_boss_posse:
        return cw_17.gone(sq_key_boss_posse, "sq_key_boss_posse", false, "")
    if sq == sq_key_miniboss:
        return cw_18.gone(sq_key_miniboss, "sq_key_miniboss", true, "a boss")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_tanker_sniper[0], "sq_tanker_sniper[0]", false, "") or held
        held = cw_1.observe(sq_tanker_sniper[1], "sq_tanker_sniper[1]", false, "") or held
        held = cw_2.observe(sq_tanker_sniper[2], "sq_tanker_sniper[2]", false, "") or held
        held = cw_3.observe(sq_tanker_sniper[3], "sq_tanker_sniper[3]", false, "") or held
        held = cw_4.observe(sq_tanker_sniper[4], "sq_tanker_sniper[4]", false, "") or held
        held = cw_5.observe(sq_tanker_hive[0], "sq_tanker_hive[0]", false, "") or held
        held = cw_6.observe(sq_tanker_hive[1], "sq_tanker_hive[1]", false, "") or held
        held = cw_7.observe(sq_tanker_hive[2], "sq_tanker_hive[2]", false, "") or held
        held = cw_8.observe(sq_underdock_hive[0], "sq_underdock_hive[0]", false, "") or held
        held = cw_9.observe(sq_underdock_hive[1], "sq_underdock_hive[1]", false, "") or held
        held = cw_10.observe(sq_underdock_hive[2], "sq_underdock_hive[2]", false, "") or held
        held = cw_11.observe(sq_underdock_fallen[0], "sq_underdock_fallen[0]", false, "") or held
        held = cw_12.observe(sq_underdock_fallen[1], "sq_underdock_fallen[1]", false, "") or held
        held = cw_13.observe(sq_underdock_fallen[2], "sq_underdock_fallen[2]", false, "") or held
        held = cw_14.observe(sq_underdock_fallen[3], "sq_underdock_fallen[3]", false, "") or held
        held = cw_15.observe(sq_underdock_fallen[4], "sq_underdock_fallen[4]", false, "") or held
        held = cw_16.observe(sq_underdock_fallen[5], "sq_underdock_fallen[5]", false, "") or held
        held = cw_17.observe(sq_key_boss_posse, "sq_key_boss_posse", false, "") or held
        held = cw_18.observe(sq_key_miniboss, "sq_key_miniboss", true, "a boss") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_word: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending():
            if idle_after([sq_tanker_sniper[0], sq_tanker_sniper[1], sq_tanker_sniper[2], sq_tanker_sniper[3], sq_tanker_sniper[4], sq_tanker_hive[0], sq_tanker_hive[1], sq_tanker_hive[2], sq_underdock_hive[0], sq_underdock_hive[1], sq_underdock_hive[2], sq_underdock_fallen[0], sq_underdock_fallen[1], sq_underdock_fallen[2], sq_underdock_fallen[3], sq_underdock_fallen[4], sq_underdock_fallen[5], sq_key_boss_posse, sq_key_miniboss], []) > 0:
                cw_0.give_up("sq_tanker_sniper[0]", sq_tanker_sniper[0], false)
                cw_1.give_up("sq_tanker_sniper[1]", sq_tanker_sniper[1], false)
                cw_2.give_up("sq_tanker_sniper[2]", sq_tanker_sniper[2], false)
                cw_3.give_up("sq_tanker_sniper[3]", sq_tanker_sniper[3], false)
                cw_4.give_up("sq_tanker_sniper[4]", sq_tanker_sniper[4], false)
                cw_5.give_up("sq_tanker_hive[0]", sq_tanker_hive[0], true)
                cw_6.give_up("sq_tanker_hive[1]", sq_tanker_hive[1], false)
                cw_7.give_up("sq_tanker_hive[2]", sq_tanker_hive[2], true)
                cw_8.give_up("sq_underdock_hive[0]", sq_underdock_hive[0], false)
                cw_9.give_up("sq_underdock_hive[1]", sq_underdock_hive[1], false)
                cw_10.give_up("sq_underdock_hive[2]", sq_underdock_hive[2], true)
                cw_11.give_up("sq_underdock_fallen[0]", sq_underdock_fallen[0], false)
                cw_12.give_up("sq_underdock_fallen[1]", sq_underdock_fallen[1], false)
                cw_13.give_up("sq_underdock_fallen[2]", sq_underdock_fallen[2], true)
                cw_14.give_up("sq_underdock_fallen[3]", sq_underdock_fallen[3], true)
                cw_15.give_up("sq_underdock_fallen[4]", sq_underdock_fallen[4], true)
                cw_16.give_up("sq_underdock_fallen[5]", sq_underdock_fallen[5], true)
                cw_17.give_up("sq_key_boss_posse", sq_key_boss_posse, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_tanker_hive[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_tanker_hive[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_underdock_hive[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_underdock_fallen[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_underdock_fallen[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_underdock_fallen[4]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_underdock_fallen[5]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_key_boss_posse:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_key_miniboss:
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
    if sq == sq_tanker_sniper[0]:
        return cw_0.still_for()
    if sq == sq_tanker_sniper[1]:
        return cw_1.still_for()
    if sq == sq_tanker_sniper[2]:
        return cw_2.still_for()
    if sq == sq_tanker_sniper[3]:
        return cw_3.still_for()
    if sq == sq_tanker_sniper[4]:
        return cw_4.still_for()
    if sq == sq_tanker_hive[0]:
        return cw_5.still_for()
    if sq == sq_tanker_hive[1]:
        return cw_6.still_for()
    if sq == sq_tanker_hive[2]:
        return cw_7.still_for()
    if sq == sq_underdock_hive[0]:
        return cw_8.still_for()
    if sq == sq_underdock_hive[1]:
        return cw_9.still_for()
    if sq == sq_underdock_hive[2]:
        return cw_10.still_for()
    if sq == sq_underdock_fallen[0]:
        return cw_11.still_for()
    if sq == sq_underdock_fallen[1]:
        return cw_12.still_for()
    if sq == sq_underdock_fallen[2]:
        return cw_13.still_for()
    if sq == sq_underdock_fallen[3]:
        return cw_14.still_for()
    if sq == sq_underdock_fallen[4]:
        return cw_15.still_for()
    if sq == sq_underdock_fallen[5]:
        return cw_16.still_for()
    if sq == sq_key_boss_posse:
        return cw_17.still_for()
    if sq == sq_key_miniboss:
        return cw_18.still_for()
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

def begin_tanker():
    sc_tanker.wake()

script sc_tanker():
    place_squads([], [sq_tanker_sniper])
    sleep_until(squads_dead([], [sq_tanker_sniper]))
    place_squads([], [sq_tanker_hive])
    sleep_until(squads_dead([], [sq_tanker_hive]))
    tanker_done = true

def tanker_cleared():
    return tanker_done

def begin_underdock():
    sc_underdock.wake()

script sc_underdock():
    pt_on_dock.reset()
    sleep_until(pt_on_dock.is_triggered())
    place_squads([], [sq_underdock_hive])
    sleep_until(squads_dead([], [sq_underdock_hive]))
    place_squads([], [sq_underdock_fallen])
    sleep_until(squads_dead([], [sq_underdock_fallen]))
    underdock_done = true

def underdock_cleared():
    return underdock_done

def begin_miniboss():
    sc_miniboss.wake()

script sc_miniboss():
    place_squads([sq_key_boss_posse], [])
    sleep_until(squads_dead([sq_key_boss_posse], []))
    place_squads([sq_key_miniboss], [])
    sleep_until(squads_dead([sq_key_miniboss], []))
    miniboss_done = true

def miniboss_cleared():
    return miniboss_done

# objects of the area: the rows are the content's, the step they are placed in is ours
def place_area_2():
    siva_tendril_cloud[0].o_siva_tendril_cloud.create()
    siva_tendril_cloud[1].o_siva_tendril_cloud.create()
    siva_tendril_cloud[2].o_siva_tendril_cloud.create()

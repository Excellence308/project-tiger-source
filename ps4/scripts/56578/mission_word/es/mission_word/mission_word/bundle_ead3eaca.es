# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_word\mission_word\bundle_ead3eaca.es
#
# The dock: the bundle 0xead3eaca (slice set 136; no name found for it). Written: the squads (17
# fallen, eight snipers and the two dropships), the five lock objects (o_lock) and the three dock
# triggers with their volumes (pt_near_dock, pt_mid_dock and pt_back_dock; the groups wait for
# them in the order of their names, inferred). The order is ours. Not written: the seraph turret
# prefab, the ghost test object and device, the dock objective, the four dropship paths, the squad
# groups, the firing areas and influencer sets: nothing says what places them.

@activity_bundle(0xead3eaca)
bool dock_done = false
trigger_volume tv_near_dock
player_trigger pt_near_dock bind(tv_near_dock)
trigger_volume tv_mid_dock
player_trigger pt_mid_dock bind(tv_mid_dock)
trigger_volume tv_back_dock
player_trigger pt_back_dock bind(tv_back_dock)
static_array<object, 5> o_lock
static_array<squad, 17> sq_dock_fallen
static_array<squad, 8> sq_dock_snipers
squad sq_dropship_front
squad sq_dropship_back
objective obj_dock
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
mission_word_squadwait cw_19
mission_word_squadwait cw_20
mission_word_squadwait cw_21
mission_word_squadwait cw_22
mission_word_squadwait cw_23
mission_word_squadwait cw_24
mission_word_squadwait cw_25
mission_word_squadwait cw_26

def arm_squad(sq):
    sq.set_objective(obj_dock)

# The wait on a squad (ours, see mission_word_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_dock_fallen[0]:
        cw_0.mark()
    if sq == sq_dock_fallen[1]:
        cw_1.mark()
    if sq == sq_dock_fallen[2]:
        cw_2.mark()
    if sq == sq_dock_fallen[3]:
        cw_3.mark()
    if sq == sq_dock_fallen[4]:
        cw_4.mark()
    if sq == sq_dock_fallen[5]:
        cw_5.mark()
    if sq == sq_dock_fallen[6]:
        cw_6.mark()
    if sq == sq_dock_fallen[7]:
        cw_7.mark()
    if sq == sq_dock_fallen[8]:
        cw_8.mark()
    if sq == sq_dock_fallen[9]:
        cw_9.mark()
    if sq == sq_dock_fallen[10]:
        cw_10.mark()
    if sq == sq_dock_fallen[11]:
        cw_11.mark()
    if sq == sq_dock_fallen[12]:
        cw_12.mark()
    if sq == sq_dock_fallen[13]:
        cw_13.mark()
    if sq == sq_dock_fallen[14]:
        cw_14.mark()
    if sq == sq_dock_fallen[15]:
        cw_15.mark()
    if sq == sq_dock_fallen[16]:
        cw_16.mark()
    if sq == sq_dropship_front:
        cw_17.mark()
    if sq == sq_dock_snipers[0]:
        cw_18.mark()
    if sq == sq_dock_snipers[1]:
        cw_19.mark()
    if sq == sq_dock_snipers[2]:
        cw_20.mark()
    if sq == sq_dock_snipers[3]:
        cw_21.mark()
    if sq == sq_dock_snipers[4]:
        cw_22.mark()
    if sq == sq_dock_snipers[5]:
        cw_23.mark()
    if sq == sq_dock_snipers[6]:
        cw_24.mark()
    if sq == sq_dock_snipers[7]:
        cw_25.mark()
    if sq == sq_dropship_back:
        cw_26.mark()
    pass

def squad_gone(sq):
    if sq == sq_dock_fallen[0]:
        return cw_0.gone(sq_dock_fallen[0], "sq_dock_fallen[0]", false, "")
    if sq == sq_dock_fallen[1]:
        return cw_1.gone(sq_dock_fallen[1], "sq_dock_fallen[1]", false, "")
    if sq == sq_dock_fallen[2]:
        return cw_2.gone(sq_dock_fallen[2], "sq_dock_fallen[2]", false, "")
    if sq == sq_dock_fallen[3]:
        return cw_3.gone(sq_dock_fallen[3], "sq_dock_fallen[3]", false, "")
    if sq == sq_dock_fallen[4]:
        return cw_4.gone(sq_dock_fallen[4], "sq_dock_fallen[4]", false, "")
    if sq == sq_dock_fallen[5]:
        return cw_5.gone(sq_dock_fallen[5], "sq_dock_fallen[5]", false, "")
    if sq == sq_dock_fallen[6]:
        return cw_6.gone(sq_dock_fallen[6], "sq_dock_fallen[6]", false, "")
    if sq == sq_dock_fallen[7]:
        return cw_7.gone(sq_dock_fallen[7], "sq_dock_fallen[7]", false, "")
    if sq == sq_dock_fallen[8]:
        return cw_8.gone(sq_dock_fallen[8], "sq_dock_fallen[8]", false, "")
    if sq == sq_dock_fallen[9]:
        return cw_9.gone(sq_dock_fallen[9], "sq_dock_fallen[9]", false, "")
    if sq == sq_dock_fallen[10]:
        return cw_10.gone(sq_dock_fallen[10], "sq_dock_fallen[10]", false, "")
    if sq == sq_dock_fallen[11]:
        return cw_11.gone(sq_dock_fallen[11], "sq_dock_fallen[11]", false, "")
    if sq == sq_dock_fallen[12]:
        return cw_12.gone(sq_dock_fallen[12], "sq_dock_fallen[12]", false, "")
    if sq == sq_dock_fallen[13]:
        return cw_13.gone(sq_dock_fallen[13], "sq_dock_fallen[13]", false, "")
    if sq == sq_dock_fallen[14]:
        return cw_14.gone(sq_dock_fallen[14], "sq_dock_fallen[14]", false, "")
    if sq == sq_dock_fallen[15]:
        return cw_15.gone(sq_dock_fallen[15], "sq_dock_fallen[15]", false, "")
    if sq == sq_dock_fallen[16]:
        return cw_16.gone(sq_dock_fallen[16], "sq_dock_fallen[16]", false, "")
    if sq == sq_dropship_front:
        return cw_17.skip("sq_dropship_front")
    if sq == sq_dock_snipers[0]:
        return cw_18.gone(sq_dock_snipers[0], "sq_dock_snipers[0]", false, "")
    if sq == sq_dock_snipers[1]:
        return cw_19.gone(sq_dock_snipers[1], "sq_dock_snipers[1]", false, "")
    if sq == sq_dock_snipers[2]:
        return cw_20.gone(sq_dock_snipers[2], "sq_dock_snipers[2]", false, "")
    if sq == sq_dock_snipers[3]:
        return cw_21.gone(sq_dock_snipers[3], "sq_dock_snipers[3]", false, "")
    if sq == sq_dock_snipers[4]:
        return cw_22.gone(sq_dock_snipers[4], "sq_dock_snipers[4]", false, "")
    if sq == sq_dock_snipers[5]:
        return cw_23.gone(sq_dock_snipers[5], "sq_dock_snipers[5]", false, "")
    if sq == sq_dock_snipers[6]:
        return cw_24.gone(sq_dock_snipers[6], "sq_dock_snipers[6]", false, "")
    if sq == sq_dock_snipers[7]:
        return cw_25.gone(sq_dock_snipers[7], "sq_dock_snipers[7]", false, "")
    if sq == sq_dropship_back:
        return cw_26.skip("sq_dropship_back")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_dock_fallen[0], "sq_dock_fallen[0]", false, "") or held
        held = cw_1.observe(sq_dock_fallen[1], "sq_dock_fallen[1]", false, "") or held
        held = cw_2.observe(sq_dock_fallen[2], "sq_dock_fallen[2]", false, "") or held
        held = cw_3.observe(sq_dock_fallen[3], "sq_dock_fallen[3]", false, "") or held
        held = cw_4.observe(sq_dock_fallen[4], "sq_dock_fallen[4]", false, "") or held
        held = cw_5.observe(sq_dock_fallen[5], "sq_dock_fallen[5]", false, "") or held
        held = cw_6.observe(sq_dock_fallen[6], "sq_dock_fallen[6]", false, "") or held
        held = cw_7.observe(sq_dock_fallen[7], "sq_dock_fallen[7]", false, "") or held
        held = cw_8.observe(sq_dock_fallen[8], "sq_dock_fallen[8]", false, "") or held
        held = cw_9.observe(sq_dock_fallen[9], "sq_dock_fallen[9]", false, "") or held
        held = cw_10.observe(sq_dock_fallen[10], "sq_dock_fallen[10]", false, "") or held
        held = cw_11.observe(sq_dock_fallen[11], "sq_dock_fallen[11]", false, "") or held
        held = cw_12.observe(sq_dock_fallen[12], "sq_dock_fallen[12]", false, "") or held
        held = cw_13.observe(sq_dock_fallen[13], "sq_dock_fallen[13]", false, "") or held
        held = cw_14.observe(sq_dock_fallen[14], "sq_dock_fallen[14]", false, "") or held
        held = cw_15.observe(sq_dock_fallen[15], "sq_dock_fallen[15]", false, "") or held
        held = cw_16.observe(sq_dock_fallen[16], "sq_dock_fallen[16]", false, "") or held
        held = cw_18.observe(sq_dock_snipers[0], "sq_dock_snipers[0]", false, "") or held
        held = cw_19.observe(sq_dock_snipers[1], "sq_dock_snipers[1]", false, "") or held
        held = cw_20.observe(sq_dock_snipers[2], "sq_dock_snipers[2]", false, "") or held
        held = cw_21.observe(sq_dock_snipers[3], "sq_dock_snipers[3]", false, "") or held
        held = cw_22.observe(sq_dock_snipers[4], "sq_dock_snipers[4]", false, "") or held
        held = cw_23.observe(sq_dock_snipers[5], "sq_dock_snipers[5]", false, "") or held
        held = cw_24.observe(sq_dock_snipers[6], "sq_dock_snipers[6]", false, "") or held
        held = cw_25.observe(sq_dock_snipers[7], "sq_dock_snipers[7]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_word: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending():
            if idle_after([sq_dock_fallen[0], sq_dock_fallen[1], sq_dock_fallen[2], sq_dock_fallen[3], sq_dock_fallen[4], sq_dock_fallen[5], sq_dock_fallen[6], sq_dock_fallen[7], sq_dock_fallen[8], sq_dock_fallen[9], sq_dock_fallen[10], sq_dock_fallen[11], sq_dock_fallen[12], sq_dock_fallen[13], sq_dock_fallen[14], sq_dock_fallen[15], sq_dock_fallen[16], sq_dock_snipers[0], sq_dock_snipers[1], sq_dock_snipers[2], sq_dock_snipers[3], sq_dock_snipers[4], sq_dock_snipers[5], sq_dock_snipers[6], sq_dock_snipers[7]], []) > 0:
                cw_0.give_up("sq_dock_fallen[0]", sq_dock_fallen[0], false)
                cw_1.give_up("sq_dock_fallen[1]", sq_dock_fallen[1], false)
                cw_2.give_up("sq_dock_fallen[2]", sq_dock_fallen[2], false)
                cw_3.give_up("sq_dock_fallen[3]", sq_dock_fallen[3], false)
                cw_4.give_up("sq_dock_fallen[4]", sq_dock_fallen[4], false)
                cw_5.give_up("sq_dock_fallen[5]", sq_dock_fallen[5], false)
                cw_6.give_up("sq_dock_fallen[6]", sq_dock_fallen[6], false)
                cw_7.give_up("sq_dock_fallen[7]", sq_dock_fallen[7], false)
                cw_8.give_up("sq_dock_fallen[8]", sq_dock_fallen[8], false)
                cw_9.give_up("sq_dock_fallen[9]", sq_dock_fallen[9], false)
                cw_10.give_up("sq_dock_fallen[10]", sq_dock_fallen[10], false)
                cw_11.give_up("sq_dock_fallen[11]", sq_dock_fallen[11], false)
                cw_12.give_up("sq_dock_fallen[12]", sq_dock_fallen[12], false)
                cw_13.give_up("sq_dock_fallen[13]", sq_dock_fallen[13], false)
                cw_14.give_up("sq_dock_fallen[14]", sq_dock_fallen[14], false)
                cw_15.give_up("sq_dock_fallen[15]", sq_dock_fallen[15], false)
                cw_16.give_up("sq_dock_fallen[16]", sq_dock_fallen[16], false)
                cw_18.give_up("sq_dock_snipers[0]", sq_dock_snipers[0], false)
                cw_19.give_up("sq_dock_snipers[1]", sq_dock_snipers[1], false)
                cw_20.give_up("sq_dock_snipers[2]", sq_dock_snipers[2], false)
                cw_21.give_up("sq_dock_snipers[3]", sq_dock_snipers[3], false)
                cw_22.give_up("sq_dock_snipers[4]", sq_dock_snipers[4], false)
                cw_23.give_up("sq_dock_snipers[5]", sq_dock_snipers[5], false)
                cw_24.give_up("sq_dock_snipers[6]", sq_dock_snipers[6], false)
                cw_25.give_up("sq_dock_snipers[7]", sq_dock_snipers[7], false)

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
    if sq == sq_dock_fallen[0]:
        return cw_0.still_for()
    if sq == sq_dock_fallen[1]:
        return cw_1.still_for()
    if sq == sq_dock_fallen[2]:
        return cw_2.still_for()
    if sq == sq_dock_fallen[3]:
        return cw_3.still_for()
    if sq == sq_dock_fallen[4]:
        return cw_4.still_for()
    if sq == sq_dock_fallen[5]:
        return cw_5.still_for()
    if sq == sq_dock_fallen[6]:
        return cw_6.still_for()
    if sq == sq_dock_fallen[7]:
        return cw_7.still_for()
    if sq == sq_dock_fallen[8]:
        return cw_8.still_for()
    if sq == sq_dock_fallen[9]:
        return cw_9.still_for()
    if sq == sq_dock_fallen[10]:
        return cw_10.still_for()
    if sq == sq_dock_fallen[11]:
        return cw_11.still_for()
    if sq == sq_dock_fallen[12]:
        return cw_12.still_for()
    if sq == sq_dock_fallen[13]:
        return cw_13.still_for()
    if sq == sq_dock_fallen[14]:
        return cw_14.still_for()
    if sq == sq_dock_fallen[15]:
        return cw_15.still_for()
    if sq == sq_dock_fallen[16]:
        return cw_16.still_for()
    if sq == sq_dock_snipers[0]:
        return cw_18.still_for()
    if sq == sq_dock_snipers[1]:
        return cw_19.still_for()
    if sq == sq_dock_snipers[2]:
        return cw_20.still_for()
    if sq == sq_dock_snipers[3]:
        return cw_21.still_for()
    if sq == sq_dock_snipers[4]:
        return cw_22.still_for()
    if sq == sq_dock_snipers[5]:
        return cw_23.still_for()
    if sq == sq_dock_snipers[6]:
        return cw_24.still_for()
    if sq == sq_dock_snipers[7]:
        return cw_25.still_for()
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

def begin_dock():
    sc_dock.wake()

script sc_dock():
    pt_near_dock.reset()
    sleep_until(pt_near_dock.is_triggered())
    place_squads([], [sq_dock_fallen])
    sleep_until(squads_dead([], [sq_dock_fallen]))
    pt_mid_dock.reset()
    sleep_until(pt_mid_dock.is_triggered())
    place_squads([sq_dropship_front], [sq_dock_snipers])
    sleep_until(squads_dead([sq_dropship_front], [sq_dock_snipers]))
    pt_back_dock.reset()
    sleep_until(pt_back_dock.is_triggered())
    place_squads([sq_dropship_back], [])
    sleep_until(squads_dead([sq_dropship_back], []))
    dock_done = true

def dock_cleared():
    return dock_done

def arm_locks():
    for o in o_lock:
        o.create()

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_marathon_hunter\mission_marathon_hunter\bundle_def1e620.es
#
# The push to Tevis: the bundle 0xdef1e620 (slice set 0; no name found for it). Written: the 19
# squads (sq_push_*), Tevis's interaction (pf_placement_tevis_interact, an object with an
# interactable), the objects o_tavis_cinematic, o_tavis_interact and o_hunter_bow_orb and the nine
# spawn triggers and the guards trigger with their volumes. The order of the squads, the groups
# and which squad waits for which trigger (the one of its own name) are ours (inferred from the
# names). Not written: the disable triggers and volumes, the three enemy objectives (obj_push_*),
# the squad group, the firing areas and influencer sets, the kill volume and the globals: nothing
# says what places them.

@activity_bundle(0xdef1e620)
bool push_done = false
trigger_volume tv_push_snipers01_spawn
player_trigger pt_push_snipers01_spawn bind(tv_push_snipers01_spawn)
trigger_volume tv_push_mid01_spawn
player_trigger pt_push_mid01_spawn bind(tv_push_mid01_spawn)
trigger_volume tv_push_ledge04_spawn
player_trigger pt_push_ledge04_spawn bind(tv_push_ledge04_spawn)
trigger_volume tv_push_ledge05_spawn
player_trigger pt_push_ledge05_spawn bind(tv_push_ledge05_spawn)
trigger_volume tv_push_gate_b_front01_spawn
player_trigger pt_push_gate_b_front01_spawn bind(tv_push_gate_b_front01_spawn)
trigger_volume tv_push_gate_b_back01_spawn
player_trigger pt_push_gate_b_back01_spawn bind(tv_push_gate_b_back01_spawn)
trigger_volume tv_push_back01_spawn
player_trigger pt_push_back01_spawn bind(tv_push_back01_spawn)
trigger_volume tv_push_back02_spawn
player_trigger pt_push_back02_spawn bind(tv_push_back02_spawn)
trigger_volume tv_push_back04_spawn
player_trigger pt_push_back04_spawn bind(tv_push_back04_spawn)
trigger_volume tv_tevis_guards01
player_trigger pt_tevis_guards01 bind(tv_tevis_guards01)
object o_tavis_cinematic
object o_tavis_interact
object o_hunter_bow_orb
squad sq_push_tevis01
squad sq_push_tevis02
mission_marathon_hunter_interact pf_placement_tevis_interact
mission_marathon_hunter_squadwait cw_0
mission_marathon_hunter_squadwait cw_1

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_marathon_hunter_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_push_tevis01:
        cw_0.mark()
    if sq == sq_push_tevis02:
        cw_1.mark()
    pass

def squad_gone(sq):
    if sq == sq_push_tevis01:
        return cw_0.gone(sq_push_tevis01, "sq_push_tevis01", false, "")
    if sq == sq_push_tevis02:
        return cw_1.gone(sq_push_tevis02, "sq_push_tevis02", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_push_tevis01, "sq_push_tevis01", false, "") or held
        held = cw_1.observe(sq_push_tevis02, "sq_push_tevis02", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_marathon_hunter: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending():
            if idle_after([sq_push_tevis01, sq_push_tevis02], []) > 0:
                cw_0.give_up("sq_push_tevis01", sq_push_tevis01, true)
                cw_1.give_up("sq_push_tevis02", sq_push_tevis02, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_push_tevis01:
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
    if sq == sq_push_tevis01:
        return cw_0.still_for()
    if sq == sq_push_tevis02:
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

def begin_push():
    sc_push.wake()

script sc_push():
    pt_tevis_guards01.reset()
    sleep_until(pt_tevis_guards01.is_triggered())
    place_squads([sq_push_tevis01, sq_push_tevis02], [])
    sleep_until(squads_dead([sq_push_tevis01, sq_push_tevis02], []))
    push_done = true

def push_cleared():
    return push_done

# the groups on the way: the first stands there, each other comes by the spawn trigger of its name
def begin_way():
    place_squads([sq_push_gate_a01, sq_push_ledge01, sq_push_ledge02, sq_push_ledge03], [])
    sc_snipers01.wake()
    sc_mid01.wake()
    sc_ledge04.wake()
    sc_ledge05.wake()
    sc_gate_b_front01.wake()
    sc_gate_b_back01.wake()
    sc_back01.wake()
    sc_back02.wake()
    sc_back04.wake()

script sc_snipers01():
    pt_push_snipers01_spawn.reset()
    sleep_until(pt_push_snipers01_spawn.is_triggered())
    place_squads([sq_push_snipers01, sq_push_snipers_cloud01], [])

script sc_mid01():
    pt_push_mid01_spawn.reset()
    sleep_until(pt_push_mid01_spawn.is_triggered())
    place_squads([sq_push_mid01, sq_push_mid_cloud01], [])

script sc_ledge04():
    pt_push_ledge04_spawn.reset()
    sleep_until(pt_push_ledge04_spawn.is_triggered())
    place_squads([sq_push_ledge04], [])

script sc_ledge05():
    pt_push_ledge05_spawn.reset()
    sleep_until(pt_push_ledge05_spawn.is_triggered())
    place_squads([sq_push_ledge05], [])

script sc_gate_b_front01():
    pt_push_gate_b_front01_spawn.reset()
    sleep_until(pt_push_gate_b_front01_spawn.is_triggered())
    place_squads([sq_push_gate_b_front01], [])

script sc_gate_b_back01():
    pt_push_gate_b_back01_spawn.reset()
    sleep_until(pt_push_gate_b_back01_spawn.is_triggered())
    place_squads([sq_push_gate_b_back01], [])

script sc_back01():
    pt_push_back01_spawn.reset()
    sleep_until(pt_push_back01_spawn.is_triggered())
    place_squads([sq_push_back01], [])

script sc_back02():
    pt_push_back02_spawn.reset()
    sleep_until(pt_push_back02_spawn.is_triggered())
    place_squads([sq_push_back02, sq_push_back03], [])

script sc_back04():
    pt_push_back04_spawn.reset()
    sleep_until(pt_push_back04_spawn.is_triggered())
    place_squads([sq_push_back04, sq_push_back05], [])

def arm_tevis():
    o_tavis_interact.create()
    pf_placement_tevis_interact.arm()

def tevis_used():
    return pf_placement_tevis_interact.used()

def tevis_disarm():
    pf_placement_tevis_interact.disarm()

def raise_bow():
    o_tavis_cinematic.create()
    o_hunter_bow_orb.create()

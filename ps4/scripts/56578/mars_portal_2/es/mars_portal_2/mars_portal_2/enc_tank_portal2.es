# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_2\mars_portal_2\enc_tank_portal2.es
#
# The tank: the encounter of phase05_tank_commander, in the bundle enc_tank_portal2
# (slice set 184). Four staging squads, the repair bay's resident squads, an ultra
# gladiator (its member __ultra_gladiator) with supports and four waves of
# reinforcements, the tank door and the party-damage zones. Authored from the row
# names; the order of the waves is ours. Not written: the sixteen danger-zone objects, their
# volumes, hop-ons and filters, the stim and the smoke, the anti-camp squad and
# monitor, the AI objectives and the squad groups (the rows list no children).

@activity_bundle("enc_tank_portal2")
bool staging_done = false
bool repair_done = false
objective obj_tank_staging
objective obj_tank_repair
object o_tank_door
squad sq_staging_anchor1
squad sq_staging_support1
squad sq_staging_support2
squad sq_staging_support3
trigger_volume tv_staging_repair_trans
player_trigger pt_staging_repair_trans bind(tv_staging_repair_trans)
squad sq_repair_resident_anchor1
squad sq_repair_resident_support1
squad sq_repair_resident_support2
squad sq_repair_ultra_gladiator
squad sq_repair_ultra_support1
squad sq_repair_ultra_support1a
squad sq_repair_reinforce_support1
squad sq_repair_ultra_reinf_anchor1
squad sq_repair_ultra_reinf_support1
squad sq_repair_ultra_reinf_support1a
squad sq_repair_ultra_reinf_support2
squad sq_repair_ultra_reinf_support2a
squad sq_repair_ultra_reinf_support3
squad sq_repair_ultra_reinf_support3a
squad sq_repair_ultra_reinf_ammo
squad_member sq_repair_ultra_gladiator__ultra_gladiator
mars_portal_2_squadwait cw_0
mars_portal_2_squadwait cw_1
mars_portal_2_squadwait cw_2
mars_portal_2_squadwait cw_3
mars_portal_2_squadwait cw_5
mars_portal_2_squadwait cw_6
mars_portal_2_squadwait cw_7
mars_portal_2_squadwait cw_8
mars_portal_2_squadwait cw_9
mars_portal_2_squadwait cw_10
mars_portal_2_squadwait cw_11
mars_portal_2_squadwait cw_12
mars_portal_2_squadwait cw_13
mars_portal_2_squadwait cw_14
mars_portal_2_squadwait cw_15
mars_portal_2_squadwait cw_16
mars_portal_2_squadwait cw_17

# The wait on a squad (ours, see mars_portal_2_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_repair_resident_anchor1:
        cw_0.mark()
    if sq == sq_repair_resident_support1:
        cw_1.mark()
    if sq == sq_repair_resident_support2:
        cw_2.mark()
    if sq == sq_repair_ultra_support1:
        cw_3.mark()
    if sq == sq_repair_reinforce_support1:
        cw_5.mark()
    if sq == sq_repair_ultra_reinf_anchor1:
        cw_6.mark()
    if sq == sq_repair_ultra_reinf_support1:
        cw_7.mark()
    if sq == sq_repair_ultra_reinf_support1a:
        cw_8.mark()
    if sq == sq_repair_ultra_reinf_support2:
        cw_9.mark()
    if sq == sq_repair_ultra_reinf_support2a:
        cw_10.mark()
    if sq == sq_repair_ultra_reinf_support3:
        cw_11.mark()
    if sq == sq_repair_ultra_reinf_support3a:
        cw_12.mark()
    if sq == sq_repair_ultra_reinf_ammo:
        cw_13.mark()
    if sq == sq_staging_anchor1:
        cw_14.mark()
    if sq == sq_staging_support1:
        cw_15.mark()
    if sq == sq_staging_support2:
        cw_16.mark()
    if sq == sq_staging_support3:
        cw_17.mark()
    pass

def squad_gone(sq):
    if sq == sq_repair_resident_anchor1:
        return cw_0.gone(sq_repair_resident_anchor1, "sq_repair_resident_anchor1", false, "")
    if sq == sq_repair_resident_support1:
        return cw_1.gone(sq_repair_resident_support1, "sq_repair_resident_support1", false, "")
    if sq == sq_repair_resident_support2:
        return cw_2.gone(sq_repair_resident_support2, "sq_repair_resident_support2", false, "")
    if sq == sq_repair_ultra_support1:
        return cw_3.gone(sq_repair_ultra_support1, "sq_repair_ultra_support1", false, "")
    if sq == sq_repair_reinforce_support1:
        return cw_5.gone(sq_repair_reinforce_support1, "sq_repair_reinforce_support1", false, "")
    if sq == sq_repair_ultra_reinf_anchor1:
        return cw_6.gone(sq_repair_ultra_reinf_anchor1, "sq_repair_ultra_reinf_anchor1", false, "")
    if sq == sq_repair_ultra_reinf_support1:
        return cw_7.gone(sq_repair_ultra_reinf_support1, "sq_repair_ultra_reinf_support1", false, "")
    if sq == sq_repair_ultra_reinf_support1a:
        return cw_8.gone(sq_repair_ultra_reinf_support1a, "sq_repair_ultra_reinf_support1a", false, "")
    if sq == sq_repair_ultra_reinf_support2:
        return cw_9.gone(sq_repair_ultra_reinf_support2, "sq_repair_ultra_reinf_support2", false, "")
    if sq == sq_repair_ultra_reinf_support2a:
        return cw_10.gone(sq_repair_ultra_reinf_support2a, "sq_repair_ultra_reinf_support2a", false, "")
    if sq == sq_repair_ultra_reinf_support3:
        return cw_11.gone(sq_repair_ultra_reinf_support3, "sq_repair_ultra_reinf_support3", false, "")
    if sq == sq_repair_ultra_reinf_support3a:
        return cw_12.gone(sq_repair_ultra_reinf_support3a, "sq_repair_ultra_reinf_support3a", false, "")
    if sq == sq_repair_ultra_reinf_ammo:
        return cw_13.gone(sq_repair_ultra_reinf_ammo, "sq_repair_ultra_reinf_ammo", false, "")
    if sq == sq_staging_anchor1:
        return cw_14.gone(sq_staging_anchor1, "sq_staging_anchor1", false, "")
    if sq == sq_staging_support1:
        return cw_15.gone(sq_staging_support1, "sq_staging_support1", false, "")
    if sq == sq_staging_support2:
        return cw_16.gone(sq_staging_support2, "sq_staging_support2", false, "")
    if sq == sq_staging_support3:
        return cw_17.gone(sq_staging_support3, "sq_staging_support3", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_repair_ultra_reinf_support3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_repair_ultra_reinf_support3a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_staging_anchor1:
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
    if sq == sq_repair_resident_anchor1:
        return cw_0.still_for()
    if sq == sq_repair_resident_support1:
        return cw_1.still_for()
    if sq == sq_repair_resident_support2:
        return cw_2.still_for()
    if sq == sq_repair_ultra_support1:
        return cw_3.still_for()
    if sq == sq_repair_reinforce_support1:
        return cw_5.still_for()
    if sq == sq_repair_ultra_reinf_anchor1:
        return cw_6.still_for()
    if sq == sq_repair_ultra_reinf_support1:
        return cw_7.still_for()
    if sq == sq_repair_ultra_reinf_support1a:
        return cw_8.still_for()
    if sq == sq_repair_ultra_reinf_support2:
        return cw_9.still_for()
    if sq == sq_repair_ultra_reinf_support2a:
        return cw_10.still_for()
    if sq == sq_repair_ultra_reinf_support3:
        return cw_11.still_for()
    if sq == sq_repair_ultra_reinf_support3a:
        return cw_12.still_for()
    if sq == sq_repair_ultra_reinf_ammo:
        return cw_13.still_for()
    if sq == sq_staging_anchor1:
        return cw_14.still_for()
    if sq == sq_staging_support1:
        return cw_15.still_for()
    if sq == sq_staging_support2:
        return cw_16.still_for()
    if sq == sq_staging_support3:
        return cw_17.still_for()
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

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_repair_resident_anchor1, "sq_repair_resident_anchor1", false, "") or held
        held = cw_1.observe(sq_repair_resident_support1, "sq_repair_resident_support1", false, "") or held
        held = cw_2.observe(sq_repair_resident_support2, "sq_repair_resident_support2", false, "") or held
        held = cw_3.observe(sq_repair_ultra_support1, "sq_repair_ultra_support1", false, "") or held
        held = cw_5.observe(sq_repair_reinforce_support1, "sq_repair_reinforce_support1", false, "") or held
        held = cw_6.observe(sq_repair_ultra_reinf_anchor1, "sq_repair_ultra_reinf_anchor1", false, "") or held
        held = cw_7.observe(sq_repair_ultra_reinf_support1, "sq_repair_ultra_reinf_support1", false, "") or held
        held = cw_8.observe(sq_repair_ultra_reinf_support1a, "sq_repair_ultra_reinf_support1a", false, "") or held
        held = cw_9.observe(sq_repair_ultra_reinf_support2, "sq_repair_ultra_reinf_support2", false, "") or held
        held = cw_10.observe(sq_repair_ultra_reinf_support2a, "sq_repair_ultra_reinf_support2a", false, "") or held
        held = cw_11.observe(sq_repair_ultra_reinf_support3, "sq_repair_ultra_reinf_support3", false, "") or held
        held = cw_12.observe(sq_repair_ultra_reinf_support3a, "sq_repair_ultra_reinf_support3a", false, "") or held
        held = cw_13.observe(sq_repair_ultra_reinf_ammo, "sq_repair_ultra_reinf_ammo", false, "") or held
        held = cw_14.observe(sq_staging_anchor1, "sq_staging_anchor1", false, "") or held
        held = cw_15.observe(sq_staging_support1, "sq_staging_support1", false, "") or held
        held = cw_16.observe(sq_staging_support2, "sq_staging_support2", false, "") or held
        held = cw_17.observe(sq_staging_support3, "sq_staging_support3", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_2: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending():
            if idle_after([sq_repair_resident_anchor1, sq_repair_resident_support1, sq_repair_resident_support2, sq_repair_ultra_support1, sq_repair_reinforce_support1, sq_repair_ultra_reinf_anchor1, sq_repair_ultra_reinf_support1, sq_repair_ultra_reinf_support1a, sq_repair_ultra_reinf_support2, sq_repair_ultra_reinf_support2a, sq_repair_ultra_reinf_support3, sq_repair_ultra_reinf_support3a, sq_repair_ultra_reinf_ammo, sq_staging_anchor1, sq_staging_support1, sq_staging_support2, sq_staging_support3], []) > 0:
                cw_0.give_up("sq_repair_resident_anchor1", sq_repair_resident_anchor1, false)
                cw_1.give_up("sq_repair_resident_support1", sq_repair_resident_support1, false)
                cw_2.give_up("sq_repair_resident_support2", sq_repair_resident_support2, false)
                cw_3.give_up("sq_repair_ultra_support1", sq_repair_ultra_support1, false)
                cw_5.give_up("sq_repair_reinforce_support1", sq_repair_reinforce_support1, false)
                cw_6.give_up("sq_repair_ultra_reinf_anchor1", sq_repair_ultra_reinf_anchor1, false)
                cw_7.give_up("sq_repair_ultra_reinf_support1", sq_repair_ultra_reinf_support1, false)
                cw_8.give_up("sq_repair_ultra_reinf_support1a", sq_repair_ultra_reinf_support1a, false)
                cw_9.give_up("sq_repair_ultra_reinf_support2", sq_repair_ultra_reinf_support2, false)
                cw_10.give_up("sq_repair_ultra_reinf_support2a", sq_repair_ultra_reinf_support2a, false)
                cw_11.give_up("sq_repair_ultra_reinf_support3", sq_repair_ultra_reinf_support3, true)
                cw_12.give_up("sq_repair_ultra_reinf_support3a", sq_repair_ultra_reinf_support3a, true)
                cw_13.give_up("sq_repair_ultra_reinf_ammo", sq_repair_ultra_reinf_ammo, false)
                cw_14.give_up("sq_staging_anchor1", sq_staging_anchor1, true)
                cw_15.give_up("sq_staging_support1", sq_staging_support1, false)
                cw_16.give_up("sq_staging_support2", sq_staging_support2, false)
                cw_17.give_up("sq_staging_support3", sq_staging_support3, false)

# The orders, given as a squad is placed (ours: the task's area is this squad's spawn or room).
def order(sq):
    if sq == sq_staging_support2:
        sq.set_objective(obj_tank_staging)
        sq.set_task("0x3015D0EF")  # ours: the task's area is this squad's spawn or room
    if sq == sq_staging_support3:
        sq.set_objective(obj_tank_staging)
        sq.set_task("0x3015D0EF")  # ours: the task's area is this squad's spawn or room
    if sq == sq_repair_ultra_gladiator:
        sq.set_objective(obj_tank_repair)
        sq.set_task("0xBCFB6839")  # ours: the task's area is this squad's spawn or room
    if sq == sq_repair_resident_anchor1:
        sq.set_objective(obj_tank_repair)
        sq.set_task("0x5123AA9A")  # ours: the task's area is this squad's spawn or room
    if sq == sq_repair_resident_support1:
        sq.set_objective(obj_tank_repair)
        sq.set_task("0xCCBC6255")  # ours: the task's area is this squad's spawn or room
    if sq == sq_repair_resident_support2:
        sq.set_objective(obj_tank_repair)
        sq.set_task("0x6F76752A")  # ours: the task's area is this squad's spawn or room

def place_group(squads):
    for sq in squads:
        order(sq)
        carry_mark(sq)
        sq.place()

def group_dead(squads):
    ok = true
    for sq in squads:
        if not squad_gone(sq):
            ok = false
    return ok

# Place a group and wait for it to be dead.
def fight(squads):
    place_group(squads)
    sleep_until(group_dead(squads))

# The boss is alone in its squad, so the squad's end counts too: a lost
# member report cannot hold the strike. A named member can keep alive_count() up, so the
# client's own count of 0, after it reported the squad alive, counts as well.
def boss_gone(sq):
    return sq.alive_count() == 0 or (sq.was_reported_alive() and sq.count_at_firing_area() == 0)

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall, with no limit.
def wait_fall(sq, boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive() or boss_gone(sq))

def begin_staging():
    # Armed before anything waits on it: nothing else resets this trigger, and a trigger nobody armed is never reported (ours).
    pt_staging_repair_trans.reset()
    o_tank_door.create()
    sc_staging.wake()

script sc_staging():
    place_group([sq_staging_anchor1, sq_staging_support1])
    sleep(2)  # read from recordings of the original: the spacing of one recording
    place_group([sq_staging_support2])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([sq_staging_support3])
    sleep_until(group_dead([sq_staging_anchor1, sq_staging_support1]))
    sleep_until(group_dead([sq_staging_support2, sq_staging_support3]))
    staging_done = true

def staging_cleared():
    return staging_done

def in_repair():
    return pt_staging_repair_trans.is_triggered()

def begin_repair():
    o_tank_door.delete_object()
    sc_repair.wake()

# The gladiator stands with the resident squads from the start; the reinforcements come
# in turn, each when the wave before it is dead. The phase ends when the gladiator has
# fallen, whatever is left, and no wave is placed after that.
def wave(squads):
    if not repair_done:
        place_group(squads)
        sleep_until(repair_done or group_dead(squads))

script sc_repair():
    place_group([sq_repair_ultra_gladiator])
    sc_waves.wake()
    wait_fall(sq_repair_ultra_gladiator, sq_repair_ultra_gladiator__ultra_gladiator)
    repair_done = true

script sc_waves():
    wave([sq_repair_resident_anchor1, sq_repair_resident_support1, sq_repair_resident_support2])
    wave([sq_repair_ultra_support1, sq_repair_reinforce_support1])
    wave([sq_repair_ultra_reinf_anchor1, sq_repair_ultra_reinf_support1, sq_repair_ultra_reinf_support1a])
    wave([sq_repair_ultra_reinf_support2, sq_repair_ultra_reinf_support2a])
    wave([sq_repair_ultra_reinf_support3, sq_repair_ultra_reinf_support3a, sq_repair_ultra_reinf_ammo])

def repair_cleared():
    return repair_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_staging_anchor1.area_entered()

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_staging_anchor1.area_passed()

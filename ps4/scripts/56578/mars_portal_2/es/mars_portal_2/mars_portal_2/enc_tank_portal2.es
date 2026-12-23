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
        sq.place()

def group_dead(squads):
    for sq in squads:
        if sq.alive_count() > 0:
            return false
    return true

# Place a group and wait for it to be dead.
def fight(squads):
    place_group(squads)
    sleep_until(group_dead(squads))

# The boss is alone in its squad, so the squad's end counts too: a lost
# member report cannot hold the strike. A named member can keep alive_count() up, so the
# client's own count of 0, after it reported the squad alive, counts as well.
def squad_gone(sq):
    return sq.alive_count() == 0 or (sq.was_reported_alive() and sq.count_at_firing_area() == 0)

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall, with no limit.
def wait_fall(sq, boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive() or squad_gone(sq))

def begin_staging():
    # Armed before anything waits on it: nothing else resets this trigger, and a trigger nobody armed is never reported (ours).
    pt_staging_repair_trans.reset()
    o_tank_door.create()
    sc_staging.wake()

script sc_staging():
    fight([sq_staging_anchor1, sq_staging_support1])
    fight([sq_staging_support2, sq_staging_support3])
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
    wave([sq_repair_ultra_support1, sq_repair_ultra_support1a, sq_repair_reinforce_support1])
    wave([sq_repair_ultra_reinf_anchor1, sq_repair_ultra_reinf_support1, sq_repair_ultra_reinf_support1a])
    wave([sq_repair_ultra_reinf_support2, sq_repair_ultra_reinf_support2a])
    wave([sq_repair_ultra_reinf_support3, sq_repair_ultra_reinf_support3a, sq_repair_ultra_reinf_ammo])

def repair_cleared():
    return repair_done

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_hydrogen\quest_hydrogen\bundle_e315b80a.es
#
# The Prime's Path (244). Phase and wave order are ours, inferred from 56578 names and slice
# membership. Fight the gatehouse boss and the numbered warbase waves. Reinforcement flights are
# not scripted. The gatehouse (slice set 72): the prefabs quest_encounter_wave00, wave01 and boss,
# one after the other (ours). Which wave uses which of the three spawn places is ours too. Not
# written: the trigger pt_hydrogen_gatehouse and the enemies' objective.

@activity_bundle(0xe315b80a)
bool attack_done = false
quest_hydrogen_gate_wave00 quest_encounter_wave00
quest_hydrogen_gate_wave01 quest_encounter_wave01
quest_hydrogen_gate_boss quest_encounter_boss
quest_hydrogen_gate_spawner quest_encounter_init_spawner_a
quest_hydrogen_gate_spawner quest_encounter_spawner_a
quest_hydrogen_gate_spawner quest_encounter_spawner_b

def arm_squad(sq):
    pass

def place_group(squads):
    for sq in squads:
        arm_squad(sq)
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
            arm_squad(sq)
            sq.place()

def place_squads(squads, groups):
    place_group(squads)
    place_arrays(groups)

def group_dead(squads):
    for sq in squads:
        if sq.alive_count() > 0:
            return false
    return true

def arrays_dead(groups):
    for group in groups:
        for sq in group:
            if sq.alive_count() > 0:
                return false
    return true

def squads_dead(squads, groups):
    return group_dead(squads) and arrays_dead(groups)

# Place a group (single squads and arrays of squads) and wait for it to be dead.
def fight(squads, groups):
    place_squads(squads, groups)
    sleep_until(squads_dead(squads, groups))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def begin_attack():
    sc_attack.wake()

script sc_attack():
    quest_encounter_wave00.spawn_at(quest_encounter_init_spawner_a.spawn_points)
    quest_encounter_wave00.place_all()
    sleep_until(quest_encounter_wave00.dead())
    quest_encounter_wave01.spawn_at(quest_encounter_spawner_a.spawn_points)
    quest_encounter_wave01.place_all()
    sleep_until(quest_encounter_wave01.dead())
    quest_encounter_boss.spawn_at(quest_encounter_spawner_b.spawn_points)
    quest_encounter_boss.place_all()
    sleep_until(quest_encounter_boss.dead())
    attack_done = true

def attack_cleared():
    return attack_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return quest_encounter_wave00.primary_squads[0].area_entered()

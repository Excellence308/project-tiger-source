# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_topknot\mission_topknot\bundle_9caeadd0.es
#
# The tower: the bundle 0x9caeadd0 (slice set 136; no name found for it). Written: the squads one
# run of the live capture shows change after the party enters slice 136, in that order (the first
# three door minions, then the sixth and seventh, the first door anchor, the fourth and fifth door
# minions; the visage; the gladiator and the ogre; then the first arena anchor, the first arena
# minion and the fourth arena anchor). The split into the door steps, the visage and the henchmen
# steps is ours. Not written: the other door and arena squads, the portal blight, the immune
# hop-ons and filters, the performances, the monitors, the triggers and the objectives: one run of
# the live capture does not show them change and what places them is not in the rows.

@activity_bundle(0x9caeadd0)
bool door_done = false
bool henchmen_done = false
device entrance_lure_device
device encounter_lure_device
squad door_minion1_squad
squad door_minion2_squad
squad door_minion3_squad
squad door_minion6_squad
squad door_minion7_squad
squad door_anchor1_squad
squad door_minion4_squad
squad door_minion5_squad
squad visage_squad
squad gladiator_squad
squad ogre_squad
squad arena_anchor1_squad
squad arena_minion1_squad
squad arena_anchor4_squad
mission_topknot_squadwait cw_0
mission_topknot_squadwait cw_1
mission_topknot_squadwait cw_2
mission_topknot_squadwait cw_3
mission_topknot_squadwait cw_4
mission_topknot_squadwait cw_5
mission_topknot_squadwait cw_6
mission_topknot_squadwait cw_7
mission_topknot_squadwait cw_8
mission_topknot_squadwait cw_9
mission_topknot_squadwait cw_10
mission_topknot_squadwait cw_11
mission_topknot_squadwait cw_12
mission_topknot_squadwait cw_13
encounter_handle bundle_a8d24bcb  # recorded sequences

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_topknot_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == door_minion1_squad:
        cw_0.mark()
    if sq == door_minion2_squad:
        cw_1.mark()
    if sq == door_minion3_squad:
        cw_2.mark()
    if sq == door_minion6_squad:
        cw_3.mark()
    if sq == door_minion7_squad:
        cw_4.mark()
    if sq == door_anchor1_squad:
        cw_5.mark()
    if sq == door_minion4_squad:
        cw_6.mark()
    if sq == door_minion5_squad:
        cw_7.mark()
    if sq == visage_squad:
        cw_8.mark()
    if sq == gladiator_squad:
        cw_9.mark()
    if sq == ogre_squad:
        cw_10.mark()
    if sq == arena_anchor1_squad:
        cw_11.mark()
    if sq == arena_minion1_squad:
        cw_12.mark()
    if sq == arena_anchor4_squad:
        cw_13.mark()
    pass

def squad_gone(sq):
    if sq == door_minion1_squad:
        return cw_0.gone(door_minion1_squad, "door_minion1_squad", false, "")
    if sq == door_minion2_squad:
        return cw_1.gone(door_minion2_squad, "door_minion2_squad", false, "")
    if sq == door_minion3_squad:
        return cw_2.gone(door_minion3_squad, "door_minion3_squad", false, "")
    if sq == door_minion6_squad:
        return cw_3.gone(door_minion6_squad, "door_minion6_squad", false, "")
    if sq == door_minion7_squad:
        return cw_4.gone(door_minion7_squad, "door_minion7_squad", false, "")
    if sq == door_anchor1_squad:
        return cw_5.gone(door_anchor1_squad, "door_anchor1_squad", false, "")
    if sq == door_minion4_squad:
        return cw_6.gone(door_minion4_squad, "door_minion4_squad", false, "")
    if sq == door_minion5_squad:
        return cw_7.gone(door_minion5_squad, "door_minion5_squad", false, "")
    if sq == visage_squad:
        return cw_8.gone(visage_squad, "visage_squad", false, "")
    if sq == gladiator_squad:
        return cw_9.gone(gladiator_squad, "gladiator_squad", false, "")
    if sq == ogre_squad:
        return cw_10.gone(ogre_squad, "ogre_squad", false, "")
    if sq == arena_anchor1_squad:
        return cw_11.gone(arena_anchor1_squad, "arena_anchor1_squad", false, "")
    if sq == arena_minion1_squad:
        return cw_12.gone(arena_minion1_squad, "arena_minion1_squad", false, "")
    if sq == arena_anchor4_squad:
        return cw_13.gone(arena_anchor4_squad, "arena_anchor4_squad", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(door_minion1_squad, "door_minion1_squad", false, "") or held
        held = cw_1.observe(door_minion2_squad, "door_minion2_squad", false, "") or held
        held = cw_2.observe(door_minion3_squad, "door_minion3_squad", false, "") or held
        held = cw_3.observe(door_minion6_squad, "door_minion6_squad", false, "") or held
        held = cw_4.observe(door_minion7_squad, "door_minion7_squad", false, "") or held
        held = cw_5.observe(door_anchor1_squad, "door_anchor1_squad", false, "") or held
        held = cw_6.observe(door_minion4_squad, "door_minion4_squad", false, "") or held
        held = cw_7.observe(door_minion5_squad, "door_minion5_squad", false, "") or held
        held = cw_8.observe(visage_squad, "visage_squad", false, "") or held
        held = cw_9.observe(gladiator_squad, "gladiator_squad", false, "") or held
        held = cw_10.observe(ogre_squad, "ogre_squad", false, "") or held
        held = cw_11.observe(arena_anchor1_squad, "arena_anchor1_squad", false, "") or held
        held = cw_12.observe(arena_minion1_squad, "arena_minion1_squad", false, "") or held
        held = cw_13.observe(arena_anchor4_squad, "arena_anchor4_squad", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_topknot: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending():
            if idle_after([door_minion1_squad, door_minion2_squad, door_minion3_squad, door_minion6_squad, door_minion7_squad, door_anchor1_squad, door_minion4_squad, door_minion5_squad, visage_squad, gladiator_squad, ogre_squad, arena_anchor1_squad, arena_minion1_squad, arena_anchor4_squad], []) > 0:
                cw_0.give_up("door_minion1_squad", door_minion1_squad, true)
                cw_1.give_up("door_minion2_squad", door_minion2_squad, true)
                cw_2.give_up("door_minion3_squad", door_minion3_squad, true)
                cw_3.give_up("door_minion6_squad", door_minion6_squad, true)
                cw_4.give_up("door_minion7_squad", door_minion7_squad, true)
                cw_5.give_up("door_anchor1_squad", door_anchor1_squad, true)
                cw_6.give_up("door_minion4_squad", door_minion4_squad, true)
                cw_7.give_up("door_minion5_squad", door_minion5_squad, true)
                cw_8.give_up("visage_squad", visage_squad, true)
                cw_9.give_up("gladiator_squad", gladiator_squad, true)
                cw_10.give_up("ogre_squad", ogre_squad, true)
                cw_11.give_up("arena_anchor1_squad", arena_anchor1_squad, true)
                cw_12.give_up("arena_minion1_squad", arena_minion1_squad, true)
                cw_13.give_up("arena_anchor4_squad", arena_anchor4_squad, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == door_minion1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == door_minion2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == door_minion3_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == door_minion6_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == door_minion7_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == door_anchor1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == door_minion4_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == door_minion5_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == visage_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == gladiator_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ogre_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == arena_anchor1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == arena_minion1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == arena_anchor4_squad:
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
    if sq == door_minion1_squad:
        return cw_0.still_for()
    if sq == door_minion2_squad:
        return cw_1.still_for()
    if sq == door_minion3_squad:
        return cw_2.still_for()
    if sq == door_minion6_squad:
        return cw_3.still_for()
    if sq == door_minion7_squad:
        return cw_4.still_for()
    if sq == door_anchor1_squad:
        return cw_5.still_for()
    if sq == door_minion4_squad:
        return cw_6.still_for()
    if sq == door_minion5_squad:
        return cw_7.still_for()
    if sq == visage_squad:
        return cw_8.still_for()
    if sq == gladiator_squad:
        return cw_9.still_for()
    if sq == ogre_squad:
        return cw_10.still_for()
    if sq == arena_anchor1_squad:
        return cw_11.still_for()
    if sq == arena_minion1_squad:
        return cw_12.still_for()
    if sq == arena_anchor4_squad:
        return cw_13.still_for()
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

def rest_lures():
    entrance_lure_device.set_device_position(0)
    encounter_lure_device.set_device_position(0)

def open_entrance_lure():
    entrance_lure_device.set_device_position(1)

def open_encounter_lure():
    encounter_lure_device.set_device_position(1)

def begin_door():
    sc_door.wake()

# The door squads in the order one run of the live capture shows them change; when each is placed follows recordings of the original where they show it (tools/strike-gen/waves.tsv); the waits are ours.
script sc_door():
    place_squads([door_minion1_squad, door_minion2_squad, door_minion3_squad], [])
    sleep_until(squads_dead([door_minion1_squad, door_minion2_squad, door_minion3_squad], []))
    place_squads([door_minion6_squad, door_minion7_squad], [])
    sleep_until(squads_dead([door_minion6_squad, door_minion7_squad], []))
    place_squads([door_anchor1_squad], [])
    sleep_until_timeout(group_dead([door_anchor1_squad]), 30)  # read from recordings of the original, one observation
    place_group([door_minion4_squad, door_minion5_squad])
    sleep_until(squads_dead([door_anchor1_squad], []))
    sleep_until(squads_dead([door_minion4_squad, door_minion5_squad], []))
    door_done = true

def door_cleared():
    return door_done

def place_visage():
    place_squads([visage_squad], [])

def visage_gone():
    return squads_dead([visage_squad], [])

def begin_henchmen():
    sc_henchmen.wake()

# The henchmen and arena squads in the order that run shows them change; the placement and the wait between steps are ours, the order is capture.
script sc_henchmen():
    place_squads([gladiator_squad, ogre_squad], [])
    sleep_until_timeout(group_dead([gladiator_squad, ogre_squad]), 10)  # read from recordings of the original, one observation
    place_group([arena_anchor1_squad])
    sleep_until(squads_dead([gladiator_squad, ogre_squad], []))
    sleep_until(squads_dead([arena_anchor1_squad], []))
    place_squads([arena_minion1_squad], [])
    sleep_until(squads_dead([arena_minion1_squad], []))
    place_squads([arena_anchor4_squad], [])
    sleep_until(squads_dead([arena_anchor4_squad], []))
    henchmen_done = true

def henchmen_cleared():
    return henchmen_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return door_minion1_squad.area_entered()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(visage_squad.was_reported_alive())
    sleep(0.9)
    bundle_a8d24bcb.top0080_dialogue.cue_start()
# end of recorded sequences

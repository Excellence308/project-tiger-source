# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_darksnow\mission_darksnow\bundle_0e747941.es
#
# The base: the bundle 0x0e747941 (slice set 8; no name found for it). Written: the squads one run
# of the live capture shows change after the party enters slice 8, in the order that run shows
# them: the visage squad and the four psion squads with the knight (visage_squad,
# init_psion_squad01, init_psion_squad02, taken_knight_squad, init_psion_squad03,
# init_psion_squad04), then door_phalanx_squad, hall_cabal_squad, hall_psion_squad and
# cabal_playfight_squad, then the hall phalanxes and anchors. Not written: the ambush, back-hall,
# portal and casualty squads, the lures and strobes, the objects, the triggers, the doors and the
# audio hop-on, the firing areas and the squad groups: one run of the live capture does not show
# them change and what places them is not in the rows. The split into the three groups the phases
# place is ours.

@activity_bundle(0x0e747941)
bool knight_here = false
bool placed_taken_knight_squad = false
bool placed_init_psion_squad01 = false
bool placed_init_psion_squad02 = false
bool placed_init_psion_squad03 = false
bool placed_init_psion_squad04 = false
bool placed_hall_cabal_squad = false
bool placed_hall_psion_squad = false
bool placed_door_phalanx_squad = false
bool placed_cabal_playfight_squad = false
bool placed_hall_phalanx_squad01 = false
bool placed_hall_phalanx_squad02 = false
bool placed_hall_phalanx_squad03 = false
bool placed_hall_anchor_squad01 = false
bool placed_hall_anchor_squad02 = false
bool placed_hall_anchor_phalanx_squad01 = false
objective mission_darksnow_base_objective
squad init_psion_squad01
squad init_psion_squad02
squad init_psion_squad03
squad init_psion_squad04
squad taken_knight_squad
squad door_phalanx_squad
squad hall_cabal_squad
squad hall_psion_squad
squad cabal_playfight_squad
squad hall_phalanx_squad01
squad hall_phalanx_squad02
squad hall_phalanx_squad03
squad hall_anchor_squad01
squad hall_anchor_squad02
squad hall_anchor_phalanx_squad01
squad taken_portal_squad01
squad_member taken_portal_squad01__centurion
device taken_door_device
device post_taken_door_device
trigger_volume hall_spawn_volume
player_trigger hall_spawn_trigger bind(hall_spawn_volume)
trigger_volume hall_phalanxes_volume
player_trigger hall_phalanxes_trigger bind(hall_phalanxes_volume)
trigger_volume hall_anchor_volume
player_trigger hall_anchor_trigger bind(hall_anchor_volume)
mission_darksnow_squadwait cw_0

# The wait on a squad (ours, see mission_darksnow_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == taken_knight_squad:
        cw_0.mark()
    pass

def squad_gone(sq):
    if sq == taken_knight_squad:
        return cw_0.gone(taken_knight_squad, "taken_knight_squad", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(taken_knight_squad, "taken_knight_squad", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_darksnow: no squad report from the game yet in this world: waits hold")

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

# The base as lanes of beats (see beats.mjs; the 56578 reference notes' tasks, triggers and gaps; its lures, strobes, elevator cinematic, portal
# performances and Taken effect are not written).
def begin_base():
    for sq in [init_psion_squad01, init_psion_squad02, init_psion_squad03, init_psion_squad04, taken_knight_squad, door_phalanx_squad, hall_cabal_squad, hall_psion_squad, cabal_playfight_squad, hall_phalanx_squad01, hall_phalanx_squad02, hall_phalanx_squad03, hall_anchor_squad01, hall_anchor_squad02, hall_anchor_phalanx_squad01]:
        sq.set_objective(mission_darksnow_base_objective)
    # 1 is open: the original has it so until the reveal; without an order it stands shut (hosted runs, 27 December 2026)
    taken_door_device.set_device_position(1)
    taken_portal_squad01__centurion.place()

# the reveal: the original shuts the door behind the party (not written, so nobody is shut out), 10 s later the psion squads and the knight come, and the psions fall back in turn
def begin_reveal():
    lane_reveal.wake()

script lane_reveal():
    sleep(10)
    taken_knight_squad.set_task("0xBE3D4ABB")
    carry_mark(taken_knight_squad)
    taken_knight_squad.place()
    placed_taken_knight_squad = true
    init_psion_squad01.set_task("psions")
    init_psion_squad01.place()
    placed_init_psion_squad01 = true
    init_psion_squad02.set_task("psions")
    init_psion_squad02.place()
    placed_init_psion_squad02 = true
    init_psion_squad03.set_task("psions")
    init_psion_squad03.place()
    placed_init_psion_squad03 = true
    init_psion_squad04.set_task("psions")
    init_psion_squad04.place()
    placed_init_psion_squad04 = true
    knight_here = true
    sleep(3)
    init_psion_squad02.set_task("psions_upper_back")
    sleep(1)
    init_psion_squad04.set_task("psions_upper_back")
    sleep(3)
    init_psion_squad01.set_task("psions_upper_back")

def knight_arrived():
    return knight_here

def knight_dead():
    return squads_dead([taken_knight_squad], [])

# the hall: the Cabal and the Taken fight on the way to the airfield; the phalanxes and the anchors come at their own triggers
def open_hall():
    hall_spawn_trigger.reset()
    hall_phalanxes_trigger.reset()
    hall_anchor_trigger.reset()
    lane_hall.wake()
    lane_hall_p.wake()
    lane_hall_a.wake()

script lane_hall():
    sleep_until(hall_spawn_trigger.is_triggered())
    sleep(1.3)
    hall_cabal_squad.set_task("psions_upper")
    hall_cabal_squad.place()
    placed_hall_cabal_squad = true
    hall_psion_squad.set_task("hall_cabal")
    hall_psion_squad.place()
    placed_hall_psion_squad = true
    door_phalanx_squad.set_task("playfight_psions")
    door_phalanx_squad.place()
    placed_door_phalanx_squad = true
    cabal_playfight_squad.set_task("psions_center")
    cabal_playfight_squad.place()
    placed_cabal_playfight_squad = true
    post_taken_door_device.set_device_position(1)

script lane_hall_p():
    sleep_until(hall_phalanxes_trigger.is_triggered())
    sleep(0.4)
    hall_phalanx_squad01.set_task("hall_psions")
    hall_phalanx_squad01.place()
    placed_hall_phalanx_squad01 = true
    sleep(0.4)
    hall_phalanx_squad02.set_task("hall_psions")
    hall_phalanx_squad02.place()
    placed_hall_phalanx_squad02 = true
    sleep(0.4)
    hall_phalanx_squad03.set_task("hall_psions")
    hall_phalanx_squad03.place()
    placed_hall_phalanx_squad03 = true

script lane_hall_a():
    sleep_until(hall_anchor_trigger.is_triggered())
    sleep(1)
    hall_anchor_squad01.set_task("hall_phalanxes")
    hall_anchor_squad01.place()
    placed_hall_anchor_squad01 = true
    hall_anchor_squad02.set_task("hall_phalanxes")
    hall_anchor_squad02.place()
    placed_hall_anchor_squad02 = true
    hall_anchor_phalanx_squad01.set_task("hall_psion_back")
    hall_anchor_phalanx_squad01.place()
    placed_hall_anchor_phalanx_squad01 = true

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return init_psion_squad01.area_entered()

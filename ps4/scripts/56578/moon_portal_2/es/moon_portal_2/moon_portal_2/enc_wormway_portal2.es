# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\moon_portal_2\moon_portal_2\enc_wormway_portal2.es
#
# Phogoth's chamber: the encounter of phase04. The ogre in its chains, the floor Hive and the
# snipers, then the reinforcements on a clock. The tomb ship's passes are not written: the squads
# it drops are placed directly. Tasks and delays are stand-ins.

@activity_bundle("enc_wormway_portal2")
bool boss_down = false
objective obj_bossbattle_hive
squad sq_bossbattle_boss01
squad sq_bossbattle_hive01
squad sq_bossbattle_hive02
squad sq_bossbattle_hive03
squad sq_bossbattle_hive04
squad sq_bossbattle_snipers01
squad sq_bossbattle_snipers02
squad sq_bossbattle_snipers03
squad sq_bossbattle_snipers_reinf01
squad sq_bossbattle_snipers_reinf02
squad sq_bossbattle_reinf01_2nd
squad sq_bossbattle_reinf01_3rd
squad sq_bossbattle_reinf01_4th
squad sq_bossbattle_reinf02_3rd
squad sq_bossbattle_reinf02_4th
squad sq_bossbattle_ground01
squad sq_bossbattle_ground02
squad_member sq_bossbattle_boss01__ogre
passenger phogoth_chains_seat
trigger_volume tv_phogoth_prox
player_trigger pt_phogoth_prox bind(tv_phogoth_prox)
object o_chains
object o_door_dummy
static_array<object, 19> dynamics

def place_group(squads):
    for sq in squads:
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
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

def begin_chamber():
    for dynamic in dynamics:
        dynamic.create()
    o_chains.create()
    o_door_dummy.create()
    o_door_dummy.set_device_position(0)
    sq_bossbattle_boss01.set_objective(obj_bossbattle_hive)
    sq_bossbattle_boss01.set_task("0x82903A2F")
    sq_bossbattle_boss01.place()
    sq_bossbattle_boss01.activate_temperament("0x07882AA8")
    phogoth_chains_seat.seat(sq_bossbattle_boss01__ogre)
    pt_phogoth_prox.reset()
    sc_chains.wake()

# the chains let go when a player comes close, or after 90 s (ours)
script sc_chains():
    sleep_until_timeout(pt_phogoth_prox.is_triggered(), 90)  # open value: ours
    sleep(1.6)
    phogoth_chains_seat.release()
    sq_bossbattle_boss01.deactivate_temperament("0x07882AA8")

def begin_boss():
    o_door_dummy.set_device_position(1)
    sc_floor.wake()
    sc_adds.wake()
    sc_boss.wake()

script sc_floor():
    sq_bossbattle_hive01.set_objective(obj_bossbattle_hive)
    sq_bossbattle_hive01.set_task("0xF0BD0FA3")
    sq_bossbattle_hive01.place()
    sq_bossbattle_hive02.set_objective(obj_bossbattle_hive)
    sq_bossbattle_hive02.set_task("0xF0BD0FA3")
    sq_bossbattle_hive02.place()
    sq_bossbattle_snipers01.set_objective(obj_bossbattle_hive)
    sq_bossbattle_snipers01.set_task("0x18A8066A")
    sq_bossbattle_snipers01.place()
    sq_bossbattle_snipers02.set_objective(obj_bossbattle_hive)
    sq_bossbattle_snipers02.set_task("0xE419C3BA")
    sq_bossbattle_snipers02.place()
    sq_bossbattle_snipers03.set_objective(obj_bossbattle_hive)
    sq_bossbattle_snipers03.set_task("0xA70B5572")
    sq_bossbattle_snipers03.place()
    sleep(0.5)
    sq_bossbattle_hive03.set_objective(obj_bossbattle_hive)
    sq_bossbattle_hive03.set_task("0x9C9F9DAB")
    sq_bossbattle_hive03.place()
    sq_bossbattle_hive04.set_objective(obj_bossbattle_hive)
    sq_bossbattle_hive04.set_task("0x9C9F9DAB")
    sq_bossbattle_hive04.place()

script sc_adds():
    sleep(95)
    sq_bossbattle_snipers_reinf01.set_objective(obj_bossbattle_hive)
    sq_bossbattle_snipers_reinf01.set_task("0x2BEB3C63")
    sq_bossbattle_snipers_reinf01.place()
    sq_bossbattle_snipers_reinf02.set_objective(obj_bossbattle_hive)
    sq_bossbattle_snipers_reinf02.set_task("0xE419C3BA")
    sq_bossbattle_snipers_reinf02.place()
    sleep(35)
    sq_bossbattle_reinf01_2nd.set_objective(obj_bossbattle_hive)
    sq_bossbattle_reinf01_2nd.set_task("0xA098B5FA")
    sq_bossbattle_reinf01_2nd.place()
    sleep(20)
    sq_bossbattle_reinf01_3rd.set_objective(obj_bossbattle_hive)
    sq_bossbattle_reinf01_3rd.set_task("0xC2507157")
    sq_bossbattle_reinf01_3rd.place()
    sq_bossbattle_reinf01_4th.set_objective(obj_bossbattle_hive)
    sq_bossbattle_reinf01_4th.set_task("0xC2507157")
    sq_bossbattle_reinf01_4th.place()
    sleep(35)
    sq_bossbattle_ground01.set_objective(obj_bossbattle_hive)
    sq_bossbattle_ground01.set_task("0x950ECE24")
    sq_bossbattle_ground01.place()
    sq_bossbattle_ground02.set_objective(obj_bossbattle_hive)
    sq_bossbattle_ground02.set_task("0x950ECE24")
    sq_bossbattle_ground02.place()
    sleep(69)
    sq_bossbattle_reinf02_3rd.set_objective(obj_bossbattle_hive)
    sq_bossbattle_reinf02_3rd.set_task("0xA098B5F9")
    sq_bossbattle_reinf02_3rd.place()
    sq_bossbattle_reinf02_4th.set_objective(obj_bossbattle_hive)
    sq_bossbattle_reinf02_4th.set_task("0xA098B5F9")
    sq_bossbattle_reinf02_4th.place()

script sc_boss():
    wait_fall(sq_bossbattle_boss01__ogre)  # no cap once seen standing; never seen, it is let go after 30 s
    sc_adds.kill()
    sc_floor.kill()
    for sq in [sq_bossbattle_hive01, sq_bossbattle_hive02, sq_bossbattle_hive03, sq_bossbattle_hive04, sq_bossbattle_snipers01, sq_bossbattle_snipers02, sq_bossbattle_snipers03, sq_bossbattle_snipers_reinf01, sq_bossbattle_snipers_reinf02, sq_bossbattle_reinf01_2nd, sq_bossbattle_reinf01_3rd, sq_bossbattle_reinf01_4th, sq_bossbattle_reinf02_3rd, sq_bossbattle_reinf02_4th, sq_bossbattle_ground01, sq_bossbattle_ground02]:
        sq.kill()
    boss_down = true

def boss_dead():
    return boss_down

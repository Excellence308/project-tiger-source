# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_cosmo_m1_dome_a\act_cosmo_m1_dome_a\enc_dome_a_m1.es
#
# The dome's Hive: the bundle enc_dome_a_m1 (slice set 64), served by one run of the live capture
# once slice 64 is entered. Written, in the order that run serves them: the basement's placement
# (obj_placement_m1_o1b, an object with an interactable), the basement thrall and troopers
# (sq_hive_basement_thrall01, sq_hive_basement_troopers01), the basement door (o_door01), the four
# scare squads (sq_hive_scare02a to d), the second troopers (sq_hive_basement_troopers02), and the
# upper floor's squads (front, back, wizard and rush; their order there is run_upper's, not the
# capture's). Which objective each belongs to is ours; the group order is capture. The basement's
# flow follows the 56578 reference notes' order and timing, not the capture: once the keypad is
# used the console's device position is set to 0.4, 5.2 s later to 1, 1.1 s later the thrall and
# troopers are placed, 2.7 s later the door's device position is set to 1, 2.5 s later the scare
# squads come in three steps 0.5 s apart (02b; 02a and 02c; 02d); nothing opens or is placed
# before the use. The second troopers are placed once the basement is dead (ours; the reference
# places them from a player trigger, which is never on the wire). Not written: the first scare
# squad (sq_hive_scare01) and the tier-2 squads (sq_t2_*), which that run does not serve, the
# other spawn triggers and monitors (pt_*, pm_*; pt_upper_rush02_spawn, the trigger on the upper
# floor's far side, is written and the ending waits on it, as the original does, for at most 5 s,
# ours), the wave announce sequence and action point, the squad groups, the firing areas and what
# places any of them (trigger firing is never on the wire).

@activity_bundle("enc_dome_a_m1")
bool basement_done = false
object o_door01
trigger_volume tv_upper_rush02_spawn
player_trigger pt_upper_rush02_spawn bind(tv_upper_rush02_spawn)
trigger_volume tv_spawn_hive_intro01
player_trigger pt_spawn_hive_intro01 bind(tv_spawn_hive_intro01)
trigger_volume tv_spawn_hive_intro02
player_trigger pt_spawn_hive_intro02 bind(tv_spawn_hive_intro02)
trigger_volume tv_spawn_hive_intro02_force
player_trigger pt_spawn_hive_intro02_force bind(tv_spawn_hive_intro02_force)
trigger_volume tv_thrall_unfreeze
player_trigger pt_thrall_unfreeze bind(tv_thrall_unfreeze)
sequence seq_hive_wave_announce
objective obj_hive_dome_a01
squad sq_hive_scare02a
squad sq_hive_scare02b
squad sq_hive_scare02c
squad sq_hive_scare02d
squad sq_hive_basement_thrall01
squad sq_hive_basement_troopers01
squad sq_hive_basement_troopers02
squad sq_hive_upper_front01
squad sq_hive_upper_front02
squad sq_hive_upper_front03
squad sq_hive_upper_back01
squad sq_hive_upper_wizard01
squad sq_hive_upper_rush02
squad sq_hive_upper_back02
squad sq_hive_upper_rush01
act_cosmo_m1_dome_a_interact obj_placement_m1_o1b
act_cosmo_m1_dome_a_squadwait cw_0
act_cosmo_m1_dome_a_squadwait cw_1
act_cosmo_m1_dome_a_squadwait cw_2
act_cosmo_m1_dome_a_squadwait cw_3
act_cosmo_m1_dome_a_squadwait cw_4
act_cosmo_m1_dome_a_squadwait cw_5
act_cosmo_m1_dome_a_squadwait cw_6
act_cosmo_m1_dome_a_squadwait cw_7
act_cosmo_m1_dome_a_squadwait cw_8
act_cosmo_m1_dome_a_squadwait cw_9

# The wait on a squad (ours, see act_cosmo_m1_dome_a_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_hive_basement_thrall01:
        cw_0.mark()
    if sq == sq_hive_basement_troopers01:
        cw_1.mark()
    if sq == sq_hive_basement_troopers02:
        cw_2.mark()
    if sq == sq_hive_scare02a:
        cw_3.mark()
    if sq == sq_hive_scare02b:
        cw_4.mark()
    if sq == sq_hive_scare02c:
        cw_5.mark()
    if sq == sq_hive_scare02d:
        cw_6.mark()
    if sq == sq_hive_upper_front01:
        cw_7.mark()
    if sq == sq_hive_upper_front02:
        cw_8.mark()
    if sq == sq_hive_upper_front03:
        cw_9.mark()
    pass

def squad_gone(sq):
    if sq == sq_hive_basement_thrall01:
        return cw_0.gone(sq_hive_basement_thrall01, "sq_hive_basement_thrall01", false, "")
    if sq == sq_hive_basement_troopers01:
        return cw_1.gone(sq_hive_basement_troopers01, "sq_hive_basement_troopers01", false, "")
    if sq == sq_hive_basement_troopers02:
        return cw_2.gone(sq_hive_basement_troopers02, "sq_hive_basement_troopers02", false, "")
    if sq == sq_hive_scare02a:
        return cw_3.gone(sq_hive_scare02a, "sq_hive_scare02a", false, "")
    if sq == sq_hive_scare02b:
        return cw_4.gone(sq_hive_scare02b, "sq_hive_scare02b", false, "")
    if sq == sq_hive_scare02c:
        return cw_5.gone(sq_hive_scare02c, "sq_hive_scare02c", false, "")
    if sq == sq_hive_scare02d:
        return cw_6.gone(sq_hive_scare02d, "sq_hive_scare02d", false, "")
    if sq == sq_hive_upper_front01:
        return cw_7.gone(sq_hive_upper_front01, "sq_hive_upper_front01", false, "")
    if sq == sq_hive_upper_front02:
        return cw_8.gone(sq_hive_upper_front02, "sq_hive_upper_front02", false, "")
    if sq == sq_hive_upper_front03:
        return cw_9.gone(sq_hive_upper_front03, "sq_hive_upper_front03", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_hive_basement_thrall01, "sq_hive_basement_thrall01", false, "") or held
        held = cw_1.observe(sq_hive_basement_troopers01, "sq_hive_basement_troopers01", false, "") or held
        held = cw_2.observe(sq_hive_basement_troopers02, "sq_hive_basement_troopers02", false, "") or held
        held = cw_3.observe(sq_hive_scare02a, "sq_hive_scare02a", false, "") or held
        held = cw_4.observe(sq_hive_scare02b, "sq_hive_scare02b", false, "") or held
        held = cw_5.observe(sq_hive_scare02c, "sq_hive_scare02c", false, "") or held
        held = cw_6.observe(sq_hive_scare02d, "sq_hive_scare02d", false, "") or held
        held = cw_7.observe(sq_hive_upper_front01, "sq_hive_upper_front01", false, "") or held
        held = cw_8.observe(sq_hive_upper_front02, "sq_hive_upper_front02", false, "") or held
        held = cw_9.observe(sq_hive_upper_front03, "sq_hive_upper_front03", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_cosmo_m1_dome_a: no squad report from the game yet in this world: waits hold")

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

# Every squad of the encounter is pointed at the bundle's AI objective once, and each one that moves is tasked before it is placed: a placed
# squad without a task stands where it spawned (the squads ran at the player). The basement is one script and the upper floor two, walking the
# table in the generator. sq_hive_scare02a-d and sq_hive_upper_front01 get no task, as in the 56578 reference notes.
def begin_basement():
    sq_hive_basement_thrall01.set_objective(obj_hive_dome_a01)
    sq_hive_basement_troopers01.set_objective(obj_hive_dome_a01)
    sq_hive_basement_troopers02.set_objective(obj_hive_dome_a01)
    sq_hive_scare02a.set_objective(obj_hive_dome_a01)
    sq_hive_scare02b.set_objective(obj_hive_dome_a01)
    sq_hive_scare02c.set_objective(obj_hive_dome_a01)
    sq_hive_scare02d.set_objective(obj_hive_dome_a01)
    sq_hive_upper_back01.set_objective(obj_hive_dome_a01)
    sq_hive_upper_back02.set_objective(obj_hive_dome_a01)
    sq_hive_upper_front01.set_objective(obj_hive_dome_a01)
    sq_hive_upper_front02.set_objective(obj_hive_dome_a01)
    sq_hive_upper_front03.set_objective(obj_hive_dome_a01)
    sq_hive_upper_rush01.set_objective(obj_hive_dome_a01)
    sq_hive_upper_rush02.set_objective(obj_hive_dome_a01)
    sq_hive_upper_wizard01.set_objective(obj_hive_dome_a01)
    obj_placement_m1_o1b.arm()
    sc_basement.wake()
    lane_first_arrival.wake()
    lane_second_arrival.wake()
    lane_force_arrival.wake()

def placement_used():
    return obj_placement_m1_o1b.used()

script sc_basement():
    o_door01.create()
    sleep_until(obj_placement_m1_o1b.used())
    keypad = obj_placement_m1_o1b._object
    keypad.set_device_position(0.4)  # the 56578 reference notes' value
    sleep(5.2)  # the 56578 reference notes' timing, from one retail capture
    keypad.set_device_position(1)
    sleep(1.1)
    sq_hive_basement_thrall01.set_task("0x0A52BC0C")
    sq_hive_basement_troopers01.set_task("0x8F0587D7")
    place_squads([sq_hive_basement_thrall01, sq_hive_basement_troopers01], [])
    sleep(2.7)  # the 56578 reference notes' timing, from one retail capture
    o_door01.set_device_position(1)
    sleep(2.5)
    place_squads([sq_hive_scare02b], [])
    sleep(0.5)
    place_squads([sq_hive_scare02a, sq_hive_scare02c], [])
    sleep(0.5)
    place_squads([sq_hive_scare02d], [])
    sleep_until(squads_dead([sq_hive_basement_thrall01, sq_hive_basement_troopers01, sq_hive_basement_troopers02, sq_hive_scare02a, sq_hive_scare02b, sq_hive_scare02c, sq_hive_scare02d], []))
    basement_done = true

# the three arrival triggers each release their own lane, from the moment the basement is armed and whatever the others have done
script lane_first_arrival():
    pt_spawn_hive_intro01.reset()
    sleep_until(pt_spawn_hive_intro01.is_triggered())
    sq_hive_basement_thrall01.set_task("0xC0A49850")
    seq_hive_wave_announce.start()

script lane_second_arrival():
    pt_spawn_hive_intro02.reset()
    sleep_until(pt_spawn_hive_intro02.is_triggered())
    sq_hive_basement_troopers01.set_task("0x2B7C8518")

script lane_force_arrival():
    pt_spawn_hive_intro02_force.reset()
    sleep_until(pt_spawn_hive_intro02_force.is_triggered())
    sq_hive_basement_troopers02.set_task("0x8F0587DE")
    place_squads([sq_hive_basement_troopers02], [])
    sleep(3.4)
    sq_hive_basement_troopers01.set_task("0x2B7C8512")

def begin_upper():
    run_upper.wake()

# the first wave is there when the party arrives and the wizard comes, with the last rush, once it has fallen (the order gameplay videos of the
# original show)
script run_upper():
    pt_thrall_unfreeze.reset()
    sleep_until(pt_thrall_unfreeze.is_triggered())
    sq_hive_upper_front02.set_task("0xA422EB12")
    sq_hive_upper_front03.set_task("0x355B0386")
    sq_hive_upper_back01.set_task("0x8E05866A")
    place_squads([sq_hive_upper_front01, sq_hive_upper_front02, sq_hive_upper_front03, sq_hive_upper_back01], [])
    lane_upper_rush.wake()
    sleep_until_timeout(squads_dead([sq_hive_upper_front01, sq_hive_upper_front02, sq_hive_upper_front03], []), 90)  # ours: one stuck enemy must not stop the mission
    sq_hive_upper_wizard01.set_task("0x8F0587D6")
    sq_hive_upper_rush02.set_task("0x8F0587DA")
    sq_hive_upper_back02.set_task("0x537FECCB")
    place_squads([sq_hive_upper_wizard01, sq_hive_upper_rush02, sq_hive_upper_back02], [])
    sleep(1.2)
    sq_hive_upper_wizard01.set_task("0x8F0587D9")

# a lane of its own: an add, so nothing waits for it
script lane_upper_rush():
    sleep_until(squads_dead([sq_hive_upper_front01], []))
    sleep(1.8)
    sq_hive_upper_front02.set_task("0x8E058669")
    sq_hive_upper_front03.set_task("0x8E058669")
    sleep(3.5)
    sq_hive_upper_front02.set_task("0x8F0587DD")
    sq_hive_upper_front03.set_task("0x8F0587DD")
    sq_hive_upper_rush01.set_task("0x185D6C4D")
    place_squads([sq_hive_upper_rush01], [])

# the wizard has appeared, then is dead (the original's order: it waits for one alive, then for none)
def wizard_seen():
    return sq_hive_upper_wizard01.was_reported_alive()  # not alive_count(): it counts a placed squad before the game has shown it

def wizard_dead():
    return sq_hive_upper_wizard01.alive_count() == 0

# a player is in the trigger volume on the upper floor's far side
def far_side_reached():
    return pt_upper_rush02_spawn.is_triggered()

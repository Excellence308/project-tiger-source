# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_pug\mission_pug\bundle_85519f31.es
#
# The other squads: the bundle 0x85519f31 (served in every slice set of the world; no name found
# for it). Written: the 27 squads of it (the dropships, the Sepiks and worshipper squads, the boss
# dropships and reinforcement squads and the two gondola squads) and the climb and the Sepiks
# intro triggers (pt_climb_dropship, pt_sepiks_intro_front and pt_sepiks_intro_side), declared.
# Which phase each belongs to is inferred from the names (ours). Not written: the siva clouds, the
# gondola and boss door objects, the stim and signal objects, the iron tower gate and the two
# objectives: nothing says what places them.

@activity_bundle(0x85519f31)
bool worshippers_done = false
bool sepiks_done = false
bool boss_done = false
trigger_volume tv_climb_dropship
player_trigger pt_climb_dropship bind(tv_climb_dropship)
trigger_volume tv_sepiks_intro_front
player_trigger pt_sepiks_intro_front bind(tv_sepiks_intro_front)
trigger_volume tv_sepiks_intro_side
player_trigger pt_sepiks_intro_side bind(tv_sepiks_intro_side)
squad sq_gondola_1
squad sq_gondola_2
squad sq_dropship_gondola_destroy
squad sq_dropship_mtn_climb_1
squad sq_worshippers_intro
squad sq_dropship_1
squad sq_dropship_2
squad sq_dropship_3
squad sq_dropship_4
squad sq_dropship_5
squad sq_worshippers
squad sq_worshippers_reinforce
squad sq_sepiks
squad sq_boss_dropship_1
squad sq_boss_dropship_2
squad sq_boss_dropship_3
squad sq_boss_dropship_4
squad sq_boss_reinforce_1
squad sq_boss_reinforce_1b
squad sq_boss_reinforce_2
squad sq_boss_reinforce_2b
squad sq_boss_reinforce_3
squad sq_boss_reinforce_3b
squad sq_boss_reinforce_4
squad sq_boss_reinforce_4b
squad sq_worshippers_final
squad sq_sepiks_final
mission_pug_squadwait cw_0
mission_pug_squadwait cw_1
mission_pug_squadwait cw_2
mission_pug_squadwait cw_3
mission_pug_squadwait cw_4
mission_pug_squadwait cw_5
mission_pug_squadwait cw_6
mission_pug_squadwait cw_7
mission_pug_squadwait cw_8
mission_pug_squadwait cw_9
mission_pug_squadwait cw_10
mission_pug_squadwait cw_11
mission_pug_squadwait cw_12
mission_pug_squadwait cw_13
mission_pug_squadwait cw_14
mission_pug_squadwait cw_15
mission_pug_squadwait cw_16
mission_pug_squadwait cw_17
mission_pug_squadwait cw_18
mission_pug_squadwait cw_19
mission_pug_squadwait cw_20
mission_pug_squadwait cw_21
mission_pug_squadwait cw_22

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_pug_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_worshippers_intro:
        cw_0.mark()
    if sq == sq_dropship_1:
        cw_1.mark()
    if sq == sq_dropship_2:
        cw_2.mark()
    if sq == sq_dropship_3:
        cw_3.mark()
    if sq == sq_dropship_4:
        cw_4.mark()
    if sq == sq_dropship_5:
        cw_5.mark()
    if sq == sq_worshippers:
        cw_6.mark()
    if sq == sq_worshippers_reinforce:
        cw_7.mark()
    if sq == sq_sepiks:
        cw_8.mark()
    if sq == sq_boss_dropship_1:
        cw_9.mark()
    if sq == sq_boss_dropship_2:
        cw_10.mark()
    if sq == sq_boss_dropship_3:
        cw_11.mark()
    if sq == sq_boss_dropship_4:
        cw_12.mark()
    if sq == sq_boss_reinforce_1:
        cw_13.mark()
    if sq == sq_boss_reinforce_1b:
        cw_14.mark()
    if sq == sq_boss_reinforce_2:
        cw_15.mark()
    if sq == sq_boss_reinforce_2b:
        cw_16.mark()
    if sq == sq_boss_reinforce_3:
        cw_17.mark()
    if sq == sq_boss_reinforce_3b:
        cw_18.mark()
    if sq == sq_boss_reinforce_4:
        cw_19.mark()
    if sq == sq_boss_reinforce_4b:
        cw_20.mark()
    if sq == sq_worshippers_final:
        cw_21.mark()
    if sq == sq_sepiks_final:
        cw_22.mark()
    pass

def squad_gone(sq):
    if sq == sq_worshippers_intro:
        return cw_0.gone(sq_worshippers_intro, "sq_worshippers_intro", false, "")
    if sq == sq_dropship_1:
        return cw_1.skip("sq_dropship_1")
    if sq == sq_dropship_2:
        return cw_2.skip("sq_dropship_2")
    if sq == sq_dropship_3:
        return cw_3.skip("sq_dropship_3")
    if sq == sq_dropship_4:
        return cw_4.skip("sq_dropship_4")
    if sq == sq_dropship_5:
        return cw_5.skip("sq_dropship_5")
    if sq == sq_worshippers:
        return cw_6.gone(sq_worshippers, "sq_worshippers", false, "")
    if sq == sq_worshippers_reinforce:
        return cw_7.gone(sq_worshippers_reinforce, "sq_worshippers_reinforce", false, "")
    if sq == sq_sepiks:
        return cw_8.gone(sq_sepiks, "sq_sepiks", false, "")
    if sq == sq_boss_dropship_1:
        return cw_9.skip("sq_boss_dropship_1")
    if sq == sq_boss_dropship_2:
        return cw_10.skip("sq_boss_dropship_2")
    if sq == sq_boss_dropship_3:
        return cw_11.skip("sq_boss_dropship_3")
    if sq == sq_boss_dropship_4:
        return cw_12.skip("sq_boss_dropship_4")
    if sq == sq_boss_reinforce_1:
        return cw_13.gone(sq_boss_reinforce_1, "sq_boss_reinforce_1", false, "")
    if sq == sq_boss_reinforce_1b:
        return cw_14.gone(sq_boss_reinforce_1b, "sq_boss_reinforce_1b", false, "")
    if sq == sq_boss_reinforce_2:
        return cw_15.gone(sq_boss_reinforce_2, "sq_boss_reinforce_2", false, "")
    if sq == sq_boss_reinforce_2b:
        return cw_16.gone(sq_boss_reinforce_2b, "sq_boss_reinforce_2b", false, "")
    if sq == sq_boss_reinforce_3:
        return cw_17.gone(sq_boss_reinforce_3, "sq_boss_reinforce_3", false, "")
    if sq == sq_boss_reinforce_3b:
        return cw_18.gone(sq_boss_reinforce_3b, "sq_boss_reinforce_3b", false, "")
    if sq == sq_boss_reinforce_4:
        return cw_19.gone(sq_boss_reinforce_4, "sq_boss_reinforce_4", true, "in the last fight of this world, before its end")
    if sq == sq_boss_reinforce_4b:
        return cw_20.gone(sq_boss_reinforce_4b, "sq_boss_reinforce_4b", true, "in the last fight of this world, before its end")
    if sq == sq_worshippers_final:
        return cw_21.gone(sq_worshippers_final, "sq_worshippers_final", true, "in the last fight of this world, before its end")
    if sq == sq_sepiks_final:
        return cw_22.gone(sq_sepiks_final, "sq_sepiks_final", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_worshippers_intro, "sq_worshippers_intro", false, "") or held
        held = cw_6.observe(sq_worshippers, "sq_worshippers", false, "") or held
        held = cw_7.observe(sq_worshippers_reinforce, "sq_worshippers_reinforce", false, "") or held
        held = cw_8.observe(sq_sepiks, "sq_sepiks", false, "") or held
        held = cw_13.observe(sq_boss_reinforce_1, "sq_boss_reinforce_1", false, "") or held
        held = cw_14.observe(sq_boss_reinforce_1b, "sq_boss_reinforce_1b", false, "") or held
        held = cw_15.observe(sq_boss_reinforce_2, "sq_boss_reinforce_2", false, "") or held
        held = cw_16.observe(sq_boss_reinforce_2b, "sq_boss_reinforce_2b", false, "") or held
        held = cw_17.observe(sq_boss_reinforce_3, "sq_boss_reinforce_3", false, "") or held
        held = cw_18.observe(sq_boss_reinforce_3b, "sq_boss_reinforce_3b", false, "") or held
        held = cw_19.observe(sq_boss_reinforce_4, "sq_boss_reinforce_4", true, "in the last fight of this world, before its end") or held
        held = cw_20.observe(sq_boss_reinforce_4b, "sq_boss_reinforce_4b", true, "in the last fight of this world, before its end") or held
        held = cw_21.observe(sq_worshippers_final, "sq_worshippers_final", true, "in the last fight of this world, before its end") or held
        held = cw_22.observe(sq_sepiks_final, "sq_sepiks_final", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_pug: no squad report from the game yet in this world: waits hold")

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

def begin_gondola():
    sc_gondola.wake()

script sc_gondola():
    place_squads([sq_gondola_1, sq_gondola_2], [])
    place_squads([sq_dropship_gondola_destroy], [])

def begin_climb():
    sc_climb.wake()

script sc_climb():
    pt_climb_dropship.reset()
    sleep_until(pt_climb_dropship.is_triggered())
    place_squads([sq_dropship_mtn_climb_1], [])

def begin_worshippers():
    sc_worshippers.wake()

script sc_worshippers():
    place_squads([sq_worshippers_intro], [])
    sleep_until(squads_dead([sq_worshippers_intro], []))
    place_squads([sq_dropship_1, sq_dropship_2, sq_dropship_3, sq_dropship_4, sq_dropship_5], [])
    sleep_until(squads_dead([sq_dropship_1, sq_dropship_2, sq_dropship_3, sq_dropship_4, sq_dropship_5], []))
    place_squads([sq_worshippers, sq_worshippers_reinforce], [])
    sleep_until(squads_dead([sq_worshippers, sq_worshippers_reinforce], []))
    worshippers_done = true

def worshippers_cleared():
    return worshippers_done

def begin_sepiks():
    sc_sepiks.wake()

script sc_sepiks():
    place_squads([sq_sepiks], [])
    sleep_until(squads_dead([sq_sepiks], []))
    sepiks_done = true

def sepiks_cleared():
    return sepiks_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    place_squads([sq_boss_dropship_1, sq_boss_dropship_2, sq_boss_dropship_3, sq_boss_dropship_4], [])
    sleep_until(squads_dead([sq_boss_dropship_1, sq_boss_dropship_2, sq_boss_dropship_3, sq_boss_dropship_4], []))
    place_squads([sq_boss_reinforce_1, sq_boss_reinforce_1b], [])
    sleep_until(squads_dead([sq_boss_reinforce_1, sq_boss_reinforce_1b], []))
    place_squads([sq_boss_reinforce_2, sq_boss_reinforce_2b], [])
    sleep_until(squads_dead([sq_boss_reinforce_2, sq_boss_reinforce_2b], []))
    place_squads([sq_boss_reinforce_3, sq_boss_reinforce_3b], [])
    sleep_until(squads_dead([sq_boss_reinforce_3, sq_boss_reinforce_3b], []))
    place_squads([sq_boss_reinforce_4, sq_boss_reinforce_4b], [])
    sleep_until(squads_dead([sq_boss_reinforce_4, sq_boss_reinforce_4b], []))
    place_squads([sq_worshippers_final, sq_sepiks_final], [])
    sleep_until(squads_dead([sq_worshippers_final, sq_sepiks_final], []))
    boss_done = true

def boss_cleared():
    return boss_done

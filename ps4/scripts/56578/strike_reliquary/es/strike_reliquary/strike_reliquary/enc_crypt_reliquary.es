# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_reliquary\strike_reliquary\enc_crypt_reliquary.es
#
# The crypt: the encounter of fodder_crypt and kill_crypt, in the bundle whose group id is
# 0xd420fc29 (slice set 40, region crypt; its name was not found, so the file name is ours).
# Three stages of Fallen fodder (minigunners, exploders, snipers), the two servitors of the
# intro, and the boss fight: the Fallen variable squads, then the anchor squad with its ultra
# (the row is named test_squad_anchor in the content; that it is the boss is our reading and
# stays open: it has the only ultra of the bundle). The Taken variable squads (names with taken)
# are not placed. Authored from the row names; the order of the squads is ours. Not written: the
# shank spawn machines, the covers, shank doors, capacitors and arcs, the slide and freeze
# hop-ons, the boss arena monitor, the blight prefab and the Taken mines.

@activity_bundle(0xD420FC29)
bool fodder_done = false
bool intro_done = false
bool boss_done = false
object o_crypt_entrance_door
squad sq_stage1_minigunners
squad sq_stage1_minigunners_1
squad sq_stage1_minigunners_2
squad sq_stage1_minigunners_3
squad sq_stage1_minigunners_4
squad sq_stage1_minigunners_5
squad sq_stage1_minigunners_6
squad sq_stage1_minigunners_7
squad sq_stage2_exploders
squad sq_stage2_exploders_1
squad sq_stage2_exploders_2
squad sq_stage2_exploders_3
squad sq_stage2_exploders_4
squad sq_stage2_exploders_5
squad sq_stage2_exploders_6
squad sq_stage2_exploders_7
squad sq_stage3_snipers
squad sq_stage3_snipers_1
squad sq_stage3_snipers_2
squad sq_stage3_snipers_3
squad sq_stage3_snipers_4
squad sq_stage3_snipers_5
squad test_squad_anchor
squad_member test_squad_anchor__ultra
squad sq_fallen_variable
squad sq_fallen_variable_1
squad sq_fallen_variable_2
squad sq_fallen_variable_2a
squad sq_intro_servitor_1
squad sq_intro_servitor_2
strike_reliquary_squadwait cw_0
strike_reliquary_squadwait cw_1
strike_reliquary_squadwait cw_2
strike_reliquary_squadwait cw_3
strike_reliquary_squadwait cw_4
strike_reliquary_squadwait cw_5
strike_reliquary_squadwait cw_6
strike_reliquary_squadwait cw_7
strike_reliquary_squadwait cw_8
strike_reliquary_squadwait cw_9
strike_reliquary_squadwait cw_10
strike_reliquary_squadwait cw_11
strike_reliquary_squadwait cw_12
strike_reliquary_squadwait cw_13
strike_reliquary_squadwait cw_14
strike_reliquary_squadwait cw_15
strike_reliquary_squadwait cw_16
strike_reliquary_squadwait cw_17
strike_reliquary_squadwait cw_18
strike_reliquary_squadwait cw_19
strike_reliquary_squadwait cw_20
strike_reliquary_squadwait cw_21
strike_reliquary_squadwait cw_22
strike_reliquary_squadwait cw_23
strike_reliquary_squadwait cw_24
strike_reliquary_squadwait cw_25
strike_reliquary_squadwait cw_26
strike_reliquary_squadwait cw_27

# The wait on a squad (ours, see strike_reliquary_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_stage1_minigunners:
        cw_0.mark()
    if sq == sq_stage1_minigunners_1:
        cw_1.mark()
    if sq == sq_stage1_minigunners_2:
        cw_2.mark()
    if sq == sq_stage1_minigunners_3:
        cw_3.mark()
    if sq == sq_stage1_minigunners_4:
        cw_4.mark()
    if sq == sq_stage1_minigunners_5:
        cw_5.mark()
    if sq == sq_stage1_minigunners_6:
        cw_6.mark()
    if sq == sq_stage1_minigunners_7:
        cw_7.mark()
    if sq == sq_stage2_exploders:
        cw_8.mark()
    if sq == sq_stage2_exploders_1:
        cw_9.mark()
    if sq == sq_stage2_exploders_2:
        cw_10.mark()
    if sq == sq_stage2_exploders_3:
        cw_11.mark()
    if sq == sq_stage2_exploders_4:
        cw_12.mark()
    if sq == sq_stage2_exploders_5:
        cw_13.mark()
    if sq == sq_stage2_exploders_6:
        cw_14.mark()
    if sq == sq_stage2_exploders_7:
        cw_15.mark()
    if sq == sq_stage3_snipers:
        cw_16.mark()
    if sq == sq_stage3_snipers_1:
        cw_17.mark()
    if sq == sq_stage3_snipers_2:
        cw_18.mark()
    if sq == sq_stage3_snipers_3:
        cw_19.mark()
    if sq == sq_stage3_snipers_4:
        cw_20.mark()
    if sq == sq_stage3_snipers_5:
        cw_21.mark()
    if sq == sq_intro_servitor_1:
        cw_22.mark()
    if sq == sq_intro_servitor_2:
        cw_23.mark()
    if sq == sq_fallen_variable:
        cw_24.mark()
    if sq == sq_fallen_variable_1:
        cw_25.mark()
    if sq == sq_fallen_variable_2:
        cw_26.mark()
    if sq == sq_fallen_variable_2a:
        cw_27.mark()
    pass

def squad_gone(sq):
    if sq == sq_stage1_minigunners:
        return cw_0.gone(sq_stage1_minigunners, "sq_stage1_minigunners", false, "")
    if sq == sq_stage1_minigunners_1:
        return cw_1.gone(sq_stage1_minigunners_1, "sq_stage1_minigunners_1", false, "")
    if sq == sq_stage1_minigunners_2:
        return cw_2.gone(sq_stage1_minigunners_2, "sq_stage1_minigunners_2", false, "")
    if sq == sq_stage1_minigunners_3:
        return cw_3.gone(sq_stage1_minigunners_3, "sq_stage1_minigunners_3", false, "")
    if sq == sq_stage1_minigunners_4:
        return cw_4.gone(sq_stage1_minigunners_4, "sq_stage1_minigunners_4", false, "")
    if sq == sq_stage1_minigunners_5:
        return cw_5.gone(sq_stage1_minigunners_5, "sq_stage1_minigunners_5", false, "")
    if sq == sq_stage1_minigunners_6:
        return cw_6.gone(sq_stage1_minigunners_6, "sq_stage1_minigunners_6", false, "")
    if sq == sq_stage1_minigunners_7:
        return cw_7.gone(sq_stage1_minigunners_7, "sq_stage1_minigunners_7", false, "")
    if sq == sq_stage2_exploders:
        return cw_8.gone(sq_stage2_exploders, "sq_stage2_exploders", false, "")
    if sq == sq_stage2_exploders_1:
        return cw_9.gone(sq_stage2_exploders_1, "sq_stage2_exploders_1", false, "")
    if sq == sq_stage2_exploders_2:
        return cw_10.gone(sq_stage2_exploders_2, "sq_stage2_exploders_2", false, "")
    if sq == sq_stage2_exploders_3:
        return cw_11.gone(sq_stage2_exploders_3, "sq_stage2_exploders_3", false, "")
    if sq == sq_stage2_exploders_4:
        return cw_12.gone(sq_stage2_exploders_4, "sq_stage2_exploders_4", false, "")
    if sq == sq_stage2_exploders_5:
        return cw_13.gone(sq_stage2_exploders_5, "sq_stage2_exploders_5", false, "")
    if sq == sq_stage2_exploders_6:
        return cw_14.gone(sq_stage2_exploders_6, "sq_stage2_exploders_6", false, "")
    if sq == sq_stage2_exploders_7:
        return cw_15.gone(sq_stage2_exploders_7, "sq_stage2_exploders_7", false, "")
    if sq == sq_stage3_snipers:
        return cw_16.gone(sq_stage3_snipers, "sq_stage3_snipers", false, "")
    if sq == sq_stage3_snipers_1:
        return cw_17.gone(sq_stage3_snipers_1, "sq_stage3_snipers_1", false, "")
    if sq == sq_stage3_snipers_2:
        return cw_18.gone(sq_stage3_snipers_2, "sq_stage3_snipers_2", false, "")
    if sq == sq_stage3_snipers_3:
        return cw_19.gone(sq_stage3_snipers_3, "sq_stage3_snipers_3", false, "")
    if sq == sq_stage3_snipers_4:
        return cw_20.gone(sq_stage3_snipers_4, "sq_stage3_snipers_4", false, "")
    if sq == sq_stage3_snipers_5:
        return cw_21.gone(sq_stage3_snipers_5, "sq_stage3_snipers_5", false, "")
    if sq == sq_intro_servitor_1:
        return cw_22.gone(sq_intro_servitor_1, "sq_intro_servitor_1", false, "")
    if sq == sq_intro_servitor_2:
        return cw_23.gone(sq_intro_servitor_2, "sq_intro_servitor_2", false, "")
    if sq == sq_fallen_variable:
        return cw_24.gone(sq_fallen_variable, "sq_fallen_variable", true, "in the last fight of this world, before its end")
    if sq == sq_fallen_variable_1:
        return cw_25.gone(sq_fallen_variable_1, "sq_fallen_variable_1", true, "in the last fight of this world, before its end")
    if sq == sq_fallen_variable_2:
        return cw_26.gone(sq_fallen_variable_2, "sq_fallen_variable_2", true, "in the last fight of this world, before its end")
    if sq == sq_fallen_variable_2a:
        return cw_27.gone(sq_fallen_variable_2a, "sq_fallen_variable_2a", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_stage1_minigunners, "sq_stage1_minigunners", false, "") or held
        held = cw_1.observe(sq_stage1_minigunners_1, "sq_stage1_minigunners_1", false, "") or held
        held = cw_2.observe(sq_stage1_minigunners_2, "sq_stage1_minigunners_2", false, "") or held
        held = cw_3.observe(sq_stage1_minigunners_3, "sq_stage1_minigunners_3", false, "") or held
        held = cw_4.observe(sq_stage1_minigunners_4, "sq_stage1_minigunners_4", false, "") or held
        held = cw_5.observe(sq_stage1_minigunners_5, "sq_stage1_minigunners_5", false, "") or held
        held = cw_6.observe(sq_stage1_minigunners_6, "sq_stage1_minigunners_6", false, "") or held
        held = cw_7.observe(sq_stage1_minigunners_7, "sq_stage1_minigunners_7", false, "") or held
        held = cw_8.observe(sq_stage2_exploders, "sq_stage2_exploders", false, "") or held
        held = cw_9.observe(sq_stage2_exploders_1, "sq_stage2_exploders_1", false, "") or held
        held = cw_10.observe(sq_stage2_exploders_2, "sq_stage2_exploders_2", false, "") or held
        held = cw_11.observe(sq_stage2_exploders_3, "sq_stage2_exploders_3", false, "") or held
        held = cw_12.observe(sq_stage2_exploders_4, "sq_stage2_exploders_4", false, "") or held
        held = cw_13.observe(sq_stage2_exploders_5, "sq_stage2_exploders_5", false, "") or held
        held = cw_14.observe(sq_stage2_exploders_6, "sq_stage2_exploders_6", false, "") or held
        held = cw_15.observe(sq_stage2_exploders_7, "sq_stage2_exploders_7", false, "") or held
        held = cw_16.observe(sq_stage3_snipers, "sq_stage3_snipers", false, "") or held
        held = cw_17.observe(sq_stage3_snipers_1, "sq_stage3_snipers_1", false, "") or held
        held = cw_18.observe(sq_stage3_snipers_2, "sq_stage3_snipers_2", false, "") or held
        held = cw_19.observe(sq_stage3_snipers_3, "sq_stage3_snipers_3", false, "") or held
        held = cw_20.observe(sq_stage3_snipers_4, "sq_stage3_snipers_4", false, "") or held
        held = cw_21.observe(sq_stage3_snipers_5, "sq_stage3_snipers_5", false, "") or held
        held = cw_22.observe(sq_intro_servitor_1, "sq_intro_servitor_1", false, "") or held
        held = cw_23.observe(sq_intro_servitor_2, "sq_intro_servitor_2", false, "") or held
        held = cw_24.observe(sq_fallen_variable, "sq_fallen_variable", true, "in the last fight of this world, before its end") or held
        held = cw_25.observe(sq_fallen_variable_1, "sq_fallen_variable_1", true, "in the last fight of this world, before its end") or held
        held = cw_26.observe(sq_fallen_variable_2, "sq_fallen_variable_2", true, "in the last fight of this world, before its end") or held
        held = cw_27.observe(sq_fallen_variable_2a, "sq_fallen_variable_2a", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_reliquary: no squad report from the game yet in this world: waits hold")

def place_group(squads):
    for sq in squads:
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

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def begin_fodder():
    # the way into the crypt: stand-in, opened as the phase that walks in starts and never shut
    o_crypt_entrance_door.create()
    o_crypt_entrance_door.set_device_position(1)
    sc_fodder.wake()

script sc_fodder():
    fight([sq_stage1_minigunners, sq_stage1_minigunners_1, sq_stage1_minigunners_2, sq_stage1_minigunners_3, sq_stage1_minigunners_4, sq_stage1_minigunners_5, sq_stage1_minigunners_6, sq_stage1_minigunners_7])
    fight([sq_stage2_exploders, sq_stage2_exploders_1, sq_stage2_exploders_2, sq_stage2_exploders_3, sq_stage2_exploders_4, sq_stage2_exploders_5, sq_stage2_exploders_6, sq_stage2_exploders_7])
    fight([sq_stage3_snipers, sq_stage3_snipers_1, sq_stage3_snipers_2, sq_stage3_snipers_3, sq_stage3_snipers_4, sq_stage3_snipers_5])
    fodder_done = true

def fodder_cleared():
    return fodder_done

def begin_intro():
    sc_intro.wake()

script sc_intro():
    fight([sq_intro_servitor_1, sq_intro_servitor_2])
    intro_done = true

def intro_cleared():
    return intro_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    fight([sq_fallen_variable, sq_fallen_variable_1, sq_fallen_variable_2, sq_fallen_variable_2a])
    place_group([test_squad_anchor])
    wait_fall(test_squad_anchor__ultra)
    boss_done = true

def boss_dead():
    return boss_done

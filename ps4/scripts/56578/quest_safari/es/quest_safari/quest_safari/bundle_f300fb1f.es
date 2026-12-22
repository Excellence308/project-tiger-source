# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_safari\quest_safari\bundle_f300fb1f.es
#
# The bridge: the bundle 0xf300fb1f (slice set 128; no name found for it). Written: the squads one
# run of the live capture shows change after the party enters slice 128, in that order: the intro
# wave prefab's six squads and the intro snipe prefab's two; the guards of the first, second and
# third outposts (a and b), the fourth outpost's guard a; the spear captain and his second squad;
# the three captains' add squads (a and b); the left captain with the first rush squad, the right
# captain with the second, the intro captain with the third; and the second squads of the intro,
# left and right captains; and the outer trigger with its volume (pt_outer), declared and not
# waited on (what it gates is not observed). Which objective each belongs to is ours. Not written:
# the dreg squads and the captain squad, the finale objective, the six vex security prefabs
# (destruct objects, sounds, hop-ons and filters), the damage hop-on, the two filters, the main
# trigger and the kill volumes, the prefabs' objectives and monitors: one run of the live capture
# does not show them change and what places them is not in the rows.

@activity_bundle(0xf300fb1f)
bool intro_cleared = false
bool oracles_cleared = false
bool captains_cleared = false
trigger_volume tv_outer
player_trigger pt_outer bind(tv_outer)
objective main_objective
objective objective_finale
squad sq_or_1_guard_a
squad sq_or_2_guard_a
squad sq_or_3_guard_a
squad sq_or_4_guard_a
squad sq_or_1_guard_b
squad sq_or_2_guard_b
squad sq_or_3_guard_b
squad sq_spear_cap
squad sq_spear_cap_a
squad sq_cap_left
squad sq_cap_right
squad sq_intro_cap
squad sq_cap_add_1_a
squad sq_cap_add_1_b
squad sq_cap_add_2_a
squad sq_cap_add_2_b
squad sq_cap_add_3_a
squad sq_cap_add_3_b
squad sq_cap_add_1_rush
squad sq_cap_add_2_rush
squad sq_cap_add_3_rush
quest_safari_prefab6 enc_intro_wave
quest_safari_prefab2 enc_intro_snipe
quest_safari_squadwait cw_0
quest_safari_squadwait cw_1
quest_safari_squadwait cw_2
quest_safari_squadwait cw_3
quest_safari_squadwait cw_4
quest_safari_squadwait cw_5
quest_safari_squadwait cw_6
quest_safari_squadwait cw_7
quest_safari_squadwait cw_8
quest_safari_squadwait cw_9
quest_safari_squadwait cw_10
quest_safari_squadwait cw_11
quest_safari_squadwait cw_12
quest_safari_squadwait cw_13
quest_safari_squadwait cw_14

# The wait on a squad (ours, see quest_safari_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_or_1_guard_a:
        cw_0.mark()
    if sq == sq_or_1_guard_b:
        cw_1.mark()
    if sq == sq_or_2_guard_a:
        cw_2.mark()
    if sq == sq_or_2_guard_b:
        cw_3.mark()
    if sq == sq_or_3_guard_a:
        cw_4.mark()
    if sq == sq_or_3_guard_b:
        cw_5.mark()
    if sq == sq_or_4_guard_a:
        cw_6.mark()
    if sq == sq_spear_cap:
        cw_7.mark()
    if sq == sq_cap_left:
        cw_8.mark()
    if sq == sq_cap_right:
        cw_9.mark()
    if sq == sq_intro_cap:
        cw_10.mark()
    if sq == sq_cap_add_1_a:
        cw_11.mark()
    if sq == sq_cap_add_1_b:
        cw_12.mark()
    if sq == sq_cap_add_2_a:
        cw_13.mark()
    if sq == sq_cap_add_2_b:
        cw_14.mark()
    pass

def squad_gone(sq):
    if sq == sq_or_1_guard_a:
        return cw_0.gone(sq_or_1_guard_a, "sq_or_1_guard_a", false, "")
    if sq == sq_or_1_guard_b:
        return cw_1.gone(sq_or_1_guard_b, "sq_or_1_guard_b", false, "")
    if sq == sq_or_2_guard_a:
        return cw_2.gone(sq_or_2_guard_a, "sq_or_2_guard_a", false, "")
    if sq == sq_or_2_guard_b:
        return cw_3.gone(sq_or_2_guard_b, "sq_or_2_guard_b", false, "")
    if sq == sq_or_3_guard_a:
        return cw_4.gone(sq_or_3_guard_a, "sq_or_3_guard_a", false, "")
    if sq == sq_or_3_guard_b:
        return cw_5.gone(sq_or_3_guard_b, "sq_or_3_guard_b", false, "")
    if sq == sq_or_4_guard_a:
        return cw_6.gone(sq_or_4_guard_a, "sq_or_4_guard_a", false, "")
    if sq == sq_spear_cap:
        return cw_7.gone(sq_spear_cap, "sq_spear_cap", false, "")
    if sq == sq_cap_left:
        return cw_8.gone(sq_cap_left, "sq_cap_left", false, "")
    if sq == sq_cap_right:
        return cw_9.gone(sq_cap_right, "sq_cap_right", true, "in the last fight of this world, before its end")
    if sq == sq_intro_cap:
        return cw_10.gone(sq_intro_cap, "sq_intro_cap", true, "in the last fight of this world, before its end")
    if sq == sq_cap_add_1_a:
        return cw_11.gone(sq_cap_add_1_a, "sq_cap_add_1_a", false, "")
    if sq == sq_cap_add_1_b:
        return cw_12.gone(sq_cap_add_1_b, "sq_cap_add_1_b", false, "")
    if sq == sq_cap_add_2_a:
        return cw_13.gone(sq_cap_add_2_a, "sq_cap_add_2_a", false, "")
    if sq == sq_cap_add_2_b:
        return cw_14.gone(sq_cap_add_2_b, "sq_cap_add_2_b", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_or_1_guard_a, "sq_or_1_guard_a", false, "") or held
        held = cw_1.observe(sq_or_1_guard_b, "sq_or_1_guard_b", false, "") or held
        held = cw_2.observe(sq_or_2_guard_a, "sq_or_2_guard_a", false, "") or held
        held = cw_3.observe(sq_or_2_guard_b, "sq_or_2_guard_b", false, "") or held
        held = cw_4.observe(sq_or_3_guard_a, "sq_or_3_guard_a", false, "") or held
        held = cw_5.observe(sq_or_3_guard_b, "sq_or_3_guard_b", false, "") or held
        held = cw_6.observe(sq_or_4_guard_a, "sq_or_4_guard_a", false, "") or held
        held = cw_7.observe(sq_spear_cap, "sq_spear_cap", false, "") or held
        held = cw_8.observe(sq_cap_left, "sq_cap_left", false, "") or held
        held = cw_9.observe(sq_cap_right, "sq_cap_right", true, "in the last fight of this world, before its end") or held
        held = cw_10.observe(sq_intro_cap, "sq_intro_cap", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(sq_cap_add_1_a, "sq_cap_add_1_a", false, "") or held
        held = cw_12.observe(sq_cap_add_1_b, "sq_cap_add_1_b", false, "") or held
        held = cw_13.observe(sq_cap_add_2_a, "sq_cap_add_2_a", false, "") or held
        held = cw_14.observe(sq_cap_add_2_b, "sq_cap_add_2_b", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_safari: no squad report from the game yet in this world: waits hold")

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

def begin_intro():
    begin_intro_0.wake()

script begin_intro_0():
    pt_outer.reset()
    sleep_until(pt_outer.is_triggered())
    sleep(1)
    enc_intro_wave.place_all()
    enc_intro_snipe.place_all()
    enc_intro_wave.arm(0, "0x2B7C851A")
    enc_intro_wave.arm(1, "0x2B7C8518")
    enc_intro_wave.arm(2, "0x2B7C851E")
    enc_intro_wave.arm(3, "0x2B7C851C")
    enc_intro_wave.arm(4, "0x2B7C8512")
    enc_intro_wave.arm(5, "0x8F0587DF")
    enc_intro_snipe.arm(0, "0xA422EB12")
    enc_intro_snipe.arm(1, "0x2B7C8519")
    sleep_until(enc_intro_wave.dead() and enc_intro_snipe.dead())
    intro_cleared = true

def is_intro_cleared():
    return intro_cleared

def begin_oracles():
    begin_oracles_0.wake()

script begin_oracles_0():
    sq_or_1_guard_a.set_objective(main_objective)
    sq_or_1_guard_a.set_task("0x2B7C8518")
    carry_mark(sq_or_1_guard_a)
    sq_or_1_guard_a.place()
    sleep(5)
    sq_or_2_guard_a.set_objective(main_objective)
    sq_or_2_guard_a.set_task("0x2B7C851F")
    carry_mark(sq_or_2_guard_a)
    sq_or_2_guard_a.place()
    sq_or_3_guard_a.set_objective(main_objective)
    sq_or_3_guard_a.set_task("0x2B7C851E")
    carry_mark(sq_or_3_guard_a)
    sq_or_3_guard_a.place()
    sleep(5)
    sq_or_4_guard_a.set_objective(main_objective)
    sq_or_4_guard_a.set_task("0x2B7C851D")
    carry_mark(sq_or_4_guard_a)
    sq_or_4_guard_a.place()
    sq_or_1_guard_b.set_objective(main_objective)
    sq_or_1_guard_b.set_task("0x2B7C851C")
    carry_mark(sq_or_1_guard_b)
    sq_or_1_guard_b.place()
    sleep(4)
    sq_or_2_guard_b.set_objective(main_objective)
    sq_or_2_guard_b.set_task("0x2B7C8513")
    carry_mark(sq_or_2_guard_b)
    sq_or_2_guard_b.place()
    sleep(4)
    sq_or_3_guard_b.set_objective(main_objective)
    sq_or_3_guard_b.set_task("0x2B7C8512")
    carry_mark(sq_or_3_guard_b)
    sq_or_3_guard_b.place()
    sleep_until(squads_dead([sq_or_1_guard_a, sq_or_1_guard_b, sq_or_2_guard_a, sq_or_2_guard_b, sq_or_3_guard_a, sq_or_3_guard_b, sq_or_4_guard_a], []))
    oracles_cleared = true

def is_oracles_cleared():
    return oracles_cleared

def begin_captains():
    begin_captains_0.wake()
    begin_captains_1.wake()

script begin_captains_0():
    sq_spear_cap.set_objective(objective_finale)
    sq_spear_cap.set_task("0x2B7C851E")
    carry_mark(sq_spear_cap)
    sq_spear_cap.place()
    sq_spear_cap_a.set_objective(objective_finale)
    sq_spear_cap_a.set_task("0x8F0587DF")
    sq_spear_cap_a.place()
    sq_cap_add_1_a.set_objective(objective_finale)
    sq_cap_add_1_a.set_task("0xA422EB12")
    carry_mark(sq_cap_add_1_a)
    sq_cap_add_1_a.place()
    sq_cap_add_1_b.set_objective(objective_finale)
    sq_cap_add_1_b.set_task("0x2B7C851D")
    carry_mark(sq_cap_add_1_b)
    sq_cap_add_1_b.place()
    sleep_until(squads_dead([sq_spear_cap], []))
    sq_cap_add_1_rush.set_objective(objective_finale)
    sq_cap_add_1_rush.set_task("0x8F0587D8")
    sq_cap_add_1_rush.place()
    sq_cap_left.set_objective(main_objective)
    sq_cap_left.set_task("0xA422EB12")
    carry_mark(sq_cap_left)
    sq_cap_left.place()
    sleep_until(squads_dead([sq_cap_left], []))
    sq_cap_add_2_rush.set_objective(objective_finale)
    sq_cap_add_2_rush.set_task("0x8F0587D8")
    sq_cap_add_2_rush.place()
    sq_cap_right.set_objective(main_objective)
    sq_cap_right.set_task("0x2B7C851A")
    carry_mark(sq_cap_right)
    sq_cap_right.place()
    sleep_until(squads_dead([sq_cap_right], []))
    sleep(3.5)
    sq_cap_add_3_rush.set_objective(objective_finale)
    sq_cap_add_3_rush.set_task("0x8F0587D8")
    sq_cap_add_3_rush.place()
    sq_intro_cap.set_objective(main_objective)
    sq_intro_cap.set_task("0x2B7C8519")
    carry_mark(sq_intro_cap)
    sq_intro_cap.place()
    sleep_until(squads_dead([sq_intro_cap], []))
    sleep(1)
    captains_cleared = true

script begin_captains_1():
    sleep_until(squads_dead([sq_cap_add_1_a, sq_cap_add_1_b], []))
    sq_cap_add_2_a.set_objective(objective_finale)
    sq_cap_add_2_a.set_task("0x2B7C851C")
    carry_mark(sq_cap_add_2_a)
    sq_cap_add_2_a.place()
    sq_cap_add_2_b.set_objective(objective_finale)
    sq_cap_add_2_b.set_task("0x8F0587DA")
    carry_mark(sq_cap_add_2_b)
    sq_cap_add_2_b.place()
    sleep_until(squads_dead([sq_cap_add_2_a, sq_cap_add_2_b], []))
    sq_cap_add_3_a.set_objective(objective_finale)
    sq_cap_add_3_a.set_task("0x8F0587DD")
    sq_cap_add_3_a.place()
    sq_cap_add_3_b.set_objective(objective_finale)
    sq_cap_add_3_b.set_task("0x8F0587DB")
    sq_cap_add_3_b.place()

def is_captains_cleared():
    return captains_cleared

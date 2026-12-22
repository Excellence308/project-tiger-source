# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_hydrogen\quest_hydrogen\bundle_c16fc9ec.es
#
# The Prime's Path (244). Phase and wave order are ours, inferred from 56578 names and slice
# membership. Fight the gatehouse boss and the numbered warbase waves. Reinforcement flights are
# not scripted.

@activity_bundle(0xc16fc9ec)
bool attack_done = false
static_array<squad, 2> wave00_primary_squads
static_array<squad, 1> wave00_secondary_squads
static_array<squad, 2> wave00_anchor_squads
static_array<squad, 2> wave01_primary_squads
static_array<squad, 2> wave01_secondary_squads
static_array<squad, 1> wave01_primary_squads_b
static_array<squad, 1> wave01_anchor_squads_b
static_array<squad, 1> wave02_secondary_squads
static_array<squad, 1> wave02_anchor_squads
static_array<squad, 4> wave03_primary_squads
static_array<squad, 2> wave03_anchor_squads
static_array<squad, 1> wave04_secondary_squads
static_array<squad, 2> wave04_primary_squads_b
squad wave05_boss_squad
static_array<squad, 5> wave05_primary_squads
quest_hydrogen_squadwait cw_0
quest_hydrogen_squadwait cw_1
quest_hydrogen_squadwait cw_2
quest_hydrogen_squadwait cw_3
quest_hydrogen_squadwait cw_4
quest_hydrogen_squadwait cw_5
quest_hydrogen_squadwait cw_6
quest_hydrogen_squadwait cw_7
quest_hydrogen_squadwait cw_8
quest_hydrogen_squadwait cw_9
quest_hydrogen_squadwait cw_10
quest_hydrogen_squadwait cw_11
quest_hydrogen_squadwait cw_12
quest_hydrogen_squadwait cw_13
quest_hydrogen_squadwait cw_14
quest_hydrogen_squadwait cw_15
quest_hydrogen_squadwait cw_16
quest_hydrogen_squadwait cw_17
quest_hydrogen_squadwait cw_18
quest_hydrogen_squadwait cw_19
quest_hydrogen_squadwait cw_20
quest_hydrogen_squadwait cw_21
quest_hydrogen_squadwait cw_22
quest_hydrogen_squadwait cw_23
quest_hydrogen_squadwait cw_24
quest_hydrogen_squadwait cw_25
quest_hydrogen_squadwait cw_26
quest_hydrogen_squadwait cw_27

def arm_squad(sq):
    pass

# The wait on a squad (ours, see quest_hydrogen_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == wave00_primary_squads[0]:
        cw_0.mark()
    if sq == wave00_primary_squads[1]:
        cw_1.mark()
    if sq == wave00_secondary_squads[0]:
        cw_2.mark()
    if sq == wave00_anchor_squads[0]:
        cw_3.mark()
    if sq == wave00_anchor_squads[1]:
        cw_4.mark()
    if sq == wave01_primary_squads[0]:
        cw_5.mark()
    if sq == wave01_primary_squads[1]:
        cw_6.mark()
    if sq == wave01_secondary_squads[0]:
        cw_7.mark()
    if sq == wave01_secondary_squads[1]:
        cw_8.mark()
    if sq == wave01_primary_squads_b[0]:
        cw_9.mark()
    if sq == wave01_anchor_squads_b[0]:
        cw_10.mark()
    if sq == wave02_secondary_squads[0]:
        cw_11.mark()
    if sq == wave02_anchor_squads[0]:
        cw_12.mark()
    if sq == wave03_primary_squads[0]:
        cw_13.mark()
    if sq == wave03_primary_squads[1]:
        cw_14.mark()
    if sq == wave03_primary_squads[2]:
        cw_15.mark()
    if sq == wave03_primary_squads[3]:
        cw_16.mark()
    if sq == wave03_anchor_squads[0]:
        cw_17.mark()
    if sq == wave03_anchor_squads[1]:
        cw_18.mark()
    if sq == wave04_secondary_squads[0]:
        cw_19.mark()
    if sq == wave04_primary_squads_b[0]:
        cw_20.mark()
    if sq == wave04_primary_squads_b[1]:
        cw_21.mark()
    if sq == wave05_boss_squad:
        cw_22.mark()
    if sq == wave05_primary_squads[0]:
        cw_23.mark()
    if sq == wave05_primary_squads[1]:
        cw_24.mark()
    if sq == wave05_primary_squads[2]:
        cw_25.mark()
    if sq == wave05_primary_squads[3]:
        cw_26.mark()
    if sq == wave05_primary_squads[4]:
        cw_27.mark()
    pass

def squad_gone(sq):
    if sq == wave00_primary_squads[0]:
        return cw_0.gone(wave00_primary_squads[0], "wave00_primary_squads[0]", false, "")
    if sq == wave00_primary_squads[1]:
        return cw_1.gone(wave00_primary_squads[1], "wave00_primary_squads[1]", false, "")
    if sq == wave00_secondary_squads[0]:
        return cw_2.gone(wave00_secondary_squads[0], "wave00_secondary_squads[0]", false, "")
    if sq == wave00_anchor_squads[0]:
        return cw_3.gone(wave00_anchor_squads[0], "wave00_anchor_squads[0]", false, "")
    if sq == wave00_anchor_squads[1]:
        return cw_4.gone(wave00_anchor_squads[1], "wave00_anchor_squads[1]", false, "")
    if sq == wave01_primary_squads[0]:
        return cw_5.gone(wave01_primary_squads[0], "wave01_primary_squads[0]", false, "")
    if sq == wave01_primary_squads[1]:
        return cw_6.gone(wave01_primary_squads[1], "wave01_primary_squads[1]", false, "")
    if sq == wave01_secondary_squads[0]:
        return cw_7.gone(wave01_secondary_squads[0], "wave01_secondary_squads[0]", false, "")
    if sq == wave01_secondary_squads[1]:
        return cw_8.gone(wave01_secondary_squads[1], "wave01_secondary_squads[1]", false, "")
    if sq == wave01_primary_squads_b[0]:
        return cw_9.gone(wave01_primary_squads_b[0], "wave01_primary_squads_b[0]", false, "")
    if sq == wave01_anchor_squads_b[0]:
        return cw_10.gone(wave01_anchor_squads_b[0], "wave01_anchor_squads_b[0]", false, "")
    if sq == wave02_secondary_squads[0]:
        return cw_11.gone(wave02_secondary_squads[0], "wave02_secondary_squads[0]", false, "")
    if sq == wave02_anchor_squads[0]:
        return cw_12.gone(wave02_anchor_squads[0], "wave02_anchor_squads[0]", false, "")
    if sq == wave03_primary_squads[0]:
        return cw_13.gone(wave03_primary_squads[0], "wave03_primary_squads[0]", false, "")
    if sq == wave03_primary_squads[1]:
        return cw_14.gone(wave03_primary_squads[1], "wave03_primary_squads[1]", false, "")
    if sq == wave03_primary_squads[2]:
        return cw_15.gone(wave03_primary_squads[2], "wave03_primary_squads[2]", false, "")
    if sq == wave03_primary_squads[3]:
        return cw_16.gone(wave03_primary_squads[3], "wave03_primary_squads[3]", false, "")
    if sq == wave03_anchor_squads[0]:
        return cw_17.gone(wave03_anchor_squads[0], "wave03_anchor_squads[0]", false, "")
    if sq == wave03_anchor_squads[1]:
        return cw_18.gone(wave03_anchor_squads[1], "wave03_anchor_squads[1]", false, "")
    if sq == wave04_secondary_squads[0]:
        return cw_19.gone(wave04_secondary_squads[0], "wave04_secondary_squads[0]", true, "in the last fight of this world, before its end")
    if sq == wave04_primary_squads_b[0]:
        return cw_20.gone(wave04_primary_squads_b[0], "wave04_primary_squads_b[0]", true, "in the last fight of this world, before its end")
    if sq == wave04_primary_squads_b[1]:
        return cw_21.gone(wave04_primary_squads_b[1], "wave04_primary_squads_b[1]", true, "in the last fight of this world, before its end")
    if sq == wave05_boss_squad:
        return cw_22.gone(wave05_boss_squad, "wave05_boss_squad", true, "in the last fight of this world, before its end")
    if sq == wave05_primary_squads[0]:
        return cw_23.gone(wave05_primary_squads[0], "wave05_primary_squads[0]", true, "in the last fight of this world, before its end")
    if sq == wave05_primary_squads[1]:
        return cw_24.gone(wave05_primary_squads[1], "wave05_primary_squads[1]", true, "in the last fight of this world, before its end")
    if sq == wave05_primary_squads[2]:
        return cw_25.gone(wave05_primary_squads[2], "wave05_primary_squads[2]", true, "in the last fight of this world, before its end")
    if sq == wave05_primary_squads[3]:
        return cw_26.gone(wave05_primary_squads[3], "wave05_primary_squads[3]", true, "in the last fight of this world, before its end")
    if sq == wave05_primary_squads[4]:
        return cw_27.gone(wave05_primary_squads[4], "wave05_primary_squads[4]", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(wave00_primary_squads[0], "wave00_primary_squads[0]", false, "") or held
        held = cw_1.observe(wave00_primary_squads[1], "wave00_primary_squads[1]", false, "") or held
        held = cw_2.observe(wave00_secondary_squads[0], "wave00_secondary_squads[0]", false, "") or held
        held = cw_3.observe(wave00_anchor_squads[0], "wave00_anchor_squads[0]", false, "") or held
        held = cw_4.observe(wave00_anchor_squads[1], "wave00_anchor_squads[1]", false, "") or held
        held = cw_5.observe(wave01_primary_squads[0], "wave01_primary_squads[0]", false, "") or held
        held = cw_6.observe(wave01_primary_squads[1], "wave01_primary_squads[1]", false, "") or held
        held = cw_7.observe(wave01_secondary_squads[0], "wave01_secondary_squads[0]", false, "") or held
        held = cw_8.observe(wave01_secondary_squads[1], "wave01_secondary_squads[1]", false, "") or held
        held = cw_9.observe(wave01_primary_squads_b[0], "wave01_primary_squads_b[0]", false, "") or held
        held = cw_10.observe(wave01_anchor_squads_b[0], "wave01_anchor_squads_b[0]", false, "") or held
        held = cw_11.observe(wave02_secondary_squads[0], "wave02_secondary_squads[0]", false, "") or held
        held = cw_12.observe(wave02_anchor_squads[0], "wave02_anchor_squads[0]", false, "") or held
        held = cw_13.observe(wave03_primary_squads[0], "wave03_primary_squads[0]", false, "") or held
        held = cw_14.observe(wave03_primary_squads[1], "wave03_primary_squads[1]", false, "") or held
        held = cw_15.observe(wave03_primary_squads[2], "wave03_primary_squads[2]", false, "") or held
        held = cw_16.observe(wave03_primary_squads[3], "wave03_primary_squads[3]", false, "") or held
        held = cw_17.observe(wave03_anchor_squads[0], "wave03_anchor_squads[0]", false, "") or held
        held = cw_18.observe(wave03_anchor_squads[1], "wave03_anchor_squads[1]", false, "") or held
        held = cw_19.observe(wave04_secondary_squads[0], "wave04_secondary_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_20.observe(wave04_primary_squads_b[0], "wave04_primary_squads_b[0]", true, "in the last fight of this world, before its end") or held
        held = cw_21.observe(wave04_primary_squads_b[1], "wave04_primary_squads_b[1]", true, "in the last fight of this world, before its end") or held
        held = cw_22.observe(wave05_boss_squad, "wave05_boss_squad", true, "in the last fight of this world, before its end") or held
        held = cw_23.observe(wave05_primary_squads[0], "wave05_primary_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_24.observe(wave05_primary_squads[1], "wave05_primary_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_25.observe(wave05_primary_squads[2], "wave05_primary_squads[2]", true, "in the last fight of this world, before its end") or held
        held = cw_26.observe(wave05_primary_squads[3], "wave05_primary_squads[3]", true, "in the last fight of this world, before its end") or held
        held = cw_27.observe(wave05_primary_squads[4], "wave05_primary_squads[4]", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_hydrogen: no squad report from the game yet in this world: waits hold")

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

def begin_attack():
    sc_attack.wake()

script sc_attack():
    place_squads([], [wave00_primary_squads, wave00_secondary_squads, wave00_anchor_squads])
    sleep_until(squads_dead([], [wave00_primary_squads, wave00_secondary_squads, wave00_anchor_squads]))
    place_squads([], [wave01_primary_squads, wave01_secondary_squads, wave01_primary_squads_b, wave01_anchor_squads_b])
    sleep_until(squads_dead([], [wave01_primary_squads, wave01_secondary_squads, wave01_primary_squads_b, wave01_anchor_squads_b]))
    place_squads([], [wave02_secondary_squads, wave02_anchor_squads])
    sleep_until(squads_dead([], [wave02_secondary_squads, wave02_anchor_squads]))
    place_squads([], [wave03_primary_squads, wave03_anchor_squads])
    sleep_until(squads_dead([], [wave03_primary_squads, wave03_anchor_squads]))
    place_squads([], [wave04_secondary_squads, wave04_primary_squads_b])
    sleep_until(squads_dead([], [wave04_secondary_squads, wave04_primary_squads_b]))
    place_squads([wave05_boss_squad], [wave05_primary_squads])
    sleep_until(squads_dead([wave05_boss_squad], [wave05_primary_squads]))
    attack_done = true

def attack_cleared():
    return attack_done

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_champion_l34\arena_champion_l34\arena_champion_l34_fallen.es
#
# The fallen encounter of Machine Wrath (level 34), in the bundle 0x983f4ca1 (slice set 8; no name
# found for it): the rounds that use it are round 2 (destroy twist), round 3 (no twist), round 4
# (defend twist), round 5 (boss). The squads each wave places, the twist and the boss are the live
# captures' for this level (order and row identity; the offsets are ours, see the phase). Each
# squad's wait is the shared rule of carry.mjs (arena_champion_l34_squadwait.esu): a squad counts
# as fallen once the client reported it alive and its count held at 0 for 3 s; one the client
# never reports is carried on after 60 s, except a boss and the last fight of the level, which are
# never carried on. Not written: the hop-ons (ho_teleport_fallen, ho_fallenarea), the performances
# (the machine cues of the bosses), the mines, the field doors and blocks, the warden's gift, the
# AI objectives and nav points of the vip twist, the squad groups and the firing areas. Ours: the
# exit teleports (teleport_2..5) are made when a round is cleared, as the capture shows them
# touched then; the door is opened a few seconds before the cue.

@activity_bundle(0x983f4ca1)
bool r2_twist_flag = false
bool r4_twist_flag = false
bool r5_adds_due = false
bool r5_twist_flag = false
object fallen_door
object teleport_2
object teleport_3
object teleport_4
object teleport_5
static_array<squad, 4> dreg_squads
static_array<squad, 3> vandal_squads
static_array<squad, 3> servitor_major_squads
static_array<squad, 3> captain_squads
sequence seq_roar
static_array<squad, 1> vandal_stealth_squads
static_array<squad, 2> captain_blade_squads
static_array<squad, 3> captain_major_squads
static_array<squad, 1> shank_exploder_squads
static_array<squad, 2> vandal_blade_squads
static_array<squad, 2> vandal_sniper_squads
static_array<squad, 2> vandal_major_squads
static_array<squad, 3> servitor_squads
squad sq_boss_valik
sequence seq_fade_in
static_array<squad, 3> dreg_boss_squads
static_array<squad, 2> shank_squads
squad vip_fallen_major
objective main_objective
arena_champion_l34_destroy fallen_destroy_objects
arena_champion_l34_defend twist_disarm_fallen
arena_champion_l34_cutscene fallen_intro
arena_champion_l34_vip twist_vip_fallen
arena_champion_l34_squadwait cw_0
arena_champion_l34_squadwait cw_1
arena_champion_l34_squadwait cw_2
arena_champion_l34_squadwait cw_3
arena_champion_l34_squadwait cw_4
arena_champion_l34_squadwait cw_5
arena_champion_l34_squadwait cw_6
arena_champion_l34_squadwait cw_7
arena_champion_l34_squadwait cw_8
arena_champion_l34_squadwait cw_9
arena_champion_l34_squadwait cw_10
arena_champion_l34_squadwait cw_11
arena_champion_l34_squadwait cw_12
arena_champion_l34_squadwait cw_13
arena_champion_l34_squadwait cw_14
arena_champion_l34_squadwait cw_15
arena_champion_l34_squadwait cw_16
arena_champion_l34_squadwait cw_17
arena_champion_l34_squadwait cw_18
arena_champion_l34_squadwait cw_19
arena_champion_l34_squadwait cw_20
arena_champion_l34_squadwait cw_21
arena_champion_l34_squadwait cw_22
arena_champion_l34_squadwait cw_23
arena_champion_l34_squadwait cw_24
arena_champion_l34_squadwait cw_25
arena_champion_l34_squadwait cw_26
arena_champion_l34_squadwait cw_27
arena_champion_l34_squadwait cw_28

def arm_squad(sq):
    sq.set_objective(main_objective)
    order_squad(sq)

# The task of a squad (ours, by its name): without one it stays in the room it is placed in.
def order_squad(sq):
    if sq == sq_boss_valik:
        sq.set_task("boss_task")
        return
    sq.set_task("follow_player_task")

# The wait on a squad (ours, see arena_champion_l34_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == dreg_squads[0]:
        cw_0.mark()
    if sq == dreg_squads[1]:
        cw_1.mark()
    if sq == dreg_squads[2]:
        cw_2.mark()
    if sq == dreg_squads[3]:
        cw_3.mark()
    if sq == vandal_squads[0]:
        cw_4.mark()
    if sq == vandal_squads[1]:
        cw_5.mark()
    if sq == vandal_squads[2]:
        cw_6.mark()
    if sq == servitor_major_squads[0]:
        cw_7.mark()
    if sq == captain_squads[0]:
        cw_8.mark()
    if sq == vandal_stealth_squads[0]:
        cw_9.mark()
    if sq == servitor_major_squads[1]:
        cw_10.mark()
    if sq == captain_blade_squads[0]:
        cw_11.mark()
    if sq == captain_major_squads[0]:
        cw_12.mark()
    if sq == captain_major_squads[1]:
        cw_13.mark()
    if sq == shank_exploder_squads[0]:
        cw_14.mark()
    if sq == vandal_blade_squads[0]:
        cw_15.mark()
    if sq == vandal_sniper_squads[0]:
        cw_16.mark()
    if sq == vandal_major_squads[0]:
        cw_17.mark()
    if sq == captain_major_squads[2]:
        cw_18.mark()
    if sq == servitor_squads[0]:
        cw_19.mark()
    if sq == servitor_squads[1]:
        cw_20.mark()
    if sq == sq_boss_valik:
        cw_21.mark()
    if sq == dreg_boss_squads[0]:
        cw_22.mark()
    if sq == dreg_boss_squads[1]:
        cw_23.mark()
    if sq == dreg_boss_squads[2]:
        cw_24.mark()
    if sq == shank_squads[0]:
        cw_25.mark()
    if sq == shank_squads[1]:
        cw_26.mark()
    if sq == captain_squads[1]:
        cw_27.mark()
    if sq == vip_fallen_major:
        cw_28.mark()
    pass

def squad_gone(sq):
    if sq == dreg_squads[0]:
        return cw_0.gone(dreg_squads[0], "dreg_squads[0]", false, "")
    if sq == dreg_squads[1]:
        return cw_1.gone(dreg_squads[1], "dreg_squads[1]", false, "")
    if sq == dreg_squads[2]:
        return cw_2.gone(dreg_squads[2], "dreg_squads[2]", false, "")
    if sq == dreg_squads[3]:
        return cw_3.gone(dreg_squads[3], "dreg_squads[3]", false, "")
    if sq == vandal_squads[0]:
        return cw_4.gone(vandal_squads[0], "vandal_squads[0]", true, "in the last fight of this world, before its end")
    if sq == vandal_squads[1]:
        return cw_5.gone(vandal_squads[1], "vandal_squads[1]", false, "")
    if sq == vandal_squads[2]:
        return cw_6.gone(vandal_squads[2], "vandal_squads[2]", false, "")
    if sq == servitor_major_squads[0]:
        return cw_7.gone(servitor_major_squads[0], "servitor_major_squads[0]", false, "")
    if sq == captain_squads[0]:
        return cw_8.gone(captain_squads[0], "captain_squads[0]", true, "in the last fight of this world, before its end")
    if sq == vandal_stealth_squads[0]:
        return cw_9.gone(vandal_stealth_squads[0], "vandal_stealth_squads[0]", true, "in the last fight of this world, before its end")
    if sq == servitor_major_squads[1]:
        return cw_10.gone(servitor_major_squads[1], "servitor_major_squads[1]", false, "")
    if sq == captain_blade_squads[0]:
        return cw_11.gone(captain_blade_squads[0], "captain_blade_squads[0]", false, "")
    if sq == captain_major_squads[0]:
        return cw_12.gone(captain_major_squads[0], "captain_major_squads[0]", false, "")
    if sq == captain_major_squads[1]:
        return cw_13.gone(captain_major_squads[1], "captain_major_squads[1]", false, "")
    if sq == shank_exploder_squads[0]:
        return cw_14.gone(shank_exploder_squads[0], "shank_exploder_squads[0]", false, "")
    if sq == vandal_blade_squads[0]:
        return cw_15.gone(vandal_blade_squads[0], "vandal_blade_squads[0]", false, "")
    if sq == vandal_sniper_squads[0]:
        return cw_16.gone(vandal_sniper_squads[0], "vandal_sniper_squads[0]", false, "")
    if sq == vandal_major_squads[0]:
        return cw_17.gone(vandal_major_squads[0], "vandal_major_squads[0]", false, "")
    if sq == captain_major_squads[2]:
        return cw_18.gone(captain_major_squads[2], "captain_major_squads[2]", false, "")
    if sq == servitor_squads[0]:
        return cw_19.gone(servitor_squads[0], "servitor_squads[0]", false, "")
    if sq == servitor_squads[1]:
        return cw_20.gone(servitor_squads[1], "servitor_squads[1]", false, "")
    if sq == sq_boss_valik:
        return cw_21.gone(sq_boss_valik, "sq_boss_valik", true, "in the last fight of this world, before its end")
    if sq == dreg_boss_squads[0]:
        return cw_22.gone(dreg_boss_squads[0], "dreg_boss_squads[0]", true, "in the last fight of this world, before its end")
    if sq == dreg_boss_squads[1]:
        return cw_23.gone(dreg_boss_squads[1], "dreg_boss_squads[1]", true, "in the last fight of this world, before its end")
    if sq == dreg_boss_squads[2]:
        return cw_24.gone(dreg_boss_squads[2], "dreg_boss_squads[2]", true, "in the last fight of this world, before its end")
    if sq == shank_squads[0]:
        return cw_25.gone(shank_squads[0], "shank_squads[0]", true, "in the last fight of this world, before its end")
    if sq == shank_squads[1]:
        return cw_26.gone(shank_squads[1], "shank_squads[1]", true, "in the last fight of this world, before its end")
    if sq == captain_squads[1]:
        return cw_27.gone(captain_squads[1], "captain_squads[1]", true, "in the last fight of this world, before its end")
    if sq == vip_fallen_major:
        return cw_28.gone(vip_fallen_major, "vip_fallen_major", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(dreg_squads[0], "dreg_squads[0]", false, "") or held
        held = cw_1.observe(dreg_squads[1], "dreg_squads[1]", false, "") or held
        held = cw_2.observe(dreg_squads[2], "dreg_squads[2]", false, "") or held
        held = cw_3.observe(dreg_squads[3], "dreg_squads[3]", false, "") or held
        held = cw_4.observe(vandal_squads[0], "vandal_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(vandal_squads[1], "vandal_squads[1]", false, "") or held
        held = cw_6.observe(vandal_squads[2], "vandal_squads[2]", false, "") or held
        held = cw_7.observe(servitor_major_squads[0], "servitor_major_squads[0]", false, "") or held
        held = cw_8.observe(captain_squads[0], "captain_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_9.observe(vandal_stealth_squads[0], "vandal_stealth_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_10.observe(servitor_major_squads[1], "servitor_major_squads[1]", false, "") or held
        held = cw_11.observe(captain_blade_squads[0], "captain_blade_squads[0]", false, "") or held
        held = cw_12.observe(captain_major_squads[0], "captain_major_squads[0]", false, "") or held
        held = cw_13.observe(captain_major_squads[1], "captain_major_squads[1]", false, "") or held
        held = cw_14.observe(shank_exploder_squads[0], "shank_exploder_squads[0]", false, "") or held
        held = cw_15.observe(vandal_blade_squads[0], "vandal_blade_squads[0]", false, "") or held
        held = cw_16.observe(vandal_sniper_squads[0], "vandal_sniper_squads[0]", false, "") or held
        held = cw_17.observe(vandal_major_squads[0], "vandal_major_squads[0]", false, "") or held
        held = cw_18.observe(captain_major_squads[2], "captain_major_squads[2]", false, "") or held
        held = cw_19.observe(servitor_squads[0], "servitor_squads[0]", false, "") or held
        held = cw_20.observe(servitor_squads[1], "servitor_squads[1]", false, "") or held
        held = cw_21.observe(sq_boss_valik, "sq_boss_valik", true, "in the last fight of this world, before its end") or held
        held = cw_22.observe(dreg_boss_squads[0], "dreg_boss_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_23.observe(dreg_boss_squads[1], "dreg_boss_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_24.observe(dreg_boss_squads[2], "dreg_boss_squads[2]", true, "in the last fight of this world, before its end") or held
        held = cw_25.observe(shank_squads[0], "shank_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_26.observe(shank_squads[1], "shank_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_27.observe(captain_squads[1], "captain_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_28.observe(vip_fallen_major, "vip_fallen_major", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("arena_champion_l34: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending():
            if idle_after([dreg_squads[0], dreg_squads[1], dreg_squads[2], dreg_squads[3], vandal_squads[0], vandal_squads[1], vandal_squads[2], servitor_major_squads[0], captain_squads[0], vandal_stealth_squads[0], servitor_major_squads[1], captain_blade_squads[0], captain_major_squads[0], captain_major_squads[1], shank_exploder_squads[0], vandal_blade_squads[0], vandal_sniper_squads[0], vandal_major_squads[0], captain_major_squads[2], servitor_squads[0], servitor_squads[1], sq_boss_valik, dreg_boss_squads[0], dreg_boss_squads[1], dreg_boss_squads[2], shank_squads[0], shank_squads[1], captain_squads[1], vip_fallen_major], []) > 0:
                cw_0.give_up("dreg_squads[0]", dreg_squads[0], true)
                cw_1.give_up("dreg_squads[1]", dreg_squads[1], true)
                cw_2.give_up("dreg_squads[2]", dreg_squads[2], true)
                cw_3.give_up("dreg_squads[3]", dreg_squads[3], true)
                cw_4.give_up("vandal_squads[0]", vandal_squads[0], true)
                cw_5.give_up("vandal_squads[1]", vandal_squads[1], true)
                cw_6.give_up("vandal_squads[2]", vandal_squads[2], true)
                cw_7.give_up("servitor_major_squads[0]", servitor_major_squads[0], true)
                cw_8.give_up("captain_squads[0]", captain_squads[0], true)
                cw_9.give_up("vandal_stealth_squads[0]", vandal_stealth_squads[0], true)
                cw_10.give_up("servitor_major_squads[1]", servitor_major_squads[1], true)
                cw_11.give_up("captain_blade_squads[0]", captain_blade_squads[0], true)
                cw_12.give_up("captain_major_squads[0]", captain_major_squads[0], true)
                cw_13.give_up("captain_major_squads[1]", captain_major_squads[1], true)
                cw_14.give_up("shank_exploder_squads[0]", shank_exploder_squads[0], true)
                cw_15.give_up("vandal_blade_squads[0]", vandal_blade_squads[0], true)
                cw_16.give_up("vandal_sniper_squads[0]", vandal_sniper_squads[0], false)
                cw_17.give_up("vandal_major_squads[0]", vandal_major_squads[0], true)
                cw_18.give_up("captain_major_squads[2]", captain_major_squads[2], true)
                cw_19.give_up("servitor_squads[0]", servitor_squads[0], true)
                cw_20.give_up("servitor_squads[1]", servitor_squads[1], true)
                cw_25.give_up("shank_squads[0]", shank_squads[0], true)
                cw_26.give_up("shank_squads[1]", shank_squads[1], true)
                cw_27.give_up("captain_squads[1]", captain_squads[1], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == dreg_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == dreg_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == dreg_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == dreg_squads[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == servitor_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_stealth_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == servitor_major_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_blade_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_major_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == shank_exploder_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_blade_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_major_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == servitor_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == servitor_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_valik:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == dreg_boss_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == dreg_boss_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == dreg_boss_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == shank_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == shank_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vip_fallen_major:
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
    if sq == dreg_squads[0]:
        return cw_0.still_for()
    if sq == dreg_squads[1]:
        return cw_1.still_for()
    if sq == dreg_squads[2]:
        return cw_2.still_for()
    if sq == dreg_squads[3]:
        return cw_3.still_for()
    if sq == vandal_squads[0]:
        return cw_4.still_for()
    if sq == vandal_squads[1]:
        return cw_5.still_for()
    if sq == vandal_squads[2]:
        return cw_6.still_for()
    if sq == servitor_major_squads[0]:
        return cw_7.still_for()
    if sq == captain_squads[0]:
        return cw_8.still_for()
    if sq == vandal_stealth_squads[0]:
        return cw_9.still_for()
    if sq == servitor_major_squads[1]:
        return cw_10.still_for()
    if sq == captain_blade_squads[0]:
        return cw_11.still_for()
    if sq == captain_major_squads[0]:
        return cw_12.still_for()
    if sq == captain_major_squads[1]:
        return cw_13.still_for()
    if sq == shank_exploder_squads[0]:
        return cw_14.still_for()
    if sq == vandal_blade_squads[0]:
        return cw_15.still_for()
    if sq == vandal_sniper_squads[0]:
        return cw_16.still_for()
    if sq == vandal_major_squads[0]:
        return cw_17.still_for()
    if sq == captain_major_squads[2]:
        return cw_18.still_for()
    if sq == servitor_squads[0]:
        return cw_19.still_for()
    if sq == servitor_squads[1]:
        return cw_20.still_for()
    if sq == sq_boss_valik:
        return cw_21.still_for()
    if sq == dreg_boss_squads[0]:
        return cw_22.still_for()
    if sq == dreg_boss_squads[1]:
        return cw_23.still_for()
    if sq == dreg_boss_squads[2]:
        return cw_24.still_for()
    if sq == shank_squads[0]:
        return cw_25.still_for()
    if sq == shank_squads[1]:
        return cw_26.still_for()
    if sq == captain_squads[1]:
        return cw_27.still_for()
    if sq == vip_fallen_major:
        return cw_28.still_for()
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

def shut_doors():
    fallen_door.create()

def r2_door():
    fallen_door.set_device_position(1)

def r2_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r2_wave1():
    place_group([dreg_squads[0], dreg_squads[1], dreg_squads[2], dreg_squads[3], vandal_squads[0], vandal_squads[1], vandal_squads[2], servitor_major_squads[0], captain_squads[0]])

def r2_wave1_down():
    return squads_dead([dreg_squads[0], dreg_squads[1], dreg_squads[2], dreg_squads[3], vandal_squads[0], vandal_squads[1], vandal_squads[2], servitor_major_squads[0], captain_squads[0]], [])

def r2_wave2():
    seq_roar.start()
    place_group([vandal_stealth_squads[0]])

def r2_wave2_down():
    return squads_dead([vandal_stealth_squads[0]], [])

def r2_wave3():
    place_group([servitor_major_squads[1], captain_blade_squads[0]])

def r2_wave3_down():
    return squads_dead([servitor_major_squads[1], captain_blade_squads[0]], [])

def r2_twist_begin():
    r2_twist.wake()

def r2_twist_done():
    return r2_twist_flag

script r2_twist():
    fallen_destroy_objects.begin()
    sleep_until_timeout(fallen_destroy_objects.gone(), 120)  # open value: ours
    fallen_destroy_objects.finish()
    r2_twist_flag = true

def r3_door():
    fallen_door.set_device_position(1)

def r3_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r3_wave1():
    place_group([captain_major_squads[0], captain_major_squads[1], shank_exploder_squads[0], vandal_squads[0], vandal_squads[1], vandal_squads[2], vandal_blade_squads[0], vandal_sniper_squads[0], servitor_major_squads[0]])

def r3_wave1_down():
    return squads_dead([captain_major_squads[0], captain_major_squads[1], shank_exploder_squads[0], vandal_squads[0], vandal_squads[1], vandal_squads[2], vandal_blade_squads[0], vandal_sniper_squads[0], servitor_major_squads[0]], [])

def r3_wave2():
    seq_roar.start()
    place_group([vandal_stealth_squads[0], vandal_major_squads[0], servitor_major_squads[1]])

def r3_wave2_down():
    return squads_dead([vandal_stealth_squads[0], vandal_major_squads[0], servitor_major_squads[1]], [])

def r3_wave3():
    place_group([captain_major_squads[2]])

def r3_wave3_down():
    return squads_dead([captain_major_squads[2]], [])

def r4_door():
    fallen_door.set_device_position(1)

def r4_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r4_wave1():
    place_group([captain_major_squads[0], captain_major_squads[1], dreg_squads[0], dreg_squads[1], dreg_squads[2], vandal_squads[0], vandal_squads[1], vandal_squads[2], servitor_squads[0], servitor_squads[1]])

def r4_wave1_down():
    return squads_dead([captain_major_squads[0], captain_major_squads[1], dreg_squads[0], dreg_squads[1], dreg_squads[2], vandal_squads[0], vandal_squads[1], vandal_squads[2], servitor_squads[0], servitor_squads[1]], [])

def r4_wave2():
    seq_roar.start()
    place_group([vandal_major_squads[0], servitor_major_squads[0]])

def r4_wave2_down():
    return squads_dead([vandal_major_squads[0], servitor_major_squads[0]], [])

def r4_wave3():
    place_group([captain_major_squads[2], servitor_major_squads[1], captain_squads[0]])

def r4_wave3_down():
    return squads_dead([captain_major_squads[2], servitor_major_squads[1], captain_squads[0]], [])

def r4_twist_begin():
    r4_twist.wake()

def r4_twist_done():
    return r4_twist_flag

script r4_twist():
    twist_disarm_fallen.begin()
    twist_disarm_fallen.finish()
    r4_twist_flag = true

def r5_door():
    fallen_door.set_device_position(1)

def r5_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r5_cinematic():
    r5_adds_due = false
    fallen_intro.play()
    r5_adds_timer.restart()

script r5_adds_timer():
    sleep(11)
    r5_adds_due = true

def r5_film_over():
    return fallen_intro.done()

def r5_adds_time():
    return r5_adds_due

def r5_boss():
    place_group([sq_boss_valik])

def r5_boss_freeze():
    sq_boss_valik.activate_temperament("temper_freeze")

def r5_boss_free():
    sq_boss_valik.deactivate_temperament("temper_freeze")
    sq_boss_valik.activate_temperament("0xa599a8c3")
    sq_boss_valik.activate_temperament("0x9d133494")

def r5_boss_down():
    return squads_dead([sq_boss_valik], [])

def r5_fade():
    seq_fade_in.start()

def r5_adds():
    place_group([dreg_boss_squads[0], dreg_boss_squads[1], dreg_boss_squads[2], shank_squads[0], shank_squads[1], vandal_squads[0], vandal_stealth_squads[0], captain_squads[0], captain_squads[1]])

def r5_adds_down():
    return squads_dead([dreg_boss_squads[0], dreg_boss_squads[1], dreg_boss_squads[2], shank_squads[0], shank_squads[1], vandal_squads[0], vandal_stealth_squads[0], captain_squads[0], captain_squads[1]], [])

def r5_twist_begin():
    r5_twist.wake()

def r5_twist_done():
    return r5_twist_flag

script r5_twist():
    twist_vip_fallen.begin()
    sleep(5.8)  # open value: ours (the capture shows about 6 s)
    place_group([vip_fallen_major])
    sleep_until(squads_dead([vip_fallen_major], []))
    twist_vip_fallen.finish()
    r5_twist_flag = true

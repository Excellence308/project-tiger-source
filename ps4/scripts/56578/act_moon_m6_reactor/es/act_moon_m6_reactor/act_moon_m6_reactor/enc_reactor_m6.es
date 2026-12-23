# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m6_reactor\act_moon_m6_reactor\enc_reactor_m6.es
#
# The reactor: the encounter of phase_reactor, phase_reactor_darkness and phase_reactor_final, in
# the bundle enc_reactor_m6 (slice set 72). The entry, foyer and storage squads (the foyer's
# knight and thralls, the storage's ogre, thralls and troopers), the ledge's dregs, the three
# minion groups, the chamber's troopers and the boss (squad sq_boss, member __knight_ultra), the
# button (sp_placement_button) and the reactor prefab (sp_specops_reactor). Authored from the row
# names; the order is ours. Opened, stand-in (ours): the door (o_door), as the phase's objective
# starts; the squads are pointed at the encounter's AI objective (obj_reactor_m6). Not written:
# the capacitors, the knight's intro performance (per_knight_ultra_intro) and the invincible
# hop-ons (ho_invincible_boss, sp_specops_reactor.ho_invincible) and their filters, the three
# minion attack objectives (they are rows of the prefab, not of the encounter's AI objective), the
# boss and clear filters, the action points, the kill volume, the announce sequences and the squad
# groups (the rows list no children).

@activity_bundle("enc_reactor_m6")
bool at_reactor = false
bool chamber_done = false
bool boss_done = false
trigger_volume tv_entry
player_trigger pt_entry bind(tv_entry)
trigger_volume tv_foyer
player_trigger pt_foyer bind(tv_foyer)
trigger_volume tv_storage
player_trigger pt_storage bind(tv_storage)
trigger_volume tv_chamber_approach
player_trigger pt_chamber_approach bind(tv_chamber_approach)
trigger_volume tv_chamber
player_trigger pt_chamber bind(tv_chamber)
squad_member sq_boss__knight_ultra
squad sq_entry_trooper_a
squad sq_entry_trooper_b
squad sq_entry_trooper_c
squad sq_entry_trooper_d
squad sq_ledge_dreg_a
squad sq_ledge_dreg_b
objective obj_reactor_m6
squad sq_foyer_thrall_a
squad sq_foyer_thrall_b
squad sq_foyer_thrall_c
squad sq_foyer_knight
squad sq_storage_trooper_a
squad sq_storage_trooper_b
squad sq_storage_trooper_c
squad sq_storage_thrall_a
squad sq_storage_thrall_b
squad sq_storage_ogre
squad sq_chamber_trooper_a
squad sq_chamber_trooper_b
squad sq_minions_a_trooper_a
squad sq_minions_a_trooper_b
squad sq_minions_a_thrall_a
squad sq_minions_a_thrall_b
squad sq_minions_b_trooper_a
squad sq_minions_b_trooper_b
squad sq_minions_b_wizard_a
squad sq_minions_c_trooper_a
squad sq_minions_c_trooper_b
squad sq_minions_c_knight_a
squad sq_minions_c_knight_b
squad sq_boss
object o_door
act_moon_m6_reactor_interact sp_placement_button
act_moon_m6_reactor_specops sp_specops_reactor
act_moon_m6_reactor_squadwait cw_0
act_moon_m6_reactor_squadwait cw_1
act_moon_m6_reactor_squadwait cw_2
act_moon_m6_reactor_squadwait cw_3
act_moon_m6_reactor_squadwait cw_4
act_moon_m6_reactor_squadwait cw_5
act_moon_m6_reactor_squadwait cw_6
act_moon_m6_reactor_squadwait cw_7
act_moon_m6_reactor_squadwait cw_8
act_moon_m6_reactor_squadwait cw_9
act_moon_m6_reactor_squadwait cw_10
act_moon_m6_reactor_squadwait cw_11
act_moon_m6_reactor_squadwait cw_12

def arm_squad(sq):
    sq.set_objective(obj_reactor_m6)

# The wait on a squad (ours, see act_moon_m6_reactor_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_chamber_trooper_a:
        cw_0.mark()
    if sq == sq_chamber_trooper_b:
        cw_1.mark()
    if sq == sq_minions_a_trooper_a:
        cw_2.mark()
    if sq == sq_minions_a_trooper_b:
        cw_3.mark()
    if sq == sq_minions_a_thrall_a:
        cw_4.mark()
    if sq == sq_minions_a_thrall_b:
        cw_5.mark()
    if sq == sq_minions_b_trooper_a:
        cw_6.mark()
    if sq == sq_minions_b_trooper_b:
        cw_7.mark()
    if sq == sq_minions_b_wizard_a:
        cw_8.mark()
    if sq == sq_minions_c_trooper_a:
        cw_9.mark()
    if sq == sq_minions_c_trooper_b:
        cw_10.mark()
    if sq == sq_minions_c_knight_a:
        cw_11.mark()
    if sq == sq_minions_c_knight_b:
        cw_12.mark()
    pass

def squad_gone(sq):
    if sq == sq_chamber_trooper_a:
        return cw_0.gone(sq_chamber_trooper_a, "sq_chamber_trooper_a", false, "")
    if sq == sq_chamber_trooper_b:
        return cw_1.gone(sq_chamber_trooper_b, "sq_chamber_trooper_b", false, "")
    if sq == sq_minions_a_trooper_a:
        return cw_2.gone(sq_minions_a_trooper_a, "sq_minions_a_trooper_a", true, "in the last fight of this world, before its end")
    if sq == sq_minions_a_trooper_b:
        return cw_3.gone(sq_minions_a_trooper_b, "sq_minions_a_trooper_b", true, "in the last fight of this world, before its end")
    if sq == sq_minions_a_thrall_a:
        return cw_4.gone(sq_minions_a_thrall_a, "sq_minions_a_thrall_a", true, "in the last fight of this world, before its end")
    if sq == sq_minions_a_thrall_b:
        return cw_5.gone(sq_minions_a_thrall_b, "sq_minions_a_thrall_b", true, "in the last fight of this world, before its end")
    if sq == sq_minions_b_trooper_a:
        return cw_6.gone(sq_minions_b_trooper_a, "sq_minions_b_trooper_a", true, "in the last fight of this world, before its end")
    if sq == sq_minions_b_trooper_b:
        return cw_7.gone(sq_minions_b_trooper_b, "sq_minions_b_trooper_b", true, "in the last fight of this world, before its end")
    if sq == sq_minions_b_wizard_a:
        return cw_8.gone(sq_minions_b_wizard_a, "sq_minions_b_wizard_a", true, "in the last fight of this world, before its end")
    if sq == sq_minions_c_trooper_a:
        return cw_9.gone(sq_minions_c_trooper_a, "sq_minions_c_trooper_a", true, "in the last fight of this world, before its end")
    if sq == sq_minions_c_trooper_b:
        return cw_10.gone(sq_minions_c_trooper_b, "sq_minions_c_trooper_b", true, "in the last fight of this world, before its end")
    if sq == sq_minions_c_knight_a:
        return cw_11.gone(sq_minions_c_knight_a, "sq_minions_c_knight_a", true, "in the last fight of this world, before its end")
    if sq == sq_minions_c_knight_b:
        return cw_12.gone(sq_minions_c_knight_b, "sq_minions_c_knight_b", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_chamber_trooper_a, "sq_chamber_trooper_a", false, "") or held
        held = cw_1.observe(sq_chamber_trooper_b, "sq_chamber_trooper_b", false, "") or held
        held = cw_2.observe(sq_minions_a_trooper_a, "sq_minions_a_trooper_a", true, "in the last fight of this world, before its end") or held
        held = cw_3.observe(sq_minions_a_trooper_b, "sq_minions_a_trooper_b", true, "in the last fight of this world, before its end") or held
        held = cw_4.observe(sq_minions_a_thrall_a, "sq_minions_a_thrall_a", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(sq_minions_a_thrall_b, "sq_minions_a_thrall_b", true, "in the last fight of this world, before its end") or held
        held = cw_6.observe(sq_minions_b_trooper_a, "sq_minions_b_trooper_a", true, "in the last fight of this world, before its end") or held
        held = cw_7.observe(sq_minions_b_trooper_b, "sq_minions_b_trooper_b", true, "in the last fight of this world, before its end") or held
        held = cw_8.observe(sq_minions_b_wizard_a, "sq_minions_b_wizard_a", true, "in the last fight of this world, before its end") or held
        held = cw_9.observe(sq_minions_c_trooper_a, "sq_minions_c_trooper_a", true, "in the last fight of this world, before its end") or held
        held = cw_10.observe(sq_minions_c_trooper_b, "sq_minions_c_trooper_b", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(sq_minions_c_knight_a, "sq_minions_c_knight_a", true, "in the last fight of this world, before its end") or held
        held = cw_12.observe(sq_minions_c_knight_b, "sq_minions_c_knight_b", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_moon_m6_reactor: no squad report from the game yet in this world: waits hold")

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

# stand-in (ours): opened when the area's objective starts; the trigger is not in the rows
def open_doors():
    o_door.create()
    o_door.set_device_position(1)

def begin_kill():
    sc_entry.wake()
    sc_foyer.wake()
    sc_storage.wake()
    sc_chamber.wake()

# The entry at the start, the others each at its own volume, on its own thread: a tester's session passes the storage before
# the foyer. The kill is the chamber's troopers only (ours): another tester's session left two enemies alive in the storage
# and stood in the chamber with nothing to do.
script sc_entry():
    # At once, not at pt_entry: the party can pass that volume before this phase starts, and the host drops an old report.
    place_squads([sq_entry_trooper_a, sq_entry_trooper_b, sq_entry_trooper_c, sq_entry_trooper_d, sq_ledge_dreg_a, sq_ledge_dreg_b], [])

script sc_foyer():
    pt_foyer.reset()
    sleep_until(pt_foyer.is_triggered())
    place_squads([sq_foyer_thrall_a, sq_foyer_thrall_b, sq_foyer_thrall_c], [])
    arm_squad(sq_foyer_knight)
    sq_foyer_knight.set_task("0xDF88D6F0")  # ours (name match)
    sq_foyer_knight.place()

script sc_storage():
    pt_storage.reset()
    sleep_until(pt_storage.is_triggered())
    place_squads([sq_storage_trooper_a, sq_storage_trooper_b, sq_storage_trooper_c, sq_storage_thrall_a, sq_storage_thrall_b], [])
    arm_squad(sq_storage_ogre)
    sq_storage_ogre.set_task("0x4593F72A")  # ours (name match)
    sq_storage_ogre.place()

# The phase's goto is over: the chamber's troopers stand even when neither chamber volume was ever reported.
def reactor_reached():
    at_reactor = true

script sc_chamber():
    pt_chamber_approach.reset()
    pt_chamber.reset()
    sleep_until(at_reactor or pt_chamber_approach.is_triggered() or pt_chamber.is_triggered())
    place_squads([sq_chamber_trooper_a, sq_chamber_trooper_b], [])
    sleep_until(squads_dead([sq_chamber_trooper_a, sq_chamber_trooper_b], []))
    chamber_done = true

def kill_cleared():
    return chamber_done

def arm_button():
    sp_placement_button.arm()

def button_used():
    return sp_placement_button.used()

def begin_boss():
    sc_boss.wake()

script sc_boss():
    place_squads([sq_minions_a_trooper_a, sq_minions_a_trooper_b, sq_minions_a_thrall_a, sq_minions_a_thrall_b, sq_minions_b_trooper_a, sq_minions_b_trooper_b, sq_minions_b_wizard_a, sq_minions_c_trooper_a, sq_minions_c_trooper_b, sq_minions_c_knight_a, sq_minions_c_knight_b, sq_boss], [])
    wait_fall(sq_boss__knight_ultra)
    sleep_until(squads_dead([sq_minions_a_trooper_a, sq_minions_a_trooper_b, sq_minions_a_thrall_a, sq_minions_a_thrall_b, sq_minions_b_trooper_a, sq_minions_b_trooper_b, sq_minions_b_wizard_a, sq_minions_c_trooper_a, sq_minions_c_trooper_b, sq_minions_c_knight_a, sq_minions_c_knight_b], []))
    boss_done = true

def boss_cleared():
    return boss_done

def arm_reactor():
    sp_specops_reactor.arm()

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
# names; the order is ours. The door (o_door) stands shut until the boss objective, as in one
# recording; the squads are pointed at the encounter's AI objective (obj_reactor_m6). Not written:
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
object o_capacitor_a
sequence seq_ogre_announce  # recorded sequences
encounter_handle bundle_917e8c7e  # recorded sequences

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
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending():
            if idle_after([sq_chamber_trooper_a, sq_chamber_trooper_b, sq_minions_a_trooper_a, sq_minions_a_trooper_b, sq_minions_a_thrall_a, sq_minions_a_thrall_b, sq_minions_b_trooper_a, sq_minions_b_trooper_b, sq_minions_b_wizard_a, sq_minions_c_trooper_a, sq_minions_c_trooper_b, sq_minions_c_knight_a, sq_minions_c_knight_b], []) > 0:
                cw_0.give_up("sq_chamber_trooper_a", sq_chamber_trooper_a, false)
                cw_1.give_up("sq_chamber_trooper_b", sq_chamber_trooper_b, false)
                cw_2.give_up("sq_minions_a_trooper_a", sq_minions_a_trooper_a, true)
                cw_3.give_up("sq_minions_a_trooper_b", sq_minions_a_trooper_b, true)
                cw_4.give_up("sq_minions_a_thrall_a", sq_minions_a_thrall_a, true)
                cw_5.give_up("sq_minions_a_thrall_b", sq_minions_a_thrall_b, true)
                cw_6.give_up("sq_minions_b_trooper_a", sq_minions_b_trooper_a, true)
                cw_7.give_up("sq_minions_b_trooper_b", sq_minions_b_trooper_b, true)
                cw_8.give_up("sq_minions_b_wizard_a", sq_minions_b_wizard_a, true)
                cw_9.give_up("sq_minions_c_trooper_a", sq_minions_c_trooper_a, true)
                cw_10.give_up("sq_minions_c_trooper_b", sq_minions_c_trooper_b, true)
                cw_11.give_up("sq_minions_c_knight_a", sq_minions_c_knight_a, true)
                cw_12.give_up("sq_minions_c_knight_b", sq_minions_c_knight_b, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_minions_a_trooper_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_a_trooper_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_a_thrall_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_a_thrall_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_b_trooper_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_b_trooper_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_b_wizard_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_c_trooper_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_c_trooper_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_c_knight_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_c_knight_b:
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
    if sq == sq_chamber_trooper_a:
        return cw_0.still_for()
    if sq == sq_chamber_trooper_b:
        return cw_1.still_for()
    if sq == sq_minions_a_trooper_a:
        return cw_2.still_for()
    if sq == sq_minions_a_trooper_b:
        return cw_3.still_for()
    if sq == sq_minions_a_thrall_a:
        return cw_4.still_for()
    if sq == sq_minions_a_thrall_b:
        return cw_5.still_for()
    if sq == sq_minions_b_trooper_a:
        return cw_6.still_for()
    if sq == sq_minions_b_trooper_b:
        return cw_7.still_for()
    if sq == sq_minions_b_wizard_a:
        return cw_8.still_for()
    if sq == sq_minions_c_trooper_a:
        return cw_9.still_for()
    if sq == sq_minions_c_trooper_b:
        return cw_10.still_for()
    if sq == sq_minions_c_knight_a:
        return cw_11.still_for()
    if sq == sq_minions_c_knight_b:
        return cw_12.still_for()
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

# the door stands shut until the boss: one run of the live capture shows it opening as the boss objective is announced
def shut_doors():
    o_door.create()

def open_doors():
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

# the button's scan lasts until the boss: the part position at the use, 1 as the boss objective is done
def button_scan():
    sp_placement_button._object.set_device_position(0.1)

def button_scanned():
    sp_placement_button._object.set_device_position(1)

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

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_entry_trooper_a.area_entered()

# recorded opening orders: the rows and that the original opens them are recorded; the moment (this start) is ours
def open_recorded_4():
    o_capacitor_a.create()
    o_capacitor_a.set_device_position(1)

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    sp_specops_reactor.o_reactor_core.create()
    sp_specops_reactor.o_reactor_machine.create()

@startup()
script sc_area():
    make_area()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_storage_ogre.was_reported_alive())
    seq_ogre_announce.cue_start()

@startup()
script seq_cue_2():
    sleep_until(sq_chamber_trooper_a.was_reported_alive())
    sleep_until(sq_chamber_trooper_a.alive_count() == 0)
    sleep(0.6)
    bundle_917e8c7e.seq_dialog_reactor_button.cue_start()

@startup()
script seq_cue_3():
    sleep_until(sp_placement_button.used())
    sleep(1.3)
    bundle_917e8c7e.seq_dialog_reactor_button_complete.cue_start()
# end of recorded sequences

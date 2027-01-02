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
# recording; the squads are pointed at the encounter's AI objective (obj_reactor_m6). The knight
# ultra's entrance (per_knight_ultra_intro) plays as the boss is placed: the capture shows it turn
# on at the start of the boss, the performance key 0x4873A8E5 (combat_rifle_any_ultra_intro, the
# only entrance in sq_boss's table) is the content's, that this row plays it is inferred from the
# names, and "complete" is what every boss's entrance has: without it the scene never releases the
# boss (#2519). Not written: the capacitors, the invincible hop-ons (ho_invincible_boss,
# sp_specops_reactor.ho_invincible) and their filters (nothing proves when the boss's ends), the
# three minion attack objectives (they are rows of the prefab, not of the encounter's AI
# objective), the boss and clear filters, the action points, the kill volume, the announce
# sequences and the squad groups (the rows list no children).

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
performance per_knight_ultra_intro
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
squad sq_boss
squad sq_minions_c_trooper_a
squad sq_minions_c_trooper_b
squad sq_minions_c_knight_a
object o_door
act_moon_m6_reactor_interact sp_placement_button
act_moon_m6_reactor_specops sp_specops_reactor
act_moon_m6_reactor_squadwait cw_0
act_moon_m6_reactor_squadwait cw_1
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
    pass

def squad_gone(sq):
    if sq == sq_chamber_trooper_a:
        return cw_0.gone(sq_chamber_trooper_a, "sq_chamber_trooper_a", false, "")
    if sq == sq_chamber_trooper_b:
        return cw_1.gone(sq_chamber_trooper_b, "sq_chamber_trooper_b", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_chamber_trooper_a, "sq_chamber_trooper_a", false, "") or held
        held = cw_1.observe(sq_chamber_trooper_b, "sq_chamber_trooper_b", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_moon_m6_reactor: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending():
            if idle_after([sq_chamber_trooper_a, sq_chamber_trooper_b], []) > 0:
                cw_0.give_up("sq_chamber_trooper_a", sq_chamber_trooper_a, false)
                cw_1.give_up("sq_chamber_trooper_b", sq_chamber_trooper_b, false)
            elif (cw_0.met(sq_chamber_trooper_a) or cw_1.met(sq_chamber_trooper_b)) and fight_quiet([sq_chamber_trooper_a, sq_chamber_trooper_b]):
                cw_0.leave_out("sq_chamber_trooper_a", sq_chamber_trooper_a)
                cw_1.leave_out("sq_chamber_trooper_b", sq_chamber_trooper_b)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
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

# the same with the shorter time a squad the client never reported gets
def fight_quiet(squads):
    for sq in squads:
        v = squad_still(sq)
        if v >= 0 and v < 60:
            return false
    return true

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
    place_squads([sq_minions_a_trooper_a, sq_minions_a_trooper_b, sq_minions_a_thrall_a, sq_boss], [])
    # The knight ultra's entrance: the content's (combat_rifle_any_ultra_intro, key 0x4873A8E5, the only entrance in
    # sq_boss's table; sq_foyer_knight's has the same key and the row is for the ultra). That this row plays it is
    # inferred from the names; the capture shows it turn on at the start of the boss. "complete" is what every
    # boss's entrance has: without it the scene never releases the boss (#2519).
    per_knight_ultra_intro.start_performance("0x4873A8E5", "complete")
    sc_boss_waves.wake()
    wait_fall(sq_boss__knight_ultra)
    boss_done = true
    for sq in [sq_minions_c_trooper_a, sq_minions_c_trooper_b, sq_minions_c_knight_a]:
        sq.kill()

# The boss's helpers: Project Golden Age's recording of the original has the first three groups made up again at his first wound
# and the last three when he is nearly down. Not in it: thrall_b, the b groups and knight_b.
script sc_boss_waves():
    sleep_until(boss_done or sq_boss__knight_ultra.get_health_fraction() < 1)
    if boss_done:
        return
    for sq in [sq_minions_a_trooper_a, sq_minions_a_trooper_b, sq_minions_a_thrall_a]:
        sq.respawn()
    sleep_until(boss_done or sq_boss__knight_ultra.get_health_fraction() <= 0.1)
    if boss_done:
        return
    place_squads([sq_minions_c_trooper_a, sq_minions_c_trooper_b, sq_minions_c_knight_a], [])

def boss_cleared():
    return boss_done

def arm_reactor():
    sp_specops_reactor.arm()

def core_destroyed():
    return sp_specops_reactor.is_destroyed()

def break_core():
    sp_specops_reactor.break_core()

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
    bundle_917e8c7e.seq_music_reactor.cue_mask(1)
    bundle_917e8c7e.seq_music_reactor.cue_start()

@startup()
script seq_cue_4():
    sleep_until(sp_placement_button._object.get_device_position() == 1)
    bundle_917e8c7e.seq_music_reactor.cue_mask(15)

@startup()
script seq_cue_5():
    sleep_until(o_door.get_device_position() == 1)
    sleep(1.6)
    bundle_917e8c7e.seq_music_reactor.cue_mask(7)
# end of recorded sequences

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_3\mars_portal_3\enc_lowergarden_portal3.es
#
# The lower garden: the encounter of phase_lowergarden. The harpies and snipers, then the wave
# prefabs in the order of their names, the last wave_boss. Order, grouping and limits are
# stand-ins.

@activity_bundle("enc_lowergarden_portal3")
bool lower_done = false
trigger_volume tv_gate
player_trigger pt_gate bind(tv_gate)
squad sq_harpy_right
squad sq_harpy_left
squad sq_sniper_right
squad sq_sniper_left
objective obj_lowergarden_portal3
object o_lowergarden_door
mars_portal_3_wave smp_lower1
mars_portal_3_wave smp_lower2
mars_portal_3_wave smp_lower3
mars_portal_3_wave smp_lower4
mars_portal_3_wave smp_lower5
mars_portal_3_wave cloud_sniper1
mars_portal_3_wave cloud_sniper2
mars_portal_3_wave cloud_sniper3
mars_portal_3_wave cloud_sniper4
mars_portal_3_wave cloud_sniper5
mars_portal_3_wave vexcloud_lowgarden
mars_portal_3_wave wave_1_back
mars_portal_3_wave wave_1_front
mars_portal_3_wave wave_1_front_1
mars_portal_3_wave wave_2_front
mars_portal_3_wave wave_2_top
mars_portal_3_wave wave_2_top_1
mars_portal_3_wave wave_2_harpy1
mars_portal_3_wave wave_2_harpy2
mars_portal_3_wave wave_3_back
mars_portal_3_wave wave_3_harpy1
mars_portal_3_wave wave_3_harpy2
mars_portal_3_wave cloud_hydra_top
mars_portal_3_wave cloud_hydra_left
mars_portal_3_wave cloud_hydra_right
mars_portal_3_wave cloud_hydra_front
mars_portal_3_wave wave_boss
mars_portal_3_squadwait cw_0
mars_portal_3_squadwait cw_1
mars_portal_3_squadwait cw_2
mars_portal_3_squadwait cw_3

def arm_squad(sq):
    sq.set_objective(obj_lowergarden_portal3)

# The wait on a squad (ours, see mars_portal_3_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_harpy_right:
        cw_0.mark()
    if sq == sq_harpy_left:
        cw_1.mark()
    if sq == sq_sniper_right:
        cw_2.mark()
    if sq == sq_sniper_left:
        cw_3.mark()
    pass

def squad_gone(sq):
    if sq == sq_harpy_right:
        return cw_0.gone(sq_harpy_right, "sq_harpy_right", false, "")
    if sq == sq_harpy_left:
        return cw_1.gone(sq_harpy_left, "sq_harpy_left", false, "")
    if sq == sq_sniper_right:
        return cw_2.gone(sq_sniper_right, "sq_sniper_right", false, "")
    if sq == sq_sniper_left:
        return cw_3.gone(sq_sniper_left, "sq_sniper_left", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_harpy_right, "sq_harpy_right", false, "") or held
        held = cw_1.observe(sq_harpy_left, "sq_harpy_left", false, "") or held
        held = cw_2.observe(sq_sniper_right, "sq_sniper_right", false, "") or held
        held = cw_3.observe(sq_sniper_left, "sq_sniper_left", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_3: no squad report from the game yet in this world: waits hold")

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
    o_lowergarden_door.create()
    o_lowergarden_door.set_device_position(1)

def wave(squads):
    for sq in squads:
        carry_mark(sq)
        sq.place()
    sleep(8)
    sleep_until_timeout(group_dead(squads), 90)  # open value: ours

def begin_lower():
    sc_lower.wake()

script sc_lower():
    fight([sq_harpy_right, sq_harpy_left, sq_sniper_right, sq_sniper_left], [])
    smp_lower1.arm()
    smp_lower2.arm()
    smp_lower3.arm()
    smp_lower4.arm()
    smp_lower5.arm()
    wave([smp_lower1._squad[0], smp_lower2._squad[0], smp_lower3._squad[0], smp_lower4._squad[0], smp_lower5._squad[0]])
    cloud_sniper1.arm()
    cloud_sniper2.arm()
    cloud_sniper3.arm()
    cloud_sniper4.arm()
    cloud_sniper5.arm()
    vexcloud_lowgarden.arm()
    wave([cloud_sniper1._squad[0], cloud_sniper2._squad[0], cloud_sniper3._squad[0], cloud_sniper4._squad[0], cloud_sniper5._squad[0], vexcloud_lowgarden._squad[0]])
    wave_1_back.arm()
    wave_1_front.arm()
    wave_1_front_1.arm()
    wave([wave_1_back._squad[0], wave_1_front._squad[0], wave_1_front_1._squad[0]])
    wave_2_front.arm()
    wave_2_top.arm()
    wave_2_top_1.arm()
    wave_2_harpy1.arm()
    wave_2_harpy2.arm()
    wave([wave_2_front._squad[0], wave_2_top._squad[0], wave_2_top_1._squad[0], wave_2_harpy1._squad[0], wave_2_harpy2._squad[0]])
    wave_3_back.arm()
    wave_3_harpy1.arm()
    wave_3_harpy2.arm()
    wave([wave_3_back._squad[0], wave_3_harpy1._squad[0], wave_3_harpy2._squad[0]])
    cloud_hydra_top.arm()
    cloud_hydra_left.arm()
    cloud_hydra_right.arm()
    cloud_hydra_front.arm()
    wave([cloud_hydra_top._squad[0], cloud_hydra_left._squad[0], cloud_hydra_right._squad[0], cloud_hydra_front._squad[0]])
    wave_boss.arm()
    wave([wave_boss._squad[0]])
    lower_done = true

def lower_cleared():
    return lower_done

def at_gate():
    return pt_gate.is_triggered()

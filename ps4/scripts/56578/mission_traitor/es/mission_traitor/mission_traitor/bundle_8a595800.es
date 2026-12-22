# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_traitor\mission_traitor\bundle_8a595800.es
#
# The tower: the bundle 0x8a595800 (slice set 192; no name found for it). begin_chasm() puts the
# servitors on their task and gives each of the three skiff volumes a Vex cloud and a Fallen pack;
# begin_boss() runs the boss from one table (boss and cloud, the servitors' new task, the escorts,
# the shanks). The boss counts as taken once his health is under a twentieth and, unless
# D1_SCRIPTS_SKOLAS_CAPTURE is enabled, his squad has fallen. With capture enabled the 56578
# performance starts at that health threshold. Not written: the boss's two stages, the stand-down
# after the capture, the mid platform's cloud, the skiffs' flights, the captain's squads.

@activity_bundle(0x8a595800)
bool boss_captured = false
objective obj_tower_m09
trigger_volume tv_skiff01
player_trigger pt_skiff01 bind(tv_skiff01)
trigger_volume tv_skiff02
player_trigger pt_skiff02 bind(tv_skiff02)
trigger_volume tv_skiff03
player_trigger pt_skiff03 bind(tv_skiff03)
squad sq_top_front01
squad sq_top_side01
squad sq_back_platform
squad sq_top_anchor
squad sq_servitor01
squad sq_servitor02
squad sq_boss
squad sq_boss_skiff01
squad sq_boss_skiff02
squad sq_boss_adds01
squad sq_boss_adds02
squad sq_shanks_top
squad cloud_bridge_squad
squad cloud_neck_squad
squad cloud_bend_squad
squad cloud_end_squad
squad_member sq_boss__ultra_captain
performance boss_capture_performance
mission_traitor_squadwait cw_0

# The wait on a squad (ours, see mission_traitor_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_boss:
        cw_0.mark()
    pass

def squad_gone(sq):
    if sq == sq_boss:
        return cw_0.gone(sq_boss, "sq_boss", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_boss, "sq_boss", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_traitor: no squad report from the game yet in this world: waits hold")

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

def begin_chasm():
    begin_chasm_0.wake()
    begin_chasm_1.wake()
    begin_chasm_2.wake()
    begin_chasm_3.wake()

script begin_chasm_0():
    sq_servitor01.set_objective(obj_tower_m09)
    sq_servitor01.set_task("0xF4BDA6EC")
    sq_servitor01.place()
    sq_servitor02.set_objective(obj_tower_m09)
    sq_servitor02.set_task("0xF4BDA6EC")
    sq_servitor02.place()

script begin_chasm_1():
    pt_skiff01.reset()
    sleep_until(pt_skiff01.is_triggered())
    cloud_bridge_squad.set_objective(obj_tower_m09)
    cloud_bridge_squad.place()
    sq_top_front01.set_objective(obj_tower_m09)
    sq_top_front01.set_task("0xFA92A116")
    sq_top_front01.place()

script begin_chasm_2():
    pt_skiff02.reset()
    sleep_until(pt_skiff02.is_triggered())
    cloud_neck_squad.set_objective(obj_tower_m09)
    cloud_neck_squad.place()
    sq_top_side01.set_objective(obj_tower_m09)
    sq_top_side01.set_task("0x2DD82C3D")
    sq_top_side01.place()
    sleep(3)
    sq_top_anchor.set_objective(obj_tower_m09)
    sq_top_anchor.set_task("0x9630BAC9")
    sq_top_anchor.place()

script begin_chasm_3():
    pt_skiff03.reset()
    sleep_until(pt_skiff03.is_triggered())
    cloud_bend_squad.set_objective(obj_tower_m09)
    cloud_bend_squad.place()
    sq_back_platform.set_objective(obj_tower_m09)
    sq_back_platform.set_task("0x3F4F7D56")
    sq_back_platform.place()

def begin_boss():
    begin_boss_0.wake()
    begin_boss_1.wake()
    begin_boss_2.wake()

script begin_boss_0():
    cloud_end_squad.set_objective(obj_tower_m09)
    cloud_end_squad.place()
    sq_boss.set_objective(obj_tower_m09)
    sq_boss.set_task("0x7C9DA825")
    carry_mark(sq_boss)
    sq_boss.place()
    sleep(7)
    sq_boss.set_task("0x2540BAB4")
    sq_servitor01.set_task("0xA21CB91C")
    sq_servitor02.set_task("0xA21CB91C")
    sq_boss_skiff01.set_objective(obj_tower_m09)
    sq_boss_skiff01.set_task("0x2DD82C3D")
    sq_boss_skiff01.place()
    sq_boss_skiff02.set_objective(obj_tower_m09)
    sq_boss_skiff02.set_task("0x2DD82C3D")
    sq_boss_skiff02.place()
    sleep(7)
    sq_shanks_top.set_objective(obj_tower_m09)
    sq_shanks_top.set_task("0x3995B69E")
    sq_shanks_top.place()
    sleep_until(sq_boss__ultra_captain.get_health_fraction() < 0.05)
    if sq_boss.capture_enabled():
        boss_capture_performance.start_performance("0xEF912B79")
    else:
        sleep_until(squads_dead([sq_boss], []))
    boss_captured = true
    if sq_boss.capture_enabled():
        sleep(9)
        sq_boss.set_task("0x5CFE4C22")
        sleep(12)
        boss_capture_performance.cue_performance("0xB6622307")

script begin_boss_1():
    sleep(15)
    sq_boss_adds01.set_objective(obj_tower_m09)
    sq_boss_adds01.set_task("0x832E5E40")
    sq_boss_adds01.place()

script begin_boss_2():
    sleep(14)
    sq_boss_adds02.set_objective(obj_tower_m09)
    sq_boss_adds02.set_task("0x832E5E40")
    sq_boss_adds02.place()

def is_boss_captured():
    return boss_captured

def uses_capture():
    return sq_boss.capture_enabled()

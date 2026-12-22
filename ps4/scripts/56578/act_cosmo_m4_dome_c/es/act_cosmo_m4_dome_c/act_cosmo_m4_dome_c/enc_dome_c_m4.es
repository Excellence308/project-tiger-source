# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_cosmo_m4_dome_c\act_cosmo_m4_dome_c\enc_dome_c_m4.es
#
# The dome's control level: the bundle enc_dome_c_m4 (slice set 72), served by one run of the live
# capture once slice 72 is entered. Written, in the order that run serves them: the corridor
# squads (sq_fallen_corridor01a, 01c1, 01d, 02a, 02b), the landing, corridor 01b, flank and raised
# squads, the control entrance squads (sq_fallen_controlentrance01, controlentrance_shanks,
# controlentrance_guards), the control ambush (sq_fallen_ctrlambush01 to 03), the o2 placement
# (obj_placement_m4_o2), the satellite event objects and terminal device
# (o_hei_satellite_event_a01, a02, o_terminal_invis_device), the Hive assault in three groups (the
# first thrall squads with a heavy, then thrall[0] with troopers 02a and b and a heavy, then
# thrall[1] with troopers 03a to c and a heavy) and the finish placement
# (obj_placement_m4_finish). Which objective each belongs to is ours; the group order is capture.
# The auto door (o_auto_door02) is created open (device position 1) as the mission starts (the
# value is the reference's, the place ours), the two satellite objects go to 0 and then 1 (3 s
# apart) and the o2 console to 0.28 once used, all the 56578 reference notes' values and order;
# the console's flicker is not written. Not written: the other thrall elements (thrall[2] to [4]),
# the other troopers and heavies, the second thrall and landing squads
# (sq_hive_assault_thrall_first3, sq_t2_*, sq_ds_*), the sniper squad, the other spawn monitors
# (pm_*), the wave announce sequence and action points, the squad groups and what places any of
# them (trigger firing is never on the wire).

@activity_bundle("enc_dome_c_m4")
object o_auto_door02
object o_hei_satellite_event_a01
object o_hei_satellite_event_a02
object o_terminal_invis_device
player_monitor pm_refresh_corridor01
player_monitor pm_corridor01c_spawn
player_monitor pm_corridor01d_spawn
player_monitor pm_refresh_corridor02
player_monitor pm_refresh_outdoor_enc01
player_monitor pm_outdoor_enc_start
player_monitor pm_outdoor_enc_wave02
player_monitor pm_refresh_guards01
objective obj_dome_c_m4_fallen
objective obj_dome_c_m4_hive
sequence seq_hive_wave_announce
squad sq_fallen_corridor01a
squad sq_fallen_corridor01b
squad sq_fallen_corridor01c1
squad sq_fallen_corridor01c2
squad sq_fallen_corridor01d
squad sq_fallen_corridor02a
squad sq_fallen_corridor02b
squad sq_fallen_landing01
squad sq_fallen_flank01
squad sq_fallen_raised01
squad sq_fallen_controlentrance01
squad sq_fallen_controlentrance_shanks
squad sq_fallen_controlentrance_guards
squad sq_fallen_ctrlambush01
squad sq_fallen_ctrlambush02
squad sq_fallen_ctrlambush03
squad sq_hive_assault_thrall_first1
squad sq_hive_assault_thrall_first2
squad sq_hive_assault_thrall_first3
squad sq_hive_assault_trooper02a
squad sq_hive_assault_trooper02b
squad sq_hive_assault_trooper02c
squad sq_hive_assault_trooper03a
squad sq_hive_assault_trooper03b
squad sq_hive_assault_trooper03c
squad sq_hive_assault_trooper03d
squad sq_hive_assault_heavy01a
squad sq_hive_assault_heavy01b
squad sq_hive_assault_heavy02a
squad sq_hive_assault_heavy02b
squad sq_hive_assault_heavy03a
squad sq_hive_assault_heavy03b
static_array<squad, 5> sq_hive_assault_thrall
act_cosmo_m4_dome_c_interact obj_placement_m4_o2
act_cosmo_m4_dome_c_interact obj_placement_m4_finish
act_cosmo_m4_dome_c_squadwait cw_0
act_cosmo_m4_dome_c_squadwait cw_1
act_cosmo_m4_dome_c_squadwait cw_2
act_cosmo_m4_dome_c_squadwait cw_3
act_cosmo_m4_dome_c_squadwait cw_4
act_cosmo_m4_dome_c_squadwait cw_5
act_cosmo_m4_dome_c_squadwait cw_6
act_cosmo_m4_dome_c_squadwait cw_7

# The wait on a squad (ours, see act_cosmo_m4_dome_c_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_fallen_flank01:
        cw_0.mark()
    if sq == sq_hive_assault_thrall_first2:
        cw_1.mark()
    if sq == sq_hive_assault_trooper02a:
        cw_2.mark()
    if sq == sq_hive_assault_trooper02b:
        cw_3.mark()
    if sq == sq_hive_assault_trooper03a:
        cw_4.mark()
    if sq == sq_hive_assault_trooper03b:
        cw_5.mark()
    if sq == sq_hive_assault_trooper03c:
        cw_6.mark()
    if sq == sq_hive_assault_heavy03a:
        cw_7.mark()
    pass

def squad_gone(sq):
    if sq == sq_fallen_flank01:
        return cw_0.gone(sq_fallen_flank01, "sq_fallen_flank01", false, "")
    if sq == sq_hive_assault_thrall_first2:
        return cw_1.gone(sq_hive_assault_thrall_first2, "sq_hive_assault_thrall_first2", false, "")
    if sq == sq_hive_assault_trooper02a:
        return cw_2.gone(sq_hive_assault_trooper02a, "sq_hive_assault_trooper02a", false, "")
    if sq == sq_hive_assault_trooper02b:
        return cw_3.gone(sq_hive_assault_trooper02b, "sq_hive_assault_trooper02b", false, "")
    if sq == sq_hive_assault_trooper03a:
        return cw_4.gone(sq_hive_assault_trooper03a, "sq_hive_assault_trooper03a", true, "in the last fight of this world, before its end")
    if sq == sq_hive_assault_trooper03b:
        return cw_5.gone(sq_hive_assault_trooper03b, "sq_hive_assault_trooper03b", true, "in the last fight of this world, before its end")
    if sq == sq_hive_assault_trooper03c:
        return cw_6.gone(sq_hive_assault_trooper03c, "sq_hive_assault_trooper03c", true, "in the last fight of this world, before its end")
    if sq == sq_hive_assault_heavy03a:
        return cw_7.gone(sq_hive_assault_heavy03a, "sq_hive_assault_heavy03a", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_fallen_flank01, "sq_fallen_flank01", false, "") or held
        held = cw_1.observe(sq_hive_assault_thrall_first2, "sq_hive_assault_thrall_first2", false, "") or held
        held = cw_2.observe(sq_hive_assault_trooper02a, "sq_hive_assault_trooper02a", false, "") or held
        held = cw_3.observe(sq_hive_assault_trooper02b, "sq_hive_assault_trooper02b", false, "") or held
        held = cw_4.observe(sq_hive_assault_trooper03a, "sq_hive_assault_trooper03a", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(sq_hive_assault_trooper03b, "sq_hive_assault_trooper03b", true, "in the last fight of this world, before its end") or held
        held = cw_6.observe(sq_hive_assault_trooper03c, "sq_hive_assault_trooper03c", true, "in the last fight of this world, before its end") or held
        held = cw_7.observe(sq_hive_assault_heavy03a, "sq_hive_assault_heavy03a", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_cosmo_m4_dome_c: no squad report from the game yet in this world: waits hold")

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

# Each side's squads are pointed at their own AI objective as the mission starts and tasked before they are placed or moved on; without a task a
# placed squad stands where it spawned. The control level is two scripts, one per phase, that walk the tables in the generator. Not written: the
# Fallen skiff and the Hive ships (command scripts), so a squad the reference drops from a ship is placed at that moment instead.
# The auto door opens as the mission starts, with nothing to wait for: the value 1 is the 56578 reference notes', the place is ours (the
# reference does it at the bundle's startup, and the party meets this door before the control level's phase).
def open_auto_door():
    o_auto_door02.create()
    o_auto_door02.set_device_position(1)
    for sq in [sq_fallen_corridor01a, sq_fallen_corridor01b, sq_fallen_corridor01c1, sq_fallen_corridor01c2, sq_fallen_corridor01d, sq_fallen_corridor02a, sq_fallen_corridor02b, sq_fallen_landing01, sq_fallen_flank01, sq_fallen_raised01, sq_fallen_controlentrance01, sq_fallen_controlentrance_shanks, sq_fallen_controlentrance_guards, sq_fallen_ctrlambush01, sq_fallen_ctrlambush02, sq_fallen_ctrlambush03]:
        sq.set_objective(obj_dome_c_m4_fallen)
    for sq in [sq_hive_assault_thrall[0], sq_hive_assault_thrall[1], sq_hive_assault_thrall_first1, sq_hive_assault_thrall_first2, sq_hive_assault_thrall_first3, sq_hive_assault_trooper02a, sq_hive_assault_trooper02b, sq_hive_assault_trooper02c, sq_hive_assault_trooper03a, sq_hive_assault_trooper03b, sq_hive_assault_trooper03c, sq_hive_assault_trooper03d, sq_hive_assault_heavy01a, sq_hive_assault_heavy01b, sq_hive_assault_heavy02a, sq_hive_assault_heavy02b, sq_hive_assault_heavy03a, sq_hive_assault_heavy03b]:
        sq.set_objective(obj_dome_c_m4_hive)
    sq_fallen_corridor01a.set_task("0x3063824D")
    sq_fallen_corridor01b.set_task("0x2B7C851A")
    sq_fallen_corridor02a.set_task("0x2B7C8519")
    sq_fallen_corridor02b.set_task("0x3C7C73C1")
    sq_fallen_corridor01a.place()
    sq_fallen_corridor01b.place()
    sq_fallen_corridor02a.place()
    sq_fallen_corridor02b.place()

def begin_corridors():
    run_corridors.wake()

# The Fallen of the corridors, the landing, the guards and the ambush. The landing squad is placed where the skiff would set it down.
script run_corridors():
    sleep(6)
    sq_fallen_corridor01a.set_task("0x2B7C851F")
    sleep_until(pm_refresh_corridor01.was_entered() or pm_corridor01d_spawn.was_entered() or pm_refresh_corridor02.was_entered() or pm_refresh_outdoor_enc01.was_entered() or pm_outdoor_enc_start.was_entered())
    sq_fallen_corridor01a.set_task("0x3063824D")
    sleep_until(pm_corridor01c_spawn.was_entered() or pm_corridor01d_spawn.was_entered() or pm_refresh_corridor02.was_entered() or pm_refresh_outdoor_enc01.was_entered() or pm_outdoor_enc_start.was_entered())
    sq_fallen_corridor01c1.set_task("0xE8837089")
    sq_fallen_corridor01d.set_task("0x79A61F55")
    sq_fallen_corridor01c1.place()
    sq_fallen_corridor01d.place()
    sleep_until((sq_fallen_corridor02a.was_reported_alive() and sq_fallen_corridor02a.alive_count() == 0) or pm_refresh_outdoor_enc01.was_entered() or pm_outdoor_enc_start.was_entered())
    sq_fallen_corridor02a.set_task("0x7AA620AB")
    sq_fallen_corridor02b.set_task("0x7AA620AB")
    sleep_until(pm_refresh_outdoor_enc01.was_entered() or pm_outdoor_enc_start.was_entered())
    sq_fallen_corridor01a.set_task("0x2B7C851E")
    sq_fallen_corridor01b.set_task("0x2B7C851E")
    sq_fallen_corridor01c1.set_task("0x2B7C851E")
    sq_fallen_corridor01d.set_task("0x2B7C851E")
    sq_fallen_corridor02a.set_task("0x2B7C851E")
    sq_fallen_corridor02b.set_task("0x2B7C851E")
    sq_fallen_flank01.set_task("0x56D1F80B")
    sq_fallen_raised01.set_task("0x3FB06BC8")
    sq_fallen_landing01.set_task("0xA422EB12")
    carry_mark(sq_fallen_flank01)
    sq_fallen_flank01.place()
    sq_fallen_raised01.place()
    sq_fallen_landing01.place()
    sleep(5)
    sleep_until(sq_fallen_flank01.was_reported_alive() and sq_fallen_flank01.alive_count() <= 1)
    sq_fallen_landing01.set_task("0xA37293E5")
    sq_fallen_flank01.set_task("0xA37293E5")
    sleep_until(squads_dead([sq_fallen_flank01], []))
    sleep(6)
    sq_fallen_landing01.set_task("0xF88C44FE")
    sq_fallen_flank01.set_task("0xF88C44FE")
    sq_fallen_raised01.set_task("0xF88C44FE")
    sq_fallen_controlentrance01.set_task("0x69B0C736")
    sq_fallen_controlentrance_shanks.set_task("0xAE2A5D00")
    sq_fallen_controlentrance_guards.set_task("0xE62C9256")
    sq_fallen_controlentrance01.place()
    sq_fallen_controlentrance_shanks.place()
    sq_fallen_controlentrance_guards.place()
    sleep_until(pm_refresh_guards01.was_entered())
    sq_fallen_controlentrance01.set_task("0x2B7C8518")
    sq_fallen_ctrlambush01.set_task("0x796C857D")
    sq_fallen_ctrlambush03.set_task("0x796C857D")
    sq_fallen_ctrlambush02.set_task("0x796C857D")
    sq_fallen_ctrlambush01.place()
    sq_fallen_ctrlambush03.place()
    sq_fallen_ctrlambush02.place()
    sleep(5)
    sq_fallen_controlentrance01.set_task("0xE62C9256")

def arm_o2():
    obj_placement_m4_o2.arm()

def o2_used():
    return obj_placement_m4_o2.used()

def o2_disarm():
    obj_placement_m4_o2.disarm()

# the console: device position 0.28 once it is used (the 56578 reference notes' value; its flicker afterwards is not written)
def begin_console():
    sc_o2_console_state.wake()

script sc_o2_console_state():
    sleep_until(obj_placement_m4_o2.used())  # ours: the console shows its state once a player has used it
    obj_placement_m4_o2._object.set_device_position(0.28)

def begin_assault():
    o_hei_satellite_event_a01.create()
    o_hei_satellite_event_a02.create()
    o_terminal_invis_device.create()
    sc_satellites.wake()
    run_hive_waves.wake()

# the two satellite objects: device position 0 as they appear, then 1 and, 3 s later, 1 (the 56578 reference notes' values and
# 3 s; the reference writes the first 1 once the terminal device exists, which is here)
script sc_satellites():
    o_hei_satellite_event_a01.set_device_position(0)
    o_hei_satellite_event_a02.set_device_position(0)
    o_hei_satellite_event_a01.set_device_position(1)
    sleep(3)  # the 56578 reference notes' timing
    o_hei_satellite_event_a02.set_device_position(1)

# The three Hive waves, each squad placed where its ship would drop it, with the reference's gaps and tasks. The first step is the party's arrival at
# the second monitor; the later waits are on squads that have been reported alive and have fallen.
script run_hive_waves():
    sleep_until(pm_outdoor_enc_wave02.test_any_inside())
    sleep(14)
    sq_hive_assault_thrall_first1.set_task("0x35D0A469")
    sq_hive_assault_thrall_first2.set_task("0x35D0A469")
    sq_hive_assault_thrall_first1.place()
    carry_mark(sq_hive_assault_thrall_first2)
    sq_hive_assault_thrall_first2.place()
    seq_hive_wave_announce.start()
    sleep(5)
    sq_hive_assault_heavy01a.set_task("0x56D7ABC2")
    sq_hive_assault_heavy01a.place()
    sleep(3)
    sleep_until(squads_dead([sq_hive_assault_thrall_first2], []))
    sleep(21)
    sq_hive_assault_thrall[0].set_task("0x35D0A469")
    sq_hive_assault_thrall[0].place()
    sleep(5)
    sq_hive_assault_trooper02a.set_task("0x5669B0C8")
    carry_mark(sq_hive_assault_trooper02a)
    sq_hive_assault_trooper02a.place()
    sleep(3)
    sq_hive_assault_trooper02b.set_task("0x5669B0C8")
    carry_mark(sq_hive_assault_trooper02b)
    sq_hive_assault_trooper02b.place()
    sleep(4)
    sq_hive_assault_heavy02a.set_task("0x2B7C851C")
    sq_hive_assault_heavy02a.place()
    sleep(3)
    sleep_until(squads_dead([sq_hive_assault_trooper02a, sq_hive_assault_trooper02b], []))
    sleep(1)
    sq_hive_assault_thrall[1].set_task("0x35D0A469")
    sq_hive_assault_thrall[1].place()
    sq_hive_assault_trooper02a.set_task("0x2B7C851F")
    sq_hive_assault_trooper02b.set_task("0x2B7C851F")
    sq_hive_assault_heavy01a.set_task("0x2B7C851F")
    sleep(12)
    sq_hive_assault_trooper03a.set_task("0xA422EB12")
    carry_mark(sq_hive_assault_trooper03a)
    sq_hive_assault_trooper03a.place()
    sleep(3)
    sq_hive_assault_trooper03b.set_task("0xA422EB12")
    carry_mark(sq_hive_assault_trooper03b)
    sq_hive_assault_trooper03b.place()
    sleep(3)
    sq_hive_assault_trooper03c.set_task("0xA422EB12")
    carry_mark(sq_hive_assault_trooper03c)
    sq_hive_assault_trooper03c.place()
    sleep(5)
    sq_hive_assault_heavy03a.set_task("0x2B7C851D")
    carry_mark(sq_hive_assault_heavy03a)
    sq_hive_assault_heavy03a.place()
    sleep(14)
    sq_hive_assault_trooper03a.set_task("0x2B7C851F")
    sq_hive_assault_trooper03b.set_task("0x2B7C851F")
    sq_hive_assault_trooper03c.set_task("0x2B7C851F")

# the phase ends once the last wave (the Knight included) has been reported and has fallen
def assault_cleared():
    return squads_dead([sq_hive_assault_trooper03a, sq_hive_assault_trooper03b, sq_hive_assault_trooper03c, sq_hive_assault_heavy03a], [])

def arm_finish():
    obj_placement_m4_finish.arm()

# the finish is done by the area, not by a use: its flag goes with the objective
def disarm_finish():
    obj_placement_m4_finish.disarm()

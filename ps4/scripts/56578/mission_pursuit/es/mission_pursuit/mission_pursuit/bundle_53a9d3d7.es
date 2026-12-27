# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_pursuit\mission_pursuit\bundle_53a9d3d7.es
#
# The cliff: the bundle 0x53a9d3d7 (slice set 48; no name found for it). begin_dock() puts Skolas,
# the flat's dregs, the cliff snipers and the summit's vandals and captain on their tasks, makes
# the laser web and takes it down once the summit's captain is dead; the exploder volume and the
# skiff volume each have a lane of their own. The flee trigger is armed there too, so a party that
# crosses it early still counts. begin_skolas() is the chase: the pushers go, and once the flee
# trigger has fired (inferred from its name) or Skolas is dead, whichever is first, his squad is
# removed and he counts as gone. Unknown: the cue the flee performance is started with (the export
# holds only the row's name, so it is not driven), and whether the client takes a standing Skolas
# out of the world on the removal (not seen in game). Not written: the teleport point sequence,
# the skiff's flight.

@activity_bundle(0x53a9d3d7)
bool summit_cleared = false
bool skolas_flee_crossed = false
bool skolas_fled = false
trigger_volume cliff_shank_exploder_trigger_volume
player_trigger cliff_shank_exploder_player_trigger bind(cliff_shank_exploder_trigger_volume)
trigger_volume cliff_skiff_trigger_volume
player_trigger cliff_skiff_player_trigger bind(cliff_skiff_trigger_volume)
trigger_volume skolas_flee_trigger_volume
player_trigger skolas_flee_player_trigger bind(skolas_flee_trigger_volume)
performance skolas_flee_performance
objective main_objective
object laserweb_object
object laserweb_pusher_1_object
object laserweb_pusher_2_object
object laserweb_nutblock_1_object
object laserweb_nutblock_2_object
object laserweb_nutblock_3_object
object laserweb_nutblock_4_object
object laserweb_nutblock_5_object
object laserweb_nutblock_6_object
static_array<squad, 3> cliff_dreg_squads
squad skolas_squad
squad cliff_skiff_squad
static_array<squad, 1> summit_captain_major_squads
static_array<squad, 3> flat_dreg_squads
static_array<squad, 2> cliff_shank_sniper_squads
static_array<squad, 2> summit_vandal_squads
static_array<squad, 4> cliff_shank_exploder_squads
static_array<squad, 2> cliff_servitor_squads
mission_pursuit_squadwait cw_0
mission_pursuit_squadwait cw_1

# The wait on a squad (ours, see mission_pursuit_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == summit_captain_major_squads[0]:
        cw_0.mark()
    if sq == skolas_squad:
        cw_1.mark()
    pass

def squad_gone(sq):
    if sq == summit_captain_major_squads[0]:
        return cw_0.gone(summit_captain_major_squads[0], "summit_captain_major_squads[0]", false, "")
    if sq == skolas_squad:
        return cw_1.gone(skolas_squad, "skolas_squad", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(summit_captain_major_squads[0], "summit_captain_major_squads[0]", false, "") or held
        held = cw_1.observe(skolas_squad, "skolas_squad", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_pursuit: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending():
            if idle_after([summit_captain_major_squads[0], skolas_squad], []) > 0:
                cw_0.give_up("summit_captain_major_squads[0]", summit_captain_major_squads[0], true)
                cw_1.give_up("skolas_squad", skolas_squad, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == summit_captain_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == skolas_squad:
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
    if sq == summit_captain_major_squads[0]:
        return cw_0.still_for()
    if sq == skolas_squad:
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

def begin_dock():
    begin_dock_0.wake()
    begin_dock_1.wake()
    begin_dock_2.wake()
    begin_dock_3.wake()

script begin_dock_0():
    laserweb_object.create()
    laserweb_pusher_1_object.create()
    laserweb_pusher_2_object.create()
    laserweb_nutblock_1_object.create()
    laserweb_nutblock_2_object.create()
    laserweb_nutblock_3_object.create()
    laserweb_nutblock_4_object.create()
    laserweb_nutblock_5_object.create()
    laserweb_nutblock_6_object.create()
    skolas_squad.set_objective(main_objective)
    carry_mark(skolas_squad)
    skolas_squad.place()
    flat_dreg_squads[0].set_objective(main_objective)
    flat_dreg_squads[0].set_task("0x4B2A75D7")
    flat_dreg_squads[0].place()
    flat_dreg_squads[1].set_objective(main_objective)
    flat_dreg_squads[1].set_task("0x4B2A75D7")
    flat_dreg_squads[1].place()
    flat_dreg_squads[2].set_objective(main_objective)
    flat_dreg_squads[2].set_task("0x4B2A75D7")
    flat_dreg_squads[2].place()
    cliff_shank_sniper_squads[0].set_objective(main_objective)
    cliff_shank_sniper_squads[0].set_task("0x596A4DB1")
    cliff_shank_sniper_squads[0].place()
    cliff_shank_sniper_squads[1].set_objective(main_objective)
    cliff_shank_sniper_squads[1].set_task("0x596A4DB1")
    cliff_shank_sniper_squads[1].place()
    summit_vandal_squads[0].set_objective(main_objective)
    summit_vandal_squads[0].set_task("0x0E29646F")
    summit_vandal_squads[0].place()
    summit_vandal_squads[1].set_objective(main_objective)
    summit_vandal_squads[1].set_task("0x0E29646F")
    summit_vandal_squads[1].place()
    summit_captain_major_squads[0].set_objective(main_objective)
    summit_captain_major_squads[0].set_task("0xFDBD64ED")
    carry_mark(summit_captain_major_squads[0])
    summit_captain_major_squads[0].place()
    sleep_until(squads_dead([summit_captain_major_squads[0]], []))
    laserweb_object.set_device_position(1)
    laserweb_pusher_1_object.delete_object()
    laserweb_pusher_2_object.delete_object()
    laserweb_nutblock_1_object.delete_object()
    laserweb_nutblock_2_object.delete_object()
    laserweb_nutblock_3_object.delete_object()
    laserweb_nutblock_4_object.delete_object()
    laserweb_nutblock_5_object.delete_object()
    laserweb_nutblock_6_object.delete_object()
    summit_cleared = true

script begin_dock_1():
    skolas_flee_player_trigger.reset()
    sleep_until(skolas_flee_player_trigger.is_triggered())
    skolas_flee_crossed = true

script begin_dock_2():
    cliff_shank_exploder_player_trigger.reset()
    sleep_until(cliff_shank_exploder_player_trigger.is_triggered())
    cliff_shank_exploder_squads[0].set_objective(main_objective)
    cliff_shank_exploder_squads[0].set_task("0x9C6FEEFB")
    cliff_shank_exploder_squads[0].place()
    cliff_shank_exploder_squads[1].set_objective(main_objective)
    cliff_shank_exploder_squads[1].set_task("0x9C6FEEFB")
    cliff_shank_exploder_squads[1].place()
    cliff_shank_exploder_squads[2].set_objective(main_objective)
    cliff_shank_exploder_squads[2].set_task("0x9C6FEEFB")
    cliff_shank_exploder_squads[2].place()
    cliff_shank_exploder_squads[3].set_objective(main_objective)
    cliff_shank_exploder_squads[3].set_task("0x9C6FEEFB")
    cliff_shank_exploder_squads[3].place()

script begin_dock_3():
    cliff_skiff_player_trigger.reset()
    sleep_until(cliff_skiff_player_trigger.is_triggered())
    cliff_skiff_squad.set_objective(main_objective)
    cliff_skiff_squad.place()
    sleep(4.2)
    cliff_dreg_squads[0].set_objective(main_objective)
    cliff_dreg_squads[0].set_task("0x43DEF13A")
    cliff_dreg_squads[0].place()
    sleep(5.2)
    cliff_servitor_squads[0].set_objective(main_objective)
    cliff_servitor_squads[0].set_task("0x5FE00D10")
    cliff_servitor_squads[0].place()
    cliff_servitor_squads[1].set_objective(main_objective)
    cliff_servitor_squads[1].set_task("0x5FE00D10")
    cliff_servitor_squads[1].place()
    sleep(3.8)
    cliff_dreg_squads[1].set_objective(main_objective)
    cliff_dreg_squads[1].set_task("0x43DEF13A")
    cliff_dreg_squads[1].place()
    sleep(5.2)
    cliff_dreg_squads[2].set_objective(main_objective)
    cliff_dreg_squads[2].set_task("0x43DEF13A")
    cliff_dreg_squads[2].place()

def is_summit_cleared():
    return summit_cleared

def is_skolas_flee_crossed():
    return skolas_flee_crossed

def begin_skolas():
    begin_skolas_0.wake()

script begin_skolas_0():
    laserweb_pusher_1_object.delete_object()
    laserweb_pusher_2_object.delete_object()
    sleep_until(skolas_flee_crossed or squads_dead([skolas_squad], []))
    skolas_squad.remove()
    skolas_fled = true

def is_skolas_fled():
    return skolas_fled

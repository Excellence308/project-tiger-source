# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_venus_m07_northern_tides\act_venus_m07_northern_tides\enc_north_tides_m07.es
#
# The boss group: the bundle enc_north_tides_m07 (slice set 104). Written: the squads one run of
# the live capture shows activate, in that order (the first transition squad, the middle hill and
# its cloud, the top hill and its cloud, the boss, the adds' cloud and the three boss goblin
# squads, the left hobgoblin and the two right hobgoblins with their clouds), the stairs, hill and
# transition triggers with their volumes (pt_btm_stairs, pt_mid_stairs, pt_top_hill,
# pt_transition) and the mega warpgate prefab (vex_mega_warpgate: the animated object and the
# gate's squad), and the invincible hop-on with the boss filter as he comes. Not written: the
# harpies and snipers of the boss and the hills, the fourth boss goblin squad, the back transition
# squad, the bottom hill squad, the roar sequence and the object, the clear filter, the kill
# volume, the squad groups (the rows list no children) and the candy objects: one run of the live
# capture does not show them change and what places them is not in the rows.

@activity_bundle("enc_north_tides_m07")
bool boss_done = false
trigger_volume tv_btm_stairs
player_trigger pt_btm_stairs bind(tv_btm_stairs)
trigger_volume tv_mid_stairs
player_trigger pt_mid_stairs bind(tv_mid_stairs)
trigger_volume tv_top_hill
player_trigger pt_top_hill bind(tv_top_hill)
trigger_volume tv_transition
player_trigger pt_transition bind(tv_transition)
squad_member sq_boss__ultra_minotaur
hop_on ho_invincible
object_filter of_boss
squad sq_transition_front
squad sq_transition_back
squad sq_btm_hill
squad sq_mid_hill_snipers
squad sq_top_hill_snipers
objective obj_north_tides_m07
squad sq_mid_hill01
squad sq_mid_hill02
squad sq_cloud_mid_hill
squad sq_top_hill01
squad sq_top_hill02
squad sq_cloud_top_hill
squad sq_boss
squad sq_boss_goblins01
squad sq_boss_goblins02
squad sq_boss_goblins03
squad sq_cloud_adds
squad sq_boss_hobgoblin_left
squad sq_boss_hobgoblin_right01
squad sq_boss_hobgoblin_right02
squad sq_cloud_left_hobgoblin
squad sq_cloud_right_hobgoblin01
squad sq_cloud_right_hobgoblin02
act_venus_m07_northern_tides_warpgate vex_mega_warpgate
act_venus_m07_northern_tides_squadwait cw_0
static_array<object, 15> candy_dynamic_objects
sequence minotaur_roar  # recorded sequences

def arm_squad(sq):
    sq.set_objective(obj_north_tides_m07)

# The wait on a squad (ours, see act_venus_m07_northern_tides_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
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
                print("act_venus_m07_northern_tides: no squad report from the game yet in this world: waits hold")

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

# The transition and bottom squads and the hill snipers are placed as the ascent begins; the mid hill comes in at the bottom stairs and the
# top hill at the middle stairs.
def begin_ascent():
    sc_ascent.wake()

script sc_ascent():
    arm_squad(sq_transition_front)
    sq_transition_front.set_task("0xEE54CB7F")  # ours (name match)
    sq_transition_front.place()
    arm_squad(sq_transition_back)
    sq_transition_back.set_task("0xEE54CB7C")  # ours (name match)
    sq_transition_back.place()
    arm_squad(sq_btm_hill)
    sq_btm_hill.set_task("0x6F36B7F0")  # ours (name match)
    sq_btm_hill.place()
    arm_squad(sq_mid_hill_snipers)
    sq_mid_hill_snipers.set_task("0xBCB44F96")  # ours (name match)
    sq_mid_hill_snipers.place()
    arm_squad(sq_top_hill_snipers)
    sq_top_hill_snipers.set_task("0x4A80488D")  # ours (name match)
    sq_top_hill_snipers.place()
    pt_btm_stairs.reset()
    pt_mid_stairs.reset()
    sleep_until(pt_btm_stairs.is_triggered())
    place_squads([sq_cloud_mid_hill], [])
    arm_squad(sq_mid_hill01)
    sq_mid_hill01.set_task("0x8B7E8CA0")  # ours (name match)
    sq_mid_hill01.place()
    arm_squad(sq_mid_hill02)
    sq_mid_hill02.set_task("0x7665576E")  # ours (name match)
    sq_mid_hill02.place()
    sleep_until(pt_mid_stairs.is_triggered())
    place_squads([sq_cloud_top_hill], [])
    arm_squad(sq_top_hill01)
    sq_top_hill01.set_task("0xA048BB8A")  # ours (name match)
    sq_top_hill01.place()
    arm_squad(sq_top_hill02)
    sq_top_hill02.set_task("0xA048BB8A")  # ours (name match)
    sq_top_hill02.place()

def begin_boss():
    sc_boss.wake()

# The big gate opens as the ring is full and the Gatelord is placed with it (ours: recordings place the gate, when is not in our
# notes); his adds come later (sc_boss_adds). His step through the gate is a plain placement here. He is invincible as he comes,
# as in one run of the live capture; that it ends 14 s on is ours. It ends on this clock alone, so he cannot stay invincible, and
# after a team wipe the clock starts again with him.
script sc_boss():
    of_boss.clear()
    of_boss.add(sq_boss)
    ho_invincible.set_filter(of_boss)
    vex_mega_warpgate.open_portal()
    arm_squad(sq_boss)
    sq_boss.set_task("0xADF8425E")  # ours (name match)
    carry_mark(sq_boss)
    sq_boss.place()
    sleep(14)
    ho_invincible.clear_filter()
    sc_boss_adds.wake()
    sleep_until(squads_dead([sq_boss], []))
    boss_done = true

def boss_cleared():
    return boss_done

# one recording: the adds come 40 s after him and the hobgoblins 6 s after those; neither once he is dead
script sc_boss_adds():
    sleep(26)
    if boss_done:
        return
    place_squads([sq_cloud_adds], [])
    arm_squad(sq_boss_goblins01)
    sq_boss_goblins01.set_task("0x2E3AB9C8")  # ours (name match)
    sq_boss_goblins01.place()
    arm_squad(sq_boss_goblins02)
    sq_boss_goblins02.set_task("0x2E3AB9C8")  # ours (name match)
    sq_boss_goblins02.place()
    arm_squad(sq_boss_goblins03)
    sq_boss_goblins03.set_task("0x2E3AB9C8")  # ours (name match)
    sq_boss_goblins03.place()
    sleep(6)
    if boss_done:
        return
    place_squads([sq_cloud_left_hobgoblin, sq_cloud_right_hobgoblin01, sq_cloud_right_hobgoblin02], [])
    arm_squad(sq_boss_hobgoblin_left)
    sq_boss_hobgoblin_left.set_task("0xF4E785B1")  # ours (name match)
    sq_boss_hobgoblin_left.place()
    arm_squad(sq_boss_hobgoblin_right01)
    sq_boss_hobgoblin_right01.set_task("0x15766666")  # ours (name match)
    sq_boss_hobgoblin_right01.place()
    arm_squad(sq_boss_hobgoblin_right02)
    sq_boss_hobgoblin_right02.set_task("0xB342D187")  # ours (name match)
    sq_boss_hobgoblin_right02.place()

# the gate goes two seconds after the Gatelord falls
script sc_warpgate():
    sleep(2)
    vex_mega_warpgate.arm()

def arm_warpgate():
    sc_warpgate.wake()

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_transition_front.area_entered()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    candy_dynamic_objects[0].create()
    candy_dynamic_objects[10].create()
    candy_dynamic_objects[11].create()
    candy_dynamic_objects[12].create()
    candy_dynamic_objects[13].create()
    candy_dynamic_objects[14].create()
    candy_dynamic_objects[1].create()
    candy_dynamic_objects[2].create()
    candy_dynamic_objects[3].create()
    candy_dynamic_objects[4].create()
    candy_dynamic_objects[5].create()
    candy_dynamic_objects[6].create()
    candy_dynamic_objects[7].create()
    candy_dynamic_objects[8].create()
    candy_dynamic_objects[9].create()
    vex_mega_warpgate.warpgate_large_animated.create()

@startup()
script sc_area():
    make_area()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_boss.was_reported_alive())
    minotaur_roar.cue_start()

@startup()
script seq_cue_2():
    sleep_until(sq_boss.was_reported_alive())
    sleep(7)
    minotaur_roar.cue_stop()
# end of recorded sequences

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m07_lowergarden\act_mars_m07_lowergarden\enc_lowergarden_m07.es
#
# The lower garden: the bundle enc_lowergarden_m07 (slice sets 104 and 105). Written: the squads
# one run of the live capture shows activate, in that order (on the entry to 104 the foyer's
# goblins and hobgoblin and the two glyphs' squads; then the centre's hydra, the glyph anchors and
# the nexus squads; in 105 the five minion waves, and the three heart minotaurs of the heart
# prefab sp_specops_heart; three of the five waves come with those here, see break_statue), the
# four triggers (pt_foyer, pt_glyph_a, pt_glyph_b, pt_center, each behind a volume; read from the
# names, ours), the two glyphs (sp_placement_glyphs; their objects are recorded going from 0 to 1)
# and the kiosk placement. Written besides (the 56578 reference notes' values, order and timing; a
# glyph's devices follow its scan, as there): the two control devices (o_device_control_east and
# _west) created at 0 and set to 1 as the glyphs are scanned, the two ghost cages (created and set
# to 1, then deleted), the spire's scaffolding, eye and tower of the door prefab
# (sp_specops_door), the block (up once the hydra is dead, down when the kiosk is used), the
# kiosk's own positions (0.1, then 1), the key and its lasers and the door to the heart (position
# 1, 27 s after the lasers appear). Not written: the glyph objects (o_glyph_a, o_glyph_b), which
# no recording shows made, the monitor and kill volumes, the minion objectives, the nav points and
# the boss row of type 62.

@activity_bundle("enc_lowergarden_m07")
bool glyphs_done = false
bool glyphs_late = false
bool center_done = false
bool minions_done = false
bool minions_begun = false
bool center_placed = false
bool kiosk_seen = false
bool heart_door_done = false
object o_block
object o_east_ghost_cage
object o_west_ghost_cage
object o_device_control_east
object o_device_control_west
trigger_volume tv_foyer
player_trigger pt_foyer bind(tv_foyer)
trigger_volume tv_glyph_a
player_trigger pt_glyph_a bind(tv_glyph_a)
trigger_volume tv_glyph_b
player_trigger pt_glyph_b bind(tv_glyph_b)
trigger_volume tv_center
player_trigger pt_center bind(tv_center)
squad sq_minions_init_goblin_a
squad sq_minions_init_goblin_b
squad sq_minions_init_goblin_c
squad sq_minions_init_goblin_d
squad sq_minions_init_goblin_e
squad sq_minions_init_goblin_f
squad sq_minions_init_goblin_g
squad sq_minions_init_goblin_h
squad sq_minions_init_goblin_i
squad sq_minions_init_hobgoblin_a
squad sq_minions_init_hobgoblin_b
squad sq_minions_init_hobgoblin_c
squad sq_cloud_minions
squad sq_center_hydra
squad sq_foyer_goblin_a
squad sq_foyer_goblin_b
squad sq_foyer_hobgoblin
squad sq_glyph_a_hobgoblin
squad sq_glyph_a_goblin_a
squad sq_glyph_a_goblin_b
squad sq_glyph_b_harpy_a
squad sq_glyph_b_harpy_b
squad sq_glyph_b_harpy_c
squad sq_glyph_b_harpy_d
squad sq_glyph_a_anchor
squad sq_glyph_b_anchor
squad sq_nexus_a
squad sq_nexus_b
squad sq_minions_a_harpy_a
squad sq_minions_a_harpy_b
squad sq_minions_a_harpy_c
squad sq_minions_a_harpy_d
squad sq_minions_a_harpy_e
squad sq_minions_a_harpy_f
squad sq_minions_b_hobgoblin_a
squad sq_minions_b_hobgoblin_b
squad sq_minions_b_goblin_a
squad sq_minions_b_goblin_b
squad sq_minions_c_minotaur_a
squad sq_minions_c_minotaur_b
squad sq_minions_c_goblin_b
squad sq_minions_c_goblin_a
act_mars_m07_lowergarden_interact sp_placement_kiosk
act_mars_m07_lowergarden_interact_pair sp_placement_glyphs
act_mars_m07_lowergarden_heart sp_specops_heart
act_mars_m07_lowergarden_door sp_specops_door
act_mars_m07_lowergarden_squadwait cw_0
act_mars_m07_lowergarden_squadwait cw_1
act_mars_m07_lowergarden_squadwait cw_2
act_mars_m07_lowergarden_squadwait cw_3
act_mars_m07_lowergarden_squadwait cw_4
act_mars_m07_lowergarden_squadwait cw_5
act_mars_m07_lowergarden_squadwait cw_6
act_mars_m07_lowergarden_squadwait cw_7
act_mars_m07_lowergarden_squadwait cw_8
act_mars_m07_lowergarden_squadwait cw_9
act_mars_m07_lowergarden_squadwait cw_10
act_mars_m07_lowergarden_squadwait cw_11
act_mars_m07_lowergarden_squadwait cw_12
act_mars_m07_lowergarden_squadwait cw_13
act_mars_m07_lowergarden_squadwait cw_14
act_mars_m07_lowergarden_squadwait cw_15
act_mars_m07_lowergarden_squadwait cw_16
act_mars_m07_lowergarden_squadwait cw_17
act_mars_m07_lowergarden_squadwait cw_18
act_mars_m07_lowergarden_squadwait cw_19
act_mars_m07_lowergarden_squadwait cw_20
act_mars_m07_lowergarden_squadwait cw_21
act_mars_m07_lowergarden_squadwait cw_22
act_mars_m07_lowergarden_squadwait cw_23
act_mars_m07_lowergarden_squadwait cw_24
sequence seq_vex_announce  # recorded sequences
encounter_handle bundle_e44359c7  # recorded sequences

# The wait on a squad (ours, see act_mars_m07_lowergarden_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
bool seq_at_be1533c7 = false  # recorded sequences
bool seq_at_282764f8 = false  # recorded sequences
bool seq_at_c6974194 = false  # recorded sequences
bool seq_at_6082f337 = false  # recorded sequences
bool seq_at_8713c2ba = false  # recorded sequences
def carry_mark(sq):
    if sq == sq_center_hydra:
        cw_0.mark()
    if sq == sq_glyph_a_hobgoblin:
        cw_1.mark()
    if sq == sq_glyph_a_goblin_a:
        cw_2.mark()
    if sq == sq_glyph_a_goblin_b:
        cw_3.mark()
    if sq == sq_glyph_b_harpy_a:
        cw_4.mark()
    if sq == sq_glyph_b_harpy_b:
        cw_5.mark()
    if sq == sq_glyph_b_harpy_c:
        cw_6.mark()
    if sq == sq_glyph_b_harpy_d:
        cw_7.mark()
    if sq == sq_glyph_a_anchor:
        cw_8.mark()
    if sq == sq_glyph_b_anchor:
        cw_9.mark()
    if sq == sq_nexus_a:
        cw_10.mark()
    if sq == sq_nexus_b:
        cw_11.mark()
    if sq == sq_minions_init_goblin_a:
        cw_12.mark()
    if sq == sq_minions_init_goblin_b:
        cw_13.mark()
    if sq == sq_minions_init_goblin_c:
        cw_14.mark()
    if sq == sq_minions_init_goblin_d:
        cw_15.mark()
    if sq == sq_minions_init_goblin_e:
        cw_16.mark()
    if sq == sq_minions_init_goblin_f:
        cw_17.mark()
    if sq == sq_minions_init_goblin_g:
        cw_18.mark()
    if sq == sq_minions_init_goblin_h:
        cw_19.mark()
    if sq == sq_minions_init_goblin_i:
        cw_20.mark()
    if sq == sq_minions_init_hobgoblin_a:
        cw_21.mark()
    if sq == sq_minions_init_hobgoblin_b:
        cw_22.mark()
    if sq == sq_minions_init_hobgoblin_c:
        cw_23.mark()
    if sq == sq_cloud_minions:
        cw_24.mark()
    pass

def squad_gone(sq):
    if sq == sq_center_hydra:
        return cw_0.gone(sq_center_hydra, "sq_center_hydra", false, "")
    if sq == sq_glyph_a_hobgoblin:
        return cw_1.gone(sq_glyph_a_hobgoblin, "sq_glyph_a_hobgoblin", false, "")
    if sq == sq_glyph_a_goblin_a:
        return cw_2.gone(sq_glyph_a_goblin_a, "sq_glyph_a_goblin_a", false, "")
    if sq == sq_glyph_a_goblin_b:
        return cw_3.gone(sq_glyph_a_goblin_b, "sq_glyph_a_goblin_b", false, "")
    if sq == sq_glyph_b_harpy_a:
        return cw_4.gone(sq_glyph_b_harpy_a, "sq_glyph_b_harpy_a", false, "")
    if sq == sq_glyph_b_harpy_b:
        return cw_5.gone(sq_glyph_b_harpy_b, "sq_glyph_b_harpy_b", false, "")
    if sq == sq_glyph_b_harpy_c:
        return cw_6.gone(sq_glyph_b_harpy_c, "sq_glyph_b_harpy_c", false, "")
    if sq == sq_glyph_b_harpy_d:
        return cw_7.gone(sq_glyph_b_harpy_d, "sq_glyph_b_harpy_d", false, "")
    if sq == sq_glyph_a_anchor:
        return cw_8.gone(sq_glyph_a_anchor, "sq_glyph_a_anchor", false, "")
    if sq == sq_glyph_b_anchor:
        return cw_9.gone(sq_glyph_b_anchor, "sq_glyph_b_anchor", false, "")
    if sq == sq_nexus_a:
        return cw_10.gone(sq_nexus_a, "sq_nexus_a", false, "")
    if sq == sq_nexus_b:
        return cw_11.gone(sq_nexus_b, "sq_nexus_b", false, "")
    if sq == sq_minions_init_goblin_a:
        return cw_12.gone(sq_minions_init_goblin_a, "sq_minions_init_goblin_a", true, "in the last fight of this world, before its end")
    if sq == sq_minions_init_goblin_b:
        return cw_13.gone(sq_minions_init_goblin_b, "sq_minions_init_goblin_b", true, "in the last fight of this world, before its end")
    if sq == sq_minions_init_goblin_c:
        return cw_14.gone(sq_minions_init_goblin_c, "sq_minions_init_goblin_c", true, "in the last fight of this world, before its end")
    if sq == sq_minions_init_goblin_d:
        return cw_15.gone(sq_minions_init_goblin_d, "sq_minions_init_goblin_d", true, "in the last fight of this world, before its end")
    if sq == sq_minions_init_goblin_e:
        return cw_16.gone(sq_minions_init_goblin_e, "sq_minions_init_goblin_e", true, "in the last fight of this world, before its end")
    if sq == sq_minions_init_goblin_f:
        return cw_17.gone(sq_minions_init_goblin_f, "sq_minions_init_goblin_f", true, "in the last fight of this world, before its end")
    if sq == sq_minions_init_goblin_g:
        return cw_18.gone(sq_minions_init_goblin_g, "sq_minions_init_goblin_g", true, "in the last fight of this world, before its end")
    if sq == sq_minions_init_goblin_h:
        return cw_19.gone(sq_minions_init_goblin_h, "sq_minions_init_goblin_h", true, "in the last fight of this world, before its end")
    if sq == sq_minions_init_goblin_i:
        return cw_20.gone(sq_minions_init_goblin_i, "sq_minions_init_goblin_i", true, "in the last fight of this world, before its end")
    if sq == sq_minions_init_hobgoblin_a:
        return cw_21.gone(sq_minions_init_hobgoblin_a, "sq_minions_init_hobgoblin_a", true, "in the last fight of this world, before its end")
    if sq == sq_minions_init_hobgoblin_b:
        return cw_22.gone(sq_minions_init_hobgoblin_b, "sq_minions_init_hobgoblin_b", true, "in the last fight of this world, before its end")
    if sq == sq_minions_init_hobgoblin_c:
        return cw_23.gone(sq_minions_init_hobgoblin_c, "sq_minions_init_hobgoblin_c", true, "in the last fight of this world, before its end")
    if sq == sq_cloud_minions:
        return cw_24.skip("sq_cloud_minions")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_center_hydra, "sq_center_hydra", false, "") or held
        held = cw_1.observe(sq_glyph_a_hobgoblin, "sq_glyph_a_hobgoblin", false, "") or held
        held = cw_2.observe(sq_glyph_a_goblin_a, "sq_glyph_a_goblin_a", false, "") or held
        held = cw_3.observe(sq_glyph_a_goblin_b, "sq_glyph_a_goblin_b", false, "") or held
        held = cw_4.observe(sq_glyph_b_harpy_a, "sq_glyph_b_harpy_a", false, "") or held
        held = cw_5.observe(sq_glyph_b_harpy_b, "sq_glyph_b_harpy_b", false, "") or held
        held = cw_6.observe(sq_glyph_b_harpy_c, "sq_glyph_b_harpy_c", false, "") or held
        held = cw_7.observe(sq_glyph_b_harpy_d, "sq_glyph_b_harpy_d", false, "") or held
        held = cw_8.observe(sq_glyph_a_anchor, "sq_glyph_a_anchor", false, "") or held
        held = cw_9.observe(sq_glyph_b_anchor, "sq_glyph_b_anchor", false, "") or held
        held = cw_10.observe(sq_nexus_a, "sq_nexus_a", false, "") or held
        held = cw_11.observe(sq_nexus_b, "sq_nexus_b", false, "") or held
        held = cw_12.observe(sq_minions_init_goblin_a, "sq_minions_init_goblin_a", true, "in the last fight of this world, before its end") or held
        held = cw_13.observe(sq_minions_init_goblin_b, "sq_minions_init_goblin_b", true, "in the last fight of this world, before its end") or held
        held = cw_14.observe(sq_minions_init_goblin_c, "sq_minions_init_goblin_c", true, "in the last fight of this world, before its end") or held
        held = cw_15.observe(sq_minions_init_goblin_d, "sq_minions_init_goblin_d", true, "in the last fight of this world, before its end") or held
        held = cw_16.observe(sq_minions_init_goblin_e, "sq_minions_init_goblin_e", true, "in the last fight of this world, before its end") or held
        held = cw_17.observe(sq_minions_init_goblin_f, "sq_minions_init_goblin_f", true, "in the last fight of this world, before its end") or held
        held = cw_18.observe(sq_minions_init_goblin_g, "sq_minions_init_goblin_g", true, "in the last fight of this world, before its end") or held
        held = cw_19.observe(sq_minions_init_goblin_h, "sq_minions_init_goblin_h", true, "in the last fight of this world, before its end") or held
        held = cw_20.observe(sq_minions_init_goblin_i, "sq_minions_init_goblin_i", true, "in the last fight of this world, before its end") or held
        held = cw_21.observe(sq_minions_init_hobgoblin_a, "sq_minions_init_hobgoblin_a", true, "in the last fight of this world, before its end") or held
        held = cw_22.observe(sq_minions_init_hobgoblin_b, "sq_minions_init_hobgoblin_b", true, "in the last fight of this world, before its end") or held
        held = cw_23.observe(sq_minions_init_hobgoblin_c, "sq_minions_init_hobgoblin_c", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m07_lowergarden: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending():
            if idle_after([sq_center_hydra, sq_glyph_a_hobgoblin, sq_glyph_a_goblin_a, sq_glyph_a_goblin_b, sq_glyph_b_harpy_a, sq_glyph_b_harpy_b, sq_glyph_b_harpy_c, sq_glyph_b_harpy_d, sq_glyph_a_anchor, sq_glyph_b_anchor, sq_nexus_a, sq_nexus_b, sq_minions_init_goblin_a, sq_minions_init_goblin_b, sq_minions_init_goblin_c, sq_minions_init_goblin_d, sq_minions_init_goblin_e, sq_minions_init_goblin_f, sq_minions_init_goblin_g, sq_minions_init_goblin_h, sq_minions_init_goblin_i, sq_minions_init_hobgoblin_a, sq_minions_init_hobgoblin_b, sq_minions_init_hobgoblin_c], []) > 0:
                cw_0.give_up("sq_center_hydra", sq_center_hydra, true)
                cw_1.give_up("sq_glyph_a_hobgoblin", sq_glyph_a_hobgoblin, false)
                cw_2.give_up("sq_glyph_a_goblin_a", sq_glyph_a_goblin_a, false)
                cw_3.give_up("sq_glyph_a_goblin_b", sq_glyph_a_goblin_b, false)
                cw_4.give_up("sq_glyph_b_harpy_a", sq_glyph_b_harpy_a, false)
                cw_5.give_up("sq_glyph_b_harpy_b", sq_glyph_b_harpy_b, false)
                cw_6.give_up("sq_glyph_b_harpy_c", sq_glyph_b_harpy_c, false)
                cw_7.give_up("sq_glyph_b_harpy_d", sq_glyph_b_harpy_d, false)
                cw_8.give_up("sq_glyph_a_anchor", sq_glyph_a_anchor, false)
                cw_9.give_up("sq_glyph_b_anchor", sq_glyph_b_anchor, false)
                cw_10.give_up("sq_nexus_a", sq_nexus_a, true)
                cw_11.give_up("sq_nexus_b", sq_nexus_b, true)
                cw_12.give_up("sq_minions_init_goblin_a", sq_minions_init_goblin_a, false)
                cw_13.give_up("sq_minions_init_goblin_b", sq_minions_init_goblin_b, false)
                cw_14.give_up("sq_minions_init_goblin_c", sq_minions_init_goblin_c, false)
                cw_15.give_up("sq_minions_init_goblin_d", sq_minions_init_goblin_d, false)
                cw_16.give_up("sq_minions_init_goblin_e", sq_minions_init_goblin_e, false)
                cw_17.give_up("sq_minions_init_goblin_f", sq_minions_init_goblin_f, false)
                cw_18.give_up("sq_minions_init_goblin_g", sq_minions_init_goblin_g, false)
                cw_19.give_up("sq_minions_init_goblin_h", sq_minions_init_goblin_h, false)
                cw_20.give_up("sq_minions_init_goblin_i", sq_minions_init_goblin_i, false)
                cw_21.give_up("sq_minions_init_hobgoblin_a", sq_minions_init_hobgoblin_a, false)
                cw_22.give_up("sq_minions_init_hobgoblin_b", sq_minions_init_hobgoblin_b, false)
                cw_23.give_up("sq_minions_init_hobgoblin_c", sq_minions_init_hobgoblin_c, false)
            elif (cw_0.met(sq_center_hydra) or cw_1.met(sq_glyph_a_hobgoblin) or cw_2.met(sq_glyph_a_goblin_a) or cw_3.met(sq_glyph_a_goblin_b) or cw_4.met(sq_glyph_b_harpy_a) or cw_5.met(sq_glyph_b_harpy_b) or cw_6.met(sq_glyph_b_harpy_c) or cw_7.met(sq_glyph_b_harpy_d) or cw_8.met(sq_glyph_a_anchor) or cw_9.met(sq_glyph_b_anchor) or cw_10.met(sq_nexus_a) or cw_11.met(sq_nexus_b) or cw_12.met(sq_minions_init_goblin_a) or cw_13.met(sq_minions_init_goblin_b) or cw_14.met(sq_minions_init_goblin_c) or cw_15.met(sq_minions_init_goblin_d) or cw_16.met(sq_minions_init_goblin_e) or cw_17.met(sq_minions_init_goblin_f) or cw_18.met(sq_minions_init_goblin_g) or cw_19.met(sq_minions_init_goblin_h) or cw_20.met(sq_minions_init_goblin_i) or cw_21.met(sq_minions_init_hobgoblin_a) or cw_22.met(sq_minions_init_hobgoblin_b) or cw_23.met(sq_minions_init_hobgoblin_c)) and fight_quiet([sq_center_hydra, sq_glyph_a_hobgoblin, sq_glyph_a_goblin_a, sq_glyph_a_goblin_b, sq_glyph_b_harpy_a, sq_glyph_b_harpy_b, sq_glyph_b_harpy_c, sq_glyph_b_harpy_d, sq_glyph_a_anchor, sq_glyph_b_anchor, sq_nexus_a, sq_nexus_b, sq_minions_init_goblin_a, sq_minions_init_goblin_b, sq_minions_init_goblin_c, sq_minions_init_goblin_d, sq_minions_init_goblin_e, sq_minions_init_goblin_f, sq_minions_init_goblin_g, sq_minions_init_goblin_h, sq_minions_init_goblin_i, sq_minions_init_hobgoblin_a, sq_minions_init_hobgoblin_b, sq_minions_init_hobgoblin_c]):
                cw_0.leave_out("sq_center_hydra", sq_center_hydra)
                cw_1.leave_out("sq_glyph_a_hobgoblin", sq_glyph_a_hobgoblin)
                cw_2.leave_out("sq_glyph_a_goblin_a", sq_glyph_a_goblin_a)
                cw_3.leave_out("sq_glyph_a_goblin_b", sq_glyph_a_goblin_b)
                cw_4.leave_out("sq_glyph_b_harpy_a", sq_glyph_b_harpy_a)
                cw_5.leave_out("sq_glyph_b_harpy_b", sq_glyph_b_harpy_b)
                cw_6.leave_out("sq_glyph_b_harpy_c", sq_glyph_b_harpy_c)
                cw_7.leave_out("sq_glyph_b_harpy_d", sq_glyph_b_harpy_d)
                cw_8.leave_out("sq_glyph_a_anchor", sq_glyph_a_anchor)
                cw_9.leave_out("sq_glyph_b_anchor", sq_glyph_b_anchor)
                cw_10.leave_out("sq_nexus_a", sq_nexus_a)
                cw_11.leave_out("sq_nexus_b", sq_nexus_b)
                cw_12.leave_out("sq_minions_init_goblin_a", sq_minions_init_goblin_a)
                cw_13.leave_out("sq_minions_init_goblin_b", sq_minions_init_goblin_b)
                cw_14.leave_out("sq_minions_init_goblin_c", sq_minions_init_goblin_c)
                cw_15.leave_out("sq_minions_init_goblin_d", sq_minions_init_goblin_d)
                cw_16.leave_out("sq_minions_init_goblin_e", sq_minions_init_goblin_e)
                cw_17.leave_out("sq_minions_init_goblin_f", sq_minions_init_goblin_f)
                cw_18.leave_out("sq_minions_init_goblin_g", sq_minions_init_goblin_g)
                cw_19.leave_out("sq_minions_init_goblin_h", sq_minions_init_goblin_h)
                cw_20.leave_out("sq_minions_init_goblin_i", sq_minions_init_goblin_i)
                cw_21.leave_out("sq_minions_init_hobgoblin_a", sq_minions_init_hobgoblin_a)
                cw_22.leave_out("sq_minions_init_hobgoblin_b", sq_minions_init_hobgoblin_b)
                cw_23.leave_out("sq_minions_init_hobgoblin_c", sq_minions_init_hobgoblin_c)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_center_hydra:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_nexus_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_nexus_b:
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
    if sq == sq_center_hydra:
        return cw_0.still_for()
    if sq == sq_glyph_a_hobgoblin:
        return cw_1.still_for()
    if sq == sq_glyph_a_goblin_a:
        return cw_2.still_for()
    if sq == sq_glyph_a_goblin_b:
        return cw_3.still_for()
    if sq == sq_glyph_b_harpy_a:
        return cw_4.still_for()
    if sq == sq_glyph_b_harpy_b:
        return cw_5.still_for()
    if sq == sq_glyph_b_harpy_c:
        return cw_6.still_for()
    if sq == sq_glyph_b_harpy_d:
        return cw_7.still_for()
    if sq == sq_glyph_a_anchor:
        return cw_8.still_for()
    if sq == sq_glyph_b_anchor:
        return cw_9.still_for()
    if sq == sq_nexus_a:
        return cw_10.still_for()
    if sq == sq_nexus_b:
        return cw_11.still_for()
    if sq == sq_minions_init_goblin_a:
        return cw_12.still_for()
    if sq == sq_minions_init_goblin_b:
        return cw_13.still_for()
    if sq == sq_minions_init_goblin_c:
        return cw_14.still_for()
    if sq == sq_minions_init_goblin_d:
        return cw_15.still_for()
    if sq == sq_minions_init_goblin_e:
        return cw_16.still_for()
    if sq == sq_minions_init_goblin_f:
        return cw_17.still_for()
    if sq == sq_minions_init_goblin_g:
        return cw_18.still_for()
    if sq == sq_minions_init_goblin_h:
        return cw_19.still_for()
    if sq == sq_minions_init_goblin_i:
        return cw_20.still_for()
    if sq == sq_minions_init_hobgoblin_a:
        return cw_21.still_for()
    if sq == sq_minions_init_hobgoblin_b:
        return cw_22.still_for()
    if sq == sq_minions_init_hobgoblin_c:
        return cw_23.still_for()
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

# the two control devices and the door to the heart stand shut from the start (the 56578 reference notes' value, 0)
def begin_lower():
    o_device_control_east.create()
    o_device_control_east.set_device_position(0)
    o_device_control_west.create()
    o_device_control_west.set_device_position(0)
    sp_specops_door.place_door()
    sp_placement_glyphs.arm()
    pt_glyph_a.reset()  # both from here on, whichever glyph the party goes to first
    pt_glyph_b.reset()
    sc_west_devices.wake()
    sc_east_devices.wake()
    sc_lower.wake()

# the west glyph (the first object stands there, content) and its devices: the Ghost's cage appears 1 s after the scan starts, the control goes to 1 4 s
# later, and 2 s after that the spire's scaffolding and eye appear and the cage goes to 1 (the 56578 reference notes' order and timing). The glyph's
# own object is recorded at 0 and 1: 1 is what ends the scan, and that it comes with the control's is ours
script sc_west_devices():
    sleep_until(sp_placement_glyphs.used_first() or glyphs_late)
    sp_placement_glyphs.disarm_used()
    sleep(1)
    o_west_ghost_cage.create()
    sleep(4)
    o_device_control_west.set_device_position(1)
    seq_at_282764f8 = true  # recorded sequences
    sp_placement_glyphs._objects[0].set_device_position(1)
    sleep(2)
    sp_specops_door.raise_scaffolding()
    o_west_ghost_cage.set_device_position(1)
    sleep(1)
    o_west_ghost_cage.delete_object()

# the east glyph (the second object) and its devices, the same with the tower (the cage 1 s after the scan starts, the control 2 s later, the tower
# and the cage's position 2 s after that); once the hydra is dead and 3 s have passed the scaffolding goes to 0
script sc_east_devices():
    sleep_until(sp_placement_glyphs.used_second() or glyphs_late)
    sp_placement_glyphs.disarm_used()
    sleep(1)
    o_east_ghost_cage.create()
    sleep(2)
    o_device_control_east.set_device_position(1)
    seq_at_c6974194 = true  # recorded sequences
    sp_placement_glyphs._objects[1].set_device_position(1)
    sleep(2)
    sp_specops_door.raise_tower()
    o_east_ghost_cage.set_device_position(1)
    sleep(1)
    o_east_ghost_cage.delete_object()
    sleep_until(center_placed)
    sleep_until(squads_dead([sq_center_hydra], []))
    sleep(3)
    sp_specops_door.lower_scaffolding()

# the block is the conflux the kiosk scans (inferred: it stands at the kiosk and goes down when it is used, as the other confluxes do). It comes up
# for 1 s before it goes to 1, as the kiosk is offered (ours: a kiosk offered without it is a conflux nobody sees), and never stays up once used
script sc_block():
    o_block.create()
    sleep(1)
    o_block.set_device_position(1)
    if kiosk_seen:
        o_block.set_device_position(0)

# the kiosk: 1 s after it is used its position is 0.1, 5 s later 1 and the block goes to 0; 3 s after that the key and its lasers
# appear, 27 s after them the door to the heart goes to 1 and 4 s later the lasers are gone (the 56578 reference notes' values and timing; ours
# waits for the kiosk placement's use where the reference waits for the kiosk to be active)
script sc_kiosk_devices():
    sleep_until(sp_placement_kiosk.used())
    kiosk_seen = true
    sleep(1)
    sp_placement_kiosk._object.set_device_position(0.1)
    seq_at_6082f337 = true  # recorded sequences
    sleep(5)
    sp_placement_kiosk._object.set_device_position(1)
    o_block.set_device_position(0)
    o_block.delete_object()
    sleep(3)
    sp_specops_door.place_key()
    sleep(27)
    sp_specops_door.open_door()
    seq_at_be1533c7 = true  # recorded sequences
    sp_specops_heart.door_control()
    heart_door_done = true
    sleep(4)
    sp_specops_door.remove_lasers()

# The squads in the order one run of the live capture shows them activate; the triggers are read from the names (ours).
script sc_lower():
    pt_foyer.reset()
    pt_center.reset()
    sleep_until(pt_foyer.is_triggered())
    place_squads([sq_foyer_goblin_a, sq_foyer_goblin_b, sq_foyer_hobgoblin], [])
    sleep_until(pt_glyph_a.is_triggered())
    place_squads([sq_glyph_a_hobgoblin, sq_glyph_a_goblin_a, sq_glyph_a_goblin_b], [])
    sleep_until(pt_glyph_b.is_triggered())
    place_squads([sq_glyph_b_harpy_a, sq_glyph_b_harpy_b, sq_glyph_b_harpy_c, sq_glyph_b_harpy_d], [])
    sleep_until(squads_dead([sq_glyph_a_hobgoblin, sq_glyph_a_goblin_a, sq_glyph_a_goblin_b, sq_glyph_b_harpy_a, sq_glyph_b_harpy_b, sq_glyph_b_harpy_c, sq_glyph_b_harpy_d], []))
    glyphs_done = true
    sleep_until(pt_center.is_triggered())
    place_squads([sq_center_hydra], [])
    place_squads([sq_glyph_a_anchor, sq_glyph_b_anchor], [])
    place_squads([sq_nexus_a, sq_nexus_b], [])
    center_placed = true
    sleep_until(squads_dead([sq_center_hydra, sq_glyph_a_anchor, sq_glyph_b_anchor, sq_nexus_a, sq_nexus_b], []))
    center_done = true

def glyphs_cleared():
    return glyphs_done

def one_glyph_scanned():
    return sp_placement_glyphs.one_used()

def mark_glyphs(objective):
    sp_placement_glyphs.mark(objective)

def glyphs_scanned():
    return sp_placement_glyphs.used()

# a glyph nobody scanned loses its prompt, and its devices still move, as the way on needs them (ours)
def glyphs_over():
    glyphs_late = true
    sp_placement_glyphs.disarm()

def arm_kiosk():
    sc_block.wake()
    sp_placement_kiosk.arm()
    sc_kiosk_devices.wake()

def kiosk_used():
    return sp_placement_kiosk.used()

def kiosk_disarm():
    sp_placement_kiosk.disarm()

def heart_door_opened():
    return heart_door_done

# Also called by the phase after the cinematic: a team wipe there starts this bundle again, and nothing else would bring the waves back (ours).
def begin_minions():
    if not minions_begun:
        minions_begun = true
        sc_minions.wake()

# The waves one run of the live capture shows activate in slice 105, in its order. The first two (minions_init) come one after the other, before the first
# heart minotaur. The three others come one with each heart minotaur, in that order. That is inferred, from one recording: the harpies already drop again as
# the second minotaur lands (below), the fight's music stops 1.1 s after the last group's minotaurs fall (strike-gen/sequences.tsv), and the heart opens as
# the last wave falls.
script sc_minions():
    fight([sq_minions_init_goblin_a, sq_minions_init_goblin_b, sq_minions_init_goblin_c, sq_minions_init_goblin_d, sq_minions_init_goblin_e, sq_minions_init_goblin_f, sq_minions_init_goblin_g, sq_minions_init_goblin_h, sq_minions_init_goblin_i], [])
    fight([sq_minions_init_hobgoblin_a, sq_minions_init_hobgoblin_b, sq_minions_init_hobgoblin_c, sq_cloud_minions], [])
    minions_done = true

def minions_cleared():
    return minions_done

def door_control_done():
    sp_specops_heart.door_control_done()

def light_statue_a():
    sp_specops_heart.light_statue_a()

def light_statue_b():
    sp_specops_heart.light_statue_b()

def light_statue_c():
    sp_specops_heart.light_statue_c()

def open_heart():
    sp_specops_heart.open_heart()

def show_spectacle():
    sp_specops_heart.show_spectacle()
    seq_at_8713c2ba = true  # recorded sequences

# The statue breaks before its minotaur comes out of it. Recorded, for all three statues: the positions 0, 0.05, 0.1, 0.2 and 0.3; one recording: 0.3 as the
# minotaur falls. That the steps between come before the minotaur, and the 3 s for each, are ours.
def break_statue(statue):
    statue.set_device_position(0.05)
    sleep(3)
    statue.set_device_position(0.1)
    sleep(3)
    statue.set_device_position(0.2)
    sleep(3)

def place_mino_a():
    break_statue(sp_specops_heart.o_statue_a)
    sp_specops_heart.place_a()
    place_squads([sq_minions_a_harpy_a, sq_minions_a_harpy_b, sq_minions_a_harpy_c, sq_minions_a_harpy_d, sq_minions_a_harpy_e, sq_minions_a_harpy_f], [])
    sc_mino_a_adds.wake()

def place_mino_b():
    break_statue(sp_specops_heart.o_statue_b)
    sp_specops_heart.place_b()
    place_squads([sq_minions_b_hobgoblin_a, sq_minions_b_hobgoblin_b, sq_minions_b_goblin_a, sq_minions_b_goblin_b], [])
    sc_mino_b_adds.wake()

# before the third minotaur: they drop again 3.3 s after he lands
def begin_last_group():
    place_squads([sq_minions_c_minotaur_a, sq_minions_c_minotaur_b, sq_minions_c_goblin_b, sq_minions_c_goblin_a], [])

def place_mino_c():
    break_statue(sp_specops_heart.o_statue_c)
    sp_specops_heart.place_c()
    sc_mino_c_adds.wake()

# one recording: the adds drop again while the minotaur of the letter lives, on these clocks from its landing; they are never waited on, and which letter's adds go with which minotaur is ours
script sc_mino_a_adds():
    sleep(20.6)
    if not mino_a_dead():
        sq_minions_init_hobgoblin_a.respawn()
        sq_minions_init_hobgoblin_b.respawn()
        sq_minions_init_hobgoblin_c.respawn()
    sleep(44.8)
    if not mino_a_dead():
        sq_minions_init_hobgoblin_a.respawn()
        sq_minions_init_hobgoblin_b.respawn()
        sq_minions_init_hobgoblin_c.respawn()

script sc_mino_b_adds():
    if not mino_b_dead():
        sq_minions_a_harpy_a.respawn()
        sq_minions_a_harpy_b.respawn()
        sq_minions_a_harpy_c.respawn()
        sq_minions_a_harpy_d.respawn()
        sq_minions_a_harpy_e.respawn()
        sq_minions_a_harpy_f.respawn()
    sleep(31.0)
    if not mino_b_dead():
        sq_minions_a_harpy_a.respawn()
        sq_minions_a_harpy_b.respawn()
        sq_minions_a_harpy_c.respawn()
        sq_minions_a_harpy_d.respawn()
        sq_minions_a_harpy_e.respawn()
        sq_minions_a_harpy_f.respawn()
    sleep(25.9)
    if not mino_b_dead():
        sq_minions_a_harpy_a.respawn()
        sq_minions_a_harpy_b.respawn()
        sq_minions_a_harpy_c.respawn()
        sq_minions_a_harpy_d.respawn()
        sq_minions_a_harpy_e.respawn()
        sq_minions_a_harpy_f.respawn()

script sc_mino_c_adds():
    sleep(3.3)
    if not mino_c_dead():
        sq_minions_c_minotaur_a.respawn()
        sq_minions_c_minotaur_b.respawn()
        sq_minions_c_goblin_b.respawn()
        sq_minions_c_goblin_a.respawn()
    sleep(46.8)
    if not mino_c_dead():
        sq_minions_c_minotaur_a.respawn()
        sq_minions_c_minotaur_b.respawn()
        sq_minions_c_goblin_b.respawn()
        sq_minions_c_goblin_a.respawn()
    sleep(44.4)
    if not mino_c_dead():
        sq_minions_c_minotaur_a.respawn()
        sq_minions_c_minotaur_b.respawn()
        sq_minions_c_goblin_b.respawn()
        sq_minions_c_goblin_a.respawn()

def mino_a_dead():
    return sp_specops_heart.dead_a()

def mino_b_dead():
    return sp_specops_heart.dead_b()

def mino_c_dead():
    return sp_specops_heart.dead_c()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    sp_specops_heart.o_collar_illum.create()
    sp_specops_heart.o_dumpling_control.create()
    sp_specops_heart.o_dumpling_control_notrans.create()
    sp_specops_heart.o_heart.create()
    sp_specops_heart.o_spectacle.create()
    sp_specops_heart.o_statue_a.create()
    sp_specops_heart.o_statue_b.create()
    sp_specops_heart.o_statue_c.create()

@startup()
script sc_area():
    make_area()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(o_device_control_east.get_device_position() == 1)
    sleep(2.3)
    seq_vex_announce.cue_start()

@startup()
script seq_cue_2():
    sleep_until(seq_at_be1533c7)
    bundle_e44359c7.seq_dialog_lowergarden_door_open.cue_start()

@startup()
script seq_cue_3():
    sleep_until(seq_at_282764f8)
    sleep(1.3)
    bundle_e44359c7.seq_dialog_lowergarden_glyph_a_surge.cue_start()

@startup()
script seq_cue_4():
    sleep_until(seq_at_c6974194)
    sleep(1.7)
    bundle_e44359c7.seq_dialog_lowergarden_glyph_b_surge.cue_start()

@startup()
script seq_cue_5():
    sleep_until(seq_at_6082f337)
    sleep(3.6)
    bundle_e44359c7.seq_dialog_lowergarden_kiosk_complete.cue_start()

@startup()
script seq_cue_6():
    sleep_until(seq_at_8713c2ba)
    sleep(4)
    bundle_e44359c7.seq_dialog_lowergarden_outro.cue_start()

@startup()
script seq_cue_7():
    sleep_until(bundle_e44359c7.seq_dialog_lowergarden_glyph_a_surge.is_done())
    sleep(1.3)
    bundle_e44359c7.seq_dialog_lowergarden_spire.cue_start()

@startup()
script seq_cue_8():
    sleep_until(o_device_control_east.get_device_position() == 1)
    sleep(0.5)
    bundle_e44359c7.seq_music_lowergarden.cue_mask(1)
    bundle_e44359c7.seq_music_lowergarden.cue_start()
    bundle_e44359c7.seq_music_garden_ambience.cue_stop()

@startup()
script seq_cue_9():
    sleep_until(o_device_control_east.get_device_position() == 1)
    sleep(9.3)
    seq_vex_announce.cue_stop()
# end of recorded sequences

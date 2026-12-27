# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m07_lowergarden\act_mars_m07_lowergarden\enc_lowergarden_m07.es
#
# The lower garden: the bundle enc_lowergarden_m07 (slice sets 104 and 105). Written: the squads
# one run of the live capture shows activate, in that order (on the entry to 104 the foyer's
# goblins and hobgoblin and the two glyphs' squads; then the centre's hydra, the glyph anchors and
# the nexus squads; in 105 the five minion waves, and the three heart minotaurs of the heart
# prefab sp_specops_heart), the four triggers (pt_foyer, pt_glyph_a, pt_glyph_b, pt_center, each
# behind a volume; read from the names, ours) and the kiosk placement. Written besides (the 56578
# reference notes' values, order and timing; the trigger each waits on is ours where the
# reference's glyph or kiosk object is not written): the two control devices
# (o_device_control_east and _west) created at 0 and set to 1 as the glyphs are reached, the two
# ghost cages (created and set to 1, then deleted), the spire's scaffolding, eye and tower of the
# door prefab (sp_specops_door), the block (up once the hydra is dead, down when the kiosk is
# used), the kiosk's own positions (0.1, then 1), the key and its lasers and the door to the heart
# (position 1, 27 s after the lasers appear). Not written: the glyph placements' object arrays,
# the glyph objects, the monitor and kill volumes, the minion objectives, the nav points and the
# boss row of type 62.

@activity_bundle("enc_lowergarden_m07")
bool glyphs_done = false
bool center_done = false
bool minions_done = false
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
act_mars_m07_lowergarden_interact sp_placement_kiosk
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
act_mars_m07_lowergarden_squadwait cw_25
act_mars_m07_lowergarden_squadwait cw_26
act_mars_m07_lowergarden_squadwait cw_27
act_mars_m07_lowergarden_squadwait cw_28
act_mars_m07_lowergarden_squadwait cw_29
act_mars_m07_lowergarden_squadwait cw_30
act_mars_m07_lowergarden_squadwait cw_31
act_mars_m07_lowergarden_squadwait cw_32
act_mars_m07_lowergarden_squadwait cw_33
act_mars_m07_lowergarden_squadwait cw_34
act_mars_m07_lowergarden_squadwait cw_35
act_mars_m07_lowergarden_squadwait cw_36
act_mars_m07_lowergarden_squadwait cw_37
act_mars_m07_lowergarden_squadwait cw_38

# The wait on a squad (ours, see act_mars_m07_lowergarden_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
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
    if sq == sq_minions_a_harpy_a:
        cw_25.mark()
    if sq == sq_minions_a_harpy_b:
        cw_26.mark()
    if sq == sq_minions_a_harpy_c:
        cw_27.mark()
    if sq == sq_minions_a_harpy_d:
        cw_28.mark()
    if sq == sq_minions_a_harpy_e:
        cw_29.mark()
    if sq == sq_minions_a_harpy_f:
        cw_30.mark()
    if sq == sq_minions_b_hobgoblin_a:
        cw_31.mark()
    if sq == sq_minions_b_hobgoblin_b:
        cw_32.mark()
    if sq == sq_minions_b_goblin_a:
        cw_33.mark()
    if sq == sq_minions_b_goblin_b:
        cw_34.mark()
    if sq == sq_minions_c_minotaur_a:
        cw_35.mark()
    if sq == sq_minions_c_minotaur_b:
        cw_36.mark()
    if sq == sq_minions_c_goblin_b:
        cw_37.mark()
    if sq == sq_minions_c_goblin_a:
        cw_38.mark()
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
    if sq == sq_minions_a_harpy_a:
        return cw_25.gone(sq_minions_a_harpy_a, "sq_minions_a_harpy_a", true, "in the last fight of this world, before its end")
    if sq == sq_minions_a_harpy_b:
        return cw_26.gone(sq_minions_a_harpy_b, "sq_minions_a_harpy_b", true, "in the last fight of this world, before its end")
    if sq == sq_minions_a_harpy_c:
        return cw_27.gone(sq_minions_a_harpy_c, "sq_minions_a_harpy_c", true, "in the last fight of this world, before its end")
    if sq == sq_minions_a_harpy_d:
        return cw_28.gone(sq_minions_a_harpy_d, "sq_minions_a_harpy_d", true, "in the last fight of this world, before its end")
    if sq == sq_minions_a_harpy_e:
        return cw_29.gone(sq_minions_a_harpy_e, "sq_minions_a_harpy_e", true, "in the last fight of this world, before its end")
    if sq == sq_minions_a_harpy_f:
        return cw_30.gone(sq_minions_a_harpy_f, "sq_minions_a_harpy_f", true, "in the last fight of this world, before its end")
    if sq == sq_minions_b_hobgoblin_a:
        return cw_31.gone(sq_minions_b_hobgoblin_a, "sq_minions_b_hobgoblin_a", true, "in the last fight of this world, before its end")
    if sq == sq_minions_b_hobgoblin_b:
        return cw_32.gone(sq_minions_b_hobgoblin_b, "sq_minions_b_hobgoblin_b", true, "in the last fight of this world, before its end")
    if sq == sq_minions_b_goblin_a:
        return cw_33.gone(sq_minions_b_goblin_a, "sq_minions_b_goblin_a", true, "in the last fight of this world, before its end")
    if sq == sq_minions_b_goblin_b:
        return cw_34.gone(sq_minions_b_goblin_b, "sq_minions_b_goblin_b", true, "in the last fight of this world, before its end")
    if sq == sq_minions_c_minotaur_a:
        return cw_35.gone(sq_minions_c_minotaur_a, "sq_minions_c_minotaur_a", true, "in the last fight of this world, before its end")
    if sq == sq_minions_c_minotaur_b:
        return cw_36.gone(sq_minions_c_minotaur_b, "sq_minions_c_minotaur_b", true, "in the last fight of this world, before its end")
    if sq == sq_minions_c_goblin_b:
        return cw_37.gone(sq_minions_c_goblin_b, "sq_minions_c_goblin_b", true, "in the last fight of this world, before its end")
    if sq == sq_minions_c_goblin_a:
        return cw_38.gone(sq_minions_c_goblin_a, "sq_minions_c_goblin_a", true, "in the last fight of this world, before its end")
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
        held = cw_25.observe(sq_minions_a_harpy_a, "sq_minions_a_harpy_a", true, "in the last fight of this world, before its end") or held
        held = cw_26.observe(sq_minions_a_harpy_b, "sq_minions_a_harpy_b", true, "in the last fight of this world, before its end") or held
        held = cw_27.observe(sq_minions_a_harpy_c, "sq_minions_a_harpy_c", true, "in the last fight of this world, before its end") or held
        held = cw_28.observe(sq_minions_a_harpy_d, "sq_minions_a_harpy_d", true, "in the last fight of this world, before its end") or held
        held = cw_29.observe(sq_minions_a_harpy_e, "sq_minions_a_harpy_e", true, "in the last fight of this world, before its end") or held
        held = cw_30.observe(sq_minions_a_harpy_f, "sq_minions_a_harpy_f", true, "in the last fight of this world, before its end") or held
        held = cw_31.observe(sq_minions_b_hobgoblin_a, "sq_minions_b_hobgoblin_a", true, "in the last fight of this world, before its end") or held
        held = cw_32.observe(sq_minions_b_hobgoblin_b, "sq_minions_b_hobgoblin_b", true, "in the last fight of this world, before its end") or held
        held = cw_33.observe(sq_minions_b_goblin_a, "sq_minions_b_goblin_a", true, "in the last fight of this world, before its end") or held
        held = cw_34.observe(sq_minions_b_goblin_b, "sq_minions_b_goblin_b", true, "in the last fight of this world, before its end") or held
        held = cw_35.observe(sq_minions_c_minotaur_a, "sq_minions_c_minotaur_a", true, "in the last fight of this world, before its end") or held
        held = cw_36.observe(sq_minions_c_minotaur_b, "sq_minions_c_minotaur_b", true, "in the last fight of this world, before its end") or held
        held = cw_37.observe(sq_minions_c_goblin_b, "sq_minions_c_goblin_b", true, "in the last fight of this world, before its end") or held
        held = cw_38.observe(sq_minions_c_goblin_a, "sq_minions_c_goblin_a", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m07_lowergarden: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_35.pending() or cw_36.pending() or cw_37.pending() or cw_38.pending():
            if idle_after([sq_center_hydra, sq_glyph_a_hobgoblin, sq_glyph_a_goblin_a, sq_glyph_a_goblin_b, sq_glyph_b_harpy_a, sq_glyph_b_harpy_b, sq_glyph_b_harpy_c, sq_glyph_b_harpy_d, sq_glyph_a_anchor, sq_glyph_b_anchor, sq_nexus_a, sq_nexus_b, sq_minions_init_goblin_a, sq_minions_init_goblin_b, sq_minions_init_goblin_c, sq_minions_init_goblin_d, sq_minions_init_goblin_e, sq_minions_init_goblin_f, sq_minions_init_goblin_g, sq_minions_init_goblin_h, sq_minions_init_goblin_i, sq_minions_init_hobgoblin_a, sq_minions_init_hobgoblin_b, sq_minions_init_hobgoblin_c, sq_minions_a_harpy_a, sq_minions_a_harpy_b, sq_minions_a_harpy_c, sq_minions_a_harpy_d, sq_minions_a_harpy_e, sq_minions_a_harpy_f, sq_minions_b_hobgoblin_a, sq_minions_b_hobgoblin_b, sq_minions_b_goblin_a, sq_minions_b_goblin_b, sq_minions_c_minotaur_a, sq_minions_c_minotaur_b, sq_minions_c_goblin_b, sq_minions_c_goblin_a], []) > 0:
                cw_0.give_up("sq_center_hydra", sq_center_hydra, true)
                cw_1.give_up("sq_glyph_a_hobgoblin", sq_glyph_a_hobgoblin, true)
                cw_2.give_up("sq_glyph_a_goblin_a", sq_glyph_a_goblin_a, true)
                cw_3.give_up("sq_glyph_a_goblin_b", sq_glyph_a_goblin_b, true)
                cw_4.give_up("sq_glyph_b_harpy_a", sq_glyph_b_harpy_a, true)
                cw_5.give_up("sq_glyph_b_harpy_b", sq_glyph_b_harpy_b, true)
                cw_6.give_up("sq_glyph_b_harpy_c", sq_glyph_b_harpy_c, true)
                cw_7.give_up("sq_glyph_b_harpy_d", sq_glyph_b_harpy_d, true)
                cw_8.give_up("sq_glyph_a_anchor", sq_glyph_a_anchor, false)
                cw_9.give_up("sq_glyph_b_anchor", sq_glyph_b_anchor, false)
                cw_10.give_up("sq_nexus_a", sq_nexus_a, true)
                cw_11.give_up("sq_nexus_b", sq_nexus_b, true)
                cw_12.give_up("sq_minions_init_goblin_a", sq_minions_init_goblin_a, true)
                cw_13.give_up("sq_minions_init_goblin_b", sq_minions_init_goblin_b, true)
                cw_14.give_up("sq_minions_init_goblin_c", sq_minions_init_goblin_c, true)
                cw_15.give_up("sq_minions_init_goblin_d", sq_minions_init_goblin_d, true)
                cw_16.give_up("sq_minions_init_goblin_e", sq_minions_init_goblin_e, true)
                cw_17.give_up("sq_minions_init_goblin_f", sq_minions_init_goblin_f, true)
                cw_18.give_up("sq_minions_init_goblin_g", sq_minions_init_goblin_g, true)
                cw_19.give_up("sq_minions_init_goblin_h", sq_minions_init_goblin_h, true)
                cw_20.give_up("sq_minions_init_goblin_i", sq_minions_init_goblin_i, true)
                cw_21.give_up("sq_minions_init_hobgoblin_a", sq_minions_init_hobgoblin_a, true)
                cw_22.give_up("sq_minions_init_hobgoblin_b", sq_minions_init_hobgoblin_b, true)
                cw_23.give_up("sq_minions_init_hobgoblin_c", sq_minions_init_hobgoblin_c, true)
                cw_25.give_up("sq_minions_a_harpy_a", sq_minions_a_harpy_a, true)
                cw_26.give_up("sq_minions_a_harpy_b", sq_minions_a_harpy_b, true)
                cw_27.give_up("sq_minions_a_harpy_c", sq_minions_a_harpy_c, true)
                cw_28.give_up("sq_minions_a_harpy_d", sq_minions_a_harpy_d, true)
                cw_29.give_up("sq_minions_a_harpy_e", sq_minions_a_harpy_e, true)
                cw_30.give_up("sq_minions_a_harpy_f", sq_minions_a_harpy_f, true)
                cw_31.give_up("sq_minions_b_hobgoblin_a", sq_minions_b_hobgoblin_a, true)
                cw_32.give_up("sq_minions_b_hobgoblin_b", sq_minions_b_hobgoblin_b, true)
                cw_33.give_up("sq_minions_b_goblin_a", sq_minions_b_goblin_a, true)
                cw_34.give_up("sq_minions_b_goblin_b", sq_minions_b_goblin_b, true)
                cw_35.give_up("sq_minions_c_minotaur_a", sq_minions_c_minotaur_a, true)
                cw_36.give_up("sq_minions_c_minotaur_b", sq_minions_c_minotaur_b, true)
                cw_37.give_up("sq_minions_c_goblin_b", sq_minions_c_goblin_b, true)
                cw_38.give_up("sq_minions_c_goblin_a", sq_minions_c_goblin_a, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_center_hydra:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_glyph_a_hobgoblin:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_glyph_a_goblin_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_glyph_a_goblin_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_glyph_b_harpy_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_glyph_b_harpy_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_glyph_b_harpy_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_glyph_b_harpy_d:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_nexus_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_nexus_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_init_goblin_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_init_goblin_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_init_goblin_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_init_goblin_d:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_init_goblin_e:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_init_goblin_f:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_init_goblin_g:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_init_goblin_h:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_init_goblin_i:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_init_hobgoblin_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_init_hobgoblin_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_init_hobgoblin_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_a_harpy_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_a_harpy_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_a_harpy_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_a_harpy_d:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_a_harpy_e:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_a_harpy_f:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_b_hobgoblin_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_b_hobgoblin_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_b_goblin_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_b_goblin_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_c_minotaur_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_c_minotaur_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_c_goblin_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_c_goblin_a:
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
    if sq == sq_minions_a_harpy_a:
        return cw_25.still_for()
    if sq == sq_minions_a_harpy_b:
        return cw_26.still_for()
    if sq == sq_minions_a_harpy_c:
        return cw_27.still_for()
    if sq == sq_minions_a_harpy_d:
        return cw_28.still_for()
    if sq == sq_minions_a_harpy_e:
        return cw_29.still_for()
    if sq == sq_minions_a_harpy_f:
        return cw_30.still_for()
    if sq == sq_minions_b_hobgoblin_a:
        return cw_31.still_for()
    if sq == sq_minions_b_hobgoblin_b:
        return cw_32.still_for()
    if sq == sq_minions_b_goblin_a:
        return cw_33.still_for()
    if sq == sq_minions_b_goblin_b:
        return cw_34.still_for()
    if sq == sq_minions_c_minotaur_a:
        return cw_35.still_for()
    if sq == sq_minions_c_minotaur_b:
        return cw_36.still_for()
    if sq == sq_minions_c_goblin_b:
        return cw_37.still_for()
    if sq == sq_minions_c_goblin_a:
        return cw_38.still_for()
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

# the two control devices and the door to the heart stand shut from the start (the 56578 reference notes' value, 0)
def begin_lower():
    o_device_control_east.create()
    o_device_control_east.set_device_position(0)
    o_device_control_west.create()
    o_device_control_west.set_device_position(0)
    sp_specops_door.place_door()
    sc_west_devices.wake()
    sc_east_devices.wake()
    sc_lower.wake()

# the west glyph's devices: the Ghost's cage appears 1 s after the party reaches the glyph (ours: the reference waits for the glyph placement, which
# is not written), the control goes to 1 4 s later, and 2 s after that the spire's scaffolding and eye appear and the cage goes to 1 (the 56578
# reference notes' order and timing; its glyph objects are not written)
script sc_west_devices():
    pt_glyph_a.reset()
    sleep_until(pt_glyph_a.is_triggered())
    sleep(1)
    o_west_ghost_cage.create()
    sleep(4)
    o_device_control_west.set_device_position(1)
    sleep(2)
    sp_specops_door.raise_scaffolding()
    o_west_ghost_cage.set_device_position(1)
    sleep(1)
    o_west_ghost_cage.delete_object()

# the east glyph's devices, the same with the tower (the cage 1 s after the glyph is reached, the control 2 s later, the tower and the cage's position 2 s
# after that); once the hydra is dead and 3 s have passed the scaffolding goes to 0
script sc_east_devices():
    pt_glyph_b.reset()
    sleep_until(pt_glyph_b.is_triggered())
    sleep(1)
    o_east_ghost_cage.create()
    sleep(2)
    o_device_control_east.set_device_position(1)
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
    sleep(5)
    sp_placement_kiosk._object.set_device_position(1)
    o_block.set_device_position(0)
    o_block.delete_object()
    sleep(3)
    sp_specops_door.place_key()
    sleep(27)
    sp_specops_door.open_door()
    sp_specops_heart.door_control()
    heart_door_done = true
    sleep(4)
    sp_specops_door.remove_lasers()

# The squads in the order one run of the live capture shows them activate; the triggers are read from the names (ours).
script sc_lower():
    pt_foyer.reset()
    sleep_until(pt_foyer.is_triggered())
    place_squads([sq_foyer_goblin_a, sq_foyer_goblin_b, sq_foyer_hobgoblin], [])
    sleep_until(pt_glyph_a.is_triggered())
    place_squads([sq_glyph_a_hobgoblin, sq_glyph_a_goblin_a, sq_glyph_a_goblin_b], [])
    sleep_until(pt_glyph_b.is_triggered())
    place_squads([sq_glyph_b_harpy_a, sq_glyph_b_harpy_b, sq_glyph_b_harpy_c, sq_glyph_b_harpy_d], [])
    sleep_until(squads_dead([sq_glyph_a_hobgoblin, sq_glyph_a_goblin_a, sq_glyph_a_goblin_b, sq_glyph_b_harpy_a, sq_glyph_b_harpy_b, sq_glyph_b_harpy_c, sq_glyph_b_harpy_d], []))
    glyphs_done = true
    pt_center.reset()
    sleep_until(pt_center.is_triggered())
    place_squads([sq_center_hydra], [])
    place_squads([sq_glyph_a_anchor, sq_glyph_b_anchor], [])
    place_squads([sq_nexus_a, sq_nexus_b], [])
    center_placed = true
    sleep_until(squads_dead([sq_center_hydra, sq_glyph_a_anchor, sq_glyph_b_anchor, sq_nexus_a, sq_nexus_b], []))
    center_done = true

def glyphs_cleared():
    return glyphs_done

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

def begin_minions():
    sc_minions.wake()

# The waves in the order one run of the live capture shows them activate in slice 105; each is placed once the one before is dead (ours).
script sc_minions():
    fight([sq_minions_init_goblin_a, sq_minions_init_goblin_b, sq_minions_init_goblin_c, sq_minions_init_goblin_d, sq_minions_init_goblin_e, sq_minions_init_goblin_f, sq_minions_init_goblin_g, sq_minions_init_goblin_h, sq_minions_init_goblin_i], [])
    fight([sq_minions_init_hobgoblin_a, sq_minions_init_hobgoblin_b, sq_minions_init_hobgoblin_c, sq_cloud_minions], [])
    fight([sq_minions_a_harpy_a, sq_minions_a_harpy_b, sq_minions_a_harpy_c, sq_minions_a_harpy_d, sq_minions_a_harpy_e, sq_minions_a_harpy_f], [])
    fight([sq_minions_b_hobgoblin_a, sq_minions_b_hobgoblin_b, sq_minions_b_goblin_a, sq_minions_b_goblin_b], [])
    fight([sq_minions_c_minotaur_a, sq_minions_c_minotaur_b, sq_minions_c_goblin_b, sq_minions_c_goblin_a], [])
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

def place_mino_a():
    sp_specops_heart.place_a()

def place_mino_b():
    sp_specops_heart.place_b()

def place_mino_c():
    sp_specops_heart.place_c()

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

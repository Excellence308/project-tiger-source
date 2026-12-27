# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_kingpin\strike_kingpin\strike_kingpin_wormway.es
#
# The wormway: the encounter of scan_wormway and locked_wormway, in the bundle
# strike_kingpin_wormway (group id 0xa773c623, slice set 112, region wormway). The thrall waves
# (the six thralls, the eight floor thralls and eight ceiling thralls), the exploders and the
# door ogre, the six upper anchors and the four shriekers, the Cabal drop, phalanx and gladiator
# squads with the upper, floor and psion squads, the goliath tank and the two harvesters, and
# the knight boss at the boss volume (pt_boss_intro). The objectives of the bundle are
# obj_wormway, obj_cabal and obj_taken, which are the phases' first three rounds here; which
# squad answers which objective, and putting the boss in the locked_wormway phase, are ours. Not
# written: the cheese guards (sq_harvester_cheese, sq_cabal_cheese, sq_cheese_gladiator, which
# read as protection against skipping the fight), the eight Taken polyp squads and the blight
# prefabs, the floor and ceiling thrall spawn machines, the cabal turret and doodad prefabs, the
# locks and keys, the monitors and the kill volume. The doors and the lock devices are ordered
# at the moments one run of the live capture has them: the outer door and the lock doors as the
# strike starts, the locks' devices at 0.1 and the last three lock doors open as the scan
# objective is shown, the inner door shut as the strike starts and open as the beacon and scan
# phase starts (inferred: the capture opens it during the scan, and the earliest moment shuts
# nobody out). The capture opens each lock's device to 1 as the party uses that lock; the locks
# are not written here, so all three go to 1 when our scan is done (inferred). One run of the
# live capture shuts the inner door again as the party leaves, and opens it two seconds later;
# the shutting is not written, so that nobody is shut out.

@activity_bundle("strike_kingpin_wormway")
bool floor_done = false
bool scan_done = false
bool cabal_done = false
bool goliath_done = false
bool boss_done = false
static_array<squad, 6> sq_thrall
static_array<squad, 8> sq_floor_thrall
static_array<squad, 8> sq_ceiling_thrall
static_array<squad, 2> sq_exploders
squad sq_door_ogre
static_array<squad, 6> sq_upper_anchor
squad sq_shrieker0
squad sq_shrieker1
squad sq_shrieker2
squad sq_shrieker3
squad sq_goliath
squad_member sq_goliath__tank
squad sq_harvester
squad sq_harvester_tank
squad sq_cabal_init_drop
squad sq_cabal_phalanx_drop
squad sq_cabal_phalanx
squad sq_cabal_gladiators
static_array<squad, 4> sq_cabal_upper
static_array<squad, 2> sq_cabal_floor
static_array<squad, 2> sq_cabal_psions
squad sq_boss
squad_member sq_boss__knight
device d_inner_door
device d_outer_door
static_array<device, 4> d_door_lock
trigger_volume tv_boss_intro
player_trigger pt_boss_intro bind(tv_boss_intro)
static_array<strike_kingpin_lock, 3> lock
strike_kingpin_squadwait cw_0
strike_kingpin_squadwait cw_1
strike_kingpin_squadwait cw_2
strike_kingpin_squadwait cw_3
strike_kingpin_squadwait cw_4
strike_kingpin_squadwait cw_5
strike_kingpin_squadwait cw_6
strike_kingpin_squadwait cw_7
strike_kingpin_squadwait cw_8
strike_kingpin_squadwait cw_9
strike_kingpin_squadwait cw_10
strike_kingpin_squadwait cw_11
strike_kingpin_squadwait cw_12
strike_kingpin_squadwait cw_13
strike_kingpin_squadwait cw_14
strike_kingpin_squadwait cw_15
strike_kingpin_squadwait cw_16
strike_kingpin_squadwait cw_17
strike_kingpin_squadwait cw_18
strike_kingpin_squadwait cw_19
strike_kingpin_squadwait cw_20
strike_kingpin_squadwait cw_21
strike_kingpin_squadwait cw_22
strike_kingpin_squadwait cw_23
strike_kingpin_squadwait cw_24
strike_kingpin_squadwait cw_25
strike_kingpin_squadwait cw_26
strike_kingpin_squadwait cw_27
strike_kingpin_squadwait cw_28
strike_kingpin_squadwait cw_29
strike_kingpin_squadwait cw_30
strike_kingpin_squadwait cw_31
strike_kingpin_squadwait cw_32
strike_kingpin_squadwait cw_33
strike_kingpin_squadwait cw_34
strike_kingpin_squadwait cw_35
strike_kingpin_squadwait cw_36
strike_kingpin_squadwait cw_37
strike_kingpin_squadwait cw_38
strike_kingpin_squadwait cw_39
strike_kingpin_squadwait cw_40
strike_kingpin_squadwait cw_41
strike_kingpin_squadwait cw_42
strike_kingpin_squadwait cw_43
strike_kingpin_squadwait cw_44
strike_kingpin_squadwait cw_45
strike_kingpin_squadwait cw_46
strike_kingpin_squadwait cw_47
strike_kingpin_squadwait cw_48

# The wait on a squad (ours, see strike_kingpin_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_thrall[0]:
        cw_0.mark()
    if sq == sq_thrall[1]:
        cw_1.mark()
    if sq == sq_thrall[2]:
        cw_2.mark()
    if sq == sq_thrall[3]:
        cw_3.mark()
    if sq == sq_thrall[4]:
        cw_4.mark()
    if sq == sq_thrall[5]:
        cw_5.mark()
    if sq == sq_floor_thrall[0]:
        cw_6.mark()
    if sq == sq_floor_thrall[1]:
        cw_7.mark()
    if sq == sq_floor_thrall[2]:
        cw_8.mark()
    if sq == sq_floor_thrall[3]:
        cw_9.mark()
    if sq == sq_floor_thrall[4]:
        cw_10.mark()
    if sq == sq_floor_thrall[5]:
        cw_11.mark()
    if sq == sq_floor_thrall[6]:
        cw_12.mark()
    if sq == sq_floor_thrall[7]:
        cw_13.mark()
    if sq == sq_ceiling_thrall[0]:
        cw_14.mark()
    if sq == sq_ceiling_thrall[1]:
        cw_15.mark()
    if sq == sq_ceiling_thrall[2]:
        cw_16.mark()
    if sq == sq_ceiling_thrall[3]:
        cw_17.mark()
    if sq == sq_ceiling_thrall[4]:
        cw_18.mark()
    if sq == sq_ceiling_thrall[5]:
        cw_19.mark()
    if sq == sq_ceiling_thrall[6]:
        cw_20.mark()
    if sq == sq_ceiling_thrall[7]:
        cw_21.mark()
    if sq == sq_exploders[0]:
        cw_22.mark()
    if sq == sq_exploders[1]:
        cw_23.mark()
    if sq == sq_door_ogre:
        cw_24.mark()
    if sq == sq_upper_anchor[0]:
        cw_25.mark()
    if sq == sq_upper_anchor[1]:
        cw_26.mark()
    if sq == sq_upper_anchor[2]:
        cw_27.mark()
    if sq == sq_upper_anchor[3]:
        cw_28.mark()
    if sq == sq_upper_anchor[4]:
        cw_29.mark()
    if sq == sq_upper_anchor[5]:
        cw_30.mark()
    if sq == sq_shrieker0:
        cw_31.mark()
    if sq == sq_shrieker1:
        cw_32.mark()
    if sq == sq_shrieker2:
        cw_33.mark()
    if sq == sq_shrieker3:
        cw_34.mark()
    if sq == sq_cabal_init_drop:
        cw_35.mark()
    if sq == sq_cabal_phalanx_drop:
        cw_36.mark()
    if sq == sq_cabal_phalanx:
        cw_37.mark()
    if sq == sq_cabal_gladiators:
        cw_38.mark()
    if sq == sq_cabal_upper[0]:
        cw_39.mark()
    if sq == sq_cabal_upper[1]:
        cw_40.mark()
    if sq == sq_cabal_upper[2]:
        cw_41.mark()
    if sq == sq_cabal_upper[3]:
        cw_42.mark()
    if sq == sq_cabal_floor[0]:
        cw_43.mark()
    if sq == sq_cabal_floor[1]:
        cw_44.mark()
    if sq == sq_cabal_psions[0]:
        cw_45.mark()
    if sq == sq_cabal_psions[1]:
        cw_46.mark()
    if sq == sq_harvester:
        cw_47.mark()
    if sq == sq_harvester_tank:
        cw_48.mark()
    pass

def squad_gone(sq):
    if sq == sq_thrall[0]:
        return cw_0.gone(sq_thrall[0], "sq_thrall[0]", false, "")
    if sq == sq_thrall[1]:
        return cw_1.gone(sq_thrall[1], "sq_thrall[1]", false, "")
    if sq == sq_thrall[2]:
        return cw_2.gone(sq_thrall[2], "sq_thrall[2]", false, "")
    if sq == sq_thrall[3]:
        return cw_3.gone(sq_thrall[3], "sq_thrall[3]", false, "")
    if sq == sq_thrall[4]:
        return cw_4.gone(sq_thrall[4], "sq_thrall[4]", false, "")
    if sq == sq_thrall[5]:
        return cw_5.gone(sq_thrall[5], "sq_thrall[5]", false, "")
    if sq == sq_floor_thrall[0]:
        return cw_6.gone(sq_floor_thrall[0], "sq_floor_thrall[0]", false, "")
    if sq == sq_floor_thrall[1]:
        return cw_7.gone(sq_floor_thrall[1], "sq_floor_thrall[1]", false, "")
    if sq == sq_floor_thrall[2]:
        return cw_8.gone(sq_floor_thrall[2], "sq_floor_thrall[2]", false, "")
    if sq == sq_floor_thrall[3]:
        return cw_9.gone(sq_floor_thrall[3], "sq_floor_thrall[3]", false, "")
    if sq == sq_floor_thrall[4]:
        return cw_10.gone(sq_floor_thrall[4], "sq_floor_thrall[4]", false, "")
    if sq == sq_floor_thrall[5]:
        return cw_11.gone(sq_floor_thrall[5], "sq_floor_thrall[5]", false, "")
    if sq == sq_floor_thrall[6]:
        return cw_12.gone(sq_floor_thrall[6], "sq_floor_thrall[6]", false, "")
    if sq == sq_floor_thrall[7]:
        return cw_13.gone(sq_floor_thrall[7], "sq_floor_thrall[7]", false, "")
    if sq == sq_ceiling_thrall[0]:
        return cw_14.gone(sq_ceiling_thrall[0], "sq_ceiling_thrall[0]", false, "")
    if sq == sq_ceiling_thrall[1]:
        return cw_15.gone(sq_ceiling_thrall[1], "sq_ceiling_thrall[1]", false, "")
    if sq == sq_ceiling_thrall[2]:
        return cw_16.gone(sq_ceiling_thrall[2], "sq_ceiling_thrall[2]", false, "")
    if sq == sq_ceiling_thrall[3]:
        return cw_17.gone(sq_ceiling_thrall[3], "sq_ceiling_thrall[3]", false, "")
    if sq == sq_ceiling_thrall[4]:
        return cw_18.gone(sq_ceiling_thrall[4], "sq_ceiling_thrall[4]", false, "")
    if sq == sq_ceiling_thrall[5]:
        return cw_19.gone(sq_ceiling_thrall[5], "sq_ceiling_thrall[5]", false, "")
    if sq == sq_ceiling_thrall[6]:
        return cw_20.gone(sq_ceiling_thrall[6], "sq_ceiling_thrall[6]", false, "")
    if sq == sq_ceiling_thrall[7]:
        return cw_21.gone(sq_ceiling_thrall[7], "sq_ceiling_thrall[7]", false, "")
    if sq == sq_exploders[0]:
        return cw_22.gone(sq_exploders[0], "sq_exploders[0]", false, "")
    if sq == sq_exploders[1]:
        return cw_23.gone(sq_exploders[1], "sq_exploders[1]", false, "")
    if sq == sq_door_ogre:
        return cw_24.gone(sq_door_ogre, "sq_door_ogre", false, "")
    if sq == sq_upper_anchor[0]:
        return cw_25.gone(sq_upper_anchor[0], "sq_upper_anchor[0]", false, "")
    if sq == sq_upper_anchor[1]:
        return cw_26.gone(sq_upper_anchor[1], "sq_upper_anchor[1]", false, "")
    if sq == sq_upper_anchor[2]:
        return cw_27.gone(sq_upper_anchor[2], "sq_upper_anchor[2]", false, "")
    if sq == sq_upper_anchor[3]:
        return cw_28.gone(sq_upper_anchor[3], "sq_upper_anchor[3]", false, "")
    if sq == sq_upper_anchor[4]:
        return cw_29.gone(sq_upper_anchor[4], "sq_upper_anchor[4]", false, "")
    if sq == sq_upper_anchor[5]:
        return cw_30.gone(sq_upper_anchor[5], "sq_upper_anchor[5]", false, "")
    if sq == sq_shrieker0:
        return cw_31.gone(sq_shrieker0, "sq_shrieker0", false, "")
    if sq == sq_shrieker1:
        return cw_32.gone(sq_shrieker1, "sq_shrieker1", false, "")
    if sq == sq_shrieker2:
        return cw_33.gone(sq_shrieker2, "sq_shrieker2", false, "")
    if sq == sq_shrieker3:
        return cw_34.gone(sq_shrieker3, "sq_shrieker3", false, "")
    if sq == sq_cabal_init_drop:
        return cw_35.gone(sq_cabal_init_drop, "sq_cabal_init_drop", false, "")
    if sq == sq_cabal_phalanx_drop:
        return cw_36.gone(sq_cabal_phalanx_drop, "sq_cabal_phalanx_drop", false, "")
    if sq == sq_cabal_phalanx:
        return cw_37.gone(sq_cabal_phalanx, "sq_cabal_phalanx", false, "")
    if sq == sq_cabal_gladiators:
        return cw_38.gone(sq_cabal_gladiators, "sq_cabal_gladiators", false, "")
    if sq == sq_cabal_upper[0]:
        return cw_39.gone(sq_cabal_upper[0], "sq_cabal_upper[0]", false, "")
    if sq == sq_cabal_upper[1]:
        return cw_40.gone(sq_cabal_upper[1], "sq_cabal_upper[1]", false, "")
    if sq == sq_cabal_upper[2]:
        return cw_41.gone(sq_cabal_upper[2], "sq_cabal_upper[2]", false, "")
    if sq == sq_cabal_upper[3]:
        return cw_42.gone(sq_cabal_upper[3], "sq_cabal_upper[3]", false, "")
    if sq == sq_cabal_floor[0]:
        return cw_43.gone(sq_cabal_floor[0], "sq_cabal_floor[0]", false, "")
    if sq == sq_cabal_floor[1]:
        return cw_44.gone(sq_cabal_floor[1], "sq_cabal_floor[1]", false, "")
    if sq == sq_cabal_psions[0]:
        return cw_45.gone(sq_cabal_psions[0], "sq_cabal_psions[0]", false, "")
    if sq == sq_cabal_psions[1]:
        return cw_46.gone(sq_cabal_psions[1], "sq_cabal_psions[1]", false, "")
    if sq == sq_harvester:
        return cw_47.skip("sq_harvester")
    if sq == sq_harvester_tank:
        return cw_48.skip("sq_harvester_tank")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_thrall[0], "sq_thrall[0]", false, "") or held
        held = cw_1.observe(sq_thrall[1], "sq_thrall[1]", false, "") or held
        held = cw_2.observe(sq_thrall[2], "sq_thrall[2]", false, "") or held
        held = cw_3.observe(sq_thrall[3], "sq_thrall[3]", false, "") or held
        held = cw_4.observe(sq_thrall[4], "sq_thrall[4]", false, "") or held
        held = cw_5.observe(sq_thrall[5], "sq_thrall[5]", false, "") or held
        held = cw_6.observe(sq_floor_thrall[0], "sq_floor_thrall[0]", false, "") or held
        held = cw_7.observe(sq_floor_thrall[1], "sq_floor_thrall[1]", false, "") or held
        held = cw_8.observe(sq_floor_thrall[2], "sq_floor_thrall[2]", false, "") or held
        held = cw_9.observe(sq_floor_thrall[3], "sq_floor_thrall[3]", false, "") or held
        held = cw_10.observe(sq_floor_thrall[4], "sq_floor_thrall[4]", false, "") or held
        held = cw_11.observe(sq_floor_thrall[5], "sq_floor_thrall[5]", false, "") or held
        held = cw_12.observe(sq_floor_thrall[6], "sq_floor_thrall[6]", false, "") or held
        held = cw_13.observe(sq_floor_thrall[7], "sq_floor_thrall[7]", false, "") or held
        held = cw_14.observe(sq_ceiling_thrall[0], "sq_ceiling_thrall[0]", false, "") or held
        held = cw_15.observe(sq_ceiling_thrall[1], "sq_ceiling_thrall[1]", false, "") or held
        held = cw_16.observe(sq_ceiling_thrall[2], "sq_ceiling_thrall[2]", false, "") or held
        held = cw_17.observe(sq_ceiling_thrall[3], "sq_ceiling_thrall[3]", false, "") or held
        held = cw_18.observe(sq_ceiling_thrall[4], "sq_ceiling_thrall[4]", false, "") or held
        held = cw_19.observe(sq_ceiling_thrall[5], "sq_ceiling_thrall[5]", false, "") or held
        held = cw_20.observe(sq_ceiling_thrall[6], "sq_ceiling_thrall[6]", false, "") or held
        held = cw_21.observe(sq_ceiling_thrall[7], "sq_ceiling_thrall[7]", false, "") or held
        held = cw_22.observe(sq_exploders[0], "sq_exploders[0]", false, "") or held
        held = cw_23.observe(sq_exploders[1], "sq_exploders[1]", false, "") or held
        held = cw_24.observe(sq_door_ogre, "sq_door_ogre", false, "") or held
        held = cw_25.observe(sq_upper_anchor[0], "sq_upper_anchor[0]", false, "") or held
        held = cw_26.observe(sq_upper_anchor[1], "sq_upper_anchor[1]", false, "") or held
        held = cw_27.observe(sq_upper_anchor[2], "sq_upper_anchor[2]", false, "") or held
        held = cw_28.observe(sq_upper_anchor[3], "sq_upper_anchor[3]", false, "") or held
        held = cw_29.observe(sq_upper_anchor[4], "sq_upper_anchor[4]", false, "") or held
        held = cw_30.observe(sq_upper_anchor[5], "sq_upper_anchor[5]", false, "") or held
        held = cw_31.observe(sq_shrieker0, "sq_shrieker0", false, "") or held
        held = cw_32.observe(sq_shrieker1, "sq_shrieker1", false, "") or held
        held = cw_33.observe(sq_shrieker2, "sq_shrieker2", false, "") or held
        held = cw_34.observe(sq_shrieker3, "sq_shrieker3", false, "") or held
        held = cw_35.observe(sq_cabal_init_drop, "sq_cabal_init_drop", false, "") or held
        held = cw_36.observe(sq_cabal_phalanx_drop, "sq_cabal_phalanx_drop", false, "") or held
        held = cw_37.observe(sq_cabal_phalanx, "sq_cabal_phalanx", false, "") or held
        held = cw_38.observe(sq_cabal_gladiators, "sq_cabal_gladiators", false, "") or held
        held = cw_39.observe(sq_cabal_upper[0], "sq_cabal_upper[0]", false, "") or held
        held = cw_40.observe(sq_cabal_upper[1], "sq_cabal_upper[1]", false, "") or held
        held = cw_41.observe(sq_cabal_upper[2], "sq_cabal_upper[2]", false, "") or held
        held = cw_42.observe(sq_cabal_upper[3], "sq_cabal_upper[3]", false, "") or held
        held = cw_43.observe(sq_cabal_floor[0], "sq_cabal_floor[0]", false, "") or held
        held = cw_44.observe(sq_cabal_floor[1], "sq_cabal_floor[1]", false, "") or held
        held = cw_45.observe(sq_cabal_psions[0], "sq_cabal_psions[0]", false, "") or held
        held = cw_46.observe(sq_cabal_psions[1], "sq_cabal_psions[1]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_kingpin: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_35.pending() or cw_36.pending() or cw_37.pending() or cw_38.pending() or cw_39.pending() or cw_40.pending() or cw_41.pending() or cw_42.pending() or cw_43.pending() or cw_44.pending() or cw_45.pending() or cw_46.pending():
            if idle_after([sq_thrall[0], sq_thrall[1], sq_thrall[2], sq_thrall[3], sq_thrall[4], sq_thrall[5], sq_floor_thrall[0], sq_floor_thrall[1], sq_floor_thrall[2], sq_floor_thrall[3], sq_floor_thrall[4], sq_floor_thrall[5], sq_floor_thrall[6], sq_floor_thrall[7], sq_ceiling_thrall[0], sq_ceiling_thrall[1], sq_ceiling_thrall[2], sq_ceiling_thrall[3], sq_ceiling_thrall[4], sq_ceiling_thrall[5], sq_ceiling_thrall[6], sq_ceiling_thrall[7], sq_exploders[0], sq_exploders[1], sq_door_ogre, sq_upper_anchor[0], sq_upper_anchor[1], sq_upper_anchor[2], sq_upper_anchor[3], sq_upper_anchor[4], sq_upper_anchor[5], sq_shrieker0, sq_shrieker1, sq_shrieker2, sq_shrieker3, sq_cabal_init_drop, sq_cabal_phalanx_drop, sq_cabal_phalanx, sq_cabal_gladiators, sq_cabal_upper[0], sq_cabal_upper[1], sq_cabal_upper[2], sq_cabal_upper[3], sq_cabal_floor[0], sq_cabal_floor[1], sq_cabal_psions[0], sq_cabal_psions[1]], []) > 0:
                cw_0.give_up("sq_thrall[0]", sq_thrall[0], false)
                cw_1.give_up("sq_thrall[1]", sq_thrall[1], false)
                cw_2.give_up("sq_thrall[2]", sq_thrall[2], false)
                cw_3.give_up("sq_thrall[3]", sq_thrall[3], false)
                cw_4.give_up("sq_thrall[4]", sq_thrall[4], false)
                cw_5.give_up("sq_thrall[5]", sq_thrall[5], false)
                cw_6.give_up("sq_floor_thrall[0]", sq_floor_thrall[0], false)
                cw_7.give_up("sq_floor_thrall[1]", sq_floor_thrall[1], false)
                cw_8.give_up("sq_floor_thrall[2]", sq_floor_thrall[2], false)
                cw_9.give_up("sq_floor_thrall[3]", sq_floor_thrall[3], false)
                cw_10.give_up("sq_floor_thrall[4]", sq_floor_thrall[4], false)
                cw_11.give_up("sq_floor_thrall[5]", sq_floor_thrall[5], false)
                cw_12.give_up("sq_floor_thrall[6]", sq_floor_thrall[6], false)
                cw_13.give_up("sq_floor_thrall[7]", sq_floor_thrall[7], false)
                cw_14.give_up("sq_ceiling_thrall[0]", sq_ceiling_thrall[0], true)
                cw_15.give_up("sq_ceiling_thrall[1]", sq_ceiling_thrall[1], true)
                cw_16.give_up("sq_ceiling_thrall[2]", sq_ceiling_thrall[2], true)
                cw_17.give_up("sq_ceiling_thrall[3]", sq_ceiling_thrall[3], true)
                cw_18.give_up("sq_ceiling_thrall[4]", sq_ceiling_thrall[4], true)
                cw_19.give_up("sq_ceiling_thrall[5]", sq_ceiling_thrall[5], true)
                cw_20.give_up("sq_ceiling_thrall[6]", sq_ceiling_thrall[6], true)
                cw_21.give_up("sq_ceiling_thrall[7]", sq_ceiling_thrall[7], true)
                cw_22.give_up("sq_exploders[0]", sq_exploders[0], true)
                cw_23.give_up("sq_exploders[1]", sq_exploders[1], true)
                cw_24.give_up("sq_door_ogre", sq_door_ogre, true)
                cw_25.give_up("sq_upper_anchor[0]", sq_upper_anchor[0], false)
                cw_26.give_up("sq_upper_anchor[1]", sq_upper_anchor[1], false)
                cw_27.give_up("sq_upper_anchor[2]", sq_upper_anchor[2], false)
                cw_28.give_up("sq_upper_anchor[3]", sq_upper_anchor[3], false)
                cw_29.give_up("sq_upper_anchor[4]", sq_upper_anchor[4], false)
                cw_30.give_up("sq_upper_anchor[5]", sq_upper_anchor[5], false)
                cw_31.give_up("sq_shrieker0", sq_shrieker0, true)
                cw_32.give_up("sq_shrieker1", sq_shrieker1, true)
                cw_33.give_up("sq_shrieker2", sq_shrieker2, true)
                cw_34.give_up("sq_shrieker3", sq_shrieker3, true)
                cw_35.give_up("sq_cabal_init_drop", sq_cabal_init_drop, false)
                cw_36.give_up("sq_cabal_phalanx_drop", sq_cabal_phalanx_drop, true)
                cw_37.give_up("sq_cabal_phalanx", sq_cabal_phalanx, true)
                cw_38.give_up("sq_cabal_gladiators", sq_cabal_gladiators, true)
                cw_39.give_up("sq_cabal_upper[0]", sq_cabal_upper[0], false)
                cw_40.give_up("sq_cabal_upper[1]", sq_cabal_upper[1], false)
                cw_41.give_up("sq_cabal_upper[2]", sq_cabal_upper[2], true)
                cw_42.give_up("sq_cabal_upper[3]", sq_cabal_upper[3], true)
                cw_43.give_up("sq_cabal_floor[0]", sq_cabal_floor[0], false)
                cw_44.give_up("sq_cabal_floor[1]", sq_cabal_floor[1], false)
                cw_45.give_up("sq_cabal_psions[0]", sq_cabal_psions[0], true)
                cw_46.give_up("sq_cabal_psions[1]", sq_cabal_psions[1], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_ceiling_thrall[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ceiling_thrall[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ceiling_thrall[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ceiling_thrall[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ceiling_thrall[4]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ceiling_thrall[5]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ceiling_thrall[6]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ceiling_thrall[7]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_exploders[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_exploders[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_door_ogre:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker0:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cabal_phalanx_drop:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cabal_phalanx:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cabal_gladiators:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cabal_upper[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cabal_upper[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cabal_psions[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cabal_psions[1]:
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
    if sq == sq_thrall[0]:
        return cw_0.still_for()
    if sq == sq_thrall[1]:
        return cw_1.still_for()
    if sq == sq_thrall[2]:
        return cw_2.still_for()
    if sq == sq_thrall[3]:
        return cw_3.still_for()
    if sq == sq_thrall[4]:
        return cw_4.still_for()
    if sq == sq_thrall[5]:
        return cw_5.still_for()
    if sq == sq_floor_thrall[0]:
        return cw_6.still_for()
    if sq == sq_floor_thrall[1]:
        return cw_7.still_for()
    if sq == sq_floor_thrall[2]:
        return cw_8.still_for()
    if sq == sq_floor_thrall[3]:
        return cw_9.still_for()
    if sq == sq_floor_thrall[4]:
        return cw_10.still_for()
    if sq == sq_floor_thrall[5]:
        return cw_11.still_for()
    if sq == sq_floor_thrall[6]:
        return cw_12.still_for()
    if sq == sq_floor_thrall[7]:
        return cw_13.still_for()
    if sq == sq_ceiling_thrall[0]:
        return cw_14.still_for()
    if sq == sq_ceiling_thrall[1]:
        return cw_15.still_for()
    if sq == sq_ceiling_thrall[2]:
        return cw_16.still_for()
    if sq == sq_ceiling_thrall[3]:
        return cw_17.still_for()
    if sq == sq_ceiling_thrall[4]:
        return cw_18.still_for()
    if sq == sq_ceiling_thrall[5]:
        return cw_19.still_for()
    if sq == sq_ceiling_thrall[6]:
        return cw_20.still_for()
    if sq == sq_ceiling_thrall[7]:
        return cw_21.still_for()
    if sq == sq_exploders[0]:
        return cw_22.still_for()
    if sq == sq_exploders[1]:
        return cw_23.still_for()
    if sq == sq_door_ogre:
        return cw_24.still_for()
    if sq == sq_upper_anchor[0]:
        return cw_25.still_for()
    if sq == sq_upper_anchor[1]:
        return cw_26.still_for()
    if sq == sq_upper_anchor[2]:
        return cw_27.still_for()
    if sq == sq_upper_anchor[3]:
        return cw_28.still_for()
    if sq == sq_upper_anchor[4]:
        return cw_29.still_for()
    if sq == sq_upper_anchor[5]:
        return cw_30.still_for()
    if sq == sq_shrieker0:
        return cw_31.still_for()
    if sq == sq_shrieker1:
        return cw_32.still_for()
    if sq == sq_shrieker2:
        return cw_33.still_for()
    if sq == sq_shrieker3:
        return cw_34.still_for()
    if sq == sq_cabal_init_drop:
        return cw_35.still_for()
    if sq == sq_cabal_phalanx_drop:
        return cw_36.still_for()
    if sq == sq_cabal_phalanx:
        return cw_37.still_for()
    if sq == sq_cabal_gladiators:
        return cw_38.still_for()
    if sq == sq_cabal_upper[0]:
        return cw_39.still_for()
    if sq == sq_cabal_upper[1]:
        return cw_40.still_for()
    if sq == sq_cabal_upper[2]:
        return cw_41.still_for()
    if sq == sq_cabal_upper[3]:
        return cw_42.still_for()
    if sq == sq_cabal_floor[0]:
        return cw_43.still_for()
    if sq == sq_cabal_floor[1]:
        return cw_44.still_for()
    if sq == sq_cabal_psions[0]:
        return cw_45.still_for()
    if sq == sq_cabal_psions[1]:
        return cw_46.still_for()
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

def group_dead(squads):
    ok = true
    for sq in squads:
        if not squad_gone(sq):
            ok = false
    return ok

# Place a group and wait for it to be dead.
def fight(squads):
    place_group(squads)
    sleep_until(group_dead(squads))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def begin_floor():
    sc_floor.wake()

script sc_floor():
    fight([sq_thrall[0], sq_thrall[1], sq_thrall[2], sq_thrall[3], sq_thrall[4], sq_thrall[5]])
    fight([sq_floor_thrall[0], sq_floor_thrall[1], sq_floor_thrall[2], sq_floor_thrall[3], sq_floor_thrall[4], sq_floor_thrall[5], sq_floor_thrall[6], sq_floor_thrall[7]])
    fight([sq_ceiling_thrall[0], sq_ceiling_thrall[1], sq_ceiling_thrall[2], sq_ceiling_thrall[3], sq_ceiling_thrall[4], sq_ceiling_thrall[5], sq_ceiling_thrall[6], sq_ceiling_thrall[7]])
    floor_done = true

def floor_cleared():
    return floor_done

def begin_scan():
    sc_scan.wake()

script sc_scan():
    place_group([sq_exploders[0], sq_exploders[1], sq_door_ogre])
    place_group([sq_upper_anchor[0], sq_upper_anchor[1], sq_upper_anchor[2]])
    sleep_until(group_dead([sq_exploders[0], sq_exploders[1], sq_door_ogre]))
    place_group([sq_upper_anchor[3], sq_upper_anchor[4], sq_upper_anchor[5]])
    sleep_until(group_dead([sq_upper_anchor[0], sq_upper_anchor[1], sq_upper_anchor[2], sq_upper_anchor[3], sq_upper_anchor[4], sq_upper_anchor[5]]))
    fight([sq_shrieker0, sq_shrieker1, sq_shrieker2, sq_shrieker3])
    scan_done = true

def scan_cleared():
    return scan_done

def begin_cabal():
    sc_cabal.wake()

script sc_cabal():
    fight([sq_cabal_init_drop, sq_cabal_phalanx_drop])
    fight([sq_cabal_phalanx, sq_cabal_gladiators])
    fight([sq_cabal_upper[0], sq_cabal_upper[1], sq_cabal_upper[2], sq_cabal_upper[3], sq_cabal_floor[0], sq_cabal_floor[1], sq_cabal_psions[0], sq_cabal_psions[1]])
    cabal_done = true

def cabal_cleared():
    return cabal_done

def begin_goliath():
    sc_goliath.wake()

script sc_goliath():
    place_group([sq_goliath])
    place_group([sq_harvester, sq_harvester_tank])
    wait_fall(sq_goliath__tank)
    sleep_until(group_dead([sq_harvester, sq_harvester_tank]))
    goliath_done = true

def goliath_dead():
    return goliath_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    pt_boss_intro.reset()
    sleep_until(pt_boss_intro.is_triggered())
    place_group([sq_boss])
    wait_fall(sq_boss__knight)
    boss_done = true

def boss_dead():
    return boss_done

def open_start():
    d_outer_door.set_device_position(1)
    d_door_lock[0].set_device_position(1)
    d_door_lock[1].set_device_position(0.1)
    d_door_lock[2].set_device_position(0.1)
    d_door_lock[3].set_device_position(0.1)
    d_inner_door.set_device_position(0)

def start_scan():
    lock[0].lock_device.set_device_position(0.1)
    lock[1].lock_device.set_device_position(0.1)
    lock[2].lock_device.set_device_position(0.1)
    d_door_lock[1].set_device_position(1)
    d_door_lock[2].set_device_position(1)
    d_door_lock[3].set_device_position(1)

def open_locks():
    lock[0].lock_device.set_device_position(1)
    lock[1].lock_device.set_device_position(1)
    lock[2].lock_device.set_device_position(1)

def open_inner():
    d_inner_door.set_device_position(1)

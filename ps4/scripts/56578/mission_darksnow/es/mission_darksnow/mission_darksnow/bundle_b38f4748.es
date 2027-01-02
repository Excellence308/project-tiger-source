# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_darksnow\mission_darksnow\bundle_b38f4748.es
#
# The stronghold: the bundle 0xb38f4748 (slice set 24; no name found for it). Written: the two
# squads one run of the live capture shows change, in that order (back_anchor_squad,
# running_cabal_squad). Not written: the other squads (mid, anchor, ledge, below-ledge, dropship,
# scare-tactics and crawler squads, which stay idle in that run), the objects, the explosion and
# damage sequences, the triggers and their volumes, the command scripts, the firing areas and the
# squad groups: one run of the live capture does not show them change and what places them is not
# in the rows.

@activity_bundle(0xb38f4748)
bool placed_back_anchor_squad = false
bool placed_running_cabal_squad = false
objective mission_darksnow_impactsite_objective
squad back_anchor_squad
squad running_cabal_squad
object takeoff_object
object stronghold_strobelight_object
object buzzby_object
trigger_volume flyover_volume
player_trigger flyover_trigger bind(flyover_volume)
trigger_volume mid_anchor_volume
player_trigger mid_anchor_trigger bind(mid_anchor_volume)
trigger_volume buzzby_volume
player_trigger buzzby_trigger bind(buzzby_volume)
trigger_volume tv_cabal_crawler3
player_trigger pt_cabal_crawler3 bind(tv_cabal_crawler3)
encounter_handle bundle_1702136e  # recorded sequences

bool seq_at_fda131a3 = false  # recorded sequences
def place_group(squads):
    for sq in squads:
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
            sq.place()

def place_squads(squads, groups):
    place_group(squads)
    place_arrays(groups)

def group_dead(squads):
    for sq in squads:
        if sq.alive_count() > 0:
            return false
    return true

def arrays_dead(groups):
    for group in groups:
        for sq in group:
            if sq.alive_count() > 0:
                return false
    return true

def squads_dead(squads, groups):
    return group_dead(squads) and arrays_dead(groups)

# Place a group (single squads and arrays of squads) and wait for it to be dead.
def fight(squads, groups):
    place_squads(squads, groups)
    sleep_until(squads_dead(squads, groups))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

# Waits until a squad is down by n of its size (ours: counted only once the client reported it alive; one it has not shown in 60 s, while it
# reports others, is not waited on).
def wait_thinned(sq, size, n):
    sleep_until(sq.was_reported_alive() or sq.reports_flowing(), 0.5)
    sleep_until_timeout(sq.was_reported_alive(), 60)
    if sq.was_reported_alive():
        sleep_until(sq.alive_count() <= size - n)

# The stronghold as lanes of beats (see beats.mjs; the 56578 reference notes' triggers, tasks and gaps): the strobe light and the takeoff pad stand at the
# start, the two squads come at the flyover trigger, the pad and the strobe change at the mid anchor trigger, and the buzzby ship comes and goes.
def begin_stronghold():
    back_anchor_squad.set_objective(mission_darksnow_impactsite_objective)
    running_cabal_squad.set_objective(mission_darksnow_impactsite_objective)
    stronghold_strobelight_object.create()
    stronghold_strobelight_object.set_device_position(0)
    takeoff_object.create()
    takeoff_object.set_device_position(0)
    lane_flyover.wake()
    lane_anchor.wake()
    lane_buzzby.wake()

script lane_flyover():
    flyover_trigger.reset()
    sleep_until(flyover_trigger.is_triggered())
    sleep(0.4)
    back_anchor_squad.set_task("fallback")
    back_anchor_squad.place()
    placed_back_anchor_squad = true
    running_cabal_squad.set_task("fallback")
    running_cabal_squad.place()
    placed_running_cabal_squad = true

script lane_anchor():
    mid_anchor_trigger.reset()
    sleep_until(mid_anchor_trigger.is_triggered())
    sleep(1.1)
    takeoff_object.set_device_position(1)
    seq_at_fda131a3 = true  # recorded sequences
    sleep(0.5)
    stronghold_strobelight_object.set_device_position(1)

script lane_buzzby():
    buzzby_trigger.reset()
    pt_cabal_crawler3.reset()
    sleep_until(buzzby_trigger.is_triggered())
    sleep(1.5)
    buzzby_object.create()
    sleep_until(pt_cabal_crawler3.is_triggered())
    sleep(1.4)
    buzzby_object.delete_object()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(seq_at_fda131a3)
    sleep(0.4)
    bundle_1702136e.phm_dks_990_020_dialogue_sequence.cue_start()
# end of recorded sequences

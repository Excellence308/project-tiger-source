# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m7_selection\act_moon_m7_selection\bundle_995fbd7f.es
#
# The selection's audio (bundle 0x995fbd7f): the dialogue and music one run of the live capture
# plays 3 s after the Soul of Crota wakes (the music's switch mask is 7 there; its start at that
# moment is ours), and the music's stop at the end of the kill objective.

@activity_bundle(0x995fbd7f)
sequence seq_dialog_selection_crystal
sequence seq_music_selection
sequence seq_dialog_accelerator_intro  # recorded sequences
sequence seq_dialog_accelerator_moonbase_transition  # recorded sequences
sequence seq_dialog_moonbase_launchtubes_transition  # recorded sequences
sequence seq_dialog_selection_eris_roar_1  # recorded sequences
sequence seq_dialog_strength_selection_transition  # recorded sequences
sequence seq_music_intro  # recorded sequences
sequence seq_music_outro  # recorded sequences

def arm_squad(sq):
    pass

def place_group(squads):
    for sq in squads:
        arm_squad(sq)
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
            arm_squad(sq)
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

def wake_cues():
    seq_dialog_selection_crystal.start()
    seq_music_selection.start()
    seq_music_selection.set_switch_mask(7)

def stop_music():
    seq_music_selection.stop()

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_cosmo_m0_highway\act_cosmo_m0_highway\bundle_3c2f5ed5.es
#
# The dialogue and music bundle 0x3c2f5ed5 (no name found for it). Written: the Ghost's lines
# inside the Wall, seq_d_o2_10 to o2_90 (not o2_30, o2_35, o2_36, o2_60 or o2_95). No run of the
# live capture (Xbox 360, build 51539) is behind the moment they start or the gaps between them:
# both are ours.

@activity_bundle(0x3c2f5ed5)
sequence seq_d_o2_10
sequence seq_d_o2_20
sequence seq_d_o2_40
sequence seq_d_o2_50
sequence seq_d_o2_70
sequence seq_d_o2_80
sequence seq_d_o2_90
sequence seq_d_o1_10  # recorded sequences
sequence seq_d_o3_10  # recorded sequences
sequence seq_d_o3_30  # recorded sequences
sequence seq_d_o4_30  # recorded sequences
sequence seq_d_o4_40  # recorded sequences
sequence seq_d_o4_45  # recorded sequences
sequence seq_d_o5_10  # recorded sequences
sequence seq_d_o5_20  # recorded sequences
sequence seq_m_ascent  # recorded sequences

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

def ghost_lines():
    sc_ghost_lines.wake()

script sc_ghost_lines():
    seq_d_o2_10.start()
    sleep(6)
    seq_d_o2_20.start()
    sleep(8)
    seq_d_o2_40.start()
    sleep(10)
    seq_d_o2_50.start()
    sleep(15)
    seq_d_o2_70.start()
    sleep(5)
    seq_d_o2_80.start()
    sleep(8)
    seq_d_o2_90.start()

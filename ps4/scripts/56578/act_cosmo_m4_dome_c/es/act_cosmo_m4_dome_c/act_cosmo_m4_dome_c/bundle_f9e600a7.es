# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_cosmo_m4_dome_c\act_cosmo_m4_dome_c\bundle_f9e600a7.es
#
# The sequence bundle 0xf9e600a7 (no name found for it): the Ghost's lines and the music. The
# phase files call these at the steps the 56578 reference notes play them, in their order and with
# their gaps. The one line our objective o1b cannot time as they do (they play it as the codes are
# all picked up) is played once the upper floor is cleared (ours). Not written: the music mask 15
# as a player first reaches the control room (its monitor is a row of the last phase, which the
# second cannot declare), seq_d_o1_s045 and s047 (they belong to the first and second code picked
# up, which the script does not count), seq_d_o2_s03 and the point triggers and volumes of this
# bundle (nothing says what they start). The lines are heard only if the client plays the sequence
# rows the host sends; the stop and switch-mask calls do not reach the client yet (the activity
# host drops them).

@activity_bundle(0xf9e600a7)
sequence seq_m_intro
sequence seq_m_cue1
sequence seq_m_outro
sequence seq_cosmo4_rasputin
sequence seq_d_o1_s01
sequence seq_d_o1_s02
sequence seq_d_o1_s03
sequence seq_d_o1_s04
sequence seq_d_o1_s05
sequence seq_d_o2_s01
sequence seq_d_o2_s014
sequence seq_d_o2_s016
sequence seq_d_o2_s02
sequence seq_d_o2_s023
sequence seq_d_o2_s032
sequence seq_d_o3_s01
sequence seq_d_o3_s03
sequence seq_d_o3_s04
sequence seq_d_o3_s08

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

def begin_lines():
    sc_intro.wake()

script sc_intro():
    seq_m_intro.start()
    seq_d_o1_s02.start()
    seq_d_o1_s04.start()
    sleep(3)  # the 56578 reference notes' timing
    seq_d_o1_s01.start()

def array_line():
    seq_d_o1_s03.start()

def codes_lines():
    seq_d_o1_s03.stop()
    seq_d_o1_s04.stop()
    seq_d_o1_s05.start()

def corridor_lines():
    seq_m_cue1.start()
    seq_m_cue1.set_switch_mask(7)
    seq_d_o2_s01.start()
    seq_d_o2_s014.start()
    seq_d_o2_s016.start()

def music(mask):
    seq_m_cue1.set_switch_mask(mask)

def console_lines():
    seq_d_o2_s01.stop()
    seq_d_o2_s014.stop()
    seq_d_o2_s016.stop()
    seq_d_o2_s02.start()

def terminal_line():
    sc_terminal_line.wake()

script sc_terminal_line():
    sleep(3)  # the 56578 reference notes' timing
    seq_d_o2_s023.start()

def assault_line():
    seq_d_o3_s01.start()

def ship_line():
    seq_d_o2_s032.start()

def defended_lines():
    seq_m_cue1.stop()
    seq_d_o3_s03.start()

def way_back_line():
    seq_d_o3_s04.start()

def outro_lines():
    seq_m_outro.start()
    seq_cosmo4_rasputin.start()

def return_line():
    seq_d_o3_s08.start()

def broadcast():
    seq_cosmo4_rasputin.start()

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1\enc_raid_blocks.es
#
# The jump: the encounter of throne_phase00, in the bundle enc_raid_blocks. As
# somebody comes to the edge of the chasm (pt_chasm) eight platforms take shape
# one after the other and fade again, round and round; two more, beside the third
# and the sixth, lead nowhere (the _fake ones). Further on pt_chasm_alt starts a
# second row of six that carry a little longer. Neither row stops: whoever comes
# back later finds them too, and the phases after the jump begin them again when a
# hard wipe has taken them. Not written: the hard mode's nine pushing devices.
#
# From the rows: the blocks and the two triggers. The order, the seconds between
# two platforms and beside which the fakes come are ours: open values.

@activity_bundle("enc_raid_blocks")
static_array<venus_raid_1_timed_block, 8> venus_raid_timed_block
static_array<venus_raid_1_timed_block, 6> venus_raid_timed_block_alt
venus_raid_1_timed_block venus_raid_timed_block_fake0
venus_raid_1_timed_block venus_raid_timed_block_fake1
trigger_volume tv_chasm
player_trigger pt_chasm bind(tv_chasm)
trigger_volume tv_chasm_alt
player_trigger pt_chasm_alt bind(tv_chasm_alt)
int between = 4            # seconds from one platform to the next
bool begun = false

# Armed as the Labyrinth begins, before anybody can be there.
def arm():
    pt_chasm.reset()
    pt_chasm_alt.reset()

def at_the_edge():
    return pt_chasm.is_triggered()

def begin():
    if begun:
        return
    begun = true
    sc_blocks.wake()
    sc_alt.wake()

script sc_blocks():
    sleep_until(pt_chasm.is_triggered(), 0.5)
    while true:
        for i in range(0, 8):
            venus_raid_timed_block[i].raise(5)
            if i == 2:
                venus_raid_timed_block_fake0.raise(5)
            if i == 5:
                venus_raid_timed_block_fake1.raise(5)
            sleep(between)

script sc_alt():
    sleep_until(pt_chasm_alt.is_triggered(), 0.5)
    while true:
        for i in range(0, 6):
            venus_raid_timed_block_alt[i].raise(8)
            sleep(between)

# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_traitor\mission_traitor\bundle_4c527387.es
#
# The platforms over the chasm: the bundle 0x4c527387 (slice set 192; no name found for it), two
# rows of five. begin_blocks() runs them until stop_blocks(): the two rows run in step, block i
# starts 5*i s after block 0, and each cycle creates the block, sets its device position to 1
# after 0.5 s, back to 0 after 11 s, deletes it 3 s later and waits 10 s. The timing is from the
# 56578 reference notes, one source; we have not observed it. That a block is solid at position 1
# is an assumption. They run from the crossing phase to the end of the boss fight (the crossing
# objective is ended by one player, and the others still have to cross); stop_blocks() is called
# once the boss objective is done, after which the mission only ends. Then no block is created:
# one already up finishes its cycle (position 0, then deleted). A hard wipe starts this bundle
# again with the phase, and each phase from the crossing to the boss calls begin_blocks() (a no-op
# while they run), so the cycle runs again; a late joiner gets the rows as they are. Not written:
# the bundle's two volumes (spawnoverridevolume, dangerous_volume).

@activity_bundle(0x4c527387)
bool blocks_running = false
bool blocks_stopped = false
static_array<mission_traitor_timed_block, 5> timed_blocks_1
static_array<mission_traitor_timed_block, 5> timed_blocks_2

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

def begin_blocks():
    if not blocks_running:
        blocks_running = true
        timed_block_0.wake()
        timed_block_1.wake()
        timed_block_2.wake()
        timed_block_3.wake()
        timed_block_4.wake()

def stop_blocks():
    blocks_stopped = true

script timed_block_0():
    while not blocks_stopped:
        timed_blocks_1[0].o_block.create()
        timed_blocks_2[0].o_block.create()
        sleep(0.5)
        timed_blocks_1[0].o_block.set_device_position(1)
        timed_blocks_2[0].o_block.set_device_position(1)
        sleep(11)
        timed_blocks_1[0].o_block.set_device_position(0)
        timed_blocks_2[0].o_block.set_device_position(0)
        sleep(3)
        timed_blocks_1[0].o_block.delete_object()
        timed_blocks_2[0].o_block.delete_object()
        sleep(10)

script timed_block_1():
    sleep(5)
    while not blocks_stopped:
        timed_blocks_1[1].o_block.create()
        timed_blocks_2[1].o_block.create()
        sleep(0.5)
        timed_blocks_1[1].o_block.set_device_position(1)
        timed_blocks_2[1].o_block.set_device_position(1)
        sleep(11)
        timed_blocks_1[1].o_block.set_device_position(0)
        timed_blocks_2[1].o_block.set_device_position(0)
        sleep(3)
        timed_blocks_1[1].o_block.delete_object()
        timed_blocks_2[1].o_block.delete_object()
        sleep(10)

script timed_block_2():
    sleep(10)
    while not blocks_stopped:
        timed_blocks_1[2].o_block.create()
        timed_blocks_2[2].o_block.create()
        sleep(0.5)
        timed_blocks_1[2].o_block.set_device_position(1)
        timed_blocks_2[2].o_block.set_device_position(1)
        sleep(11)
        timed_blocks_1[2].o_block.set_device_position(0)
        timed_blocks_2[2].o_block.set_device_position(0)
        sleep(3)
        timed_blocks_1[2].o_block.delete_object()
        timed_blocks_2[2].o_block.delete_object()
        sleep(10)

script timed_block_3():
    sleep(15)
    while not blocks_stopped:
        timed_blocks_1[3].o_block.create()
        timed_blocks_2[3].o_block.create()
        sleep(0.5)
        timed_blocks_1[3].o_block.set_device_position(1)
        timed_blocks_2[3].o_block.set_device_position(1)
        sleep(11)
        timed_blocks_1[3].o_block.set_device_position(0)
        timed_blocks_2[3].o_block.set_device_position(0)
        sleep(3)
        timed_blocks_1[3].o_block.delete_object()
        timed_blocks_2[3].o_block.delete_object()
        sleep(10)

script timed_block_4():
    sleep(20)
    while not blocks_stopped:
        timed_blocks_1[4].o_block.create()
        timed_blocks_2[4].o_block.create()
        sleep(0.5)
        timed_blocks_1[4].o_block.set_device_position(1)
        timed_blocks_2[4].o_block.set_device_position(1)
        sleep(11)
        timed_blocks_1[4].o_block.set_device_position(0)
        timed_blocks_2[4].o_block.set_device_position(0)
        sleep(3)
        timed_blocks_1[4].o_block.delete_object()
        timed_blocks_2[4].o_block.delete_object()
        sleep(10)

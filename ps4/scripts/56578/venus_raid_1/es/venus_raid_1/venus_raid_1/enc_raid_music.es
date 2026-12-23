# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1\enc_raid_music.es
#
# The raid's cues: a bundle of its own with eight sequences and nothing to fight.
# Their names (intro, cue1 to cue5, cue_reward, ascent) and when they start in play
# read as the raid's music; that is our reading. The bundle's own name is not known,
# so it is named by its group id; the file's name is ours.
#
# Which part starts which cue follows the order they come in play. A cue goes on
# until the next part ends it; a hard wipe ends them all, and the part that starts
# again starts its own. All but intro and ascent have a switch, and play what the
# switch says (set_switch_mask, one bit an option): the first option from the start;
# cue2 goes on to the second at once, cue5 to the second late in the fight and to the
# third when he falls.

@activity_bundle(0xF5138A0A)
sequence intro
sequence cue1
sequence cue2
sequence cue3
sequence cue4
sequence cue5
sequence cue_reward
sequence ascent
bool below = false         # cue3 is on, from the way down to the end of the jump

# The party stands in the ruins.
def arrive():
    intro.start()

# The Spire stands.
def spire():
    cue_reward.set_switch_mask(1)
    cue_reward.start()

# The Templar summons his legions for the first time.
def legions():
    cue1.set_switch_mask(1)
    cue1.start()

# The Templar is dead; the caller ends it.
def templar_dead():
    cue2.set_switch_mask(1)
    cue2.start()
    sleep(0.1)
    cue2.set_switch_mask(2)

def templar_done():
    cue2.stop()

# The way down, the Labyrinth and the jump.
def descent():
    if not below:
        below = true
        cue3.set_switch_mask(1)
        cue3.start()

def throne():
    cue3.stop()
    sleep(1)
    cue4.set_switch_mask(1)
    cue4.start()

def atheon():
    cue4.stop()
    cue5.set_switch_mask(1)
    cue5.start()

def atheon_weakens():
    cue5.set_switch_mask(2)

def atheon_dead():
    cue5.set_switch_mask(4)
    ascent.start()

def atheon_done():
    cue5.stop()

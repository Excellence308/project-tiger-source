# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1\enc_raid_bridge_oracle.es
#
# The Oracles: the encounter of bridge_phase02, in the bundle
# enc_raid_bridge_oracle. Seven Oracles, named after the notes they sing, one to
# a place around the well. They introduce themselves in their scale; then rounds
# of 3, 3, 5, 5, 7, 7 and 9, one after the other in an order of their own. An
# Oracle nobody destroyed in time marks the party. After every round the Templar
# comes to cast his Ritual (venus_raid_1_expulsion), the death of who is still
# marked; the well in the middle cleanses (venus_raid_1_pit). A round with an
# Oracle missed is sung again. All the while Goblins come to the well, Hobgoblins
# snipe from their posts, one on either side at a time, and a Minotaur walks.
#
# From the rows: the squads, and the tasks of obj_raid_bridge_oracle named for
# them (sniper01 to 09, bridge_minotaur01 to 03, goblins, left, right). The rounds
# are the community's (Destinypedia, unverified). The seconds, who comes when and
# the count of two in the Goblins' squads are ours: open values. Squads 02e and
# 02f are left out.

@activity_bundle("enc_raid_bridge_oracle")
objective obj_raid_bridge_oracle
sequence oracles_intro
venus_raid_1_expulsion venus_raid_expulsion
venus_raid_1_pit venus_raid_pit_p2
venus_raid_1_oracle vex_security_ti
venus_raid_1_oracle vex_security_do
venus_raid_1_oracle vex_security_re
venus_raid_1_oracle vex_security_mi
venus_raid_1_oracle vex_security_fa
venus_raid_1_oracle vex_security_so
venus_raid_1_oracle vex_security_la
squad sq_bridge_sniper01
squad sq_bridge_sniper02
squad sq_bridge_sniper03
squad sq_bridge_sniper04
squad sq_bridge_sniper06
squad sq_bridge_sniper07
squad sq_bridge_sniper08
squad sq_bridge_sniper09
@member_counts({0x19C57E66: 2})
squad sq_bridge_phase02a
@member_counts({0x19C57E66: 2})
squad sq_bridge_phase02b
@member_counts({0x19C57E66: 2})
squad sq_bridge_phase02c
@member_counts({0x19C57E66: 2})
squad sq_bridge_phase02d
squad sq_bridge_minotaur01
squad sq_bridge_minotaur02
squad sq_bridge_minotaur03
int rounds_done = 0
bool guarded = false         # the Vex come (from the first round to the last)
bool oracles_done = false

def begin():
    venus_raid_expulsion.arm()
    venus_raid_pit_p2.raise()
    sc_oracles.wake()

def cleared():
    return oracles_done

def scale():
    return [vex_security_do, vex_security_re, vex_security_mi, vex_security_fa, vex_security_so, vex_security_la, vex_security_ti]

def place_on(sq, task):
    sq.set_objective(obj_raid_bridge_oracle)
    sq.set_task(task)
    sq.respawn()

# The seven notes in an order of chance; a round of nine takes two of the first
# ones again at its end.
def song(size):
    notes = scale()
    for i in range(0, 7):
        k = mathlib.random_int_never_highest_value(i, 7)
        held = notes[i]
        notes[i] = notes[k]
        notes[k] = held
    notes[7] = notes[1]
    notes[8] = notes[2]
    return notes

# One round; true when every Oracle of it was destroyed in time.
def sing_round(size):
    notes = song(size)
    for i in range(0, size):
        sleep_until(not notes[i].standing, 0.5)
        notes[i].appear()
        if i < 2:
            sleep(2.5)
        else:
            sleep(3.5)
    clean = true
    for note in scale():
        sleep_until(not note.standing, 0.5)
        if note.missed:
            clean = false
    return clean

script sc_oracles():
    sleep(1)
    oracles_intro.start()
    sleep(6)
    for note in scale():
        note.sing()
    sizes = [3, 3, 5, 5, 7, 7, 9]
    guarded = true
    sc_goblins_well.wake()
    sc_goblins_left.wake()
    sc_goblins_right.wake()
    sc_snipers.wake()
    sc_minotaurs.wake()
    while rounds_done < 7:
        clean = sing_round(sizes[rounds_done])
        sleep(1)
        venus_raid_expulsion.visit()
        for note in scale():
            note.unmark()
        if clean:
            rounds_done = rounds_done + 1
        sleep(2)
    guarded = false
    for sq in [sq_bridge_phase02a, sq_bridge_phase02b, sq_bridge_phase02c, sq_bridge_phase02d, sq_bridge_minotaur01, sq_bridge_minotaur02, sq_bridge_minotaur03, sq_bridge_sniper01, sq_bridge_sniper02, sq_bridge_sniper03, sq_bridge_sniper04, sq_bridge_sniper06, sq_bridge_sniper07, sq_bridge_sniper08, sq_bridge_sniper09]:
        sq.remove()
    venus_raid_pit_p2.drop()
    oracles_done = true

script sc_goblins_well():
    while guarded:
        place_on(sq_bridge_phase02a, "goblins")
        place_on(sq_bridge_phase02b, "goblins")
        sleep(15)

script sc_goblins_left():
    while guarded:
        place_on(sq_bridge_phase02c, "left")
        sleep(15)

script sc_goblins_right():
    while guarded:
        place_on(sq_bridge_phase02d, "right")
        sleep(18)

# A Hobgoblin on either side, at a post that is empty.
def snipe(squads, tasks):
    k = mathlib.random_int_never_highest_value(0, 4)
    for i in range(0, 4):
        at = k + i
        if at > 3:
            at = at - 4
        if squads[at].alive_count() == 0:
            place_on(squads[at], tasks[at])
            return

script sc_snipers():
    sleep(6)
    while guarded:
        snipe([sq_bridge_sniper01, sq_bridge_sniper02, sq_bridge_sniper03, sq_bridge_sniper04], ["sniper01", "sniper02", "sniper03", "sniper04"])
        snipe([sq_bridge_sniper06, sq_bridge_sniper07, sq_bridge_sniper08, sq_bridge_sniper09], ["sniper06", "sniper07", "sniper08", "sniper09"])
        sleep(15)

# One Minotaur at a time.
script sc_minotaurs():
    squads = [sq_bridge_minotaur01, sq_bridge_minotaur02, sq_bridge_minotaur03]
    tasks = ["bridge_minotaur01", "bridge_minotaur02", "bridge_minotaur03"]
    while guarded:
        k = mathlib.random_int_never_highest_value(0, 3)
        place_on(squads[k], tasks[k])
        sleep_until(squads[k].alive_count() == 0, 1)
        sleep(10)

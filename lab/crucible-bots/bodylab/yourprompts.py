# SPDX-License-Identifier: GPL-2.0-or-later
"""Only what YOU can use puts a prompt on your screen (eboot 56578 offsets).

With a bot at a vendor in the Tower "Access Vault" stood on your screen wherever you were, once for each bot, and with two of them there was no room left for your
own. Every player's body has a component that looks for what is in reach (its tick is 0x6B3AA0). The screen (0x3DAC10) asks each of them for its prompt with the
handle of the player who sits in front of it, and the answer (0x6B5410) does not look at that handle: it only asks whether the body is simulated on this console.
On a console that is one's own body alone. Bots' bodies are simulated here too, so they answered.

Now the answer comes only from the body of the player who asks: 35 bytes in the place of that question, by the function's own way out. What a body can reach and
use stays as it was, and for a game without bots nothing changes. It stays in until the game ends.
Seen in the Tower (56578, d1native on Windows, 27 Dec) with 15 bots about: two prompts of theirs before, none after; at a vault yourself, yours.
    yourprompts.py install | status | remove"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ANSWER, SITE, NO = 0x6B5410, 0x6B5420, 0x6B5526              # 56578: the answer's function, the question in it, and its way out without a prompt
OWNER = 0x913FA0                                             # 56578: (a body) -> its player's handle, or -1
WAS = bytes.fromhex('8b432c' 'b905080000' 'c4e270f7c8' '488d1524aafc01' '8b0c8a' '4530ff' '0fa3c1' '0f83e3000000')
NOW = (bytes.fromhex('4189d7' '8b7b2c' 'e8') + struct.pack('<i', OWNER - (SITE + 11))           # mov r15d, edx (who asks); mov edi, [rbx+0x2C] (the body); call OWNER
       + bytes.fromhex('4439f8' '41b700' '0f85') + struct.pack('<i', NO - (SITE + 23))          # cmp eax, r15d; mov r15b, 0; jne NO
       + bytes.fromhex('0f1f840000000000' '0f1f4000'))                                          # (nothing)
AROUND = {                                                   # what stands beside it and in what it calls, or this is not the program that was read
    ANSWER: bytes.fromhex('554889e54157415653504989f64889fb'), SITE + len(WAS): bytes.fromhex('488dbb20010000e811cb9bff83'),
    OWNER: bytes.fromhex('554889e5e897fe9effb9ffffffff83f8ff741825ff1f0000488d0dc155d7010faf4110488b49088b4c084c89c85dc3'),
}


def state(game):
    """'in', 'out', or what is there instead."""
    for at, want in AROUND.items():
        now = game.p.read(game.base + at, len(want))
        if now != want:
            return f'{at:#x} is not the expected code ({now.hex()})'
    now = game.p.read(game.base + SITE, len(WAS))
    return {NOW: 'in', WAS: 'out'}.get(now, f'{SITE:#x} is not the expected code ({now.hex()})')


def install(game, say=print):
    """Puts it into the open game, once. Is it in?"""
    was = state(game)
    if was == 'out':
        game.p.patch(game.base + SITE, NOW)
        was = state(game)
        say('prompts: only yours come on your screen' if was == 'in' else f'prompts: the change did not go in ({was})')
    elif was != 'in':
        say(f'prompts: bots\' prompts come on your screen too, {was}')
    return was == 'in'


def remove(game):
    if state(game) == 'in':
        game.p.patch(game.base + SITE, WAS)


if __name__ == '__main__':
    sys.path[:0] = [HERE, os.path.join(os.path.dirname(HERE), 'lab')]
    import lab
    open_game, wish = lab.Game(), sys.argv[1] if len(sys.argv) > 1 else 'status'
    if wish == 'install':
        install(open_game)
    elif wish == 'remove':
        remove(open_game)
    print(state(open_game))

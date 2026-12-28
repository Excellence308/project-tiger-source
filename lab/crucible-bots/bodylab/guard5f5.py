# SPDX-License-Identifier: GPL-2.0-or-later
"""guard the 0x5F50C3 crash (eboot 56578 offsets; a 6v6 of eleven bots on The Anomaly, a second after they began to play).

Some abilities tell the caster's own view that they have begun and ended: 0x5F5350 and 0x5F5030 ask 0x657F90 for the record of whoever casts
and write its bytes from +0x510 on. Only the player has such a record: for a bot, whose number has none (0x9236F0 answers -1), 0x657F90 gives 0,
and both write there without a look. guard65b.py guards a place that reads the same record at +0x514. The bot in the crash was a Stormcaller;
which of its abilities it was isn't known.

With no record there is nobody to tell: both go on to their end then, and each time is counted. The player's own go the game's way.
    guard5f5.py install | status | remove"""
import json, os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); MOD = os.path.dirname(HERE)
# (site, its code, where it goes on, where it ends, code padding for the way to our page: together.py's ends at 0x18D4780)
SITES = [(0x5F541A, bytes.fromhex('c6801005000001'), 0x5F5421, 0x5F5454, 0x18D4780),   # begins; 56578 eboot addresses, read in the code
         (0x5F50C3, bytes.fromhex('c6801005000000'), 0x5F50CA, 0x5F50CA, 0x18D4790)]   # has ended
EACH, COUNT = 0x40, 0x100              # in our page: the code for a site, and how often each was refused (u32)
STATE = os.path.join(HERE, 'guard5f5.json')


def _state():
    if not os.path.exists(STATE):
        return {}
    with open(STATE, encoding='utf-8') as f:
        return json.load(f)


def cave(k, orig, cont, bail):
    """The code for site k: rax is the record. (Nothing after either site reads the flags.)"""
    code = (b'\x48\x85\xC0' b'\x74\x0D' + orig + b'\xFF\x25\x0E\0\0\0'                              # test rax, rax; jz past; as it was; jmp cont
            + b'\xF0\xFF\x05' + struct.pack('<i', COUNT + 4 * k - (EACH * k + 25)) + b'\xFF\x25\x09\0\0\0')      # lock inc dword [count]; jmp bail
    return code + b'\xCC' + struct.pack('<QQ', cont, bail)


def install(g, say=print):
    """Puts the guard into the open game (the brains call this). Returns the address of its counters, or None."""
    p, base, st = g.p, g.base, _state()
    now = [p.read(base + site, len(orig)) for site, orig, *_ in SITES]
    if st.get('base') == base and all(code[0] == 0xE9 for code in now):
        say(f'guard 0x5F50C3: already on (refusals {sum(struct.unpack("<2I", p.read(st["cave"] + COUNT, 8)))})')
        return st['cave'] + COUNT
    if any(code != orig for code, (_, orig, *_) in zip(now, SITES)):
        say(f'guard 0x5F50C3: not installed, not the expected code ({", ".join(code.hex() for code in now)})')
        return None
    if any(any(p.read(base + pad, 14)) for *_, pad in SITES):
        say('guard 0x5F50C3: not installed, the padding at 0x18D4780 is not free')
        return None
    page = p.alloc(0x1000, code=True)
    if not page:
        say('guard 0x5F50C3: no memory in the game')
        return None
    for k, (site, orig, cont, bail, pad) in enumerate(SITES):
        p.write(page + EACH * k, cave(k, orig, base + cont, base + bail))
        g.g['patch_code'](p, base + pad, b'\xFF\x25\0\0\0\0' + struct.pack('<Q', page + EACH * k))
    for site, orig, _, _, pad in SITES:
        g.g['patch_code'](p, base + site, b'\xE9' + struct.pack('<i', pad - (site + 5)) + b'\x90' * (len(orig) - 5))
    with open(STATE, 'w', encoding='utf-8') as f:
        json.dump({'base': base, 'cave': page}, f)
    say('guard 0x5F50C3: on (an ability of a bot looks for a record only the player has)')
    return page + COUNT


def refusals(g):
    """How often each site was refused, or None when the guard is not in."""
    st = _state()
    if st.get('base') != g.base or any(g.p.read(g.base + site, 1)[0] != 0xE9 for site, *_ in SITES):
        return None
    return struct.unpack('<2I', g.p.read(st['cave'] + COUNT, 8))


def remove(g):
    if refusals(g) is None:
        return False
    for site, orig, *_ in SITES:
        g.g['patch_code'](g.p, g.base + site, orig)
    return True


if __name__ == '__main__':
    sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(MOD, 'lab'))
    import lab
    game = lab.Game()
    cmd = sys.argv[1] if len(sys.argv) > 1 else 'status'
    if cmd == 'install':
        install(game)
    elif cmd == 'remove':
        print('removed' if remove(game) else 'not installed')
    else:
        r = refusals(game)
        print('not installed' if r is None else f'installed; refused at the begin {r[0]}, at the end {r[1]}')

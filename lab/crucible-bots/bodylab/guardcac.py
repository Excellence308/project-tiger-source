# SPDX-License-Identifier: GPL-2.0-or-later
"""guard the 0xCAC832 crash (eboot 56578 offsets; the raid, at the Labyrinth's exit as the next area took over).

0xCAC790 takes a rigid body out of the physics world. A body the heap does not own (its size word at +8 is 0) is then told to give up
its arrays through its type: `mov rax,[r14]; mov rdi,r14; call [rax+0x38]` at 0xCAC82C. The body's type was 0 and the game ended
there, after everything else of the function had gone well: only the first bytes of that body were gone. With no type there is nothing
to ask, so the call is left out and the body goes like the others; how often, which body, its first 256 bytes and who asked (the
return addresses, read from the frames) are kept in our own page and said in the brains' log. Every other body goes the game's own way.
    guardcac.py install | status | remove"""
import ctypes, json, os, struct, sys
from ctypes import wintypes as wt
HERE = os.path.dirname(os.path.abspath(__file__)); MOD = os.path.dirname(HERE)
SITE, TRAMP = 0xCAC82C, 0x18D4700  # 56578 eboot address, unverified
ORIG = bytes.fromhex('498b064c89f7ff5038')
CAVE = bytes.fromhex(
    '498b064885c074064c89f7ff603848ba11111111111111118b0aff0283f908736ec1e109488d940a000100004c893248895a084c8962104c896a1848'
    '896a2048896228488dba000100004c89f6b920000000fcf348a54889e84989e04c8d8c240000020031c94c39c072244c39c8731fa807751b488b7008'
    '488974ca30488b304839c6760a4889f0ffc183f91a72d7c3')
SLOTS, FIRST, STEP, FRAMES = 8, 0x100, 0x200, 26
STATE = os.path.join(HERE, 'guardcac.json')
_SAID = {}


def _state():
    return json.load(open(STATE)) if os.path.exists(STATE) else {}


def install(g, say=print):
    """Puts the guard into the open game (the brains call this). Returns the page with what it kept, or None."""
    p, base = g.p, g.base
    cur, st = p.read(base + SITE, len(ORIG)), _state()
    if cur != ORIG:
        if cur[0] == 0xE8 and st.get('base') == base:
            say(f'guard 0xCAC832: already on ({struct.unpack("<I", p.read(st["page"], 4))[0]} so far)')
            return st['page']
        say(f'guard 0xCAC832: not installed, 0xCAC82C is not the expected code ({cur.hex()})')
        return None
    pad = p.read(base + TRAMP, 14)
    if any(pad):
        say(f'guard 0xCAC832: not installed, padding {TRAMP:#x} is not free ({pad.hex()})')
        return None
    k32 = ctypes.WinDLL('kernel32', use_last_error=True)
    k32.VirtualAllocEx.restype = ctypes.c_void_p
    k32.VirtualAllocEx.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.c_size_t, wt.DWORD, wt.DWORD]
    cave = k32.VirtualAllocEx(p.h, None, 0x1000, 0x3000, 0x40)
    page = k32.VirtualAllocEx(p.h, None, 0x2000, 0x3000, 0x04)
    if not cave or not page:
        say('guard 0xCAC832: VirtualAllocEx failed')
        return None
    c = bytearray(CAVE)
    i = c.index(b'\x11' * 8); c[i:i + 8] = struct.pack('<Q', page)
    p.write(cave, bytes(c))
    g.g['patch_code'](p, base + TRAMP, b'\xff\x25\x00\x00\x00\x00' + struct.pack('<Q', cave))
    g.g['patch_code'](p, base + SITE, b'\xe8' + struct.pack('<i', TRAMP - (SITE + 5)) + b'\x90' * 4)
    json.dump({'base': base, 'page': page}, open(STATE, 'w'))
    say(f'guard 0xCAC832: on (a body with no type leaves the world without ending the game)')
    return page


def kept(g):
    """(how many, [(body, world, return addresses as eboot offsets, its first 256 bytes)]), or None when the guard is not in."""
    p, base, st = g.p, g.base, _state()
    if st.get('base') != base or p.read(base + SITE, 1)[0] != 0xE8:
        return None
    n = struct.unpack('<I', p.read(st['page'], 4))[0]
    out = []
    for k in range(min(n, SLOTS)):
        raw = p.read(st['page'] + FIRST + k * STEP, STEP)
        q = struct.unpack_from(f'<{6 + FRAMES}Q', raw)
        out.append((q[0], q[1], [r - base for r in q[6:] if r], raw[0x100:]))
    return n, out


def news(g, say):
    """What it kept since the last look, into the brains' log."""
    try:
        got = kept(g)
    except (OSError, ValueError, KeyError):
        return
    if not got or got[0] == _SAID.get(g.base, 0):
        return
    was, _SAID[g.base] = _SAID.get(g.base, 0), got[0]
    for body, world, frames, head in got[1][was:]:
        say(f'guard 0xCAC832: a body with no type ({body:#x}) left the world; asked by ' + ' < '.join(f'{f:#x}' for f in frames[:12])
            + f'; its first bytes {head[:0x30].hex()}, +0x5C {head[0x5C:0x64].hex()}')
    if got[0] > SLOTS:
        say(f'guard 0xCAC832: {got[0]} by now')


if __name__ == '__main__':
    sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(MOD, 'lab'))
    import lab
    g = lab.Game()
    cmd = sys.argv[1] if len(sys.argv) > 1 else 'status'
    if cmd == 'install':
        install(g)
    elif cmd == 'status':
        r = kept(g)
        print('not installed' if r is None else f'installed; {r[0]} kept')
        news(g, print)
    elif cmd == 'remove':
        if g.p.read(g.base + SITE, 1)[0] == 0xE8 and _state().get('base') == g.base:
            g.g['patch_code'](g.p, g.base + SITE, ORIG); print('removed')

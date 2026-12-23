# SPDX-License-Identifier: GPL-2.0-or-later
"""The named volumes of a bundle (class 0x80800937 tag, 56578) with their boxes.
   bundle_volumes.py TAG.bin [name part ...]     TAG.bin: a tag bundletags.py copied (game data, private)."""
import struct, sys


def volumes(path):
    d = open(path, 'rb').read()
    u = lambda o: struct.unpack_from('<I', d, o)[0]
    q = lambda o: struct.unpack_from('<q', d, o)[0]
    text = lambda o: d[o:d.find(b'\0', o)].decode('latin1')
    out, seen = [], d.find(struct.pack('<I', 0x8080082A))   # the list's own class, after its count
    count, base = u(seen - 8), seen + 8
    for i in range(count):
        o = base + 0x120 * i
        lo, hi = struct.unpack_from('<3f', d, o + 0xB0), struct.unpack_from('<3f', d, o + 0xC0)
        n, p = u(o + 0xD0), o + 0xD8 + q(o + 0xD8)
        out.append({'name': text(o + q(o)), 'bundle': u(o + 12), 'row': u(o + 16) >> 16, 'zone': u(o + 20), 'lo': lo, 'hi': hi, 'corners': n, 'points_at': p})
    return out


if __name__ == '__main__':
    for v in volumes(sys.argv[1]):
        if len(sys.argv) < 3 or any(a in v['name'] for a in sys.argv[2:]):
            print('%-42s row %3d zone %-3s x %6.0f..%-6.0f y %6.0f..%-6.0f z %6.0f..%-6.0f' % (v['name'], v['row'], v['zone'] if v['zone'] < 0xFFFF else '-', v['lo'][0], v['hi'][0], v['lo'][1], v['hi'][1], v['lo'][2], v['hi'][2]))

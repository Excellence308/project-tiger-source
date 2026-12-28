# SPDX-License-Identifier: GPL-2.0-or-later
# ADDRESS PROVENANCE: every eboot address, offset and code site in this file is for build 56578 (the 01.33 eboot).
# Source: unverified. Read from the client's code in live lab sessions (emulator a5784ec); no Ghidra export or
# capture backs them yet. Re-derive before trusting them (see README.md).
"""Second Guardian (crucible-bots): turn the client patch's phantom member on and watch the player pipeline.

The patch (content/prepare.py PHANTOM_PATCH) adds a second member to each replicate_membership push while the flag
at eboot 0x2F6AF40 is set. The client's own code should then add player record 1 and, each tick, build its biped
(0x411830 -> 0x32D180) from players[1]+0x1660 with our character's gear. This reads the gates in order
(d1reimagined ps4/design/player-in-world.md 1.10): players block count, players[i]+0x0C spawn bits, +0x1660
definition, +0x644 biped handle, and the biped's position.
"""
import os
import struct, time
import goto, looks, people, yourprompts

FLAG, COUNTER = 0x2F6AF40, 0x2F6AF44  # 56578 eboot address, unverified
SEATS = 0x14                 # of them, as the client registers the block (below)
MOST = 16                    # bots. In the Tower on 27 Dec 16 walked about at 60 frames a second, 17 stood there for 12 s, and with 18 the game ended itself
#                              at once, twice ("__stack_chk_fail: the game detected stack corruption"): some list of its own is shorter than the table
PLAYERS = 0x273EA80          # "players" block pointer in OUR eboot (01.33: registered by 0x90C710 -> 0x23F290("players", 0x14, 0x2AF0)). | 56578, unverified
                             # The d1reimagined docs say 0x2725700, but that is the 01.29 eboot.
STRIDE = 0x2AF0


def players(game):
    p, base = game.p, game.base
    hdr = p.u(base + PLAYERS, 'Q')
    if not hdr:
        return {'live': 0, 'hwm': -1, 'bits': '0x0', 'injections': p.u(base + COUNTER, 'I'), 'players': [], 'note': 'players block not allocated'}
    elems, live, hwm = p.u(hdr + 8, 'Q'), p.u(hdr + 0x5C, 'i'), p.u(hdr + 0x18, 'i')
    try:
        bits = p.u(p.u(hdr, 'Q'), 'I')  # +0x00 -> active bit vector (first word)
    except Exception:  # noqa: BLE001
        bits = 0
    out = []
    for i in range(4 if not 0 <= hwm < 20 else max(hwm + 1, 4)):
        r = elems + i * STRIDE
        rec = {'i': i, 'active': bool(bits >> i & 1), 'spawn_bits': p.u(r + 0x0C, 'I'),
               'def_1660': f'{p.u(r + 0x1660, "Q"):#018x}', 'def_85c': f'{p.u(r + 0x85C, "Q"):#018x}',
               'unit_644': p.u(r + 0x644, 'I')}
        uh = rec['unit_644']
        if uh not in (0, 0xFFFFFFFF):
            try:
                unit = goto._object(p, base, uh)
                th = p.u(unit + 0x2C, 'I')
                T = p.u(base + goto.TRANSFORM_BASE, 'Q') + (th & 0x1FFF) * p.u(base + goto.TRANSFORM_STRIDE, 'I')
                rec['position'] = [round(v, 2) for v in struct.unpack('<3f', p.read(T + 0xE0, 12))]
            except Exception as exc:  # noqa: BLE001
                rec['position'] = f'? ({exc})'
        out.append(rec)
    return {'live': live, 'hwm': hwm, 'bits': f'{bits:#x}', 'injections': p.u(base + COUNTER, 'I'), 'players': out}


def set_flag(game, on):
    game.p.write(game.base + FLAG, bytes([1 if on else 0]))


def line(s):
    parts = [f"live {s['live']} bits {s['bits']} injections {s['injections']}"]
    for r in s['players']:
        parts.append(f"[{r['i']}] active={int(r['active'])} spawn={r['spawn_bits']:#x} def={r['def_1660'][-8:]} "
                     f"unit={r['unit_644']:#x} pos={r.get('position', '-')}")
    return ' | '.join(parts)


# ---------------------------------------------------------------------------------------------------------------
# Live add (no reload): call the client's own add-player function on the simulation thread, the way sim-queue
# element "add player" does (0xBA9E8F: call 0x90EE70(index, record, 0)), with a record built from player 0.
#   0x90EE70(edi = player index, rsi = 0xE8-byte add record, edx = 0)  -- our 01.33 eboot, read from the code:
#     0x74930 allocates players[index]; 0x302640 its network-player entry; 0x90F180 fills the record:
#     rec+0x01 -> (+0x610 bit 2), +0x02 -> +0x62C, +0x08 -> +0x630, +0x0C identity -> +0x620, +0x18 -> +0x638,
#     +0x28 -> +0x614, +0x30..+0xE8 (character block) -> +0x760..+0x818 (0x9111C0).
#   Identity == the local one ([0x273EA90]+0xA9) makes it "local"; we change one byte so it is a second player.
# Hook: the one call into the sim-element dispatcher (0xBAD376: call 0xBA9330) is pointed at a small cave in the
# code padding (0x18D4280, after the client patch's cave which ends at 0x18D41E4). The cave runs our call once,
# on that thread, then jumps to 0xBA9330 as before. The hook is removed after it ran.

REPL_BLOCK = 0x273DCD0       # replicated players block: +0xD0 + i*0xE8 = add records (0x906750 re-adds from it) | 56578, unverified
ADD_PLAYER = 0x90EE70  # 56578 eboot address, unverified
# Hook sites: a call that runs every frame on the game's main thread, inside the frame's simulation step:
# main loop 0x594460 -> 0x5938E0 -> 0x74B590 (sim step) -> 0x74B680 (drain the sim queues; 5x per step).
# (try 2 used 0xBAD376, the call into the add-player element's dispatcher: it only runs when such an element
# arrives, and none did in 20 s.)
# First: the frame pacer's wait (0x5944DC: call 0xF4F80 = sceKernelWaitSema wrapper), measured earlier this
# project to run once per frame on the game's main loop thread; the call runs between two frames.
# 20:41 lesson: 0x594460 (the pacer loop) is the TIME_CONTROL thread, not the game thread. add/dress ran there,
# but the body build touches the game thread's TLS (0xCB147A: fs-relative profiler slot, null on TIME_CONTROL) and
# the game halted. The players update itself, 0x914A80, is called from the simulation tick 0x74BE60 at 0x74C092
# (call 0x914A80, rdi = the tick context, kept by the cave): that is the thread that builds the local player's body.
SITES = [(0x74C092, 0x914A80)]  # 56578 eboot address, unverified
CAVE = 0x18D4280  # 56578 eboot address, unverified


def player0(game):
    p, base = game.p, game.base
    return p.u(p.u(base + PLAYERS, 'Q') + 8, 'Q')


def build_record(game, salt=0):
    """(record bytes, where it came from, both candidates for the log)."""
    p, base = game.p, game.base
    r0 = player0(game)
    ident = p.read(r0 + 0x620, 8)
    rec = bytearray(0xE8)
    rec[0] = 1
    rec[1] = 1 if p.read(r0 + 0x610, 1)[0] & 2 else 0
    rec[2] = p.read(r0 + 0x62C, 1)[0]
    rec[0x08:0x0C] = p.read(r0 + 0x630, 4)
    rec[0x0C:0x14] = ident
    rec[0x18:0x20] = p.read(r0 + 0x638, 8)
    rec[0x28:0x30] = p.read(r0 + 0x614, 8)
    rec[0x30:0xE8] = p.read(r0 + 0x760, 0xB8)
    built, src, repl = bytes(rec), 'rebuilt from player 0', None
    blk = p.u(base + REPL_BLOCK, 'Q')
    if blk:
        for i in range(20):
            raw = p.read(blk + 0xD0 + i * 0xE8, 0xE8)
            if raw[0] and raw[0x0C:0x14] == ident:
                repl, src = raw, f'replicated block entry {i}'
                break
    out = bytearray(repl or built)
    out[0x13] ^= 0x40                      # a different identity: not the local player
    out[0x12] ^= salt & 0xFF               # and a different one per bot
    # 14 Dec (CB_BOT_KEYS=1, experiment): the bot's own character key. The add (0xD0EE70, VA, 56578 / our 01.33 eboot)
    # copies rec+0xA0 into the network-player entry's key (+0x18; rec+0x98 goes to +0x20, measured 11:21 with
    # idtable.py), which the scoreboard resolves its rows through
    # (0x703410). Copied from player 0, every bot carried your key, so the match host's rows for the bots (named
    # 0xCB0B00000000000N, the id brain.py joins them with) found no player and the Ghost roster listed only you.
    # Set at the add only: changing the key of a live entry crashed the game (divide by zero at 0x810253, 11:08).
    if salt and own_names():
        out[0x98:0xA8] = struct.pack('<Q', 0xCB0B000000000000 | (salt & 0xFF)) * 2
    name = people.seated().get(salt)
    if name:
        write_name(out, name)
    return bytes(out), src, {'rebuilt': built.hex(), 'replicated': repl.hex() if repl else None}


# The record's +0x30..+0xE8 is what the game keeps at the player's +0x760 (and +0x6A8): the shown name there as UTF-16 at +0 and +0x94, and
# as the account's name (17 bytes, notes/ps4-56578-wire-catalog-2026-11-05.md) at +0x28. Read in a match on 56578 without the emulator, 27 Dec:
# the player's own name was at these three places of his record and, copied from it, of every bot's.
NAME_AT, NAME_ROOM = 0x30, ((0x00, 0x28, 'utf-16le'), (0x28, 0x39, 'ascii'), (0x94, 0xB8, 'utf-16le'))


def write_name(record, name):
    """The name a new player joins with; 16 characters at most."""
    for lo, hi, code in NAME_ROOM:
        text = name[:16].encode(code)
        record[NAME_AT + lo:NAME_AT + hi] = text.ljust(hi - lo, b'\0')


def own_names():
    """Has every bot a name of its own in this session (CB_BOT_KEYS=1)?"""
    return os.environ.get('CB_BOT_KEYS') == '1'


# The player table (idtable.py): [[..]] entries, +0x10 their size. An entry's key is at +0x18, the player bundle of the host's that names him at +0x50 (0x1195F0, without
# the 0x400000 of the older notes, looks for it among the bundles by their key: when he is added and when a bundle comes), his body at +0x54 (0x301DC0 sets it each time he
# gets one; 0x303E40 finds him by it). What the raid puts on "one player" is said by his bundle: 0x129580 goes from the bundle to the entry and from there to the body.
NAMES = 0x2689580
NOBODY = 0xFFFFFFFF


def entries(game):
    """Read only: [(place, key, bundle, body)] of everybody in the table; None where there is none."""
    p, base = game.p, game.base
    t = p.u(base + NAMES, 'Q')
    arr, size = p.u(t, 'Q'), p.u(t + 0x10, 'I')
    out = []
    for i in range(24):
        e = arr + i * size
        key, bundle, body = p.u(e + 0x18, 'Q'), p.u(e + 0x50, 'I'), p.u(e + 0x54, 'I')
        if key:
            out.append((i, key, None if bundle == NOBODY else bundle, None if body == NOBODY else body))
    return out


def ties(game):
    """Read only: {bot: (his bundle, his body)} of the bots that have a name of their own in the game (see build_record)."""
    return {key & 0xFF: (bundle, body) for _, key, bundle, body in entries(game) if key >> 8 == 0xCB0B0000000000}


def names(game):
    """Read only: whom the game knows by name, with his bundle and his body, and whose name each body carries. One line for the log."""
    p, base = game.p, game.base
    say_ = lambda what, h: f'no {what}' if h is None else f'{what} {h:#x}'
    out = [f'[{i}] {key:#x} ' + say_('bundle', bundle) + ' ' + say_('body', body) for i, key, bundle, body in entries(game)]
    for r in players(game)['players']:
        if r['unit_644'] in (0, 0xFFFFFFFF):
            continue
        try:
            u = goto._object(p, base, r['unit_644'])
            h = p.u(u + 0x208, 'I')
            who = p.u(goto._object(p, base, h) + p.u(u + 0x210, 'Q'), 'Q') if h != 0xFFFFFFFF else 0
            out.append(f"player {r['i']}: unit {r['unit_644']:#x} is named {who:#x}")
        except Exception as exc:  # noqa: BLE001
            out.append(f"player {r['i']}: {exc}")
    return '; '.join(out)


def _cave(data, base, target):
    """Once (state 1 -> 2 -> 3): rax = [data+0x10](edi=[data+4], rsi=[data+0x18], edx=[data+0x20]); [data+8] = eax.
    Then jumps on to the hooked call's own target. rdi/rsi are kept for the hooked call; stack stays 16-aligned."""
    q = lambda v: struct.pack('<Q', v)
    body = (b'\xC6\x00\x02' b'\x57\x56\x50' b'\x8B\x78\x04' b'\x48\x8B\x70\x18' b'\x8B\x50\x20'
            b'\x48\x8B\x48\x10' b'\xFF\xD1' b'\x59' b'\x89\x41\x08' b'\xC6\x01\x03' b'\x5E\x5F')
    return (b'\x48\xB8' + q(data) + b'\x80\x38\x01' + b'\x75' + bytes([len(body)]) + body
            + b'\x48\xB8' + q(base + target) + b'\xFF\xE0')


def call_live(game, fn, edi, say, rsi=None, edx=0, payload=b'', absolute=False):
    """Run game function eboot+fn(edi, rsi, edx) once on the game's main loop thread (between two frames).
    rsi=None passes a pointer to `payload` (copied into the game's memory). Returns eax."""
    p, base, g = game.p, game.base, game.g
    pad = p.read(base + CAVE, 0x80)
    if any(pad) and not pad.startswith(b'\x48\xB8'):       # empty, or our own cave from an earlier try
        raise OSError('the code padding at 0x18D4280 holds something else; not touching it')
    data = p.alloc(0x1000)
    if not data:
        raise OSError('no memory in the game')
    arg = data + 0x30 if rsi is None else rsi
    p.write(data, struct.pack('<BxxxIIxxxxQQI', 0, edi & 0xFFFFFFFF, 0, fn if absolute else base + fn, arg, edx)
            + b'\0' * 12 + payload)
    state = 0
    for site_off, target in SITES:
        site = base + site_off
        orig = p.read(site, 5)
        if orig[0] != 0xE8 or site + 5 + struct.unpack('<i', orig[1:])[0] != base + target:
            say(f'  site {site_off:#x} is not "call {target:#x}" ({orig.hex()}); skipped')
            continue
        g['patch_code'](p, base + CAVE, _cave(data, base, target))
        g['patch_code'](p, site, b'\xE8' + struct.pack('<i', base + CAVE - (site + 5)))
        p.write(data, b'\x01')                                         # arm
        t0 = time.time()
        while time.time() - t0 < 10:
            state = p.read(data, 1)[0]
            if state == 3:
                break
            time.sleep(0.02)
        if state == 1:
            p.write(data, b'\x00')                                     # disarm before unhooking
        g['patch_code'](p, site, orig)                                 # hook out either way
        if state == 3:
            break
        say(f'  {site_off:#x} did not run in 10 s (state {state})')
    if state != 3:
        raise OSError(f'no hook site ran the call (state {state}); hooks removed')
    return p.u(data + 8, 'I')


def add_live(game, index, rec, say):
    res = call_live(game, ADD_PLAYER, index, say, payload=rec)
    say(f'  add-player returned {res:#x}' + (' (FAILED: -1)' if res == 0xFFFFFFFF else ''))
    return res


SET_DEFINITION = 0x66AE90    # (player handle, &definition): resets then copies into players[i]+0x1660 (0x104F3A0) | 56578, unverified
CHAR_DATA = (0x850, 0x1660)  # players[i] character data: +0x850.. class/race/gender bytes, +0x85C definition hash,
                             # +0xE48 gear (0x912240 builds the +0x1660 definition from this range)


# From here on it is a block of the player's card as it came (56578: 0x54DFF0 copies it whole): numbers, no pointers. A stat, {u8 stat, u32 value at +4},
# looks like one: left out as such, bots with a configuration of their own had no armour, recovery or agility, and guns without Attack (27 Dec).
CARD_BLOCK = 0xC58

# The equipment list in a player's character data: 20 entries of 64 bytes, laid out as in the peer card (tools/item_manager/dress_guardian.py): the item's
# instance, then content index, weapon object and model (u16 each at +8, +0xA, +0xC), and six dyes at +0x28. Read in a match on 56578
# without the emulator, 27 Dec: the player's three guns stood in entries 6, 7 and 8 with the numbers of the item table.
GEAR_AT, GEAR_ENTRY, DYES_AT, DYES = 0xE40, 64, 0x28, 6
# Beside it, for each of the three guns, its perks (16 u16, 256: none) and its stats (16 of {u8 stat, u32 value at +4}, stat 0xFF: none), as in the peer view
# (d1-responder, INSPECT_WEAPON_PERKS and INSPECT_WEAPON_STATS, 0xC28 further on here). Read in the same match: all 13 stats of each of the
# player's three guns were the item table's, but Attack, which is the level's. Without them a gun had three rounds.
PERKS_AT, STATS_AT, NO_PERK, ATTACK = 0x1400, 0x14E0, 256, 11
ITEMS = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'ps4', 'fixtures', '56578', 'items'))
NOTHING, NO_NAME = 0xFFFF, 0x811C9DC5
_ITEMS, _WORN = {}, {}


def _read_items():
    """Fill _ITEMS (the guns, see item) and _WORN (armour and shaders, see piece) from the project's item tables. Without the tables both stay empty."""
    def pairs(table):
        with open(os.path.join(ITEMS, table), encoding='utf-8') as lines:
            rows = [line.split() for line in lines]
        return {int(f[0]): [tuple(map(int, d.split(':'))) for d in f[1].split(',')] for f in rows if len(f) == 2 and f[0].isdigit() and f[1] != '-'}
    try:
        dyes, locked, stats = pairs('item-default-dyes.tsv'), pairs('item-locked-dyes.tsv'), pairs('weapon-base-stats.tsv')
        with open(os.path.join(ITEMS, 'item-art-arrangement.tsv'), encoding='utf-8') as lines:
            rows = [f for f in (line.rstrip('\n').split('\t') for line in lines) if len(f) == 9 and f[0].isdigit()]
    except OSError:
        return
    for f in rows:
        n, cls, model, entry, weapon = (int(f[k]) for k in (0, 3, 4, 5, 8))
        if entry in (6, 7, 8) and cls == 0 and weapon != NOTHING:                          # (a gun is the same for every class)
            _ITEMS[int(f[1], 16)] = (entry, n, weapon, model, dyes.get(n, []), stats.get(n, []))
        elif entry in looks.PLACES or entry == SHADER:
            _WORN.setdefault(int(f[1], 16), (entry, n, {}, dyes.get(n, []), locked.get(n, [])))[2][cls] = model


def item(hash_):
    """(entry, content index, weapon object, model, [(channel, dye)], [(stat, value)]) of a gun, from the project's item tables; None when it
    is not in them."""
    if not _ITEMS:
        _read_items()
    return _ITEMS.get(hash_)


def piece(hash_):
    """(entry, content index, {class: model}, [(channel, dye)], [(channel, dye) no shader changes]) of a piece of armour or a shader, or None."""
    if not _WORN:
        _read_items()
    return _WORN.get(hash_)


def write_dyes(blob, at, dyes):
    """The six dyes of the entry that begins at `at`; a channel 0xFF is none."""
    for k in range(DYES):
        channel, dye = dyes[k] if k < len(dyes) else (0xFF, NOTHING)
        struct.pack_into('<BBH', blob, at + DYES_AT + 4 * k, channel, 0, dye)


def arm(blob, start, guns):
    """Put these guns (item hashes) into character data that begins at the record's +start, with their own stats, the Attack of the gun that was
    there and no perks (those were that gun's). How many went in."""
    done = 0
    for hash_ in guns or ():
        it = item(hash_)
        if it is None:
            continue
        entry, content, weapon, model, dyes, stats = it
        at = GEAR_AT - start + GEAR_ENTRY * entry
        struct.pack_into('<HHH', blob, at + 8, content, weapon, model)
        write_dyes(blob, at, dyes)
        struct.pack_into('<16H', blob, PERKS_AT - start + 32 * (entry - 6), *[NO_PERK] * 16)
        table = STATS_AT - start + 128 * (entry - 6)
        was = {blob[table + 8 * k]: struct.unpack_from('<I', blob, table + 8 * k + 4)[0] for k in range(16)}
        for k in range(16):
            stat, value = stats[k] if k < len(stats) else (0xFF, 0)
            struct.pack_into('<BxxxI', blob, table + 8 * k, stat, was.get(stat, value) if stat == ATTACK else value)
        done += 1
    return done


# Armour. What follows was read in the code of 56578 and in the item tables. In the game five bots, all Titans, wore what it gave them (28 Dec).
# - The entries: 1 helmet, 2 arms, 3 chest, 4 legs, 5 class item, 13 shader. The table's column equip_slot is the item definition's own byte for it, and
#   every item with a name that has one of these numbers is of that kind.
# - The character data begins with class, gender and race, a byte each (0x54DFF0 copies them there from the peer view's +0xA, +9 and +8). The class is the
#   number the item table has in its column class: 0x54DFF0 looks a piece's model up with it (0x28A330).
# - A body does not get its armour from the list alone. 0x912240 hands the character data to 0x910E40, and that takes of an entry the six dyes and the
#   name and number at +0x20, but the model from a second table beside the list: 32 bytes for each entry, the first of eight u32 that is not -1
#   (0x90FF60). 0x54DFF0 fills that table when a card comes in, with 0x54F840. So a piece needs both, and MODEL_NAMES below asks the game for the second.
#   (Up to seven parts of a gun come from this table too, 0x9109B0. `arm` does not write it, so their guns may still have the parts of yours.)
# - A shader is nothing a body looks at: what armour is coloured with are the dyes of its own entry, on the channels 0, 1 and 2 that all armour and all
#   shaders have. The servers put a worn shader's dyes there, but not on a piece's locked ones (d1-responder, dye_armour_with_shader), and so do we.
SHADER = 13
CLASS_AT = 0x850                     # and gender right after it
MODELS_AT, MODELS_ENTRY = 0x9C8, 32
CARD_GEAR_AT = 0x218                 # where the same list is in a card, the peer view 0x808017FD (dress_guardian.py, PEER_LIST)
EXTRA_AT, EXTRA = 0x0E, 8            # an entry's further models, which take the place of its own (ornaments): u16 each, NOTHING is none
NAMED_AT = 0x20                      # an entry's name and number (u32 each); empty is NO_NAME and 0, as the game's own constructor (0x1017C00) has it


def colours(own, locked, shader):
    """A piece's dyes under a shader: the shader's take the place of its own and join them, a locked one stays."""
    over = {channel: dye for channel, dye in shader if channel not in dict(locked)}
    return ([(channel, over.pop(channel, dye)) for channel, dye in own] + list(over.items()))[:DYES]


def worn(blob, start):
    """The look (looks.py) somebody has in character data that begins at the record's +start; None for what the tables do not know."""
    piece(0)
    known = {it[:2]: hash_ for hash_, it in _WORN.items()}
    at = lambda entry: known.get((entry, struct.unpack_from('<H', blob, GEAR_AT - start + GEAR_ENTRY * entry + 8)[0]))
    return tuple(at(entry) for entry in looks.PLACES), at(SHADER)


def clothes(look, cls):
    """A look (looks.py) as entries of an equipment list: [(entry, content index, model, dyes)], the armour in its shader's colours, then the shader."""
    pieces, shader = look
    over = piece(shader)[3] if piece(shader) else []
    out = [(entry, content, model[cls], colours(dyes, locked, over)) for entry, content, model, dyes, locked in filter(None, map(piece, pieces))
           if model.get(cls, NOTHING) != NOTHING]
    return out + [(SHADER, piece(shader)[1] if over else NOTHING, NOTHING, over)]


def put_on(data, gear_at, entries):
    """Write entries (clothes) into the equipment list that begins at `gear_at`: that of a character's data, or of a card (CARD_GEAR_AT). Every item
    instance stays, and so does the weapon object at +0xA, which is for guns, the Ghost and the vehicle."""
    for entry, content, model, dyes in entries:
        at = gear_at + GEAR_ENTRY * entry
        struct.pack_into('<H', data, at + 8, content)
        struct.pack_into(f'<{1 + EXTRA}H', data, at + EXTRA_AT - 2, model, *[NOTHING] * EXTRA)
        struct.pack_into('<II', data, at + NAMED_AT, NO_NAME, 0)
        write_dyes(data, at, dyes)


def wear(blob, start, look, cls, models):
    """Put a look into character data that begins at the record's +start: into the list, and into the table a body's models come from. `models`: {model:
    its 32 bytes for that table}; a piece whose model is not among them stays the one that was there. How many went in."""
    *armour, shader = clothes(look, cls)
    armour = [one for one in armour if one[2] in models]
    if armour:
        put_on(blob, GEAR_AT - start, armour + [shader])
    for entry, _, model, _ in armour:
        at = MODELS_AT - start + MODELS_ENTRY * entry
        blob[at:at + MODELS_ENTRY] = models[model]
    return len(armour)


# From a model's number to what the second table holds, by the game's own functions (56578, read in the code): READY() says whether its investment tables
# are loaded, TABLES() where, ARRANGEMENT(tables, model) finds the model's record (0: there is none), and MODEL_NAMES(tables, gender, record, object, is it
# a gun, its perks, further models, out) writes the eight u32. Object 0xFFFF is none: it would only add parts after the first, which armour does not use.
# This way the item's own definition need not be loaded, which the game does only for what the players around you wear.
READY, TABLES, ARRANGEMENT, MODEL_NAMES = 0x549510, 0x5494C0, 0x54C5B0, 0x54F840


def models_code(base, models, gender, out):
    """The function we have the game run: MODEL_NAMES for each of the models, 32 bytes each from `out` on."""
    q = lambda v: struct.pack('<Q', v)
    call = lambda fn: b'\x48\xB8' + q(base + fn) + b'\xFF\xD0'                                  # mov rax, fn; call rax
    body = call(TABLES) + b'\x48\x89\xC3'                                                       # mov rbx, rax
    for k, model in enumerate(models):
        one = (b'\x48\x89\xC2' b'\x48\x89\xDF' b'\xBE' + struct.pack('<I', gender)             # mov rdx, rax; mov rdi, rbx; mov esi, gender
               + b'\xB9\xFF\xFF\0\0' b'\x45\x31\xC0' b'\x45\x31\xC9'                            # mov ecx, 0xFFFF; xor r8d, r8d; xor r9d, r9d
               + b'\x48\xC7\x04\x24\0\0\0\0'                                                    # mov qword [rsp], 0
               + b'\x48\xB8' + q(out + MODELS_ENTRY * k) + b'\x48\x89\x44\x24\x08' + call(MODEL_NAMES))      # mov rax, out; mov [rsp+8], rax
        body += (b'\x48\x89\xDF' b'\xBE' + struct.pack('<I', model) + call(ARRANGEMENT)          # mov rdi, rbx; mov esi, model
                 + b'\x48\x85\xC0' b'\x74' + bytes([len(one)]) + one)                            # test rax, rax; jz past it
    return (b'\x55\x48\x89\xE5\x53\x48\x83\xEC\x18' + call(READY)                              # push rbp; mov rbp, rsp; push rbx; sub rsp, 0x18
            + b'\x84\xC0' b'\x0F\x84' + struct.pack('<I', len(body)) + body                      # test al, al; jz past it all
            + b'\x31\xC0\x48\x83\xC4\x18\x5B\x5D\xC3')                                          # xor eax, eax; add rsp, 0x18; pop rbx; pop rbp; ret


def find_models(game, models, gender, say):
    """{model: its 32 bytes for the second table}, from the game itself; without those it has nothing for."""
    p, models = game.p, sorted(set(models))
    if not models:
        return {}
    code, out = p.alloc(0x1000, code=True), p.alloc(0x1000)
    if not code or not out:
        raise OSError('no memory in the game')
    p.write(out, b'\xFF' * MODELS_ENTRY * len(models))
    p.write(code, models_code(game.base, models, gender, out))
    call_live(game, code, 0, say, rsi=0, absolute=True)
    got = p.read(out, MODELS_ENTRY * len(models))
    found = {model: got[MODELS_ENTRY * k:][:MODELS_ENTRY] for k, model in enumerate(models)}
    return {model: names for model, names in found.items() if names[:4] != b'\xFF' * 4}


def dress_up(game, blob, start, index, say):
    """Their own armour for player `index`, into the copy of your character data that begins at the record's +start. How many pieces: 0 for somebody
    nobody knows, a class without pools, without the item tables, or when the game has no models for us; then nothing has changed."""
    if os.environ.get('CB_PEOPLE_LOOKS', '1') != '1' or not game.p.read(player0(game) + HAS_CHARACTER, 1)[0] & 2:
        return 0
    cls, gender = game.p.read(player0(game) + CLASS_AT, 2)          # (not from the copy: dress takes some of its words for pointers)
    look = looks.outfits(people.seated(), cls, [worn(blob, start)]).get(index)
    mine = [model for entry, _, model, _ in clothes(look, cls) if entry != SHADER] if look else []
    try:
        models = find_models(game, mine, gender, say)
    except OSError as exc:
        say(f'  no armour of their own: {exc}')
        return 0
    return wear(blob, start, look, cls, models) if look else 0


# The game's own way from a gear list to a body's guns (56578, read in the code at 0x9116DB..0x91171D): 0x912240(player handle, &configuration) reads
# the player's character data and answers 1; what it made then goes into the player's +0x1660, and a body is armed from there. It leaves the gear
# out when bit 1 of the player's +0x613 is not set, and a bot's is not. So the bit is set, but only while the function runs, on the game's own thread:
# set from out here it stood for a tick or two, and the game empties the character of whoever has it and no card (class 0xFF, no level in the
# name's box). Two of fifteen bots in the Tower had none, 27 Dec.
BUILD_CONFIGURATION, CONFIGURATION, HAS_CHARACTER = 0x912240, 0x1098, 0x613
# f(_, args), args: {u64 first, u64 second, u64 -, u64 where the byte with the bit is, u64 function, u8 its answer, u8 the byte as it was}
WITH_CHARACTER = (b'\x53\x48\x89\xF3'                                          # push rbx; mov rbx, rsi
                  b'\x48\x8B\x43\x18\x8A\x08\x88\x4B\x29\x80\x08\x02'            # mov rax, [rbx+0x18]; mov cl, [rax]; mov [rbx+0x29], cl; or byte [rax], 2
                  b'\x8B\x3B\x48\x8B\x73\x08\xFF\x53\x20\x88\x43\x28'            # mov edi, [rbx]; mov rsi, [rbx+8]; call [rbx+0x20]; mov [rbx+0x28], al
                  b'\x48\x8B\x4B\x18\x8A\x53\x29\x88\x11'                        # mov rcx, [rbx+0x18]; mov dl, [rbx+0x29]; mov [rcx], dl
                  b'\x0F\xB6\xC0\x5B\xC3')                                       # movzx eax, al; pop rbx; ret
WITH_ARGS = 0x1800                   # where they go, behind the configuration


def build_own(game, index, say):
    """A configuration made from the bot's own character data. Its address in the game, or None: the game would not make one."""
    p = game.p
    r0 = player0(game)
    r1 = r0 + index * STRIDE
    at = p.alloc(0x2000)
    if not at:
        return None
    p.write(at, p.read(r0 + 0x1660, CONFIGURATION))          # (a whole one to begin with: the game resets it before it fills it)
    code = p.alloc(0x1000, code=True)
    if not code:
        return None
    p.write(code, WITH_CHARACTER)
    p.write(at + WITH_ARGS, struct.pack('<5Q', p.u(r1, 'H') << 16 | index, at, 0, r1 + HAS_CHARACTER, game.base + BUILD_CONFIGURATION) + bytes(8))
    made = call_live(game, code, 0, say, rsi=at + WITH_ARGS, absolute=True) & 0xFF
    return at if made == 1 and p.u(at, 'I') == p.u(r0 + 0x1660, 'I') else None


def dress(game, index, say):
    """Give players[index] player 0's character: copy the character data range (process paused while copying),
    then the game's own set-definition call on the main thread."""
    p, base = game.p, game.base
    r0 = player0(game)
    r1 = r0 + index * STRIDE
    lo, hi = CHAR_DATA
    blob = bytearray(p.read(r0 + lo, hi - lo))
    mine = p.read(r1 + lo, hi - lo)
    kept = 0
    for o in range(0, CARD_BLOCK - lo - 7, 8):       # anything that looks like a pointer stays the bot's own
        v = struct.unpack_from('<Q', blob, o)[0]
        if 0x10000 <= v < 0x800000000000 and v >> 32:
            blob[o:o + 8] = mine[o:o + 8]
            kept += 1
    name = people.seated().get(index)
    guns = arm(blob, lo, people.loadout(name)) if name and os.environ.get('CB_PEOPLE_GUNS', '1') == '1' else 0
    pieces = dress_up(game, blob, lo, index, say) if name else 0
    with p.frozen():
        p.write(r1 + lo, bytes(blob))
    say(f'  copied player 0 character data (+{lo:#x}..+{hi:#x}) to player {index} ({kept} pointer-like words left alone)')
    own = build_own(game, index, say) if guns or pieces else None
    if guns or pieces:
        say(f'  {name}: ' + (f'{guns} guns and {pieces} pieces of armour of their own' if own else 'the game made no configuration of their own: they carry and wear yours'))
    res = call_live(game, SET_DEFINITION, index, say, rsi=own or r0 + 0x1660)
    say(f'  set-definition ran; player {index} definition now {p.u(r1 + 0x1660, "Q"):#018x}')
    return res


# ---------------------------------------------------------------------------------------------------------------
# Body for a non-local player. The per-tick spawn (0x412800, called from the players update 0x914A80) only builds
# the LOCAL player's biped: its first gate 0x918960 is "identity == local" (0x412A67 je 0x414CC0). A remote
# player's biped normally comes over the network from his own console. So we run the local path's construction
# steps ourselves for player 1 (0x4139E0..0x413BA8 and 0x4145DF..0x41460F, same calls, same order):
#   def = 0x66AE60(h) (+0x1660, must not be -1); descriptor {..., +0x18 0x800, +0x20 0x10}; 0x308CA0(desc, def hash);
#   scope 0x24C4F0(g,1); params = 0x100FD30(desc); component [0x1975088]/[0x1975070] +0xC = 0x301C80(net entry);
#   0x308960(params, transform); component [0x19B1BE8]/[0x19B1BE0] team entry via 0x309360 + 0x26C2210/4;
#   component [0x191AE38]/[0x191AE18] +0xD = 1; biped = 0x32DBF0(params); obj = 0x6ED9F0(biped); 0x24C560(g);
#   attach 0x9139F0(player, obj).   Source: the lab's spawn/build.py (keystone; not in this repository), 26 eboot-relative fixups.
SPAWN_CODE = bytes.fromhex('554889e55341544155415641574883ec084989f741c78770010000ffffffff418bbf6001000048b860ae660000005a5affd04885c00f84ab0200008338ff0f84a20200004989c5498d9f0008000048c743280000000048c7430800000000c74310ffffffff48c7030000000048c743201000000048c74318000800004889df418b750048b8a08c300000005a5affd084c00f844f020000498d3fbe0100000048b8f0c4240000005a5affd04889df48b830fd000100005a5affd04989c64889df48b88850970100005a5a488b008b3048b87050970100005a5a488b008b1048b8d090300000005a5affd04885c074504989c448b880ea730200005a5a488b00488b4008410fb78f600100004869c9f02a00008b7c080481e7ff1f000048b88095680200005a5a0faf78104803780848b8801c300000005a5affd0418944240c4c89f7498db74001000048b86089300000005a5affd04889df48b8e81b9b0100005a5a488b008b3048b8e01b9b0100005a5a488b008b1048b8d090300000005a5affd04885c074634989c448b8f01b9b0100005a5a488b008b10498b4c2410498d74241048ffc14889df48b86093300000005a5affd0498d442418490344241848b910226c0200005a5a8b11498b4c24108954c808490fbe550948be14226c0200005a5a8b14968954c80c4889df48b838ae910100005a5a488b008b3048b818ae910100005a5a488b008b1048b8d090300000005a5affd04885c07404c6400d014c89f748b8f0db320000005a5affd04189877001000083f8ff0f849800000089c748b8f0d96e0000005a5affd041898774010000498d3f48b860c5240000005a5affd0418bbf60010000418bb77401000048b8f039910000005a5affd0418bbf7001000048b8009e220000005a5affd083f8ff743925ff1f000048b9f097680200005a5a0faf4110488b79084863492848234c07084801c74829cf4989bf7801000048b8b0ef210000005a5affd0418b8770010000eb14498d3f48b860c5240000005a5affd0b8ffffffff4883c408415f415e415d415c5b5dc3')


BODY_TEAM = {}          # player index -> team slot for its body (see spawn_body)
BODY_TEAM_FN = None     # or a function index -> slot


_LAST_XF = None


def spawn_body(game, index, say, offset=(3.0, 0.0), at=None):
    p, base = game.p, game.base
    code = bytearray(SPAWN_CODE)
    # 15:10: comp B ("team entry") takes its team hash from [0x26C2214 + 4 * def byte +9]; every player shares one
    # definition, so every body got your team. BODY_TEAM[index] (0..4) picks the table slot instead:
    # movsx rdx, byte [r13+9] (49 0F BE 55 09) -> mov edx, imm32 (BA xx 00 00 00), same length.
    team = BODY_TEAM.get(index)
    if team is None and BODY_TEAM_FN:
        team = BODY_TEAM_FN(index)
    if team is not None:
        k = code.find(bytes.fromhex('490fbe5509'))
        code[k:k + 5] = b'\xBA' + struct.pack('<I', team)
        say(f'  spawn_body: player {index} body team slot {team}')
    for i in range(len(code) - 7):
        if code[i + 6:i + 8] == b'\x5a\x5a':
            code[i:i + 8] = struct.pack('<Q', base + (struct.unpack_from('<Q', code, i)[0] & 0xFFFFFFFFFFFF))
    fn = p.alloc(0x1000, code=True)
    data = p.alloc(0x2000)   # descriptor at +0x800 (21:12: at +0x40 it overran +0x160)
    if not fn or not data:
        raise OSError('no memory in the game')
    p.write(fn, bytes(code))
    r0 = player0(game)
    r1 = r0 + index * STRIDE
    handle = (p.u(r1, 'H') << 16) | index
    # where: player 0's transform (rotation +0xD0, position +0xE0), 3 m along x
    # 15:55: while YOU are dead your body is gone and this failed ('stale object handle'): use anyone's body
    unit = None
    for src in [0] + [k for k in range(1, 12) if k != index]:
        try:
            unit = goto._object(p, base, p.u(r0 + src * STRIDE + 0x644, 'I'))
            break
        except OSError:
            continue
    global _LAST_XF
    if unit is None:
        # 22:20: you were dead and the start spread had dropped every bot: nothing to copy. Reuse the last
        # transform we read (rotation + the word at +0x1C), moved to the spot.
        if _LAST_XF is None or at is None:
            raise OSError('no body anywhere to take a transform from')
        xf = bytearray(_LAST_XF)
        say('  no living body: using the last transform seen')
    else:
        th = p.u(unit + 0x2C, 'I')
        T = p.u(base + goto.TRANSFORM_BASE, 'Q') + (th & 0x1FFF) * p.u(base + goto.TRANSFORM_STRIDE, 'I')
        xf = bytearray(p.read(T + 0xD0, 0x20))
        _LAST_XF = bytes(xf)
    x, y, z = struct.unpack_from('<3f', xf, 0x10)
    # +0.6 m: at your height a body on rising ground starts inside it and falls through the map (03:00 run: players
    # 1 and 3 dropped to z -19.75 and lost their bodies); from 0.6 m up it just drops onto the floor
    if at is not None:                     # absolute spot (x, y, z of a floor point)
        x, y, z = at
        offset = (0.0, 0.0)
    struct.pack_into('<3f', xf, 0x10, x + offset[0], y + offset[1], z + 0.6)
    p.write(data + 0x140, bytes(xf))
    p.write(data + 0x160, struct.pack('<I', handle))
    # 01:35 (13 Dec): a player slot the game never added has a bare index for a handle (0x6, no salt in the high half).
    # Building a body for it fails (biped 0xffffffff) every 10 s, and the runs that did it crashed the game at 0x7D6737 /
    # 0x8293A0 as every body dropped (brainsrun 00:49:30, 01:00:17). Refuse it.
    if handle >> 16 == 0 or handle == 0xFFFFFFFF:
        say(f'  not building player {index}: handle {handle:#x} is not a live player handle')
        return None
    say(f'  building player {index} (handle {handle:#x}) a body ' + (f'at {[round(v, 1) for v in at]}' if at is not None else f'at offset {offset} from you'))
    res = call_live(game, fn, 0, say, rsi=data, absolute=True)
    obj = p.u(data + 0x174, 'I')
    if p.u(data + 0x160, 'I') != handle:
        say(f'  WARNING: the player handle in the call data changed to {p.u(data + 0x160, "I"):#x} during the build')
    # read-only snapshot right after the build (the game died ~1 s later at 21:02): ownership links of players 0-2
    snap = {'data_170': p.read(data + 0x160, 0x20).hex()}
    try:
        netp = base + 0x2689580
        nb, ns = p.u(netp + 8, 'Q'), p.u(netp + 0x10, 'I')
        snap['net_table_2689600'] = p.read(p.u(base + 0x2689600, 'Q'), 0xB0).hex()
        for i in range(3):
            r = r0 + i * STRIDE
            snap[f'p{i}_000'] = p.read(r, 0x40).hex()
            snap[f'p{i}_600'] = p.read(r + 0x600, 0x70).hex()
            nh = p.u(r + 4, 'I')
            snap[f'p{i}_net'] = p.read(nb + (nh & 0x1FFF) * ns, 0x60).hex()
        bt = p.u(base + 0x2692228, 'Q') + (res & 0x1FFF) * p.u(base + 0x2692230, 'I')
        snap['biped_T_00'] = p.read(bt, 0x100).hex()
    except OSError as exc:
        snap['error'] = str(exc)
    import json, os
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'spawn-snapshot.json'), 'w') as f:
        json.dump(snap, f, indent=1)
    say(f'  biped {res:#x}' + (' (FAILED)' if res == 0xFFFFFFFF else f', object {obj:#x}, attached to player {index}'))
    pe = p.u(data + 0x178, 'Q')
    if pe:
        say(f'  physics woken (0x21EFB0): entry {pe:#x} +0x220 = {p.read(pe + 0x220, 4).hex()}')
    return res


def add_bot(game, say, index=None, at=None):
    """Add one bot player with a body (the guardian flow): add -> dress -> body. Returns its index."""
    import math
    st = players(game)
    used = int(st['bits'], 16)
    if index is None:
        index = next((i for i in range(1, SEATS) if not used >> i & 1), None)
    if index is None or not 0 < index <= MOST:
        raise OSError(f'no more than {MOST} bots: the game does not stand more players')
    yourprompts.install(game, say)
    rec, src, _ = build_record(game, salt=index)
    if add_live(game, index, rec, say) == 0xFFFFFFFF:      # (and nobody to dress: that would write past the players' table)
        raise OSError('the game has no room for another player')
    dress(game, index, say)
    ang = index * 2.4
    # players 1-2: the ring offset (both landed on open floor); 3+: offsets from you that bots walked across
    # in the 02:35 brains run (player 3 at the ring offset (3.3, 2.4) sat inside geometry and never moved)
    # (player 3's first two spots kept losing the body; (-2.2, -4.6) is where bots stood in the 03:39 brains run)
    open_floor = [(-2.2, -4.6), (4.4, -1.8), (-3.8, -1.2), (3.1, -5.1), (5.5, -0.4), (0.8, -5.4), (-2.8, -2.1), (4.1, -2.7)]
    off = (3.0 * math.cos(ang) + index * 0.5, 3.0 * math.sin(ang)) if index < 3 else open_floor[(index - 3) % len(open_floor)]
    spawn_body(game, index, say, offset=off, at=at)   # at: a spawn point (22:05: start spread out, no drop/rebuild)
    return index


# where dead bots come back (offsets from player 0 that bots were seen standing on)
RESPAWN_OFFSETS = [(-1.7, 2.0), (1.3, -3.0), (-2.2, -4.6), (4.4, -1.8), (-3.8, -1.2), (3.1, -5.1), (5.5, -0.4), (0.8, -5.4)]

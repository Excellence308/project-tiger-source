# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the full-gear variant of the shared Guardian a picked mission runs on (build 56578).

    python -I d1-mission-gear.py [--fixtures DIR] [--out DIR] [--check]

A picked mission ("Missions and Strikes") runs with the player store off, on the tutorial fixtures: the
Guardian that has not finished A Guardian Rises, armed from sign-in with the Khvostov grant. Its gear is
the tutorial's armour, Ghost and class item plus the Khvostov: no special, no heavy, no artifact equipped.

This writes the same Guardian with a full set, reading ps4/fixtures/56578/characters and writing to
--out (default: the same folder, so the result is committed beside its sources):

  grants/profile-mission-gear-th.bin   grants/profile-tutorial-th.bin (every progress flag, the completion
                                       record, the Khvostov as primary) with ONLY: the special and heavy
                                       item slots and their equipped entries from the geared profile, the
                                       tutorial's artifact equipped, those three slots' padlocks open
  inventory-mission-gear/              inventory-tutorial/ plus the geared inventory's Special and Heavy
                                       weapons, renumbered 0xD1..030B and 0xD1..030C (the server keys each
                                       served element by its position, d1-inventory-renumber.py)
  roster-mission-gear/                 roster-def1200-helm-saint14/ (the cards after the Khvostov pickup)
                                       with the geared card's special and heavy weapon entries (same SOIDs
                                       as the inventory)

Only the geared fixtures' item ids, levels and entries are used: nothing is typed in. The Light stays the
tutorial fixtures' 385 (the profile override and both card kinds): this gear sums to 207, which would make the
Guardian weaker in late missions than it was without the set. Every edited object goes
through the client's codec (d1-oracle object): decode, edit, encode (must report IDENTICAL), decode again.

Needs d1-oracle (D1_ORACLE, else D1_SERVER_BIN, else the lab workspace's build) and the 56578 executable
(D1_EBOOT). --check builds into a temporary folder and compares with --out instead of writing.
"""
import argparse
import os
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import d1paths  # sibling: local paths from D1_ROOT or paths.json

PEER, ITEM, PROFILE = 0x808017FD, 0x80801732, 0x80801743
SLOT0, SLOT_STRIDE = 0x38, 32          # profile item slots: u16 content, u64 instance at +8
EQUIPPED, EQUIPPED_COUNT = 0x2B80, 20  # u64 instances
PEER_WEAPON_BYTES = 14                 # soid + content index and the fields up to the first stat
SOID_BASE = 0xD100000000000301
# The geared profile's bucket positions of the weapon slots (item slot index) and equipped indexes, verified
# against the geared and tutorial profiles below rather than assumed: see weapon_rows().
WEAPONS = (('Special Weapons', 7), ('Heavy Weapons', 8))
ARTIFACT_EQUIP = 16
# Completion subs of the character screen's padlocks (flags 2504, 2502, 4998; notes/ps4-56578-blockers-2026-10-26.md):
# special, heavy, artifact. 2 = completed. The player store opens a held weapon's slot itself; this Guardian has no store.
COMPLETIONS, SLOT_SUBS = 0x53C0, (616, 614, 1182)


def oracle_path():
    if os.environ.get('D1_ORACLE'):
        return os.environ['D1_ORACLE']
    exe = '.exe' if os.name == 'nt' else ''
    if d1paths.is_set('server_bin'):
        return str(Path(d1paths.server_bin()) / f'd1-oracle{exe}')
    return str(Path(d1paths.workspace()) / 'd1-server' / 'target' / 'release' / f'd1-oracle{exe}')


def run(*args):
    r = subprocess.run([oracle_path(), *map(str, args)], capture_output=True, text=True, timeout=600)
    if r.returncode:
        sys.exit(f'd1-oracle {" ".join(map(str, args))} failed: {r.stdout[-400:]} {r.stderr[-400:]}')
    return r


def decode(path, tag):
    with tempfile.TemporaryDirectory() as t:
        obj = Path(t) / 'o.obj'
        run('object', '--tag', hex(tag), '--decode-file', path, '--out-obj', obj)
        return bytearray(obj.read_bytes())


def encode(obj, tag, out):
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as t:
        f = Path(t) / 'o.obj'
        f.write_bytes(bytes(obj))
        r = run('object', '--tag', hex(tag), '--obj-file', f, '--out', out)
    if 'IDENTICAL' not in r.stdout:
        sys.exit(f'{out}: the client encoder did not round-trip: {r.stdout[-300:]}')
    if decode(out, tag) != obj:
        sys.exit(f'{out}: re-decoded object differs from the edited object')


def u64(b, at):
    return struct.unpack_from('<Q', b, at)[0]


# --- the build ------------------------------------------------------------------------------------------------

def slot_of(profile, soid):
    """The item slot index holding `soid`, or None."""
    for k in range(340):
        if u64(profile, SLOT0 + SLOT_STRIDE * k + 8) == soid:
            return k
    return None


def generate(fx, out):
    """Generate only into a fresh staging directory."""
    ch = fx / 'characters'
    inv_t, inv_g = ch / 'inventory-tutorial', ch / 'inventory'
    out_inv, out_ros = out / 'inventory-mission-gear', out / 'roster-mission-gear'
    # Inventory: the tutorial's ten elements as they are, then the geared Special and Heavy, renumbered.
    tutorial_files = sorted(p for p in inv_t.glob('*.bin'))
    out_inv.mkdir(parents=True)
    for p in tutorial_files:
        shutil.copyfile(p, out_inv / p.name)
    new_soid = {}
    for i, (bucket, _) in enumerate(WEAPONS):
        src = next(p for p in inv_g.glob('*.bin') if p.stem.split('-', 1)[1] == bucket)
        element = decode(src, ITEM)
        old = u64(element, 0)
        soid = SOID_BASE + len(tutorial_files) + i
        struct.pack_into('<Q', element, 0, soid)
        encode(element, ITEM, out_inv / f'{len(tutorial_files) + i:02d}-{bucket}.bin')
        new_soid[bucket] = (old, soid)
    # Profile: the tutorial's after-pickup profile, plus the two weapons and the artifact.
    geared = decode(ch / 'profile-geared-385-director-c.bin', PROFILE)
    prof = decode(ch / 'grants' / 'profile-tutorial-th.bin', PROFILE)
    for bucket, equip in WEAPONS:
        old, soid = new_soid[bucket]
        k = slot_of(geared, old)
        if k is None or u64(geared, EQUIPPED + 8 * equip) != old:
            sys.exit(f'the geared profile does not hold {bucket} ({old:#x}) at equip index {equip}')
        if u64(prof, SLOT0 + SLOT_STRIDE * k + 8) != 0 or u64(prof, EQUIPPED + 8 * equip) != 0:
            sys.exit(f'the tutorial profile already uses slot {k} or equip index {equip}')
        row = bytearray(geared[SLOT0 + SLOT_STRIDE * k:SLOT0 + SLOT_STRIDE * (k + 1)])
        struct.pack_into('<Q', row, 8, soid)
        prof[SLOT0 + SLOT_STRIDE * k:SLOT0 + SLOT_STRIDE * (k + 1)] = row
        struct.pack_into('<Q', prof, EQUIPPED + 8 * equip, soid)
    artifact_file = next(p for p in tutorial_files if p.stem.split('-', 1)[1] == 'Artifacts')
    artifact = u64(decode(artifact_file, ITEM), 0)
    if u64(prof, EQUIPPED + 8 * ARTIFACT_EQUIP) != 0:
        sys.exit('the tutorial profile already wears an artifact')
    struct.pack_into('<Q', prof, EQUIPPED + 8 * ARTIFACT_EQUIP, artifact)
    for sub in SLOT_SUBS:
        prof[COMPLETIONS + sub] = 2
    encode(prof, PROFILE, out / 'grants' / 'profile-mission-gear-th.bin')
    # Cards: the after-pickup cards with the two weapon entries.
    src_ros = ch / 'roster-def1200-helm-saint14'
    geared_card = decode(ch / 'rosters-f0-geared' / 'f0t1-d100000000000501.bin', PEER)
    out_ros.mkdir(parents=True)
    for p in src_ros.glob('*.bin'):
        if not p.name.startswith('f0t1-'):
            shutil.copyfile(p, out_ros / p.name)
    card = decode(src_ros / 'f0t1-d100000000000501.bin', PEER)
    for bucket, equip in WEAPONS:
        old, soid = new_soid[bucket]
        at = next((a for a in range(0x398, 0x440, 0x40) if u64(geared_card, a) == old), None)
        if at is None or u64(card, at) != 0:
            sys.exit(f'{bucket}: no free matching weapon entry in the cards')
        card[at:at + PEER_WEAPON_BYTES] = geared_card[at:at + PEER_WEAPON_BYTES]
        struct.pack_into('<Q', card, at, soid)
    encode(card, PEER, out_ros / 'f0t1-d100000000000501.bin')
    return new_soid


GEAR_DIRS = ('inventory-mission-gear', 'roster-mission-gear')
GRANT = Path('grants/profile-mission-gear-th.bin')


def reject_link(path):
    try:
        info = path.lstat()
    except FileNotFoundError:
        return
    if stat.S_ISREG(info.st_mode) and info.st_nlink > 1:
        raise ValueError('refusing a multiply linked mission gear file')
    if stat.S_ISLNK(info.st_mode) or getattr(info, 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        raise ValueError('refusing a linked mission gear output')


def files(root):
    """Only the single grant and direct .bin files in the two generated directories."""
    names = set()
    reject_link(root / GRANT.parent)
    reject_link(root / GRANT)
    if (root / GRANT).exists():
        if not (root / GRANT).is_file():
            raise ValueError('expected a regular grant file')
        names.add(GRANT)
    for name in GEAR_DIRS:
        directory = root / name
        reject_link(directory)
        for path in directory.glob('*.bin'):
            reject_link(path)
            if not stat.S_ISREG(path.stat().st_mode):
                raise ValueError('expected a regular generated file')
            names.add(path.relative_to(root))
    return names


def verify(stage, out, compare):
    expected = files(stage)
    if GRANT not in expected or not all(any(p.parent == Path(d) for p in expected) for d in GEAR_DIRS):
        raise ValueError('incomplete generated mission gear')
    actual = files(out)
    if actual - expected:
        raise ValueError('unexpected .bin in generated output; move it aside before replacing the set')
    if compare and (actual != expected or any((out / p).read_bytes() != (stage / p).read_bytes() for p in expected)):
        raise ValueError('mission gear differs from the generated set')
    return sorted(expected)


def build(fx, out, check=False):
    """Generate and validate before touching --out (which may itself be a junction).

    Only copy the generated set. A failed copy is not an atomic transaction:
    correct the I/O problem and rerun to refresh all generated files.
    """
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp)
        soids = generate(fx, stage)
        expected = verify(stage, out, check)
        if not check:
            for name in expected:
                dest = out / name
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(stage / name, dest)
        return soids


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--fixtures', default=None, help='ps4/fixtures/56578 (default: this repository)')
    ap.add_argument('--out', default=None, help='the characters folder to write (default: the fixtures characters folder)')
    ap.add_argument('--check', action='store_true', help='build to a temporary folder and compare with --out')
    a = ap.parse_args()
    fx = Path(a.fixtures) if a.fixtures else Path(d1paths.fixtures())
    out = Path(a.out) if a.out else fx / 'characters'
    if a.check:
        build(fx, out, check=True)
        print('ok')
        return
    soids = build(fx, out)
    print(f'wrote {out}: ' + ', '.join(f'{b} {o:#x} -> {n:#x}' for b, (o, n) in soids.items()))


if __name__ == '__main__':
    main()

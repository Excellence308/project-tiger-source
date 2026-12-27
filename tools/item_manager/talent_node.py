# SPDX-License-Identifier: GPL-2.0-or-later
# Applies a talent node choice the game asked for (investment 801/802 {u64 item, i8 node}) to a
# subclass (or any talented) item and the peer view, and writes the results for the responder to
# store and push. Run by hand (or by a responder hook that hands it the two objects).
#
#   python talent_node.py --element IN.bin --peer PEER.bin --node N --out-element OUT.bin --out-peer OUT.bin [--grid G]
#   --grid G: first give the element grid G with its default nodes (character creation: the new subclass).
#
# Element (0x80801732): +0x58 u16 grid index, +0x5A 36 node bytes (0 = off; else active). The node joins the
# active set and every other node in its exclusive set leaves it (each node's set: tools/ps4_setup/
# d1-talent-grid.py GRID --sets; 0x811C9DC5 = no set). The peer view's ability rows (+0x40), options
# and perks (+0x798) are rebuilt from the active nodes (d1-character-fixup.py peer --grid G --active).
# Prints one JSON line: {"ok", "grid", "active", "changed", "error"?}.
import argparse
from collections import OrderedDict
import hashlib
import json
import os
import struct
import shutil
import subprocess
import sys
import tempfile
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import grids  # noqa: E402
import item_manager as m  # noqa: E402

GRID_AT, NODES_AT, NODE_BYTES = 0x58, 0x5A, 36
FIXUP = os.path.join(m.REPO, "tools", "ps4_setup", "d1-character-fixup.py")
SERVER_DIR = os.path.join(m.REPO, "ps4", "d1-server")
SETS_CACHE = os.path.join(m.WORK, "grid-sets.json")
_HOT_SETS = OrderedDict()
_SETS_LOCK = threading.Lock()
_HOT_ROWS = 32
_MAX_ROW_BYTES = 4096
KEPT = os.path.join(m.WORK, "talent-kept")  # fixed at import: a call's m.WORK is a scratch folder
PEER_TAG = "0x808017FD"
SUBCLASS_TABLE = os.path.join(m.REPO, "ps4", "fixtures", "56578", "items", "subclass-grid.tsv")
_SUBCLASS_GRIDS = None
_RUN_LOCK = threading.Lock()


def subclass_grids():
    """{content index: grid index} from the committed subclass table (tools/item_manager/subclass_grids.py), read once.
    Empty when the table is missing. It stands in for the manifest's bucket test, which a host without the manifest
    cannot make (only content 710 and 711 are known as subclasses then)."""
    global _SUBCLASS_GRIDS
    if _SUBCLASS_GRIDS is not None:
        return _SUBCLASS_GRIDS
    table = {}
    try:
        with open(SUBCLASS_TABLE, encoding="utf-8") as f:
            for line in f:
                if line.startswith("#") or line.startswith("content_index") or not line.strip():
                    continue
                cols = line.rstrip("\n").split("\t")
                try:
                    table[int(cols[0])] = int(cols[4])
                except (ValueError, IndexError):
                    continue
    except OSError:
        pass
    _SUBCLASS_GRIDS = table
    return table


def scratch_dir():
    """A directory only this call uses, under the item manager's work folder (the caller removes it)."""
    os.makedirs(m.WORK, exist_ok=True)
    return tempfile.mkdtemp(prefix="talent-", dir=m.WORK)


def fixup():
    """The fixup tool as a module (its file name has dashes)."""
    import importlib.util
    spec = importlib.util.spec_from_file_location("d1_character_fixup", FIXUP)
    mod = importlib.util.module_from_spec(spec)
    sys.path.insert(0, os.path.dirname(FIXUP))
    spec.loader.exec_module(mod)
    return mod


def decode(tag, payload, name):
    src, obj = os.path.join(m.WORK, name + ".bin"), os.path.join(m.WORK, name + ".obj")
    with open(src, "wb") as f:
        f.write(payload)
    if os.path.exists(obj):
        os.remove(obj)
    m._oracle(["--tag", tag, "--decode-file", src, "--out-obj", obj])
    with open(obj, "rb") as f:
        return bytearray(f.read())


ORNAMENT_SOCKET = 2420988197  # the one socket type a D1 talent node swaps a plug into: the armour and weapon ornaments
_ORNAMENTS = None


def _ornaments():
    """({grid index: {node: plug item hash}}, {item hash: content index}): which nodes of which grids plug an
    ornament, from the archived manifest's `socketReplacements` and the committed grid and item tables. ({}, {})
    when the manifest is not downloaded."""
    global _ORNAMENTS
    if _ORNAMENTS is not None:
        return _ORNAMENTS
    import gzip
    items_dir = os.path.join(m.REPO, "ps4", "fixtures", "56578", "items")
    path = os.path.join(m.MANIFEST, "d1-manifest-base.json.gz")
    by_grid, to_content = {}, {}
    try:
        index_of = {}
        with open(os.path.join(items_dir, "talent-grid-index.tsv"), encoding="utf-8") as f:
            for line in f:
                if line.startswith("#") or line.startswith("index"):
                    continue
                i, h = line.split()
                index_of[int(h)] = int(i)
        with open(os.path.join(items_dir, "item-content-index.tsv"), encoding="utf-8") as f:
            for line in f:
                if line.startswith("#") or line.startswith("item_hash"):
                    continue
                h, c = line.split("\t")[:2]
                to_content[int(h, 16)] = int(c)
        with gzip.open(path) as f:
            grids_ = json.load(f)["DestinyTalentGridDefinition"]
        for gh, g in grids_.items():
            nodes = {}
            for n in g.get("nodes", []):
                for st in n.get("steps", [])[:1]:
                    for r in st.get("socketReplacements") or []:
                        if r.get("socketTypeHash") == ORNAMENT_SOCKET:
                            nodes[n["nodeIndex"]] = r.get("plugItemHash") or 0
            if nodes and int(gh) in index_of:
                by_grid[index_of[int(gh)]] = nodes
    except (OSError, ValueError, KeyError):
        by_grid, to_content = {}, {}
    _ORNAMENTS = (by_grid, to_content)
    return _ORNAMENTS


def ornament_of(grid, active):
    """{"has": the grid offers ornaments, "plug": the content index of the active ornament, or None}."""
    by_grid, to_content = _ornaments()
    nodes = by_grid.get(grid)
    if not nodes:
        return {"has": False, "plug": None, "plugs": []}
    plugs = sorted({to_content[p] for p in nodes.values() if p in to_content})
    for node, plug in nodes.items():
        if node in active and plug:
            return {"has": True, "plug": to_content.get(plug), "plugs": plugs}
    return {"has": True, "plug": None, "plugs": plugs}


def _sets_version(path, st):
    return path, st.st_dev, st.st_ino, st.st_size, st.st_mtime_ns, st.st_ctime_ns


def _hot_set(path, key):
    with _SETS_LOCK:
        entry = _HOT_SETS.get(key)
        if entry is None:
            return None
        version, row = entry
        try:
            current = _sets_version(path, os.stat(path))
        except OSError:
            current = None
        if version != current:
            del _HOT_SETS[key]
            return None
        _HOT_SETS.move_to_end(key)
    return json.loads(row)


def _remember_set(key, version, s):
    # Keep only recently requested rows. JSON gives each caller fresh lists (including nested
    # rolls), and the default ASCII encoding lets us bound the retained payload in bytes.
    row = json.dumps(s)
    if len(row) > _MAX_ROW_BYTES:
        return
    with _SETS_LOCK:
        _HOT_SETS[key] = version, row
        _HOT_SETS.move_to_end(key)
        if len(_HOT_SETS) > _HOT_ROWS:
            _HOT_SETS.popitem(last=False)


def sets_of(grid):
    path, key = SETS_CACHE, str(grid)
    hot = _hot_set(path, key)
    if hot is not None:
        return hot
    cache = {}
    try:
        with open(path, encoding="utf-8") as f:
            # A concurrent writer can replace the path while we read. Tag the file we opened.
            version = _sets_version(path, os.fstat(f.fileno()))
            loaded = json.load(f)
        if isinstance(loaded, dict):
            cache = loaded
    except (OSError, ValueError):  # missing, truncated or corrupt: rebuilt below, never fatal
        pass
    s = cache.get(key)
    if isinstance(s, dict) and "sets" in s and "no_set" in s and "rolls" in s:
        _remember_set(key, version, s)
        return s
    r = subprocess.run([sys.executable, "-I", grids.TOOL, key, "--sets"], env=grids._env(),
                       capture_output=True, text=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    if r.returncode:
        raise RuntimeError(f"d1-talent-grid.py {grid} --sets: {(r.stderr or r.stdout).strip()[-200:]}")
    s = json.loads(r.stdout)
    cache[key] = s
    try:  # atomic: a reader never sees a half-written file
        os.makedirs(os.path.dirname(path), exist_ok=True)
        fd, tmp = tempfile.mkstemp(prefix="grid-sets-", suffix=".tmp", dir=os.path.dirname(path))
        try:
            with os.fdopen(fd, "w", encoding="utf-8") as f:
                json.dump(cache, f)
            os.replace(tmp, path)
        except BaseException:
            try:
                os.remove(tmp)
            except OSError:
                pass
            raise
    except OSError:  # the cache is an optimisation; the answer is already in hand
        pass
    return s


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--element", required=True)
    ap.add_argument("--peer", help="the peer view; without it (and --out-peer) only the item is written")
    ap.add_argument("--node", type=int, required=True)
    ap.add_argument("--grid", type=int, default=None,
                    help="first give the element this talent grid with its default nodes (a created Guardian's subclass, "
                         "which starts as a copy of another subclass's element)")
    ap.add_argument("--out-element", required=True)
    ap.add_argument("--out-peer")
    ap.add_argument("--ornaments", action="store_true",
                    help="also record the chosen ornament in the item element's first extra content index (+0x26; "
                         "observed in game on one setup, layout not confirmed from the client), only where that slot is empty or already holds one of this grid's own ornaments")
    a = ap.parse_args(argv)
    # item_manager's decode and encode write fixed names under m.WORK, so each call points m.WORK at a folder of
    # its own (removed at the end); the lock keeps threads of one process from swapping it under each other.
    with _RUN_LOCK:
        root, scratch = m.WORK, scratch_dir()
        m.WORK = scratch
        try:
            return _run(a)
        finally:
            m.WORK = root
            shutil.rmtree(scratch, ignore_errors=True)


def fail(e):
    """Print the one JSON error line the caller reads ({"ok": false, "error"}) for an exception or a sys.exit(...)
    the tools this calls end with (a missing content entry, a codec failure). The serve loop's error text after
    END is not read by the responder, so without this line a failure arrived as "the talent tool printed nothing"."""
    if isinstance(e, SystemExit):
        text = e.code if isinstance(e.code, str) else f"a tool exited with code {e.code}"
    else:
        text = f"{type(e).__name__}: {e}"
    print(json.dumps({"ok": False, "error": text[-600:]}))
    return 1


def _run(a):
    with open(a.element, "rb") as f:
        el = decode(m.ITEM_TAG, f.read(), "talent-el")
    if a.grid is not None:
        g = grids._tool(a.grid)
        if g["nodes"] > NODE_BYTES:
            print(json.dumps({"ok": False, "error": f"grid {a.grid} has {g['nodes']} nodes; an element holds {NODE_BYTES}"}))
            return 1
        grids.apply(el, a.grid, g["active_nodes"])
    grid = struct.unpack_from("<H", el, GRID_AT)[0]
    if grid == 0xFFFF:
        print(json.dumps({"ok": False, "error": "the item has no talent grid"}))
        return 1
    s = sets_of(grid)
    sets, no_set = s["sets"], s["no_set"]
    nodes = el[NODES_AT:NODES_AT + NODE_BYTES]
    before = [i for i in range(NODE_BYTES) if nodes[i] != 0]
    if a.node >= 0:  # -1: no change, only rebuild the peer view from the item's active nodes
        if not a.node < min(len(sets), NODE_BYTES):
            print(json.dumps({"ok": False, "error": f"node {a.node} is outside grid {grid}"}))
            return 1
        # An option node's state is exactly 1. A multi-step node's is its step + 1, rolled by its +0x7E byte.
        kind, byte, count = s["rolls"].get(str(a.node)) or (None, -1, 1)
        fresh = el[0x7E + byte] % count + 1 if kind == "multi" and byte >= 0 else 1
        # A byte above 1 is a rolled step: kept while the node is switched off, as the responder's 802 does.
        # shortcut: keyed by store folder, instance and grid (the tool is told no account), and only this
        # tool's switches are kept: a node switched in game (the responder's 802) and back here gets a
        # fresh roll. Keep them in the store record if either shows.
        store = hashlib.sha256(os.path.abspath(m._store_dir()).encode()).hexdigest()[:12]
        path = os.path.join(KEPT, f"{store}-{struct.unpack_from('<Q', el, 0)[0]:x}-{grid}.json")
        try:
            with open(path, encoding="utf-8") as f:
                kept = json.load(f)
        except (OSError, ValueError):
            kept = {}
        was = dict(kept)
        for i in range(len(sets)):
            if i != a.node and sets[a.node] != no_set and sets[i] == sets[a.node]:
                if nodes[i] > 1:
                    kept[str(i)] = nodes[i]
                nodes[i] = 0
        back = kept.pop(str(a.node), fresh)
        nodes[a.node] = 1 if kind == "option" else nodes[a.node] or back  # an active node keeps its step
        el[NODES_AT:NODES_AT + NODE_BYTES] = nodes
        if kept != was:
            os.makedirs(m.W(KEPT), exist_ok=True)
            with open(m.W(path), "w", encoding="utf-8") as f:
                json.dump(kept, f)
    active = [i for i in range(NODE_BYTES) if nodes[i] != 0]
    # Only with --ornaments (the responder's D1_ORNAMENTS): without it the manifest is not read, nothing is
    # written at +0x26 and the result carries no "ornament". An ornament node plugs an ornament item with its
    # own art. What +0x26 holds (the first of eight u16 extra-content slots, 0xFFFF = none) was observed in game
    # on one setup (one tester, Linux); the field's layout is not confirmed from the client. So it is written
    # only on a grid with ornament sockets, and only where the slot is empty or one of that grid's own ornaments.
    ornament = None
    if a.ornaments:
        ornament = ornament_of(grid, active)
        if ornament["has"]:
            slot = struct.unpack_from("<H", el, 0x26)[0]
            if slot == 0xFFFF or slot in ornament["plugs"]:  # never overwrite what the game put there
                struct.pack_into("<H", el, 0x26, ornament["plug"] if ornament["plug"] is not None else 0xFFFF)
    with open(a.out_element, "wb") as f:
        f.write(m.encode(m.ITEM_TAG, bytes(el), "talent-el"))
    if a.peer is None:
        print(json.dumps({"ok": True, "grid": grid, "active": active, "changed": active != before}))
        return 0
    # Only a subclass's nodes are abilities on the peer view. A weapon's or armour's node changes the
    # item alone (14 Nov: a weapon's grid 1358 node rebuilt the subclass rows from the weapon's grid).
    content = struct.unpack_from("<H", el, 0x24)[0]
    m.ITEMS.update(m.ITEMS or m.load_items())
    # Without the manifest the bucket is unknown for most subclasses; the committed table lists every one.
    table_grid = subclass_grids().get(content)
    is_subclass = m.ITEMS.get(content, {}).get("bucket") == m.SUBCLASS or table_grid is not None
    mismatch = {"table_grid": table_grid} if table_grid is not None and a.grid is not None and a.grid != table_grid else {}
    if not is_subclass:
        with open(a.peer, "rb") as f, open(a.out_peer, "wb") as g:
            g.write(f.read())
        print(json.dumps({"ok": True, "grid": grid, "active": active, "changed": active != before, "subclass": False,
                          **({"ornament": ornament} if ornament is not None else {}), **mismatch}))
        return 0
    # The peer view is rebuilt in this process (the fixup tool's own fix(), through the long-running
    # codec) rather than by a second Python and two codec processes: a node change took seconds.
    with open(a.peer, "rb") as f:
        peer = decode(PEER_TAG, f.read(), "talent-peer")
    os.environ.update(grids._env())
    fixed = fixup().fix("peer", bytes(peer), grid, False, active=active)
    with open(a.out_peer, "wb") as f:
        f.write(m.encode(PEER_TAG, fixed, "talent-peer"))
    print(json.dumps({"ok": True, "grid": grid, "active": active, "changed": active != before, "subclass": True, **mismatch}))
    return 0


END = "\x01D1-ORACLE-END"


def serve():
    """The d1-oracle serve protocol (responder oracle_proc): one JSON line {"args", "cwd"} per command,
    its output, then END CODE ERROR. Keeps Python, the grid caches and the codec process warm."""
    import io
    import contextlib
    for line in sys.stdin:
        if not line.strip():
            continue
        code, err = 1, ""
        buf = io.StringIO()
        try:
            req = json.loads(line)
            if req.get("cwd"):
                os.chdir(req["cwd"])
            with contextlib.redirect_stdout(buf):
                code = main(req["args"]) or 0
        except SystemExit as e:  # a tool's sys.exit("message") or argparse's exit on bad arguments
            code = e.code if isinstance(e.code, int) else 1
            with contextlib.redirect_stdout(buf):
                fail(e)
        except Exception as e:  # one bad request must not end the server
            err = str(e).replace("\n", " ")
            with contextlib.redirect_stdout(buf):
                fail(e)
        sys.stdout.write(buf.getvalue())
        sys.stdout.write(f"{END} {code} {err}\n")
        sys.stdout.flush()
    return 0


if __name__ == "__main__":
    if sys.argv[1:] == ["serve"]:
        # The responder talks UTF-8; Windows would read the pipe in the PC's code page and garble a path with an accent.
        sys.stdin.reconfigure(encoding="utf-8")
        sys.stdout.reconfigure(encoding="utf-8")
        sys.exit(serve())
    sys.exit(main())

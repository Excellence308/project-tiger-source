# SPDX-License-Identifier: GPL-2.0-or-later
# D1 item manager, stage 1: a local web page that lists the game's items, gives one to the Guardian
# of the running session, and equips an item it already carries.
#
# It changes nothing in the game's memory. A grant is the same thing a vendor purchase is: the
# Guardian's profile with one more inventory entry, plus the new item's element, both encoded with
# the game's own codec (d1-oracle) and handed to the responder through its on-demand push file
# (D1_PROFILE_PUSH_FILE). The responder sends it to the game on the next keep-alive and records it
# in the player store.
#
# An equip writes one 8-byte entry of the profile's 20-entry equipped array - the single field the
# responder itself edits when it applies an in-game 403 equip (vendor::apply_equip) - and pushes the
# profile the same way. The item stays in the inventory slot it already occupies; the array is what
# names it as worn. Every equip copies the player store to saved-guardian-backups first.
#
# Run:  python item_manager.py     (then open http://127.0.0.1:8777)
import base64
import gzip
import ipaddress
import json
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

# Hosted mode (D1_ITEMS_HOSTED=1): one item manager per tester session on a shared Linux host, reached only
# through the relay. It is told every location, never looks for one, makes no outbound connection and
# writes only inside the session's own store folder, its own data folder and its two named files.
HOSTED = os.environ.get("D1_ITEMS_HOSTED") == "1"
if HOSTED:
    sys.dont_write_bytecode = True  # the repository stays untouched, imports included
    # d1paths must not read the user's config folder: point it at a file that is not there
    os.environ["D1_PATHS_CONFIG"] = os.path.join(os.environ.get("D1_ITEM_MANAGER_DATA") or os.path.join(os.sep, "d1-item-manager-none"),
                                                 "no-paths-config.json")

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))  # tools/item_manager -> the repository
# HERE too: the embeddable Python the release bundles does not put the script's folder on the path.
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "ps4_setup"))
import d1paths  # noqa: E402
import d1_platform  # noqa: E402


def _local(*parts):
    """A folder under the per-user data folder (%LOCALAPPDATA%/ProjectTiger), as the store's default."""
    base = os.environ.get("LOCALAPPDATA")
    if base:
        return os.path.join(d1paths.user_folder(base), *parts)
    # Linux and macOS: the launcher's data folder. With XDG_DATA_HOME set, what was saved in ~/.local/share before is still found.
    shares = [os.path.join(os.path.expanduser("~"), ".local", "share")]
    xdg = os.environ.get("XDG_DATA_HOME")
    if xdg and os.path.isabs(xdg):  # a relative XDG folder is ignored
        shares.insert(0, xdg)
    folders = [os.path.join(d1paths.user_folder(s, "ProjectTiger/launcher", "d1reimagined"), *parts) for s in shares]
    # The first that really holds it: an empty new folder in one place must not hide the saved copies in the other.
    return next((f for f in folders if os.path.isdir(f) and os.listdir(f)), folders[0])


def _location(name, default=""):
    """A d1paths location (environment variable or paths.json), or `default` when it is not set."""
    try:
        return str(d1paths.get(name))
    except SystemExit:
        return default


SELF_MAGIC = bytes([0x4F, 0x15, 0x3D, 0x1D])  # first bytes of an encrypted SELF, as the dump's eboot.bin is
RUN_KEYS = ("D1_STORE", "D1_STORE_DIR", "D1_STORE_CONTROL", "D1_PROFILE_PUSH_FILE", "D1_ACCOUNT_PUSH_FILE", "D1_EBOOT", "D1_ORACLE", "D1_PKGDIR")


# Everything this tool downloads or caches: the item database, icons, codec work files, backups.
DATA = os.environ.get("D1_ITEM_MANAGER_DATA", _local("item-manager"))
STAGING = os.path.join(DATA, "staging") if HOSTED else _location("staging", os.path.join(DATA, "staging"))


def _read_env_file(path):
    found = {}
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            for raw in f:
                line = raw.strip()
                if "=" not in line or line.startswith("#"):
                    continue
                k, _, v = line.partition("=")
                k, v = k.strip(), v.strip()
                if k in RUN_KEYS and v:
                    found[k] = v
    except OSError:
        pass
    return found


def _find_run(staging=None):
    """The newest run folder (by its env file's modified time) holding server.env or
    server-environment.txt, up to two levels under staging: staging/<run> and staging/<kind>/<run>.
    Returns (run_dir, env_file) or (None, None)."""
    root = str(staging or STAGING)
    if not os.path.isdir(root):
        return None, None
    runs = []
    try:
        level1 = [os.path.join(root, n) for n in os.listdir(root)]
        dirs = []
        for d in level1:
            if os.path.isdir(d):
                dirs.append(d)
                try:
                    dirs.extend(os.path.join(d, n) for n in os.listdir(d) if os.path.isdir(os.path.join(d, n)))
                except OSError:
                    pass
    except OSError:
        return None, None
    for d in dirs:
        for fn in ("server.env", "server-environment.txt"):
            f = os.path.join(d, fn)
            if os.path.isfile(f):
                try:
                    runs.append((os.path.getmtime(f), d, f))
                except OSError:
                    pass
    if not runs:
        return None, None
    runs.sort(reverse=True)
    return runs[0][1], runs[0][2]


def _discover_run_files(staging=None):
    """Find D1_STORE_DIR, D1_STORE_CONTROL, D1_PROFILE_PUSH_FILE, D1_ACCOUNT_PUSH_FILE, D1_EBOOT and
    D1_ORACLE from the newest run folder under staging. "RUN_DIR" names the folder."""
    run_dir, env_file = _find_run(staging)
    if not run_dir:
        return {}
    found = _read_env_file(env_file)
    # The other env file of the same run fills what the first one lacks.
    for fn in ("server.env", "server-environment.txt"):
        other = os.path.join(run_dir, fn)
        if other != env_file and os.path.isfile(other):
            for k, v in _read_env_file(other).items():
                found.setdefault(k, v)
    if "D1_PROFILE_PUSH_FILE" not in found:
        found["D1_PROFILE_PUSH_FILE"] = os.path.join(run_dir, "profile-push.bin")
    if "D1_STORE_CONTROL" not in found:
        found["D1_STORE_CONTROL"] = os.path.join(run_dir, "store-control.txt")
    found["RUN_DIR"] = run_dir
    return found


def _run_files():
    """What the newest run folder says; nothing in hosted mode, which is told every location."""
    return {} if HOSTED else _discover_run_files()


def is_self(path):
    """True when the file is an encrypted SELF (the dump's eboot.bin), which the oracle cannot read."""
    try:
        with open(path, "rb") as f:
            return f.read(4) == SELF_MAGIC
    except OSError:
        return False


SELF_MESSAGE = ("eboot.bin is the encrypted dump file; run Setup's Prepare game data (or press Play once "
                "on This PC) to make the plain ELF")


def _eboot_choice(run=None):
    """(path, source): env D1_EBOOT, the run's D1_EBOOT, the d1paths `eboot` (plain ELF) location, then
    <game>/eboot.bin. The first three count only when the file exists (the env one always counts)."""
    if os.environ.get("D1_EBOOT"):
        return os.environ["D1_EBOOT"], "env D1_EBOOT"
    run = _run_files() if run is None else run
    if run.get("D1_EBOOT") and os.path.isfile(run["D1_EBOOT"]):
        return run["D1_EBOOT"], "run D1_EBOOT"
    elf = _location("eboot")
    if elf and os.path.isfile(elf):
        return elf, "d1paths eboot"
    return os.path.join(_location("game", DATA), "eboot.bin"), "game eboot.bin"


def _eboot():
    return _eboot_choice()[0]


def _oracle_path(run=None):
    if os.environ.get("D1_ORACLE"):
        return os.environ["D1_ORACLE"]
    run = _run_files() if run is None else run
    if run.get("D1_ORACLE") and os.path.isfile(run["D1_ORACLE"]):
        return run["D1_ORACLE"]
    exe = "d1-oracle.exe" if os.name == "nt" else "d1-oracle"
    if d1paths.is_set("server_bin"):
        return os.path.join(_location("server_bin"), exe)
    return os.path.join(REPO, "ps4", "d1-server", "target", "release", exe)


ORACLE = _oracle_path()
# What d1-oracle reads the game's content from: the plain ELF (D1_EBOOT, or what Setup prepared) and the packages/ folders,
# as in PATH: D1_PKGDIR, else the dump's own (D1_GAME) and the update's beside it, else what the last run's server used (it may
# know an update elsewhere; a run of a launcher up to 0.1.39 knew the base alone).
EBOOT = _eboot()


def _package_dirs(game):
    game = game.rstrip("/\\")
    dirs = [os.path.join(d, "packages") for d in (game, game + "-UPDATE", game + "-patch")] if game else []
    dirs = [d for d in dirs if os.path.isdir(d)][:2]
    return dirs[-1] if any(os.pathsep in d for d in dirs) else os.pathsep.join(dirs)


def _pkgdir(game, run):
    found = _package_dirs(game)
    used = run if run and all(map(os.path.isdir, run.split(os.pathsep))) else ""
    return used if used.count(os.pathsep) > found.count(os.pathsep) or not found else found


PKGDIR = (os.environ.get("D1_PKGDIR") or _pkgdir(_location("game"), _run_files().get("D1_PKGDIR"))
          or os.path.join(os.path.dirname(EBOOT), "packages"))
# The responder's player store and its control and push files: set these to the values the
# responder runs with (D1_STORE_DIR, D1_STORE_CONTROL, D1_PROFILE_PUSH_FILE), or leave them to be
# found from the newest run folder.
# A run that names no folder saves where the responder does by default (player_store.rs default_dir).
STORE_DIR = os.environ.get("D1_STORE_DIR") or (
    _local("player-store") if os.name == "nt" else str(d1paths.user_folder(os.path.expanduser("~"), ".project-tiger", ".d1reimagined") / "player-store"))
CONTROL = os.environ.get("D1_STORE_CONTROL", "")
PUSH = os.environ.get("D1_PROFILE_PUSH_FILE", "")
_INITIAL_STORE_DIR, _INITIAL_CONTROL, _INITIAL_PUSH = STORE_DIR, CONTROL, PUSH


def _store_dir():
    if os.environ.get("D1_STORE_DIR") or STORE_DIR != _INITIAL_STORE_DIR:
        return STORE_DIR
    return _run_files().get("D1_STORE_DIR") or STORE_DIR


def _control_path():
    if CONTROL != _INITIAL_CONTROL or os.environ.get("D1_STORE_CONTROL"):
        return CONTROL
    return _run_files().get("D1_STORE_CONTROL") or CONTROL


def _push_path():
    if PUSH != _INITIAL_PUSH or os.environ.get("D1_PROFILE_PUSH_FILE"):
        return PUSH
    return _run_files().get("D1_PROFILE_PUSH_FILE") or PUSH


def _state_path():
    ctrl = _control_path()
    return os.path.splitext(ctrl)[0] + ".state.json" if ctrl else ""


# Backward-compatible module-level paths for companion tools (e.g. dress_guardian.NAME_FILE).
STATE = os.path.splitext(CONTROL)[0] + ".state.json" if CONTROL else ""
GUARDIANS = os.path.join(STORE_DIR, "guardians")
GUARDIAN_SWAP = os.path.join(STORE_DIR, "guardian-swap.json")
NAME_FILE = os.path.join(STORE_DIR, "guardian-name.json")
SAVED_DIR = os.path.join(DATA, "saved-guardian")
BACKUPS = os.path.join(DATA, "saved-guardian-backups")
# content index -> item hash (the names come from the item database)
NAMES = os.path.join(REPO, "ps4", "fixtures", "56578", "items", "item-content-index.tsv")
SOCIAL = os.path.join(REPO, "ps4", "d1-server", "crates", "d1-responder", "data", "social")
WORK = os.path.join(DATA, "work")


def _hosted_port():
    try:
        return int(os.environ.get("D1_ITEM_MANAGER_PORT", ""))
    except ValueError:
        return 0  # hosted_problem() names it


PORT = _hosted_port() if HOSTED else int(os.environ.get("D1_ITEM_MANAGER_PORT", "8777"))
MAX_BODY = 256 * 1024  # a request body is at most this many bytes (413 beyond), in every mode
BACKUP_KEEP = 3 if HOSTED else 10
ORACLE_TIMEOUT = 30 if HOSTED else None  # seconds a codec call may take (hosted)
CONTROL_MAX = 64 * 1024  # hosted: a control file this big is not being read: "server busy"
NOT_AVAILABLE = {"ok": False, "error": "not available on Our servers"}
HOSTED_DISABLED = ["names-download", "icons", "player-name", "clan"]  # what hosted mode switches off (the page hides these)

def _roots():
    return [os.path.realpath(p) for p in (_store_dir(), DATA)]


def _exact_files():
    """The files hosted mode may write outside its two folders: the control file, the push file and the
    three names the push writes beside it (a temporary, the new item, its SOID)."""
    push = _push_path()
    out = [_control_path(), push]
    if push:
        out += [push + ".tmp", os.path.splitext(push)[0] + ".item", os.path.splitext(push)[0] + ".soid"]
    if out[0]:
        out.append(os.path.splitext(out[0])[0] + ".back")  # withdraw()
    return [p for p in out if p]


def W(path):
    """`path`, to be written. In hosted mode it must lie inside the store folder or the data folder (symlinks
    resolved, so none can lead out), or be exactly one of the control and push files; anything else is refused."""
    if not HOSTED:
        return path
    real = os.path.normcase(os.path.realpath(path))
    for root in _roots():
        root = os.path.normcase(root)
        if real == root or real.startswith(root.rstrip(os.sep) + os.sep):
            return path
    for exact in _exact_files():
        parent = os.path.realpath(os.path.dirname(os.path.abspath(exact)))
        if real == os.path.normcase(os.path.join(parent, os.path.basename(exact))):
            return path
    raise Refused("hosted: that path is outside this session's own files, nothing was written")


def _write_atomic(path, data, tmp=None, binary=False):
    """Write `data` to a temporary file and rename it over `path`, both through W()."""
    tmp = tmp or path + ".tmp"
    with (open(W(tmp), "wb") if binary else open(W(tmp), "w", encoding="utf-8")) as f:
        f.write(data)
    os.replace(W(tmp), W(path))


def _store_jsons(store_dir):
    names = [f for f in os.listdir(store_dir) if f.endswith(".json")]
    if HOSTED:  # a link in the store folder is not followed out of it
        names = [f for f in names if os.path.isfile(os.path.join(store_dir, f)) and not os.path.islink(os.path.join(store_dir, f))]
    return names


_STAMP = re.compile(r"^(.*?)-?(\d{8}-\d{6})(.*)$")


def _prune_backups(root, keep):
    """Hosted mode: of each kind of backup folder (its name before the timestamp), the newest `keep` by the
    timestamp in the name; the folder's own modified time is a copy of the source's and says nothing."""
    real_root = os.path.realpath(root)
    kinds = {}
    for d in os.listdir(root) if os.path.isdir(root) else []:
        m = _STAMP.match(d)
        if m and os.path.isdir(os.path.join(root, d)) and not os.path.islink(os.path.join(root, d)):
            kinds.setdefault(m.group(1), []).append((m.group(2), len(m.group(3)), m.group(3), d))
    for rows in kinds.values():
        for row in sorted(rows)[:-keep]:
            p = os.path.join(root, row[-1])
            if os.path.dirname(os.path.realpath(p)) == real_root:
                shutil.rmtree(p, ignore_errors=True)


def _harden_children():
    """Hosted start: a Python child never writes bytecode (-B) and no child runs longer than the codec timeout."""
    os.environ["PYTHONDONTWRITEBYTECODE"] = "1"
    real = subprocess.run

    def run(args, *a, **k):
        if isinstance(args, (list, tuple)) and args and args[0] == sys.executable and "-B" not in args[1:3]:
            args = [args[0], "-B", *args[1:]]
        k.setdefault("timeout", ORACLE_TIMEOUT)
        return real(args, *a, **k)
    subprocess.run = run


def bind_address():
    """The address to listen on: D1_ITEM_MANAGER_BIND, an IPv4 address inside 127.0.0.0/8; unset is 127.0.0.1.
    Raises ValueError for anything else (a name, IPv6, a wider address)."""
    raw = os.environ.get("D1_ITEM_MANAGER_BIND")
    if raw is None:
        return "127.0.0.1"
    try:
        addr = ipaddress.IPv4Address(raw)
    except ValueError:
        raise ValueError(f"D1_ITEM_MANAGER_BIND {raw!r} is not an IPv4 address")
    if addr not in ipaddress.IPv4Network("127.0.0.0/8"):
        raise ValueError(f"D1_ITEM_MANAGER_BIND {raw} is not inside 127.0.0.0/8")
    return str(addr)


HOSTED_ENV = ("D1_STORE_DIR", "D1_STORE_CONTROL", "D1_PROFILE_PUSH_FILE", "D1_ITEM_MANAGER_DATA",
              "D1_ITEM_MANAGER_BIND", "D1_ITEM_MANAGER_PORT", "D1_ORACLE", "D1_EBOOT")


_LOCAL_HOST = re.compile(r"(?:127\.0\.0\.1|localhost):([1-9][0-9]{0,4})")


def _local_host_port(host):
    """The port of a Host value that is exactly 127.0.0.1:<port> or localhost:<port> (port 1-65535, no leading zero), else None.
    Nothing else passes: no other name, no bare host, no IPv6, no trailing dot."""
    m = _LOCAL_HOST.fullmatch(host)
    if not m:
        return None
    port = int(m.group(1))
    return port if port <= 65535 else None


def hosted_problem():
    """One line saying what a hosted start lacks, or None when every required setting is there and valid."""
    for name in HOSTED_ENV:
        if not os.environ.get(name):
            return f"hosted mode needs {name}"
    for name in ("D1_STORE_DIR", "D1_STORE_CONTROL", "D1_PROFILE_PUSH_FILE", "D1_ITEM_MANAGER_DATA", "D1_ORACLE", "D1_EBOOT"):
        if not os.path.isabs(os.environ[name]):
            return f"{name} must be an absolute path"
    for name in ("D1_ORACLE", "D1_EBOOT"):
        if not os.path.isfile(os.environ[name]):
            return f"{name} is not an existing file"
    if not os.path.isdir(os.environ["D1_STORE_DIR"]):
        return "D1_STORE_DIR is not an existing folder"
    for name in ("D1_STORE_CONTROL", "D1_PROFILE_PUSH_FILE"):
        p = os.environ[name]
        if os.path.isdir(p) or os.path.islink(p) or not os.path.isdir(os.path.dirname(p)):
            return f"{name} must be a file in an existing folder (not a folder or a link)"
        if os.path.normcase(os.path.realpath(p)) != os.path.normcase(os.path.abspath(p)):
            return f"{name} has a link in its path"
    if os.path.normcase(os.environ["D1_STORE_CONTROL"]) == os.path.normcase(os.environ["D1_PROFILE_PUSH_FILE"]):
        return "D1_STORE_CONTROL and D1_PROFILE_PUSH_FILE must be different files"
    if os.path.exists(os.environ["D1_ITEM_MANAGER_DATA"]) and not os.path.isdir(os.environ["D1_ITEM_MANAGER_DATA"]):
        return "D1_ITEM_MANAGER_DATA is not a folder"
    if not os.environ["D1_ITEM_MANAGER_PORT"].isdigit() or not 1 <= PORT <= 65535:
        return "D1_ITEM_MANAGER_PORT is not a port number (1-65535)"
    try:
        bind_address()
    except ValueError as e:
        return str(e)
    return None


def data_tree_problem():
    """Hosted mode: a link under the data folder that leads out of it (the codec and grid helpers write there)."""
    root = os.path.realpath(DATA)
    for here, dirs, files in os.walk(DATA, followlinks=False):
        for n in dirs + files:
            p = os.path.join(here, n)
            if os.path.islink(p):
                real = os.path.realpath(p)
                if real != root and not real.startswith(root.rstrip(os.sep) + os.sep):
                    return f"the data folder holds a link that leads out of it ({n})"
    return None


PROFILE_TAG, ITEM_TAG = "0x80801743", "0x80801732"
PROFILE_BYTES, ELEMENT_BYTES = 29560, 184
SLOTS, EQUIPPED = 0x38, 0x2B80
# The client's bucket table (the responder's vendor::BUCKETS): ordinal -> (first slot, count, scope).
BUCKETS = {
    0x05: (0, 20, 0), 0x01: (20, 20, 0), 0x06: (40, 3, 0), 0x07: (43, 10, 0), 0x08: (53, 10, 0),
    0x09: (63, 10, 0), 0x0A: (73, 10, 0), 0x0B: (83, 10, 0), 0x02: (93, 10, 0), 0x03: (103, 10, 0),
    0x04: (113, 10, 0), 0x0C: (123, 10, 0), 0x0F: (133, 10, 0), 0x0D: (143, 10, 0), 0x0E: (153, 10, 0),
    0x11: (163, 5, 0), 0x12: (168, 1, 0), 0x10: (169, 20, 0), 0x14: (189, 20, 0), 0x15: (0, 20, 1),
    0x16: (20, 108, 1), 0x17: (128, 72, 1), 0x18: (200, 108, 1), 0x13: (209, 1, 0), 0x19: (210, 10, 0),
    0x1B: (220, 10, 0), 0x1C: (230, 10, 0), 0x1E: (240, 10, 0), 0x1D: (250, 12, 0), 0x1A: (262, 16, 0),
    0x1F: (308, 1, 1), 0x20: (278, 1, 0), 0x21: (279, 1, 0), 0x22: (309, 1, 1), 0x23: (310, 1, 1),
    0x24: (280, 10, 0), 0x25: (290, 32, 0), 0x26: (311, 1, 1), 0x27: (312, 6, 1),
}
BUCKET_NAMES = {
    1: "Consumables", 2: "Primary Weapons", 3: "Special Weapons", 4: "Heavy Weapons", 5: "Materials",
    6: "Subclass", 7: "Helmet", 8: "Gauntlets", 9: "Chest Armor", 10: "Leg Armor", 11: "Class Armor",
    12: "Ships", 13: "Vehicle", 14: "Ghost", 15: "Mission", 25: "Emblems", 26: "Bounties",
    27: "Shaders", 28: "Emotes", 29: "Ornaments", 30: "Horns",
    31: "Glimmer", 32: "Vanguard Marks", 33: "Crucible Marks", 34: "Silver", 35: "Legendary Marks", 36: "Artifacts", 37: "Ornaments",
}
# D1: the weapon buckets' padlocks, profile completion subs from +0x53C0 (2 = completed; the
# responder's D1_UNLOCK_SLOTS sets them at sign-in): primary 615 (flag 2503), special 616 (2504),
# heavy 614 (2502). An item equipped in a padlocked slot is never in hand and the screen hides it,
# yet a hidden exotic there still blocks equipping another exotic.
PADLOCK_SUBS = {2: 615, 3: 616, 4: 614}
PADLOCK_COMPLETIONS = 0x53C0


def open_held_slots(obj):
    """The game's own rule, as the responder applies it at sign-in (D1_UNLOCK_SLOTS): a weapon slot whose
    bucket holds an item is open (completion sub 2). A given or kept special or heavy weapon would
    otherwise sit behind a padlock and could not be equipped (tester reports, 0.1.18). Returns the
    buckets opened (2 primary, 3 special, 4 heavy); an empty bucket keeps its padlock."""
    opened = []
    if len(obj) < PADLOCK_COMPLETIONS + 1 + max(PADLOCK_SUBS.values()) or len(obj) < SLOTS + 32 * 340:
        return opened  # not a whole profile object
    for bucket, sub in PADLOCK_SUBS.items():
        first, count, _ = BUCKETS[bucket]
        held = any(struct.unpack_from("<H", obj, SLOTS + 32 * s)[0] != 0xFFFF for s in range(first, first + count))
        if held and obj[PADLOCK_COMPLETIONS + sub] != 2:
            obj[PADLOCK_COMPLETIONS + sub] = 2
            opened.append(bucket)
    return opened
TIERS = {2: "Basic", 3: "Common", 4: "Rare", 5: "Legendary", 6: "Exotic"}
CLASSES = {0: "Titan", 1: "Hunter", 2: "Warlock", 3: "Any"}

# ── the Library places ──────────────────────────────────────────────────────────────────────
# Classified from the item's own type and Bungie's own bucket, never from the container it is
# served in: a vendor's page files shaders, sparrows and even armour under "Emotes", which is
# what puts things in the wrong place.
WEAPON_TYPES = {
    "Auto Rifle", "Scout Rifle", "Hand Cannon", "Pulse Rifle", "Sniper Rifle", "Shotgun",
    "Fusion Rifle", "Rocket Launcher", "Machine Gun", "Sidearm", "Sword",
}
ARMOR_TYPES = {"Helmet", "Gauntlets", "Chest Armor", "Leg Armor", "Titan Mark", "Warlock Bond", "Hunter Cloak"}
CONSUMABLE_TYPES = {
    "Consumable", "Material", "Material Exchange", "Currency", "Vehicle Upgrade", "Summoning Rune",
    "Sweets", "Candy", "Candy Satchel", "Junk", "Mystery Bag", "Buff", "Silver Dust",
}
CONSUMABLE_BUCKETS = {
    "BUCKET_CONSUMABLES", "BUCKET_MATERIALS", "BUCKET_HIDDEN", "BUCKET_CURRENCY_GLIMMER",
    "BUCKET_CURRENCY_FACTION_PVE", "BUCKET_CURRENCY_FACTION_PVP", "BUCKET_CURRENCY_SILVER",
    "BUCKET_CURRENCY_LEGENDARY",
}
EMOTE_TYPES = {"Emote", "Emote Bundle"}
QUESTS_TYPES = {
    "Package", "Bounty Reward", "Crucible Bounty", "Exotic Weapon Bounty", "Reef Bounty",
    "Completed Crucible Bounty", "Completed Vanguard Bounty", "Completed Iron Banner Bounty",
    "Completed Reef Bounty", "Treasure Map", "Mission Reward", "Invitation", "Quest Step",
    "Daily Reward", "Trials of Osiris", "Trials Reward", "Commendation", "Faction Badge",
    "Armsday Order", "Bribe", "Camera", "Refer-a-Friend Package", "Weapons Package", "Equipment",
    "Curio", "Relic", "Scorecard", "Book", "Vex Technology", "Queen's Orders", "Armor Package",
    "Message from Special Orders", "Message from Bungie", "Message from Zavala",
    "Message from Cayde-6", "Message from Ikora Rey",
}


def place_of(item):
    """Which Library place an item belongs to."""
    t, name, b = item.get("type") or "", item.get("name") or "", item.get("item_bucket") or ""
    low = (t + " " + name).lower()
    if t == "Mask":
        return "masks"
    if t in EMOTE_TYPES or b == "BUCKET_EMOTES":
        return "emotes"
    if "engram" in low:
        return "engrams"
    if t in WEAPON_TYPES or b in ("BUCKET_PRIMARY_WEAPON", "BUCKET_SPECIAL_WEAPON", "BUCKET_HEAVY_WEAPON"):
        return "weapons"
    if t in ARMOR_TYPES or b in ("BUCKET_HEAD", "BUCKET_ARMS", "BUCKET_CHEST", "BUCKET_LEGS", "BUCKET_CLASS_ITEMS"):
        return "armour"
    if t == "Ship" or b == "BUCKET_SHIP":
        return "ships"
    if t == "Vehicle" or t == "Horn" or b in ("BUCKET_VEHICLE", "BUCKET_HORN"):
        return "sparrows"
    if t == "Emblem" or b == "BUCKET_EMBLEM":
        return "emblems"
    if t in ("Armor Shader", "Restore Defaults") or b == "BUCKET_SHADER":
        return "shaders"
    if t in ("Armor Ornament", "Weapon Ornament", "Armor Ornament Token") or b == "BUCKET_MODS":
        return "ornaments"
    if t == "Ghost Shell" or b == "BUCKET_GHOST":
        return "ghosts"
    if t in ("Artifact", "Titan Artifact", "Hunter Artifact", "Warlock Artifact") or b == "BUCKET_ARTIFACT":
        return "artifacts"
    if t in ("Titan Subclass", "Hunter Subclass", "Warlock Subclass") or b == "BUCKET_BUILD":
        return "gear"
    if t in CONSUMABLE_TYPES or b in CONSUMABLE_BUCKETS:
        if b == "BUCKET_HIDDEN" and ("curio" in name.lower() or "relic" in name.lower()):
            return "quests"
        return "consumables"
    if t in QUESTS_TYPES or b in ("BUCKET_BOUNTIES", "BUCKET_MISSION", "BUCKET_TEMPORARY",
                                  "BUCKET_BOOK_SMALL", "BUCKET_BOOK_LARGE"):
        return "quests"
    # No manifest entry to go by (an unnamed item): the game's own bucket still says what it is.
    return BUCKET_PLACES.get(item.get("bucket"), "gear")


BUCKET_PLACES = {
    1: "consumables", 2: "weapons", 3: "weapons", 4: "weapons", 5: "consumables",
    7: "armour", 8: "armour", 9: "armour", 10: "armour", 11: "armour",
    12: "ships", 13: "sparrows", 14: "ghosts", 15: "quests", 25: "emblems", 26: "quests", 27: "shaders",
    28: "emotes", 29: "ornaments", 30: "sparrows", 36: "artifacts", 37: "ornaments",
}


# Bucket -> index in the profile's 20 x u64 equipped array. This is the responder's measured
# mapping (d1-responder vendor::equipped_index) from the geared fixture; buckets it does not list
# have no known slot and are refused rather than guessed.
EQUIP_INDEX = {0x06: 0, 0x07: 1, 0x08: 2, 0x09: 3, 0x0A: 4, 0x0B: 5,
               0x02: 6, 0x03: 7, 0x04: 8, 0x0D: 10, 0x0E: 11,
               # From the items' own definitions (art-arrangement equip_slot): ship 9, emblem 12,
               # shader 13, emote 14, horn 15, artifact 16.
               0x0C: 9, 0x19: 12, 0x1B: 13, 0x1C: 14, 0x1E: 15, 0x24: 16}
WEAPON_BUCKETS = range(0x02, 0x05)
ARMOR_BUCKETS = range(0x07, 0x0C)
# Equipping a subclass also changes the ability block on the peer card, which a profile push does
# not carry: the screen would name the new subclass while the old abilities stayed in play.
SUBCLASS = 0x06
FIRST_SOID = 0xD100_0000_0001_0001  # this tool's own range, away from the vendors' (…0601)
LOCK = threading.Lock()


class Refused(Exception):
    pass


class BadRequest(Exception):
    """A value outside what the route takes (answered 400)."""


class Busy(Exception):
    """The responder is not keeping up (answered 503)."""


_PATHY = re.compile(r"(?<![\w.])(?:[A-Za-z]:)?[\\/][\w.\-]+(?:[\\/][\w.\-]+)+")


def _say(text):
    """Text for a response. Hosted mode removes every location from it (the known ones, then anything shaped like a path)."""
    text = str(text)
    if not HOSTED:
        return text
    known = {STORE_DIR, DATA, CONTROL, PUSH, REPO, HERE, ORACLE, EBOOT, PKGDIR, os.environ.get("D1_RESPONDER_ALIVE_FILE", "")}
    known |= {os.path.realpath(k) for k in known if k}
    for k in sorted((k for k in known if k), key=len, reverse=True):
        text = text.replace(k, "<path>")
    return _PATHY.sub("<path>", text)


# ── the codec ───────────────────────────────────────────────────────────────────────────────
class _Ran:
    def __init__(self, stdout, returncode, stderr=""):
        self.stdout, self.returncode, self.stderr = stdout, returncode, stderr


_SERVE = {"proc": None, "eboot": None}
_SERVE_LOCK = threading.Lock()
_SERVE_END = "\x01D1-ORACLE-END"


def _plain_eboot():
    """The ELF the oracle reads; refuses with a plain message when it is the encrypted dump file."""
    path = _eboot()
    if is_self(path):
        raise Refused(SELF_MESSAGE)
    return path


def _served(argv):
    """Run one oracle command in a long-lived `d1-oracle serve` (it keeps the game's executable
    loaded: ~0.2 s a call instead of ~2 s). None when serving is not possible."""
    eboot = _plain_eboot()
    with _SERVE_LOCK:
        p = _SERVE["proc"]
        timed_out, timer = [], None
        try:
            if p is None or p.poll() is not None or _SERVE.get("eboot") != eboot:
                if p is not None and p.poll() is None:
                    p.kill()
                p = subprocess.Popen([_oracle_path(), "serve"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.DEVNULL, text=True, encoding="utf-8",
                                     env=dict(os.environ, D1_EBOOT=eboot),
                                     creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
                _SERVE["proc"] = p
                _SERVE["eboot"] = eboot
            if ORACLE_TIMEOUT:  # a stuck codec is killed, which ends the read below
                def stop(proc=p):
                    timed_out.append(True)
                    proc.kill()
                timer = threading.Timer(ORACLE_TIMEOUT, stop)
                timer.daemon = True
                timer.start()
            p.stdin.write(json.dumps({"args": argv, "cwd": os.getcwd()}) + "\n")
            p.stdin.flush()
            out = []
            while True:
                line = p.stdout.readline()
                if not line:
                    raise OSError("the oracle stopped")
                if _SERVE_END in line:
                    head, _, tail = line.partition(_SERVE_END)
                    out.append(head)
                    code, _, err = tail.strip().partition(" ")
                    if "unrecognized subcommand 'serve'" in err:
                        return None
                    return _Ran("".join(out), int(code or 1), err)
                out.append(line)
        except (OSError, ValueError):
            _SERVE["proc"] = None
            if timed_out:
                raise Refused("the game's codec took too long")
            return None
        finally:
            if timer is not None:
                timer.cancel()


def _oracle(args):
    ran = _served(["object"] + args)
    if ran is not None:
        return ran
    env = dict(os.environ, D1_EBOOT=_plain_eboot())
    try:
        return subprocess.run([_oracle_path(), "object"] + args, capture_output=True, text=True, env=env, timeout=ORACLE_TIMEOUT,
                              creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    except subprocess.TimeoutExpired:
        raise Refused("the game's codec took too long")


CACHE = {}


def decode(tag, payload, name, size):
    """Decode with the game's codec. Each call starts the codec (about two seconds), so results are kept."""
    key = (tag, bytes(payload))
    if key not in CACHE:
        if len(CACHE) > 400:
            CACHE.clear()
        CACHE[key] = bytes(_decode(tag, payload, name, size))
    return bytearray(CACHE[key])


def _decode(tag, payload, name, size):
    src, obj = os.path.join(WORK, name + ".bin"), os.path.join(WORK, name + ".obj")
    with open(W(src), "wb") as f:
        f.write(payload)
    if os.path.exists(obj):
        os.remove(W(obj))
    _oracle(["--tag", tag, "--decode-file", src, "--out-obj", obj])
    if not os.path.exists(obj):
        raise Refused(f"the game's codec could not read the {name}")
    with open(obj, "rb") as f:
        o = f.read()
    if len(o) != size:
        raise Refused(f"the decoded {name} is {len(o)} bytes, expected {size}")
    return bytearray(o)


def encode(tag, obj, name):
    src, out = os.path.join(WORK, name + "-new.obj"), os.path.join(WORK, name + "-new.bin")
    with open(W(src), "wb") as f:
        f.write(obj)
    if os.path.exists(out):
        os.remove(W(out))
    r = _oracle(["--tag", tag, "--obj-file", src, "--out", out])
    # The oracle decodes its own output again and says IDENTICAL when it gives the same object.
    if "IDENTICAL" not in r.stdout or not os.path.exists(out):
        last = (r.stdout.strip().splitlines() or ["no output"])[-1]
        raise Refused(f"the game's codec refused the new {name}: {last}")
    with open(out, "rb") as f:
        return f.read()


# ── tables ──────────────────────────────────────────────────────────────────────────────────
MANIFEST = os.environ.get("D1_DIM_MANIFEST_DIR", os.path.join(DATA, "manifest"))
ICONS = os.path.join(DATA, "icons")
# TIM (Destiny Item Manager, patched), built by tools/tim/build.py; served under /tim/ when the folder is there.
# A release has it beside this file.
TIM_DIR = os.environ.get("D1_TIM_DIR") or os.path.join(HERE if os.path.isdir(os.path.join(HERE, "tim")) else DATA, "tim")
TIM_TYPES = {".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".css": "text/css; charset=utf-8",
             ".json": "application/json", ".txt": "text/plain; charset=utf-8", ".wasm": "application/wasm", ".svg": "image/svg+xml",
             ".png": "image/png", ".jpg": "image/jpeg", ".ico": "image/x-icon", ".woff": "font/woff", ".woff2": "font/woff2"}
# The page may only talk to and load from the address it came from.
TIM_CSP = ("default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:; font-src 'self' data:; "
           "connect-src 'self' data:; worker-src 'self' blob:; object-src 'none'; base-uri 'self'; form-action 'self'; frame-ancestors 'none'")
_TIM_MANIFEST = re.compile(r"/data/d1/manifests/d1-manifest-(base|strings-[a-z-]{2,5})\.json")


def tim_file(path):
    """(file, content type, extra headers) for a /tim/ page file or the definitions it asks for, or None."""
    path = path.split("?", 1)[0]
    found = _TIM_MANIFEST.fullmatch(path)
    if found and os.path.isdir(TIM_DIR):  # the English strings stand in for the languages that are not downloaded
        name = "base" if found[1] == "base" else "strings-en"
        return os.path.join(MANIFEST, f"d1-manifest-{name}.json.gz"), "application/json", {"Content-Encoding": "gzip"}
    if not (path == "/tim" or path.startswith("/tim/")) or not os.path.isfile(os.path.join(TIM_DIR, "index.html")):
        return None
    parts = [p for p in path[4:].split("/") if p]
    if any(not re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_.\-]*", p) for p in parts):
        return None
    file = os.path.join(TIM_DIR, *parts)
    if not os.path.isfile(file):
        if parts and "." in parts[-1]:
            return None
        file = os.path.join(TIM_DIR, "index.html")  # the page's own routes
    return file, TIM_TYPES.get(os.path.splitext(file)[1].lower(), "application/octet-stream"), {"Content-Security-Policy": TIM_CSP}


DAMAGE = {1: "Kinetic", 2: "Arc", 3: "Solar", 4: "Void"}
# Stats shown on the detail panel, in this order when the item has them.
SHOWN_STATS = ["Attack", "Defense", "Light", "Impact", "Rate of Fire", "Range", "Stability", "Reload", "Magazine",
               "Charge Rate", "Blast Radius", "Velocity", "Speed", "Efficiency", "Energy", "Intellect", "Discipline",
               "Strength", "Durability", "Boost"]


def load_manifest():
    """Bungie's public Destiny 1 item database (DIM's archive), when it has been downloaded: by item hash."""
    import gzip
    import zlib
    try:
        with gzip.open(os.path.join(MANIFEST, "d1-manifest-base.json.gz")) as f:
            base = json.load(f)
        with gzip.open(os.path.join(MANIFEST, "d1-manifest-strings-en.json.gz")) as f:
            text = json.load(f)
    except (OSError, ValueError, EOFError, zlib.error):  # missing, or a download that did not finish
        return {}
    if "DestinyInventoryItemDefinition" not in base or "DestinyInventoryItemDefinition" not in text:
        return {}
    stat_names = {int(k): v.get("statName", "") for k, v in text.get("DestinyStatDefinition", {}).items()}
    buckets = {int(k): v.get("bucketIdentifier") or ""
               for k, v in base.get("DestinyInventoryBucketDefinition", {}).items()}
    out = {}
    for key, d in base["DestinyInventoryItemDefinition"].items():
        t = text["DestinyInventoryItemDefinition"].get(key, {})
        stats = {}
        for h, v in (d.get("stats") or {}).items():
            n = stat_names.get(int(h))
            if n in SHOWN_STATS and (v.get("value") or v.get("maximum")):
                lo, hi = v.get("minimum", 0), v.get("maximum", 0)
                stats[n] = f"{lo}-{hi}" if lo != hi else str(v.get("value", hi))
        icon = os.path.basename(d.get("icon") or "") if d.get("hasIcon") else ""
        banner = os.path.basename(d.get("secondaryIcon") or "")  # an emblem's full banner
        if banner == "missing_icon.png":  # Bungie's placeholder for items that have no banner
            banner = ""
        # The English file leaves out names that are the same in every language (the shader Blacksmith);
        # the base file has them, and "###..." where the game hides one.
        base_name = d.get("itemName") or ""
        if base_name.startswith("###"):
            base_name = ""
        out[int(key)] = {
            "banner": banner,
            "name": (t.get("itemName") or base_name).strip(),
            "type": t.get("itemTypeName") or d.get("itemTypeName") or "",
            "about": t.get("itemDescription") or "", "icon": icon,
            "damage": next((DAMAGE[x] for x in d.get("damageTypes") or [] if x in DAMAGE), ""),
            "stats": [[n, stats[n]] for n in SHOWN_STATS if n in stats],
            # The item's own bucket, from Bungie's data. The container it is served in
            # (items.tsv) is a vendor page, not the item's kind.
            "bucket": buckets.get(d.get("bucketTypeHash"), ""),
            "bucket_hash": d.get("bucketTypeHash") or 0,
        }
    return out


# Whether the public names are there, and what to tell the page when they are not.
NAMES_STATUS = {"names": False, "message": ""}
NO_FETCH = lambda: HOSTED or os.environ.get("D1_ITEM_MANAGER_NO_FETCH") == "1"  # offline: never touch the network (hosted mode: always)


def ensure_names(say=print):
    """Make sure the public item names are in the manifest folder: download them once when missing
    (manifest_fetch.py: DIM's archive, checksum-checked). Never raises; the outcome is in NAMES_STATUS."""
    import manifest_fetch
    if manifest_fetch.missing(MANIFEST):
        if NO_FETCH():
            NAMES_STATUS["message"] = ("Item names are not downloaded on Our servers." if HOSTED else
                                       "Item names are not downloaded (downloads are switched off by D1_ITEM_MANAGER_NO_FETCH).")
            return False
        ok, message = manifest_fetch.fetch(MANIFEST, say=say)
        NAMES_STATUS["message"] = "" if ok else message
        if not ok:
            say(message)
        return ok
    NAMES_STATUS["message"] = ""
    return True


def load_behind():
    """This PC, behind a page that is already up: the item list, then the names when they are not downloaded yet."""
    global LOAD_ERROR
    import manifest_fetch
    try:
        first = bool(manifest_fetch.missing(MANIFEST)) and not NO_FETCH()
        NAMES_STATUS.update(busy=first, message="Downloading the item names (about 3 MB, once)..." if first else "")
        reload_items()
        LOADED.set()
        if first or NO_FETCH():
            ensure_names()
        if first:
            reload_items()
    except Exception as e:
        LOAD_ERROR = f"The item list could not be read ({type(e).__name__}: {e})."
        print(f"D1 item manager: {LOAD_ERROR}")
    finally:
        NAMES_STATUS["busy"] = False
        LOADED.set()


def reload_items():
    """Read the item list again (after the names were downloaded)."""
    global ITEMS, _ITEMS_GZIP
    items = load_items()
    named = sum(1 for i in items.values() if i["name"])
    with _ITEMS_LOCK:
        ITEMS = items  # A concurrent /api/items can finish reading the previous list.
        _ITEMS_GZIP = None
        NAMES_STATUS["names"] = bool(named)
    return {"items": len(items), "named": named}


# Icons come from Bungie's public site on first use and are kept in ICONS. With no internet the page shows
# the letters it always showed; a failed name or an unreachable site is not asked again for a while.
ICON_NAME = re.compile(r"^[A-Za-z0-9_.\-]{1,80}\.(png|jpg)$")
_ICON_NET = {"ip": None, "down_until": 0.0, "missing": {}, "lock": threading.Lock(), "slots": threading.BoundedSemaphore(4)}
# The few pictures the public item data keeps outside icon_net.ICON_DIR: currencies and damage types.
ICON_ELSEWHERE = dict.fromkeys(("glimmer.png", "silver.png", "legendarymark.png"), "/img/destiny_content/items/") | dict.fromkeys(
    ("kinetic.png", "arc.png", "thermal.png", "void.png"), "/img/destiny_content/damage_types/")
ICON_RETRY_SECONDS = 300
ICON_OFFLINE_SECONDS = 60


def lazy_icon(name):
    """Download one icon into ICONS if it is not there. True when it is there afterwards."""
    path = os.path.join(ICONS, name)
    if os.path.isfile(path):
        return True
    if HOSTED or NO_FETCH() or not ICON_NAME.match(name):
        return False
    import http.client
    import icon_net
    now = time.time()
    net = _ICON_NET
    if now < net["down_until"] or now < net["missing"].get(name, 0.0):
        return False
    with net["slots"]:
        try:
            with net["lock"]:
                if net["ip"] is None:
                    net["ip"] = icon_net.real_address()
            os.makedirs(ICONS, exist_ok=True)
            conn = icon_net.Connection(net["ip"], timeout=15)
            try:
                status = icon_net.get_icon(conn, ICON_ELSEWHERE.get(name, icon_net.ICON_DIR) + name, path)
            finally:
                conn.close()
        except (OSError, http.client.HTTPException):
            net["ip"] = None
            net["down_until"] = time.time() + ICON_OFFLINE_SECONDS
            return False
    if status != 200:
        net["missing"][name] = time.time() + ICON_RETRY_SECONDS
    return status == 200


FIXTURES = os.path.join(REPO, "ps4", "fixtures", "56578")


def client_buckets(names, manifest):
    """Where the game keeps each item: the responder's own rule (d1-responder content::bucket_of).

    items.tsv's bucket column disagrees with the game for about half of the items vendors sell, so
    it is not used for placement. The game's bucket is taken where a vendor sale (or its price) or
    the starting kit states it; otherwise Bungie's bucket is translated to the game's number through
    the pairs those rows give, kept only where every pair agrees. Anything else is not placed."""
    by_content = {}
    with open(os.path.join(FIXTURES, "vendor", "vendor-sales.tsv"), encoding="utf-8") as f:
        for line in f:
            if line.startswith("#") or line.startswith("vendor"):
                continue
            p = line.rstrip("\n").split("\t")
            if len(p) < 7:
                continue
            try:
                by_content[int(p[3])] = int(p[4], 16)
            except ValueError:
                continue
            for cost in p[6].split(","):
                q = cost.split(":")
                if cost != "-" and len(q) >= 3:
                    try:
                        by_content[int(q[0])] = int(q[2], 16)
                    except ValueError:
                        pass
    with open(os.path.join(FIXTURES, "characters", "starting-kit-lists.json"), encoding="utf-8") as f:
        for cls in json.load(f)["data"]:
            for i in cls["items"] + cls["alternate_items"]:
                by_content.setdefault(i["index"], i["bucket"])
    pairs = {}
    for c, b in by_content.items():
        h = names.get(c, ("", ""))[0]
        mb = manifest.get(int(h, 16), {}).get("bucket_hash") if h else None
        if not mb:
            continue
        pairs[mb] = b if pairs.get(mb, b) == b else None  # disagreeing rows: no translation
    by_manifest = {mb: b for mb, b in pairs.items() if b is not None}

    def bucket_of(content, bucket_hash):
        if content in by_content:
            return by_content[content]
        return by_manifest.get(bucket_hash)
    return bucket_of


def load_items():
    manifest = load_manifest()
    names = {}
    with open(NAMES, encoding="utf-8") as f:
        for line in f:
            p = line.rstrip("\n").split("\t")
            if len(p) > 1 and p[1].isdigit():
                names[int(p[1])] = (p[0], "")
    bucket_of = client_buckets(names, manifest)
    items = {}
    with open(os.path.join(SOCIAL, "items.tsv"), encoding="utf-8") as f:
        for line in f:
            if line.startswith("#") or line.startswith("content"):
                continue
            p = line.rstrip("\n").split("\t")
            c, bucket, tier, cls, flags, stack, kind = (int(x) for x in p[:7])
            h, name = names.get(c, ("", ""))
            m = manifest.get(int(h, 16), {}) if h else {}
            bucket = bucket_of(c, m.get("bucket_hash"))  # None: the game's bucket is not known
            first, count, scope = BUCKETS.get(bucket, (0, 0, -1))
            # A "Classified" item's manifest entry is blanked, so its class 0 is no answer, not Titan. Armour and
            # subclasses keep it: they do belong to one class, and which one is not known.
            if (m.get("name") or name).lower() == "classified" and cls == 0 and bucket not in (6, 7, 8, 9, 10, 11):
                cls = 3
            # Hosted: pictures are refused there, and asking for each one used up the relay's connection limit.
            icon, banner = ("", "") if HOSTED else (m.get("icon", ""), m.get("banner", ""))
            items[c] = {
                "content": c, "hash": h, "name": m.get("name") or name, "bucket": bucket,
                "slot": BUCKET_NAMES.get(bucket, "Unknown slot" if bucket is None else f"Other ({bucket})"), "tier": tier,
                "rarity": TIERS.get(tier, "None"), "cls": CLASSES.get(cls, "Any"),
                "instanced": bool(flags & 4), "equippable": bool(flags & 2), "stack": stack,
                "kind": kind, "givable": (scope == 0 and bucket in BUCKET_NAMES) or bucket in (31, 34, 35),
                "type": m.get("type", ""), "about": m.get("about", ""), "damage": m.get("damage", ""),
                "stats": m.get("stats", []), "icon_file": icon, "banner_file": banner,
                "item_bucket": m.get("bucket", ""),
            }
            items[c]["place"] = place_of(items[c])
            # Horns are single items in the game (the stored Duck Horn is an instance, and the
            # responder's character_create notes the manifest's storage for the horn is stale).
            if items[c]["type"] == "Horn":
                items[c]["instanced"] = True
                items[c]["equippable"] = True
    # audit_weapons.py / audit_items.py: what the game's own data says about each weapon and each
    # other equippable item (slot, model, object record, dyes, grid).
    for audit in ("weapon-audit.json", "item-audit.json"):
        try:
            with open(os.path.join(WORK, audit), encoding="utf-8") as f:
                for c, a in json.load(f).items():
                    if int(c) in items:
                        items[int(c)]["works"] = a["ok"]
                        items[int(c)]["problems"] = a["problems"]
                        # Not real equipment: the game gives it no equip slot (unreleased
                        # "Classified" entries) or it is an engram placeholder filed under an
                        # armour bucket (no model). Giving one only clutters the inventory.
                        it = items[int(c)]
                        if any("equipment entry 255" in p for p in a["problems"]) or (
                                "Engram" in (it["name"] or "") and any(p.startswith("no model") for p in a["problems"])):
                            it["givable"] = False
                            it["blocked"] = "The game can't equip this (no slot or no model in its data), so it isn't offered."

        except (OSError, ValueError):
            pass
    return items


ITEMS = {}
LOADED = threading.Event()  # cleared by main() until the item list is read: the page is up before that, and its requests wait here
LOADED.set()
LOAD_ERROR = ""
_ITEMS_GZIP = None
_ITEMS_LOCK = threading.Lock()


def _items_json():
    # The page asks for missing icons lazily and shows the item's letters if that fails.
    rows = [dict(i, icon=i["icon_file"], banner=i.get("banner_file", "")) for i in ITEMS.values()]
    rows.sort(key=lambda i: (999 if i["bucket"] is None else i["bucket"], -i["tier"], i["name"]))
    return json.dumps(rows).encode()


def _items_gzip():
    """Keep only the compressed catalog for this session, until the next reload."""
    global _ITEMS_GZIP
    with _ITEMS_LOCK:
        if _ITEMS_GZIP is None:
            _ITEMS_GZIP = gzip.compress(_items_json(), compresslevel=1, mtime=0)
        return _ITEMS_GZIP


# ── the store ───────────────────────────────────────────────────────────────────────────────
def store_file():
    store_dir = _store_dir()
    files = [f for f in os.listdir(store_dir) if f.startswith("account-") and f.endswith(".json")] if os.path.isdir(store_dir) else []
    if not files and HOSTED:
        raise Refused("No Guardian is saved for this session yet: sign in to the game once first.")
    if not files:
        raise Refused(
            f"No local Guardian store found yet in {store_dir}. In Destiny.exe Settings -> Servers choose 'This PC', "
            "launch Orbit, and sign in once (Item Manager works with This PC servers, not Our servers)."
        )
    return os.path.join(store_dir, sorted(files)[0])


def read_store():
    for _ in range(5):  # the responder replaces the file by rename; a read in between retries
        try:
            with open(store_file(), encoding="utf-8") as f:
                return json.load(f)
        except (json.JSONDecodeError, PermissionError, FileNotFoundError):
            time.sleep(0.2)
    raise Refused("the player store could not be read")


# The character the page shows (the picker), and the one signed in to the game: the responder writes
# the signed-on character to store-control.state.json beside its control file (D1_STORE_CONTROL).
# Changes go to the game only for the signed-in character, so none reaches the wrong one.
SELECTED = {"key": None}
RACES = {0: "Human", 1: "Awoken", 2: "Exo"}
GENDERS = {0: "Male", 1: "Female"}


def signed_in():
    """The character signed in to the game (its SOID as the store writes it), or None."""
    state_file = _state_path()
    if not state_file:
        return None
    try:
        with open(state_file, encoding="utf-8") as f:
            state = json.load(f)
        # Of an account's Guardians the one who plays; a responder from before there were several names the one it has.
        key = state.get("guardian") or state.get("character")
    except (OSError, ValueError):
        return None
    return key.lower() if key else None


def character(rec):
    if not rec.get("characters"):
        raise Refused("the store has no character yet")
    keys = {k.lower(): k for k in rec["characters"]}
    want = SELECTED["key"] or signed_in() or rec.get("playing")  # None: the first
    key = keys.get(want.lower()) if want else None
    key = key or sorted(rec["characters"])[0]
    return key, rec["characters"][key]


def require_signed_in(rec):
    """Changes only for the character signed in to the game."""
    key, _ = character(rec)
    on = signed_in()
    if on and key.lower() != on:
        raise Refused(f"that change is for {key}, but the game is signed in as {on}: "
                      "sign in as this character to change it (changes only go to the character you are playing)")
    return key


def characters():
    """Every stored character: identity, level, Light and emblem from its character record."""
    try:
        import dress_guardian as d
    except ImportError:
        d = None
    rec = read_store()
    on = signed_in()
    sel, _ = character(rec)
    out = []
    for key, c in sorted(rec.get("characters", {}).items()):
        row = {"key": key, "signed_in": key.lower() == on, "selected": key == sel}
        if d is None:
            row["error"] = "companion dress_guardian module not present"
            out.append(row)
            continue
        try:
            # D1: a Guardian made by character creation has no character record yet; its peer card
            # (roster "f0t1-") holds the same identity at +0x08, its level at +0x30 and its
            # equipment list at +0x218 (the record's +0x250 less 0x38).
            peer = next((r for r in c.get("roster", []) if r.get("name", "").startswith("f0t1-")), None)
            if c.get("character"):
                card = d.decode_any(d.CARD_TAG, base64.b64decode(c["character"]), "pick-card")
                level_at, equipment_at = 0x68, 0x250
            elif peer is not None:
                card = d.decode_any(d.PEER_TAG, base64.b64decode(peer["payload"]), "pick-peer")
                level_at, equipment_at = 0x30, 0x218
            else:
                raise ValueError("no character record or peer card yet")
            race, gender, cls = card[0x08], card[0x09], card[0x0A]
            row.update(race=RACES.get(race, f"race {race}"), gender=GENDERS.get(gender, ""), cls=CLASSES.get(cls, f"class {cls}"),
                       level=struct.unpack_from("<I", card, level_at)[0])
            if level_at == 0x68:
                row["light"] = next((struct.unpack_from("<I", card, 0x870 + 8 * i + 4)[0] for i in range(16) if card[0x870 + 8 * i] == 0), None)
            emblem = struct.unpack_from("<H", card, equipment_at + 64 * 12 + 8)[0]
            e = ITEMS.get(emblem, {})
            row.update(emblem=emblem, emblem_name=e.get("name", ""), emblem_icon=e.get("icon_file", ""), emblem_banner=e.get("banner_file", ""))
        except Exception as ex:  # a character without a record yet still shows
            row["error"] = _say(ex)[:120]
        out.append(row)
    return {"characters": out, "signed_in": on}


# Guardians kept aside: the responder saves the Guardian a create replaces (player-store/guardians/),
# and the launch setup (dress_guardian.py) puts a chosen one back at the next launch, keeping the one
# it replaces there in turn. GUARDIAN_SWAP names the file to put back.
def saved_guardians():
    try:
        import dress_guardian as d
    except ImportError:
        return []
    out = []
    store_dir = _store_dir()
    guardians_dir = os.path.join(store_dir, "guardians")
    swap_file = os.path.join(store_dir, "guardian-swap.json")
    try:
        pending = json.load(open(swap_file, encoding="utf-8")).get("file")
    except (OSError, ValueError):
        pending = None
    for name in sorted(os.listdir(guardians_dir), reverse=True) if os.path.isdir(guardians_dir) else []:
        if not name.endswith(".json"):
            continue
        row = {"file": name, "pending": name == pending}
        try:
            with open(os.path.join(guardians_dir, name), encoding="utf-8") as f:
                c = json.load(f)
            card = d.decode_any(d.CARD_TAG, base64.b64decode(c["character"]), "saved-card")
            row.update(race=RACES.get(card[0x08], ""), gender=GENDERS.get(card[0x09], ""), cls=CLASSES.get(card[0x0A], ""),
                       level=struct.unpack_from("<I", card, 0x68)[0],
                       saved=time.strftime("%d %b %H:%M", time.localtime(int(name.split("-")[0]))))
        except Exception as ex:
            row["error"] = _say(ex)[:120]
        out.append(row)
    return {"guardians": out}


def choose_saved_guardian(name):
    store_dir = _store_dir()
    guardians_dir = os.path.join(store_dir, "guardians")
    swap_file = os.path.join(store_dir, "guardian-swap.json")
    if HOSTED and not isinstance(name, str):
        raise Refused("no such saved Guardian")
    if not name or os.path.basename(name) != name or not os.path.exists(os.path.join(guardians_dir, name)):
        raise Refused("no such saved Guardian")
    if HOSTED:  # a plain file name of the folder's own: no dots-only names, no link, nothing from outside
        one = os.path.join(guardians_dir, name)
        if (not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]*\.json", name) or not os.path.isfile(one)
                or os.path.islink(one) or os.path.dirname(os.path.realpath(one)) != os.path.realpath(guardians_dir)):
            raise Refused("no such saved Guardian")
    _write_atomic(swap_file, json.dumps({"file": name}))
    return {"ok": True, "message": "That Guardian comes back at the next launch; the current one is kept in the saved list."}


def control(command):
    """One store command to the responder (D1_STORE_CONTROL); waits until it has taken it."""
    ctrl = _control_path()
    if not ctrl:
        raise Refused("D1_STORE_CONTROL is not set: launch the game with This PC servers or set D1_STORE_CONTROL")
    if not responder_running():
        raise Refused("the game's servers are not running: launch the game first")
    if HOSTED and os.path.exists(ctrl) and os.path.getsize(ctrl) > CONTROL_MAX:
        raise Busy("server busy")
    with open(W(ctrl), "a", encoding="utf-8") as f:
        f.write(command + "\n")
    for _ in range(20):
        time.sleep(0.25)
        if not os.path.exists(ctrl) or os.path.getsize(ctrl) == 0:
            return {"ok": True, "message": f"{command}: sent to the game"}
    return {"ok": True, "message": f"{command}: written; the servers will apply it within a few seconds"}


def withdraw(command):
    """Takes `command` back when the responder has not read it, so that it can't run later; True when it was still
    there. The game's own lines in that file (rewards, checkpoints) stay: they are written once."""
    ctrl = _control_path()
    mine = os.path.splitext(ctrl)[0] + ".back"
    try:
        os.replace(ctrl, W(mine))
    except OSError:
        return False
    time.sleep(0.05)  # whoever had the file open finishes its line, as the server waits when it takes the file
    with open(mine, encoding="utf-8") as f:
        lines = f.read().splitlines()
    found = command in lines
    if found:
        lines.remove(command)
    if lines:
        with open(W(ctrl), "a", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")
    os.remove(mine)
    return found


def name_file():
    return os.path.join(_store_dir(), "guardian-name.json")


def get_name():
    try:
        with open(name_file(), encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return {"name": "", "clan": ""}


# The clan the game shows is in the contact cards (0x808018B7, 80 B, stored as "f0t0-<soid>" and "f2t0-<soid>"): +0x10 is
# 27 UTF-16 units (26 and a NUL), +0x46 is 5 (4 and a NUL). Layout: d1-oracle/src/roster.rs OFF_CONTACT_NAME (0x10) and
# OFF_CONTACT_CLAN (0x46), build 56578. The responder keeps the roster inside
# the player store and has no store command for it, so the card is written into the store file itself, which
# is only safe while the responder is stopped (it holds the store in memory and saves it over the file).
CLAN_CARD_TAG, CLAN_CARD_BYTES = "0x808018B7", 0x50
CLAN_NAME_AT, CLAN_NAME_UNITS, CLAN_TAG_AT, CLAN_TAG_UNITS = 0x10, 27, 0x46, 5


def clip_utf16(text, max_units, what="text"):
    """`text` cut to at most `max_units` UTF-16 code units, never inside a surrogate pair. A lone surrogate
    (not valid text) is refused with a plain message."""
    out, used = [], 0
    for ch in text:
        try:
            n = len(ch.encode("utf-16-le")) // 2
        except UnicodeEncodeError:
            raise Refused(f"the clan {what} holds a character that is not valid text (a lone surrogate): remove it")
        if used + n > max_units:
            break
        out.append(ch)
        used += n
    return "".join(out)


def patch_clan_card(card, want):
    """Write {"name": clan name, "clan": tag} into a decoded roster card. Returns what changed (labels)."""
    changes = []
    for at, units, text, label in ((CLAN_NAME_AT, CLAN_NAME_UNITS, want.get("name"), "name"),
                                   (CLAN_TAG_AT, CLAN_TAG_UNITS, want.get("clan"), "tag")):
        if text is None:
            continue
        text = clip_utf16(text, units - 1, label)  # units, not characters; the last unit stays the NUL
        raw = text.encode("utf-16-le").ljust(units * 2, b"\0")
        if bytes(card[at:at + units * 2]) != raw:
            card[at:at + units * 2] = raw
            changes.append(f"clan {label}: {text!r}")
    if len(card) != CLAN_CARD_BYTES:
        raise Refused(f"the roster card is {len(card)} bytes after the clan was written, expected {CLAN_CARD_BYTES}: not saved")
    return changes


# D1: both contact cards carry the clan line: family 0/0 (f0t0, what the character screen's nameplate reads; it
# showed D1Guardian while f2t0 had the saved clan, 10 Dec) and family 2/0 (f2t0). Every one is written so they match.
CLAN_CARD_PREFIXES = ("f0t0-", "f2t0-")


def clan_roster_changes(c, want):
    """(changes, [(roster index, new payload)]) for one stored character: every contact card that differs."""
    changes, new = [], []
    for i, r in enumerate(c.get("roster", [])):
        if not r["name"].startswith(CLAN_CARD_PREFIXES):
            continue
        card = decode(CLAN_CARD_TAG, base64.b64decode(r["payload"]), "clan-card", CLAN_CARD_BYTES)
        got = patch_clan_card(card, want)
        if got:
            changes += [f"{r['name'][:4]} {g}" for g in got]
            new.append((i, encode(CLAN_CARD_TAG, bytes(card), "clan-card")))
    return changes, new


def clan_roster_change(c, want):
    """The first changed contact card (kept for callers that write one): (changes, (index, payload) or None)."""
    changes, new = clan_roster_changes(c, want)
    return changes, (new[0] if new else None)


def apply_clan():
    """Put the saved clan name and tag into the stored Guardian's roster card. Only while the servers are
    stopped. Returns (applied, message)."""
    if HOSTED:  # the store file is the responder's: nothing here writes it
        return False, NOT_AVAILABLE["error"]
    want = get_name()
    if not (want.get("name") or want.get("clan")):
        return False, "no clan saved"
    if servers_may_run():
        return False, "the servers are running (or could not be checked)"
    try:
        path = store_file()
    except Refused as e:
        return False, str(e)
    with open(path, encoding="utf-8") as f:
        rec = json.load(f)
    changed = False
    for c in rec.get("characters", {}).values():
        changes, new = clan_roster_changes(c, want)
        for i, payload in new:
            c["roster"][i]["payload"] = base64.b64encode(payload).decode()
            changed = True
    if not changed:
        return True, "the stored Guardian already has this clan"
    backup_store("pre-clan")
    rec["history"] = (rec.get("history", []) + [{"revision": rec.get("revision", 0) + 1, "at": int(time.time()),
                                                  "what": "item manager: clan name and tag"}])[-200:]
    rec["revision"] = rec.get("revision", 0) + 1
    tmp = path + ".tmp"
    with open(W(tmp), "w", encoding="utf-8") as f:
        json.dump(rec, f, indent=2)
    if servers_may_run():  # the game started while the card was being built: leave the store alone
        os.remove(W(tmp))
        return False, "the servers started meanwhile"
    shutil.copy2(path, W(path + ".prev"))
    os.replace(W(tmp), W(path))
    return True, "written into the stored Guardian"


CLAN_SEEN = {"applied": None}  # the (name, tag) last written or checked while the servers were stopped


def watch_clan():
    """A saved clan reaches the store once the servers are stopped, whenever that is: at once if they are
    already stopped, else when the game ends (the page can stay open). Safe to call every few seconds."""
    if responder_running():
        CLAN_SEEN["applied"] = None  # a session may have rewritten the roster: look again after it
        return
    want = get_name()
    key = (want.get("name"), want.get("clan"))
    if key == CLAN_SEEN["applied"] or not any(key):
        return
    try:
        ok, _ = apply_clan()
    except Exception as e:  # keep trying at the next look; the saved file is untouched
        print(f"clan: {type(e).__name__}: {e}")
        return
    if ok:
        CLAN_SEEN["applied"] = key


def set_name(name, clan):
    """The clan name and clan tag (roster card). Saved to guardian-name.json in the store folder, then
    written into the stored Guardian at once when the servers are stopped, or as soon as they stop (the
    responder keeps the store in memory while the game runs). The player's own name is the sign-in name
    (users.json shadnet_npid), which this does not change. The file keeps the keys "name" (clan name)
    and "clan" (clan tag) so files saved before stay valid."""
    if HOSTED:
        raise Refused(NOT_AVAILABLE["error"])
    name, clan = clip_utf16((name or "").strip(), CLAN_NAME_UNITS - 1, "name"), clip_utf16((clan or "").strip(), CLAN_TAG_UNITS - 1, "tag")
    store_dir = _store_dir()
    os.makedirs(W(store_dir), exist_ok=True)
    tmp = name_file() + ".tmp"
    with open(W(tmp), "w", encoding="utf-8") as f:
        json.dump({"name": name, "clan": clan}, f)
    os.replace(W(tmp), W(name_file()))
    CLAN_SEEN["applied"] = None
    what = f"Clan saved as {name or '(no name)'}" + (f" [{clan}]" if clan else "")
    if responder_running():
        return {"ok": True, "applied": False, "message": what + ". The game is running, so it is written into your Guardian "
                "when the servers stop (keep this page open) and shows at the next launch."}
    try:
        ok, why = apply_clan()
    except Refused as e:
        return {"ok": False, "error": what + f", but it could not be written into the Guardian: {e}"}
    if not ok:
        return {"ok": True, "applied": False, "message": what + f". Not written into a Guardian yet: {why}."}
    return {"ok": True, "applied": True, "message": what + ": written into your Guardian; it shows at the next launch."}


# The player's own name is the name the emulator signs in with (D1_PLAYER_NAME; the local servers are told the same
# with --npid). The launcher keeps it in launcher.env, beside its Settings window's keys, and a This PC session takes it
# from there (Start-D1Session.ps1). The same rule as the boot: 3-16 letters, digits, _ or -.
PLAYER_NAME_RE = re.compile(r"^[A-Za-z0-9_-]{3,16}$")


def launcher_env():
    base = os.environ.get("APPDATA") or os.path.join(os.path.expanduser("~"), ".config")
    return str(d1paths.user_folder(base) / "launcher.env")


def get_player_name():
    if HOSTED:  # a shared host's user config is not this session's to read
        return ""
    try:
        with open(launcher_env(), encoding="utf-8-sig") as f:
            for line in f:
                k, _, v = line.strip().partition("=")
                if k.strip() == "D1_PLAYER_NAME":
                    return v.strip()
    except OSError:
        pass
    return ""


def set_player_name(name):
    if HOSTED:
        raise Refused(NOT_AVAILABLE["error"])
    name = (name or "").strip()
    if name and not PLAYER_NAME_RE.match(name):
        return {"ok": False, "error": "A player name is 3-16 letters, digits, _ or - (no spaces)."}
    path = launcher_env()
    try:
        with open(path, encoding="utf-8-sig") as f:
            lines = f.read().splitlines()
    except OSError:
        lines = []
    lines = [l for l in lines if l.strip().partition("=")[0].strip() != "D1_PLAYER_NAME"]
    if name:
        lines.append(f"D1_PLAYER_NAME={name}")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path + ".tmp", "w", encoding="utf-8", newline="\r\n") as f:
        f.write("\n".join(lines) + "\n")
    os.replace(path + ".tmp", path)
    shown = name or "D1Guardian (the default)"
    return {"ok": True, "message": f"Player name saved as {shown}; it shows from the next launch."}


def set_xp(kind, value):
    if HOSTED:  # a whole number the game's 32-bit field holds
        try:
            if isinstance(value, bool) or not isinstance(value, (int, str)):
                raise ValueError
            value = int(value)
        except ValueError:
            raise BadRequest("bad value")
        if not 0 <= value <= 2 ** 32 - 1:
            raise BadRequest("bad value")
    rec = read_store()
    require_signed_in(rec)
    value = max(0, int(value))
    if kind == "guardian":
        return control(f"set-xp {value}")
    if kind == "subclass":
        return control(f"subclass-xp {value}")
    raise Refused("unknown XP kind")


def xp_state(rec, obj):
    """Guardian XP (progression 117) and the equipped subclass's XP, with their caps and levels."""
    import dress_guardian as d
    out = {}
    n = struct.unpack_from("<I", obj, d.PROG_COUNT)[0] & 0x7F
    prog = {struct.unpack_from("<H", obj, d.PROG_AT + d.PROG_STRIDE * k + 12)[0]: struct.unpack_from("<I", obj, d.PROG_AT + d.PROG_STRIDE * k)[0] for k in range(n)}
    with open(d.CURVES, encoding="utf-8") as f:
        steps = next(([int(x) for x in l.rstrip(chr(10)).split(chr(9))[-1].split(",")] for l in f if chr(9) + "character_level" + chr(9) in l), [])
    xp = prog.get(117, 0)
    total, level = 0, 0
    for st in steps:
        total += st
        if xp < total:
            break
        level += 1
    out["guardian"] = {"xp": xp, "cap": sum(steps), "level": level}
    _, c = character(rec)
    sub = equipped(obj)[0]
    item = next((i for i in c.get("items", []) if int(i["soid"], 16) == sub), None)
    if item:
        el = decode(ITEM_TAG, base64.b64decode(item["element"]), "item", ELEMENT_BYTES)
        content = struct.unpack_from("<H", el, 0x24)[0]
        got = d.grid_progression(int(ITEMS.get(content, {}).get("hash", "0"), 16))
        out["subclass"] = {"xp": struct.unpack_from("<I", el, 0x38)[0], "cap": got[1] if got else None,
                           "name": ITEMS.get(content, {}).get("name", ""), "index": struct.unpack_from("<H", el, 0x44)[0]}
    return out


def current_profile(rec):
    _, c = character(rec)
    if not c.get("profile"):
        raise Refused("the store has no profile yet: sign in first")
    return decode(PROFILE_TAG, base64.b64decode(c["profile"]), "profile", PROFILE_BYTES)


def entry(obj, slot):
    e = SLOTS + 32 * slot
    return struct.unpack_from("<H", obj, e)[0], struct.unpack_from("<Q", obj, e + 8)[0], struct.unpack_from("<I", obj, e + 0x10)[0]


def equipped(obj):
    return [struct.unpack_from("<Q", obj, EQUIPPED + 8 * i)[0] for i in range(20)]


# ── equip checks ────────────────────────────────────────────────────────────────────────────
def bucket_of_slot(slot):
    """The character bucket a profile inventory slot belongs to, or None for the vault's."""
    for b, (first, count, scope) in BUCKETS.items():
        if scope == 0 and first <= slot < first + count:
            return b
    return None


def instance_slot(obj, inst):
    """The inventory slot an instance occupies, or None (the game can leave an equipped item unslotted)."""
    for s in range(340):
        if entry(obj, s)[1] == inst:
            return s
    return None


CLASS_NAMES = ("Titan", "Hunter", "Warlock")
# The class byte of the character record (the profile's identity {race, gender, class} at +0x08, the
# same look the roster cards carry).
LOOK_CLASS_AT = 0x0A


def _gear_class(obj):
    """The class of the first equipped class-locked piece (subclass first, then armour), or None."""
    for inst in equipped(obj)[:6]:
        if not inst:
            continue
        s = instance_slot(obj, inst)
        if s is None:
            continue
        cls = ITEMS.get(entry(obj, s)[0], {}).get("cls")
        if cls in CLASS_NAMES:
            return cls
    return None


def guardian_class(obj):
    """The Guardian's class. What it wears decides when it wears any class-locked piece (subclass
    first, then armour): the record's class byte is only written by a created look, so on an older or
    seeded store it can be the fixture's, and a legitimate Hunter must not be refused Hunter items.
    With nothing class-locked worn, the record's byte counts only when it was provably written (a
    class other than 0, or a customization that is not all zero); otherwise None: unknown."""
    gear = _gear_class(obj)
    if gear:
        return gear
    if len(obj) > LOOK_CLASS_AT and obj[LOOK_CLASS_AT] < len(CLASS_NAMES):
        written = obj[LOOK_CLASS_AT] != 0 or any(obj[LOOK_CLASS_AT + 2:LOOK_CLASS_AT + 0x1E])
        if written:
            return CLASS_NAMES[obj[LOOK_CLASS_AT]]
    return None


def check_equip(obj, slot, mine=None):
    """The array index, instance and table row for a carried slot, or Refused with the reason.

    Mirrors the responder's own in-game equip rules (d1-responder inventory_ops::equip): it must be
    a carried, instanced, equippable item whose bucket has a known equipped index, of the Guardian's
    class, and the game allows one exotic weapon and one exotic armour piece at a time.
    """
    if not 0 <= slot < 340:
        raise Refused("no such slot")
    content, inst, _ = entry(obj, slot)
    if content == 0xFFFF or not inst:
        raise Refused("that slot holds no instanced item")
    d = ITEMS.get(content)
    if not d:
        raise Refused(f"item {content} is not in the item table")
    label = d["name"] or f"Item #{content}"
    if not d["equippable"]:
        raise Refused(f"{label} is not equippable")
    bucket = bucket_of_slot(slot)
    if bucket is None:
        raise Refused(f"slot {slot} is not a character bucket")
    if bucket == SUBCLASS:
        raise Refused("equip subclasses in the game's subclass screen: the server then rebuilds your abilities from it")
    index = EQUIP_INDEX.get(bucket)
    if index is None:
        raise Refused(f"{d['slot']} has no known equipment slot yet")
    cls = d.get("cls")
    if cls in ("Titan", "Hunter", "Warlock"):
        mine = mine or guardian_class(obj)
        if mine is None:
            raise Refused("cannot tell your Guardian's class yet (no class gear is equipped)")
        if mine != cls:
            raise Refused(f"{label} is {cls} gear; your Guardian is a {mine}")
    if d["tier"] == 6 and (bucket in WEAPON_BUCKETS or bucket in ARMOR_BUCKETS):
        kind = WEAPON_BUCKETS if bucket in WEAPON_BUCKETS else ARMOR_BUCKETS
        for other in equipped(obj):
            if not other or other == inst:
                continue
            s = instance_slot(obj, other)
            if s is None or bucket_of_slot(s) not in kind:
                continue
            od = ITEMS.get(entry(obj, s)[0], {})
            if od.get("tier") == 6:
                raise Refused(f"only one exotic {'weapon' if kind is WEAPON_BUCKETS else 'armour piece'} at a time: "
                              f"{od['name'] or 'another exotic'} is equipped")
    return index, inst, d


TASKLIST_FAILED = [False]  # the last tasklist call (Linux: the /proc read) failed, so "not running" was not known


def _proc_responder(proc="/proc", name="d1-responder"):
    """True when a process called `name` (d1-responder) runs (/proc/<pid>/comm, Linux); None when /proc cannot be read, which is not an answer."""
    try:
        pids = [n for n in os.listdir(proc) if n.isdigit()]
    except OSError:
        return None
    for pid in pids:
        try:
            with open(os.path.join(proc, pid, "comm"), encoding="utf-8", errors="replace") as f:
                if f.read().strip() == name:
                    return True
        except OSError:
            continue  # the process ended meanwhile
    return False


def _pgrep_responder(name="d1-responder"):
    """The same on macOS, which has no /proc: pgrep ends with 0 when it finds one and 1 when it does not."""
    try:
        code = subprocess.run(["pgrep", "-x", name], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode
    except OSError:
        return None
    return {0: True, 1: False}.get(code)


def responder_running():
    if HOSTED:  # no /proc scan: the host's alive file says it, and without one the set runs as long as this does
        TASKLIST_FAILED[0] = False
        alive = os.environ.get("D1_RESPONDER_ALIVE_FILE")
        return True if not alive else os.path.exists(alive)
    found = process_running("d1-responder")
    TASKLIST_FAILED[0] = found is None  # not knowing is kept apart: it counts as running (servers_may_run)
    return bool(found)


def process_running(name):
    """True when a program called `name` runs on this PC, None when that cannot be told."""
    if os.name != "nt":
        return _proc_responder(name=name) if sys.platform.startswith("linux") else _pgrep_responder(name)
    try:
        r = subprocess.run(["tasklist", "/FI", f"IMAGENAME eq {name}.exe", "/NH"], capture_output=True, text=True,
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    except OSError:
        return None
    return f"{name}.exe" in r.stdout if r.returncode == 0 else None


def servers_may_run():
    """True when the responder runs or tasklist (Linux: /proc) could not say: a store write then waits."""
    return responder_running() or TASKLIST_FAILED[0]


def guardian():
    rec = read_store()
    key, c = character(rec)
    obj = current_profile(rec)
    worn = set(equipped(obj)) - {0}
    levels = {}
    has_grid = set()  # D1: items with perks to choose (a talent grid)
    for it in c.get("items", []):
        try:
            el = decode(ITEM_TAG, base64.b64decode(it["element"]), "item", ELEMENT_BYTES)
            levels[int(it["soid"], 16)] = struct.unpack_from("<i", el, 0x18)[0]
            if struct.unpack_from("<H", el, 0x58)[0] != 0xFFFF:
                has_grid.add(int(it["soid"], 16))
        except Refused:
            pass
    mine = guardian_class(obj)
    held = []
    for bucket, (first, count, scope) in BUCKETS.items():
        if scope != 0:
            continue
        for slot in range(first, first + count):
            content, inst, qty = entry(obj, slot)
            if content == 0xFFFF:
                continue
            d = ITEMS.get(content, {})
            try:
                check_equip(obj, slot, mine)
                can, why = True, ""
            except Refused as e:
                can, why = False, str(e)
            sub = PADLOCK_SUBS.get(bucket)
            padlocked = sub is not None and obj[PADLOCK_COMPLETIONS + sub] != 2
            held.append({
                "padlocked": padlocked,
                "slot": slot, "content": content, "name": d.get("name") or f"Item #{content}",
                "where": BUCKET_NAMES.get(bucket, f"Bucket {bucket}"), "rarity": d.get("rarity", "None"),
                "instance": f"{inst:#x}" if inst else "", "quantity": qty, "equipped": inst in worn,
                "level": levels.get(inst), "can_equip": can, "equip_reason": why, "perks": inst in has_grid and has_choices(content),
            })
    held.sort(key=lambda h: h["slot"])
    try:
        xp = xp_state(rec, obj)
    except Exception as e:
        xp = {"error": _say(e)[:160]}
    on = signed_in()
    push_path = _push_path()
    return {"character": key, "signed_in": on, "editable": not on or key.lower() == on, "xp": xp, "display": get_name(), "player_name": get_player_name(),
            "revision": rec.get("revision"), "held": held, "running": responder_running(),
            "pending": bool(push_path) and os.path.exists(push_path), "saved": os.path.isdir(SAVED_DIR)}


# ── changes ─────────────────────────────────────────────────────────────────────────────────
def next_soid(rec, obj):
    _, c = character(rec)
    seen = [int(i["soid"], 16) for i in c.get("items", [])]
    seen += [entry(obj, s)[1] for s in range(340)]
    state = os.path.join(DATA, "state.json")
    last = 0
    if os.path.exists(state):
        with open(state, encoding="utf-8") as f:
            last = int(json.load(f).get("last_soid", "0"), 16)
    soid = max([FIRST_SOID - 1, last] + [s for s in seen if s >= FIRST_SOID]) + 1
    if soid > (1 << 64) - 1:  # packed into an unsigned 64-bit instance field
        raise Refused("no more item instance IDs are available; nothing was written")
    os.makedirs(W(DATA), exist_ok=True)
    _write_atomic(state, json.dumps({"last_soid": f"{soid:#x}"}))
    return soid


_GRIDS = None


def grid_for(item_hash):
    """(grid index, active nodes) for an item hash string, or None (no grid, or not readable)."""
    global _GRIDS
    if not item_hash:
        return None
    try:
        import grids
        if _GRIDS is None:
            _GRIDS = grids.Grids(os.path.join(MANIFEST, "d1-manifest-base.json.gz"))
        return _GRIDS.for_item(int(item_hash, 16))
    except Exception as e:  # a grid that cannot be read leaves the item bare, as before
        print(f"grid for {item_hash}: {e}")
        return None


def element_template(rec):
    """A decoded item element to start from: one of the Guardian's own without a talent grid."""
    _, c = character(rec)
    for it in c.get("items", []):
        el = decode(ITEM_TAG, base64.b64decode(it["element"]), "template", ELEMENT_BYTES)
        if struct.unpack_from("<H", el, 0x58)[0] == 0xFFFF:
            return el
    raise Refused("the Guardian has no item to model a new one on")


def session_has_store():
    """True when the running responder keeps a player store (D1_STORE=1, as the responder reads it).

    Read from this process's environment, else from the newest run folder's server env. Without the
    store the responder records nothing, so the store file on disk is not the live profile and a push
    built from it would replace the game's own. Not found means not on."""
    if HOSTED:  # the host runs the responder with its store (D1_STORE_DIR is required)
        return os.environ.get("D1_STORE", "1").strip() == "1"
    v = os.environ.get("D1_STORE") or _run_files().get("D1_STORE") or ""
    return v.strip() == "1"


def push(profile_obj, item, what):
    """Encode and hand to the responder; wait for the game to take it."""
    push_path = _push_path()
    if not push_path:
        raise Refused("D1_PROFILE_PUSH_FILE is not set: launch the game with This PC servers or set D1_PROFILE_PUSH_FILE")
    if not responder_running():
        raise Refused("the game's servers are not running: launch the game first")
    if not session_has_store():
        # A session without a player store (This PC from the first mission) serves the game's own
        # profile and records nothing: a profile built from the stored Guardian would replace it
        # (tester crash 0.1.12: no progressions, the post-game collector looked one up and faulted).
        raise Refused("this session has no saved Guardian, so items cannot be changed live and nothing was changed. "
                      "Items work in a session started from orbit with a saved Guardian")
    if os.path.exists(push_path):
        raise Refused("the last change is still waiting for the game (is it signed in?). Try again in a moment")
    import dress_guardian
    dress_guardian.ensure_progressions_present(profile_obj)
    open_held_slots(profile_obj)
    profile = encode(PROFILE_TAG, profile_obj, "profile")
    base = os.path.splitext(push_path)[0]
    if item:
        soid, el = item
        _write_atomic(base + ".item", encode(ITEM_TAG, el, "item"), tmp=push_path + ".tmp", binary=True)
        _write_atomic(base + ".soid", f"{soid:#x}", tmp=push_path + ".tmp")
    _write_atomic(push_path, profile, tmp=push_path + ".tmp", binary=True)
    for _ in range(40):  # the game's keep-alive comes every few seconds
        if not os.path.exists(push_path):
            return {"ok": True, "delivered": True, "message": what + ": sent to the game"}
        time.sleep(0.5)
    return {"ok": True, "delivered": False,
            "message": what + ": written, but the game has not picked it up yet (it will when it next talks to the server)"}


# ── stat rolls and item Light ───────────────────────────────────────────────────────────────
# D1: an item's stats are not stored numbers. The client derives them from the element's level
# (+0x18) through the stat curves (ps4/fixtures/56578/items/stat-curves.json: Light/Defense/Attack
# 200 at level 40, 400 at level 60) and from its talent grid: random nodes pick their option and
# their stat records' weight from the 8 roll bytes at +0x7E. 0x285924: option = byte % options;
# 0x286D77: weight = lerp(min, max, byte / 255). (The +0x88/+0x98 lists are the definition's own
# stat list, def+0x68, copied by the client's constructor; armour definitions have none.)
# A given item gets level 60 and roll bytes as near 255 as keeps every random node on the option
# it shows now (all bytes 0 = option 0, so a multiple of every option count: 252 for 3 and 4).
MAX_LIGHT_LEVEL = 60  # D1: 400 Attack/Defense, the cap; nothing here makes an item higher


def item_quality(offset):
    """The stat curves' quality bonus at curve offset +0x20 (every curve: -100 -> -10, 250 -> 25)."""
    return max(-10.0, min(25.0, offset / 10.0))


# D1: a Year 1 item's "Upgrade Damage" / "Upgrade Defense" nodes add a talent quality on top of its
# level (0x286890, the active nodes' share of its value, 0x26F400): 25, 30 or 40 on our Year 1 gear,
# so 400 showed as 425, 430 or 440 (the emulator's D1_QUALITY_PROBE=1, 11 Dec). Light leaves that
# term out, so cancelling it with the curve offset dropped Light instead (349). Those nodes carry no
# perk and no stat (manifest: every step affectsQuality, no perkHashes, no statHashes), so they are
# switched off: 400 Attack/Defense and 400 Light, every perk kept.
_UPGRADE_NODES = None


def upgrade_nodes(item_hash):
    """The item's pure quality nodes (Upgrade Damage / Upgrade Defense) by node index, from the manifest."""
    global _UPGRADE_NODES
    if _UPGRADE_NODES is None:
        with gzip.open(os.path.join(MANIFEST, "d1-manifest-base.json.gz")) as f:
            base = json.load(f)
        grids = {}
        for k, g in base["DestinyTalentGridDefinition"].items():
            grids[int(k)] = {n["nodeIndex"] for n in g.get("nodes", [])
                             if n.get("steps") and all(st.get("affectsQuality") and not st.get("perkHashes")
                                                       and not st.get("statHashes") for st in n["steps"])}
        _UPGRADE_NODES = {int(k): grids.get(d.get("talentGridHash") or 0, set())
                          for k, d in base["DestinyInventoryItemDefinition"].items()}
    return _UPGRADE_NODES.get(item_hash, set())


def cap_item_level(el):
    """An item above 400 (level +0x18 plus the quality at +0x20 over 60) becomes exactly 400:
    level 60, curve offset 0. True if changed. Same rule as the responder's cap_item_level."""
    level, offset = struct.unpack_from("<i", el, 0x18)[0], struct.unpack_from("<h", el, 0x20)[0]
    if level + item_quality(offset) <= MAX_LIGHT_LEVEL:
        return False
    struct.pack_into("<i", el, 0x18, MAX_LIGHT_LEVEL)
    struct.pack_into("<h", el, 0x20, 0)
    return True
ROLL_AT, ROLL_BYTES = 0x7E, 8
_RANDOM_OPTIONS = None


def random_options(item_hash):
    """The option counts of the item's random talent nodes (manifest), [] when it has none."""
    global _RANDOM_OPTIONS
    if _RANDOM_OPTIONS is None:
        with gzip.open(os.path.join(MANIFEST, "d1-manifest-base.json.gz")) as f:
            base = json.load(f)
        grids = {int(k): sorted({len(n.get("steps") or []) for n in g.get("nodes", []) if n.get("isRandom") and len(n.get("steps") or []) > 1})
                 for k, g in base["DestinyTalentGridDefinition"].items()}
        _RANDOM_OPTIONS = {int(k): grids.get(d.get("talentGridHash") or 0, []) for k, d in base["DestinyInventoryItemDefinition"].items()}
    return _RANDOM_OPTIONS.get(item_hash, [])


def best_roll(el, item_hash, level=MAX_LIGHT_LEVEL):
    """The given level (60) and a best-but-same-options roll for a decoded element with a talent grid. True if changed."""
    changed = cap_item_level(el)
    if struct.unpack_from("<H", el, 0x58)[0] == 0xFFFF:
        return changed
    # Exactly the level's value (60 is 400): no curve offset, and the Year 1 upgrade nodes off (upgrade_nodes).
    if struct.unpack_from("<i", el, 0x18)[0] != level or struct.unpack_from("<h", el, 0x20)[0] != 0:
        struct.pack_into("<i", el, 0x18, level)
        struct.pack_into("<h", el, 0x20, 0)
        changed = True
    for node in upgrade_nodes(item_hash):
        if node < 36 and el[0x5A + node] != 0:
            el[0x5A + node] = 0
            changed = True
    # Undo an earlier experiment (10 Dec) that put Intellect/Discipline/Strength (keys 5, 6, 7) into
    # the definition stat lists at +0x88/+0x98: keep only the other entries.
    count = struct.unpack_from("<H", el, 0x88)[0]
    if 0 < count <= 7 and struct.unpack_from("<I", el, 0x98)[0] == count:
        pairs = [(struct.unpack_from("<H", el, 0x8A + 2 * i)[0], struct.unpack_from("<I", el, 0x9C + 4 * i)[0]) for i in range(count)]
        kept = [p for p in pairs if p[0] not in (5, 6, 7)]
        if len(kept) != len(pairs):
            el[0x88:0x98] = bytes(16)
            el[0x98:0xB8] = bytes(32)
            struct.pack_into("<H", el, 0x88, len(kept))
            struct.pack_into("<I", el, 0x98, len(kept))
            for i, (k, v) in enumerate(kept):
                struct.pack_into("<H", el, 0x8A + 2 * i, k)
                struct.pack_into("<I", el, 0x9C + 4 * i, v)
            changed = True
    if not any(el[ROLL_AT:ROLL_AT + ROLL_BYTES]):
        step = 1
        for n in random_options(item_hash):
            step = step * n // __import__("math").gcd(step, n)
        best = 255 - 255 % step
        if best >= 200:  # else a middling roll: leave the bytes alone
            el[ROLL_AT:ROLL_AT + ROLL_BYTES] = bytes([best]) * ROLL_BYTES
            changed = True
    return changed


# ── perks (talent grids) ────────────────────────────────────────────────────────────────────
# D1: a held item's sights, scopes, perks (or a subclass's abilities) are its talent grid's nodes.
# The page lists them by column; a pick goes to the responder as `talent SOID NODE`, which runs the
# same code as a pick in game (802: player_store::apply_talent_node) and pushes the item. Node order
# is the manifest's nodeIndex: checked on Hawkmoon (grid 949), whose 16 manifest nodes fall into the
# game's exclusive sets column by column (sights 6-8, perks 3-5).
_TALENT_MANIFEST = None
CHOICE_GRIDS = {}  # grid hash -> True when an exclusive set offers two or more shown nodes


def has_choices(content):
    """True when the item's talent grid offers a choice (sights, perks, abilities): the Perks button."""
    try:
        _, items = talent_manifest()
    except (OSError, ValueError, KeyError):
        return False
    return CHOICE_GRIDS.get(items.get(int(ITEMS.get(content, {}).get("hash") or "0", 16), 0), False)


def talent_manifest():
    """{grid hash: [node, ...]} with names, and {item hash: grid hash}, kept after the first read."""
    global _TALENT_MANIFEST
    if _TALENT_MANIFEST is None:
        with gzip.open(os.path.join(MANIFEST, "d1-manifest-base.json.gz")) as f:
            base = json.load(f)
        with gzip.open(os.path.join(MANIFEST, "d1-manifest-strings-en.json.gz")) as f:
            strings = json.load(f).get("DestinyTalentGridDefinition", {})
        grids = {}
        for gh, g in base["DestinyTalentGridDefinition"].items():
            named = strings.get(gh, {}).get("nodes", [])
            nodes = []
            for i, n in enumerate(g.get("nodes", [])):
                step = (n.get("steps") or [{}])[0]
                text = (((named[i] or {}).get("steps") or [{}])[0] or {}) if i < len(named) else {}
                nodes.append({"node": n.get("nodeIndex", i), "column": n.get("column", -1), "row": n.get("row", 0),
                              "name": text.get("nodeStepName") or "", "about": text.get("nodeStepDescription") or "",
                              "icon": "" if HOSTED else os.path.basename(step.get("icon") or "")})
            shown = {n["node"] for n in nodes if n["column"] >= 0}
            choices = any(len([i for i in e.get("nodeIndexes", []) if i in shown]) > 1 for e in g.get("exclusiveSets", []))
            grids[int(gh)] = nodes
            CHOICE_GRIDS[int(gh)] = choices
        items = {int(k): d.get("talentGridHash") or 0 for k, d in base["DestinyInventoryItemDefinition"].items()}
        _TALENT_MANIFEST = (grids, items)
    return _TALENT_MANIFEST


def held_element(rec, obj, slot):
    """(instance, decoded element, item definition) of the held item in `slot`."""
    content, inst, _ = entry(obj, slot)
    if content == 0xFFFF or not inst:
        raise Refused("that slot holds no single item")
    _, c = character(rec)
    it = next((i for i in c.get("items", []) if int(i["soid"], 16) == inst), None)
    if it is None:
        raise Refused("the store has no copy of that item yet (pick it up in game first)")
    return inst, decode(ITEM_TAG, base64.b64decode(it["element"]), "item", ELEMENT_BYTES), ITEMS.get(content, {})


def _slot_in_range(slot):
    if HOSTED and not 0 <= slot < 340:  # the range remove() takes
        raise Refused("no such slot")


def talent_grid(slot):
    _slot_in_range(slot)
    rec = read_store()
    obj = current_profile(rec)
    inst, el, d = held_element(rec, obj, slot)
    grid = struct.unpack_from("<H", el, 0x58)[0]
    if grid == 0xFFFF:
        raise Refused(f"{d.get('name') or 'this item'} has no perks to choose")
    active = el[0x5A:0x5A + 36]
    grids_, items = talent_manifest()
    nodes = grids_.get(items.get(int(d.get("hash") or "0", 16), 0), [])
    import talent_node
    sets = talent_node.sets_of(grid)
    no_set, set_of = sets["no_set"], sets["sets"]
    columns = {}
    for n in nodes:
        i = n["node"]
        if n["column"] < 0 or not 0 <= i < min(36, len(set_of)):
            continue
        choice = set_of[i] != no_set and sum(1 for x in set_of if x == set_of[i]) > 1
        columns.setdefault(n["column"], []).append(dict(n, active=bool(active[i]), choice=choice,
                                                        name=n["name"] or f"Node {i}"))
    return {"slot": slot, "instance": f"{inst:#x}", "name": d.get("name") or "", "grid": grid,
            "columns": [sorted(columns[k], key=lambda n: n["row"]) for k in sorted(columns)]}


def choose_talent(slot, node):
    _slot_in_range(slot)
    rec = read_store()
    require_signed_in(rec)
    obj = current_profile(rec)
    inst, el, d = held_element(rec, obj, slot)
    grid = struct.unpack_from("<H", el, 0x58)[0]
    if grid == 0xFFFF:
        raise Refused(f"{d.get('name') or 'this item'} has no perks to choose")
    if not 0 <= node < 36:
        raise Refused("no such perk")
    if el[0x5A + node] != 0:
        return {"ok": True, "message": "already active"}
    backup_store("pre-talent")
    r = control(f"talent {inst:#x} {node}")
    r["message"] = f"{d.get('name') or 'Item'}: perk chosen, sent to the game"
    return r


def _move_to_backup(source, stamp):
    """Publish a generation after the newest same-second name, never into a pruned gap.
    Manager requests run under LOCK; a store directory is not shared between manager processes.
    """
    os.makedirs(W(BACKUPS), exist_ok=True)
    pattern = re.compile(re.escape(stamp) + r"(?:-([0-9]+))?")
    newest = -1
    for name in os.listdir(BACKUPS):
        match = pattern.fullmatch(name)
        if match:
            newest = max(newest, int(match[1] or 0))
    index = newest + 1
    name = stamp if index == 0 else f"{stamp}-{index:08d}"
    dest = os.path.join(BACKUPS, name)
    if os.path.lexists(dest):
        raise FileExistsError("backup generation already exists")
    os.rename(W(source), W(dest))
    return dest


def _stage_store(dest):
    os.mkdir(W(dest))
    source = _store_dir()
    names = sorted(_store_jsons(source))
    for name in names:
        shutil.copy2(os.path.join(source, name), W(os.path.join(dest, name)))
    if sorted(os.listdir(dest)) != names or sorted(_store_jsons(source)) != names:
        raise Refused("the store changed while it was being copied; try again")


def backup_store(tag):
    """Make a complete, distinct snapshot before pruning older generations."""
    root = BACKUPS
    os.makedirs(W(root), exist_ok=True)
    with tempfile.TemporaryDirectory(dir=W(root), prefix=".staging-") as stage:
        copy = os.path.join(stage, "copy")
        _stage_store(copy)
        dest = _move_to_backup(copy, time.strftime(f"{tag}-%Y%m%d-%H%M%S"))
    old = sorted(d for d in os.listdir(root) if d.startswith(tag + "-"))
    for d in old[:-BACKUP_KEEP]:
        shutil.rmtree(W(os.path.join(root, d)), ignore_errors=True)
    if HOSTED:
        _prune_backups(root, BACKUP_KEEP)
    return dest


def equip(slot):
    """Point the item's equipped-array entry at it, exactly as the responder does for an in-game equip."""
    rec = read_store()
    require_signed_in(rec)
    obj = current_profile(rec)
    index, inst, d = check_equip(obj, slot)
    label = d["name"] or f"Item #{d['content']}"
    if equipped(obj)[index] == inst:
        return {"ok": True, "message": f"{label} is already equipped"}
    if not responder_running():
        raise Refused("the game's servers are not running: launch the game first")
    push_path = _push_path()
    if push_path and os.path.exists(push_path):
        raise Refused("the last change is still waiting for the game (is it signed in?). Try again in a moment")
    backup = backup_store("pre-equip")
    struct.pack_into("<Q", obj, EQUIPPED + 8 * index, inst)
    result = push(obj, None, f"{label} equipped in {d['slot']} (slot {slot})")
    result["backup"] = backup
    return result


# Account currencies: bucket -> the account inventory slot (the client's bucket table, scope 1).
# Given through the responder's `account-stack` control command, which sets the slot and pushes the
# account. Vanguard (32) and Crucible (33) Marks are character slots 278/279, given as stacks.
ACCOUNT_CURRENCY = {31: 308, 34: 309, 35: 310}


def give_currency(d, quantity):
    rec = read_store()
    require_signed_in(rec)
    slot = ACCOUNT_CURRENCY[d["bucket"]]
    held = rec.get("account", {}).get("slots", {}).get(str(slot))
    have = held[1] if held and held[0] == d["content"] else 0
    total = max(0, min(int(d["stack"]) if d["stack"] > 1 else 2_000_000_000, have + int(quantity)))
    r = control(f"account-stack {slot} {d['content']} {total}")
    r["message"] = f"{d['name']}: {have:,} -> {total:,}. " + r["message"]
    return r


MAX_GIVE_QUANTITY = 99_999


def give(content, quantity, level):
    if quantity < 1 or quantity > MAX_GIVE_QUANTITY:
        raise Refused(f"quantity must be between 1 and {MAX_GIVE_QUANTITY:,}")
    d = ITEMS.get(content)
    if not d:
        raise Refused(f"item {content} is not in the item table")
    if d.get("bucket") in ACCOUNT_CURRENCY:
        return give_currency(d, quantity)
    if d.get("blocked"):
        raise Refused(d["blocked"])
    if not d["givable"]:
        raise Refused(f"{d['slot']} items cannot be given yet (stage 1 covers what the character carries)")
    rec = read_store()
    require_signed_in(rec)
    obj = current_profile(rec)
    first, count, _ = BUCKETS[d["bucket"]]
    slots = range(first, first + count)
    label = d["name"] or f"Item #{content}"
    # Class-locked gear (subclasses, class armour, class weapons) belongs to one class:
    # never put a Hunter's cloak or subclass on a Titan (user, 15 Nov).
    cls = d.get("cls")
    if cls in ("Titan", "Hunter", "Warlock"):
        mine = guardian_class(obj)
        what = "subclass" if d["slot"] == "Subclass" else "gear"
        if mine is None:
            raise Refused(f"{label} is {cls} {what}, and your Guardian's class is not known yet: nothing class-locked is given until it is")
        if mine != cls:
            raise Refused(f"{label} is {cls} {what}; your Guardian is a {mine}")
    if d["instanced"]:
        slot = next((s for s in slots if entry(obj, s)[0] == 0xFFFF), None)
        if slot is None:
            raise Refused(f"{d['slot']} is full: remove something first")
        soid = next_soid(rec, obj)
        el = element_template(rec)
        struct.pack_into("<Q", el, 0x00, soid)
        struct.pack_into("<i", el, 0x18, level)
        cap_item_level(el)
        struct.pack_into("<H", el, 0x24, content)
        # Its talent grid with the default nodes: sights, scope, intrinsic trait (grids.py).
        g = grid_for(d.get("hash"))
        if g:
            import grids
            grids.apply(el, *g)
        if g:
            # A given item starts at its grid progression's cap (subclass, weapon or armour XP), so
            # every node can be chosen: with 0 XP a gun's other sights and barrels stayed locked
            # (observed 14 Nov). Index from the game's progression table.
            try:
                import dress_guardian
                got = dress_guardian.grid_progression(int(d.get("hash") or "0", 16))
            except ImportError:
                got = None
            if got:
                struct.pack_into("<I", el, 0x38, got[1])
                struct.pack_into("<H", el, 0x44, got[0])
        best_roll(el, int(d.get("hash") or "0", 16), level)  # the asked level and the best stat roll
        e = SLOTS + 32 * slot
        struct.pack_into("<H", obj, e, content)
        struct.pack_into("<Q", obj, e + 8, soid)
        # An instanced item's slot carries quantity 0, as the game's own profiles, the starter kit
        # and the Breach rifle pickup all have it (notes/ps4-56578-equip-2026-11-01.md).
        struct.pack_into("<I", obj, e + 0x10, 0)
        return push(obj, (soid, el), f"{label} given ({d['slot']}, slot {slot})")
    slot = next((s for s in slots if entry(obj, s)[0] == content), None)
    have = entry(obj, slot)[2] if slot is not None else 0
    if slot is None:
        slot = next((s for s in slots if entry(obj, s)[0] == 0xFFFF), None)
    if slot is None:
        raise Refused(f"{d['slot']} is full: remove something first")
    total = min(have + max(1, quantity), max(1, d["stack"]))
    e = SLOTS + 32 * slot
    struct.pack_into("<H", obj, e, content)
    struct.pack_into("<Q", obj, e + 8, 0)
    struct.pack_into("<I", obj, e + 0x10, total)
    return push(obj, None, f"{label} x{total} ({d['slot']})")


def remove(slot):
    rec = read_store()
    require_signed_in(rec)
    obj = current_profile(rec)
    if not 0 <= slot < 340:
        raise Refused("no such slot")
    content, inst, _ = entry(obj, slot)
    if content == 0xFFFF:
        raise Refused("that slot is already empty")
    if inst and inst in equipped(obj):
        raise Refused("that item is equipped: equip something else in the game first")
    empty = next((s for s in range(340) if entry(obj, s)[0] == 0xFFFF), None)
    e = SLOTS + 32 * slot
    if empty is not None:  # an empty slot exactly as the game's own profile has it
        x = SLOTS + 32 * empty
        obj[e:e + 32] = obj[x:x + 32]
    else:
        obj[e:e + 32] = b"\xff\xff" + bytes(30)
    name = ITEMS.get(content, {}).get("name") or f"Item #{content}"
    return push(obj, None, f"{name} removed")


def keep():
    """Copy the current Guardian's store files into the saved copy (the previous copy is backed up first)."""
    push_path = _push_path()
    if push_path and os.path.exists(push_path):
        raise Refused("a change is still waiting for the game: keep it once it has been delivered")
    read_store()
    parent = os.path.dirname(SAVED_DIR)
    os.makedirs(W(parent), exist_ok=True)
    with tempfile.TemporaryDirectory(dir=W(parent), prefix=".saving-") as stage:
        copy = os.path.join(stage, "copy")
        _stage_store(copy)
        previous = _move_to_backup(SAVED_DIR, time.strftime("%Y%m%d-%H%M%S")) if os.path.isdir(SAVED_DIR) else None
        try:
            os.rename(W(copy), W(SAVED_DIR))
        except OSError:
            if previous is not None and not os.path.lexists(SAVED_DIR):
                os.rename(W(previous), W(SAVED_DIR))
            raise
    if HOSTED and os.path.isdir(BACKUPS):
        _prune_backups(BACKUPS, BACKUP_KEEP)
    return {"ok": True, "message": "Kept: this Guardian is copied to saved-guardian (the previous copy is in saved-guardian-backups)"}


# ── the page ────────────────────────────────────────────────────────────────────────────────
def select_key(key):
    """The character the page picked. Hosted mode takes only a name the store already has."""
    if not HOSTED:
        return key or None
    if not key:
        return None
    if not isinstance(key, str) or not re.fullmatch(r"[A-Za-z0-9_.-]{1,64}", key):
        raise Refused("no such character")
    if key.lower() not in {k.lower() for k in read_store().get("characters", {})}:
        raise Refused("no such character")
    return key


# ── audit log ───────────────────────────────────────────────────────────────────────────────
def audit(action, key, item, result, now=None):
    """One line on stdout for a give / equip / delete request: UTC time, action, character key, item,
    result. The session's stdout is kept per session on the server. No names, no account ids."""
    stamp = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(now))
    line = " ".join(f"ITEM-AUDIT {stamp} action={action} character={key or '-'} item={item or '-'} result={result}".split())
    print(line[:300], flush=True)
    return line


def _audit_key():
    try:
        return character(read_store())[0]
    except Exception:
        return None


def _audit_slot_item(slot):
    """`content:N hash:H` of what a slot holds, or `slot:N` when it cannot be read."""
    try:
        content = entry(current_profile(read_store()), int(slot))[0]
        h = ITEMS.get(content, {}).get("hash")
        return f"content:{content}" + (f" hash:{h}" if h else "")
    except Exception:
        return f"slot:{slot}"


def audited(action, item, fn, *args):
    """Run `fn(*args)` and log the request with its result: ok, or refused with the reason."""
    key = _audit_key()
    try:
        out = fn(*args)
    except (Refused, BadRequest, Busy) as e:
        audit(action, key, item, f"refused: {e}")
        raise
    except Exception as e:
        audit(action, key, item, f"error: {type(e).__name__}")
        raise
    if isinstance(out, dict) and out.get("ok") is False:
        audit(action, key, item, f"refused: {out.get('error', '')}")
    else:
        audit(action, key, item, "ok")
    return out


MAKER_SCRIPT = os.path.join(REPO, "lab", "item-maker", "item_maker.py")  # in a checkout and in every release zip
MAKER = {"proc": None}


def _answers(port):
    try:
        socket.create_connection(("127.0.0.1", port), 0.3).close()
        return True
    except OSError:
        return False


def open_item_maker():
    """Start the item maker (lab/item-maker) unless its page is up already, and say where that is. It ends when this
    program does. This PC only."""
    if HOSTED:
        raise Refused(NOT_AVAILABLE["error"])
    port = int(os.environ.get("D1_ITEM_MAKER_PORT", "8779"))
    if not _answers(port):
        proc = MAKER["proc"]
        if proc is None or proc.poll() is not None:
            quiet = subprocess.DEVNULL if sys.stdout is None else None  # pythonw has no window to write to
            proc = MAKER["proc"] = subprocess.Popen([sys.executable, "-I", MAKER_SCRIPT, "--no-browser", "--parent", str(os.getpid())],
                                                    stdin=subprocess.DEVNULL, stdout=quiet, stderr=quiet)
        until = time.monotonic() + 15
        while not _answers(port):
            if proc.poll() is not None or time.monotonic() > until:
                raise Refused("the item maker did not start")
            time.sleep(0.1)
    return {"ok": True, "url": f"http://127.0.0.1:{port}"}


# Required and optional JSON fields. Keep and name-fetch deliberately take an empty object.
_POST_FIELDS = {
    "/api/give": ({"content": int}, {"quantity": int, "level": int}),
    "/api/remove": ({"slot": int}, {}), "/api/equip": ({"slot": int}, {}),
    "/api/talent": ({"slot": int, "node": int}, {}),
    "/api/keep": ({}, {}), "/api/names/fetch": ({}, {}),
    "/api/guardians/restore": ({"file": str}, {}),
    "/api/select": ({}, {"key": (str, type(None))}),  # an empty selection clears the picker
    "/api/player-name": ({"name": str}, {}),
    "/api/name": ({"name": str, "clan": str}, {}),
    "/api/xp": ({"kind": str, "value": int}, {}),
    "/api/item-maker": ({}, {}),
}


def validate_post(path, body):
    if not isinstance(body, dict):
        raise BadRequest("expected a JSON object")
    if path not in _POST_FIELDS:
        return
    required, optional = _POST_FIELDS[path]
    if not required.keys() <= body.keys() or body.keys() - required.keys() - optional.keys():
        raise BadRequest("unexpected or missing field")
    for key, value in body.items():
        expected = required.get(key) or optional[key]
        if expected is int:
            # Keep decimal-string compatibility, but do not coerce booleans or fractions.
            if type(value) is int:
                continue
            if isinstance(value, str):
                try:
                    int(value, 10)
                    continue
                except ValueError:
                    pass
        elif isinstance(value, expected):
            continue
        raise BadRequest("bad " + key)


def _items_encoding(headers):
    """Prefer gzip over the relay when offered. Identity is the fallback unless excluded (RFC 9110 §12.5.3)."""
    weights = {}
    for field in headers.get_all("Accept-Encoding", []):
        for entry in field.lower().split(","):
            coding, sep, param = entry.partition(";")
            coding = coding.strip()
            if coding == "x-gzip":
                coding = "gzip"
            if coding not in ("gzip", "identity", "*"):
                continue
            quality = 1
            if sep:
                match = re.fullmatch(r"q\s*=\s*(0(?:\.[0-9]{0,3})?|1(?:\.0{0,3})?)", param.strip())
                quality = float(match[1]) if match else 0
            weights[coding] = min(quality, weights.get(coding, 1))  # Honour a refusal even across repeated fields.
    compressed = weights.get("gzip", weights.get("*", 0))
    if compressed and compressed >= weights.get("identity", 0):
        return "gzip"
    if weights.get("identity", weights.get("*", 1)):
        return "identity"
    return None


class Handler(BaseHTTPRequestHandler):
    timeout = 60 if HOSTED else None  # a stalled client does not hold a hosted thread for ever

    def log_message(self, *a):
        pass

    def _send(self, code, body, kind="application/json", headers=()):
        data = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        for name, value in dict(headers).items():
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(data)

    def _send_items(self):
        headers = {"Vary": "Accept-Encoding"} if HOSTED else {}
        encoding = _items_encoding(self.headers) if HOSTED else "identity"
        if encoding is None:
            return self._send(406, b"", headers=headers)
        if encoding == "gzip":
            headers["Content-Encoding"] = "gzip"
            return self._send(200, _items_gzip(), headers=headers)
        return self._send(200, _items_json(), headers=headers)

    def _refuse(self, code, body):
        """Answer a request that is refused before its body was read. What was sent is read and dropped first (up to
        MAX_BODY, for at most a second): closing with it unread resets the connection, and the client can lose the answer."""
        self.close_connection = True
        try:
            left = min(int(self.headers.get("Content-Length", "0")), MAX_BODY)
        except ValueError:
            left = 0
        before = self.connection.gettimeout()
        until = time.monotonic() + 1
        try:
            while left > 0 and time.monotonic() < until:
                self.connection.settimeout(max(until - time.monotonic(), 0.01))
                got = self.rfile.read1(min(left, 65536))
                if not got:
                    break
                left -= len(got)
        except OSError:
            pass  # nothing more came: answer anyway
        finally:
            self.connection.settimeout(before)
        return self._send(code, body)

    def _local(self):
        if HOSTED:  # the browser reaches this through the relay client's own local port, which is not the port this one listens on
            return _local_host_port(self.headers.get("Host", "")) is not None
        return self.headers.get("Host", "") in (f"127.0.0.1:{PORT}", f"localhost:{PORT}")

    def _origin_ok(self):
        origin = self.headers.get("Origin", "")
        if HOSTED:  # a page on any other local port than the one this request came to cannot drive it
            port = _local_host_port(self.headers.get("Host", ""))
            return not origin or (port is not None and origin in (f"http://127.0.0.1:{port}", f"http://localhost:{port}"))
        return not origin or origin in (f"http://127.0.0.1:{PORT}", f"http://localhost:{PORT}")

    def _refuse_method(self):
        """PUT, PATCH, DELETE: nothing here changes state that way. Hosted: the same Host and Origin checks first."""
        if HOSTED:
            if not self._local() or not self._origin_ok():
                return self._refuse(403, {"error": "local only"})
            return self._refuse(405, {"ok": False, "error": "method not allowed"})
        self.send_error(501, "Unsupported method (%r)" % self.command)

    do_PUT = do_PATCH = do_DELETE = _refuse_method

    def _fail(self, e, plain):
        """An error nobody planned for. Hosted: a bare answer and the detail on stderr only."""
        if HOSTED:
            print(f"item manager: {self.command} {self.path.split('?')[0]}: {type(e).__name__}: {e}", file=sys.stderr)
            return self._send(500, {"ok": False, "error": "internal error"})
        return self._send(500, plain)

    def do_GET(self):
        if not self._local():
            return self._send(403, {"error": "local only"})
        if self.path.startswith("/api/"):
            LOADED.wait()
        try:
            if self.path in ("/", "/index.html"):
                with open(os.path.join(HERE, "index.html"), "rb") as f:
                    return self._send(200, f.read(), "text/html; charset=utf-8")
            if self.path == "/mark.png":  # the emblem, from tools/branding/render-mark.py
                with open(os.path.join(HERE, "mark.png"), "rb") as f:
                    return self._send(200, f.read(), "image/png")
            if self.path.startswith("/icon/"):
                if HOSTED:  # no download, and nothing from a name in the request
                    return self._send(403, NOT_AVAILABLE)
                name = os.path.basename(self.path)
                path = os.path.join(ICONS, name)
                if not os.path.isfile(path) and not lazy_icon(name):
                    return self._send(404, {"error": "no icon"})
                with open(path, "rb") as f:
                    return self._send(200, f.read(), "image/png" if name.endswith(".png") else "image/jpeg")
            page = tim_file(self.path)
            if page and os.path.isfile(page[0]):
                with open(page[0], "rb") as f:
                    return self._send(200, f.read(), page[1], page[2])
            if self.path in ("/tim", "/tim/"):  # not built here: this page does the same
                return self._send(302, b"", "text/plain", {"Location": "/"})
            if d1_platform.handles(self.path):
                with LOCK:
                    out = d1_platform.get(sys.modules[__name__], self.path)
                return self._send(200, out)
            if self.path == "/api/items":
                if LOAD_ERROR:
                    raise Refused(LOAD_ERROR)
                try:
                    return self._send_items()
                except (ConnectionError, TimeoutError):
                    self.close_connection = True  # The page went away. Don't try a second response.
                    return
            if self.path == "/api/guardian":
                with LOCK:
                    out = guardian()
                return self._send(200, out)
            if self.path.startswith("/api/talents?slot="):
                try:
                    slot = int(self.path.split("=", 1)[1])
                except ValueError:
                    if not HOSTED:
                        raise
                    raise Refused("no such slot")
                with LOCK:
                    out = talent_grid(slot)
                return self._send(200, out)
            if self.path == "/api/status":
                return self._send(200, dict(NAMES_STATUS, items=len(ITEMS), hosted=HOSTED, tim=tim_file("/tim/") is not None,
                                            maker=not HOSTED and os.path.isfile(MAKER_SCRIPT),
                                            disabled=list(HOSTED_DISABLED) if HOSTED else []))
            if self.path == "/api/guardians":
                return self._send(200, saved_guardians())
            if self.path == "/api/characters":
                with LOCK:
                    out = characters()
                return self._send(200, out)
            self._send(404, {"error": "not found"})
        except Refused as e:
            self._send(200, {"error": _say(e), "running": responder_running()})
        except Exception as e:  # shown on the page rather than lost in a console
            self._fail(e, {"error": f"{type(e).__name__}: {e}"})

    def do_POST(self):
        if not self._local() or not self._origin_ok():
            return self._refuse(403, {"error": "local only"})
        if HOSTED and self.headers.get("Content-Type", "").split(";")[0].strip().lower() != "application/json":
            # defence in depth: a plain form or text post (what a page on another site can send without a preflight) is never looked at
            return self._refuse(415, {"ok": False, "error": "unsupported media type"})
        try:
            try:
                size = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                size = -1
            if size < 0:
                return self._send(400, {"ok": False, "error": "bad Content-Length"})
            if size > MAX_BODY:
                left = min(size, 4 * MAX_BODY * 4)  # read what is sent and drop it, so the client gets the answer
                while left > 0:
                    got = self.rfile.read(min(left, 65536))
                    if not got:
                        break
                    left -= len(got)
                self.close_connection = True
                return self._send(413, {"ok": False, "error": "request too large"})
            raw = self.rfile.read(size)
            if HOSTED and self.path in ("/api/names/fetch", "/api/player-name", "/api/name", "/api/item-maker"):
                return self._send(403, NOT_AVAILABLE)
            try:
                body = json.loads(raw)
            except ValueError:
                return self._send(400, {"ok": False, "error": "bad request"})
            LOADED.wait()
            with LOCK:
                out = d1_platform.post(sys.modules[__name__], self.path, body) if d1_platform.handles(self.path) else self._route(body)
            if out is None:
                return self._send(404, {"error": "not found"})
            self._send(200, out)
        except Refused as e:
            self._send(200, {"ok": False, "error": _say(e)})
        except BadRequest as e:
            self._send(400, {"ok": False, "error": str(e)})
        except Busy as e:
            self._send(503, {"ok": False, "error": str(e)})
        except Exception as e:
            self._fail(e, {"ok": False, "error": f"{type(e).__name__}: {e}"})

    def _route(self, body):
        """The answer for one POST, or None for a path that is not a route. Runs under LOCK; the caller sends it."""
        validate_post(self.path, body)
        if self.path == "/api/give":
            level = max(1, min(MAX_LIGHT_LEVEL, int(body.get("level", 60))))
            content = int(body["content"])
            h = ITEMS.get(content, {}).get("hash")
            return audited("give", f"content:{content}" + (f" hash:{h}" if h else ""), give, content, int(body.get("quantity", 1)), level)
        if self.path == "/api/remove":
            return audited("delete", _audit_slot_item(body["slot"]), remove, int(body["slot"]))
        if self.path == "/api/talent":
            return choose_talent(int(body["slot"]), int(body["node"]))
        if self.path == "/api/equip":
            return audited("equip", _audit_slot_item(body["slot"]), equip, int(body["slot"]))
        if self.path == "/api/keep":
            return keep()
        if self.path == "/api/guardians/restore":
            return choose_saved_guardian(body.get("file"))
        if self.path == "/api/select":
            SELECTED["key"] = select_key(body.get("key"))
            return {"ok": True, "selected": SELECTED["key"]}
        if self.path == "/api/names/fetch":
            if not ensure_names(say=lambda *_: None):
                return {"ok": False, "error": NAMES_STATUS["message"] or "the download did not finish"}
            got = reload_items()
            return {"ok": True, "message": f"{got['named']} items named. Reloading...", **got}
        if self.path == "/api/player-name":
            return set_player_name(body.get("name"))
        if self.path == "/api/name":
            return set_name(body.get("name"), body.get("clan"))
        if self.path == "/api/xp":
            return set_xp(body.get("kind"), body.get("value", 0))
        if self.path == "/api/item-maker":
            return open_item_maker()
        return None


def check_report():
    """--check: what was found, one line each, then the item count. No traceback for an expected miss."""
    run = _run_files()
    explicit = lambda k: bool(os.environ.get(k))
    print(f"staging folder: {STAGING}")
    print(f"run folder: {run.get('RUN_DIR') or 'none found'}")
    ctrl, push = _control_path(), _push_path()
    print(f"control file: {ctrl or 'not set'}" + (" (env)" if explicit("D1_STORE_CONTROL") else ""))
    print(f"push file: {push or 'not set'}" + (" (env)" if explicit("D1_PROFILE_PUSH_FILE") else ""))
    print(f"oracle: {_oracle_path(run)}" + ("" if os.path.isfile(_oracle_path(run)) else " (missing)"))
    elf, source = _eboot_choice(run)
    status = "SELF (encrypted dump file)" if is_self(elf) else "ELF" if os.path.isfile(elf) else "missing"
    print(f"ELF: {elf} ({source}) status: {status}")
    if status.startswith("SELF"):
        print(SELF_MESSAGE)
    print(f"items: {len(ITEMS)}, {sum(1 for i in ITEMS.values() if i['name'])} named")
    import manifest_fetch
    gone = manifest_fetch.missing(MANIFEST)
    print(f"item names: {'downloaded' if not gone else 'not downloaded (' + ', '.join(gone) + ')'} in {MANIFEST}")
    store_dir = _store_dir()
    accounts = [f for f in os.listdir(store_dir) if f.startswith("account-") and f.endswith(".json")] if os.path.isdir(store_dir) else []
    print(f"player store: {store_dir} ({len(accounts)} Guardian file{'s' if len(accounts) != 1 else ''})" +
          ("" if accounts else ": none yet; choose This PC, launch Orbit and sign in once"))
    if status == "ELF" and os.path.isfile(_oracle_path(run)):
        try:
            print(f"profile: {len(json.dumps(guardian()))} bytes decoded")
        except Refused as e:
            print(f"profile: not read ({e})")
        except Exception as e:
            print(f"profile: not read ({type(e).__name__}: {e})")


def main():
    problem = hosted_problem() if HOSTED else None
    if not problem:
        try:
            bind = bind_address()
        except ValueError as e:
            problem = str(e)
    if problem:
        sys.exit(f"D1 item manager: {problem}")
    if HOSTED:
        os.makedirs(DATA, exist_ok=True)
        problem = data_tree_problem()
        if problem:
            sys.exit(f"D1 item manager: {problem}")
    if HOSTED:
        _harden_children()
    os.makedirs(W(WORK), exist_ok=True)
    # Names and descriptions are downloaded once, on the first start (--check only with --fetch).
    behind = not HOSTED and "--check" not in sys.argv
    if not behind:
        if "--check" not in sys.argv or "--fetch" in sys.argv:
            ensure_names()
        loaded = reload_items()
    if HOSTED and "--check" not in sys.argv:
        print(f"{loaded['items']} items, {loaded['named']} named")
    if "--check" in sys.argv:
        check_report()
        return
    if behind:
        LOADED.clear()
    server = ThreadingHTTPServer((bind, PORT), Handler)
    if behind:
        threading.Thread(target=load_behind, daemon=True).start()

    def warm():  # the first read of the Guardian decodes every item once
        LOADED.wait()
        try:
            with LOCK:
                guardian()
        except Exception:
            pass
    threading.Thread(target=warm, daemon=True).start()

    def watch():  # a saved clan reaches the Guardian once the servers are stopped
        LOADED.wait()
        while True:
            try:
                with LOCK:
                    watch_clan()
            except Exception:
                pass
            time.sleep(5)
    if not HOSTED:  # hosted mode writes no clan into the store
        threading.Thread(target=watch, daemon=True).start()
    print(f"D1 item manager: http://127.0.0.1:{PORT}  (close this window to stop)")
    if "--no-browser" not in sys.argv and not HOSTED:
        import webbrowser
        webbrowser.open(f"http://127.0.0.1:{PORT}" + ("/tim/" if "--tim" in sys.argv else ""))
    server.serve_forever()


if __name__ == "__main__":
    main()

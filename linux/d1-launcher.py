#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Project Tiger launcher for Linux: a Qt window around d1-linux.sh.

Put this file next to d1-linux.sh (the macos/ folder of the source tree) and run:
    python3 d1-launcher.py
Needs PyQt6:  sudo dnf install python3-pyqt6   (Fedora)

Everything the command line does is here: a Setup checklist that shows what is done and runs what is
missing, Play / Stop, Settings (edits ~/.config/ProjectTiger/linux.env and the tester key file), and a
Diagnostics tab that makes a bug report with keys and addresses removed. Administrator passwords are asked
in a dialog (sudo --askpass). The tester key is never shown or logged.
"""
import getpass
import glob
import hashlib
import html
import io
import json
import os
import platform
import re
import shlex
import shutil
import signal
import socket
import stat
import subprocess
import sys
import tempfile
import threading
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
import uuid
import zipfile
from pathlib import Path

VERSION = "0.2"
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import d1_ui_bridge as bridge  # noqa: E402  (the web UI's bridge, no Qt)
sys.path.insert(0, str(HERE.parent / "tools" / "ps4_setup"))
import d1paths  # noqa: E402
for _k in ("XDG_CONFIG_HOME", "XDG_DATA_HOME"):      # a relative XDG folder is ignored, as the XDG spec says
    if _k in os.environ and not os.path.isabs(os.environ[_k]):
        del os.environ[_k]
# Run as the launcher (not imported, not sudo's askpass helper): the folders move to their new names before anything is read from them.
if __name__ == "__main__" and os.name != "nt" and sys.argv[1:2] != ["--askpass"]:
    subprocess.run(["bash", str(HERE / "d1-folders.sh")], stdin=subprocess.DEVNULL, check=False)
# One launcher for Linux and macOS: PLAT picks the runner script, the settings file and the release folders.
MAC = sys.platform == "darwin"
NET_KEY = "D1_MAC_NET" if MAC else "D1_LINUX_NET"  # the setting the platform's script reads
PLAT = "macos" if MAC else "linux"
SCRIPT_NAME = "d1-mac.sh" if MAC else "d1-linux.sh"
# Release mode: the launcher sits in <release>/linux/ (or macos/) of the release zip, which carries its own servers
# (bin/<PLAT>/servers) and emulator (bin/linux/shadPS4.AppImage, bin/macos/shadps4). Nothing needs building or locating.
REL = HERE.parent if (HERE.name == PLAT and (HERE.parent / "RELEASE.txt").is_file() and (HERE.parent / "bin" / PLAT).is_dir()) else None
CONF_DIR = d1paths.user_folder(Path.home() / ".config")
KEYS_DIR = CONF_DIR / "input"                    # the key bindings of Settings > Keys; the start scripts lend them to the emulator
CONF = CONF_DIR / ("mac.env" if MAC else "linux.env")
KEYFILE = next((f for f in (CONF_DIR / "tester-key.txt", CONF_DIR / "tester-key") if f.is_file()), CONF_DIR / "tester-key.txt")   # Play-macOS.command wrote the second
LAB_IP = "10.77.0.2"
HOSTS_MARK = f"# >>> D1 local redirects ({SCRIPT_NAME})"
SERVER_BINS = ("shadnet-server", "d1-responder", "d1-activity-host", "d1-relay")


# ---------------------------------------------------------------- askpass mode (run by sudo, not the GUI)
def askpass_main():
    """sudo -A runs this: ask the GUI process for the password over a private socket and print it."""
    sock_path = os.environ.get("D1_ASKPASS_SOCK", "")
    prompt = sys.argv[2] if len(sys.argv) > 2 else "Password:"
    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.connect(sock_path)
        s.sendall(f"{os.getppid()}\t{prompt}".encode() + b"\n")   # the parent is the asking sudo
        data = b""
        while not data.endswith(b"\n"):
            chunk = s.recv(4096)
            if not chunk:
                break
            data += chunk
        sys.stdout.write(data.decode().rstrip("\n") + "\n")
        sys.exit(0 if data else 1)
    except OSError:
        sys.exit(1)


if len(sys.argv) > 1 and sys.argv[1] == "--askpass":
    askpass_main()

from PyQt6.QtCore import QObject, QProcess, QProcessEnvironment, QRectF, QSettings, QSize, QThread, QTimer, QUrl, Qt, pyqtSignal  # noqa: E402
from PyQt6.QtGui import QColor, QDesktopServices, QFont, QGuiApplication, QIcon, QKeySequence, QPainter, QShortcut  # noqa: E402
from PyQt6.QtNetwork import QLocalServer  # noqa: E402
from PyQt6.QtWidgets import (  # noqa: E402
    QApplication, QButtonGroup, QCheckBox, QComboBox, QDialog, QFileDialog, QFormLayout, QFrame, QGridLayout, QGroupBox, QHBoxLayout,
    QInputDialog, QLabel, QLineEdit, QListWidget, QListWidgetItem, QMainWindow, QMessageBox, QPlainTextEdit, QProgressBar,
    QPushButton, QRadioButton, QScrollArea, QSplitter, QTabWidget, QTextBrowser, QVBoxLayout, QWidget,
)
try:                                                        # the Windows launcher's React UI, in Qt's web engine (PyQt6-WebEngine)
    from PyQt6.QtCore import QFile, QIODevice, pyqtSlot  # noqa: E402
    from PyQt6.QtWebChannel import QWebChannel  # noqa: E402
    from PyQt6.QtWebEngineCore import QWebEnginePage, QWebEngineScript  # noqa: E402
    from PyQt6.QtWebEngineWidgets import QWebEngineView  # noqa: E402

    class UiPage(QWebEnginePage):
        port = 0                                            # our own loopback server's port (build_web_home sets it)

        def acceptNavigationRequest(self, url, nav_type, is_main_frame):
            return url.host() == "127.0.0.1" and url.port() == self.port    # the page never leaves its own loopback origin

    class UiChannel(QObject):
        """The one object the page sees (QWebChannel "host"): post() takes its actions, message() carries ours."""
        message = pyqtSignal(str)

        def __init__(self, owner):
            super().__init__(owner)
            self.owner = owner

        @pyqtSlot(str)
        def post(self, text):
            self.owner.ui_receive(text)
except (ImportError, TypeError):                      # TypeError: the tests load this file with stand-in Qt modules
    QWebEngineView = None
WEB_MISSING = ("The Windows launcher's screen needs PyQt6-WebEngine (Fedora: python3-pyqt6-webengine; Debian or Ubuntu: python3-pyqt6.qtwebengine; "
               "anywhere: pip install PyQt6-WebEngine). This older window works until it is installed.")


# ---------------------------------------------------------------- settings file (linux.env)
# One set of setting names on all three systems: the Windows launcher's. (new name, the older Linux name that is still read.)
SETTING_NAMES = (("D1_LAUNCHER_FPS60", "D1_FPS60"), ("D1_LAUNCHER_WIDTH", "D1_WIDTH"), ("D1_LAUNCHER_HEIGHT", "D1_HEIGHT"))


def with_older_names(upd):
    """`upd` with the older names set to the same values, so a launcher from before the shared names, started on the same file, keeps the
    settings. The new names win when the two differ (read_env, and adopt_setting_names in d1-linux.sh)."""
    return {**upd, **{older: upd[new] for new, older in SETTING_NAMES if new in upd}}


def read_env():
    vals = {}
    if CONF.is_file():
        for line in CONF.read_text().splitlines():
            line = line.strip()
            if not line or line.startswith("#") or "=" not in line:
                continue
            k, v = line.split("=", 1)
            try:
                parts = shlex.split(v)
                vals[k.strip()] = parts[0] if parts else ""
            except ValueError:
                vals[k.strip()] = v.strip()
    for new, old in SETTING_NAMES:
        if not vals.get(new) and vals.get(old) and (old != "D1_FPS60" or vals[old] == "1"):      # (the older switch is on only as 1)
            vals[new] = vals[old]                  # a settings file from before the shared names
    if vals.get("D1_LAUNCHER_FPS60", "") not in ("", "0"):
        vals["D1_LAUNCHER_FPS60"] = "1"            # anything but 0 is on, as d1-linux.sh and the Windows launcher read it
    if REL:
        own = vals.get("D1_USE_OWN") == "1"      # developers: keep their own source and emulator
        put = vals.setdefault if own else vals.__setitem__
        put("D1_SRC", str(REL))
        put("D1_EMU", str(REL / "bin" / PLAT))
        app = REL / "bin" / "linux" / "shadPS4.AppImage"
        if app.is_file() and not MAC:
            put("D1_EMU_BIN", str(app))
        if (REL / "bin" / PLAT / "servers").is_dir():
            put("D1_SERVER_BIN", str(REL / "bin" / PLAT / "servers"))
    return vals


def write_env(updates):
    """Set or remove (empty value) the given keys; every other line stays as it was."""
    CONF_DIR.mkdir(parents=True, exist_ok=True)
    lines = CONF.read_text().splitlines() if CONF.is_file() else []
    done, out = set(), []
    for line in lines:
        k = line.split("=", 1)[0].strip() if "=" in line and not line.lstrip().startswith("#") else None
        if k in updates:
            if updates[k] != "" and k not in done:
                out.append(f"{k}={shlex.quote(updates[k])}")
            done.add(k)
        else:
            out.append(line)
    for k, v in updates.items():
        if k not in done and v != "":
            out.append(f"{k}={shlex.quote(v)}")
    CONF.write_text("\n".join(out) + "\n")


def discord_on(env):
    """Settings > Show what I'm playing in Discord: on unless the file says 0, in the setting or in an older D1_DISCORD (settingsFromKnobs in
    the Windows launcher, and what export_discord_knobs in the start scripts does)."""
    return env.get("D1_LAUNCHER_DISCORD") != "0" and env.get("D1_DISCORD") != "0"


def discord_lines(on, old):
    """The settings lines for that switch. Turning it on also removes a saved D1_DISCORD=0, which would keep it off."""
    return {"D1_LAUNCHER_DISCORD": "" if on else "0", **({"D1_DISCORD": ""} if on and old.get("D1_DISCORD") == "0" else {})}


def data_dir(env=None):
    env = env if env is not None else read_env()
    share = Path.home() / "Library" / "Application Support" if MAC else Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share")
    default = d1paths.user_folder(share, "ProjectTiger/data", "D1Reimagined")
    return Path(env.get("D1_DATA") or default)


def key_text(text):
    """A pasted key without the blanks, quotes (straight, curly, the backtick Discord uses for code) and byte order mark around it."""
    return "".join(text.split()).strip("\"'`\u2018\u2019\u201c\u201d\u200b\ufeff")


def key_problem(text):
    """Why `text` is not a tester key ("" when it is one), in the words of keyProblemText (tools/launcher/src/hosted.cpp); never quotes it."""
    t = key_text(text)
    if valid_key_text(text):
        return ""
    if not t:
        return "Paste your tester key first."
    if t[:4].lower() != "d1t_"[:len(t)]:
        return "That is not a tester key. A key starts with d1t_."
    if len(t) < 36:
        return "That key is too short. Copy all of it from Discord."
    if len(t) > 36:
        return "That is longer than a key. Copy only the key from Discord."
    return "That key has a character a key never has. Copy it again from Discord."


def store_key(text):
    """Check and keep a pasted tester key, readable by this user only; "" or why not (never the key). Written beside the file, then renamed
    over it, as on Windows: a failure never leaves half a key, and the old one stays until the new one is in place."""
    why = key_problem(text)
    if why:
        return why
    tmp, before = KEYFILE.with_name(KEYFILE.name + ".tmp"), read_key()
    try:
        CONF_DIR.mkdir(parents=True, exist_ok=True)
        tmp.unlink(missing_ok=True)
        with os.fdopen(os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as fh:
            fh.write(valid_key_text(text) + "\n")
            fh.flush()
            os.fsync(fh.fileno())
        os.replace(tmp, KEYFILE)
    except OSError:
        try:
            tmp.unlink(missing_ok=True)
        except OSError:
            pass
        return "Destiny could not keep your key on this PC."
    if valid_key_text(text) != before:
        forget_account()
    return ""


def valid_key_text(text):
    """The launcher's rule: d1t_ in lower case, then 32 characters 0-9 A-Z without I L O U (any case typed)."""
    t = key_text(text)
    if len(t) != 36 or t[:4].lower() != "d1t_":
        return None
    rest = t[4:].upper()
    if any(c not in "0123456789ABCDEFGHJKMNPQRSTVWXYZ" for c in rest):
        return None
    return "d1t_" + rest


# ---------------------------------------------------------------- system tools
def pkg_manager():
    if MAC:
        return None                        # Homebrew is the tester's own; the launcher installs nothing there
    for m in ("dnf", "apt-get", "pacman"):
        if shutil.which(m):
            return m
    return None


# tool -> package name per package manager
TOOL_PKGS = {
    "curl": {"dnf": "curl", "apt-get": "curl", "pacman": "curl"},
    "openssl": {"dnf": "openssl", "apt-get": "openssl", "pacman": "openssl"},
    "ip": {"dnf": "iproute", "apt-get": "iproute2", "pacman": "iproute2"},
    "pgrep": {"dnf": "procps-ng", "apt-get": "procps", "pacman": "procps-ng"},
}
BUILD_PKGS = {
    "cargo": {"dnf": ["cargo", "rust"], "apt-get": ["cargo"], "pacman": ["rust"]},
    "protoc": {"dnf": ["protobuf-compiler", "protobuf-devel"], "apt-get": ["protobuf-compiler", "libprotobuf-dev"], "pacman": ["protobuf"]},
    "libatomic": {"dnf": ["libatomic"], "apt-get": ["libatomic1"], "pacman": []},
}


def which(cmd):
    if shutil.which(cmd):
        return True
    for d in ("/usr/sbin", "/sbin", f"{Path.home()}/.cargo/bin"):
        if (Path(d) / cmd).exists():
            return True
    return False


def has_libatomic():
    pats = ("/usr/lib*/libatomic.so*", "/usr/lib/*/libatomic.so*", "/lib*/libatomic.so*")
    return any(glob.glob(p) for p in pats)


def missing_tools(kind="run", lite=False):
    """Names of missing tools for kind 'run' (needed to play) or 'build' (needed to compile the servers).
    lite: the project's servers with an emulator that has its own network need only curl and pgrep."""
    if kind == "run":
        return [t for t in (("curl", "pgrep") if lite or MAC else TOOL_PKGS) if not which(t)]
    out = [t for t in ("cargo", "protoc") if not which(t)]
    if not MAC and not has_libatomic():
        out.append("libatomic")
    return out


def packages_for(tools, mgr):
    pk = []
    for t in tools:
        v = TOOL_PKGS.get(t, {}).get(mgr) if t in TOOL_PKGS else BUILD_PKGS.get(t, {}).get(mgr)
        for p in ([v] if isinstance(v, str) else (v or [])):
            if p not in pk:
                pk.append(p)
    return pk


def install_command(pkgs, mgr):
    base = {"dnf": ["sudo", "-A", "dnf", "install", "-y"], "apt-get": ["sudo", "-A", "apt-get", "install", "-y"],
            "pacman": ["sudo", "-A", "pacman", "-S", "--noconfirm"]}[mgr]
    return base + pkgs


# ---------------------------------------------------------------- folder checks
_languages_cache = [None, None]      # [key of the folders it was read from, the answer]


def game_package_dirs(env):
    """([the game's packages folder, the update's], a key that changes when either changes), or (None, None) without a game folder.
    A few stat calls only: the scan itself (about 2,000 small reads) is scan_game_languages, off the window's thread."""
    game = env.get("D1_GAME", "")
    if not game:
        return None, None
    update = env.get("D1_UPDATE")
    if not update:      # <game>-UPDATE; <game>-patch (which the emulator also overlays) only when that is the one there
        stem = game.rstrip("/")
        update = stem + "-UPDATE"
        if not os.path.isdir(update) and os.path.isdir(stem + "-patch"):
            update = stem + "-patch"
    dirs = [Path(game) / "packages", Path(update) / "packages"]
    stamp = []
    for d in dirs:
        try:
            stamp.append((str(d), d.stat().st_mtime_ns))
        except OSError:
            stamp.append((str(d), None))
    return dirs, tuple(stamp)


def scan_game_languages(dirs, key):
    """The languages this copy has data for (d1_ui_bridge.package_languages), stored under `key`. Slow on a cold disk: a worker thread."""
    _languages_cache[:] = [key, bridge.package_languages(dirs)]
    return key


def check_game(path):
    return bool(path) and (Path(path) / "eboot.bin").is_file()


def check_update(path, game):
    if path:
        return Path(path).is_dir()
    return True   # blank: one merged dump, or the default "<game>-UPDATE" next to it (the script decides)


def version_problem(env, hosted):
    """What stops Play when the start would run the old 1.00 game, else "" (also when that cannot be told)."""
    game = env.get("D1_GAME", "")
    if not check_game(game):
        return ""
    update = env.get("D1_UPDATE", "")
    if not MAC:         # d1-linux.sh picks the default next to D1_GAME as written, then resolves both
        raw = game.rstrip("/")
        if not update:
            update = raw + ("-patch" if not os.path.isdir(raw + "-UPDATE") and os.path.isdir(raw + "-patch") else "-UPDATE")
        game, update = os.path.realpath(game), os.path.realpath(update)
    # d1-linux.sh's is_native_emu (a release zip ignores your own D1_EMU_BIN) or its Settings switch for a project's-servers start
    own = env.get("D1_EMU_BIN", "") if not REL or env.get("D1_USE_OWN") == "1" else ""
    native = not MAC and (hosted and native_on(env) or bool(own) and os.path.basename(os.path.realpath(own)) == "d1native-emu.sh")
    state, words, _label = bridge.game_version_check(game, update, native,
                                                     str(data_dir(env) / "eboot-build.json"))
    return words if state == "bad" else ""


def check_src(path):
    return bool(path) and (Path(path) / "ps4" / "d1-server").is_dir() and (Path(path) / "tools" / "ps4_setup").is_dir()


def check_emu(path, binary=""):
    if binary.startswith("/"):
        return Path(binary).is_file() and os.access(binary, os.X_OK)
    return bool(path) and (Path(path) / (binary or "shadps4")).is_file()


def bin_dir(src):
    own = read_env().get("D1_SERVER_BIN")
    if own:
        return Path(own)
    return Path(src) / "ps4" / "d1-server" / "target" / "release"


def servers_built(src, hosted=False):
    """The project's servers need only d1-relay; This PC needs the local servers and d1-pkg (to prepare)."""
    bins = ("d1-relay",) if hosted else SERVER_BINS + ("d1-pkg",)
    return bool(src) and all((bin_dir(src) / b).is_file() for b in bins)


def prepared(env, hosted=False):
    """Hosted play needs only the client patch; This PC also needs the plain ELF and the served manifest."""
    d = data_dir(env)
    names = ("d1-lab-orbit-0133.xml",) if hosted else ("eboot-56578.elf", "manifest-56578.bin", "d1-lab-orbit-0133.xml")
    return all((d / f).is_file() for f in names)


def lab_up():
    try:
        out = subprocess.run(["ifconfig", "lo0"] if MAC else ["ip", "-4", "addr", "show", "dev", "lo"], capture_output=True, text=True, timeout=3).stdout
        return f"inet {LAB_IP} " in out if MAC else f"inet {LAB_IP}/" in out
    except Exception:
        return False


def peers_up():
    """macOS: lo0 carries only 127.0.0.1 until `d1-mac.sh net-up` adds the shared set's 127.78.0.1-12. Linux routes all of 127/8."""
    if not MAC:
        return True
    try:
        out = subprocess.run(["ifconfig", "lo0"], capture_output=True, text=True, timeout=3).stdout
    except Exception:
        return False
    return all(f"inet 127.78.0.{n} " in out for n in range(1, 13))


def hosts_set():
    try:
        return HOSTS_MARK in Path("/etc/hosts").read_text()
    except OSError:
        return False


def ports_ok():
    """Ports 80 and 443 open to ordinary programs (net-up sets the sysctl)."""
    if MAC:
        return True                        # macOS lets any program bind ports 80 and 443
    try:
        return int(Path("/proc/sys/net/ipv4/ip_unprivileged_port_start").read_text().strip()) <= 80
    except (OSError, ValueError):
        return False


_contained_cache = {}


def native_folder(env):
    """The native/ folder of the source (d1native, ready-built in a release, else built on the first start), or None: not on macOS, and not without it."""
    src = env.get("D1_SRC", "")
    if MAC or not src:
        return None
    d = Path(src) / "native"
    emu = d / "d1native-emu.sh"
    return d if (d / "Makefile").is_file() and emu.is_file() and os.access(emu, os.X_OK) else None      # native_files in d1-linux.sh


def native_on(env):
    """Settings > Run without the emulator: d1-linux.sh hosted starts d1native, which has no contained network of its own on Linux."""
    return env.get("D1_LAUNCHER_NATIVE") == "1" and native_folder(env) is not None


def emu_contained(env):
    """(carries the contained network, can move ports 80/443), as d1-linux.sh will see it. An AppImage is read once the script
    has unpacked it; until then the CI-built one (which has both) is assumed."""
    if native_on(env):
        return (False, False)
    net = env.get(NET_KEY, "auto")
    if net == "lab":
        return (False, False)
    b = env.get("D1_EMU_BIN") or ""
    if b.endswith(".AppImage"):
        found = sorted((data_dir(env) / "appimage").glob("*/usr/bin/shadps4"), key=lambda q: q.stat().st_mtime)
        path = found[-1] if found else None
        if path is None:
            return (True, True)
    else:
        path = Path(b) if b.startswith("/") else Path(env.get("D1_EMU", "")) / (b or "shadps4")
    try:
        st = path.stat()
    except OSError:
        return (False, False)
    key = (str(path), st.st_mtime_ns)
    if key in _contained_cache:
        return _contained_cache[key]
    needles = (b"D1_NET_CONTAINED", b"D1_NET_LOW_PORT_OFFSET")
    found = [False, False]
    try:
        with open(path, "rb") as fh:
            tail = b""
            while True:
                chunk = fh.read(8 << 20)
                if not chunk:
                    break
                data = tail + chunk
                for i, n in enumerate(needles):
                    if n in data:
                        found[i] = True
                tail = data[-32:]
                if all(found):
                    break
    except OSError:
        pass
    res = (found[0], found[1])
    _contained_cache[key] = res
    return res


def state_file(env):
    return data_dir(env) / "gui-state.json"


def read_state(env):
    try:
        return json.loads(state_file(env).read_text())
    except (OSError, ValueError):
        return {}


def write_state(env, **kv):
    st = read_state(env)
    st.update(kv)
    try:
        data_dir(env).mkdir(parents=True, exist_ok=True)
        state_file(env).write_text(json.dumps(st))
    except OSError:
        pass


def size_key(env):
    return f"{env.get('D1_LAUNCHER_WIDTH', '') or '1920'}x{env.get('D1_LAUNCHER_HEIGHT', '') or '1080'}"


def config_done(env):
    st = read_state(env)
    return bool(st.get("config_done")) and st.get("size") == size_key(env)


def key_saved():
    return KEYFILE.is_file() and KEYFILE.stat().st_size > 0


# ---------------------------------------------------------------- the account on our servers: the Guardian name
# On the project's servers a tester has an account: a Guardian name (the one other players see, like a PSN name) and how the Guardian
# starts. GET/PUT https://d1reimagined.com/api/tester/account with the tester key; the answers are read as the Windows launcher reads them
# (tools/launcher/src/account.cpp). The name goes to the game as D1_PLAYER_NAME (d1-linux.sh signs in to the shadNet as it); the key goes
# only in the Authorization header of this one address (no redirect is followed) and never into a log. The name is never logged and is
# hidden in a bug report; the log says "account set (a0123456789ab)" with the account id only.
ACCOUNT_URL = "https://d1reimagined.com/api/tester/account"
ACCOUNT_FILE = CONF_DIR / "account.json"        # display only: refreshed at every Play on the project's servers
ACCOUNT_BEFORE = CONF_DIR / "account-before.json"     # the account of the key before this one: read only to keep its name out of reports
NAME_HINT = "3 to 16 letters, digits, _ or -"
BODY_MAX = 65536


def name_ok(name):
    return isinstance(name, str) and re.fullmatch(r"[A-Za-z0-9_-]{3,16}", name) is not None


def account_id_ok(i):
    return isinstance(i, str) and re.fullmatch(r"a[0-9a-f]{12}", i) is not None


def read_key():
    try:
        return valid_key_text(KEYFILE.read_text()) or ""
    except OSError:
        return ""


def clean_server_message(raw):
    s = "".join(" " if c in "\t\n\r\xa0" else c for c in str(raw))
    s = "".join(c for c in s if unicodedata.category(c) not in ("Cc", "Cf", "Cs", "Co", "Cn"))
    return " ".join(s.split())[:300]


def parse_account(status, body, retry_after, is_put):
    """The Windows launcher's parseAccountAnswer: result is ok, no_account, key_refused, rejected, too_many, paused, unreachable or unknown."""
    ans = {"result": "unreachable", "status": status, "account": None, "message": "", "retry": 0}
    if status <= 0:
        return ans
    data = None
    if len(body) <= BODY_MAX:
        try:
            data = json.loads(body.decode("utf-8"))
        except (ValueError, UnicodeDecodeError):
            data = None
    if not isinstance(data, dict):
        data = None
    ans["result"] = "unknown"
    if status == 200:
        if data and name_ok(data.get("name")) and account_id_ok(data.get("account")) and data.get("start") in (None, "fresh", "geared"):
            ans.update(result="ok", account={"name": data["name"], "account": data["account"], "start": data.get("start") or ""})
    elif status == 404:
        if not is_put and data and data.get("error") == "no_account":     # a website without accounts answers not_found
            ans["result"] = "no_account"
    elif status in (401, 403):
        ans["result"] = "key_refused"
    elif status in (400, 409):
        if is_put:
            ans["result"] = "rejected"
            msg = data.get("message") if data else ""
            ans["message"] = clean_server_message(msg) if isinstance(msg, str) else ""
            if not ans["message"]:
                ans["message"] = "That name is taken." if status == 409 else "That name or start choice was not accepted. Try another."
    elif status == 429:
        ans["result"] = "too_many"
        h = (retry_after or "").strip()
        ans["retry"] = max(1, (int(h) + 59) // 60) if re.fullmatch(r"[0-9]{1,7}", h) else 0
    elif status == 503:
        ans["result"] = "paused"
    return ans


def failed_text(ans):
    r, m = ans["result"], ans.get("retry", 0)
    if r == "too_many":
        if m > 0:
            return f"You have asked too many times in a row. Try again in {m} minute{'s' if m != 1 else ''}."
        return "You have asked too many times in a row. Try again in a little while."
    if r == "paused":
        return "The servers are not taking changes at the moment. Please try again later."
    if r == "unreachable":
        return "Can't reach d1reimagined.com. Check your internet connection and try again."
    return f"The servers gave an answer Destiny does not understand (status {ans['status']}). Try again in a little while."


RENAME_BLOCKED = "Save your tester key first."
KEY_REFUSED_TEXT = ("The servers did not accept your tester key. Check that you pasted all of it, or get a new key: "
                    "type /tester-key in our Discord.")


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None                                # the key goes to this one address only


def account_request(method, key, name="", start=""):
    headers = {"Authorization": "Bearer " + key, "Accept": "application/json", "User-Agent": f"ProjectTigerLinuxLauncher/{VERSION}"}
    body = None
    if method == "PUT":
        payload = {"name": name}
        if start:
            payload["start"] = start
        body = json.dumps(payload).encode()
        headers["Content-Type"] = "application/json"
    req = urllib.request.Request(ACCOUNT_URL, data=body, method=method, headers=headers)
    try:
        with urllib.request.build_opener(_NoRedirect).open(req, timeout=15) as r:
            status, raw, ra = r.status, r.read(BODY_MAX + 1), r.headers.get("Retry-After", "")
    except urllib.error.HTTPError as e:
        status, raw, ra = e.code, e.read(BODY_MAX + 1), e.headers.get("Retry-After", "")
    except (urllib.error.URLError, OSError, ValueError):
        return parse_account(0, b"", "", method == "PUT")
    return parse_account(status, raw, ra, method == "PUT")


def read_test_relay():
    """D1_TEST_RELAY_URL of launcher.env: the test server's own address, as on Windows; "" when missing or not a wss:// address. Never logged."""
    try:
        text = (CONF_DIR / "launcher.env").read_text(encoding="utf-8-sig")
    except OSError:
        return ""
    value = ""
    for line in text.splitlines():
        k, eq, v = line.strip().partition("=")
        if eq and k.strip() == "D1_TEST_RELAY_URL":
            value = v.strip()
    return value if re.fullmatch(r"wss://[^\s\"'\\/][^\s\"'\\]{0,500}", value) else ""


def friends_call(key, op, name=""):
    """GET (refresh) or POST <op> of the project's friends API with the tester key; (HTTP status, body), (0, b"") with no answer."""
    get = op == "refresh"
    headers = {"Authorization": "Bearer " + key, "Accept": "application/json", "User-Agent": f"ProjectTigerLinuxLauncher/{VERSION}"}
    if not get:
        headers["Content-Type"] = "application/json"
    req = urllib.request.Request(bridge.FRIENDS_URL + ("" if get else "/" + op), data=None if get else json.dumps({"name": name}).encode(),
                                 method="GET" if get else "POST", headers=headers)
    try:
        with urllib.request.build_opener(_NoRedirect).open(req, timeout=15) as r:
            return r.status, r.read(BODY_MAX + 1)
    except urllib.error.HTTPError as e:
        return e.code, e.read(BODY_MAX + 1)
    except (urllib.error.URLError, OSError, ValueError):
        return 0, b""


def forget_account():
    """Another tester key is saved: the kept account is not its own. Set aside, not deleted: earlier logs hold that name, and scrub() hides it."""
    try:
        if read_account_cache():
            os.replace(ACCOUNT_FILE, ACCOUNT_BEFORE)
    except OSError:
        pass


def read_account_cache(file=None):
    try:
        d = json.loads((file or ACCOUNT_FILE).read_text())
    except (OSError, ValueError):
        return None
    return d if isinstance(d, dict) and name_ok(d.get("name")) and account_id_ok(d.get("account")) else None


def write_account_cache(acct):
    CONF_DIR.mkdir(parents=True, exist_ok=True)
    fd = os.open(ACCOUNT_FILE, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w") as fh:
        json.dump({"name": acct["name"], "account": acct["account"], "start": acct.get("start") or None}, fh, indent=2)
        fh.write("\n")


# ---------------------------------------------------------------- the home screen
CARD_TEXT = "Sign in to Orbit and choose where to go from the Director."
ITEMS_PORT = 8777           # item_manager.py's own default (D1_ITEM_MANAGER_PORT changes it)
BRAND = "Project Tiger"       # the name in the window's top bar
KNOWN_ISSUES_URL = "https://github.com/p3n1cillin/project-tiger-source/blob/main/docs/KNOWN-ISSUES.md"


def read_what_works(src):
    """The 'What works now' panel's text, from tools/launcher/what-works.txt of the release: [(heading, [line, ...]), ...].
    A missing file leaves the panel out without a message."""
    try:
        lines = (Path(src) / "tools" / "launcher" / "what-works.txt").read_text(errors="replace").splitlines()
    except (OSError, TypeError):
        return []
    sections = []
    for raw in lines:
        s = raw.strip()
        if s.startswith("##"):
            sections.append((s[2:].strip(), []))
        elif s.startswith("- ") and sections:
            sections[-1][1].append(s[2:].strip())
    return [(h, items) for h, items in sections if items]


# ---------------------------------------------------------------- plain-language errors
FRIENDLY = [
    (r"relay lookup said HTTP 40[13]", "The tester key was rejected.",
     "Get a new key with /tester-key in the project's Discord and paste it on the Setup page."),
    (r"relay lookup said HTTP 429", "Too many connection attempts.", "Wait a minute and press Play again."),
    (r"relay lookup said HTTP 503", "The project's servers are not taking connections right now.", "Try again in a few minutes."),
    (r"relay lookup failed", "Could not reach the project's servers.", "Check your internet connection and try again."),
    (r"no tester key", "There is no tester key yet.", "Paste your tester key on the Setup page."),
    (r"is not in the d1t_", "That does not look like a tester key.", "Copy it again from Discord (it starts with d1t_)."),
    (r"servers are full|refused: server full|All places are taken", "The servers are full or being updated right now.", "Waiting and retrying automatically."),
    (r"still say 'unknown key'|refused: unknown key|Check your tester key", "The servers do not recognise this key.",
     "Get a new key with /tester-key in Discord and paste it on the Setup page."),
    (r"cannot bind", "The connection needs ports 80 and 443.", "Run Setup > Ports 80 and 443, then press Play again."),
    (r"can't do Play together yet", "Our servers can't do Play together yet.", "Try again later."),
    (r"a game or relay is already running", "A game is already running.", "Close it (or press Stop) and wait a few seconds."),
    (r"emulator did not confirm its contained network|exited before it confirmed", "The emulator did not start properly.",
     "Open Diagnostics, copy the bug report and send it to the project. The emulator's own log is in the run folder."),
    (r"could not unpack", "The emulator file could not be unpacked.", "Check that bin/linux/shadPS4.AppImage is complete and executable."),
    (r"GLIBC_[0-9.]+' not found", "This emulator needs a newer system than yours.", "Use the emulator from the project's release, built for older systems."),
    (r"ports already in use", "Another run is still going.",
     "Press Stop, or restart the computer, then try again."),
    (r"missing .*d1-relay|missing .*shadnet-server|missing .*d1-responder|missing .*d1-activity-host", "The servers are not built yet.",
     "Run Setup > Build the servers."),
    (r"missing .*eboot-56578\.elf|missing .*manifest-56578|missing .*d1-lab-orbit", "The game files are not prepared yet.",
     "Run Setup > Prepare the game files."),
    (r"is not on lo|hosts redirects missing", "The network is not set up.", "Run Setup > Network."),
    (r"the relay ended \(exit", "The connection to the project's servers ended.", "Press Play to reconnect."),
    (r"servers not reachable after|a server exited early", "The local servers did not start.",
     "Open Diagnostics > Copy bug report and send it to the project."),
    (r"building d1native (failed|needs)", "The native game runner could not be built.",
     "The log says what is missing. Or turn off Run without the emulator in Settings."),
    (r"d1native needs libraries this system does not have", "A library the native game needs is missing.",
     "The log names it and its package. Or turn off Run without the emulator in Settings."),
    (r"ready-built d1native cannot start", "The native game runner cannot start on this system.",
     "The log names what is missing. Or turn off Run without the emulator in Settings."),
    (r"earlier build of d1native is still running", "The native game runner is still being built.", "Wait a minute, then press Play again."),
    (r"D1_LINUX_NET=contained does not go with d1native", "This network setting does not go with Run without the emulator.",
     "Clear Network in Settings, or turn off Run without the emulator."),
    (r"set D1_(GAME|SRC|EMU)", "A folder is not set.", "Choose your game folder on the Setup page."),
]


def friendly(line):
    full = re.search(r"Drive .+ is almost full: .+", line)     # check_drives: shown as written, it names the drive
    if full:
        return "Not enough free space to start.", full.group(0)
    mac = re.search(r"This Mac (?:runs macOS|has an Intel processor).+macOS 26 or newer.*", line)     # check_macos: shown as written
    if mac:
        return "This Mac cannot run the game.", mac.group(0)
    for pat, title, advice in FRIENDLY:
        if re.search(pat, line):
            return title, advice
    return None


PROGRESS = [
    (r"d1native: checking the build", "Building the native game runner (the first time can take a minute)..."),
    (r"Playing with the emulator\.$", "Run without the emulator needs Our servers or the Test server. Playing with the emulator."),
    (r"unpacking the emulator", "Unpacking the emulator (once)..."),
    (r"connecting to our servers", "Connecting to the project's servers..."),
    (r"relay ready", "Connected. Starting the game..."),
    (r"^Mission scripts: (reading .*)", "Preparing the missions from your copy of the game (only the first time)..."),
    (r"waiting for the servers", "Starting the local servers (this can take a while the first time)..."),
    (r"servers up", "Servers are up. Starting the game..."),
    (r"still preparing its graphics", "The game is still preparing its graphics. This can take a few minutes."),
    (r"the emulator confirms its contained network", "Game started. Press X at the title."),
    (r"Entering state 'bootflow:", "Signing in..."),
    (r"Entering state 'setup:orbit", "In orbit."),
    (r"Entering state 'activity:in_world'", "In the game world."),
]


def progress_for(line):
    for pat, msg in PROGRESS:
        if re.search(pat, line):
            return msg
    return None


# ---------------------------------------------------------------- bug report text (secrets and addresses removed)
SECRET_PATTERNS = [
    (re.compile(r"d1t_[0-9A-Za-z]{20,}"), "d1t_<key removed>"),
    (re.compile(r"wss?://[^\s\"']+"), "wss://<address removed>"),
    (re.compile(r"https?://[^\s\"']+"), "https://<address removed>"),
    (re.compile(r"(?<![\d.])(?!127\.)(?:\d{1,3}\.){3}\d{1,3}(?::\d+)?(?![\d.])"), "<ip removed>"),
    (re.compile(r"(Authorization:\s*Bearer\s+)\S+", re.I), r"\1<removed>"),
    (re.compile(r"[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}"), "<install id removed>"),
]


def scrub(text):
    home = str(Path.home())
    text = text.replace(home, "~")
    for pat, rep in SECRET_PATTERNS:
        text = pat.sub(rep, text)
    for acct in (read_account_cache(), read_account_cache(ACCOUNT_BEFORE)):
        if acct:                              # the Guardian name is shown to the tester, never put in a report
            text = text.replace(acct["name"], "(hidden)")
    return text


def tail_lines(path, n):
    try:
        with open(path, "rb") as fh:
            fh.seek(0, os.SEEK_END)
            size = fh.tell()
            fh.seek(max(0, size - 400_000))
            data = fh.read().decode(errors="replace")
        return data.splitlines()[-n:]
    except OSError:
        return []


def grep_lines(path, pattern, n):
    rx = re.compile(pattern)
    out = []
    try:
        with open(path, "rb") as fh:
            for raw in fh:
                line = raw.decode(errors="replace").rstrip()
                if rx.search(line):
                    out.append(line)
    except OSError:
        return []
    return out[-n:]


def build_report(run, env):
    lines = [f"Project Tiger {'macOS' if MAC else 'Linux'} launcher {VERSION}", f"date: {time.strftime('%Y-%m-%d %H:%M:%S %z')}",
             f"system: {platform.platform()}"]
    try:
        for l in Path("/etc/os-release").read_text().splitlines():
            if l.startswith("PRETTY_NAME="):
                lines.append("distro: " + l.split("=", 1)[1].strip('"'))
    except OSError:
        pass
    shown = ("D1_LAUNCHER_WIDTH", "D1_LAUNCHER_HEIGHT", "D1_FPS", "D1_FPS_FAST_GUARD", "D1_FULLSCREEN", "D1_OVERLAY", "D1_PC_LAYOUT")
    lines.append("settings: " + " ".join(f"{k}={env[k]}" for k in shown if env.get(k)))
    if REL:
        lines.append("release mode: " + str(REL.name))
    lines.append(f"servers built: {servers_built(env.get('D1_SRC', ''))} (relay only: {servers_built(env.get('D1_SRC', ''), True)}); "
                 f"prepared: {prepared(env)} (hosted: {prepared(env, True)}); "
                 f"network: {lab_up()}; key saved: {key_saved()}; low ports open: {ports_ok()}")
    if run is not None:
        run = Path(run)
        lines += ["", f"run folder: {run.name}", "files: " + ", ".join(sorted(p.name for p in run.iterdir()))[:400]]
        em = run / "emulator.log"
        for title, pat, n in (("game states and errors", r"Entering state '|for reason 'error", 25),
                              ("crashes", r"guest signal|guest fault|Trace/breakpoint|SIGSEGV|crash_info|Failed to validate", 15)):
            got = grep_lines(em, pat, n)
            if got:
                lines += ["", f"--- emulator.log: {title}"] + got
        for name, n in (("relay.err.log", 15), ("activity-host.err.log", 10), ("responder.err.log", 10), ("shadnet.err.log", 10)):
            t = tail_lines(run / name, n)
            if t:
                lines += ["", f"--- {name}"] + t
    return scrub("\n".join(lines)) + "\n"


# ---------------------------------------------------------------- the account dialog
class AccountThread(QThread):
    done = pyqtSignal(object)

    def __init__(self, parent, method, key, name="", start=""):
        super().__init__(parent)
        self.args = (method, key, name, start)

    def run(self):
        self.done.emit(account_request(*self.args))


class AccountDialog(QDialog):
    """Create your Guardian (name and start), or change the name. self.account is the server's answer once it was accepted."""

    def __init__(self, parent, create, current=""):
        super().__init__(parent)
        self.create, self.current, self.account, self.busy = create, current, None, False
        self.setWindowTitle("Create your Guardian" if create else "Change your Guardian name")
        v = QVBoxLayout(self)
        v.addWidget(QLabel("This is the name other players see, like your PSN name." if create else "Choose a new name for your Guardian."))
        self.name = QLineEdit(current)
        self.name.setMaxLength(16)
        self.name.setPlaceholderText("Guardian name")
        self.name.returnPressed.connect(self.submit)
        v.addWidget(self.name)
        v.addWidget(QLabel(NAME_HINT))
        self.fresh = QRadioButton("Start fresh: level 1, the prologue and real progression.")
        self.geared = QRadioButton("Jump in: level 40 gear, everything open.")
        self.fresh.setChecked(True)
        if create:
            v.addWidget(self.fresh)
            v.addWidget(self.geared)
            v.addWidget(QLabel("You'll create your Guardian (class, race, look) in the game."))
        self.err = QLabel("")
        self.err.setWordWrap(True)
        self.err.setStyleSheet("color: #b3261e;")
        v.addWidget(self.err)
        row = QHBoxLayout()
        row.addStretch()
        self.cancel_btn = QPushButton("Cancel")
        self.cancel_btn.clicked.connect(self.reject)
        self.ok_btn = QPushButton("Create" if create else "Save name")
        self.ok_btn.setDefault(True)
        self.ok_btn.clicked.connect(self.submit)
        row.addWidget(self.cancel_btn)
        row.addWidget(self.ok_btn)
        v.addLayout(row)
        self.setMinimumWidth(420)

    def submit(self):
        if self.busy:
            return
        name = self.name.text().strip()
        if not name_ok(name):
            self.err.setText("Use " + NAME_HINT + ".")
            return
        if not self.create and name == self.current:
            self.err.setText("That is already your name.")
            return
        key = read_key()
        if not key:
            self.err.setText("Add your tester key first (Settings, Tester key).")
            return
        self.busy = True
        self.err.setText("Asking the servers...")
        self.ok_btn.setEnabled(False)
        self.cancel_btn.setEnabled(False)
        start = ("fresh" if self.fresh.isChecked() else "geared") if self.create else ""
        self.th = AccountThread(self, "PUT", key, name, start)
        self.th.done.connect(self.on_done)
        self.th.start()

    def on_done(self, ans):
        self.busy = False
        self.ok_btn.setEnabled(True)
        self.cancel_btn.setEnabled(True)
        r = ans["result"]
        if r == "ok":
            self.account = ans["account"]
            self.th.wait()
            self.accept()
        elif r == "rejected":
            self.err.setText(ans["message"])
        elif r == "key_refused":
            self.err.setText(KEY_REFUSED_TEXT)
        else:
            self.err.setText(failed_text(ans))

    def reject(self):
        if not self.busy:                      # the answer is still on its way: wait for it
            super().reject()

    def done(self, code):
        if not self.busy:
            super().done(code)


# ---------------------------------------------------------------- the look: the Windows launcher's dark console style in Qt
GOLD, CREAM, INK = "#dbb768", "#f3f0e9", "#0b1226"
STYLE = """
QMainWindow, QDialog, QMessageBox, QInputDialog { background: #0b1226; }
QWidget { color: #eef1f7; font-size: 14px; }
QWidget#root { background: qradialgradient(cx:0.72, cy:0.05, radius:1.25, fx:0.72, fy:0.05, stop:0 #1a2c62, stop:0.5 #0d1735, stop:1 #080d1f); }
QLabel, QCheckBox, QRadioButton, QTabWidget, QStackedWidget { background: transparent; }
QTabWidget::pane { border: none; background: transparent; }
QToolTip { background: #0f1a3a; color: #eef1f7; border: 1px solid rgba(255,255,255,45); padding: 6px; }
QLabel#brand { font-size: 17px; font-weight: 700; }
QLabel#logo { border: 1px solid rgba(255,255,255,70); border-radius: 8px; font-weight: 800; font-size: 15px; }
QLabel#pill, QLabel#statuspill { border: 1px solid rgba(255,255,255,40); border-radius: 14px; padding: 6px 16px; color: #c7cede; background: rgba(255,255,255,10); font-size: 13px; font-weight: 600; }
QLabel#statuspill[state="ok"] { color: #a7f3d0; border-color: rgba(167,243,208,110); background: rgba(52,211,153,30); }
QLabel#statuspill[state="warn"] { color: #fdba74; border-color: rgba(253,186,116,110); background: rgba(253,186,116,25); }
QLabel#statuspill[state="busy"] { color: #bcd2ff; border-color: rgba(147,180,255,110); background: rgba(96,140,255,30); }
QLabel#clock { color: #c7cede; font-size: 15px; font-weight: 600; }
QLabel#kicker { color: #dbb768; font-size: 12px; font-weight: 700; }
QLabel#title { font-size: 40px; font-weight: 800; }
QLabel#hero { font-size: 52px; font-weight: 800; }
QLabel#sub, QLabel#hint { color: #9aa6c0; font-size: 13px; }
QLabel#cardtext { color: #c7cede; font-size: 16px; }
QLabel#rowtitle { font-size: 15px; font-weight: 600; }
QLabel#warn { color: #fdba74; font-size: 13px; }
QLabel#foot { color: #9aa6c0; font-size: 12px; }
QLabel#todo { color: #fdba74; font-size: 13px; }
QLabel#countpill { border: 1px solid rgba(167,243,208,110); border-radius: 13px; padding: 4px 14px; color: #a7f3d0; background: rgba(52,211,153,30); font-size: 12px; font-weight: 600; }
QFrame#card { background: rgba(255,255,255,13); border: 1px solid rgba(255,255,255,32); border-radius: 26px; }
QFrame#playcard { background: rgba(255,255,255,16); border: 2px solid #f3f0e9; border-radius: 26px; }
QFrame#line { background: rgba(255,255,255,20); max-height: 1px; border: none; }
QLabel#banner { border-radius: 10px; color: #eef1f7; padding: 6px 14px; margin: 8px 40px 0 40px; border: 1px solid rgba(255,255,255,40); }
QPushButton { background: rgba(255,255,255,13); border: 1px solid rgba(255,255,255,45); border-radius: 20px; padding: 8px 20px; font-weight: 600; color: #eef1f7; min-height: 22px; }
QPushButton:hover { background: rgba(255,255,255,30); }
QPushButton:pressed { background: rgba(255,255,255,45); }
QPushButton:disabled { color: #6b7690; background: rgba(255,255,255,6); border-color: rgba(255,255,255,20); }
QPushButton#primary { background: #f3f0e9; color: #0b1226; border: none; font-size: 16px; font-weight: 700; min-height: 28px; padding: 11px 36px; border-radius: 24px; }
QPushButton#primary:hover { background: #ffffff; }
QPushButton#primary:disabled { background: rgba(243,240,233,70); color: rgba(11,18,38,150); }
QPushButton#ghost { background: transparent; border: none; padding: 9px 14px; }
QPushButton#ghost:hover { color: #ffffff; background: rgba(255,255,255,13); }
QPushButton#gear { min-width: 22px; max-width: 22px; padding: 8px; border-radius: 20px; font-size: 16px; }
QPushButton#small { padding: 4px 16px; min-height: 18px; border-radius: 14px; font-size: 13px; }
QPushButton[pill="true"] { padding: 7px 14px; border-radius: 19px; }
QPushButton[pill="true"]:checked { background: #f3f0e9; color: #0b1226; border-color: #f3f0e9; }
QLineEdit, QComboBox, QPlainTextEdit, QTextBrowser, QListWidget { background: rgba(255,255,255,12); border: 1px solid rgba(255,255,255,38); border-radius: 12px; padding: 8px 12px; selection-background-color: #dbb768; selection-color: #0b1226; }
QLineEdit:disabled { color: #6b7690; }
QLineEdit:focus, QComboBox:focus { border-color: #f3f0e9; }
QComboBox::drop-down { border: none; width: 26px; }
QComboBox QAbstractItemView { background: #101b3d; border: 1px solid rgba(255,255,255,45); selection-background-color: #26407f; outline: 0; }
QTextBrowser#works { background: transparent; border: none; padding: 0; }
QPlainTextEdit { border-radius: 10px; font-size: 12px; }
QListWidget#actlist { background: transparent; border: none; padding: 0; outline: 0; }
QListWidget#actlist::item { background: rgba(255,255,255,13); border: 1px solid rgba(255,255,255,32); border-radius: 14px; }
QListWidget#actlist::item:hover { background: rgba(255,255,255,26); }
QListWidget#actlist::item:selected { background: rgba(255,255,255,36); border: 2px solid #f3f0e9; }
QListWidget#actlist::item:disabled { background: transparent; border: none; }
QListWidget#runs::item { padding: 5px; }
QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: rgba(255,255,255,50); border-radius: 4px; min-height: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
QScrollBar:horizontal { height: 0; }
QProgressBar { background: transparent; border: none; }
QProgressBar::chunk { background: #dbb768; border-radius: 3px; }
QSplitter::handle { background: transparent; height: 4px; }
QCheckBox { color: #c7cede; }
QMessageBox QLabel, QInputDialog QLabel { color: #eef1f7; }
QGroupBox { border: 1px solid rgba(255,255,255,32); border-radius: 14px; margin-top: 12px; padding: 12px; }
QGroupBox::title { subcontrol-origin: margin; left: 14px; color: #dbb768; }
"""




# ---------------------------------------------------------------- updating the release (a newer Linux zip of the project)
# The same rules as the Windows launcher (tools/launcher/src/update.cpp): the newest release comes from the project's own address,
# only a vX.Y.Z tag counts, the zip must match the SHA-256 in SHA256SUMS-linux.txt (and the digest the release lists, when it lists
# one), nothing outside the release folder is written, and the user's own data (settings, tester key, the emulator's user/ folder)
# is never replaced. The files are swapped in one by one, each old file kept in a backup that puts them back if a step fails.
UPDATE_URL = "https://d1reimagined.com/api/releases/latest"
UPDATE_ENV = "D1_UPDATE_API"                      # a test server; plain http is allowed only to 127.0.0.1 or localhost
UPDATE_SUMS = "SHA256SUMS-linux.txt"
ZIP_MAX = 8 * 1024 ** 3
USER_FILE_NAMES = ("config.json", "paths.json", "launcher.env", "tester-key.txt", "linux.env", "client-knobs.cache.json")
STAGING = "update-staging"                        # <release>/update-staging/<tag>/ (zip + tree) and ready.json, written last
READY_NAME = "ready.json"
BACKGROUND_CHECK_MINUTES = 30
BACKGROUND_JITTER_SECONDS = 300                  # each wait is 30 minutes plus or minus up to 5 (testers do not all ask at once)
# The client knobs document (the same as the Windows launcher's, tools/launcher/src/remote_knobs.h):
#   {"version": 1, "env": {"D1_SOME_KNOB": "1", "D1_OTHER": ""}}
KNOBS_PATH = "/api/client-knobs"
KNOBS_URL_ENV = "D1_CLIENT_KNOBS_URL"             # the whole address (a test server)
KNOBS_OFF_ENV = "D1_NO_REMOTE_KNOBS"
KNOBS_TIMEOUT = 3
KNOBS_MAX_BYTES = 64 * 1024
KNOBS_MAX_ENTRIES = 64
KNOBS_CACHE_NAME = "client-knobs.cache.json"
KNOB_KEY_RE = re.compile(r"D1_[A-Z0-9_]{1,60}")
KNOB_VALUE_RE = re.compile(r"[A-Za-z0-9_.,+-]{0,64}")
KNOB_DENIED = ("D1_UPDATE_API", "D1_CLIENT_KNOBS_URL", "D1_NO_REMOTE_KNOBS", "D1_NO_UPDATE_CHECK")
KNOB_DENIED_WORDS = ("PATH", "DIR", "ROOT", "REPO", "URL", "API", "HOST", "ADDR", "KEY", "TOKEN", "EXE", "CMD")


class UpdateError(Exception):
    """A plain-words reason the update cannot go on."""


def parse_version(text):
    m = re.fullmatch(r"([0-9]{1,9})\.([0-9]{1,9})\.([0-9]{1,9})", text or "")
    return tuple(int(x) for x in m.groups()) if m else None


def parse_release_tag(tag):
    return parse_version(tag[1:]) if isinstance(tag, str) and tag.startswith("v") else None


def version_text(v):
    return ".".join(str(x) for x in v)


def local_store_dir(script, session):
    """The This PC servers' player store for a session (orbit or mission1), asked of d1-linux.sh store-dir so it is the folder the run
    will use: the session's profile may set its own (the full-game profile does), else D1_STORE_DIR, else the responder's default.
    None when the script cannot say."""
    try:
        r = subprocess.run(["bash", str(script), "store-dir", session], capture_output=True, text=True, timeout=30, stdin=subprocess.DEVNULL,
                           env={k: v for k, v in os.environ.items() if k != "D1_STORE_SUFFIX"})      # This PC's own, not the Test server's on This PC
    except (OSError, subprocess.SubprocessError):
        return None
    out = r.stdout.strip().splitlines()
    return Path(out[-1]) if r.returncode == 0 and out else None


START_OVER_ASK = ("Your This PC Guardian (gear and progress) is set aside, and the next Play on This PC opens character creation. "
                  "Nothing is deleted, and your Guardian on our servers stays as it is.")


def start_over_store(w):
    """(the player store of This PC's own Guardian, "", False) for "Start over on This PC", else (None, why not, whether that is a fault)."""
    if w.proc is not None or (w.items_proc is not None and w.items_proc.state() != QProcess.ProcessState.NotRunning):
        return None, "Close the game first. If you opened the item manager, close Destiny and open it again.", False
    if w.script is None:
        return None, f"The {SCRIPT_NAME} script was not found, so the This PC Guardian cannot be located.", False
    if local_session_running(w.script):
        return None, "A This PC session is running (the game or its servers, started here or from a terminal). Close it first.", False
    store = local_store_dir(w.script, "orbit")
    if store is None:
        return None, "Could not find where This PC keeps the Guardian. Set your game and source folders in Setup first.", True
    try:
        empty = not store.is_dir() or not any(store.iterdir())
    except OSError:
        return None, "The Guardian's folder could not be read, so nothing was changed.", True
    if empty:
        return None, "No Guardian has been saved on This PC yet, so there is nothing to set aside.", False
    return store, "", False


def put_guardian_aside(store):
    """The store renamed to <store>.<time> beside it; nothing is deleted. (the new path, "") or (None, why not)."""
    aside = store.with_name(f"{store.name}.{time.strftime('%Y%m%d-%H%M%S')}")
    try:
        if aside.exists():
            raise OSError("there is one already")
        store.rename(aside)
    except OSError:
        return None, "The Guardian's folder could not be moved, so nothing was changed. Close every program that uses it and try again."
    return aside, ""


def start_over_done(aside):
    where = "~/" + aside.relative_to(Path.home()).as_posix() if aside.is_relative_to(Path.home()) else str(aside)
    return f"Done. Your Guardian is kept in {where}. The next Play on This PC opens character creation."


# "Start over" on a hosted server: the relay that holds the Guardian sets it aside (POST on its own address, the tester key as the
# Bearer token). The same words as the Windows launcher (tools/launcher/src/hosted.cpp) and the Servers page.
GUARDIAN_SERVERS = {"this-pc": "This PC", "ours": "Our servers", "test": "the Test server"}
RELAY_API = "https://d1reimagined.com/api/tester/relay"
RESET_DONE = ("Done. At your next sign-in on {} the game opens character creation, and your old Guardian is set aside then. "
              "An operator can undo this.")
RESET_SESSION_OPEN = "A game of yours is still connected to {}. Close it, wait a minute and try again."
RESET_AGAIN = "You have already started over on {} in the last 24 hours. Try again in {} hour{}."
RESET_OLD_SERVER = "Starting over is not available on this server yet."
RESET_OFFLINE = "Can't reach {}. Check your internet connection and try again."
RESET_FAILED = "The server could not start over. Your Guardian is unchanged. Try again later."


def hosted_start_over_ask(server):
    where = GUARDIAN_SERVERS[server]
    return (f"Your Guardian's level, gear and progress on {where} start again, and the next Play there opens character creation. "
            "Your name and friends stay. An operator can undo this.")


def reset_text(server, status, body):
    """(what worked, "") or ("", why not) for the relay's answer; status 0 is no answer."""
    where = GUARDIAN_SERVERS[server]
    try:
        d = json.loads(body.decode("utf-8"))
        result, retry = d.get("result"), d.get("retry")
    except (ValueError, UnicodeDecodeError, AttributeError):
        result, retry = None, None
    if status == 200 and result == "ok":
        return RESET_DONE.format(where), ""
    if status == 0:
        return "", RESET_OFFLINE.format(where)
    if status == 401:
        return "", KEY_REFUSED_TEXT
    if status == 409 and result == "session_open":
        return "", RESET_SESSION_OPEN.format(where)
    if status == 429 and result == "already_reset":
        hours = max(1, (retry + 3599) // 3600) if isinstance(retry, int) else 24
        return "", RESET_AGAIN.format(where, hours, "" if hours == 1 else "s")
    if result == "failed":
        return "", RESET_FAILED
    if status in (200, 403, 404, 405, 426):        # a server that does not know the call, or does not offer it to this key
        return "", RESET_OLD_SERVER
    return "", f"The servers gave an answer Destiny does not understand (status {status}). Try again in a little while."


def key_request(url, key, body=None):
    """(HTTP status, body) of one request with the tester key as the Bearer token; (0, b"") with no answer. No redirect is followed."""
    headers = {"Authorization": "Bearer " + key, "Accept": "application/json", "User-Agent": f"ProjectTigerLinuxLauncher/{VERSION}"}
    if body is not None:
        headers["Content-Type"] = "application/json"
    try:
        with urllib.request.build_opener(_NoRedirect).open(urllib.request.Request(url, data=body, headers=headers), timeout=30) as r:
            return r.status, r.read(BODY_MAX + 1)
    except urllib.error.HTTPError as e:
        return e.code, e.read(BODY_MAX + 1)
    except (urllib.error.URLError, OSError, ValueError):
        return 0, b""


def reset_relay_url(server, key, src):
    """(the relay address of `server` as d1-linux.sh hosted finds it, "") or ("", why not). Never logged."""
    url = read_test_relay() if server == "test" else ""
    url = url or os.environ.get("D1_LAUNCHER_RELAY_URL", "")
    for folder in (CONF_DIR, Path(src) if src else None, HERE.parent):
        if url or folder is None:
            continue
        try:
            for line in (folder / "launcher.env").read_text(encoding="utf-8-sig").splitlines():
                k, eq, v = line.partition("=")
                if eq and k.strip() == "D1_RELAY_URL":
                    url = v.strip()
        except OSError:
            pass
    if not url:
        status, body = key_request(os.environ.get("D1_RELAY_API") or RELAY_API, key)
        if status in (401, 403):
            return "", KEY_REFUSED_TEXT
        try:
            url = json.loads(body.decode("utf-8"))["relay_url"] if status == 200 else ""
        except (ValueError, UnicodeDecodeError, KeyError, TypeError):
            url = ""
    if not isinstance(url, str) or not re.match(r"wss?://[^\s\"']+$", url):
        return "", RESET_OFFLINE.format(GUARDIAN_SERVERS[server])
    return url, ""


def reset_hosted_guardian(key, server, src):
    """(notice, error) after asking the server `server` ("ours" or "test") to start the key's Guardian over. Blocking."""
    url, why = reset_relay_url(server, key, src)
    if not url:
        return "", why
    return reset_text(server, *key_request("http" + url[2:], key, json.dumps({"server": server}).encode()))


def local_session_running(script):
    """True when a This PC session is running from any source (d1-linux.sh running: its pid file, or one of our servers)."""
    try:
        return subprocess.run(["bash", str(script), "running"], capture_output=True, timeout=30, stdin=subprocess.DEVNULL).returncode == 0
    except (OSError, subprocess.SubprocessError):
        return True   # cannot tell: do not move the store


def installed_version(root=None):
    root = root or REL
    try:
        first = (Path(root) / "RELEASE.txt").read_text().splitlines()[0]
    except (OSError, IndexError, TypeError):
        return None
    m = re.search(r"tester release\s+(\S+)", first, re.I)
    return parse_version(m[1]) if m else None


def url_allowed(url):
    try:
        u = urllib.parse.urlsplit(url)
    except ValueError:
        return False
    if u.username or u.password or not u.hostname:
        return False
    return u.scheme == "https" or (u.scheme == "http" and u.hostname.lower() in ("127.0.0.1", "localhost"))


def linux_zip_names(v):
    t = version_text(v)
    return [f"ProjectTiger-{PLAT}-{t}.zip"]


def parse_latest_release(text):
    """The release answer (GitHub's shape) -> {version, tag, zip_name, zip_url, zip_size, zip_digest, sums_url}."""
    try:
        root = json.loads(text)
    except ValueError:
        raise UpdateError("the release answer is not valid JSON")
    if not isinstance(root, dict):
        raise UpdateError("the release answer is not valid JSON")
    if root.get("draft"):
        raise UpdateError("the latest release is a draft")
    if root.get("prerelease"):
        raise UpdateError("the latest release is a pre-release")
    version = parse_release_tag(root.get("tag_name"))
    if version is None:
        raise UpdateError("the latest release's tag is not of the form vX.Y.Z")
    assets = root.get("assets")
    if not isinstance(assets, list):
        raise UpdateError("the latest release lists no files")
    by_name = {}
    for a in assets:
        if isinstance(a, dict) and isinstance(a.get("name"), str) and isinstance(a.get("browser_download_url"), str):
            if a["name"] in by_name:
                raise UpdateError(f"the latest release lists {a['name']} twice")
            by_name[a["name"]] = a
    zip_name = next((n for n in linux_zip_names(version) if n in by_name), None)
    if zip_name is None:
        raise UpdateError(f"the latest release has no {linux_zip_names(version)[0]}")
    if UPDATE_SUMS not in by_name:
        raise UpdateError(f"the latest release has no {UPDATE_SUMS}")
    a = by_name[zip_name]
    size = a.get("size")
    size = size if isinstance(size, int) and not isinstance(size, bool) else 0
    if size < 0 or size > ZIP_MAX:
        raise UpdateError(f"the size of {zip_name} is not plausible")
    digest = ""
    raw = a.get("digest")
    if isinstance(raw, str) and raw.lower().startswith("sha256:"):
        digest = raw[7:].lower()
        if not re.fullmatch(r"[0-9a-f]{64}", digest):
            raise UpdateError(f"the SHA-256 digest of {zip_name} in the release answer is invalid")
    info = {"version": version, "tag": root["tag_name"], "zip_name": zip_name, "zip_url": a["browser_download_url"], "zip_size": size,
            "zip_digest": digest, "sums_url": by_name[UPDATE_SUMS]["browser_download_url"]}
    if not url_allowed(info["zip_url"]) or not url_allowed(info["sums_url"]):
        raise UpdateError("a download address of the latest release is not allowed (https only)")
    return info


def find_sha256(sums, name):
    """The lower-case hash of the line '<64 hex> <space or *><name>' for exactly `name`; None when there is none or two lines disagree."""
    found = set()
    for line in sums.splitlines():
        m = re.fullmatch(r"([0-9a-fA-F]{64}) [ *](.+)", line.rstrip("\r"))
        if m and m[2] == name:
            found.add(m[1].lower())
    return found.pop() if len(found) == 1 else None


def rel_path_ok(rel):
    """The normalized relative path, or None for one an update must never write."""
    if not rel or rel.startswith(("/", "\\")) or ":" in rel or any(ord(c) < 32 or ord(c) == 127 for c in rel):
        return None
    parts = rel.replace("\\", "/").split("/")
    if any(p in ("", ".", "..") or p != p.rstrip(" .") for p in parts):
        return None
    low = [p.lower() for p in parts]
    if low[0] in (".update", STAGING) or low[:3] == ["bin", PLAT, "user"] or low[-1] in USER_FILE_NAMES:
        return None
    return "/".join(parts)


def plan_swap(rels, exists):
    """The moves that install `rels`: for each, its old file to the backup first (when there is one), then the new file in."""
    moves, seen = [], set()
    for rel in sorted(rels):
        if rel.lower() in seen:
            raise UpdateError(f"two files of the release differ only by letter case: {rel}")
        seen.add(rel.lower())
        kind = exists(rel)
        if kind == "dir":
            raise UpdateError(f"{rel} is a folder in this install but a file in the release")
        if kind == "file":
            moves.append(["backup", rel])
        moves.append(["install", rel])
    return moves


def _move(kind, rel, root, new, backup):
    src, dst = {"backup": (root, backup), "install": (new, root), "unbackup": (backup, root), "uninstall": (root, new)}[kind]
    dst = Path(dst) / rel
    dst.parent.mkdir(parents=True, exist_ok=True)
    os.replace(Path(src) / rel, dst)


def rollback_plan(moves):
    """Keep the first move for each path. Older launchers can undo the whole list at any point:
    restore a replacement directly from its backup (if made), or take a newly added file out.
    Listing an install after a backup would let them take out an untouched original."""
    plan = []
    for i, move in enumerate(moves):
        if not isinstance(move, (list, tuple)) or len(move) != 2:
            raise ValueError("invalid swap move")
        kind, rel = move
        if kind not in ("backup", "install") or not isinstance(rel, str) or rel_path_ok(rel) != rel:
            raise ValueError("invalid swap move")
        if i and moves[i - 1][1] == rel:
            if moves[i - 1][0] != "backup" or kind != "install":
                raise ValueError("invalid swap order")
            continue
        plan.append(move)
    return plan


def rollback(plan, root, new, backup):
    """A rename leaves its destination in place and its source absent. Undo only those moves,
    so the same journal also works if the rollback itself was interrupted."""
    def present(path):
        try:
            path.lstat()
        except FileNotFoundError:
            return False
        return True

    error = None
    for kind, rel in reversed(plan):
        try:
            if kind == "backup" and not present(backup / rel):
                continue
            if present(root / rel) and not present(new / rel):
                _move("uninstall", rel, root, new, backup)
            if kind == "backup":
                _move("unbackup", rel, root, new, backup)
        except OSError as e:
            error = e
    if error:
        raise error                                      # keep the journal and backups for the next start


def recover_interrupted(root):
    """A swap that was cut off (power, crash): put the files back. Returns the version text of the interrupted update, or ''."""
    upd = Path(root) / ".update"
    journal = upd / "swap-journal.json"
    if not journal.is_file():
        return ""
    try:
        j = json.loads(journal.read_text())
        # Older journals count individual moves. Include the one possibly in flight.
        moves, done = j["moves"], j["done"]
        if not isinstance(moves, list) or type(done) is not int or not 0 <= done <= len(moves):
            raise ValueError("invalid swap progress")
        plan = rollback_plan(moves[:done + 1])
        if not j["new"] or not j["backup"]:
            raise ValueError("missing swap folders")
        newdir, backup = Path(j["new"]), Path(j["backup"])
    except (ValueError, KeyError, TypeError):
        journal.unlink(missing_ok=True)
        return ""
    rollback(plan, Path(root), newdir, backup)
    journal.unlink(missing_ok=True)
    return j.get("version", "")


def clean_update_folder(root, installed):
    """Delete the downloads and backups of updates up to the installed version (and leftovers that are neither)."""
    upd = Path(root) / ".update"
    if not upd.is_dir() or (upd / "swap-journal.json").exists():
        return
    for p in upd.iterdir():
        name = p.name[7:] if p.name.startswith("backup-") else p.name
        v = parse_version(name)
        if p.is_dir() and v is not None and installed is not None and v <= installed:
            shutil.rmtree(p, ignore_errors=True)
    try:
        upd.rmdir()
    except OSError:
        pass


class _SafeRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if not url_allowed(newurl):
            raise UpdateError("the server sent the launcher to an address that is not allowed")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


class _SameHostRedirect(_SafeRedirect):
    """A redirect that stays on the host of the request (the mission status fetch)."""
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if urllib.parse.urlsplit(newurl).netloc.lower() != urllib.parse.urlsplit(req.full_url).netloc.lower():
            raise UpdateError("the server sent the launcher to another host")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def http_open(url, accept="*/*", timeout=20, same_host=False):
    if not url_allowed(url):
        raise UpdateError("that address is not allowed (https only)")
    req = urllib.request.Request(url, headers={"Accept": accept, "User-Agent": f"ProjectTigerLinuxLauncher/{VERSION}"})
    return urllib.request.build_opener(_SameHostRedirect if same_host else _SafeRedirect).open(req, timeout=timeout)


def fetch_latest_text():
    try:
        with http_open(os.environ.get(UPDATE_ENV) or UPDATE_URL, "application/vnd.github+json", 15) as r:
            return r.read(2_000_000).decode("utf-8", "replace")
    except UpdateError:
        raise
    except (OSError, ValueError) as e:                  # urllib.error.URLError is an OSError
        raise UpdateError(f"the project's server could not be reached ({e.__class__.__name__})")


def fetch_info():
    """The home's public info panels (players online, this week's rotation) from the site of the releases address; "" is not available."""
    base = os.environ.get(UPDATE_ENV) or UPDATE_URL
    out = {"players": "", "rotation": "", "status": "Unreachable", "notice": None}

    def get(path):
        url = bridge.site_api_url(base, path, url_allowed)
        try:
            with http_open(url, "application/json", 8, same_host=True) as r:
                return r.read(bridge.INFO_MAX + 1).decode("utf-8", "replace")
        except (UpdateError, OSError, ValueError):
            return ""
    out["players"] = bridge.players_text(get(bridge.PLAYERS_PATH))
    out["rotation"] = bridge.rotation_text(get(bridge.ROTATION_PATH))
    if os.environ.get("D1_NO_NOTICE") != "1":
        out["notice"] = bridge.parse_notice(get(bridge.NOTICE_PATH))
    if out["players"]:
        out["status"] = "Online"
    return out


def fetch_latest():
    """Ask for the newest release; returns the release info (see parse_latest_release)."""
    return parse_latest_release(fetch_latest_text())


def newer_release(root=None):
    """(info, installed) when the newest release is newer than the installed one, else (None, installed)."""
    installed = installed_version(root)
    if installed is None:
        raise UpdateError("this folder's RELEASE.txt does not say which release it is")
    text = fetch_latest_text()
    try:
        tag = json.loads(text).get("tag_name")
    except (ValueError, AttributeError):
        tag = None
    latest = parse_release_tag(tag)
    if latest is not None and latest <= installed:      # nothing newer: no need for the Linux zip to be attached yet
        return None, installed
    info = parse_latest_release(text)
    return (info if info["version"] > installed else None), installed


def download_file(url, dest, size_hint, progress, cancelled):
    """Stream `url` into `dest`; returns its SHA-256. progress(done_bytes, total_bytes)."""
    h, done = hashlib.sha256(), 0
    try:
        with http_open(url, timeout=30) as r, open(dest, "wb") as out:
            total = int(r.headers.get("Content-Length") or 0) or size_hint
            while True:
                if cancelled():
                    raise UpdateError("cancelled")
                chunk = r.read(262144)
                if not chunk:
                    break
                done += len(chunk)
                if done > ZIP_MAX or (size_hint and done > size_hint):
                    raise UpdateError("the download is larger than the release says")
                h.update(chunk)
                out.write(chunk)
                progress(done, total)
    except UpdateError:
        raise
    except OSError as e:
        raise UpdateError(f"the download failed ({e.__class__.__name__}: {e})")
    if size_hint and done != size_hint:
        raise UpdateError("the download is shorter than the release says")
    return h.hexdigest()


def extract_release(zip_path, dest, expect_version, cancelled=lambda: False):
    """Unpack the release zip (one top folder) into `dest`; every path is checked first. Returns the relative paths."""
    try:
        zf = zipfile.ZipFile(zip_path)
    except (OSError, zipfile.BadZipFile):
        raise UpdateError("the download is not a zip file")
    with zf:
        infos = zf.infolist()
        tops = {i.filename.replace("\\", "/").split("/", 1)[0] for i in infos}
        strip = len(tops) == 1 and all("/" in i.filename.replace("\\", "/").rstrip("/") or i.is_dir() for i in infos)
        entries, total = [], 0
        for i in infos:
            name = i.filename.replace("\\", "/")
            if strip:
                name = name.split("/", 1)[1] if "/" in name else ""
            if not name:
                continue
            if i.is_dir():
                if name.rstrip("/") and rel_path_ok(name.rstrip("/")) is None:
                    raise UpdateError(f"the release has a path an update must not write: {i.filename}")
                continue
            mode = i.external_attr >> 16
            if mode and not stat.S_ISREG(mode):
                raise UpdateError(f"the release holds something that is not a plain file: {i.filename}")
            rel = rel_path_ok(name)
            if rel is None:
                raise UpdateError(f"the release has a path an update must not write: {i.filename}")
            entries.append((i, rel, mode))
            total += i.file_size
        names = [r for _, r, _ in entries]
        if "RELEASE.txt" not in names or f"{PLAT}/d1-launcher.py" not in names or f"{PLAT}/{SCRIPT_NAME}" not in names:
            raise UpdateError(f"the download is not a {PLAT} release of the project")
        free = shutil.disk_usage(dest.parent if dest.parent.exists() else Path("/")).free
        if free < total + 200 * 1024 * 1024:
            raise UpdateError(f"not enough free space ({total // 1_000_000} MB are needed to unpack the release)")
        Path(dest).mkdir(parents=True, exist_ok=True)
        for i, rel, mode in entries:
            if cancelled():
                raise UpdateError("cancelled")
            target = Path(dest) / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            with zf.open(i) as src, open(target, "wb") as out:
                shutil.copyfileobj(src, out, 1 << 20)
            os.chmod(target, ((mode & 0o777) if mode else 0o644) | 0o600)
            try:
                if i.date_time[0] >= 1980:
                    ts = time.mktime(i.date_time + (0, 0, -1))
                    os.utime(target, (ts, ts))        # the AppImage's unpack folder is keyed by size and time: keep the zip's time
            except (OverflowError, ValueError, OSError):
                pass
    text = (Path(dest) / "RELEASE.txt").read_text(errors="replace")
    m = re.search(r"tester release\s+(\S+)", text.splitlines()[0] if text else "", re.I)
    if not m or parse_version(m[1]) != expect_version:
        raise UpdateError("the release inside the zip is not the one that was announced")
    return names


def verify_tree(root, rels, cancelled=lambda: False):
    """The release's own SHA256SUMS.txt must hold for the unpacked files (the CI check, done on this PC)."""
    try:
        lines = (Path(root) / "SHA256SUMS.txt").read_text(errors="replace").splitlines()
    except OSError:
        raise UpdateError("the release has no SHA256SUMS.txt")
    want = {}
    for line in lines:
        m = re.fullmatch(r"([0-9a-fA-F]{64}) [ *](.+)", line.rstrip("\r"))
        if m:
            want[m[2][2:] if m[2].startswith("./") else m[2]] = m[1].lower()
    if not want:
        raise UpdateError("the release's SHA256SUMS.txt lists no files")
    for rel, digest in want.items():
        if cancelled():
            raise UpdateError("cancelled")
        if rel_path_ok(rel) is None or rel not in rels:
            raise UpdateError(f"SHA256SUMS.txt names a file that is not in the release: {rel}")
        h = hashlib.sha256()
        with open(Path(root) / rel, "rb") as fh:
            for block in iter(lambda: fh.read(1 << 20), b""):
                h.update(block)
        if h.hexdigest() != digest:
            raise UpdateError(f"{rel} does not match the release's SHA256SUMS.txt")


def forget_old_unpacks(keep_appimage):
    """The emulator's AppImage is unpacked once into a folder named size-time; drop the folders of older AppImages."""
    base = Path(os.environ.get("D1_DATA") or d1paths.user_folder(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local" / "share", "ProjectTiger/data", "D1Reimagined")) / "appimage"
    try:
        st = Path(keep_appimage).stat()
        keep = f"{st.st_size}-{int(st.st_mtime)}"
        for p in base.iterdir():
            if p.is_dir() and re.fullmatch(r"\d+-\d+", p.name) and p.name != keep:
                shutil.rmtree(p, ignore_errors=True)
    except OSError:
        pass


def stage_release(info, work, progress, cancelled, keep_zip=False):
    """Download, check (SHA256SUMS-linux.txt, the release's digest, its own SHA256SUMS.txt) and unpack `info` into work/tree. The install is
    not touched. Returns (tree, rels, zip_sha256)."""
    progress("Checking the release's checksum list...", -1)
    try:
        with http_open(info["sums_url"], timeout=30) as r:
            sums = r.read(1_000_000).decode("utf-8", "replace")
    except OSError as e:
        raise UpdateError(f"the project's server could not be reached ({e.__class__.__name__})")
    want = find_sha256(sums, info["zip_name"])
    if want is None:
        raise UpdateError(f"{UPDATE_SUMS} has no single line for {info['zip_name']}")
    if info["zip_digest"] and info["zip_digest"] != want:
        raise UpdateError("the release's two checksums for the zip disagree")
    zpath = work / info["zip_name"]

    def prog(done, total):
        progress(f"Downloading {info['zip_name']}  ({done / 1e6:.0f} of {total / 1e6:.0f} MB)" if total else f"Downloading... {done / 1e6:.0f} MB",
                 int(done * 100 / total) if total else -1)

    got = download_file(info["zip_url"], zpath, info["zip_size"], prog, cancelled)
    if got != want:
        raise UpdateError("the download does not match its SHA-256; it was not installed")
    progress("Unpacking...", -1)
    tree = work / "tree"
    rels = extract_release(zpath, tree, info["version"], cancelled)
    if not keep_zip:
        zpath.unlink(missing_ok=True)
    progress("Checking every file...", -1)
    verify_tree(tree, set(rels), cancelled)
    if cancelled():
        raise UpdateError("cancelled")
    return tree, rels, want


def install_tree(root, tree, rels, upd, backup, vt, progress):
    """Swap the unpacked files of a checked release into the install (the old ones go to the backup; a failure puts everything back)."""
    root = Path(root)
    progress("Installing...", -1)
    moves = plan_swap(rels, lambda rel: "dir" if (root / rel).is_dir() else "file" if (root / rel).exists() else "no")
    for rel in rels:                                    # a parent that is a file in the install would break the move
        p = (root / rel).parent
        while p != root:
            if p.exists() and not p.is_dir():
                raise UpdateError(f"{p.relative_to(root)} is a file in this install but a folder in the release")
            p = p.parent
    journal = upd / "swap-journal.json"
    backup.mkdir(parents=True)                         # only this swap may have left files here
    run_swap(moves, root, tree, backup, journal, vt)


def clear_update(work, backup):
    if (work.parent / "swap-journal.json").exists():
        raise UpdateError("an unfinished update needs recovery. Restart the launcher before updating again")
    shutil.rmtree(work, ignore_errors=True)
    shutil.rmtree(backup, ignore_errors=True)


def do_update(info, root, progress, cancelled):
    """Download, check, unpack and swap in the release `info`. progress(text, percent or -1). Raises UpdateError."""
    root = Path(root)
    vt = version_text(info["version"])
    upd = root / ".update"
    work, backup = upd / vt, upd / ("backup-" + vt)
    clear_update(work, backup)
    work.mkdir(parents=True, exist_ok=True)
    try:
        tree, rels, _ = stage_release(info, work, progress, cancelled)
        install_tree(root, tree, rels, upd, backup, vt, progress)
    except (UpdateError, OSError) as e:
        clear_update(work, backup)
        raise e if isinstance(e, UpdateError) else UpdateError(f"{e.__class__.__name__}: {e}")
    appimage = root / "bin" / "linux" / "shadPS4.AppImage"
    if appimage.is_file():
        forget_old_unpacks(appimage)
    shutil.rmtree(work, ignore_errors=True)               # the backup stays until the next start (clean_update_folder)


# ---------------------------------------------------------------- updates in the background, applied at the next start
def background_interval_seconds(rnd=None):
    """The wait before the next background look: 30 minutes +/- up to 5 (rnd: a number from 0 to 1, for tests)."""
    import random
    r = random.random() if rnd is None else rnd
    return int(BACKGROUND_CHECK_MINUTES * 60 + (2 * r - 1) * BACKGROUND_JITTER_SECONDS)


def update_check_disabled():
    return bool(os.environ.get("D1_NO_UPDATE_CHECK")) or read_env().get("D1_NO_UPDATE_CHECK") == "1"


def parse_ready(text):
    """ready.json -> {tag, dir, sha256}; None when it is not one of this version (tag vX.Y.Z, dir = update-staging/<tag>, a SHA-256)."""
    try:
        j = json.loads(text)
    except (ValueError, TypeError):
        return None
    if not isinstance(j, dict):
        return None
    tag, d, sha = j.get("tag"), j.get("dir"), j.get("sha256")
    if not (isinstance(tag, str) and isinstance(d, str) and isinstance(sha, str)):
        return None
    if parse_release_tag(tag) is None or d != f"{STAGING}/{tag}" or not re.fullmatch(r"[0-9a-fA-F]{64}", sha):
        return None
    return {"tag": tag, "dir": d, "sha256": sha.lower()}


def write_ready(root, ready):
    """ready.json, last, through a temporary file: a partial file is never read."""
    stage = Path(root) / STAGING
    tmp = stage / (READY_NAME + ".tmp")
    tmp.write_text(json.dumps(ready, indent=2) + "\n")
    os.replace(tmp, stage / READY_NAME)


def decide_staged(ready_text, folder_exists, installed, verify):
    """What the start does first -> (action, ready, why). action: "none" (nothing staged), "apply", "discard". The staged release must be
    strictly newer than `installed`; only then is verify(ready) asked (it returns "" or the reason the files are bad)."""
    if not ready_text:
        return ("discard", None, "the staging folder has no ready.json (an unfinished download)") if folder_exists else ("none", None, "")
    ready = parse_ready(ready_text)
    if ready is None:
        return "discard", None, "ready.json is not valid"
    v = parse_release_tag(ready["tag"])
    if installed is None or not v > installed:
        return "discard", None, f"the staged {ready['tag']} is not newer than the running version"
    bad = verify(ready) if verify else ""
    if bad:
        return "discard", None, bad
    return "apply", ready, ""


def tree_rels(tree):
    """Every file below `tree` as a relative path; refused (UpdateError) for a link or a path an update must not write."""
    rels = []
    for dirpath, dirnames, filenames in os.walk(tree):
        for name in dirnames + filenames:
            if (Path(dirpath) / name).is_symlink():
                raise UpdateError("the staged files hold a link")
        for name in filenames:
            rel = (Path(dirpath) / name).relative_to(tree).as_posix()
            if rel_path_ok(rel) is None:
                raise UpdateError(f"the staged files hold a path an update must not write: {rel}")
            rels.append(rel)
    return sorted(rels)


def verify_staged(root, ready):
    """"" when the staged files are the release ready.json says (the zip still has its SHA-256, the tree says the tag and matches the release's
    own SHA256SUMS.txt); else the reason."""
    v = parse_release_tag(ready["tag"])
    work = Path(root) / STAGING / ready["tag"]
    tree = work / "tree"
    try:
        zips = [work / n for n in linux_zip_names(v) if (work / n).is_file()]
        if len(zips) != 1:
            return "the staged zip is missing"
        h = hashlib.sha256()
        with open(zips[0], "rb") as fh:
            for block in iter(lambda: fh.read(1 << 20), b""):
                h.update(block)
        if h.hexdigest() != ready["sha256"]:
            return "the staged zip no longer matches its SHA-256"
        if installed_version(tree) != v:
            return f"the staged files do not say they are {ready['tag']} (RELEASE.txt)"
        verify_tree(tree, set(tree_rels(tree)))
    except (UpdateError, OSError) as e:
        return str(e) or e.__class__.__name__
    return ""


def check_staged(root, installed, log=lambda text: None):
    """At start: the ready.json dict to apply, or None. Staged files that fail the check, are not newer or are unfinished are deleted."""
    stage = Path(root) / STAGING
    if not stage.exists():
        return None
    try:
        text = (stage / READY_NAME).read_text(encoding="utf-8")
    except (OSError, ValueError):                           # ValueError: not UTF-8 (a cut-off write)
        text = ""
    action, ready, why = decide_staged(text, True, installed, lambda r: verify_staged(root, r))
    if action == "apply":
        return ready
    shutil.rmtree(stage, ignore_errors=True)
    log(f"update: staged update discarded ({why})")
    return None


def apply_staged(root, ready, progress=lambda text, pct: None):
    """Move the verified staged release to .update/<version> and swap it in (the same install as do_update). Raises UpdateError."""
    root = Path(root)
    vt = version_text(parse_release_tag(ready["tag"]))
    upd = root / ".update"
    work, backup = upd / vt, upd / ("backup-" + vt)
    clear_update(work, backup)
    try:
        upd.mkdir(parents=True, exist_ok=True)
        os.replace(root / STAGING / ready["tag"], work)
        shutil.rmtree(root / STAGING, ignore_errors=True)    # the staged copy is spent whatever happens: no endless retry
        tree = work / "tree"
        install_tree(root, tree, tree_rels(tree), upd, backup, vt, progress)
    except (UpdateError, OSError) as e:
        clear_update(work, backup)
        raise e if isinstance(e, UpdateError) else UpdateError(f"{e.__class__.__name__}: {e}")
    appimage = root / "bin" / "linux" / "shadPS4.AppImage"
    if appimage.is_file():
        forget_old_unpacks(appimage)
    shutil.rmtree(work, ignore_errors=True)


def stage_latest(root, log=lambda text: None, cancelled=lambda: False):
    """One background look: a release newer than the installed one is downloaded, checked and unpacked into update-staging/<tag>, and
    ready.json is written last. The live install is not touched. Returns the staged tag, or "" (nothing newer, switched off, or already staged).
    Raises UpdateError."""
    root = Path(root)
    if update_check_disabled() or (root / ".update" / "swap-journal.json").exists():
        return ""
    info, _ = newer_release(root)
    if info is None:
        return ""
    try:
        have = parse_ready((root / STAGING / READY_NAME).read_text())
    except OSError:
        have = None
    if have and have["tag"] == info["tag"]:
        return ""
    log(f"update: staging {info['tag']} in the background (the install is not touched)")
    stage = root / STAGING
    shutil.rmtree(stage, ignore_errors=True)
    work = stage / info["tag"]
    try:
        work.mkdir(parents=True)
        tree, rels, sha = stage_release(info, work, lambda text, pct: None, cancelled, keep_zip=True)
        plan_swap(rels, lambda rel: "dir" if (root / rel).is_dir() else "file" if (root / rel).exists() else "no")
        write_ready(root, {"tag": info["tag"], "dir": f"{STAGING}/{info['tag']}", "sha256": sha})
    except (UpdateError, OSError) as e:
        shutil.rmtree(stage, ignore_errors=True)
        raise e if isinstance(e, UpdateError) else UpdateError(f"{e.__class__.__name__}: {e}")
    log(f"update: {info['tag']} ready: applies next time you start")
    return info["tag"]


def apply_staged_at_start(log=lambda text: print(text, file=sys.stderr)):
    """Before the window: an update the last run staged is swapped in, with no prompt. True when it was (the caller restarts).
    Nothing here may stop the launcher starting: any failure discards the staging and goes on with this version."""
    try:
        return _apply_staged_at_start(log)
    except Exception as e:                                  # noqa: BLE001 - the window must open whatever the staging holds
        if REL is not None:
            shutil.rmtree(REL / STAGING, ignore_errors=True)
        log(f"update: the staged update could not be used ({type(e).__name__}: {e}); going on with this version")
        return False


def _apply_staged_at_start(log):
    if REL is None or read_env().get("D1_USE_OWN") == "1" or update_check_disabled():
        return False
    if (REL / ".update" / "swap-journal.json").exists():
        return False                                        # a cut-off update: the window undoes it first
    installed = installed_version()
    if installed is None:
        return False
    ready = check_staged(REL, installed, log)
    if ready is None:
        return False
    log(f"update: applying the staged {ready['tag']}")
    try:
        apply_staged(REL, ready)
    except UpdateError as e:
        shutil.rmtree(REL / STAGING, ignore_errors=True)
        log(f"update: the staged {ready['tag']} could not be installed ({e}); going on with this version")
        return False
    return True


# ---------------------------------------------------------------- client knobs from the project's server
def knobs_url():
    """The address of the client knobs document: D1_CLIENT_KNOBS_URL, else <origin of the releases address>/api/client-knobs; "" when not allowed."""
    over = os.environ.get(KNOBS_URL_ENV)
    if over:
        return over if url_allowed(over) else ""
    try:
        u = urllib.parse.urlsplit(os.environ.get(UPDATE_ENV) or UPDATE_URL)
    except ValueError:
        return ""
    url = f"{u.scheme}://{u.netloc}{KNOBS_PATH}" if u.scheme and u.netloc else ""
    return url if url_allowed(url) else ""


def knob_key_problem(key):
    """None when a server may set `key`, else why not."""
    if not isinstance(key, str) or not KNOB_KEY_RE.fullmatch(key):
        return "the key is not D1_ followed by 1 to 60 of A-Z, 0-9 and _"
    if key in KNOB_DENIED:
        return "the key is one a server may never set"
    if key.startswith("D1_LAUNCHER_"):
        return "the launcher's own keys (D1_LAUNCHER_*) are never set from a server"
    for w in KNOB_DENIED_WORDS:
        if w in key:
            return f"the key names a path, address, program or credential ({w})"
    return None


class _Pairs(list):
    """A JSON object as its (key, value) pairs in order, so a key listed twice is seen twice (the first counts, as in the Windows launcher)."""

    def first(self, key):
        return next((v for k, v in self if k == key), None)


def parse_allow_list(text):
    """The names in remote-knobs.allow: one per line, anything after # is a comment; a line that is not a valid key is ignored."""
    names = set()
    for line in (text or "").lstrip("\ufeff").splitlines():
        name = line.split("#", 1)[0].strip()
        if name and knob_key_problem(name) is None:
            names.add(name)
    return names


def parse_client_knobs(text, allowed):
    """-> {"usable": bool, "accepted": [(key, value)], "dropped": [line], "why": str}. A version other than 1 makes the document unusable; entries
    that fail the checks are dropped (the line names the key, never the value); only keys in `allowed` (the release's remote-knobs.allow) are
    taken, at most 64; a key listed twice: the first counts."""
    out = {"usable": False, "accepted": [], "dropped": [], "why": ""}
    if not isinstance(text, str) or len(text.encode("utf-8", "replace")) > KNOBS_MAX_BYTES:
        out["why"] = "the document is missing or larger than expected"
        return out
    try:
        doc = json.loads(text, object_pairs_hook=_Pairs)
    except (ValueError, RecursionError):
        out["why"] = "the document is not JSON"
        return out
    if not isinstance(doc, _Pairs):
        out["why"] = "the document is not a JSON object"
        return out
    ver = doc.first("version")
    if type(ver) is not int or ver != 1:
        out["why"] = "the document's version is not 1"
        return out
    env = doc.first("env")
    if not isinstance(env, _Pairs):
        out["why"] = "the document has no env object"
        return out
    out["usable"] = True
    seen = set()
    for key, value in env:
        problem = knob_key_problem(key)
        if problem is None and key not in allowed:
            problem = "not allowed"
        if problem is None and not isinstance(value, str):
            problem = "the value is not a string"
        if problem is None and not KNOB_VALUE_RE.fullmatch(value):
            problem = "the value has a character outside A-Z a-z 0-9 _ . , + - or is longer than 64"
        if problem is None and key in seen:
            problem = "listed twice"
        if problem is None and len(out["accepted"]) >= KNOBS_MAX_ENTRIES:
            problem = "more than 64 entries"
        if problem is not None:
            out["dropped"].append(f"dropped {key}: {problem}")
            continue
        seen.add(key)
        out["accepted"].append((key, value))
    return out


def resolve_client_knobs(fetched, cached, allowed):
    """-> (knobs, source, cache_to_write, notes): the fetched document when it is usable (and then it becomes the cache), else the cached copy
    (checked again), else nothing. `fetched` is "" when the fetch failed."""
    notes = []
    if fetched:
        k = parse_client_knobs(fetched, allowed)
        if k["usable"]:
            return k, "server", fetched, notes
        notes.append(f"the server's document is not usable ({k['why']})")
    if cached:
        k = parse_client_knobs(cached, allowed)
        if k["usable"]:
            return k, "cache", "", notes
        notes.append(f"the cached copy is not usable ({k['why']})")
    return parse_client_knobs("", allowed), "none", "", notes


def apply_knob_precedence(accepted, is_set):
    """-> (applied, skipped): the accepted knobs the tester did not set. is_set(key): the tester's process environment or settings file has it."""
    applied, skipped = [], []
    for key, value in accepted:
        (skipped if is_set(key) else applied).append((key, value))
    return applied, [k for k, _ in skipped]


def _fetch_client_knobs_text(url):
    """The document's text, or "" on any failure (this runs on a worker thread: see fetch_client_knobs_text)."""
    deadline = time.monotonic() + KNOBS_TIMEOUT
    try:
        with http_open(url, "application/json", KNOBS_TIMEOUT) as r:
            data = b""
            while len(data) <= KNOBS_MAX_BYTES:
                if time.monotonic() > deadline:
                    return ""
                chunk = r.read(8192)
                if not chunk:
                    break
                data += chunk
            if len(data) > KNOBS_MAX_BYTES:
                return ""
            return data.decode("utf-8")
    except Exception:
        return ""


def fetch_client_knobs_text(url):
    """The document's text, or "" on any failure or when there is no answer within KNOBS_TIMEOUT seconds in all. The fetch runs on a daemon thread
    that owns its result; a late one is left to finish and is never looked at again."""
    if not url:
        return ""
    box = {}

    def work():
        box["text"] = _fetch_client_knobs_text(url)

    t = threading.Thread(target=work, daemon=True)
    t.start()
    t.join(KNOBS_TIMEOUT)
    return box.get("text", "") if not t.is_alive() else ""


def allow_file_path():
    """remote-knobs.allow, shipped in each release beside the session script (tools/launcher/); a source checkout has the same file."""
    return (REL if REL else HERE.parent) / "tools" / "launcher" / "remote-knobs.allow"


def knobs_cache_path():
    return (REL if REL else CONF_DIR) / KNOBS_CACHE_NAME


def client_knobs_for_start(say=lambda text: None):
    """The knobs to add to this start -> {key: value}. A failure never raises; the tester's own knobs (environment, linux.env) win."""
    try:
        if os.environ.get(KNOBS_OFF_ENV) == "1" or read_env().get(KNOBS_OFF_ENV) == "1":
            say("client knobs: switched off (D1_NO_REMOTE_KNOBS=1)")
            return {}
        url = knobs_url()
        fetched = fetch_client_knobs_text(url)
        if not fetched:
            say("client knobs: the server's document could not be fetched" if url else "client knobs: no allowed address")
        cache = knobs_cache_path()
        try:
            cached = cache.read_text() if cache.is_file() else ""
        except OSError:
            cached = ""
        try:
            allowed = parse_allow_list(allow_file_path().read_text(encoding="utf-8"))
        except OSError:
            allowed = set()
        if not allowed:
            say("client knobs: the release's remote-knobs.allow is missing or empty: no knob is allowed")
        knobs, source, to_write, notes = resolve_client_knobs(fetched, cached, allowed)
        for n in notes:
            say("client knobs: " + n)
        if to_write:
            try:
                cache.parent.mkdir(parents=True, exist_ok=True)
                tmp = cache.with_name(cache.name + ".tmp")
                tmp.write_text(to_write)
                os.replace(tmp, cache)
            except OSError:
                say("client knobs: the cache could not be written")
        for line in knobs["dropped"]:
            say("client knobs: " + line)
        own = read_env()
        applied, skipped = apply_knob_precedence(knobs["accepted"], lambda k: k in os.environ or k in own)
        say(f"client knobs: from the {source}: {len(applied)} applied" + (f" ({', '.join(k for k, _ in applied)})" if applied else ""))
        if skipped:
            say("client knobs: left as the tester set them: " + ", ".join(skipped))
        return dict(applied)
    except Exception as e:                              # nothing here may stop a start
        say(f"client knobs: skipped ({e.__class__.__name__})")
        return {}


def run_swap(moves, root, new, backup, journal, vt):
    """Publish the complete rollback plan once, before touching the install."""
    plan = rollback_plan(moves)
    tmp = Path(str(journal) + ".tmp")
    with open(tmp, "w") as f:                          # on disk before the first rename: a power cut must find the plan
        f.write(json.dumps({"moves": plan, "done": len(plan), "version": vt, "new": str(new), "backup": str(backup)}))
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, journal)
    try:
        fd = os.open(journal.parent, os.O_RDONLY)
        try:
            os.fsync(fd)
        finally:
            os.close(fd)
    except OSError:
        pass                                           # no directory sync on Windows
    try:
        for kind, rel in moves:
            _move(kind, rel, root, new, backup)
        journal.unlink(missing_ok=True)
    except Exception as e:
        rollback(plan, root, new, backup)
        journal.unlink(missing_ok=True)
        raise UpdateError(f"a file could not be replaced ({e}); nothing was changed")


class UpdateCheckThread(QThread):
    done = pyqtSignal(object, object, str)        # info or None, installed or None, error text

    def run(self):
        try:
            info, inst = newer_release()
            self.done.emit(info, inst, "")
        except UpdateError as e:
            self.done.emit(None, None, str(e))
        except Exception as e:                      # never let a check take the launcher down
            self.done.emit(None, None, f"{e.__class__.__name__}: {e}")


class MissionStatusThread(QObject):
    """The one status fetch at startup. A daemon thread, not a QThread: closing the launcher never waits for it and cannot abort on it, and
    an answer that lands after close is dropped."""
    done = pyqtSignal(object)                     # {index: (status, note)}, empty on any failure

    def __init__(self, parent):
        super().__init__(parent)
        self.closed = False

    def start(self):
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        try:
            result = parse_mission_status(fetch_mission_status_text(mission_status_url()))
        except Exception:                           # never let it take the launcher down
            result = {}
        if self.closed:
            return
        try:
            self.done.emit(result)
        except RuntimeError:                        # the object is gone: the launcher closed
            pass


class StageThread(QThread):
    """One background look for a newer release (stage_latest): never touches the install."""
    done = pyqtSignal(str, str)                   # the staged tag ("" when none), an error text

    def __init__(self, parent):
        super().__init__(parent)
        self.stop = False                         # set when the launcher closes: the download stops between chunks

    def run(self):
        try:
            self.done.emit(stage_latest(REL, cancelled=lambda: self.stop), "")
        except UpdateError as e:
            self.done.emit("", str(e))
        except Exception as e:
            self.done.emit("", f"{e.__class__.__name__}: {e}")


class CallThread(QThread):
    """fn(*args) on a worker thread; done carries its result (None when it raised)."""
    done = pyqtSignal(object)

    def __init__(self, parent, fn, *args):
        super().__init__(parent)
        self.fn, self.args = fn, args

    def run(self):
        try:
            self.done.emit(self.fn(*self.args))
        except Exception:
            self.done.emit(None)


class UpdateThread(QThread):
    progress = pyqtSignal(str, int)
    done = pyqtSignal(str)                        # "" on success, else the reason

    def __init__(self, parent, info, root):
        super().__init__(parent)
        self.info, self.root, self.stop = info, root, False

    def run(self):
        try:
            do_update(self.info, self.root, lambda t, p: self.progress.emit(t, p), lambda: self.stop)
            self.done.emit("")
        except UpdateError as e:
            self.done.emit(str(e))
        except Exception as e:
            self.done.emit(f"{e.__class__.__name__}: {e}")



# ---------------------------------------------------------------- sending a bug report to the project
# The same request as the Windows launcher's "Send report" (tools/launcher/src/upload.cpp): POST multipart/form-data to the project's
# report address, a JSON `meta` part and one zip, only after the tester presses Send. The zip holds an allow-list of files from one run,
# with keys, server addresses, the home folder, the user name and the PC name removed.
REPORT_URL = "https://d1reimagined.com/api/reports"
REPORT_ENV = "D1_REPORT_API"                      # a test server; plain http is allowed only to 127.0.0.1 or localhost
REPORT_MAX = 25 * 1024 * 1024                     # the whole request
REPORT_RESERVE = 64 * 1024                        # room kept for the meta part and the part headers
DESCRIPTION_MAX = 4000
PENDING_MAX_ATTEMPTS = 3
DATA_DIR = d1paths.user_folder(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local" / "share", "ProjectTiger/launcher", "d1reimagined")
PENDING_DIR = DATA_DIR / "pending-reports"
INSTALL_ID_FILE = DATA_DIR / "install-id.txt"
NOTICE_FILE = DATA_DIR / "notice.txt"
REPORT_LOGS = ("emulator.log", "relay.log", "relay.err.log", "responder.log", "responder.err.log", "responder-loopback.log",
               "responder-loopback.err.log", "shadnet.log", "shadnet.err.log", "activity-host.log", "activity-host.err.log")
REPORT_NOTICE = ("Logs can contain details about your PC. User folders and the PC name are replaced before sending. "
                 "Reports are kept for 180 days; quote the report id to have one deleted.")
UUID4_RE = re.compile(r"[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}")


def scrub_report(text):
    """scrub() (keys, addresses, home folder, install ids, the Guardian name) and the user name and PC name as well."""
    text = scrub(text)
    names = []
    try:
        names.append((getpass.getuser(), "<user>"))
    except (KeyError, OSError):
        pass
    names.append((socket.gethostname().split(".")[0], "<pc>"))
    for word, rep in names:
        if len(word) >= 3 and word.lower() not in ("root", "user", "localhost"):
            text = re.sub(r"(?<![A-Za-z0-9_])" + re.escape(word) + r"(?![A-Za-z0-9_])", rep, text)
    return text


def install_id():
    """A random UUID made once and kept (not from any hardware or account); it says that two reports came from one install."""
    try:
        v = INSTALL_ID_FILE.read_text().strip()
        if UUID4_RE.fullmatch(v):
            return v
    except OSError:
        pass
    v = str(uuid.uuid4())
    try:
        DATA_DIR.mkdir(parents=True, exist_ok=True)
        fd = os.open(INSTALL_ID_FILE, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(fd, "w") as fh:
            fh.write(v + "\n")
    except OSError:
        pass
    return v


def mac_output(*cmd):
    """The output of one of macOS's own tools, "" when it cannot be read."""
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=5).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return ""


def pc_facts():
    """The release, the emulator commit, the OS, the CPU and the RAM for the report's meta."""
    facts = {"release": "", "emulator_rev": "", "os": "", "cpu": "", "ram_gb": 0}
    try:
        text = (REL / "RELEASE.txt").read_text(errors="replace") if REL else ""
        m = re.search(r"tester release\s+(\S+)", text.splitlines()[0] if text else "", re.I)
        facts["release"] = m[1] if m else ""
        m = re.search(r"^Emulator commit \([^)]*\):\s*([0-9a-f]+)", text, re.M)
        facts["emulator_rev"] = m[1] if m else ""
    except OSError:
        pass
    if MAC:
        facts["os"] = f"macOS {mac_output('sw_vers', '-productVersion') or 'unknown'} ({platform.machine()})"
        facts["cpu"] = mac_output("sysctl", "-n", "machdep.cpu.brand_string")
        size = mac_output("sysctl", "-n", "hw.memsize")
        facts["ram_gb"] = round(int(size) / 1024 ** 3) if size.isdigit() else 0
        return facts
    pretty = ""
    try:
        for l in Path("/etc/os-release").read_text().splitlines():
            if l.startswith("PRETTY_NAME="):
                pretty = l.split("=", 1)[1].strip('"')
    except OSError:
        pass
    facts["os"] = f"{pretty or 'Linux'} (kernel {platform.release()})"
    try:
        for l in Path("/proc/cpuinfo").read_text().splitlines():
            if l.startswith("model name"):
                facts["cpu"] = l.split(":", 1)[1].strip()
                break
    except OSError:
        pass
    try:
        for l in Path("/proc/meminfo").read_text().splitlines():
            if l.startswith("MemTotal:"):
                facts["ram_gb"] = round(int(l.split()[1]) / 1024 / 1024)
                break
    except (OSError, ValueError, IndexError):
        pass
    return facts


def gpu_from_log(text):
    m = re.search(r"GPU_Model:\s*([^\r\n]+)", text)
    return m[1].strip() if m else ""


def read_text_tail(path, limit):
    """The text of a file; when it is larger than `limit` bytes, its last `limit` bytes (cut at a line)."""
    try:
        size = path.stat().st_size
        with open(path, "rb") as fh:
            if size > limit:
                fh.seek(size - limit)
                fh.readline()
            data = fh.read()
    except OSError:
        return None
    return data.decode("utf-8", "replace"), size > limit


def sandbox_command(root, env, pid, mac=MAC, machine=None):
    """The "Mission sandbox" command: the release's Node, tools/script-host/tools/launch.mjs, the game folders and the
    launcher's process id (the sandbox ends with it). None when this folder has no sandbox."""
    node = root / (f"bin/macos/node/{machine or platform.machine()}/node" if mac else "bin/linux/node/node")
    if os.environ.get("D1_NODE"):       # a developer checkout can name its own
        node = Path(os.environ["D1_NODE"])
    script = root / "tools/script-host/tools/launch.mjs"
    if not (node.is_file() and script.is_file()):
        return None
    command = [str(node), str(script), "--parent", str(pid)]
    for flag, key in (("--game", "D1_GAME"), ("--update", "D1_UPDATE")):
        if env.get(key):
            command += [flag, env[key]]
    return command


def report_files(run, env, *, launcher_log=""):
    """[(name, text)] of a report for one run folder (or none): every text goes through scrub_report."""
    facts = pc_facts()
    out = []
    emu_text = ""
    if run:
        run = Path(run)
        for name in REPORT_LOGS:
            p = run / name
            if p.is_symlink() or not p.is_file():
                continue
            got = read_text_tail(p, 12 * 1024 * 1024 if name == "emulator.log" else 1024 * 1024)
            if got is None:
                continue
            text, cut = got
            if name == "emulator.log":
                emu_text = text
            out.append((name, scrub_report(("[the first part of this log is left out: it is longer than the report allows]\n" if cut else "") + text)))
    sysl = [f"release: {facts['release'] or 'unknown'}", f"emulator commit: {facts['emulator_rev'] or 'unknown'}", f"os: {facts['os']}",
            f"cpu: {facts['cpu'] or 'unknown'}", f"ram: {facts['ram_gb']} GB", f"gpu: {gpu_from_log(emu_text) or 'unknown'}"]
    if not MAC:
        sysl.append(f"desktop: {os.environ.get('XDG_CURRENT_DESKTOP', 'unknown')} ({os.environ.get('XDG_SESSION_TYPE', 'unknown')})")
    out.insert(0, ("system.txt", scrub_report("\n".join(sysl) + "\n")))
    out.insert(0, ("report.txt", scrub_report(build_report(run, env))))
    if launcher_log:
        out.append(("launcher-start.log", scrub_report(launcher_log)))
    sandbox = read_text_tail(data_dir(env) / "sandbox" / "sandbox.log", 1024 * 1024)  # steps and errors, no game data
    if sandbox is not None:
        out.append(("sandbox.log", scrub_report(sandbox[0])))
    return out


def make_report_zip(files):
    """(zip bytes, names left out). Largest logs go first until the request fits in REPORT_MAX; report.txt always stays and says so."""
    files, dropped = list(files), []
    limit = REPORT_MAX - REPORT_RESERVE
    while True:
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
            for name, text in files:
                if name == "report.txt" and dropped:
                    text += "\nLeft out to keep the report under %d MB:\n" % (REPORT_MAX // 1024 // 1024) + "".join(f"  {n}\n" for n in dropped)
                z.writestr(zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)), text, zipfile.ZIP_DEFLATED)
        data = buf.getvalue()
        if len(data) <= limit:
            return data, dropped
        big = [f for f in files if f[0] != "report.txt"]
        if not big:
            return data, dropped
        victim = max(big, key=lambda f: len(f[1]))
        dropped.append(victim[0])
        files.remove(victim)


def report_relay_session(run):
    """Match a hosted report to its own relay session without accepting arbitrary log text."""
    if not run or not Path(run).name.endswith("-hosted"):
        return None
    for name in ("relay.log", "relay.err.log"):
        path = Path(run) / name
        if path.is_symlink() or not path.is_file():
            continue
        result = read_text_tail(path, 1024 * 1024)
        if result:
            match = re.search(r"^d1-relay: ready session=([0-9a-f]{1,16}-[0-9a-f]{4,8}) slot=[0-9]+\s*$", result[0], re.M)
            if match:
                return match[1]
    return None


def build_meta(description, contact, run, upload_uid):
    facts = pc_facts()
    gpu = ""
    if run:
        got = read_text_tail(Path(run) / "emulator.log", 2 * 1024 * 1024)
        gpu = gpu_from_log(got[0]) if got else ""
    cut = lambda s: s[:DESCRIPTION_MAX]
    meta = {"schema": 1, "kind": "bug", "launcher_version": facts["release"] or VERSION, "release": facts["release"],
            "emulator_rev": facts["emulator_rev"], "os": scrub_report(facts["os"]), "cpu": facts["cpu"], "gpu": scrub_report(gpu),
            "ram_gb": facts["ram_gb"], "activity": None, "occurred_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
            "install_id": install_id(), "description": cut(scrub_report(description.strip())),
            "contact": scrub_report(contact.strip()) if contact and contact.strip() else None, "relay_session": report_relay_session(run),
            "upload_uid": upload_uid}
    return json.dumps(meta, ensure_ascii=False, separators=(",", ":"))


def build_multipart(boundary, meta_json, zip_name, zip_bytes):
    head = lambda disp, ctype: (f"--{boundary}\r\nContent-Disposition: form-data; {disp}\r\nContent-Type: {ctype}\r\n\r\n").encode()
    return (head('name="meta"', "application/json") + meta_json.encode() + b"\r\n" +
            head(f'name="file"; filename="{zip_name}"', "application/zip") + zip_bytes + b"\r\n" + f"--{boundary}--\r\n".encode())


class _NoFollow(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def post_report(meta_json, zip_bytes):
    """-> (outcome, text): 'created' (text = the report id), 'bad', 'too_large', 'rate_limited', 'offline' or 'error'."""
    url = os.environ.get(REPORT_ENV) or REPORT_URL
    if not url_allowed(url):
        return "error", "the report address is not allowed (https only)"
    boundary = "d1report" + uuid.uuid4().hex
    body = build_multipart(boundary, meta_json, "report.zip", zip_bytes)
    if len(body) > REPORT_MAX:
        return "too_large", ""
    req = urllib.request.Request(url, data=body, method="POST", headers={
        "Content-Type": "multipart/form-data; boundary=" + boundary, "Accept": "application/json",
        "User-Agent": f"ProjectTigerLinuxLauncher/{VERSION}"})
    try:
        with urllib.request.build_opener(_NoFollow).open(req, timeout=60) as r:
            status, answer = r.status, r.read(100_000)
    except urllib.error.HTTPError as e:
        status, answer = e.code, b""
    except (OSError, ValueError):
        return "offline", ""
    if status == 201:
        try:
            rid = json.loads(answer.decode("utf-8", "replace")).get("id", "")
        except (ValueError, AttributeError):
            rid = ""
        return "created", str(rid)
    return {400: ("bad", ""), 413: ("too_large", ""), 429: ("rate_limited", "")}.get(status, ("error", f"the server answered {status}"))


def queue_pending(meta_json, zip_bytes, uid):
    """Keep a report that could not be sent; the next start tries again (PENDING_MAX_ATTEMPTS tries in all, the first send counts)."""
    PENDING_DIR.mkdir(parents=True, exist_ok=True)
    os.chmod(PENDING_DIR, 0o700)
    (PENDING_DIR / f"{uid}.zip").write_bytes(zip_bytes)
    (PENDING_DIR / f"{uid}.json").write_text(json.dumps({"meta": meta_json, "attempts": 1}))


def retry_pending():
    """Try each kept report once. -> (ids of the ones that were stored, number given up)."""
    sent, gave_up = [], 0
    if not PENDING_DIR.is_dir():
        return sent, gave_up
    for meta_file in sorted(PENDING_DIR.glob("*.json")):
        zip_file = meta_file.with_suffix(".zip")
        try:
            j = json.loads(meta_file.read_text())
            meta_json, attempts = j["meta"], int(j["attempts"])
            data = zip_file.read_bytes()
        except (OSError, ValueError, KeyError, TypeError):
            meta_file.unlink(missing_ok=True)
            zip_file.unlink(missing_ok=True)
            continue
        if attempts >= PENDING_MAX_ATTEMPTS:
            gave_up += 1
            meta_file.unlink(missing_ok=True)
            zip_file.unlink(missing_ok=True)
            continue
        outcome, text = post_report(meta_json, data)
        if outcome == "created":
            sent.append(text)
        elif outcome in ("bad", "too_large"):
            gave_up += 1
        elif outcome == "rate_limited":
            continue                                       # kept; the limit is the server's, not a failed try
        else:
            j["attempts"] = attempts + 1
            meta_file.write_text(json.dumps(j))
            if outcome == "offline":
                break
            continue
        meta_file.unlink(missing_ok=True)
        zip_file.unlink(missing_ok=True)
    return sent, gave_up


class ReportSendThread(QThread):
    done = pyqtSignal(str, str)

    def __init__(self, parent, meta_json, zip_bytes):
        super().__init__(parent)
        self.meta_json, self.zip_bytes = meta_json, zip_bytes

    def run(self):
        self.done.emit(*post_report(self.meta_json, self.zip_bytes))


class PendingThread(QThread):
    done = pyqtSignal(object, int)

    def run(self):
        try:
            self.done.emit(*retry_pending())
        except Exception:
            self.done.emit([], 0)


class SendReportDialog(QDialog):
    """What goes out is shown before anything does: the files and their sizes, the zip to open and look at, and a Send button."""

    def __init__(self, parent, runs, default_run, *, description="", launcher_log=""):
        super().__init__(parent)
        self.setWindowTitle("Send a report to the project")
        self.runs, self.files, self.zip_bytes, self.dropped, self.thread = runs, [], b"", [], None
        self.uid = str(uuid.uuid4())
        self.launcher_log = launcher_log
        self.preview = None
        v = QVBoxLayout(self)
        v.setSpacing(8)
        v.addWidget(QLabel("What happened? The project reads this together with the logs."))
        self.text = QPlainTextEdit()
        self.text.setPlaceholderText("What were you doing, what did you expect, what happened instead?")
        self.text.setMinimumHeight(110)
        v.addWidget(self.text)
        self.count = QLabel("")
        self.count.setObjectName("hint")
        v.addWidget(self.count)
        self.text.textChanged.connect(self.on_text)
        self.text.setPlainText(description)
        v.addWidget(QLabel("Contact (optional): a Discord name or email, only if you want an answer."))
        self.contact = QLineEdit()
        self.contact.setMaxLength(200)
        v.addWidget(self.contact)
        v.addWidget(QLabel("Run to include:"))
        self.run_box = QComboBox()
        self.run_box.addItem("(no run: only the report summary)", "")
        for r in runs:
            self.run_box.addItem(r.name + ("   (project's servers)" if r.name.endswith("-hosted") else "   (This PC)"), str(r))
        if default_run:
            i = self.run_box.findData(str(default_run))
            self.run_box.setCurrentIndex(i if i >= 0 else (1 if runs else 0))
        elif runs:
            self.run_box.setCurrentIndex(1)
        self.run_box.currentIndexChanged.connect(self.load_files)
        v.addWidget(self.run_box)
        v.addWidget(QLabel("Files that will be sent (one zip):"))
        self.file_list = QListWidget()
        self.file_list.setMaximumHeight(130)
        v.addWidget(self.file_list)
        self.size_label = QLabel("")
        self.size_label.setObjectName("hint")
        self.size_label.setWordWrap(True)
        v.addWidget(self.size_label)
        note = QLabel(REPORT_NOTICE + " An anonymous install id (a random number made once on this PC) goes along, so reports from one install can be matched.")
        note.setWordWrap(True)
        note.setObjectName("hint")
        v.addWidget(note)
        self.err = QLabel("")
        self.err.setWordWrap(True)
        self.err.setStyleSheet("color: #fca5a5;")
        v.addWidget(self.err)
        row = QHBoxLayout()
        self.open_btn = QPushButton("Open the zip")
        self.open_btn.setToolTip("Look at exactly what would be sent")
        self.open_btn.clicked.connect(self.open_zip)
        row.addWidget(self.open_btn)
        row.addStretch()
        self.cancel_btn = QPushButton("Cancel")
        self.cancel_btn.clicked.connect(self.reject)
        row.addWidget(self.cancel_btn)
        self.send_btn = QPushButton("Send")
        self.send_btn.setObjectName("primary")
        self.send_btn.setDefault(True)
        self.send_btn.clicked.connect(self.on_send)
        row.addWidget(self.send_btn)
        v.addLayout(row)
        self.setMinimumWidth(560)
        self.load_files()

    def on_text(self):
        t = self.text.toPlainText()
        if len(t) > DESCRIPTION_MAX:
            self.text.setPlainText(t[:DESCRIPTION_MAX])
            self.text.moveCursor(self.text.textCursor().MoveOperation.End)
        self.count.setText(f"{len(self.text.toPlainText())} of {DESCRIPTION_MAX} characters")

    def load_files(self):
        run = self.run_box.currentData() or None
        QGuiApplication.setOverrideCursor(Qt.CursorShape.WaitCursor)
        try:
            self.files = report_files(run, read_env(), launcher_log=self.launcher_log)
            self.zip_bytes, self.dropped = make_report_zip(self.files)
        finally:
            QGuiApplication.restoreOverrideCursor()
        self.file_list.clear()
        for name, text in self.files:
            self.file_list.addItem(f"{name}   ({len(text.encode()) // 1024 + 1} KB)" + ("   (left out: too large)" if name in self.dropped else ""))
        size = f"{len(self.zip_bytes) / 1e6:.1f} MB" if len(self.zip_bytes) >= 100_000 else f"{len(self.zip_bytes) / 1e3:.0f} KB"
        self.size_label.setText(f"The zip is {size} (at most {REPORT_MAX // 1024 // 1024} MB). Keys, server addresses and your Guardian name are not in it.")
        self.preview = None

    def open_zip(self):
        d = Path(tempfile.mkdtemp(prefix="d1-report-"))
        p = d / "report.zip"
        p.write_bytes(self.zip_bytes)
        os.chmod(d, 0o700)
        self.preview = d
        QDesktopServices.openUrl(QUrl.fromLocalFile(str(p)))

    def on_send(self):
        if not self.text.toPlainText().strip():
            self.err.setText("Please say what happened first.")
            return
        self.err.setText("")
        run = self.run_box.currentData() or None
        self.meta_json = build_meta(self.text.toPlainText(), self.contact.text(), run, self.uid)
        for w in (self.send_btn, self.cancel_btn, self.open_btn, self.text, self.contact, self.run_box):
            w.setEnabled(False)
        self.send_btn.setText("Sending...")
        self.thread = ReportSendThread(self, self.meta_json, self.zip_bytes)
        self.thread.done.connect(self.on_result)
        self.thread.start()

    def on_result(self, outcome, text):
        self.send_btn.setText("Send")
        for w in (self.send_btn, self.cancel_btn, self.open_btn, self.text, self.contact, self.run_box):
            w.setEnabled(True)
        if outcome == "created":
            box = QMessageBox(self)
            box.setWindowTitle("Report sent")
            box.setText(f"Thank you. The report was stored.\nReport id: {text or '(the server gave none)'}\n"
                        "Quote this id if you want the report deleted.")
            copy = box.addButton("Copy the id", QMessageBox.ButtonRole.ActionRole)
            box.addButton(QMessageBox.StandardButton.Close)
            box.exec()
            if box.clickedButton() is copy and text:
                QGuiApplication.clipboard().setText(text)
            self.accept()
        elif outcome in ("offline", "rate_limited", "error"):
            why = {"offline": "The project's server could not be reached.", "rate_limited": "The server says too many reports were sent just now.",
                   "error": "The server did not take the report" + (f" ({text})." if text else ".")}[outcome]
            if QMessageBox.question(self, "Report not sent", why + "\n\nKeep it and try again the next time the launcher starts "
                                    f"({PENDING_MAX_ATTEMPTS} tries in all)?") == QMessageBox.StandardButton.Yes:
                try:
                    queue_pending(self.meta_json, self.zip_bytes, self.uid)
                except OSError as e:
                    QMessageBox.warning(self, "Report not kept", f"It could not be saved: {e}")
                self.accept()
        else:
            self.err.setText("The server refused the report because it is too large." if outcome == "too_large"
                             else "The server refused the report (it was not in the form it expects).")

    def done(self, r):
        if self.thread is not None:
            self.thread.wait(5000)
        if self.preview:
            shutil.rmtree(self.preview, ignore_errors=True)
        super().done(r)


class UpdateDialog(QDialog):
    """Downloads, checks and installs a newer release; the tester sees each step and can cancel until the files are being swapped in."""

    def __init__(self, parent, info, root):
        super().__init__(parent)
        self.setWindowTitle("Updating Project Tiger")
        self.ok = False
        v = QVBoxLayout(self)
        self.label = QLabel("Starting...")
        self.label.setWordWrap(True)
        v.addWidget(self.label)
        self.bar = QProgressBar()
        self.bar.setRange(0, 0)
        v.addWidget(self.bar)
        row = QHBoxLayout()
        row.addStretch()
        self.cancel = QPushButton("Cancel")
        self.cancel.clicked.connect(self.on_cancel)
        row.addWidget(self.cancel)
        v.addLayout(row)
        self.setMinimumWidth(480)
        self.thread = UpdateThread(self, info, root)
        self.thread.progress.connect(self.on_progress)
        self.thread.done.connect(self.on_done)
        self.thread.start()

    def on_progress(self, text, pct):
        self.label.setText(text)
        if text.startswith("Installing"):
            self.cancel.setEnabled(False)           # the swap is quick and is not cut off
        if pct < 0:
            self.bar.setRange(0, 0)
        else:
            self.bar.setRange(0, 100)
            self.bar.setValue(pct)

    def on_cancel(self):
        self.thread.stop = True
        self.cancel.setEnabled(False)
        self.label.setText("Cancelling...")

    def on_done(self, error):
        self.error = error
        self.ok = not error
        self.accept()

    def reject(self):
        if self.thread.isRunning():
            self.on_cancel()
        else:
            super().reject()


class Switch(QCheckBox):
    """A toggle switch with a QCheckBox's interface: gold and dark when on, grey when off."""

    def __init__(self, text=""):
        super().__init__(text)
        self.setFixedSize(46, 26)
        self.setCursor(Qt.CursorShape.PointingHandCursor)

    def hitButton(self, pos):
        return self.rect().contains(pos)

    def paintEvent(self, _event):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        on, live = self.isChecked(), self.isEnabled()
        track = QColor(GOLD) if on else QColor(255, 255, 255, 46)
        knob = QColor(INK) if on else QColor(238, 241, 247)
        if not live:
            track.setAlpha(track.alpha() // 2)
            knob.setAlpha(120)
        p.setPen(Qt.PenStyle.NoPen)
        p.setBrush(track)
        p.drawRoundedRect(QRectF(0.5, 0.5, 45, 25), 12.5, 12.5)
        p.setBrush(knob)
        p.drawEllipse(QRectF(24 if on else 4, 4, 18, 18))


class FullHeight(QWidget):
    """A scroll area's page that never gets less height than its layout prefers: with word-wrapped labels the layout would squeeze the rows."""

    def hasHeightForWidth(self):
        return False                      # the scroll area then uses the minimum below, not a height computed for the width

    def minimumSizeHint(self):
        m = super().minimumSizeHint()
        if self.layout() is None:
            return m
        need = self.layout().contentsMargins().top() + self.layout().contentsMargins().bottom()
        for i in range(self.layout().count()):
            w = self.layout().itemAt(i).widget()
            if w is not None and w.layout() is not None:
                need += w.layout().sizeHint().height()      # the card's rows at their own preferred heights
        return QSize(m.width(), max(m.height(), need))


class FlatCard(QFrame):
    """A card whose height is its layout's preferred height, whatever the width (word-wrapped labels would let a scrolled page squeeze it)."""

    def hasHeightForWidth(self):
        return False

    def sizeHint(self):
        return self.layout().sizeHint() if self.layout() is not None else super().sizeHint()

    def minimumSizeHint(self):
        return self.sizeHint()


def free_local_port():
    """A free port on 127.0.0.1 (bound on port 0 and closed again; one more try). 0: none found."""
    for _ in range(2):
        try:
            with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sk:
                sk.bind(("127.0.0.1", 0))
                port = sk.getsockname()[1]
            if 1024 <= port <= 65535:
                return port
        except OSError:
            pass
    return 0


class PillChoice(QWidget):
    """A row of pills of which one is chosen: options are (label, value). A value that no pill has (an old setting) is kept as it is."""
    changed = pyqtSignal()

    def __init__(self, options):
        super().__init__()
        self._value = options[0][1]
        self.buttons = []
        lay = QHBoxLayout(self)
        lay.setContentsMargins(0, 0, 0, 0)
        lay.setSpacing(8)
        for label, value in options:
            b = QPushButton(label)
            b.setCheckable(True)
            b.setProperty("pill", True)
            b.setCursor(Qt.CursorShape.PointingHandCursor)
            b.clicked.connect(lambda _=False, v=value: self.choose(v))
            lay.addWidget(b)
            self.buttons.append((b, value))
        lay.addStretch()
        self.set_value(self._value)

    def value(self):
        return self._value

    def set_value(self, value):
        self._value = value
        for b, v in self.buttons:
            b.setChecked(v == value)

    def choose(self, value):
        self.set_value(value)
        self.changed.emit()


def kicker(text):
    lab = QLabel(text.upper())
    lab.setObjectName("kicker")
    f = lab.font()
    f.setLetterSpacing(QFont.SpacingType.AbsoluteSpacing, 2.4)
    lab.setFont(f)
    return lab


def title_label(text, hero=False):
    lab = QLabel(text)
    lab.setObjectName("hero" if hero else "title")
    return lab


def hint_label(text):
    lab = QLabel(text)
    lab.setObjectName("hint")
    lab.setWordWrap(True)
    return lab


def teleport_key_label():
    key = bridge.read_keys(KEYS_DIR)["teleport"]
    return bridge.KEY_LABELS.get(key, "Not set")


def teleport_title():
    return f"Test teleport ({teleport_key_label()}, Test server only)"


def toggle_row(title, hint, switch):
    """A switch with its title and a line under it, as the Windows launcher lays them out."""
    w = QWidget()
    w.setMaximumWidth(600)
    h = QHBoxLayout(w)
    h.setContentsMargins(0, 6, 0, 6)
    col = QVBoxLayout()
    col.setSpacing(2)
    t = QLabel(title)
    t.setObjectName("rowtitle")
    col.addWidget(t)
    if hint:
        col.addWidget(hint_label(hint))
    h.addLayout(col, 1)
    h.addSpacing(24)
    h.addWidget(switch, 0, Qt.AlignmentFlag.AlignVCenter)
    return w


def label_row(form, title, widget, hint=None):
    """One settings row: the title in a column on the left, the control (and a hint under it) on the right."""
    t = QLabel(title)
    t.setObjectName("rowtitle")
    t.setMinimumWidth(170)
    box = QVBoxLayout()
    box.setSpacing(4)
    if isinstance(widget, QLineEdit):
        widget.setFixedHeight(38)         # the layout of a scrolled page can squeeze a text box below its padding: a fixed height cannot be
    if widget.maximumWidth() < 1000:      # a narrow control stays at the left: in a row of its own (an aligned item in a column is squeezed)
        holder = QWidget()
        hl = QHBoxLayout(holder)
        hl.setContentsMargins(0, 0, 0, 0)
        hl.addWidget(widget)
        hl.addStretch()
        box.addWidget(holder)
    else:
        box.addWidget(widget)
    if hint:
        h = hint_label(hint)
        h.setWordWrap(False)          # a wrapped label in a form row gets the row's height wrong: keep these hints to one line
        box.addWidget(h)
    form.addRow(t, box)


# ---------------------------------------------------------------- Missions & strikes (tools/launcher/activities.tsv)
# The story missions, strikes and raids the Windows launcher's "Missions & strikes" offers on the project's servers. A row is
# index, kind, name, identifier, unlock, lab (tab separated); the launcher needs the first four. d1-linux.sh hosted mission1 INDEX starts one.
ACTIVITY_KINDS = (("story", "Story"), ("strike", "Strikes"), ("raid", "Raids"))
ACTIVITY_NOTE = ("Experimental. In our lab these were played to the end with a helper that does the fights for it; nobody has played them "
                 "through by hand yet. Rows marked untested have not been played to the end in the lab at all. Tell us how far you get.")
LAB_VALUES = ("whole-assisted", "untested", "untested-stand-in-start")
LAB_MARKERS = {"untested": "(untested)", "untested-stand-in-start": "(untested, placeholder start)"}   # whole-assisted shows nothing


# The live status of each mission, from the project's server (the Windows launcher's d1l/mission_status.h): fetched once at startup on a
# thread of its own (3 s at most), shown after the mission's name in place of the baked lab label. Any failure keeps the baked label; nothing
# is cached.
#   {"version": 1, "missions": {"168": {"status": "works|issues|broken|crash|untested", "note": "at most 100 chars", "updated": "..."}}}
MISSION_STATUS_PATH = "/api/mission-status"
MISSION_STATUS_URL_ENV = "D1_MISSION_STATUS_URL"  # the whole address (a test server)
MISSION_STATUS_TIMEOUT = 3
MISSION_STATUS_MAX_BYTES = 256 * 1024
MISSION_STATUS_NOTE_MAX = 100
MISSION_STATUS_WORDS = {"works": "works", "issues": "issues", "broken": "broken", "crash": "crashes", "untested": "untested"}


def mission_status_url():
    """D1_MISSION_STATUS_URL, else <origin of the releases address>/api/mission-status; "" when not allowed."""
    over = os.environ.get(MISSION_STATUS_URL_ENV)
    if over:
        return over if url_allowed(over) else ""
    try:
        u = urllib.parse.urlsplit(os.environ.get(UPDATE_ENV) or UPDATE_URL)
    except ValueError:
        return ""
    url = f"{u.scheme}://{u.netloc}{MISSION_STATUS_PATH}" if u.scheme and u.netloc else ""
    return url if url_allowed(url) else ""


def mission_char_dropped(c):
    """Control characters (C0, DEL, C1) and the bidi and format controls that can reorder or hide text."""
    o = ord(c)
    return o < 0x20 or o == 0x7F or 0x80 <= o <= 0x9F or o in (0x200E, 0x200F) or 0x202A <= o <= 0x202E or 0x2066 <= o <= 0x2069


def parse_mission_status(text):
    """-> {index: (status, note)} for the valid entries; {} when the text is too large, not JSON, or its version is not 1. An entry with an
    unknown status or an index that is not a decimal 1-65535 is left out. The note is plain text: control characters dropped, cut to 100."""
    if not isinstance(text, str) or not text or len(text.encode("utf-8", "replace")) > MISSION_STATUS_MAX_BYTES:
        return {}
    try:
        doc = json.loads(text)
    except ValueError:
        return {}
    if not isinstance(doc, dict) or type(doc.get("version")) is not int or doc["version"] != 1 or not isinstance(doc.get("missions"), dict):
        return {}
    out = {}
    for key, entry in doc["missions"].items():
        if not re.fullmatch(r"[0-9]{1,5}", key) or not 1 <= int(key) <= 65535 or not isinstance(entry, dict):
            continue
        status = entry.get("status")
        if status not in MISSION_STATUS_WORDS:
            continue
        note = entry.get("note")
        note = "".join(c for c in note if not mission_char_dropped(c))[:MISSION_STATUS_NOTE_MAX] if isinstance(note, str) else ""
        out[int(key)] = (status, note)
    return out


def mission_marker(lab, live):
    """What follows a mission's name: the live label (live = (status, note) or None), else the baked one."""
    if live:
        status, note = live
        word = MISSION_STATUS_WORDS.get(status)
        if word:
            return f"({word}: {note})" if note and status in ("issues", "broken", "crash") else f"({word})"
    return LAB_MARKERS.get(lab, "")


def fetch_mission_status_text(url):
    """The document's text, or "" on any failure or when there is no answer within MISSION_STATUS_TIMEOUT seconds in all."""
    if not url:
        return ""
    box = {}

    def work():
        deadline = time.monotonic() + MISSION_STATUS_TIMEOUT
        try:
            with http_open(url, "application/json", MISSION_STATUS_TIMEOUT, same_host=True) as r:
                data = b""
                while len(data) <= MISSION_STATUS_MAX_BYTES:
                    if time.monotonic() > deadline:
                        return
                    chunk = r.read(8192)
                    if not chunk:
                        break
                    data += chunk
                if len(data) <= MISSION_STATUS_MAX_BYTES:
                    box["text"] = data.decode("utf-8")
        except Exception:
            pass

    t = threading.Thread(target=work, daemon=True)
    t.start()
    t.join(MISSION_STATUS_TIMEOUT)
    return box.get("text", "") if not t.is_alive() else ""


def read_activities(src):
    """The release's activities.tsv as [(index, kind, name, identifier, lab), ...]; a bad (incl. unknown lab) or repeated row is skipped, a missing file gives []."""
    try:
        text = (Path(src) / "tools" / "launcher" / "activities.tsv").read_text(encoding="utf-8-sig", errors="replace")
    except (OSError, TypeError):
        return []
    out, seen = [], set()
    for line in text.splitlines():
        if not line.strip() or line.strip().startswith("#"):
            continue
        col = [c.strip(" \r") for c in line.split("\t")]
        if col[0] == "index" or len(col) < 6 or not re.fullmatch(r"[0-9]{1,5}", col[0]):
            continue
        n = int(col[0])
        if not 1 <= n <= 65535 or col[1] not in ("story", "strike", "raid") or not col[2] or col[5] not in LAB_VALUES or n in seen:
            continue
        seen.add(n)
        out.append((n, col[1], col[2], col[3], col[5]))
    return out


def play_session(session, hosted, test=False):
    """The session d1-linux.sh hosted starts. Our servers are multiplayer only, as in the Windows launcher: every start there is the shared
    set's `together` session, whatever was asked for. The Test server (`test`) and This PC keep the session."""
    return "together" if hosted and not test else session


def activity_problem(activities, hosted, index):
    """The Windows launcher's rule (activityProblem): '' when the activity can be started."""
    if not hosted:
        return "activities are only available on our servers (This PC cannot start them)"
    if not any(a[0] == index for a in activities):
        return f"activity {index} is not in activities.tsv"
    return ""


TEST_ONLY_MENU = ("Missions && strikes", "Mission sandbox")     # Launcher menu entries that belong to the Test server only

# ---------------------------------------------------------------- the window
class Launcher(QMainWindow):
    def __init__(self):
        super().__init__()
        ver = ""
        if REL:
            try:
                ver = " " + (REL / "RELEASE.txt").read_text().splitlines()[0].replace("Project Tiger tester release", "").strip()
            except (OSError, IndexError):
                pass
        self.setWindowTitle(f"Project Tiger{ver} - {'macOS' if MAC else 'Linux'}")
        self.resize(1200, 780)
        # Linux: the .conf file is in the config folder, so it goes by that folder's name. macOS keeps its own store: copied over once.
        org = "ProjectTiger" if sys.platform == "darwin" else d1paths.user_folder(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config").name
        self.qs = QSettings(org, "linux-launcher")
        if sys.platform == "darwin":
            old = QSettings("d1reimagined", "linux-launcher")
            for store in (self.qs, old):
                store.setFallbacksEnabled(False)
            if not self.qs.allKeys():
                for key in old.allKeys():
                    self.qs.setValue(key, old.value(key))
        self.script = self.find_script()
        self.proc = None
        self.queue = []
        self.on_done = None
        self.last_run_folder = None
        self.play_run_folder = None
        self.play_output = ""
        self.output_line = ""
        self.player_name = ""      # this Play's Guardian name on the project's servers ("" = D1Guardian)
        self.items_proc = None     # the item manager (tools/item_manager), started by the Items button
        self.items_url = ""
        self.sandbox_procs = []    # the mission sandbox (tools/open-sandbox)
        self.hosted_items_port = 0     # Our servers: the local port chosen for this session's item manager (the relay client's --items-port)
        self.hosted_run = ""           # and the run folder whose relay-items.txt answers it
        self.items_ticks = 0
        self.acct_thread = None
        self.current_label = ""
        self.problem = None
        self.stopping = False
        self.full_retries = 0
        self.drive_anyway = ""     # D1_DRIVE_ANYWAY: the full drives a Play was refused for; the next one starts anyway for them
        self.last_play = None
        self.scripts_off = ""      # why this start has no mission scripts (tools/ps4_setup/d1-this-pc-scripts.py)
        self.play_relay = ""      # the Test server address of the last Play ("" = not a Test server one)
        self.ask_cache = None
        self.ask_pid = None
        self.mgr = pkg_manager()

        # password helper: a private socket and a tiny wrapper that sudo -A calls
        self.tmp = Path(tempfile.mkdtemp(prefix="d1gui-"))
        os.chmod(self.tmp, 0o700)
        self.sock_path = str(self.tmp / "ask.sock")
        self.server = QLocalServer(self)
        self.server.listen(self.sock_path)
        self.server.newConnection.connect(self.on_ask)
        helper = self.tmp / "askpass.sh"
        helper.write_text(f'#!/bin/sh\nexec {shlex.quote(sys.executable)} {shlex.quote(str(Path(__file__).resolve()))} --askpass "$@"\n')
        os.chmod(helper, 0o700)
        self.helper = str(helper)

        central = QWidget()
        central.setObjectName("root")
        self.setCentralWidget(central)
        root = QVBoxLayout(central)
        root.setContentsMargins(0, 0, 0, 0)
        root.setSpacing(0)
        self.banner = QLabel("")
        self.banner.setObjectName("banner")
        self.banner.setWordWrap(True)
        root.addWidget(self.banner)
        self.bar = QProgressBar()
        self.bar.setRange(0, 1)
        self.bar.setTextVisible(False)
        self.bar.setMaximumHeight(4)
        root.addWidget(self.bar)
        split = QSplitter(Qt.Orientation.Vertical)
        root.addWidget(split, 1)

        # the pages, one at a time (the Windows launcher's screens): 0 home, 1 setup, 2 settings, 3 diagnostics, 4 missions & strikes
        self.tabs = QTabWidget()
        self.tabs.tabBar().hide()
        self.play_page = self.build_play_tab()           # the widget Home; its controls also hold the Play state the web home drives
        self.build_web_home()
        self.tabs.addTab(self.web or self.play_page, "Play")
        self.tabs.addTab(self.build_setup_tab(), "Setup")
        self.tabs.addTab(self.build_settings_tab(), "Settings")
        self.tabs.addTab(self.build_diag_tab(), "Help / Diagnostics")
        self.tabs.addTab(self.build_activity_tab(), "Missions & strikes")
        split.addWidget(self.tabs)

        self.logbox = QWidget()
        lv = QVBoxLayout(self.logbox)
        lv.setContentsMargins(40, 0, 40, 0)
        self.log = QPlainTextEdit()
        self.log.setReadOnly(True)
        self.log.setMaximumBlockCount(20000)
        f = QFont("monospace")
        f.setStyleHint(QFont.StyleHint.Monospace)
        self.log.setFont(f)
        lv.addWidget(self.log)
        split.addWidget(self.logbox)
        split.setSizes([560, 160])
        row = QHBoxLayout()
        row.setContentsMargins(40, 0, 40, 8)
        self.show_log = QCheckBox("Show details")
        self.show_log.setChecked(self.qs.value("show_log", "false") == "true")
        self.show_log.toggled.connect(self.on_show_log)
        row.addWidget(self.show_log)
        row.addStretch()
        root.addLayout(row)
        self.on_show_log(self.show_log.isChecked())
        self.setStyleSheet(STYLE)
        self.window_keys = [QShortcut(QKeySequence(k), self, fn) for k, fn in (
            (Qt.Key.Key_Return, self.on_enter), (Qt.Key.Key_Enter, self.on_enter), (Qt.Key.Key_Escape, self.on_escape))]
        self.tabs.currentChanged.connect(self.share_keys)
        self.share_keys()

        self.load_settings()
        self.restore_choices()
        self.refresh_all()
        self.build_menu()
        if not self.script:
            self.set_banner(f"{SCRIPT_NAME} was not found next to this program. Put d1-launcher.py in the same folder as {SCRIPT_NAME}.", "bad")
        elif self.first_run():
            self.tabs.setCurrentIndex(1)
            self.set_banner("Welcome. Open Setup to choose your game folder and paste your tester key, then press Play. "
                            "Play does the one-time setup for you.", "info")
        else:
            self.set_banner("Ready.", "ok")
        if self.web_note:
            self.say(self.web_note)
            self.set_banner(self.web_note, "warn")
        self.timer = QTimer(self)
        self.timer.timeout.connect(self.refresh_all)
        self.timer.start(5000)
        self.hosted_items_timer = QTimer(self)
        self.hosted_items_timer.timeout.connect(self.refresh_items_button)
        self.hosted_items_timer.start(1500)
        self.items_timer = QTimer(self)
        self.items_timer.timeout.connect(self.items_tick)
        self.load_what_works()
        self.update_guardian_label()
        geo = self.qs.value("geometry")
        if geo:
            self.restoreGeometry(geo)
        self.update_info = None
        self.update_check_thread = None
        self.update_manual = False
        self.mission_status = {}
        self.mission_status_thread = None
        if os.environ.get(KNOBS_OFF_ENV) != "1":
            self.mission_status_thread = MissionStatusThread(self)
            self.mission_status_thread.done.connect(self.on_mission_status)
            self.mission_status_thread.start()
        self.pending_thread = None
        self.stage_thread = None
        self.stage_timer = QTimer(self)
        self.stage_timer.setSingleShot(True)
        self.stage_timer.timeout.connect(self.stage_in_background)
        self.start_background_work()
        if self.web is None and read_env().get("D1_LAUNCHER_START_ITEMS") == "1" and self.rb_local.isChecked():     # (with the web UI: ui_home_play)
            QTimer.singleShot(1500, lambda: self.start_items(quiet=True) if not self.items_running() else None)

    # ---------------------------------------------------------------- basics
    @staticmethod
    def find_script():
        forced = os.environ.get("D1_GUI_SCRIPT")
        if forced and Path(forced).is_file():
            return Path(forced)
        for c in (HERE / SCRIPT_NAME, HERE / "macos" / SCRIPT_NAME):
            if c.is_file():
                return c
        return None

    def say(self, text):
        self.log.appendPlainText(text)

    def set_banner(self, text, kind="info"):
        tint = {"ok": ("52,211,153", "#a7f3d0"), "info": ("96,140,255", "#bcd2ff"), "warn": ("253,186,116", "#fdba74"), "bad": ("248,113,113", "#fca5a5")}
        rgb, fg = tint.get(kind, tint["info"])
        self.banner.setText(text)
        self.banner.setVisible(bool(text))
        self.banner.setStyleSheet(f"color: {fg}; background: rgba({rgb},34); border: 1px solid rgba({rgb},110); border-radius: 12px; "
                                  "padding: 7px 16px; margin: 8px 40px 0 40px;")

    def on_show_log(self, on):
        self.logbox.setVisible(on)
        self.qs.setValue("show_log", "true" if on else "false")

    def first_run(self):
        env = read_env()
        return not (env.get("D1_GAME") and prepared(env, True))

    def script_cmd(self, *args):
        return ["bash", str(self.script), *args]

    # ---------------------------------------------------------------- tabs
    def go(self, page):
        self.tabs.setCurrentIndex(page)

    def share_keys(self, _page=0):
        """Enter and Esc are the web home's own while it is shown: a shortcut of this window would take them before the page sees them."""
        for shortcut in self.window_keys:
            shortcut.setEnabled(self.web is None or self.tabs.currentIndex() != 0)

    def on_enter(self):
        """Enter plays from the home screen, as in the Windows launcher."""
        if self.web is None and self.tabs.currentIndex() == 0 and self.play_btn.isEnabled() and not isinstance(QApplication.focusWidget(), QLineEdit):
            self.on_play()

    def on_escape(self):
        """Esc goes back to the home screen (Settings: as Cancel)."""
        page = self.tabs.currentIndex()
        if page == 2:
            self.cancel_settings()
        elif page != 0:
            self.go(0)

    def card(self, name="card"):
        f = QFrame()
        f.setObjectName(name)
        return f

    def build_play_tab(self):
        w = QWidget()
        v = QVBoxLayout(w)
        v.setContentsMargins(40, 22, 40, 14)
        v.setSpacing(14)
        # the top bar: the mark, the name and release, the state pill, the gear and the time
        top = QHBoxLayout()
        top.setSpacing(12)
        logo = QLabel("D1")
        logo.setObjectName("logo")
        logo.setAlignment(Qt.AlignmentFlag.AlignCenter)
        logo.setFixedSize(38, 38)
        mark = mark_file()
        if mark:
            logo.setStyleSheet("border: none;")
            logo.setPixmap(QIcon(str(mark)).pixmap(38, 38))
        top.addWidget(logo)
        brand = QLabel(BRAND)
        brand.setObjectName("brand")
        top.addWidget(brand)
        self.release_pill = QLabel(self.release_text())
        self.release_pill.setObjectName("pill")
        top.addWidget(self.release_pill)
        top.addStretch()
        self.update_btn = QPushButton("")
        self.update_btn.setObjectName("primary")
        self.update_btn.setToolTip("A newer release of Project Tiger is out. Click to download and install it.")
        self.update_btn.clicked.connect(self.on_update)
        self.update_btn.hide()
        top.addWidget(self.update_btn)
        self.status_pill = QLabel("")
        self.status_pill.setObjectName("statuspill")
        top.addWidget(self.status_pill)
        gear = QPushButton("⚙")
        gear.setObjectName("gear")
        gear.setToolTip("Settings")
        gear.clicked.connect(lambda: self.go(2))
        top.addWidget(gear)
        self.clock = QLabel(time.strftime("%H:%M"))
        self.clock.setObjectName("clock")
        top.addWidget(self.clock)
        v.addLayout(top)

        mid = QHBoxLayout()
        mid.setSpacing(24)
        pc = self.card("playcard")
        pl = QVBoxLayout(pc)
        pl.setContentsMargins(34, 28, 34, 30)
        pl.addWidget(kicker("Start here"))
        pl.addWidget(title_label("Play", hero=True))
        self.card_label = QLabel("")
        self.card_label.setObjectName("cardtext")
        self.card_label.setWordWrap(True)
        pl.addWidget(self.card_label)
        pl.addStretch()
        row = QHBoxLayout()
        self.play_btn = QPushButton("▶  Play")
        self.play_btn.setObjectName("primary")
        self.play_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.play_btn.clicked.connect(self.on_play)
        self.stop_btn = QPushButton("Stop")
        self.stop_btn.setEnabled(False)
        self.stop_btn.clicked.connect(self.on_stop)
        row.addWidget(self.play_btn)
        row.addWidget(self.stop_btn)
        row.addStretch()
        pl.addLayout(row)
        mid.addWidget(pc, 1)
        self.works_box = self.card()
        wl = QVBoxLayout(self.works_box)
        wl.setContentsMargins(30, 24, 22, 22)
        wl.addWidget(kicker("What works now"))
        self.works_view = QTextBrowser()
        self.works_view.setObjectName("works")
        self.works_view.setOpenExternalLinks(False)
        wl.addWidget(self.works_view, 1)
        mid.addWidget(self.works_box, 1)
        v.addLayout(mid, 1)

        row = QHBoxLayout()
        row.setSpacing(10)
        b = QPushButton("Options")
        b.clicked.connect(lambda: self.go(2))
        row.addWidget(b)
        self.setup_btn = QPushButton("Setup")
        self.setup_btn.clicked.connect(lambda: self.go(1))
        row.addWidget(self.setup_btn)
        b = QPushButton("Copy report")
        b.setToolTip("Copies a report (keys and server addresses removed) to paste into a message")
        b.clicked.connect(self.copy_report)
        row.addWidget(b)
        b = QPushButton("Send report...")
        b.setToolTip("Send a report to the project. You see what goes out and press Send; nothing is sent before that.")
        b.clicked.connect(self.on_send_report)
        row.addWidget(b)
        self.items_btn = QPushButton("Items")
        self.items_btn.clicked.connect(self.on_items)
        row.addWidget(self.items_btn)
        b = QPushButton("Known issues")
        b.setObjectName("ghost")
        b.setToolTip("The project's list of known problems, in your browser")
        b.clicked.connect(lambda: QDesktopServices.openUrl(QUrl(KNOWN_ISSUES_URL)))
        row.addWidget(b)
        b = QPushButton("Diagnostics")
        b.setObjectName("ghost")
        b.setToolTip("Pick a run and copy its bug report, open its folder, clean up old runs")
        b.clicked.connect(lambda: self.go(3))
        row.addWidget(b)
        row.addStretch()
        v.addLayout(row)
        self.todo_label = QLabel("")
        self.todo_label.setObjectName("todo")
        self.todo_label.setWordWrap(True)
        v.addWidget(self.todo_label)

        line = QFrame()
        line.setObjectName("line")
        v.addWidget(line)
        foot = QHBoxLayout()
        for text in ("Build 56578 · US CUSA00219 · update 01.33",):
            lab = QLabel(text)
            lab.setObjectName("foot")
            foot.addWidget(lab)
        foot.addSpacing(18)
        self.foot_servers = QLabel("")
        self.foot_servers.setObjectName("foot")
        foot.addWidget(self.foot_servers)
        foot.addStretch()
        lab = QLabel("Enter  Play")
        lab.setObjectName("foot")
        foot.addWidget(lab)
        v.addLayout(foot)
        return w

    def release_text(self):
        try:
            m = re.search(r"tester release\s+(\S+)", (REL / "RELEASE.txt").read_text().splitlines()[0], re.I) if REL else None
        except (OSError, IndexError):
            m = None
        return f"Tester release {m[1]}" if m else ("macOS" if MAC else "Linux")

    # ---------------------------------------------------------------- the Windows launcher's home (tools/launcher/ui), same bridge messages
    def build_web_home(self):
        """self.web: the built React UI in a QWebEngineView with window.chrome.webview over QWebChannel; None (and web_note says why) when
        PyQt6-WebEngine or the built UI is missing, and the widget home is used."""
        self.web, self.web_note, self.ui_up, self.ui_update, self.calls, self.test_relay = None, "", False, None, [], ""
        self.languages_scanning = False
        self.ui_mode, self.test_actions = None, []        # the last Play's mode; the Launcher menu's test-only entries
        self.ui_info = {"players": "", "rotation": "", "status": "", "notice": None}
        if QWebEngineView is None:
            self.web_note = WEB_MISSING
            return
        dist = bridge.find_dist(HERE)
        if dist is None:
            self.web_note = "The built launcher screen (the ui folder next to this program) was not found, so this older window is used."
            return
        self.web_server, port = bridge.serve_dist(dist)
        js = QFile(":/qtwebchannel/qwebchannel.js")
        js.open(QIODevice.OpenModeFlag.ReadOnly)
        script = QWebEngineScript()
        script.setName("d1-bridge")
        script.setSourceCode(bytes(js.readAll()).decode("utf-8") + bridge.SHIM.replace("__ORIGIN__", f"http://127.0.0.1:{port}"))
        script.setInjectionPoint(QWebEngineScript.InjectionPoint.DocumentCreation)
        script.setWorldId(QWebEngineScript.ScriptWorldId.MainWorld)
        self.web = QWebEngineView(self)
        page = UiPage(self.web)
        page.port = port
        page.scripts().insert(script)
        self.ui_channel = UiChannel(self)
        channel = QWebChannel(page)
        channel.registerObject("host", self.ui_channel)
        page.setWebChannel(channel)
        page.setBackgroundColor(QColor(10, 10, 14))
        self.web.setPage(page)
        self.web.setContextMenuPolicy(Qt.ContextMenuPolicy.NoContextMenu)
        self.web.load(QUrl(f"http://127.0.0.1:{port}/"))
        self.info_timer = QTimer(self)
        self.info_timer.timeout.connect(self.ui_poll_info)
        self.info_timer.start(60000)
        QTimer.singleShot(1000, self.ui_poll_info)

    def build_menu(self):
        """The Windows home has no buttons for the other screens (they open by themselves when Play needs them); here a menu reaches them."""
        if self.web is None:
            return
        menu = self.menuBar().addMenu("&Launcher")
        for text, fn in (("Home", lambda: self.go(0)), ("Setup", lambda: self.go(1)), ("Settings", lambda: self.go(2)),
                         ("Diagnostics", lambda: self.go(3)), ("Missions && strikes", self.open_activities), ("Send report...", self.on_send_report),
                         ("Copy report", self.copy_report), ("Check for updates", self.on_check_update), ("Mission sandbox", self.open_sandbox),
                         ("Known issues", lambda: QDesktopServices.openUrl(QUrl(KNOWN_ISSUES_URL)))):
            act = menu.addAction(text)
            act.triggered.connect(lambda _checked=False, f=fn, t=text: f() if t not in TEST_ONLY_MENU or self.test_allowed() else None)
            if text in TEST_ONLY_MENU:
                self.test_actions.append(act)

    def test_allowed(self):
        """Test-only features (session picker, activities, teleport, item manager, lab toggles): not while a Play mode is the chosen one."""
        if bridge.test_refused(self.ui_mode):
            self.say("web UI refused a test-only action: it is for the Test server")
            return False
        return True

    def set_ui_mode(self, mode):
        self.ui_mode = mode
        os.environ["D1_NOTICE_FILE"] = str(NOTICE_FILE)
        os.environ["D1_LAUNCHER_INPUT_DIR"] = str(KEYS_DIR)
        self.write_notice()
        self.ui_push()      # Missions & strikes is on or off with the mode
        os.environ["D1_LAUNCHER_SERVERS"] = mode        # d1-linux.sh / d1-mac.sh keep D1_TELEPORT only for test and test-this-pc
        for a in self.test_actions:
            a.setVisible(not bridge.test_refused(mode))
        if mode == "test-this-pc":          # its own Guardian: the This PC store folder with a suffix (d1-linux.sh reads it)
            os.environ["D1_STORE_SUFFIX"] = "-test"
        else:
            os.environ.pop("D1_STORE_SUFFIX", None)

    def ui_receive(self, text):
        act, why = bridge.parse_action(text)
        if act is None:
            self.say("web UI ignored an action: " + why)
            return
        handler = bridge.HANDLERS.get(act["type"])
        if handler is None:
            self.say("web UI ignored an action: no handler for " + str(act["type"])[:40])
            return
        getattr(self, handler)(act)

    def ui_send(self, text):
        if self.web is not None and self.ui_up:
            self.ui_channel.message.emit(text)

    def ui_call(self, fn, args, then):
        th = CallThread(self, fn, *args)
        self.calls.append(th)

        def finish(result):
            self.calls.remove(th)
            then(result)
        th.done.connect(finish)
        th.start()

    def ui_info_message(self):
        i = self.ui_info
        env = read_env()
        lang = env.get("D1_LAUNCHER_LANGUAGE", "")
        why = "Missions & strikes belong to the Test server. Press Play on the Test server first." if bridge.test_refused(self.ui_mode) else ""
        notice = self.current_notice()
        at = time.localtime(notice[0]) if notice else None
        when = time.strftime("%H:%M" if at[:3] == time.localtime()[:3] else "%Y-%m-%d %H:%M", at) if at else ""
        return bridge.info_message(i["rotation"], i["players"], i["status"], bridge.notice_banner(notice, time.time(), when),
                                   env.get("D1_TELEPORT") == "1", int(lang) if lang.isdigit() else 1,
                                   setup="Setup", activities_why=why, languages=self.ui_languages(env), teleport_key=teleport_key_label())

    def ui_languages(self, env):
        """The game languages this copy has, from the cache; None (all offered) while the scan runs. The first scan of a folder reads
        every package header, so it runs on a worker thread and the list is pushed to the page when it is ready."""
        dirs, key = game_package_dirs(env)
        if dirs is None:
            return None
        if _languages_cache[0] == key:
            return _languages_cache[1]
        if not self.languages_scanning:
            self.languages_scanning = True

            def ready(_result):
                self.languages_scanning = False
                if _languages_cache[0] != key:
                    _languages_cache[:] = [key, None]       # the scan failed: "no list" for these folders, so it is not tried again
                self.ui_push()          # the page gets the list; a folder that changed meanwhile starts the next scan
            self.ui_call(scan_game_languages, (dirs, key), ready)
        return None

    def ui_update_message(self):
        return bridge.update_message(**self.ui_update["args"])

    def ui_push(self):
        self.ui_send(self.ui_update_message() if self.ui_update else self.ui_info_message())

    def ui_poll_info(self):
        if update_check_disabled():
            return
        self.ui_call(fetch_info, (), lambda r: (self.ui_info.update(r) if r else None, self.write_notice(), self.ui_push()))

    def current_notice(self):
        """The server's maintenance notice; a session on this PC is not held up by it."""
        return None if self.ui_mode in ("this-pc", "test-this-pc") else self.ui_info["notice"]

    def write_notice(self):
        """The file the emulator shows the notice from (D1_NOTICE_FILE), kept current while the game runs."""
        text = bridge.notice_file_text(self.current_notice(), time.time())
        try:
            if text:
                NOTICE_FILE.parent.mkdir(parents=True, exist_ok=True)
                tmp = NOTICE_FILE.with_suffix(".tmp")
                tmp.write_text(text, encoding="utf-8", newline="\n")
                tmp.replace(NOTICE_FILE)
            else:
                NOTICE_FILE.unlink(missing_ok=True)
        except OSError as e:
            self.say(f"the maintenance notice could not be handed to the game ({e.__class__.__name__})")

    # the ClientActions (bridge.HANDLERS): ui/ready
    def ui_ready(self, act):
        v = installed_version()
        self.ui_up = True
        if os.environ.get("D1_LAUNCHER_SELFTEST") == "1":      # the setup check: the page is up and talking to us
            print("launcher selftest: ui/ready received", flush=True)
            os._exit(0)                                        # no Qt teardown: a web page still loading can abort it
        self.ui_send(bridge.init_message(version_text(v) if v else "", self.release_text(), REL is not None, "local" if self.rb_local.isChecked() else "hosted"))
        self.ui_push()

    # update/retry
    def ui_update_retry(self, act):
        if self.ui_update and self.ui_update["args"]["phase"] == "failed":
            self.ui_update_start(self.ui_update["info"])

    # home/play: ours and this-pc are one Play of Orbit on the two servers; test is the test server with its session
    def ui_home_play(self, act):
        if self.proc is not None or self.ui_update:
            return
        mode = act["mode"]
        test = mode in bridge.TEST_MODES
        local = mode in bridge.LOCAL_MODES
        session, activity = (act.get("session", "orbit"), act.get("activity", 0)) if test else ("orbit", 0)
        if activity and local:      # Windows' answer too: This PC cannot start an activity (they come with the local Our servers stack)
            problem = activity_problem(self.activities, False, activity)
            QMessageBox.information(self, "This activity cannot start", problem[0].upper() + problem[1:] + ".")
            return
        self.set_ui_mode(mode)
        if local:
            self.rb_local.setChecked(True)
        else:
            self.rb_hosted.setChecked(True)
        self.qs.setValue("servers", "local" if local else "hosted")
        self.test_relay = read_test_relay() if mode == "test" else ""
        self.on_mode()
        if activity and mode == "test" and session == "mission1":      # activities start on a hosted server only
            self.play_activity(activity)
            return
        for i in range(self.session.count()):
            if self.session.itemData(i) == session:
                self.session.setCurrentIndex(i)
        # "Start the item manager by itself", as on Windows: with a Test server Play on This PC, so it opens that server's own Guardian (D1_STORE_SUFFIX)
        if mode == "test-this-pc" and read_env().get("D1_LAUNCHER_START_ITEMS") == "1" and not self.items_running():
            self.start_items(quiet=True)
        if session == "test-together":                # a button of the Test server's card, never an entry of the session list
            self.on_play(shared=session)
        else:
            self.on_play()

    # settings/set-language: D1_LAUNCHER_LANGUAGE, which d1-linux.sh / d1-mac.sh write to the emulator's config.json before each start
    def ui_set_language(self, act):
        write_env({"D1_LAUNCHER_LANGUAGE": str(act["id"])})
        self.ui_push()

    # settings/get-display and settings/save-display: the Display page. Its own keys only; every other line of the settings file stays
    def ui_get_display(self, act):
        self.ui_send(bridge.display_message(read_env(), MAC))

    def ui_save_display(self, act):
        old = read_env()
        upd = with_older_names(bridge.display_to_env(act))
        error = self.save_page(upd)
        self.ui_send(bridge.display_message(read_env(), MAC, saved=not error, error=error))
        if not error:
            self.apply_render_size(old, upd)

    # settings/get-controls and settings/save-controls: the Controls page, the same way
    def ui_get_controls(self, act):
        self.ui_send(bridge.controls_message(read_env()))

    def ui_save_controls(self, act):
        error = self.save_page(bridge.controls_to_env(act))
        self.ui_send(bridge.controls_message(read_env(), saved=not error, error=error))

    # settings/get-game and settings/save-game: the Game page, the same way
    def ui_get_game(self, act, saved=False, error=""):
        env = read_env()
        self.ui_send(bridge.game_message(env, discord_on(env), native_folder(env) is not None, saved, error))

    def ui_save_game(self, act):
        error = self.save_page({**bridge.game_to_env(act), **discord_lines(act["discord"], read_env())})
        self.ui_get_game(act, saved=not error, error=error)
        self.refresh_all()              # without the emulator needs the Network step

    # settings/get-keys and settings/save-keys: the Keys page; the launcher's own files, read by the next start
    def ui_get_keys(self, act, saved=False, error=""):
        env = read_env()
        self.ui_send(bridge.keys_message(bridge.read_keys(KEYS_DIR), env, native_folder(env) is not None, saved, error))

    def ui_save_keys(self, act):
        try:
            bridge.save_keys(KEYS_DIR, {a[0]: act["keys"][a[0]] for a in bridge.KEY_ACTIONS})
            error = ""
        except OSError as e:
            self.say(f"key bindings: could not save ({e.strerror})")
            error = "The key bindings could not be written."
        if not error:
            self.say("key bindings saved")
        row = getattr(self, "teleport_row", None)
        if row is not None:
            row.findChild(QLabel, "rowtitle").setText(teleport_title())
        self.ui_get_keys(act, saved=not error, error=error)

    # settings/get-servers, set-servers, save-key and rename-guardian: the Servers page; each applies at once. The page sends a new tester
    # key once and is only ever told whether one is saved
    def ui_get_servers(self, act=None, notice="", error=""):
        acct, saved = read_account_cache(), bool(read_key())
        self.ui_send(bridge.servers_message("local" if self.rb_local.isChecked() else "hosted", acct["name"] if acct else "", saved,
                                            "" if saved else RENAME_BLOCKED, notice, error, self.reset_blocked()))

    def ui_save_key(self, act):
        why = store_key(act["key"])
        self.say("the tester key was not saved" if why else "tester key saved")
        if not why:
            self.key_changed()
        self.ui_get_servers(notice="" if why else "Your key is saved.", error=why)

    def ui_set_servers(self, act):
        if self.proc is not None or self.queue:
            self.ui_get_servers(error="Stop the game first.")
            return
        (self.rb_local if act["servers"] == "local" else self.rb_hosted).setChecked(True)
        self.qs.setValue("servers", act["servers"])
        self.ui_push()
        self.ui_get_servers(notice="Saved.")

    def ui_rename_guardian(self, act):
        key = read_key()
        if not key:
            self.ui_get_servers(error=RENAME_BLOCKED)
            return

        def answered(ans):
            if read_key() != key:           # another key was saved meanwhile: this answer is not about its account
                return
            r = ans["result"] if ans else "unreachable"
            if r == "ok":
                self.set_account(ans["account"])
                self.ui_get_servers(notice="Name changed.")
            elif r == "rejected":
                self.ui_get_servers(error=ans["message"])
            elif r == "key_refused":
                self.ui_get_servers(error="The servers did not accept your tester key. Save the right one under Tester key.")
            else:
                self.ui_get_servers(error=failed_text(ans or {"result": r}))
        self.ui_call(account_request, ("PUT", key, act["name"]), answered)

    def ui_start_over(self, act):           # settings/start-over: the page has asked "are you sure" (parse_action requires it)
        if act["server"] != "this-pc":
            self.start_over_hosted(act["server"], lambda notice, error: self.ui_get_servers(notice=notice, error=error))
            return
        store, why, _bad = start_over_store(self)
        done = None
        if store is not None:
            done, why = put_guardian_aside(store)
        if done:
            self.say(f"This PC Guardian set aside: {done.name}")
        self.ui_get_servers(notice=start_over_done(done) if done else "", error=why)

    def reset_blocked(self):
        """Why a Guardian cannot be started over now; "" when it can."""
        return "Close the game first." if self.proc is not None or self.queue else ""

    def start_over_hosted(self, server, done):
        """Ask Our servers or the Test server to start the Guardian over; done(notice, error) with the answer."""
        key = read_key()
        why = self.reset_blocked() or ("" if key else RENAME_BLOCKED)
        if why:
            done("", why)
            return

        def answered(ans):
            notice, error = ans or ("", RESET_FAILED)
            self.say(f"Guardian start-over on {GUARDIAN_SERVERS[server]}: {'done' if notice else 'refused'}")
            done(notice, error)
        self.ui_call(reset_hosted_guardian, (key, server, read_env().get("D1_SRC", "")), answered)

    def save_page(self, upd):
        """Write one settings page's keys; "" or why it did not work. The Qt Settings window then shows (and would save) the same values."""
        try:
            write_env(upd)
        except OSError as e:
            self.say(f"settings: could not save ({e.strerror})")
            return "The settings file could not be written."
        self.load_settings()
        self.say(f"settings saved to {CONF}")
        return ""

    # tools/teleport: the Settings switch "Test teleport" (D1_TELEPORT)
    def ui_tools_teleport(self, act):
        if not self.test_allowed():
            return
        write_env({"D1_TELEPORT": "1" if act["enabled"] else "0"})
        if "D1_TELEPORT" in self.f:
            self.f["D1_TELEPORT"].setChecked(act["enabled"])
        self.ui_push()

    # home/open: the screens the old home's buttons opened (the Launcher menu's entries); Missions & strikes is test-only
    def ui_home_open(self, act):
        target = act["target"]
        if target == "activities" and not self.test_allowed():
            return
        {"settings": lambda: self.go(2), "setup": lambda: self.go(1), "report-send": self.on_send_report, "report-save": self.copy_report,
         "activities": self.open_activities, "known-issues": lambda: QDesktopServices.openUrl(QUrl(KNOWN_ISSUES_URL))}[target]()

    # tools/open-items
    def ui_tools_open_items(self, act):
        if not self.test_allowed():
            return
        self.on_items()

    # tools/open-sandbox and the menu entry. A second start only opens the page of the running one.
    def ui_tools_open_sandbox(self, act):
        if self.test_allowed():
            self.open_sandbox()

    def open_sandbox(self):
        env = read_env()
        command = sandbox_command(HERE.parent, env, os.getpid())
        if command is None:
            QMessageBox.information(self, "Mission sandbox", "The mission sandbox is missing from this folder. Download the release again.")
            return
        try:
            # A session of its own, so that ending it ends the tools it started too.
            started = subprocess.Popen(command, start_new_session=True, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                       stderr=subprocess.DEVNULL, env={**os.environ, "D1_SANDBOX_DATA": str(data_dir(env) / "sandbox")})
        except OSError as e:
            self.say(f"mission sandbox: could not start ({e.strerror})")
            QMessageBox.information(self, "Mission sandbox", "The mission sandbox could not be started.")
            return
        self.sandbox_procs = [p for p in self.sandbox_procs if p.poll() is None] + [started]

    def stop_sandbox(self):
        for p in self.sandbox_procs:
            if p.poll() is None:
                try:
                    os.killpg(p.pid, signal.SIGTERM)
                except OSError:
                    p.terminate()

    # friends/action: the answer is the state/friends message; no key means "not available"
    def ui_friends_action(self, act):
        key = read_key()
        if not key:
            self.ui_send(bridge.friends_message(0, b""))
            return
        self.ui_call(friends_call, (key, act["op"], act.get("name", "")), lambda r: self.ui_send(bridge.friends_message(*(r or (0, b"")))))

    # window/close
    def ui_window_close(self, act):
        self.close()

    # open/external: the folders; the Discord invite is not published anywhere the launcher can read, so it is "not available" as on Windows
    def ui_open_external(self, act):
        folder = {"logs-folder": self.runs_dir(), "data-folder": data_dir()}.get(act["target"])
        if folder is None:
            self.say("web UI ignored an action that is not available")
            return
        folder.mkdir(parents=True, exist_ok=True)
        QDesktopServices.openUrl(QUrl.fromLocalFile(str(folder)))

    # the update screen: the launcher updates itself like the Windows one, with the page showing the steps
    def ui_update_start(self, info):
        steps = (("Download", "download"), ("Checking the release", "download"), ("Unpacking", "unpack"), ("Checking every file", "verify"), ("Installing", "install"))
        target = version_text(info["version"])

        def show(phase, step="download", pct=None, failure=""):
            self.ui_update = {"info": info, "args": {"phase": phase, "step": step, "target": target, "failure": failure, "pct": pct}}
            self.tabs.setCurrentIndex(0)
            self.ui_push()

        def progress(text, pct):
            show("updating", next((s for p, s in steps if text.startswith(p)), "download"), pct if text.startswith("Download") and pct >= 0 else None)

        def done(error):
            if error:
                show("failed", failure=error[0].upper() + error[1:] + ".")
                return
            show("restarting", "restart")
            QTimer.singleShot(800, self.restart_launcher)
        show("updating")
        th = UpdateThread(self, info, REL)
        th.progress.connect(progress)
        th.done.connect(done)
        th.start()

    def build_setup_tab(self):
        w = QWidget()
        h = QHBoxLayout(w)
        h.setContentsMargins(40, 26, 40, 20)
        h.setSpacing(30)
        left = QVBoxLayout()
        left.setSpacing(10)
        top = QHBoxLayout()
        top.addWidget(kicker("First-time setup"))
        top.addStretch()
        b = QPushButton("Close")
        b.setObjectName("small")
        b.clicked.connect(lambda: self.go(0))
        top.addWidget(b)
        left.addLayout(top)
        t = title_label("Let's get your game ready")
        t.setStyleSheet("font-size: 32px;")
        left.addWidget(t)
        p = QLabel("Point the launcher at your own dump of the game (update 01.33) and paste your tester key. Nothing from your dump leaves this PC.")
        p.setObjectName("cardtext")
        p.setWordWrap(True)
        left.addWidget(p)
        b = QPushButton("▶  Go to Play")
        b.setObjectName("primary")
        b.clicked.connect(lambda: self.go(0))
        left.addWidget(b, 0, Qt.AlignmentFlag.AlignLeft)
        left.addSpacing(8)
        left.addWidget(QLabel("Game folder"))
        row = QHBoxLayout()
        self.play_game = QLineEdit()
        self.play_game.setReadOnly(True)
        self.play_game.setPlaceholderText("The folder with your Destiny 1 dump (the one with eboot.bin)")
        row.addWidget(self.play_game, 1)
        b = QPushButton("Browse...")
        b.clicked.connect(self.choose_game)
        row.addWidget(b)
        left.addLayout(row)
        self.play_game_ok = QLabel("")
        left.addWidget(self.play_game_ok)
        self.key_box = QWidget()
        kv = QVBoxLayout(self.key_box)
        kv.setContentsMargins(0, 6, 0, 0)
        kv.addWidget(QLabel("Tester key (from /tester-key in the project's Discord)"))
        kl = QHBoxLayout()
        self.play_key = QLineEdit()
        self.play_key.setEchoMode(QLineEdit.EchoMode.Password)
        self.play_key.setPlaceholderText("d1t_...")
        kl.addWidget(self.play_key, 1)
        b = QPushButton("Paste")
        b.clicked.connect(lambda: self.play_key.setText(QGuiApplication.clipboard().text()))
        kl.addWidget(b)
        b = QPushButton("Save key")
        b.clicked.connect(lambda: self.save_key(self.play_key))
        kl.addWidget(b)
        kv.addLayout(kl)
        left.addWidget(self.key_box)
        left.addStretch()
        row = QHBoxLayout()
        b = QPushButton("Set up everything")
        b.clicked.connect(self.on_setup_all)
        row.addWidget(b)
        b = QPushButton("Remove network changes")
        b.setObjectName("ghost")
        b.clicked.connect(lambda: self.enqueue([("Remove network changes", self.script_cmd("net-down"))]))
        row.addWidget(b)
        row.addStretch()
        left.addLayout(row)
        h.addLayout(left, 5)

        right = self.card()
        rl = QVBoxLayout(right)
        rl.setContentsMargins(26, 22, 26, 18)
        top = QHBoxLayout()
        t = QLabel("Checks")
        t.setStyleSheet("font-size: 22px; font-weight: 700;")
        top.addWidget(t)
        top.addStretch()
        self.checks_pill = QLabel("")
        self.checks_pill.setObjectName("countpill")
        top.addWidget(self.checks_pill)
        rl.addLayout(top)
        self.step_rows = {}
        grid = QGridLayout()
        grid.setVerticalSpacing(8)
        steps = [
            ("tools", "System tools", "curl, openssl and a few more small programs.", self.act_tools),
            ("folders", "Folders", "Your game folder.", self.act_folders),
            ("build", "Build the servers", "Compiles the servers and relay with Rust. Takes a while, once.", self.act_build),
            ("prepare", "Prepare the game files", "Makes the files the game needs from your dump.", self.act_prepare),
            ("network", "Network", "Local address and hosts entries. Needed again after each restart.", self.act_network),
            ("config", "Emulator settings", "Writes the emulator's own configuration (backs it up first).", self.act_config),
            ("caps", "Ports 80 and 443", "Lets ordinary programs use ports 80 and 443 (until restart). Only for emulators without their own network.", self.act_caps),
            ("key", "Tester key", "Needed for the project's servers.", self.act_key),
        ]
        for i, (key, title, tip, fn) in enumerate(steps):
            icon = QLabel("")
            icon.setMinimumWidth(24)
            name = QLabel(f"<b>{title}</b><br><small style='color:#9aa6c0'>{tip}</small>")
            name.setWordWrap(True)
            detail = QLabel("")
            detail.setObjectName("hint")
            detail.setWordWrap(True)
            btn = QPushButton("Run")
            btn.setObjectName("small")
            btn.clicked.connect(lambda _=False, f=fn: f())
            grid.addWidget(icon, i, 0)
            grid.addWidget(name, i, 1)
            grid.addWidget(detail, i, 2)
            grid.addWidget(btn, i, 3)
            self.step_rows[key] = (icon, detail, btn)
            if key == "build":
                self.build_row_widgets = [icon, name, detail, btn]
        grid.setColumnStretch(1, 3)
        grid.setColumnStretch(2, 2)
        rl.addLayout(grid)
        rl.addStretch()
        h.addWidget(right, 6)
        return w

    def build_settings_tab(self):
        outer = QWidget()
        ov = QVBoxLayout(outer)
        ov.setContentsMargins(40, 22, 40, 18)
        ov.addWidget(kicker("Settings"))
        ov.addWidget(title_label("Settings"))
        ov.addWidget(hint_label("They apply the next time you start the game."))
        self.f = {}
        self.f_ok = {}

        # the pill tabs
        nav = QHBoxLayout()
        nav.setSpacing(10)
        self.set_stack = QTabWidget()
        self.set_stack.tabBar().hide()
        self.set_nav = []
        for i, name in enumerate(("Display", "Controls", "Servers", "Advanced")):
            b = QPushButton(name)
            b.setCheckable(True)
            b.setProperty("pill", True)
            b.clicked.connect(lambda _=False, n=i: self.set_page(n))
            nav.addWidget(b)
            self.set_nav.append(b)
        nav.addStretch()
        ov.addSpacing(6)
        ov.addLayout(nav)

        def page(builder):
            scroll = QScrollArea()
            scroll.setWidgetResizable(True)
            scroll.setFrameShape(QFrame.Shape.NoFrame)
            inner = FullHeight()
            scroll.setWidget(inner)
            card = FlatCard()
            card.setObjectName("card")
            lay = QVBoxLayout(inner)
            lay.setContentsMargins(0, 8, 0, 8)
            cl = QVBoxLayout(card)
            cl.setContentsMargins(28, 20, 28, 20)
            builder(cl)
            lay.addWidget(card)
            lay.addStretch()
            self.set_stack.addTab(scroll, "")

        def display(cl):
            form = QFormLayout()
            form.setVerticalSpacing(14)
            form.setLabelAlignment(Qt.AlignmentFlag.AlignLeft | Qt.AlignmentFlag.AlignVCenter)
            self.size_choice = PillChoice([("1920 × 1080 (console)", "1920x1080"), ("2560 × 1440", "2560x1440"), ("3840 × 2160 (4K)", "3840x2160")])
            label_row(form, "Render size", self.size_choice)
            self.f["D1_FULLSCREEN"] = PillChoice([("Emulator default", ""), ("Windowed", "off"), ("Borderless", "borderless"), ("Exclusive", "exclusive")])
            label_row(form, "Window mode", self.f["D1_FULLSCREEN"])
            self.f["D1_FPS"] = PillChoice([("Default", ""), ("Match my monitor", "monitor")] + [(str(n), str(n)) for n in (30, 60, 90, 100, 120, 144, 165, 240)] + [("Uncapped", "0")])
            label_row(form, "Frame rate target", self.f["D1_FPS"])
            self.f["D1_FPS_FAST_GUARD"] = PillChoice([("Off", ""), ("Quick guard", "1"), ("Keep game speed", "2")])
            self.f["D1_FPS_FAST_GUARD"].changed.connect(self.guard_changed)
            label_row(form, "Keep game speed", self.f["D1_FPS_FAST_GUARD"])
            self.f["D1_FPS_FLOOR"] = QLineEdit()
            self.f["D1_FPS_FLOOR"].setMaximumWidth(120)
            self.f["D1_FPS_FLOOR"].setPlaceholderText("30")
            label_row(form, "Lowest frame rate", self.f["D1_FPS_FLOOR"], "10 to 60. Empty uses 30. Used with a guard.")
            cl.addLayout(form)
            self.f["D1_OVERLAY"] = Switch()
            cl.addWidget(toggle_row("Show the frame rate", "A counter in the corner of the game", self.f["D1_OVERLAY"]))
            self.f["D1_LAUNCHER_FPS60"] = Switch()
            self.f["D1_LAUNCHER_FPS60"].setToolTip("Uses the 60 Hz engine clock patch. Off by default: above 30 the first mission's Breach to Divide "
                                          "transition can crash (project issue 662).")
            cl.addWidget(toggle_row("Frame rate above 30 (experimental)", "Uses the 60 Hz game clock so the in-game frame-rate setting can go above 30. "
                                    "Known issue: a crash in the first mission between the Breach and the Divide (#662).", self.f["D1_LAUNCHER_FPS60"]))
            self.f["D1_LAUNCHER_TOWER_NPCS"] = Switch()
            cl.addWidget(toggle_row("Tower characters", "On This PC, an Orbit session places the characters of all three Tower areas (the Cryptarch, "
                                    "the Postmaster, the Gunsmith...), not only Tower North's. On by default.", self.f["D1_LAUNCHER_TOWER_NPCS"]))
            self.f["D1_LAUNCHER_DISCORD"] = Switch()
            cl.addWidget(toggle_row("Show what I'm playing in Discord", "Discord rich presence: \"Playing Project Tiger\" with where you are "
                                    "(In orbit, The Tower, a mission). Discord's own activity sharing must be on too. On by default.",
                                    self.f["D1_LAUNCHER_DISCORD"]))
            self.f["D1_LAUNCHER_START_ITEMS"] = Switch()
            cl.addWidget(toggle_row("Start the item manager with the launcher", "With a Test server Play on This PC, starts the item manager too "
                                    "(in this older window without the web screen: when the launcher starts). It ends when the launcher closes. Off by default.", self.f["D1_LAUNCHER_START_ITEMS"]))
            if native_folder(read_env()) is not None:
                self.f["D1_LAUNCHER_NATIVE"] = Switch()
                cl.addWidget(toggle_row("Run without the emulator (experimental)", "Plays with d1native. The Linux release brings it ready-built; a source "
                                        "checkout builds it on the first start that uses it (about a minute; needs gcc, make and the Vulkan development files). Our servers and "
                                        "the Test server only; This PC always uses the emulator. Uses the 60 Hz game clock. Off by default.",
                                        self.f["D1_LAUNCHER_NATIVE"]))
            self.f["D1_TELEPORT"] = Switch()
            self.teleport_row = toggle_row(teleport_title(), "Adds a Teleport forward button to the in-game settings panel (F10 unless you changed it), for getting past "
                                           "stuck doors and checking load zones. Testing only.", self.f["D1_TELEPORT"])
            cl.addWidget(self.teleport_row)
            cl.addWidget(hint_label("The game was made for 30 fps. A higher target uses the emulator's engine clock: \"Quick guard\" is recommended if the game "
                                    "runs in slow motion below your target, and \"Keep game speed\" keeps game time at real time. 1920 × 1080 is "
                                    "recommended; higher render sizes can misalign the Director UI. Everything applies at the next start."))

        def controls(cl):
            self.f["D1_PC_LAYOUT"] = Switch()
            cl.addWidget(toggle_row("The PC layout", "Keys, mouse look and the mouse in menus", self.f["D1_PC_LAYOUT"]))
            self.f["D1_KBM_PROMPTS"] = Switch()
            cl.addWidget(toggle_row("Keyboard keys in the game's prompts", "Experimental: shows your keys instead of pad buttons", self.f["D1_KBM_PROMPTS"]))
            self.f["D1_MOUSE_INVERT_Y"] = Switch()
            cl.addWidget(toggle_row("Invert vertical look", "", self.f["D1_MOUSE_INVERT_Y"]))
            form = QFormLayout()
            form.setVerticalSpacing(12)
            self.f["D1_MOUSE_LOOK_SENS"] = QLineEdit()
            self.f["D1_MOUSE_LOOK_SENS"].setPlaceholderText("1.0")
            self.f["D1_MOUSE_LOOK_SENS"].setMaximumWidth(120)
            label_row(form, "Look sensitivity", self.f["D1_MOUSE_LOOK_SENS"], "Empty uses the default.")
            self.f["D1_MOUSE_ADS_SENS"] = QLineEdit()
            self.f["D1_MOUSE_ADS_SENS"].setPlaceholderText("1.0")
            self.f["D1_MOUSE_ADS_SENS"].setMaximumWidth(120)
            label_row(form, "Aim sensitivity", self.f["D1_MOUSE_ADS_SENS"], "Empty uses the default.")
            cl.addLayout(form)
            cl.addWidget(hint_label("With the PC layout on, the mouse looks, fires and aims, and Esc opens the game's menu. Sensitivity is a number above 0 "
                                    "(for example 1 or 0.6)."))

        def servers(cl):
            form = QFormLayout()
            form.setVerticalSpacing(14)
            holder = QWidget()
            hl = QHBoxLayout(holder)
            hl.setContentsMargins(0, 0, 0, 0)
            hl.setSpacing(8)
            self.rb_hosted = QPushButton("Our servers (recommended)")     # two pills of which one is chosen (checkable buttons, one group)
            self.rb_local = QPushButton("This PC")
            self.server_group = QButtonGroup(self)
            for rb in (self.rb_hosted, self.rb_local):
                rb.setCheckable(True)
                rb.setProperty("pill", True)
                rb.setCursor(Qt.CursorShape.PointingHandCursor)
                self.server_group.addButton(rb)
                hl.addWidget(rb)
            hl.addStretch()
            self.rb_hosted.setChecked(True)
            label_row(form, "Servers", holder, "This PC runs the servers on this computer (an offline test). The item manager needs it.")
            self.rb_local.toggled.connect(self.on_mode)
            self.session = QComboBox()
            self.session.addItem("Automatic (recommended)", "auto")
            self.session.addItem("Orbit", "orbit")
            self.session.addItem("Mission 1 (A Guardian Rises)", "mission1")
            self.session.addItem("Tower (Test server: starts in Orbit; the Director flies there)", "tower")
            self.session.setMaximumWidth(420)
            self.session.currentIndexChanged.connect(lambda _i: self.update_card())
            label_row(form, "Start at", self.session, "This PC and the Test server. Our servers always start in Orbit, with everyone else.")
            kh = QWidget()
            kl = QHBoxLayout(kh)
            kl.setContentsMargins(0, 0, 0, 0)
            self.key_edit = QLineEdit()
            self.key_edit.setEchoMode(QLineEdit.EchoMode.Password)
            self.key_edit.setPlaceholderText("d1t_...")
            kl.addWidget(self.key_edit, 1)
            for text, fn in (("Paste", lambda: self.key_edit.setText(QGuiApplication.clipboard().text())), ("Save key", self.save_key), ("Remove", self.remove_key)):
                b = QPushButton(text)
                b.clicked.connect(fn)
                kl.addWidget(b)
            self.key_state = QLabel("")
            self.key_state.setObjectName("hint")
            kl.addWidget(self.key_state)
            label_row(form, "Tester key", kh, "From /tester-key in the project's Discord. It is never shown or logged.")
            gh = QWidget()
            gl = QHBoxLayout(gh)
            gl.setContentsMargins(0, 0, 0, 0)
            self.guardian_label = QLabel("")
            gl.addWidget(self.guardian_label, 1)
            b = QPushButton("Change name...")
            b.clicked.connect(self.on_rename)
            gl.addWidget(b)
            label_row(form, "Guardian", gh)
            lh = QWidget()
            ll = QHBoxLayout(lh)
            ll.setContentsMargins(0, 0, 0, 0)
            self.guardian_choice = QComboBox()
            self.guardian_choice.setAccessibleName("Which Guardian starts over")
            self.fill_guardian_choice()
            ll.addWidget(self.guardian_choice)
            b = QPushButton("Start over...")
            b.clicked.connect(self.on_start_over)
            ll.addWidget(b)
            ll.addStretch()
            label_row(form, "New Guardian", lh, "Keeps the old Guardian aside; the game's character creation opens at the next sign-in.")
            cl.addLayout(form)

        def advanced(cl):
            def path_row(form, key, label, file_filter=None):
                e = QLineEdit()
                ok = QLabel("")
                ok.setMinimumWidth(110)
                b = QPushButton("Browse")
                h = QHBoxLayout()
                h.addWidget(e, 1)
                h.addWidget(ok)
                h.addWidget(b)

                def pick():
                    if file_filter:                  # a file (the emulator's AppImage), not a folder
                        d, _f = QFileDialog.getOpenFileName(self, label, e.text() or str(Path.home()), file_filter)
                    else:
                        d = QFileDialog.getExistingDirectory(self, label, e.text() or str(Path.home()))
                    if d:
                        e.setText(d)
                b.clicked.connect(pick)
                e.textChanged.connect(self.validate_paths)
                lab = QLabel(label)
                lab.setObjectName("rowtitle")
                form.addRow(lab, h)
                self.f[key] = e
                self.f_ok[key] = ok

            form = QFormLayout()
            form.setVerticalSpacing(12)
            path_row(form, "D1_GAME", "Game folder (the dump with eboot.bin)")
            path_row(form, "D1_UPDATE", "Update folder (blank for one merged dump)")
            cl.addLayout(form)
            # the source and emulator are inside a release zip; only a developer or an old-style setup needs these
            self.dev_toggle = Switch()
            self.f["D1_USE_OWN"] = self.dev_toggle
            self.dev_row = toggle_row("Developer: use my own source and emulator", "Instead of the ones in this release", self.dev_toggle)
            cl.addWidget(self.dev_row)
            self.noupd_toggle = Switch()
            self.f["D1_NO_UPDATE_CHECK"] = self.noupd_toggle
            cl.addWidget(toggle_row("Don't look for updates at start", "The launcher asks the project's server once at start whether a newer release is out",
                                    self.noupd_toggle))
            self.dev_box = QWidget()
            form = QFormLayout(self.dev_box)
            form.setContentsMargins(0, 0, 0, 0)
            form.setVerticalSpacing(12)
            path_row(form, "D1_SRC", "Project Tiger source folder")
            path_row(form, "D1_EMU", "Emulator build folder")
            path_row(form, "D1_EMU_BIN", "Emulator program (blank: shadps4 in that folder), e.g. a shadPS4 AppImage", "Programs (*)")
            b = QPushButton("Find the source and emulator folders for me")
            b.clicked.connect(self.autodetect)
            form.addRow("", b)
            self.f[NET_KEY] = QComboBox()
            self.f[NET_KEY].addItems(["", "contained", "lab"])
            label_row(form, "Network", self.f[NET_KEY], "Blank = automatic (the emulator's own network when it has one, else the lab network).")
            cl.addWidget(self.dev_box)
            self.dev_row.setVisible(REL is not None)
            self.dev_toggle.toggled.connect(self.on_dev_toggle)

        for builder in (display, controls, servers, advanced):
            page(builder)
        ov.addWidget(self.set_stack, 1)
        row = QHBoxLayout()
        row.addStretch()
        b = QPushButton("Cancel")
        b.setMinimumWidth(130)
        b.clicked.connect(self.cancel_settings)
        row.addWidget(b)
        b = QPushButton("Save")
        b.setObjectName("primary")
        b.setMinimumWidth(130)
        b.clicked.connect(self.save_settings)
        row.addWidget(b)
        ov.addLayout(row)
        self.set_page(0)
        return outer

    def set_page(self, n):
        self.set_stack.setCurrentIndex(n)
        for i, b in enumerate(self.set_nav):
            b.setChecked(i == n)

    def guard_changed(self):
        self.f["D1_FPS_FLOOR"].setEnabled(self.f["D1_FPS_FAST_GUARD"].value() != "")

    def cancel_settings(self):
        self.load_settings()
        self.go(0)

    def on_dev_toggle(self):
        self.dev_box.setVisible(not REL or self.dev_toggle.isChecked())

    def build_activity_tab(self):
        w = QWidget()
        v = QVBoxLayout(w)
        v.setContentsMargins(56, 26, 56, 22)
        v.addWidget(kicker("On our servers"))
        v.addWidget(title_label("Missions & strikes"))
        v.addSpacing(8)
        self.act_list = QListWidget()
        self.act_list.setObjectName("actlist")
        self.act_list.setSpacing(3)
        self.act_list.setMaximumWidth(820)
        self.act_list.itemActivated.connect(lambda it: self.play_activity(it.data(Qt.ItemDataRole.UserRole)))
        self.act_list.currentItemChanged.connect(lambda *_: self.act_play.setEnabled(self.act_selected() is not None))
        v.addWidget(self.act_list, 1)
        self.act_note = QLabel(ACTIVITY_NOTE)
        self.act_note.setObjectName("warn")
        self.act_note.setWordWrap(True)
        self.act_note.setMaximumWidth(820)
        v.addWidget(self.act_note)
        row = QHBoxLayout()
        self.act_play = QPushButton("▶  Play")
        self.act_play.setObjectName("primary")
        self.act_play.clicked.connect(lambda: self.play_activity(self.act_selected()))
        row.addWidget(self.act_play)
        b = QPushButton("Back")
        b.clicked.connect(lambda: self.go(0))
        row.addWidget(b)
        row.addStretch()
        v.addLayout(row)
        self.activities = []
        self.activity = 0
        return w

    # ---------------------------------------------------------------- Missions & strikes
    def act_selected(self):
        it = self.act_list.currentItem()
        return it.data(Qt.ItemDataRole.UserRole) if it is not None else None

    def fill_activities(self):
        self.activities = read_activities(read_env().get("D1_SRC", ""))
        self.act_list.clear()
        pick = self.qs.value("activity_pick", 0, type=int)
        first = picked = None
        for kind, heading in ACTIVITY_KINDS:
            of = [a for a in self.activities if a[1] == kind]
            if not of:
                continue
            head = QListWidgetItem()
            head.setFlags(Qt.ItemFlag.NoItemFlags)
            head.setSizeHint(QSize(0, 34))
            self.act_list.addItem(head)
            self.act_list.setItemWidget(head, kicker(heading))
            for index, _kind, name, ident, lab in of:
                it = QListWidgetItem()
                it.setData(Qt.ItemDataRole.UserRole, index)
                it.setSizeHint(QSize(0, 46))
                self.act_list.addItem(it)
                row = QWidget()
                rl = QHBoxLayout(row)
                rl.setContentsMargins(18, 0, 18, 0)
                n = QLabel(name)
                n.setObjectName("rowtitle")
                rl.addWidget(n)
                marker = mission_marker(lab, self.mission_status.get(index))
                if marker:
                    m = QLabel(marker)       # the row's status (live from the server, else baked) right after its name, in the warning style
                    m.setTextFormat(Qt.TextFormat.PlainText)   # a note is plain text, never markup
                    m.setObjectName("warn")
                    rl.addSpacing(10)
                    rl.addWidget(m)
                rl.addStretch(1)
                i = QLabel(ident)
                i.setObjectName("hint")
                rl.addWidget(i)
                self.act_list.setItemWidget(it, row)
                first = first or it
                if index == pick:
                    picked = it
        chosen = picked or first
        if chosen is not None:
            self.act_list.setCurrentItem(chosen)
        self.act_note.setText(ACTIVITY_NOTE if self.activities else "This release has no activities list (tools/launcher/activities.tsv).")
        self.act_play.setEnabled(chosen is not None)

    def on_mission_status(self, statuses):
        """The fetched statuses arrived (empty: nothing changes). A list that is open is redrawn with them."""
        if not statuses:
            return
        self.mission_status = statuses
        if self.activities:
            keep = self.act_selected()
            self.fill_activities()
            for i in range(self.act_list.count()):     # the redraw keeps the row the tester had picked
                it = self.act_list.item(i)
                if keep is not None and it.data(Qt.ItemDataRole.UserRole) == keep:
                    self.act_list.setCurrentItem(it)

    def open_activities(self):
        self.fill_activities()
        self.go(4)
        self.act_list.setFocus()

    def play_activity(self, index):
        if index is None or self.proc is not None:
            return
        problem = activity_problem(self.activities, self.rb_hosted.isChecked(), index)
        if problem:
            QMessageBox.information(self, "This activity cannot start", problem[0].upper() + problem[1:] + ".")
            return
        bl = self.blockers(True)
        if bl:
            QMessageBox.information(self, "Before we start", "\n".join(bl))
            self.go(1)
            return
        # Activities are the Test server's, as in the Windows launcher: Our servers' shared set has no activity choice.
        self.set_ui_mode("test")
        self.test_relay = read_test_relay()
        self.qs.setValue("activity_pick", index)
        self.qs.setValue("servers", "hosted")
        self.player_name = ""
        self.activity = index
        self.go(0)
        if read_key():
            self.check_account("mission1")
        else:
            self.start_play(True, "mission1")

    def build_diag_tab(self):
        w = QWidget()
        v = QVBoxLayout(w)
        v.setContentsMargins(40, 22, 40, 18)
        top = QHBoxLayout()
        top.addWidget(kicker("Help"))
        top.addStretch()
        b = QPushButton("Back")
        b.setObjectName("small")
        b.clicked.connect(lambda: self.go(0))
        top.addWidget(b)
        v.addLayout(top)
        v.addWidget(title_label("Diagnostics"))
        v.addWidget(hint_label("Something went wrong? Pick a run, then copy the bug report. Keys and server addresses are removed."))
        self.runs = QListWidget()
        self.runs.setObjectName("runs")
        v.addWidget(self.runs, 1)
        row = QHBoxLayout()
        for label, fn in (("Copy bug report", self.copy_report), ("Send report...", self.on_send_report), ("Open run folder", self.open_selected_run),
                          ("Delete old runs (keep 5)", self.cleanup_runs), ("Refresh", self.refresh_runs)):
            b = QPushButton(label)
            b.clicked.connect(fn)
            row.addWidget(b)
        v.addLayout(row)
        row = QHBoxLayout()
        b = QPushButton("Add to the application menu")
        b.clicked.connect(self.add_desktop_entry)
        row.addWidget(b)
        self.check_update_btn = QPushButton("Check for updates")
        self.check_update_btn.setToolTip("Ask the project's server whether a newer release is out")
        self.check_update_btn.clicked.connect(self.on_check_update)
        row.addWidget(self.check_update_btn)
        row.addStretch()
        b = QPushButton("Back")
        b.setObjectName("primary")
        b.setMinimumWidth(130)
        b.clicked.connect(lambda: self.go(0))
        row.addWidget(b)
        v.addLayout(row)
        return w

    # ---------------------------------------------------------------- settings
    def load_settings(self):
        env = read_env()
        for k, w in self.f.items():
            val = env.get(k, "")
            if isinstance(w, QLineEdit):
                w.setText(val)
            elif isinstance(w, PillChoice):
                w.set_value(val)
            elif isinstance(w, QComboBox):
                w.setCurrentText(val)
            elif isinstance(w, QCheckBox):
                w.setChecked(val != "0" if k in ("D1_PC_LAYOUT", "D1_LAUNCHER_TOWER_NPCS") else val == "1")
        self.size_choice.set_value(f"{env.get('D1_LAUNCHER_WIDTH') or '1920'}x{env.get('D1_LAUNCHER_HEIGHT') or '1080'}")
        self.guard_changed()
        if not REL and (not self.f["D1_SRC"].text() or not self.f["D1_EMU"].text()):
            self.autodetect(quiet=True)
        self.on_dev_toggle()
        self.f["D1_LAUNCHER_DISCORD"].setChecked(discord_on(env))
        self.validate_paths()
        self.update_key_state()

    def autodetect(self, quiet=False):
        found = []
        if not self.f["D1_SRC"].text() and self.script and self.script.parent.name in ("macos", "linux") and check_src(self.script.parent.parent):
            self.f["D1_SRC"].setText(str(self.script.parent.parent))
            found.append("source")
        if not self.f["D1_SRC"].text():
            for pat in (str(Path.home() / "D1" / "*"), str(Path.home() / "*")):
                for c in sorted(glob.glob(pat)):
                    if check_src(c):
                        self.f["D1_SRC"].setText(c)
                        found.append("source")
                        break
                if self.f["D1_SRC"].text():
                    break
        if not self.f["D1_EMU"].text():
            for pat in ("*/build", "*/build-d1", "*/build/bin"):
                for c in sorted(glob.glob(str(Path.home() / pat))):
                    if check_emu(c):
                        self.f["D1_EMU"].setText(c)
                        found.append("emulator")
                        break
                if self.f["D1_EMU"].text():
                    break
        if not quiet:
            QMessageBox.information(self, "Find folders", ("Found: " + ", ".join(found) + ". Check them and press Save settings.")
                                    if found else "Nothing new was found. Use the Browse buttons.")

    def validate_paths(self):
        game, upd, src, emu = (self.f[k].text().strip() for k in ("D1_GAME", "D1_UPDATE", "D1_SRC", "D1_EMU"))
        emu_bin = self.f["D1_EMU_BIN"].text().strip()
        results = {"D1_GAME": (check_game(game), "OK" if check_game(game) else "no eboot.bin here"),
                   "D1_UPDATE": (check_update(upd, game), "OK" if upd else "(none)") if check_update(upd, game) else (False, "not found"),
                   "D1_SRC": (check_src(src), "OK" if check_src(src) else "not the source folder"),
                   "D1_EMU": (check_emu(emu, emu_bin), "OK" if check_emu(emu, emu_bin) else "no shadps4 here"),
                   "D1_EMU_BIN": (not emu_bin or check_emu(emu, emu_bin), "OK" if emu_bin and check_emu(emu, emu_bin) else ("(none)" if not emu_bin else ("not executable: run chmod +x on it" if emu_bin.startswith("/") and Path(emu_bin).is_file() else "not found")))}
        self.play_game.setText(game)
        self.play_game_ok.setText(("✔ OK" if check_game(game) else ("✘ no eboot.bin here" if game else "")))
        self.play_game_ok.setStyleSheet("color: %s" % ("#1f7a3a" if check_game(game) else "#b3261e"))
        for k, (ok, text) in results.items():
            lab = self.f_ok[k]
            lab.setText(("✔ " if ok else "✘ ") + text)
            lab.setStyleSheet("color: %s" % ("#1f7a3a" if ok else "#b3261e"))

    def folders_ok(self):
        env = read_env()
        return check_game(env.get("D1_GAME", "")) and check_src(env.get("D1_SRC", "")) and \
            check_emu(env.get("D1_EMU", ""), env.get("D1_EMU_BIN", "")) and check_update(env.get("D1_UPDATE", ""), env.get("D1_GAME", ""))

    def save_settings(self):
        old = read_env()
        upd = {}
        for k, w in self.f.items():
            if isinstance(w, QLineEdit):
                upd[k] = w.text().strip()
            elif isinstance(w, PillChoice):
                upd[k] = w.value()
            elif isinstance(w, QComboBox):
                upd[k] = w.currentText().strip()
            elif isinstance(w, QCheckBox):
                if k in ("D1_PC_LAYOUT", "D1_LAUNCHER_TOWER_NPCS"):
                    upd[k] = "" if w.isChecked() else "0"
                else:
                    upd[k] = "1" if w.isChecked() else ""
        if REL and upd.get("D1_USE_OWN") != "1":
            # the bundled source and emulator are found by themselves: keep old paths out of linux.env
            for k in ("D1_SRC", "D1_EMU", "D1_EMU_BIN", "D1_SERVER_BIN"):
                upd[k] = ""
        upd.update(discord_lines(self.f["D1_LAUNCHER_DISCORD"].isChecked(), old))
        width, _x, height = self.size_choice.value().partition("x")
        upd["D1_LAUNCHER_WIDTH"], upd["D1_LAUNCHER_HEIGHT"] = ("", "") if (width, height) == ("1920", "1080") else (width, height)   # 1920x1080 is the default: no line
        if not upd["D1_FPS_FAST_GUARD"]:
            upd["D1_FPS_FLOOR"] = ""                    # the floor only goes with a guard (as in the Windows launcher)
        elif upd["D1_FPS_FLOOR"] and not (upd["D1_FPS_FLOOR"].isdigit() and 10 <= int(upd["D1_FPS_FLOOR"]) <= 60):
            QMessageBox.warning(self, "Settings", "The lowest frame rate is a number from 10 to 60 (or empty).")
            return
        for k in ("D1_LAUNCHER_WIDTH", "D1_LAUNCHER_HEIGHT"):
            if upd[k] and not upd[k].isdigit():
                QMessageBox.warning(self, "Settings", "The render size must be numbers.")
                return
        for k in ("D1_MOUSE_LOOK_SENS", "D1_MOUSE_ADS_SENS"):
            if upd[k]:
                try:
                    float(upd[k])
                except ValueError:
                    QMessageBox.warning(self, "Settings", "Sensitivity must be a number such as 1.0.")
                    return
        upd["D1_CREATE_GUARDIAN"] = ""                  # the old "Guardian on This PC" choice: creation is always offered now
        write_env(with_older_names(upd))
        self.load_what_works()
        self.say(f"settings saved to {CONF}")
        self.set_banner("Settings saved.", "ok")
        self.refresh_all()
        self.go(0)
        self.apply_render_size(old, upd)

    def apply_render_size(self, old, upd):
        """The render size is written into the emulator's config: apply a changed one now (else the next Play does)."""
        if self.script and self.proc is None and self.folders_ok() and \
                (upd.get("D1_LAUNCHER_WIDTH") or "1920", upd.get("D1_LAUNCHER_HEIGHT") or "1080") != (old.get("D1_LAUNCHER_WIDTH") or "1920", old.get("D1_LAUNCHER_HEIGHT") or "1080"):
            self.enqueue([("Emulator settings", self.script_cmd("config"))])

    def choose_game(self):
        cur = self.f["D1_GAME"].text() or str(Path.home())
        d = QFileDialog.getExistingDirectory(self, "Your Destiny 1 folder (with eboot.bin)", cur)
        if not d:
            return
        if not check_game(d):
            QMessageBox.warning(self, "Game folder", "There is no eboot.bin in that folder. Pick the folder that holds it.")
            return
        self.f["D1_GAME"].setText(d)
        write_env({"D1_GAME": d})
        self.set_banner("Game folder saved.", "ok")
        self.refresh_all()

    def save_key(self, edit=None):
        edit = edit if isinstance(edit, QLineEdit) else self.key_edit
        why = store_key(edit.text())
        if why:
            QMessageBox.warning(self, "Tester key", why)
            return
        self.key_changed()

    def key_changed(self):
        self.key_edit.clear()
        self.play_key.clear()
        self.update_key_state()
        self.update_guardian_label()
        self.refresh_all()
        self.set_banner("Tester key saved.", "ok")

    def remove_key(self):
        if KEYFILE.is_file() and QMessageBox.question(self, "Tester key", "Remove the saved tester key?") == QMessageBox.StandardButton.Yes:
            KEYFILE.unlink()
            self.update_key_state()
            self.refresh_all()

    def update_key_state(self):
        if hasattr(self, "guardian_choice"):
            self.fill_guardian_choice()
        self.key_state.setText("key saved" if key_saved() else "no key yet")

    def restore_choices(self):
        if self.qs.value("servers", "hosted") == "local":
            self.rb_local.setChecked(True)
        i = self.session.findData(self.qs.value("play_start", "auto"))
        if i >= 0:
            self.session.setCurrentIndex(i)
        self.on_mode()

    def on_mode(self):
        local = self.rb_local.isChecked()
        self.refresh_items_button()
        t = self.session.findData("tower")
        self.session.model().item(t).setEnabled(not local)
        if local and self.session.currentIndex() == t:
            self.session.setCurrentIndex(0)
        self.refresh_all()

    # ---------------------------------------------------------------- the checklist
    def step_state(self):
        """key -> (state, detail), state in ok / todo / na."""
        env = read_env()
        src = env.get("D1_SRC", "")
        out = {}
        miss = missing_tools("run", self.lite())
        out["tools"] = ("ok", "all present") if not miss else ("todo", "missing: " + ", ".join(miss))
        hosted = self.rb_hosted.isChecked()
        problem = version_problem(env, hosted)
        if problem:
            out["folders"] = ("todo", problem)
        else:
            out["folders"] = ("ok", "all set") if self.folders_ok() else ("todo", "choose your game folder on the Setup page")
        if servers_built(src, hosted):
            out["build"] = ("ok", "built")
        else:
            bm = missing_tools("build")
            out["build"] = ("todo", "not built" + (f" (needs {', '.join(bm)} first)" if bm else ""))
        out["prepare"] = ("ok", "done") if prepared(env, hosted) else ("todo", "not done")
        contained, low_ports = emu_contained(env)
        peers = not hosted or peers_up()                      # the shared set's addresses, whatever network the emulator uses
        net = lab_up() and hosts_set() and peers
        own_net = contained and (hosted or not MAC)           # d1-mac.sh's This PC still needs net-up
        if own_net and peers:
            out["network"] = ("na", "not needed: this emulator carries its own network")
        else:
            out["network"] = ("ok", "set up") if net else ("todo", "not set up (needed after each restart)")
        out["config"] = ("ok", "done") if config_done(env) else ("todo", "not done" if not read_state(env).get("config_done") else "render size changed")
        if own_net and low_ports:
            out["caps"] = ("na", "not needed: ports are moved above 1024")
        else:
            out["caps"] = ("ok", "open") if ports_ok() else ("todo", "closed (the Network step opens them too)")
        out["key"] = ("ok", "saved") if key_saved() else ("na" if self.rb_local.isChecked() else "todo", "not needed for local" if self.rb_local.isChecked() else "no key yet")
        return out

    def lite(self):
        return self.rb_hosted.isChecked() and emu_contained(read_env())[0]

    def refresh_all(self):
        busy = self.proc is not None
        st = self.step_state()
        marks = {"ok": ("✔", "#1f7a3a"), "todo": ("○", "#9a6a00"), "na": ("–", "#777777")}
        for key, (icon, detail, btn) in self.step_rows.items():
            s, d = st[key]
            m, c = marks[s]
            icon.setText(f"<span style='color:{c};font-size:18px'>{m}</span>")
            detail.setText(d)
            btn.setEnabled(not busy and self.script is not None)
            btn.setText("Redo" if s == "ok" else "Run")
        hosted = self.rb_hosted.isChecked()
        self.key_box.setVisible(hosted)
        if REL and read_env().get("D1_USE_OWN") != "1":
            for w_ in self.build_row_widgets:
                w_.setVisible(False)
        todo = [k for k, (s, _) in st.items() if s == "todo" and (hosted or k not in ("caps", "key"))]
        names = {"tools": "system tools", "folders": "folders", "build": "build the servers", "prepare": "prepare the game files",
                 "network": "network", "config": "emulator settings", "caps": "relay permission", "key": "tester key"}
        self.todo_label.setText("Still to do before Play: " + ", ".join(names[k] for k in todo) + "." if todo else "Everything is set up.")
        self.update_card()
        self.update_chrome(st, busy, todo)
        self.play_btn.setEnabled(not busy and self.script is not None)
        self.stop_btn.setEnabled(busy)
        self.bar.setRange(0, 0 if busy else 1)
        self.update_key_state()
        if self.runs.count() == 0:
            self.refresh_runs()

    def update_chrome(self, st, busy, todo):
        """The status pill, the Setup button's count, the checks count and the footer."""
        hosted = self.rb_hosted.isChecked()
        where = "our servers" if hosted else "This PC"
        if busy:
            text, state = f"Running: {where}", "busy"
        elif todo:
            text, state = "Setup needed", "warn"
        else:
            text, state = f"Ready: {where}", "ok"
        self.status_pill.setText(text)
        self.status_pill.setProperty("state", state)
        self.status_pill.style().unpolish(self.status_pill)
        self.status_pill.style().polish(self.status_pill)
        shown = [k for k in st if k != "key" or hosted]
        passed = sum(1 for k in shown if st[k][0] in ("ok", "na"))
        self.setup_btn.setText(f"Setup  {passed} of {len(shown)}")
        self.checks_pill.setText(f"{passed} of {len(shown)} passed")
        self.foot_servers.setText("Playing on our servers" if hosted else "Playing on This PC")
        self.clock.setText(time.strftime("%H:%M"))

    # ---------------------------------------------------------------- running things
    def enqueue(self, items, on_done=None):
        if not self.script:
            QMessageBox.warning(self, SCRIPT_NAME, f"{SCRIPT_NAME} was not found next to this program.")
            return
        if self.proc is not None:
            QMessageBox.information(self, "Busy", "Something is already running. Stop it first.")
            return
        self.queue = list(items)
        self.on_done = on_done
        self.problem = None
        self.stopping = False
        self.next_step()

    def next_step(self):
        if not self.queue:
            self.proc = None
            self.current_label = ""
            self.ask_cache = None      # the password is not kept once the work is over
            self.refresh_all()
            return
        label, argv = self.queue.pop(0)
        self.current_label = label
        self.output_line = ""
        if label.startswith("Play"):
            self.last_play = (label, argv)
            self.scripts_off = ""
            self.play_run_folder = None
            self.play_output = ""
        self.say(f"\n=== {label} ===")
        self.set_banner(label + "...", "info")
        p = QProcess(self)
        env = QProcessEnvironment.systemEnvironment()
        env.insert("SUDO_ASKPASS", self.helper)
        env.insert("D1_ASKPASS_SOCK", self.sock_path)
        env.remove("D1_PLAYER_NAME")          # a name of the tester's own shell never names the player
        if label.startswith("Play"):          # knobs the project's server serves (a client fix switch): only those the tester did not set
            for k, v in client_knobs_for_start(self.say).items():
                env.insert(k, v)
        if self.drive_anyway:
            env.insert("D1_DRIVE_ANYWAY", self.drive_anyway)
        if self.test_relay and label.startswith("Play: project's servers"):    # the Test server choice: its own address, no request to the site
            env.insert("D1_LAUNCHER_RELAY_URL", self.test_relay)
        if label.startswith("Play"):
            self.play_relay, self.test_relay = self.test_relay, ""     # kept for a "server full" retry of this same Play
        if self.player_name and label.startswith("Play: project's servers"):
            env.insert("D1_PLAYER_NAME", self.player_name)
        env.remove("D1_LAUNCHER_ITEMS_PORT")
        if label.startswith("Play: project's servers"):
            self.hosted_run = ""                  # relay-items.txt of this start's run folder, once it says which one
            if self.hosted_items_port:
                env.insert("D1_LAUNCHER_ITEMS_PORT", str(self.hosted_items_port))
        env.remove("D1_LAUNCHER_MONITOR_HZ")
        if self.screen() is not None:             # "Match my monitor": the monitor this window is on, read at each start
            env.insert("D1_LAUNCHER_MONITOR_HZ", str(round(self.screen().refreshRate())))
        env.insert("PATH", f"{Path.home()}/.cargo/bin:" + env.value("PATH") + ":/usr/sbin:/sbin")
        p.setProcessEnvironment(env)
        p.setWorkingDirectory(str(self.script.parent))
        p.setProcessChannelMode(QProcess.ProcessChannelMode.MergedChannels)
        p.readyReadStandardOutput.connect(self.on_output)
        p.finished.connect(self.on_finished)
        p.errorOccurred.connect(lambda error: self.on_process_error(p, error))
        self.proc = p
        p.start(argv[0], argv[1:])
        self.refresh_all()

    def on_process_error(self, process, error):
        if self.proc is not process:
            return
        self.say(f"process error: {error}")
        if error == QProcess.ProcessError.FailedToStart:
            # QProcess does not emit finished when it cannot start the child.
            message = process.errorString()
            if self.current_label.startswith("Play"):
                self.play_output = (self.play_output + f"Could not start the launcher command: {message}\n")[-65536:]
            self.problem = ("The launcher could not start its command.", "See the startup output for details.")
            self.on_finished(1, None)

    def on_output(self, *, final=False):
        if self.proc is None:
            return
        text = bytes(self.proc.readAllStandardOutput()).decode(errors="replace")
        if self.current_label.startswith("Play"):
            self.play_output = (self.play_output + text)[-65536:]
        combined = self.output_line + text
        lines = combined.splitlines(keepends=True)
        self.output_line = ""
        if not final and lines and not lines[-1].endswith(("\r", "\n")):
            self.output_line = lines.pop()[-65536:]
        for raw_line in lines:
            line = raw_line.rstrip("\r\n")
            if line.startswith("run folder:"):
                self.last_run_folder = line.split(":", 1)[1].strip()
                if self.current_label.startswith("Play"):
                    self.play_run_folder = self.last_run_folder
                if self.current_label.startswith("Play: project's servers"):
                    self.hosted_run = self.last_run_folder
                self.refresh_runs()
            if line.startswith("drive check:") and line.endswith("-> ok"):
                self.drive_anyway = ""            # it passed: a later refusal asks again
            fm = friendly(line)
            if fm:
                self.problem = fm
                if "Waiting and retrying" in fm[1]:
                    self.set_banner(f"{fm[0]} {fm[1]}", "warn")
            if line.startswith("Mission scripts: off"):
                self.scripts_off = "  " + line        # stays beside every later step of this start
            pm = progress_for(line)
            if pm:
                self.set_banner(pm + self.scripts_off, "warn" if self.scripts_off else "info")
            self.say(line)

    def on_finished(self, code, _status):
        self.on_output(final=True)
        self.say(f"--- finished (exit {code})")
        label = self.current_label
        self.proc = None
        if self.stopping:
            self.queue = []
            self.set_banner("Stopped.", "info")
        elif code == 75 and label.startswith("Play") and self.full_retries < 8:
            # d1-linux.sh exits 75 when every place on the project's servers is taken
            self.queue = []
            self.full_retries += 1
            self.set_banner(f"The servers are full or being updated right now. Trying again in 30 seconds (attempt {self.full_retries} of 8)...", "warn")
            item = self.last_play
            QTimer.singleShot(30000, lambda: self.retry_play(item))
        elif code != 0:
            self.queue = []
            full = re.search(r"Drive (.+) is almost full: .* there (for its data|to run)\.", self.problem[1] if self.problem else "")
            if code == 77 and full:                           # check_drives refused; 75, 76, 77 are not failures to report
                self.drive_anyway = f"{self.drive_anyway or ';'}{full[1]}|{full[2]};"
            title, advice = self.problem or (f"\"{label}\" did not finish (exit {code}).",
                                             "Open Help / Diagnostics and copy the bug report.")
            self.set_banner(f"{title} {advice}", "bad")
            self.show_log.setChecked(True)
            if label.startswith("Play") and code not in (75, 76, 77):
                answer = QMessageBox.question(
                    self, "Game session failed", f"{title}\n\n{advice}\n\nReview a report for this failed session?",
                )
                if answer == QMessageBox.StandardButton.Yes:
                    self.report_failed_play(code)
            else:
                QMessageBox.warning(self, "Problem", f"{title}\n\n{advice}")
        elif label.startswith("Play"):
            self.set_banner("The game was closed.", "ok")
        # remember what the steps achieved
        if code == 0 and label == "Emulator settings":
            self.after_config()
        if not self.queue and self.on_done and code == 0:
            cb, self.on_done = self.on_done, None
            cb()
        self.next_step()

    # ---------------------------------------------------------------- the Play card, the What works panel
    def update_card(self):
        self.card_label.setText(CARD_TEXT)
        self.card_label.setVisible(self.session.currentData() == "auto")

    def load_what_works(self):
        sections = read_what_works(read_env().get("D1_SRC", ""))
        self.works_box.setVisible(bool(sections))
        mark = {"works": "✓", "experimental": "!"}
        self.works_view.setHtml("".join(
            f"<p style='color:#c7cede;margin:10px 0 4px 0'><b>{mark.get(h.strip().lower(), '•')}&nbsp; {html.escape(h.upper())}</b></p>"
            "<ul style='margin-top:0'>" + "".join(f"<li style='color:#c7cede;margin-bottom:6px'>{html.escape(t)}</li>" for t in items) + "</ul>"
            for h, items in sections))

    # ---------------------------------------------------------------- the item manager (This PC servers)
    def items_running(self):
        return self.items_proc is not None and self.items_proc.state() != QProcess.ProcessState.NotRunning

    # Our servers: the relay client listens on 127.0.0.1:<port> (the one this launcher chose) when the server offers items, and the start
    # script writes what it said to relay-items.txt in the run folder: exactly the port, none or cannot-bind.
    def hosted_items_state(self):
        """("idle" | "wait" | "ok" | "none" | "cannot", text): the Our servers' item manager for the session that is running now."""
        if not (self.proc is not None and self.current_label.startswith("Play: project's servers") and self.hosted_items_port):
            return "idle", ""
        v = ""
        if self.hosted_run:
            try:
                v = (Path(self.hosted_run) / "relay-items.txt").read_text(errors="replace").strip()[:16]
            except OSError:
                v = ""
        if not v:
            return "wait", ""
        if v == str(self.hosted_items_port):
            return "ok", f"http://127.0.0.1:{self.hosted_items_port}/"
        if v == "cannot-bind":
            return "cannot", ""
        return "none", ""

    def refresh_items_button(self):
        if self.rb_local.isChecked():
            self.items_btn.setEnabled(True)
            self.items_btn.setToolTip("A local page to look at and change what your Guardian carries, while the game runs on This PC servers.")
            return
        st, _ = self.hosted_items_state()
        tips = {"idle": "Press Play on our servers first: the item manager is reached through the running session.",
                "wait": "Waiting for the server to say whether it offers the item manager.",
                "ok": "A local page to look at and change what your Guardian carries on our servers.",
                "none": "Not available on this server yet.",
                "cannot": "The item manager could not start on this PC. Close the game and press Play again."}
        self.items_btn.setEnabled(st == "ok")
        self.items_btn.setToolTip(tips[st])

    def on_items(self):
        if not self.rb_local.isChecked():
            st, url = self.hosted_items_state()         # read again now: a reconnect can have changed the answer
            if st == "ok":
                QDesktopServices.openUrl(QUrl(url))
            else:
                self.refresh_items_button()
                QMessageBox.information(self, "Items", self.items_btn.toolTip())
            return
        if self.items_running():
            QDesktopServices.openUrl(QUrl(self.items_url))
            return
        self.start_items(quiet=False)

    def start_items(self, quiet):
        """Start the This PC item manager. quiet: no message boxes, and the page is not opened (the launcher's "Start the item manager with the launcher")."""
        env = read_env()
        tool = Path(env.get("D1_SRC", "")) / "tools" / "item_manager" / "item_manager.py"
        if self.script is None or not tool.is_file():
            if not quiet:
                QMessageBox.information(self, "Items", "This release has no item manager (tools/item_manager).")
            return
        try:
            r = subprocess.run(self.script_cmd("items-env"), capture_output=True, text=True, timeout=30)
        except (OSError, subprocess.SubprocessError):
            r = None
        if r is None or r.returncode != 0:
            if not quiet:
                QMessageBox.warning(self, "Items", "Could not find where the game's data is. Set your game folder in Setup first.")
            else:
                self.say("items: not started by itself (the game's data was not found; set the game folder in Setup)")
            return
        penv = QProcessEnvironment.systemEnvironment()
        for line in r.stdout.splitlines():
            k, _, v = line.partition("=")
            if re.fullmatch(r"D1_[A-Z_]+", k) and v:
                penv.insert(k, v)
        port = penv.value("D1_ITEM_MANAGER_PORT", "")
        port = int(port) if port.isdigit() and 1024 <= int(port) <= 65535 else ITEMS_PORT
        penv.insert("D1_ITEM_MANAGER_PORT", str(port))
        self.items_url = f"http://127.0.0.1:{port}/"
        p = QProcess(self)
        p.setProcessEnvironment(penv)
        p.setProcessChannelMode(QProcess.ProcessChannelMode.MergedChannels)
        p.readyReadStandardOutput.connect(self.items_output)
        p.finished.connect(self.on_items_finished)
        self.items_proc = p
        self.items_ticks = 0
        self.items_quiet = quiet
        # the tool opens a browser itself unless told not to: the launcher opens the page once it answers
        p.start(sys.executable, ["-I", str(tool), "--no-browser"])
        self.say("items: starting the item manager (the first start downloads the item names)")
        if not quiet:
            self.set_banner("Starting the item manager... (the first start downloads the item names)", "info")
        self.items_timer.start(500)

    def items_output(self):
        for line in bytes(self.items_proc.readAllStandardOutput()).decode("utf-8", "replace").splitlines():
            if line.strip():
                self.say("items: " + scrub(line.strip()))

    def items_tick(self):
        if not self.items_running():
            self.items_timer.stop()
            return
        self.items_ticks += 1
        port = int(self.items_url.rsplit(":", 1)[1].strip("/"))
        try:
            socket.create_connection(("127.0.0.1", port), 0.3).close()
        except OSError:
            if self.items_ticks > 360:          # three minutes: a first start downloads names
                self.items_timer.stop()
                self.set_banner("The item manager is taking long. See the log for what it says.", "warn")
            return
        self.items_timer.stop()
        if getattr(self, "items_quiet", False):
            self.say("items: the item manager is up (started by itself, Settings)")
            return
        QDesktopServices.openUrl(QUrl(self.items_url))
        self.set_banner("Item manager opened in your browser. It ends when this launcher closes.", "ok")

    def on_items_finished(self, code, _status):
        if self.items_timer.isActive():
            self.items_timer.stop()
            self.set_banner("The item manager stopped (exit %d). See the log." % code, "bad")
        self.say(f"items: the item manager ended (exit {code})")

    def stop_items(self):
        self.items_timer.stop()
        if self.items_running():
            self.items_proc.terminate()
            if not self.items_proc.waitForFinished(3000):
                self.items_proc.kill()

    # ---------------------------------------------------------------- the Guardian name
    def update_guardian_label(self):
        a = read_account_cache()
        self.guardian_label.setText(f"Guardian name: {a['name']}" if a else
                                    "Not set yet: you are asked at your next Play on the project's servers.")

    def set_account(self, acct):
        self.player_name = acct["name"]
        write_account_cache(acct)
        self.say(f"account set ({acct['account']})")          # the id only, never the name
        self.update_guardian_label()

    def check_account(self, session):
        """Before a Play on the project's servers: ask for the account (a worker thread), then start_play."""
        key = read_key()
        self.set_banner("Checking your Guardian name...", "info")
        self.play_btn.setEnabled(False)
        th = AccountThread(self, "GET", key)
        def answered(ans):
            if read_key() == key:
                self.on_account(ans, session)
                return
            self.play_btn.setEnabled(self.proc is None and self.script is not None)       # another key was saved meanwhile
            self.set_banner("Your tester key has changed. Press Play again.", "warn")
        th.done.connect(answered)
        self.acct_thread = th
        th.start()

    def on_account(self, ans, session):
        self.play_btn.setEnabled(self.proc is None and self.script is not None)
        r = ans["result"]
        if r == "ok":
            self.set_account(ans["account"])
            self.start_play(True, session)
        elif r == "no_account":
            dlg = AccountDialog(self, True)
            if dlg.exec() == QDialog.DialogCode.Accepted and dlg.account:
                self.set_account(dlg.account)
                self.start_play(True, session)
            else:
                self.set_banner("No Play: your Guardian has no name yet.", "warn")
        elif r == "key_refused":
            self.set_banner("The servers did not accept your tester key.", "bad")
            QMessageBox.warning(self, "Your key was not accepted", KEY_REFUSED_TEXT)
            self.tabs.setCurrentIndex(1)
        elif not read_account_cache():
            # the first Play needs the name the servers have for you: no name, no game. Retry asks again.
            self.say("account not known on a first run: the Play stops here")
            box = QMessageBox(self)
            box.setIcon(QMessageBox.Icon.Warning)
            box.setWindowTitle("Can't check your Guardian name")
            box.setText(failed_text(ans) + "\n\nYour first Play needs the name our servers have for you, so the game does not start without it.")
            box.setStandardButtons(QMessageBox.StandardButton.Retry | QMessageBox.StandardButton.Cancel)
            if box.exec() == QMessageBox.StandardButton.Retry:
                self.check_account(session)
            else:
                self.set_banner("No Play: your Guardian name could not be checked.", "warn")
        else:
            self.say("account could not be checked: playing as D1Guardian this time")
            self.start_play(True, session)

    def on_rename(self):
        key = read_key()
        if not key:
            QMessageBox.information(self, "Guardian name", "Add your tester key first (Settings, Tester key).")
            return
        self.set_banner("Asking the servers...", "info")
        th = AccountThread(self, "GET", key)
        th.done.connect(self.on_rename_answer)
        self.acct_thread = th
        th.start()

    def on_rename_answer(self, ans):
        r = ans["result"]
        if r in ("ok", "no_account"):
            dlg = AccountDialog(self, r == "no_account", ans["account"]["name"] if r == "ok" else "")
            if dlg.exec() == QDialog.DialogCode.Accepted and dlg.account:
                self.set_account(dlg.account)
                self.set_banner("Guardian name saved.", "ok")
                return
        elif r == "key_refused":
            QMessageBox.warning(self, "Your key was not accepted", KEY_REFUSED_TEXT)
        else:
            QMessageBox.warning(self, "Guardian name", failed_text(ans))
        self.set_banner("Ready.", "ok")

    def fill_guardian_choice(self):
        """The Guardians that can start over: the Test server's only with a tester key."""
        keep = self.guardian_choice.currentData()
        self.guardian_choice.clear()
        for server, name in (("this-pc", "This PC"), ("ours", "Our servers"), ("test", "Test server")):
            if server != "test" or read_key():
                self.guardian_choice.addItem(name, server)
        self.guardian_choice.setCurrentIndex(max(0, self.guardian_choice.findData(keep)))

    def on_start_over(self):
        server = self.guardian_choice.currentData()
        if server == "this-pc":
            self.on_start_over_local()
            return
        title = f"Start over on {GUARDIAN_SERVERS[server]}"
        why = self.reset_blocked()
        if why:
            QMessageBox.information(self, title, why)
            return
        yes, no = QMessageBox.StandardButton.Yes, QMessageBox.StandardButton.No
        if QMessageBox.question(self, title + "?", hosted_start_over_ask(server), yes | no, no) != yes:      # Enter keeps the Guardian
            return

        def done(notice, error):
            if error:
                QMessageBox.warning(self, title, error)
            else:
                self.set_banner(notice, "ok")
        self.start_over_hosted(server, done)

    def on_start_over_local(self):
        """The Settings window's button: the same steps as the Servers page (ui_start_over), with its question in a message box."""
        title = "Start over on This PC"
        store, why, bad = start_over_store(self)
        if store is None:
            (QMessageBox.warning if bad else QMessageBox.information)(self, title, why)
            return
        yes, no = QMessageBox.StandardButton.Yes, QMessageBox.StandardButton.No
        if QMessageBox.question(self, title + "?", START_OVER_ASK, yes | no, no) != yes:          # Enter keeps the Guardian, as on the page
            return
        done, why = put_guardian_aside(store)
        if not done:
            QMessageBox.warning(self, title, why)
            return
        self.say(f"This PC Guardian set aside: {done.name}")
        self.set_banner(start_over_done(done), "ok")

    def retry_play(self, item):
        if self.proc is None and not self.stopping and self.full_retries and not self.queue:
            self.test_relay = self.play_relay
            self.enqueue([item])

    def after_config(self):
        env = read_env()
        write_state(env, config_done=int(time.time()), size=size_key(env))

    # ---------------------------------------------------------------- step actions
    def act_tools(self):
        miss = missing_tools("run", self.lite())
        if not miss:
            QMessageBox.information(self, "System tools", "All the small tools are installed.")
            return
        if not self.mgr:
            QMessageBox.warning(self, "System tools", "Install these with your package manager: " + ", ".join(miss))
            return
        pk = packages_for(miss, self.mgr)
        if QMessageBox.question(self, "System tools", f"Install {', '.join(pk)}? You will be asked for your password.") == QMessageBox.StandardButton.Yes:
            self.enqueue([("Install system tools", install_command(pk, self.mgr))])

    def act_folders(self):
        self.tabs.setCurrentIndex(1)
        self.choose_game()

    def act_key(self):
        self.tabs.setCurrentIndex(1)
        (self.play_key if self.key_box.isVisible() else self.key_edit).setFocus()

    def act_build(self):
        bm = missing_tools("build")
        items = []
        if bm:
            if not self.mgr:
                QMessageBox.warning(self, "Build", "Install these first: " + ", ".join(bm) + " (Rust's cargo, protobuf compiler, libatomic).")
                return
            items.append(("Install build tools", install_command(packages_for(bm, self.mgr), self.mgr)))
        items.append(self.build_item())
        self.enqueue(items)

    def build_item(self):
        """cargo build in the source's server folder (d1-linux.sh builds nothing itself)."""
        src = read_env().get("D1_SRC", "")
        return ("Build the servers", ["env", "RUSTFLAGS=-C link-arg=-latomic", "cargo", "build", "--release",
                                      "--manifest-path", str(Path(src) / "ps4" / "d1-server" / "Cargo.toml")])

    def act_prepare(self):
        if not self.folders_ok():
            self.act_folders()
            self.set_banner("Choose your game folder first.", "warn")
            return
        hosted = self.rb_hosted.isChecked()
        self.enqueue([("Prepare the game files", self.script_cmd("prepare", "hosted") if hosted else self.script_cmd("prepare"))])

    def act_network(self):
        self.enqueue([("Network", self.script_cmd("net-up"))])

    def act_config(self):
        self.enqueue([("Emulator settings", self.script_cmd("config"))])

    def act_caps(self):
        self.enqueue([("Ports 80 and 443", self.script_cmd("net-up", "ports"))])

    def plan(self, hosted):
        """The steps that are missing, in order, as (label, argv). Folders and the key need the user: not planned."""
        env = read_env()
        src = env.get("D1_SRC", "")
        st = self.step_state()
        items = []
        miss = missing_tools("run", self.lite())
        if miss and self.mgr:
            items.append(("Install system tools", install_command(packages_for(miss, self.mgr), self.mgr)))
        if st["build"][0] == "todo":
            bm = missing_tools("build")
            if bm and self.mgr:
                items.append(("Install build tools", install_command(packages_for(bm, self.mgr), self.mgr)))
            items.append(self.build_item())
        if st["prepare"][0] == "todo":
            items.append(("Prepare the game files", self.script_cmd("prepare", "hosted") if hosted else self.script_cmd("prepare")))
        if st["network"][0] == "todo":
            items.append(("Network", self.script_cmd("net-up")))   # also opens the low ports; 'na' (contained emulator, project's servers) is skipped
        elif st["caps"][0] == "todo":
            items.append(("Ports 80 and 443", self.script_cmd("net-up", "ports")))
        if st["config"][0] == "todo":
            items.append(("Emulator settings", self.script_cmd("config")))
        return items

    def blockers(self, hosted):
        out = []
        env = read_env()
        if not check_game(env.get("D1_GAME", "")):
            out.append("Choose your game folder (Setup page, Browse).")
        elif version_problem(env, hosted):
            out.append(version_problem(env, hosted))
        elif not check_update(env.get("D1_UPDATE", ""), env.get("D1_GAME", "")):
            out.append("The update folder on the Settings tab was not found. Fix it or leave it blank.")
        elif not self.folders_ok():
            out.append("The source or emulator folder is wrong: see the Settings tab.")
        if hosted and not key_saved():
            out.append("Paste your tester key on the Setup page and press Save key.")
        return out

    def on_setup_all(self):
        hosted = self.rb_hosted.isChecked()
        bl = self.blockers(hosted)
        if bl:
            QMessageBox.information(self, "Before we start", "\n".join(bl))
            self.tabs.setCurrentIndex(1)
            return
        items = self.plan(True)
        if not items:
            QMessageBox.information(self, "Setup", "Everything is already set up.")
            return
        if QMessageBox.question(self, "Set up everything", "This will run:\n\n  " + "\n  ".join(l for l, _ in items)
                                + "\n\nYou may be asked for your password. Continue?") == QMessageBox.StandardButton.Yes:
            self.enqueue(items)

    # ---------------------------------------------------------------- Play and Stop
    def on_play(self, _checked=False, shared=None):
        hosted = self.rb_hosted.isChecked()
        session = self.session.currentData()
        self.qs.setValue("servers", "hosted" if hosted else "local")
        self.qs.setValue("play_start", session)
        if session == "auto":
            session = "orbit"          # where a new Guardian starts is up to the game and the servers
        if shared and hosted:
            session = shared
        bl = self.blockers(hosted)
        if bl:
            QMessageBox.information(self, "Before we start", "\n".join(bl))
            self.tabs.setCurrentIndex(1)
            return
        self.player_name = ""
        self.activity = 0
        if hosted and read_key():
            self.check_account(session)           # who is this? then start_play
        else:
            self.start_play(hosted, session)

    def start_play(self, hosted, session):
        self.full_retries = 0
        session = play_session(session, hosted, self.ui_mode in bridge.TEST_MODES)
        activity = self.activity if hosted and session == "mission1" else 0
        # the item manager on our servers (the relay client's --items-port); a shared set of testers has none
        self.hosted_items_port = free_local_port() if hosted and session != "test-together" else 0
        self.hosted_run = ""
        items = self.plan(hosted)
        if items:
            if QMessageBox.question(self, "One-time setup", "Some setup is still needed before the game can start:\n\n  "
                                    + "\n  ".join(l for l, _ in items) + "\n\nDo it now, then start the game? "
                                    "You may be asked for your password.") != QMessageBox.StandardButton.Yes:
                return
        items.insert(0, ("Free space check", self.script_cmd("pre-start")))     # before the one-time setup steps
        if hosted and activity:
            items.append((f"Play: project's servers, {session} activity {activity}", self.script_cmd("hosted", session, str(activity))))
        elif hosted:
            items.append((f"Play: project's servers, {session}", self.script_cmd("hosted", session)))
        else:
            items.append((f"Play: local servers, {session}", self.script_cmd("run", session)))
        self.enqueue(items)

    def on_stop(self):
        if self.proc is None:
            return
        self.queue = []
        self.stopping = True
        self.set_banner("Stopping...", "info")
        self.say("--- stopping (this closes the game and the servers)")
        self.proc.terminate()   # the script's trap stops everything it started
        QTimer.singleShot(15000, lambda: self.proc is not None and self.proc.kill())

    # ---------------------------------------------------------------- diagnostics tab
    def runs_dir(self):
        return data_dir() / "runs"

    def run_dirs(self):
        """The run folders (a UTC stamp, -hosted for the project's servers), newest first: not content-cache and other folders."""
        d = self.runs_dir()
        if not d.is_dir():
            return []
        return sorted((x for x in d.iterdir() if x.is_dir() and re.fullmatch(r"[0-9]{8}-[0-9]{6}(-hosted)?", x.name)), reverse=True)

    def refresh_runs(self):
        self.runs.clear()
        d = self.runs_dir()
        if d.is_dir():
            for p in self.run_dirs()[:30]:
                kind = "project's servers" if p.name.endswith("-hosted") else "local servers"
                self.runs.addItem(f"{p.name}   ({kind})")
                self.runs.item(self.runs.count() - 1).setData(Qt.ItemDataRole.UserRole, str(p))

    def selected_run(self):
        it = self.runs.currentItem() or (self.runs.item(0) if self.runs.count() else None)
        return it.data(Qt.ItemDataRole.UserRole) if it else None

    # ---------------------------------------------------------------- updates and sending a report
    def updates_allowed(self):
        return REL is not None and read_env().get("D1_USE_OWN") != "1"

    def start_background_work(self):
        """At start: undo a cut-off update, remove old update leftovers, look for a newer release, send reports kept earlier."""
        if self.updates_allowed():
            try:
                undone = recover_interrupted(REL)
                if undone:
                    self.set_banner(f"An update to {undone} was cut off. Your files were put back as they were.", "warn")
                clean_update_folder(REL, installed_version())
            except OSError:
                pass
            if not update_check_disabled():
                QTimer.singleShot(2500, lambda: self.check_for_update(False))
                self.stage_timer.start(background_interval_seconds() * 1000)   # while the launcher runs, the next release is staged
        if PENDING_DIR.is_dir() and any(PENDING_DIR.glob("*.json")):
            QTimer.singleShot(6000, self.retry_pending_reports)

    def stage_in_background(self):
        """Every BACKGROUND_CHECK_MINUTES: stage a newer release (download, check, unpack) for the next start. Nothing in the install changes."""
        self.stage_timer.start(background_interval_seconds() * 1000)       # the next look, at a new random time
        if update_check_disabled() or not self.updates_allowed():
            return
        if self.stage_thread is not None and self.stage_thread.isRunning():
            return
        self.stage_thread = StageThread(self)
        self.stage_thread.done.connect(self.on_staged)
        self.stage_thread.start()

    def on_staged(self, tag, error):
        if tag:
            self.say(f"update: {tag} ready: applies next time you start")
            self.set_banner(f"Update {tag} ready: applies next time you start.", "info")
        elif error:
            self.say(f"update: background staging failed: {error}")

    def check_for_update(self, manual):
        if self.update_check_thread is not None and self.update_check_thread.isRunning():
            return
        self.update_manual = manual
        self.update_check_thread = UpdateCheckThread(self)
        self.update_check_thread.done.connect(self.on_update_checked)
        self.update_check_thread.start()

    def on_update_checked(self, info, installed, error):
        manual = self.update_manual
        if hasattr(self, "check_update_btn"):
            self.check_update_btn.setEnabled(True)
        if info is not None:
            self.update_info = info
            self.update_btn.setText("Update to " + version_text(info["version"]))
            self.update_btn.show()
            if self.web is not None and self.proc is None and self.items_proc is None and not self.ui_update:
                self.ui_update_start(info)
            return
        self.update_info = None
        self.update_btn.hide()
        if manual:
            if error:
                QMessageBox.information(self, "Check for updates", "The check did not work: " + error + ".")
            else:
                QMessageBox.information(self, "Check for updates", f"You have the newest release ({version_text(installed)}).")

    def on_check_update(self):
        if not self.updates_allowed():
            QMessageBox.information(self, "Check for updates", "This is not a release folder (or it uses your own source and emulator), so the launcher does not update it.")
            return
        self.check_update_btn.setEnabled(False)
        self.check_for_update(True)

    def on_update(self):
        info = self.update_info
        if info is None:
            return
        if self.proc is not None or self.items_proc is not None:
            QMessageBox.information(self, "Update", "Stop the game and the item manager first, then update.")
            return
        size = f"about {info['zip_size'] / 1e6:.0f} MB" if info["zip_size"] else "a large file"
        if QMessageBox.question(self, "Update", f"Update Project Tiger from {version_text(installed_version() or (0, 0, 0))} to {version_text(info['version'])}?\n\n"
                                f"The launcher downloads the {PLAT} release ({size}), checks it, and replaces the release's own files. "
                                "Your settings, your tester key and your game folder are kept. The launcher then restarts.") != QMessageBox.StandardButton.Yes:
            return
        dlg = UpdateDialog(self, info, REL)
        dlg.exec()
        if not dlg.ok:
            if dlg.error and dlg.error != "cancelled":
                QMessageBox.warning(self, "Update failed", dlg.error[0].upper() + dlg.error[1:] + ".\n\nNothing was changed. You can try again, or download the release by hand.")
            return
        QMessageBox.information(self, "Updated", f"Updated to {version_text(info['version'])}. The launcher restarts now.")
        self.restart_launcher()

    def restart_launcher(self):
        script = str(HERE / "d1-launcher.py")
        self.stop_items()
        self.qs.setValue("geometry", self.saveGeometry())
        self.qs.sync()
        QProcess.startDetached(sys.executable, [script], str(REL))
        QApplication.quit()

    def retry_pending_reports(self):
        if self.pending_thread is not None and self.pending_thread.isRunning():
            return
        self.pending_thread = PendingThread(self)
        self.pending_thread.done.connect(self.on_pending_done)
        self.pending_thread.start()

    def on_pending_done(self, sent, gave_up):
        if sent:
            ids = ", ".join(i for i in sent if i)
            self.set_banner("A report you kept earlier was sent" + (f" (id {ids})." if ids else "."), "ok")
        elif gave_up:
            self.set_banner("A report you kept earlier could not be sent and was deleted.", "warn")

    def on_send_report(self):
        run = self.selected_run() if hasattr(self, "runs") and self.runs.count() else None
        runs = self.run_dirs()
        run = run or (self.last_run_folder if self.last_run_folder in [str(r) for r in runs] else None)
        # The last Play's own output (the start script's lines) goes with a report of that run: a start that stops before the
        # emulator writes any log leaves nothing else that says why.
        mine = bool(self.play_output) and (run is None or str(run) == str(getattr(self, "play_run_folder", "") or ""))
        dlg = SendReportDialog(self, runs, run, launcher_log=self.play_output if mine else "")
        dlg.exec()

    def report_failed_play(self, code):
        # The process may have failed before it created a run folder.
        runs = [run for run in self.run_dirs() if str(run) == self.play_run_folder]
        run = runs[0] if runs else None
        SendReportDialog(
            self, runs, run, description=f"The game session ended with exit code {code}.", launcher_log=self.play_output,
        ).exec()

    def copy_report(self):
        run = self.selected_run()
        text = build_report(run, read_env())
        QGuiApplication.clipboard().setText(text)
        if run:
            try:
                (Path(run) / "bug-report.txt").write_text(text)
            except OSError:
                pass
        QMessageBox.information(self, "Bug report", "The report is on your clipboard. Paste it into a message to the project.\n"
                                "Keys, server addresses and your home folder name have been removed.")

    def open_selected_run(self):
        run = self.selected_run() or self.last_run_folder
        if run and Path(run).is_dir():
            QDesktopServices.openUrl(QUrl.fromLocalFile(run))

    def cleanup_runs(self):
        d = self.runs_dir()
        if not d.is_dir():
            return
        old = self.run_dirs()[5:]
        if not old:
            QMessageBox.information(self, "Clean up", "Nothing to delete.")
            return
        size = sum(f.stat().st_size for o in old for f in o.rglob("*") if f.is_file())
        if QMessageBox.question(self, "Clean up", f"Delete {len(old)} older run folders ({size // 1_000_000} MB)?") == QMessageBox.StandardButton.Yes:
            for o in old:
                shutil.rmtree(o, ignore_errors=True)
            self.refresh_runs()

    def add_desktop_entry(self):
        d = Path.home() / ".local" / "share" / "applications"
        d.mkdir(parents=True, exist_ok=True)
        entry = d / "project-tiger.desktop"
        entry.write_text("[Desktop Entry]\nType=Application\nName=Project Tiger\nComment=Destiny 1 launcher\n"
                         f"Exec={shlex.quote(sys.executable)} {shlex.quote(str(Path(__file__).resolve()))}\n"
                         f"Icon={mark_file() or 'applications-games'}\nTerminal=false\nCategories=Game;\n")
        old = d / "d1-reimagined.desktop"      # the name before the rename: removed when it is this launcher's
        if old.is_file() and Path(__file__).name in old.read_text(errors="replace"):
            old.unlink()
        QMessageBox.information(self, "Application menu", f"Added. It may take a moment to show up in the menu.\n{entry}")

    # ---------------------------------------------------------------- the sudo password dialog
    def on_ask(self):
        conn = self.server.nextPendingConnection()
        conn.waitForReadyRead(2000)
        pid, _, prompt = bytes(conn.readAll()).decode(errors="replace").strip().partition("\t")
        prompt = prompt or "Password:"
        if self.ask_cache is not None and pid == self.ask_pid:
            self.ask_cache = None       # the same sudo asks again: the password was wrong
        if self.ask_cache is None:
            pw, ok = QInputDialog.getText(self, "Administrator password", prompt, QLineEdit.EchoMode.Password)
            self.ask_cache = pw if ok else None
        self.ask_pid = pid
        conn.write(((self.ask_cache or "") + "\n").encode())
        conn.flush()
        conn.disconnectFromServer()

    def closeEvent(self, event):
        if self.proc is not None:
            if QMessageBox.question(self, "Quit", "The game and servers are running. Stop them and quit?") != QMessageBox.StandardButton.Yes:
                event.ignore()
                return
            self.queue = []
            self.stopping = True
            self.proc.terminate()
            self.proc.waitForFinished(15000)
        self.stop_items()
        self.stop_sandbox()
        if self.acct_thread is not None:
            self.acct_thread.wait(3000)
        if self.mission_status_thread is not None:
            self.mission_status_thread.closed = True
        if self.stage_thread is not None:
            self.stage_thread.stop = True
        for t in (self.update_check_thread, self.pending_thread, self.stage_thread, *self.calls):
            if t is not None:           # self.calls: the page's worker calls (the language scan, friends); a thread still running when the window is destroyed is a Qt warning
                t.wait(3000)
        self.qs.setValue("geometry", self.saveGeometry())
        self.ask_cache = None
        try:
            for f in self.tmp.iterdir():
                f.unlink()
            self.tmp.rmdir()
        except OSError:
            pass
        event.accept()


def mark_file():
    """The project's emblem (branding/mark-512.png), or None when this copy lacks it."""
    return next((p for p in (Path(bridge.find_dist(HERE) or HERE) / "assets" / "mark.png", HERE.parent / "branding" / "mark-512.png") if p.is_file()), None)


def main():
    if apply_staged_at_start():                         # an update the last run downloaded: swapped in before the window, no prompt
        os.chdir(REL)
        os.execv(sys.executable, [sys.executable, str(HERE / "d1-launcher.py"), *sys.argv[1:]])
    app = QApplication(sys.argv)
    mark = mark_file()
    if mark:
        app.setWindowIcon(QIcon(str(mark)))
    w = Launcher()
    w.show()
    if os.environ.get("D1_LAUNCHER_SELFTEST") == "1":      # exit 0 on ui/ready, 1 if the page never gets there
        if w.web is None:
            print("launcher selftest: no web UI: " + w.web_note, flush=True)
            sys.exit(1)
        QTimer.singleShot(60000, lambda: (print("launcher selftest: no ui/ready in 60 s", flush=True), os._exit(1)))
    sys.exit(app.exec())


if __name__ == "__main__":
    main()

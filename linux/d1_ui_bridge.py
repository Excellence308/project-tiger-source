# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Windows launcher's web UI on Linux and macOS: the bridge without any Qt.

tools/launcher/ui is the same React build the Windows launcher shows in WebView2. This module is the host side of its typed bridge
(tools/launcher/ui/src/bridge/messages.ts; the C++ twin is tools/launcher/src/ui_bridge.cpp): it checks the actions the page sends,
builds the messages the host sends back, and serves the built files over loopback. d1-launcher.py wires it to a QWebEngineView.
Nothing here holds the tester key or the relay address: text that looks like either is replaced before it leaves the host.
"""
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import threading
import time
import unicodedata
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

# ClientAction type -> the Launcher method that handles it (the test reads messages.ts and fails on a type that is not here)
HANDLERS = {
    "ui/ready": "ui_ready",
    "update/retry": "ui_update_retry",
    "home/play": "ui_home_play",
    "home/open": "ui_home_open",
    "settings/set-language": "ui_set_language",
    "settings/get-display": "ui_get_display",
    "settings/save-display": "ui_save_display",
    "settings/get-controls": "ui_get_controls",
    "settings/save-controls": "ui_save_controls",
    "settings/get-game": "ui_get_game",
    "settings/save-game": "ui_save_game",
    "settings/get-keys": "ui_get_keys",
    "settings/save-keys": "ui_save_keys",
    "settings/get-servers": "ui_get_servers",
    "settings/set-servers": "ui_set_servers",
    "settings/rename-guardian": "ui_rename_guardian",
    "settings/sign-in": "ui_sign_in",
    "settings/start-over": "ui_start_over",
    "tools/teleport": "ui_tools_teleport",
    "tools/open-items": "ui_tools_open_items",
    "tools/open-tim": "ui_tools_open_tim",
    "tools/open-sandbox": "ui_tools_open_sandbox",
    "friends/action": "ui_friends_action",
    "clan/action": "ui_clan_action",
    "window/close": "ui_window_close",
    "open/external": "ui_open_external",
}
MODES = ("ours", "this-pc")      # each has a Guardian of its own, which "Start over" can set aside
SESSIONS = ("orbit", "mission1")      # where This PC can start
FRIEND_OPS = ("refresh", "request", "accept", "decline", "remove")
CLAN_OPS = ("refresh", "create", "join", "leave", "invite", "kick", "open", "close")
EXTERNAL = ("discord", "logs-folder", "data-folder")
HOME_TARGETS = ("settings", "setup", "report-send", "report-save", "activities", "known-issues")      # "activities" is test-only
LANGUAGES = (0, 1, 2, 3, 4, 5, 17)      # PS4 system language ids Destiny 1 shipped (emulator General console_language); 1 = English
# The game language ids (above) by the locale code in a package's header (u16 little-endian at +0x22): the game's own seven, from the
# estate (ps4/d1-server/crates/d1-pkg/src/manifest.rs LANGUAGES: en fr it de sp jpn pt). Locale 0 is language-independent.
PACKAGE_LOCALES = {1: 1, 2: 2, 3: 5, 4: 4, 5: 3, 6: 0, 7: 17}
INFO_MAX = 16 * 1024
PLAYERS_PATH, ROTATION_PATH, FRIENDS_URL, CLANS_URL = "/api/players-online", "/api/rotation", "https://d1reimagined.com/api/friends", "https://d1reimagined.com/api/clans"
NOTICE_PATH = "/api/notice"


def clean_text(raw):
    s = "".join(" " if c in "\t\n\r\xa0" else c for c in str(raw))
    s = "".join(c for c in s if unicodedata.category(c) not in ("Cc", "Cf", "Cs", "Co", "Cn"))
    return " ".join(s.split())[:300]


def sanitize(raw):
    """Cleaned text; "[redacted]" when it carries a relay address or a tester key (the secret boundary: they never reach the page)."""
    s = clean_text(raw)
    return "[redacted]" if "wss://" in s.lower() or "d1t_" in s.lower() else s


def name_ok(name):
    return isinstance(name, str) and re.fullmatch(r"[A-Za-z0-9_-]{3,16}", name) is not None


def parse_action(text):
    """(action, "") for a valid ClientAction in JSON `text`, else (None, why): the same checks as parseClientAction in ui_bridge.cpp."""
    try:
        a = json.loads(text)
    except (TypeError, ValueError):
        return None, "action must be JSON"
    if not isinstance(a, dict) or not isinstance(a.get("type"), str):
        return None, "missing string field: type"
    kind, p = a["type"], a.get("payload")
    p = p if isinstance(p, dict) else {}
    if kind not in HANDLERS:
        return None, "unknown action type: " + kind
    if kind == "open/external" and p.get("target") not in EXTERNAL:
        return None, "unknown external target"
    if kind == "home/open" and p.get("target") not in HOME_TARGETS:
        return None, "unknown home target"
    if kind == "home/play":
        if p.get("mode") not in MODES:
            return None, "home/play requires payload.mode of ours or this-pc"
        if "session" in p and (p["mode"] != "this-pc" or p["session"] not in SESSIONS):
            return None, "unknown session"
    if kind == "settings/set-language" and (isinstance(p.get("id"), bool) or p.get("id") not in LANGUAGES):
        return None, "settings/set-language requires a payload.id of a shipped language"
    if kind == "settings/save-display" and display_problem(p):
        return None, display_problem(p)
    if kind == "settings/save-controls" and controls_problem(p):
        return None, controls_problem(p)
    if kind == "settings/save-game" and not all(isinstance(p.get(k), bool) for k in GAME_KEYS):
        return None, "settings/save-game requires every Game setting"
    if kind == "settings/save-keys" and not (isinstance(p.get("keys"), dict) and all(isinstance(p["keys"].get(a[0]), str) and key_ok(a, p["keys"][a[0]]) for a in KEY_ACTIONS)):
        return None, "settings/save-keys requires a key that can be bound for every action"
    if kind == "settings/set-servers" and p.get("servers") not in ("hosted", "local"):
        return None, "settings/set-servers requires payload.servers of hosted or local"
    if kind == "settings/start-over" and p.get("confirmed") is not True:
        return None, "settings/start-over requires payload.confirmed"
    if kind == "settings/start-over" and p.get("server") not in MODES:
        return None, "settings/start-over requires payload.server, one of the Guardians"
    if kind == "settings/rename-guardian" and not name_ok(p.get("name")):
        return None, "settings/rename-guardian requires a valid payload.name"
    if kind == "tools/teleport" and not isinstance(p.get("enabled"), bool):
        return None, "tools/teleport requires payload.enabled"
    if kind == "friends/action":
        if p.get("op") not in FRIEND_OPS:
            return None, "unknown friends op"
        if p["op"] != "refresh" and not name_ok(p.get("name")):
            return None, "friends/action requires a valid payload.name"
    if kind == "clan/action":
        if p.get("op") not in CLAN_OPS:
            return None, "unknown clan op"
        if any(not isinstance(p.get(k, ""), str) or len(p.get(k, "")) > most for k, most in (("name", 26), ("tag", 4))):
            return None, "clan/action has a bad name or tag"
    return {**p, "type": kind}, ""


FULLSCREEN = ("", "off", "borderless", "exclusive")
# What a start script does not apply yet (the page leaves the choice out).
DISPLAY_UNSUPPORTED = {"linux": (), "macos": ()}
FPS_MONITOR = -2        # "Match my monitor": D1_FPS=monitor in the settings file (kFpsMatchMonitor on Windows)


def display_problem(p):
    """Why a settings/save-display payload cannot be used, "" when it can: displayFromJson in ui_bridge.cpp."""
    whole = all(isinstance(p.get(k), int) and not isinstance(p.get(k), bool) for k in ("width", "height", "fps", "guard", "floorFps"))
    if not whole or not isinstance(p.get("fullscreen"), str) or not all(isinstance(p.get(k), bool) for k in ("showFps", "fps60")):
        return "settings/save-display requires every Display setting"
    if not 640 <= p["width"] <= 7680 or not 360 <= p["height"] <= 4320:
        return "the render size is out of range"
    if p["fullscreen"] not in FULLSCREEN:
        return "unknown window mode"
    if p["fps"] not in (FPS_MONITOR, -1, 0) and not 10 <= p["fps"] <= 1000:
        return "the frame rate is out of range"
    if p["guard"] not in (0, 1, 2):
        return "unknown keep game speed choice"
    if p["floorFps"] != 0 and not 10 <= p["floorFps"] <= 60:
        return "the lowest frame rate is out of range"
    return ""


def display_from_env(env):
    """The Display settings of a settings file ({KEY: value}) as the page takes them; a value that cannot be used reads as the default."""
    def whole(key, lo, hi, default):
        v = env.get(key, "")
        return int(v) if re.fullmatch(r"[0-9]{1,5}", v) and lo <= int(v) <= hi else default
    fps = FPS_MONITOR if env.get("D1_FPS") == "monitor" else whole("D1_FPS", 0, 1000, -1)
    mode = env.get("D1_FULLSCREEN", "")
    return {"width": whole("D1_LAUNCHER_WIDTH", 640, 7680, 1920), "height": whole("D1_LAUNCHER_HEIGHT", 360, 4320, 1080),
            "fullscreen": mode if mode in FULLSCREEN else "", "fps": fps if fps in (FPS_MONITOR, -1, 0) or fps >= 10 else -1,
            "guard": whole("D1_FPS_FAST_GUARD", 1, 2, 0), "floorFps": whole("D1_FPS_FLOOR", 10, 60, 0),
            "showFps": env.get("D1_OVERLAY", "") not in ("", "0"), "fps60": env.get("D1_LAUNCHER_FPS60", "") not in ("", "0")}


def display_to_env(p):
    """The settings file lines for a checked settings/save-display payload; "" removes the line. The Display keys only."""
    size = (p["width"], p["height"]) != (1920, 1080)        # 1920x1080 is the default: no line
    return {"D1_LAUNCHER_WIDTH": str(p["width"]) if size else "", "D1_LAUNCHER_HEIGHT": str(p["height"]) if size else "",
            "D1_FULLSCREEN": p["fullscreen"], "D1_FPS": "" if p["fps"] == -1 else "monitor" if p["fps"] == FPS_MONITOR else str(p["fps"]),
            "D1_FPS_FAST_GUARD": str(p["guard"]) if p["guard"] else "", "D1_FPS_FLOOR": str(p["floorFps"]) if p["guard"] and p["floorFps"] else "",
            "D1_OVERLAY": "1" if p["showFps"] else "", "D1_LAUNCHER_FPS60": "1" if p["fps60"] else ""}


GAME_KEYS = ("discord", "direct", "native", "towerNpcs", "noIdleKick", "ascendToLight", "startItems")


def sensitivity_ok(v):
    """A sensitivity as the page sends and shows it: "" or a plain decimal number above 0 and up to 100 (plainSensitivity in ui_bridge.cpp)."""
    return isinstance(v, str) and (v == "" or (len(v) <= 12 and re.fullmatch(r"[0-9]+\.?[0-9]*|\.[0-9]+", v) is not None and 0 < float(v) <= 100))


def controls_problem(p):
    """Why a settings/save-controls payload cannot be used, "" when it can."""
    if not all(isinstance(p.get(k), bool) for k in ("pcLayout", "kbmPrompts", "invertY")) or not all(isinstance(p.get(k), str) for k in ("lookSens", "adsSens")):
        return "settings/save-controls requires every Controls setting"
    if not sensitivity_ok(p["lookSens"]) or not sensitivity_ok(p["adsSens"]):
        return "a sensitivity must be a number above 0 and up to 100, or empty"
    return ""


def controls_from_env(env):
    """The Controls settings of a settings file. The PC layout is on unless the file says 0 (the start script then drops the prompts too)."""
    on = lambda k: env.get(k, "") not in ("", "0")
    layout = env.get("D1_PC_LAYOUT", "") != "0"
    sens = lambda k: env.get(k, "") if sensitivity_ok(env.get(k, "")) else ""
    return {"pcLayout": layout, "kbmPrompts": layout and on("D1_KBM_PROMPTS"), "invertY": on("D1_MOUSE_INVERT_Y"),
            "lookSens": sens("D1_MOUSE_LOOK_SENS"), "adsSens": sens("D1_MOUSE_ADS_SENS")}


def controls_to_env(p):
    """The settings file lines for a checked settings/save-controls payload; "" removes the line. The Controls keys only."""
    return {"D1_PC_LAYOUT": "" if p["pcLayout"] else "0", "D1_KBM_PROMPTS": "1" if p["kbmPrompts"] and p["pcLayout"] else "",
            "D1_MOUSE_INVERT_Y": "1" if p["invertY"] else "", "D1_MOUSE_LOOK_SENS": p["lookSens"], "D1_MOUSE_ADS_SENS": p["adsSens"]}


def package_languages(dirs):
    """The game language ids (LANGUAGES order) that the .pkg files in `dirs` carry data for. `dirs[0]` is the base game's packages
    folder, the rest the update's. None (the page then offers every shipped language) unless the base was fully read: its folder
    missing or unlistable, no package in it, or one of its packages unreadable could each leave a language out. An unreadable update
    folder or file only means no language from it. Reads the 2-byte locale of each file's header, nothing else."""
    found = set()
    for n, d in enumerate(dirs):
        readable = 0
        try:
            names = sorted(Path(d).iterdir())
        except OSError:
            if n == 0:
                return None
            continue
        for f in names:
            if f.suffix.lower() != ".pkg":
                continue
            try:
                if not f.is_file():         # (before Python 3.14 is_file raises on a folder that lists but cannot be searched, or a disk error)
                    continue
                with open(f, "rb") as fh:
                    head = fh.read(0x24)
            except OSError:
                if n == 0:
                    return None
                continue
            if len(head) < 0x24:
                continue
            readable += 1
            lang = PACKAGE_LOCALES.get(int.from_bytes(head[0x22:0x24], "little"))
            if lang is not None:
                found.add(lang)
        if n == 0 and readable == 0:
            return None
    return [i for i in LANGUAGES if i in found]


def message(kind, payload):
    return json.dumps({"type": kind, "payload": payload})


def init_message(version, release_label, tester_mode, servers_mode):
    return message("init", {"version": sanitize(version), "releaseLabel": sanitize(release_label), "testerMode": bool(tester_mode),
                            "serversMode": servers_mode if servers_mode in ("hosted", "local") else "hosted", "serversPage": True})


GAME_VERSION = "01.33"
# The build string inside eboot.bin: the game this project runs, and the disc's 1.00 program.
GAME_BUILD, OLD_BUILD = "56578.17.04.12.1251", "41375.14.07.03.1501"
_eboot_builds = {}


def sfo_app_ver(path):
    """APP_VER of a param.sfo, or None when it cannot be read (the layout of tools/ps4_setup/D1Sfo.ps1)."""
    try:
        with open(path, "rb") as fh:
            b = fh.read(1 << 20)
        magic, _version, keys, data, count = struct.unpack_from("<4sIIII", b)
        for i in range(count if magic == b"\0PSF" else 0):
            key, fmt, length, _max, at = struct.unpack_from("<HHIII", b, 20 + 16 * i)
            if b[keys + key:keys + key + 8] == b"APP_VER\0" and fmt in (0x0004, 0x0204):
                value = b[data + at:data + at + length].split(b"\0")[0].decode("ascii")
                return value if re.fullmatch(r"[0-9A-Za-z._-]{1,16}", value) else None      # it goes into the client patch
    except (OSError, struct.error, UnicodeDecodeError):
        pass
    return None


def eboot_build(path, cache=""):
    """GAME_BUILD, OLD_BUILD or "" (neither, or unreadable). Kept by path, size and time, in memory and in the file `cache`."""
    try:
        st = os.stat(path)
        key = f"{os.path.realpath(path)}|{st.st_size}|{st.st_mtime_ns}"
        if key in _eboot_builds:
            return _eboot_builds[key]
        known = {}
        try:
            with open(cache, encoding="utf-8") as fh:
                known = dict(json.load(fh))
        except (OSError, ValueError, TypeError):
            pass
        found = known.get(key)
        if found is None:
            found, tail = "", b""
            with open(path, "rb") as fh:
                while not found:
                    chunk = fh.read(4 << 20)
                    if not chunk:
                        break
                    data = tail + chunk
                    found = next((b for b in (GAME_BUILD, OLD_BUILD) if b.encode() in data), "")
                    tail = data[-32:]
            if cache:
                try:
                    os.makedirs(os.path.dirname(cache) or ".", exist_ok=True)
                    with open(cache, "w", encoding="utf-8") as fh:
                        json.dump({**known, key: found}, fh)
                except OSError:
                    pass
        _eboot_builds[key] = found
        return found
    except OSError:
        return ""


def start_folders(game, update="", native=False):
    """(the update folder a start uses or "", every folder it loads from, the winning one first).
    `game` is taken as given: the emulator names the overlays after the path it is started with. It overlays <game>-UPDATE, else
    <game>-patch (a folder or a .zar), and <game>-mods on top, whatever D1_UPDATE says (fork src/core/file_sys/fs.cpp). d1native
    (`native`) runs the folder D1_UPDATE names when it holds eboot.bin (native/d1native-emu.sh)."""
    used = next((d for d in (game + "-UPDATE", game + "-patch") if os.path.isdir(d)), "")
    if native:
        used = update or used
        used = used if used and os.path.isfile(os.path.join(used, "eboot.bin")) else ""
        return used, [used, game] if used else [game]
    return used, [game + "-mods", used, game] if used else [game + "-mods", game]


def game_version_check(game, update="", native=False, cache=""):
    """(state, words for the player, APP_VER of the param.sfo the start loads or ""). state: "ok", "bad" (the old 1.00 program) or
    "unknown" (cannot tell: the start goes on). The program decides; the APP_VER label only when the program names neither build."""
    game = game.rstrip("/" + os.sep)
    named = next((d for d in (game + "-UPDATE", game + "-patch") if os.path.isdir(d)), "")
    used, folders = start_folders(game, update, native)
    if native:
        folders = folders[:1]
    sfo = next((p for p in (os.path.join(f, "sce_sys", "param.sfo") for f in folders) if os.path.exists(p)), "")
    version = (sfo_app_ver(sfo) if sfo else None) or ""
    if not native:      # an update archive or a mods program cannot be judged: never refuse then
        archive = not os.path.isdir(game + "-UPDATE") and (os.path.isfile(game + "-UPDATE.zar")
                                                          or not os.path.isdir(game + "-patch") and os.path.isfile(game + "-patch.zar"))
        if archive or os.path.isfile(game + "-mods.zar") or os.path.isfile(os.path.join(game + "-mods", "eboot.bin")):
            return "unknown", "An update archive or mods folder is there, so the game's version could not be checked.", "" if archive else version
    eboot = os.path.join(used, "eboot.bin")
    build = eboot_build(eboot if used and os.path.isfile(eboot) else os.path.join(game, "eboot.bin"), cache)
    if build == GAME_BUILD or (not build and version == GAME_VERSION):
        return "ok", "", version
    if not build:
        if not version:
            return "unknown", "Could not read the game's version (sce_sys/param.sfo).", version
        return "unknown", f"The game's version is {version}, not {GAME_VERSION}, and its program could not be checked.", version
    name = os.path.basename(game)
    if native and update and named and os.path.realpath(update) != os.path.realpath(named) \
            and eboot_build(os.path.join(named, "eboot.bin"), cache) == GAME_BUILD:
        return "bad", f"The update folder in Settings is missing or old. Clear it, or pick '{os.path.basename(named)}'.", version
    text = f"Your game is the old 1.00 version, not {GAME_VERSION}. "
    if used:
        return "bad", text + f"The update folder '{os.path.basename(used)}' is used. Put the {GAME_VERSION} update in it.", version
    other = os.path.basename(os.path.normpath(update)) if update and os.path.isdir(update) else ""
    if other and other not in (name + "-UPDATE", name + "-patch"):
        text += f"The update folder '{other}' is not used because of its name. "
    return "bad", text + f"Rename your update folder to '{name}-UPDATE' and put it next to '{name}'.", version


def info_message(rotation="", players="", status="", news="", teleport=False, language=1, setup="", setup_state="", setup_next="", setup_hint="",
                 play_mode="", languages=None, teleport_key="F1"):
    payload = {"rotation": sanitize(rotation), "players": sanitize(players), "status": sanitize(status),
               "news": sanitize(news), "teleport": bool(teleport), "teleportKey": sanitize(teleport_key), "language": language if language in LANGUAGES else 1,
               "setup": sanitize(setup), "setupState": sanitize(setup_state), "setupNext": sanitize(setup_next),
               "setupHint": sanitize(setup_hint), "playMode": sanitize(play_mode)}
    if languages is not None:       # the languages this copy of the game has data for; left out when that is not known
        payload["languages"] = [i for i in LANGUAGES if i in languages]
    return message("state/info", payload)


def display_message(env, mac=False, saved=False, error=""):
    """The state/display message: the Display settings in `env`, whether this answers a save that worked, and why one did not."""
    return message("state/display", {**display_from_env(env), "unsupported": list(DISPLAY_UNSUPPORTED["macos" if mac else "linux"]),
                                     "saved": bool(saved), "error": sanitize(error)})


def controls_message(env, saved=False, error=""):
    """The state/controls message, as display_message."""
    return message("state/controls", {**controls_from_env(env), "saved": bool(saved), "error": sanitize(error)})


def game_message(env, discord, has_native, saved=False, error=""):
    """The state/game message, as display_message. `discord`: the switch as the start scripts read it (discord_on in d1-launcher.py). The page
    greys d1native without its files."""
    gone = [] if has_native else ["native"]
    return message("state/game", {"discord": bool(discord), "direct": env.get("D1_LAUNCHER_DIRECT") != "0", "native": env.get("D1_LAUNCHER_NATIVE") == "1", "towerNpcs": env.get("D1_LAUNCHER_TOWER_NPCS") != "0",
                                  "noIdleKick": env.get("D1_LAUNCHER_NO_IDLE_KICK") == "1",
                                  "ascendToLight": env.get("D1_LAUNCHER_ASCEND_TO_LIGHT") == "1", "startItems": env.get("D1_LAUNCHER_START_ITEMS") != "0", "unsupported": gone, "saved": bool(saved), "error": sanitize(error)})


def game_to_env(p):
    """The settings file lines for a checked settings/save-game payload, less Discord's (discord_lines in d1-launcher.py); "" removes the line."""
    return {"D1_LAUNCHER_DIRECT": "" if p["direct"] else "0", "D1_LAUNCHER_NATIVE": "1" if p["native"] else "", "D1_LAUNCHER_TOWER_NPCS": "" if p["towerNpcs"] else "0",
            "D1_LAUNCHER_NO_IDLE_KICK": "1" if p["noIdleKick"] else "",
            "D1_LAUNCHER_ASCEND_TO_LIGHT": "1" if p["ascendToLight"] else "", "D1_LAUNCHER_START_ITEMS": "" if p["startItems"] else "0"}


# The key bindings: the launcher keeps them in <its folder>/input/ (KEY_FILES) and a start lends them to the emulator (lend_keys below). The
# tables and the files' text are those of tools/launcher/src/bindings.cpp (a test compares them): (id, label, default key, pad controls).
KEY_FILES = ("d1-pc.ini", "d1-kbm-prompts.ini")
KEY_ACTIONS = (
    ("forward", "Move forward", "w", ("axis_left_y_minus",)), ("back", "Move back", "s", ("axis_left_y_plus",)),
    ("left", "Move left", "a", ("axis_left_x_minus",)), ("right", "Move right", "d", ("axis_left_x_plus",)),
    ("jump", "Jump", "space", ("cross",)), ("sprint", "Sprint", "lshift", ("l3",)), ("crouch", "Crouch", "lctrl", ("circle",)),
    ("reload", "Reload", "r", ("square",)), ("interact", "Interact (hold)", "e", ("square",)), ("melee", "Melee", "c", ("r1",)),
    ("grenade", "Grenade", "q", ("l1",)), ("super", "Super", "f", ("l1", "r1")), ("switch", "Switch weapon", "1", ("triangle",)),
    ("heavy", "Heavy weapon (hold)", "3", ("triangle",)), ("character", "Character screen", "i", ("options",)),
    ("ghost", "Ghost / Director", "tab", ("touchpad_center",)),
    # the shortcuts: their control is a hotkey of the emulator's, written only when it is not the default
    ("teleport", "Teleport forward (This PC)", "f1", ("hotkey_d1_teleport",)), ("panel", "Settings panel", "f10", ("hotkey_d1_panel",)),
    ("fullscreen", "Fullscreen", "f11", ("hotkey_fullscreen",)), ("screenshot", "Screenshot", "f12", ("hotkey_capture_frame",)),
    ("mousestick", "Mouse as stick on / off", "f7", ("hotkey_toggle_mouse_to_joystick",)),
    ("reloadkeys", "Reload the key file", "f8", ("hotkey_reload_inputs",)))
# Every key a binding can use, with its label. Not here: what the emulator and the game layer keep for themselves (bindings.h).
KEY_LABELS = {
    **{c: c.upper() for c in "abcdefghijklmnopqrstuvwxyz0123456789"}, **{f"kp{n}": f"Numpad {n}" for n in range(10)},
    "lshift": "Left Shift", "rshift": "Right Shift", "lctrl": "Left Ctrl", "rctrl": "Right Ctrl", "lalt": "Left Alt", "ralt": "Right Alt",
    "space": "Space", "tab": "Tab", "enter": "Enter", "capslock": "Caps Lock", "backspace": "Backspace", "insert": "Insert", "home": "Home",
    "end": "End", "pgup": "Page Up", "pgdown": "Page Down", "up": "Up", "down": "Down", "left": "Left", "right": "Right", "grave": "`",
    "minus": "-", "equals": "=", "lbracket": "[", "rbracket": "]", "backslash": "\\", "semicolon": ";", "apostrophe": "'", "comma": ",",
    "period": ".", "slash": "/", "kpenter": "Numpad Enter", "kpasterisk": "Numpad *", "kpslash": "Numpad /", "kpperiod": "Numpad .",
    "sidebuttonback": "Mouse 4", "sidebuttonforward": "Mouse 5", "mousewheelup": "Wheel Up", "mousewheeldown": "Wheel Down",
    "mousewheelleft": "Wheel Left", "mousewheelright": "Wheel Right",
    "f1": "F1", "f7": "F7", "f8": "F8", "f10": "F10", "f11": "F11", "f12": "F12"}
KEY_EXTRAS = (("triangle", "2"), ("triangle", "grave"), ("triangle", "mousewheelup"), ("triangle", "mousewheeldown"), ("circle", "backspace"),
              ("touchpad_center", "m"), ("cross", "enter"), ("pad_up", "up"), ("pad_down", "down"), ("pad_left", "left"), ("pad_right", "right"),
              ("triangle", "kp8"), ("circle", "kp6"), ("cross", "kp2"), ("square", "kp4"))
KEYS_HEAD = """# Destiny PC key bindings. Written by the launcher (Settings, Keys); change them there.
# Format: <controller control> = <key>. The mouse (look, fire, aim, menu clicks) and Esc are
# handled by the game layer, not here. F8 reloads this file in game.

"""
KEYS_TAIL = """
# Controller: any gamepad keeps working beside the keyboard
triangle = triangle
cross = cross
square = square
circle = circle
l1 = l1
l2 = l2
l3 = l3
r1 = r1
r2 = r2
r3 = r3
options = options
touchpad_center = back
pad_up = pad_up
pad_down = pad_down
pad_left = pad_left
pad_right = pad_right
axis_left_x = axis_left_x
axis_left_y = axis_left_y
axis_right_x = axis_right_x
axis_right_y = axis_right_y

analog_deadzone = leftjoystick, 5, 127
analog_deadzone = rightjoystick, 5, 127
analog_deadzone = l2, 5, 127
analog_deadzone = r2, 5, 127

override_controller_color = false, 0, 0, 255
"""


def default_keys():
    return {a[0]: a[2] for a in KEY_ACTIONS}


def read_keys(folder):
    """The launcher's own bindings (action id -> key name); the defaults for what the file in `folder` does not say or cannot be bound."""
    keys = default_keys()
    actions = {a[0]: a for a in KEY_ACTIONS}
    try:
        with open(os.path.join(folder, KEY_FILES[0]), encoding="utf-8", errors="replace") as fh:
            for line in fh:
                m = re.fullmatch(r"[^=]*=([^=]*?)# d1l:(.*)", line.rstrip("\n"))
                if m and m[2].strip() in keys and key_ok(actions[m[2].strip()], m[1].strip()):
                    keys[m[2].strip()] = m[1].strip()
    except OSError:
        pass
    return keys


def is_shortcut(action):
    return action[3][0].startswith("hotkey_")


UNMAPPED = "unmapped"  # a shortcut that lost its key: the emulator's own default must not fire. Never a game action's or the panel's


def key_ok(action, key):
    if key == UNMAPPED:
        return is_shortcut(action) and action[0] != "panel"
    # the emulator's panel and teleport keys are keyboard keys only
    return key in KEY_LABELS and not (action[0] in ("panel", "teleport") and ("button" in key or key.startswith("mousewheel")))


def keys_ini(keys):
    used = [keys[a[0]] for a in KEY_ACTIONS]
    return (KEYS_HEAD + "".join(f"{control} = {keys[a[0]]}    # d1l:{a[0]}\n" for a in KEY_ACTIONS if not (is_shortcut(a) and keys[a[0]] == a[2]) for control in a[3]) +
            # with the panel off F10, global.ini's frame counter would fire on F10 beside whatever has that key here
            ("hotkey_show_fps = unmapped\n" if keys["panel"] != "f10" and "f10" in used else "") +
            "\n# Fixed extras of the layout (left out when a binding above uses the key)\n" +
            "".join(f"{control} = {key}\n" for control, key in KEY_EXTRAS if key not in used) + KEYS_TAIL)


def prompts_ini(keys):
    label = lambda a: "" if KEY_LABELS[keys[a]] in "[]" else KEY_LABELS[keys[a]]      # brackets are the game layer's own marks
    return ("# Keyboard labels for the game's button icons. Written by the launcher (Settings, Keys) from the\n"
            "# key bindings; an empty value leaves that icon as the game draws it.\n"
            f"E000=Enter\nE001=Esc\nE002={label('reload')}\nE003={label('switch')}\nE006=LMB\nE007=RMB\n"
            f"E008={label('grenade')}\nE009={label('melee')}\nE018={label('character')}\n")


def replace_file(path, data):
    tmp = f"{path}.tmp"
    with open(tmp, "wb") as fh:
        fh.write(data)
        fh.flush()
        os.fsync(fh.fileno())
    os.replace(tmp, path)


def save_keys(folder, keys):
    """Keep `keys` in `folder`. Back at the defaults the files go away, so that a start changes nothing of the emulator's. Raises OSError."""
    if keys == default_keys():
        for name in KEY_FILES:
            Path(folder, name).unlink(missing_ok=True)
        return
    os.makedirs(folder, exist_ok=True)
    for name, text in zip(KEY_FILES, (keys_ini(keys), prompts_ini(keys))):
        replace_file(os.path.join(folder, name), text.encode("utf-8"))


def keys_message(keys, env, has_native, saved=False, error=""):
    """The state/keys message (KeysState in messages.ts)."""
    return message("state/keys", {
        "actions": [{"id": a[0], "label": a[1], "key": keys[a[0]], "defaultKey": a[2], "shortcut": is_shortcut(a)} for a in KEY_ACTIONS], "names": {**KEY_LABELS, UNMAPPED: "Not set"},
        "pcLayout": env.get("D1_PC_LAYOUT", "") != "0", "native": has_native and env.get("D1_LAUNCHER_NATIVE") == "1", "saved": bool(saved), "error": sanitize(error)})


def return_keys(input_config):
    """Put back what lend_keys changed in the emulator's input_config, also after a start that was killed. An original comes back byte for byte;
    a file that was not there goes away, unless it is no longer what the launcher wrote: then it is the player's (F10 in the game) and stays."""
    for name in KEY_FILES:
        file, before, added = (Path(input_config, name + s) for s in ("", ".before-launcher", ".added-by-launcher"))
        if before.exists():
            os.replace(before, file)
        elif added.exists():
            if file.exists() and file.read_bytes() == added.read_bytes():
                file.unlink()
        added.unlink(missing_ok=True)


def lend_keys(folder, input_config):
    """Before a start: the launcher's own key files, when there are any, go into the emulator's input_config until return_keys."""
    return_keys(input_config)
    for name in KEY_FILES:
        try:
            want = Path(folder, name).read_bytes()
        except FileNotFoundError:
            continue
        file = Path(input_config, name)
        os.makedirs(input_config, exist_ok=True)
        if not file.exists():
            replace_file(f"{file}.added-by-launcher", want)      # the note first: a kill in between leaves nothing behind
        elif file.read_bytes() != want:
            replace_file(f"{file}.before-launcher", file.read_bytes())
        else:
            continue
        replace_file(str(file), want)


def servers_message(servers, guardian, rename_why="", notice="", error="", reset_why=""):
    """The state/servers message (ServersState in messages.ts)."""
    return message("state/servers", {"servers": "local" if servers == "local" else "hosted", "thisPcWhy": "", "guardian": guardian if name_ok(guardian) else "",
                                     "renameWhy": sanitize(rename_why), "resetWhy": sanitize(reset_why), "notice": sanitize(notice), "error": sanitize(error)})


def byte_text(n):
    if n < 1024:
        return f"{n} B"
    if n < 1024 ** 2:
        return f"{n / 1024:.0f} KB"
    if n < 1024 ** 3:
        return f"{n / 1024 ** 2:.1f} MB"
    return f"{n / 1024 ** 3:.2f} GB"


def update_message(phase, step="download", done=0, total=0, target="", failure="", pct=None):
    """A state/update message; the title, detail and percentage are worded as ui_bridge.cpp words them. pct: a known percentage, for a
    download whose size is not in bytes."""
    target, failure = sanitize(target), sanitize(failure)
    pct = pct if pct is not None else min(done * 100 // total, 100) if phase == "updating" and step == "download" and total > 0 else (100 if phase in ("restarting", "done") else -1)
    to = f"Updating to {target}..." if target else "Updating..."
    title = {"failed": f"Could not update to {target}" if target else "Update could not finish", "restarting": f"Updating to {target}..." if target else "Restarting...",
             "updating": to, "done": "Up to date", "checking": "Checking for updates..."}[phase]
    steps = {"download": f"Downloading the update ({byte_text(done)} of {byte_text(total)})..." if total > 0 else "Downloading the update...",
             "verify": "Checking the downloaded update (SHA-256)...", "unpack": "Unpacking the update...",
             "install": "Installing the new files...", "restart": "Starting the new Destiny launcher..."}
    detail = {"failed": failure or "The update could not finish. Try again or close Destiny.", "restarting": "Starting the new Destiny launcher...",
              "updating": steps[step], "done": "Launching Destiny...", "checking": "Seeing if a newer release is available."}[phase]
    return message("state/update", {"phase": phase, "step": step, "done": done, "total": total, "progressPct": pct, "target": target,
                                    "failure": failure, "title": title, "detail": detail})


def site_api_url(release_url, path, allowed):
    """<origin of the releases address><path>, "" when that may not be fetched (`allowed` is the launcher's url_allowed)."""
    m = re.match(r"([a-z]+://[^/?#]*)", release_url or "")
    url = m.group(1) + path if m else ""
    return url if url and allowed(url) else ""


def _json_object(body):
    try:
        doc = json.loads(body) if len(body) <= INFO_MAX else None
    except (TypeError, ValueError):
        return None
    return doc if isinstance(doc, dict) else None


def parse_notice(body):
    """The server's maintenance notice as (start, message), None for none. The rules are the Windows launcher's (tools/launcher/src/notice.h):
    {"version": 1, "start": <unix seconds UTC or 0>, "message": "..."}; a document that breaks one is dropped whole."""
    doc = _json_object(body if len(body.encode("utf-8")) <= 4096 else "")
    if doc is None or type(doc.get("version")) is not int or doc["version"] != 1:
        return None
    start, text = doc.get("start", 0), doc.get("message")
    if type(start) is not int or not 0 <= start <= 99999999999 or not isinstance(text, str):
        return None
    text = text.strip()
    # as notice.cpp: control characters, and the ones that reorder or hide text
    if not text or len(text.encode("utf-8", "replace")) > 200 or re.search("[\x00-\x1f\x7f-\x9f\u200e\u200f\u202a-\u202e\u2066-\u2069\ud800-\udfff]", text):
        return None
    return start, text


def notice_active(notice, now):
    """Shown until five minutes after its start; for good while it gives no start."""
    return notice is not None and (notice[0] == 0 or now < notice[0] + 300)


def notice_banner(notice, now, local_time=""):
    """The line the home shows ("" when there is nothing to show), worded as on Windows."""
    if not notice_active(notice, now):
        return ""
    start, text = notice
    if start == 0:
        return text
    left = start - now
    if left <= 0:
        return text + " (now)"
    minutes = -(-int(left) // 60)
    hours, days = minutes // 60, minutes // 1440
    if left < 60:
        when = "in less than a minute"
    elif hours == 0:
        when = f"in {minutes} min"
    elif days == 0:
        when = f"in {hours} h" + (f" {minutes % 60} min" if minutes % 60 else "")
    else:
        when = f"in {days} d" + (f" {hours % 24} h" if hours % 24 else "")
    return f"{text} ({local_time + ', ' if local_time else ''}{when})"


def notice_file_text(notice, now, data=None):
    """What the emulator reads from D1_NOTICE_FILE; "" when there is no notice (the file goes away). While the game is on a player's PC
    (docs/players-pcs-take-over.md) that is the notice: the relay client has it in the folder `data`."""
    try:
        moved = (data / "take-over/moved").read_text(encoding="utf-8")[:600] if data else ""
    except (OSError, ValueError):
        moved = ""
    return moved if moved.startswith("v1\n") else f"v1\n{notice[0]}\n{notice[1]}\n" if notice_active(notice, now) else ""


def connection_text(run):
    """How the connection is while the game runs, from the last "d1-relay: connection ..." line of the run's relay.log (connectionDetail in
    tools/launcher/src/hosted.cpp); "" without one."""
    try:
        lines = (Path(run) / "relay.log").read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError:
        return ""
    said = [m for m in (re.fullmatch(r"d1-relay: connection (Good|Unsteady|Bad)(?:: (.{1,180}))?", line) for line in lines) if m]
    return "" if not said else f"Connection: {said[-1][1]}" + (f" ({said[-1][2]})" if said[-1][2] else "") + "."


def players_text(body):
    doc = _json_object(body)
    n = doc.get("online") if doc else None
    if isinstance(n, bool) or not isinstance(n, int) or not 0 <= n <= 1000000:
        return ""
    return f"{n} player online" if n == 1 else f"{n} players online"


def rotation_text(body):
    doc = _json_object(body)
    if doc is None or not isinstance(doc.get("items"), list):
        return ""
    out = []
    for item in doc["items"]:
        name = clean_text(item.get("name")) if isinstance(item, dict) and isinstance(item.get("name"), str) else ""
        kind = clean_text(item.get("kind")) if isinstance(item, dict) and isinstance(item.get("kind"), str) else ""
        if name:
            out.append(f"{kind}: {name}" if kind else name)
    if out:
        return "; ".join(out)
    week = doc.get("week_start")
    m = re.match(r"\d{4}-\d{2}-\d{2}", week) if isinstance(week, str) else None
    return "Rotation not published yet" + (f" (week of {m.group(0)})" if m else "")


def friends_message(status, body):
    """The state/friends message for the HTTP status and body of GET/POST <site>/api/friends (status 0: no connection)."""
    doc = _json_object(body) if status else None
    err = ""
    if status == 200 and doc is not None:
        fr, inc, out = doc.get("friends"), doc.get("incoming"), doc.get("outgoing")
        if isinstance(fr, list) and isinstance(inc, list) and isinstance(out, list):
            names = lambda lst: [n for n in lst if name_ok(n)]
            friends = [{"name": f["name"], "online": f.get("online") is True} for f in fr if isinstance(f, dict) and name_ok(f.get("name"))]
            return message("state/friends", {"friends": friends, "incoming": names(inc), "outgoing": names(out), "error": ""})
        err = "Friends gave an answer Destiny does not understand."
    return message("state/friends", {"error": err or _site_error("Friends", status, doc)})


def _site_error(what, status, doc):
    if status == 0:
        return f"{what} are not available right now (no connection)."
    said = sanitize(doc["error"]) if doc is not None and isinstance(doc.get("error"), str) and 400 <= status < 500 else ""
    return said or f"{what} are not available right now (status {status})."


def clan_message(status, body):
    """The state/clan message for GET/POST <site>/api/clans: the website's own shape (website/worker/clans.mjs), which the page checks."""
    doc = _json_object(body) if status else None
    if status == 200 and doc is not None:
        return message("state/clan", {**doc, "error": ""})
    return message("state/clan", {"error": _site_error("Clans", status, doc)})


# ---------------------------------------------------------------- the page: the built files over loopback, and the window.chrome.webview shim
class _Quiet(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def serve_dist(folder):
    """Serve `folder` (the Vite build) on 127.0.0.1 on a free port, read-only; returns (server, port). The page's absolute /assets/ URLs need an origin."""
    srv = ThreadingHTTPServer(("127.0.0.1", 0), partial(_Quiet, directory=str(folder)))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, srv.server_address[1]


def find_dist(here):
    """The built UI: <here>/ui in a release, else the build in a source checkout (npm run build in tools/launcher/ui)."""
    for d in (Path(here) / "ui", Path(here).parent / "tools" / "launcher" / "ui" / "dist"):
        if (d / "index.html").is_file():
            return d
    return None


# host.ts talks to window.chrome.webview; this gives it one over QWebChannel (qwebchannel.js is prepended by the launcher). Posts made before the
# channel is up are queued. The page gets parsed objects as event.data, as WebView2 gives them.
SHIM = """
(function () {
  if (location.origin !== "__ORIGIN__") return;     // only our own loopback server's page gets the bridge (the launcher fills the origin in)
  var queue = [], listeners = [], host = null;
  window.chrome = window.chrome || {};
  window.chrome.webview = {
    postMessage: function (m) { var s = JSON.stringify(m); if (host) host.post(s); else queue.push(s); },
    addEventListener: function (t, f) { if (t === "message") listeners.push(f); },
    removeEventListener: function (t, f) { listeners = listeners.filter(function (x) { return x !== f; }); }
  };
  function start() {
    if (typeof qt === "undefined" || !qt.webChannelTransport) { setTimeout(start, 20); return; }
    new QWebChannel(qt.webChannelTransport, function (ch) {
      host = ch.objects.host;
      host.message.connect(function (s) { var d = JSON.parse(s); listeners.slice().forEach(function (f) { f({ data: d }); }); });
      queue.splice(0).forEach(function (s) { host.post(s); });
    });
  }
  start();
})();
"""


# The same checks of the copy as the Windows Setup (tools/ps4_setup/d1-tester-setup.ps1, rows packages and modules), in its words.
START_PACKAGES = ("ps4_client_bootstrap_unp4_0.pkg", "ps4_ui_startup_unp4_0.pkg", "ps4_ui_bootflow_unp4_0.pkg")
REQUIRED_MODULES = ("libc.prx", "libscefios2.prx")
GAME_MODULES = REQUIRED_MODULES + tuple(f"{n}.prx" for n in (
    "libsceface", "libscesmart", "libscehand", "libsces3dconversion", "libsceheadtracker", "libscefacetracker", "libscehandtracker",
    "libsceaudiolatencyestimation", "libscenptoolkit", "libscejobmanager", "libscenptoolkit2", "libscenpcppwebapi", "libscefontgsm"))
COPY_AGAIN = "Make a full decrypted copy of your own game again, including the sce_module folder."


def module_ok(path):
    """Whether the emulator's loader takes this file (its header tests, fork src/core/loader/elf.cpp). None when it could not be read."""
    try:
        with open(path, "rb") as fh:
            head = fh.read(32)
            if len(head) < 32:
                return False
            at = 0
            if head[:10] == bytes((0x4F, 0x15, 0x3D, 0x1D, 0, 1, 1, 0x12, 1, 1)):
                at = 32 + 32 * int.from_bytes(head[24:26], "little")
            fh.seek(at)
            h = fh.read(64)
    except OSError:
        return None
    def word(i, n=2):
        return int.from_bytes(h[i:i + n], "little")
    return (len(h) == 64 and h[:9] == b"\x7fELF\x02\x01\x01\x09\x00" and word(16) in (0xFE10, 0xFE18, 0xFE00) and word(18) == 0x3E
            and word(20, 4) == 1 and word(54) == 56 and word(58) in (0, 64))


def game_copy_check(game, update, cache, pkg_tool, table, native=False):
    """(what stops this copy of the game or "", warnings). Nothing is said about an update kept in an archive: it cannot be looked into."""
    game = game.rstrip("/" + os.sep)
    if not native and any(os.path.isfile(game + s) for s in ("-UPDATE.zar", "-patch.zar", "-mods.zar")):
        return "", []
    folders = [d for d in reversed(start_folders(game, update, native)[1]) if os.path.isdir(d)]      # the later one wins below
    warnings, dirs, packages, modules = [], [], {}, {}
    for folder in folders:
        for sub, suffixes, found in (("packages", (".pkg",), packages), ("sce_module", (".prx", ".sprx"), modules)):
            try:
                with os.scandir(os.path.join(folder, sub)) as entries:
                    hits = [e for e in entries if e.name.lower().endswith(suffixes) and e.is_file()]
                    found.update((os.path.join(folder, sub, e.name) if found is packages else e.name.lower(), e) for e in hits)
            except OSError:
                continue
            if sub == "packages" and hits:
                dirs.append(os.path.join(folder, sub))
    names = {e.name.lower() for e in packages.values()}
    if not packages:
        return "Your copy of the game has no package files. It must include the packages folder beside eboot.bin.", []
    missing = [n for n in START_PACKAGES if n not in names]
    if missing:
        return (f"{', '.join(missing)} missing from the packages folder; the game would close a few seconds after starting. "
                "These files belong to the game's update. Copy the missing files from your own copy of the game, or copy it again."), []
    if not modules:
        return "Your copy of the game has no sce_module folder; the game would close a few seconds after starting. " + COPY_AGAIN, []
    gone = [n for n in REQUIRED_MODULES if n not in modules]
    if gone:
        return f"{gone[0]} is missing from sce_module; the game would close a few seconds after starting. " + COPY_AGAIN, []
    state = {n: module_ok(e.path) for n, e in modules.items()}
    bad = sorted(n for n, ok in state.items() if ok is False)
    stops = [n for n in bad if n in GAME_MODULES]
    if stops:
        return (f"{len(stops)} of {len(modules)} files in sce_module are not in a form the emulator can load (first: {stops[0]}). "
                "The game copy is not fully decrypted or is damaged; the game would close a few seconds after starting. " + COPY_AGAIN), []
    if bad:
        warnings.append(f"{len(bad)} other file(s) in sce_module are not in a form the emulator can load (first: {bad[0]}). The game may still start.")
    unread = sorted(n for n, ok in state.items() if ok is None)
    if unread:
        warnings.append(f"{len(unread)} file(s) in sce_module could not be read just now (first: {unread[0]}).")
    stats = [e.stat() for e in packages.values()]
    key = f"{len(stats)}|{sum(s.st_size for s in stats)}|{max(s.st_mtime_ns for s in stats)}"
    try:
        with open(cache, encoding="utf-8") as fh:
            checked = json.load(fh)["passed"] == key
    except (OSError, ValueError, TypeError, KeyError):
        checked = False
    if not checked:
        try:
            r = subprocess.run([pkg_tool, *(a for d in dirs for a in ("--dir", d)), "verify", "--sample"], capture_output=True, text=True, errors="replace")
        except OSError:
            r = None
        damaged = [line[8:].strip() for line in (r.stdout + "\n" + r.stderr).splitlines() if line.startswith("DAMAGED ")] if r else []
        if damaged:
            return (f"{len(damaged)} of {len(stats)} game package files are damaged: {', '.join(damaged[:3])}{'...' if len(damaged) > 3 else ''}. "
                    "Copy or dump the game again: these files do not match their own checksums."), []
        if r is None or r.returncode != 0:
            warnings.append("The contents of the game's package files could not be checked.")
        else:
            try:
                with open(cache, "w", encoding="utf-8") as fh:
                    json.dump({"passed": key}, fh)
            except OSError:
                pass
    try:
        with open(table, encoding="utf-8") as fh:
            want = {f"{m[1]}_{g}" for m in (re.fullmatch(r"([0-9a-f]{4}) (\d+)", line.strip()) for line in fh) if m for g in m[2]}
    except OSError:
        want = set()
    short = len(want - {f"{m[1]}_{m[2]}" for m in (re.search(r"_([0-9a-f]{4})_(\d+)\.pkg$", n) for n in names) if m})
    if short:
        warnings.append(f"{short} of the game's package files are missing. The copy probably stopped partway: copy the packages folders of the game "
                        "and its update again from your own copy.")
    return "", warnings


def lab_workspace(environ):
    """True when run folders may be a lab's or a developer's (or that cannot be told): then none is removed."""
    if any(environ.get(k) for k in ("D1_STAGING", "D1_WORKSPACE", "D1_ROOT")):
        return True
    config = environ.get("XDG_CONFIG_HOME") or ""
    if not os.path.isabs(config):      # unset, or relative: ignored (XDG spec)
        config = os.path.join(environ.get("HOME") or str(Path.home()), ".config")
    try:
        sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools" / "ps4_setup"))
        import d1paths
        file = Path(environ.get("D1_PATHS_CONFIG") or d1paths.user_folder(config) / "paths.json")
        if not file.is_file():
            return False
        keys = json.loads(file.read_text(encoding="utf-8-sig"))
        return "workspace" in keys or "staging" in keys
    except (ImportError, OSError, ValueError, TypeError):
        return True


def clean_old_runs(data, environ=os.environ, free=None, now=None, root=None):
    """Removes old <data>/runs/<stamp>[-hosted] folders and returns the log line. The rule of tools/launcher/include/d1l/preflight.h:
    kept are the newest 10 (which holds the ones a bug report reads), the newest refused start and anything changed in the last 24 h;
    with less than 5 GB free only the newest 3 and the newest refused start. The most recently changed one and the latest one not
    changed after now are always kept (a clock set back: this session's files carry the wrong time too). Links are never followed. Only a release cleans (RELEASE.txt above this file), never a source checkout."""
    if not (Path(root or Path(__file__).resolve().parent.parent) / "RELEASE.txt").is_file():
        return "old session folders: left alone (not a release)"
    if lab_workspace(environ):
        return "old session folders: left alone (a lab or developer workspace)"
    runs = Path(data) / "runs"
    removed = total = 0
    if runs.is_dir() and not runs.is_symlink():
        low = (shutil.disk_usage(runs).free if free is None else free) < 5 << 30
        now = time.time() if now is None else now
        day_ago = now - 86400
        found = sorted((d for d in runs.iterdir() if re.fullmatch(r"[0-9]{8}-[0-9]{6}(-hosted)?", d.name)
                        and not d.is_symlink() and d.is_dir()), key=lambda d: d.name, reverse=True)
        refused = next((d for d in found if (d / "boot-refused.txt").is_file()), None)
        def changed(run):
            try:
                return max(p.lstat().st_mtime for p in [run, *run.iterdir()])
            except OSError:
                return 0
        latest = max(found, key=changed, default=None)
        recent = max((d for d in found if changed(d) <= now), key=changed, default=None)
        for run in found[3 if low else 10:]:
            try:
                if run in (refused, latest, recent) or (not low and changed(run) > day_ago):
                    continue
                size = sum(os.lstat(os.path.join(top, f)).st_size for top, _, files in os.walk(run) for f in files)
            except OSError:
                continue
            shutil.rmtree(run, ignore_errors=True)
            if not run.exists():
                removed += 1
                total += size
    return f"old session folders: removed {removed}, {total >> 20} MB"


if __name__ == "__main__" and sys.argv[1:2] == ["clean"]:     # the start scripts' pre-start: clean DATA
    print(clean_old_runs(sys.argv[2]))
    sys.exit(0)
if __name__ == "__main__" and sys.argv[1:2] in (["lend-keys"], ["return-keys"]):      # the start scripts: lend-keys FOLDER INPUT_CONFIG; return-keys INPUT_CONFIG
    try:
        (lend_keys if sys.argv[1] == "lend-keys" else return_keys)(*sys.argv[2:])
    except OSError as e:
        sys.exit(f"{e.__class__.__name__}: {e.strerror}")
    sys.exit(0)
if __name__ == "__main__" and sys.argv[1:2] == ["copy"]:      # the start scripts: copy GAME UPDATE CACHE PKG_TOOL TABLE [native]; exit 3 = this copy cannot start
    stop, notes = game_copy_check(*sys.argv[2:7], native=sys.argv[7:] == ["native"])
    print(stop or "\n".join(notes))
    sys.exit(3 if stop else 0)
if __name__ == "__main__":      # the start scripts: GAME UPDATE CACHE [native]; prints APP_VER then the words; exit 0 ok, 3 old game, 4 cannot tell
    state, words, label = game_version_check(sys.argv[1], sys.argv[2], sys.argv[4:] == ["native"], sys.argv[3])
    print(label)
    print(words)
    sys.exit({"ok": 0, "bad": 3, "unknown": 4}[state])
